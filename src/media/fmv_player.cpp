#include "fmv_player.h"
#include "../native/x2_log.h"
#include "fmv_audio_decode.h"
#include "fmv_decoder_drain.h"
#include "fmv_policy.h"
#include "fmv_probe.h"
#include "fmv_sfd.h"
#include "fmv_timing.h"

// FFmpeg is a C library whose headers declare no C++ linkage.
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

namespace x2::media {

#define VIDEO_QUEUE_CAPACITY 16
#define AUDIO_HORIZON_SECONDS 0.75
#define VIDEO_HORIZON_SECONDS 0.20

struct VideoFrame {
  uint8_t *bgra;
  double timestamp;
};

struct FmvPlayer {
  int descriptor;
  AVIOContext *io;
  AVFormatContext *format;
  AVCodecContext *video_codec;
  FmvSfd sfd;
  FmvAudioDecode *audio_decode;
  struct SwsContext *scaler;
  AVFrame *frame;
  AVPacket *packet;
  /* One picture out of a packet, its data the splitter's. */
  AVPacket *picture;
  int video_stream;
  int audio_stream;
  int width;
  int height;
  int eof;
  FmvDecoderDrain video_drain;
  FmvDecoderDrain audio_drain;
  int drain_error;
  FmvState state;
  X2FmvAudioSink sink;
  x2::media::FmvTimeline timeline;
  VideoFrame video_queue[VIDEO_QUEUE_CAPACITY];
  int video_head;
  int video_count;
  uint8_t *current_bgra;
  int have_current;
  double begin_at;
  unsigned long decoded_video;
  unsigned long displayed_video;
  unsigned long dropped_video;
  unsigned long decode_failures;
};
namespace {

void error_text(char *out, size_t size, const char *operation, int code) {
  char detail[AV_ERROR_MAX_STRING_SIZE];
  if (!out || !size)
    return;
  av_strerror(code, detail, sizeof(detail));
  snprintf(out, size, "%s: %s", operation, detail);
}
/* FFmpeg reads the movie through the caller's descriptor, so a file that has
   no POSIX path (an Android document) plays like any other. */
int read_descriptor(void *opaque, uint8_t *buffer, int size) {
  const int descriptor = *static_cast<const int *>(opaque);
  for (;;) {
    const ssize_t count = read(descriptor, buffer, (size_t)size);
    if (count < 0 && errno == EINTR)
      continue;
    if (count < 0)
      return AVERROR(errno);
    return count == 0 ? AVERROR_EOF : (int)count;
  }
}
int64_t seek_descriptor(void *opaque, int64_t offset, int whence) {
  const int descriptor = *static_cast<const int *>(opaque);
  if (whence & AVSEEK_SIZE) {
    struct stat status;
    return fstat(descriptor, &status) == 0 ? (int64_t)status.st_size
                                           : AVERROR(errno);
  }
  const off_t at = lseek(descriptor, (off_t)offset, whence & ~AVSEEK_FORCE);
  return at < 0 ? AVERROR(errno) : (int64_t)at;
}
int open_descriptor_input(FmvPlayer *player, const char *name) {
  constexpr int kBufferBytes = 64 * 1024;
  auto *buffer = static_cast<unsigned char *>(av_malloc(kBufferBytes));
  if (!buffer)
    return AVERROR(ENOMEM);
  player->io = avio_alloc_context(buffer, kBufferBytes, 0, &player->descriptor,
                                  read_descriptor, NULL, seek_descriptor);
  player->format = player->io ? avformat_alloc_context() : NULL;
  if (!player->format) {
    if (!player->io)
      av_free(buffer);
    return AVERROR(ENOMEM);
  }
  player->format->pb = player->io;
  player->format->flags |= AVFMT_FLAG_CUSTOM_IO;
  return avformat_open_input(&player->format, name, NULL, NULL);
}
AVCodecContext *open_codec(AVFormatContext *format, int stream, char *error,
                           size_t error_size) {
  AVCodecContext *context;
  const AVCodec *codec;
  int result;
  codec = avcodec_find_decoder(format->streams[stream]->codecpar->codec_id);
  if (!codec) {
    snprintf(error, error_size, "no decoder for codec id %d",
             format->streams[stream]->codecpar->codec_id);
    return NULL;
  }
  context = avcodec_alloc_context3(codec);
  if (!context) {
    snprintf(error, error_size, "cannot allocate decoder context");
    return NULL;
  }
  result =
      avcodec_parameters_to_context(context, format->streams[stream]->codecpar);
  /* ADX arrives as raw MPEG-PS chunks on Android; let the decoder accept each
     complete block after fmv_audio_decode trims an incomplete tail. */
  if (format->streams[stream]->codecpar->codec_id == AV_CODEC_ID_ADPCM_ADX)
    context->flags2 |= AV_CODEC_FLAG2_CHUNKS;
  if (result >= 0)
    result = avcodec_open2(context, codec, NULL);
  if (result < 0) {
    error_text(error, error_size, "cannot open decoder", result);
    avcodec_free_context(&context);
  }
  return context;
}
void free_video_queue(FmvPlayer *player) {
  int i;
  for (i = 0; i < VIDEO_QUEUE_CAPACITY; ++i) {
    av_free(player->video_queue[i].bgra);
    player->video_queue[i].bgra = NULL;
  }
  player->video_head = 0;
  player->video_count = 0;
}
int queue_video_frame(FmvPlayer *player, const AVFrame *frame) {
  AVStream *stream = player->format->streams[player->video_stream];
  VideoFrame *slot;
  uint8_t *planes[4];
  int strides[4];
  int index;
  if (player->video_count == VIDEO_QUEUE_CAPACITY)
    return 0;
  const double timestamp = x2::media::fmv_timestamp(
      &player->timeline, frame->best_effort_timestamp, AV_NOPTS_VALUE,
      stream->time_base.num, stream->time_base.den, frame->duration);
  if (timestamp + player->timeline.frame_duration < player->begin_at)
    return 1;
  index = (player->video_head + player->video_count) % VIDEO_QUEUE_CAPACITY;
  slot = &player->video_queue[index];
  if (!slot->bgra)
    slot->bgra = (uint8_t *)av_malloc((size_t)player->width *
                                      (size_t)player->height * 4u);
  if (!slot->bgra)
    return -1;
  planes[0] = slot->bgra;
  planes[1] = planes[2] = planes[3] = NULL;
  strides[0] = player->width * 4;
  strides[1] = strides[2] = strides[3] = 0;
  sws_scale(player->scaler, (const uint8_t *const *)frame->data,
            frame->linesize, 0, player->height, planes, strides);
  slot->timestamp = timestamp;
  player->video_count++;
  player->decoded_video++;
  return 1;
}
FmvDrainResult receive_video_step(void *userdata) {
  FmvPlayer *player = (FmvPlayer *)userdata;
  int result;
  if (player->video_count == VIDEO_QUEUE_CAPACITY)
    return FmvDrainResult::OutputBlocked;
  result = avcodec_receive_frame(player->video_codec, player->frame);
  if (result == AVERROR(EAGAIN))
    return FmvDrainResult::NeedsInput;
  if (result == AVERROR_EOF)
    return FmvDrainResult::Complete;
  if (result < 0) {
    player->drain_error = result;
    return FmvDrainResult::Failed;
  }
  result = queue_video_frame(player, player->frame);
  av_frame_unref(player->frame);
  if (result < 0) {
    player->drain_error = AVERROR(ENOMEM);
    return FmvDrainResult::Failed;
  }
  return FmvDrainResult::Progress;
}
int receive_video(FmvPlayer *player) {
  int received = 0;
  for (;;) {
    FmvDrainResult result = receive_video_step(player);
    if (result == FmvDrainResult::Progress) {
      received++;
      continue;
    }
    if (result == FmvDrainResult::Failed)
      return player->drain_error;
    break;
  }
  return received;
}
int send_video_packet(FmvPlayer *player, const AVPacket *packet) {
  int result = avcodec_send_packet(player->video_codec, packet);
  if (result == AVERROR(EAGAIN)) {
    result = receive_video(player);
    if (result >= 0)
      result = avcodec_send_packet(player->video_codec, packet);
  }
  if (result < 0 && result != AVERROR_EOF)
    return result;
  result = receive_video(player);
  return result < 0 ? result : 0;
}
/* A packet of the file may hold many pictures; an unsplit one waits in the
   splitter, so that the decoder gets a picture only while a frame has room. */
int take_video_packet(FmvPlayer *player, const AVPacket *packet) {
  return player->sfd.video_parser ? fmv_sfd_give_video(&player->sfd, packet)
                                  : send_video_packet(player, packet);
}
int send_split_video(FmvPlayer *player) {
  if (!player->sfd.video_parser)
    return 0;
  const int split =
      fmv_sfd_next_video(&player->sfd, player->video_codec, player->picture);
  if (split <= 0)
    return split;
  const int result = send_video_packet(player, player->picture);
  return result < 0 ? result : 1;
}
FmvFlushResult send_decoder_flush(FmvPlayer *player, AVCodecContext *codec) {
  int result = avcodec_send_packet(codec, NULL);
  if (result >= 0 || result == AVERROR_EOF)
    return FmvFlushResult::Accepted;
  if (result == AVERROR(EAGAIN))
    return FmvFlushResult::NeedsReceive;
  player->drain_error = result;
  return FmvFlushResult::Failed;
}
FmvFlushResult send_video_flush(void *userdata) {
  FmvPlayer *player = (FmvPlayer *)userdata;
  return send_decoder_flush(player, player->video_codec);
}
const FmvDecoderDrainOps g_video_drain_ops = {send_video_flush,
                                              receive_video_step, NULL};
double queued_video_horizon(const FmvPlayer *player) {
  int tail;
  if (!player->video_count)
    return -1.0;
  tail = (player->video_head + player->video_count - 1) % VIDEO_QUEUE_CAPACITY;
  return player->video_queue[tail].timestamp;
}
int pump(FmvPlayer *player, double playback_seconds) {
  int result;
  while (!player->eof && player->video_count < VIDEO_QUEUE_CAPACITY) {
    double audio_queued =
        player->sink.queued_seconds
            ? player->sink.queued_seconds(player->sink.userdata)
            : 1.0;
    if (audio_queued >= AUDIO_HORIZON_SECONDS &&
        queued_video_horizon(player) >=
            playback_seconds + VIDEO_HORIZON_SECONDS)
      break;
    if (player->sfd.bootstrap_audio) {
      result = fmv_audio_decode_send_packet(player->audio_decode,
                                            player->sfd.bootstrap_audio);
      av_packet_free(&player->sfd.bootstrap_audio);
      if (result < 0)
        return result;
      continue;
    }
    if (player->sfd.bootstrap_video) {
      result = take_video_packet(player, player->sfd.bootstrap_video);
      av_packet_free(&player->sfd.bootstrap_video);
      if (result < 0)
        return result;
      continue;
    }
    result = send_split_video(player);
    if (result < 0)
      return result;
    if (result > 0)
      continue;
    result = av_read_frame(player->format, player->packet);
    if (result == AVERROR_EOF) {
      player->eof = 1;
      break;
    }
    if (result < 0)
      return result;
    if (player->packet->stream_index == player->video_stream)
      result = take_video_packet(player, player->packet);
    else if (player->packet->stream_index == player->audio_stream)
      result =
          fmv_audio_decode_send_packet(player->audio_decode, player->packet);
    else
      result = 0;
    av_packet_unref(player->packet);
    if (result < 0)
      return result;
  }
  if (player->eof) {
    if (player->video_count == VIDEO_QUEUE_CAPACITY)
      return 0;
    result =
        fmv_sfd_last_video(&player->sfd, player->video_codec, player->picture);
    if (result > 0)
      result = send_video_packet(player, player->picture);
    if (result < 0)
      return result;
    int video_result =
        fmv_decoder_drain(&player->video_drain, &g_video_drain_ops, player);
    int audio_result =
        fmv_decoder_drain(&player->audio_drain, fmv_audio_decode_drain_ops(),
                          player->audio_decode);
    if (video_result < 0)
      return player->drain_error ? player->drain_error : AVERROR_BUG;
    if (audio_result < 0)
      return fmv_audio_decode_error(player->audio_decode);
  }
  return 0;
}
void select_video_frame(FmvPlayer *player, const VideoFrame *frame) {
  size_t pitch = (size_t)player->width * 4u;
  memcpy(player->current_bgra, frame->bgra, pitch * (size_t)player->height);
  player->have_current = 1;
  fmv_probe_decoded(player->current_bgra, player->width, player->height, pitch);
}

} // namespace

FmvPlayer *fmv_open(int descriptor, const char *name,
                    const X2FmvAudioSink *sink, char *error,
                    size_t error_size) {
  FmvPlayer *player = (FmvPlayer *)calloc(1, sizeof(*player));
  AVCodecContext *audio_codec;
  AVRational rate;
  int result;
  if (descriptor < 0) {
    snprintf(error, error_size, "cannot open SFD: %s", strerror(errno));
    free(player);
    return NULL;
  }
  if (!player) {
    close(descriptor);
    return NULL;
  }
  player->descriptor = descriptor;
  player->video_stream = -1;
  player->audio_stream = -1;
  if (sink)
    player->sink = *sink;
  result = open_descriptor_input(player, name);
  if (result >= 0) {
    fmv_sfd_configure_probe(player->format);
    result = avformat_find_stream_info(player->format, NULL);
    if (result >= 0)
      fmv_sfd_prepare(player->format, &player->sfd);
  }
  if (result < 0) {
    error_text(error, error_size, "cannot open SFD", result);
    fmv_close(player);
    return NULL;
  }
  player->video_stream =
      av_find_best_stream(player->format, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
  player->audio_stream =
      av_find_best_stream(player->format, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
  if (player->video_stream < 0 || player->audio_stream < 0) {
    snprintf(error, error_size, "SFD requires one video and one audio stream");
    fmv_close(player);
    return NULL;
  }
  if (!fmv_codec_policy(
          player->format->iformat->name,
          avcodec_get_name(player->format->streams[player->video_stream]
                               ->codecpar->codec_id),
          avcodec_get_name(player->format->streams[player->audio_stream]
                               ->codecpar->codec_id))) {
    snprintf(
        error, error_size,
        "unsupported movie streams: %s / %s / %s (need mpeg / "
        "mpeg1video / adpcm_adx)",
        player->format->iformat->name,
        avcodec_get_name(
            player->format->streams[player->video_stream]->codecpar->codec_id),
        avcodec_get_name(
            player->format->streams[player->audio_stream]->codecpar->codec_id));
    fmv_close(player);
    return NULL;
  }
  player->video_codec =
      open_codec(player->format, player->video_stream, error, error_size);
  if (player->sfd.manual && player->video_codec) {
    player->sfd.video_parser = av_parser_init(AV_CODEC_ID_MPEG1VIDEO);
    if (!player->sfd.video_parser) {
      snprintf(error, error_size, "cannot allocate MPEG-1 packet parser");
      avcodec_free_context(&player->video_codec);
    }
  }
  audio_codec =
      open_codec(player->format, player->audio_stream, error, error_size);
  if (!player->video_codec || !audio_codec) {
    avcodec_free_context(&audio_codec);
    fmv_close(player);
    return NULL;
  }
  player->width = player->video_codec->width;
  player->height = player->video_codec->height;
  if (player->width <= 0 || player->height <= 0 ||
      audio_codec->sample_rate <= 0) {
    avcodec_free_context(&audio_codec);
    snprintf(error, error_size, "SFD has invalid video/audio dimensions");
    fmv_close(player);
    return NULL;
  }
  player->scaler = sws_getContext(player->width, player->height,
                                  player->video_codec->pix_fmt, player->width,
                                  player->height, AV_PIX_FMT_BGRA, SWS_BILINEAR,
                                  NULL, NULL, NULL);
  player->audio_decode =
      fmv_audio_decode_create(audio_codec, &player->sink, &result);
  player->frame = av_frame_alloc();
  player->packet = av_packet_alloc();
  player->picture = av_packet_alloc();
  player->current_bgra =
      (uint8_t *)av_malloc((size_t)player->width * player->height * 4u);
  if (!player->scaler || !player->audio_decode || !player->frame ||
      !player->packet || !player->picture || !player->current_bgra) {
    if (result < 0)
      error_text(error, error_size, "audio conversion", result);
    else
      snprintf(error, error_size, "cannot allocate decoder buffers");
    fmv_close(player);
    return NULL;
  }
  rate = player->format->streams[player->video_stream]->avg_frame_rate;
  if (rate.num <= 0 || rate.den <= 0)
    rate = av_guess_frame_rate(
        player->format, player->format->streams[player->video_stream], NULL);
  x2::media::fmv_timeline_init(
      &player->timeline, rate.num > 0 && rate.den > 0 ? av_q2d(rate) : 30.0);
  player->state = FmvState::Ready;
  return player;
}
void fmv_close(FmvPlayer *player) {
  if (!player)
    return;
  free_video_queue(player);
  av_free(player->current_bgra);
  av_packet_free(&player->packet);
  av_packet_free(&player->picture);
  fmv_sfd_close(&player->sfd);
  av_frame_free(&player->frame);
  fmv_audio_decode_close(player->audio_decode);
  sws_freeContext(player->scaler);
  avcodec_free_context(&player->video_codec);
  avformat_close_input(&player->format);
  if (player->io)
    av_freep(&player->io->buffer);
  avio_context_free(&player->io);
  close(player->descriptor);
  free(player);
}
void fmv_play(FmvPlayer *player) {
  if (player && player->state != FmvState::Finished &&
      player->state != FmvState::Failed)
    player->state = FmvState::Playing;
}
void fmv_pause(FmvPlayer *player, int paused) {
  if (!player || player->state == FmvState::Finished ||
      player->state == FmvState::Failed)
    return;
  player->state = paused ? FmvState::Paused : FmvState::Playing;
}
void fmv_begin_at(FmvPlayer *player, double seconds) {
  player->begin_at = seconds;
}
int fmv_update(FmvPlayer *player, double playback_seconds) {
  int changed = 0;
  if (!player || player->state == FmvState::Failed)
    return -1;
  if (player->state == FmvState::Paused)
    return 0;
  if (pump(player, playback_seconds) < 0) {
    player->state = FmvState::Failed;
    player->decode_failures++;
    return -1;
  }
  while (player->video_count &&
         player->video_queue[player->video_head].timestamp <=
             playback_seconds + player->timeline.frame_duration * 0.5) {
    VideoFrame *frame = &player->video_queue[player->video_head];
    select_video_frame(player, frame);
    player->video_head = (player->video_head + 1) % VIDEO_QUEUE_CAPACITY;
    player->video_count--;
    player->displayed_video++;
    if (changed)
      player->dropped_video++;
    changed = 1;
  }
  if (!player->have_current && player->video_count) {
    select_video_frame(player, &player->video_queue[player->video_head]);
    changed = 1;
  }
  if (player->eof && player->video_drain.decoder_drained &&
      player->audio_drain.tail_drained && !player->video_count &&
      (!player->sink.queued_seconds ||
       player->sink.queued_seconds(player->sink.userdata) <= 0.0))
    player->state = FmvState::Finished;
  return changed;
}
int fmv_copy_bgra(const FmvPlayer *player, void *destination, size_t bytes,
                  size_t pitch) {
  int y;
  size_t row;
  if (!player || !player->have_current || !destination)
    return 0;
  row = (size_t)player->width * 4u;
  if (pitch < row || bytes < pitch * (size_t)player->height)
    return 0;
  for (y = 0; y < player->height; ++y)
    memcpy((uint8_t *)destination + (size_t)y * pitch,
           player->current_bgra + (size_t)y * row, row);
  return 1;
}
int fmv_width(const FmvPlayer *player) { return player ? player->width : 0; }
int fmv_height(const FmvPlayer *player) { return player ? player->height : 0; }
int fmv_sample_rate(const FmvPlayer *player) {
  return player ? fmv_audio_decode_sample_rate(player->audio_decode) : 0;
}
FmvState fmv_state(const FmvPlayer *player) {
  return player ? player->state : FmvState::Failed;
}
unsigned long fmv_decoded_frames(const FmvPlayer *player) {
  return player ? player->decoded_video : 0;
}
unsigned long fmv_decoded_audio_frames(const FmvPlayer *player) {
  return player ? fmv_audio_decode_samples(player->audio_decode) : 0;
}
void fmv_report(const FmvPlayer *player) {
  if (!player)
    return;
  x2_log_info(
      "  native FMV: %lu video decoded / %lu displayed / %lu dropped, "
      "%lu audio samples, %lu failure(s); timestamps %u fallback / "
      "%u clamped\n",
      player->decoded_video, player->displayed_video, player->dropped_video,
      fmv_audio_decode_samples(player->audio_decode), player->decode_failures,
      player->timeline.timestamp_fallbacks, player->timeline.timestamp_clamps);
}

} // namespace x2::media
