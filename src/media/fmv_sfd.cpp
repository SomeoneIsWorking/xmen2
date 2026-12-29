#include "fmv_sfd.h"

// FFmpeg is a C library whose headers declare no C++ linkage.
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

#include <cstdint>
#include <cstring>

namespace x2::media {

namespace {

constexpr int SFD_AUDIO_STREAM_ID = 0x1c0;
constexpr int SFD_VIDEO_STREAM_ID = 0x1e0;
constexpr int SFD_PROBE_BYTES = 1024 * 1024;
constexpr int64_t SFD_PROBE_TIME_US = 2 * AV_TIME_BASE;

} // namespace

void fmv_sfd_configure_probe(AVFormatContext *format) {
  unsigned i;
  if (!format || !format->iformat ||
      std::strcmp(format->iformat->name, "mpeg") != 0)
    return;
  format->probesize = SFD_PROBE_BYTES;
  format->max_analyze_duration = SFD_PROBE_TIME_US;
  for (i = 0; i < format->nb_streams; ++i) {
    AVCodecParameters *parameters = format->streams[i]->codecpar;
    if (format->streams[i]->id == SFD_VIDEO_STREAM_ID &&
        parameters->codec_type == AVMEDIA_TYPE_VIDEO &&
        parameters->codec_id == AV_CODEC_ID_NONE)
      parameters->codec_id = AV_CODEC_ID_MPEG1VIDEO;
    else if (format->streams[i]->id == SFD_AUDIO_STREAM_ID &&
             parameters->codec_type == AVMEDIA_TYPE_AUDIO &&
             parameters->codec_id == AV_CODEC_ID_NONE)
      parameters->codec_id = AV_CODEC_ID_ADPCM_ADX;
  }
}

namespace {

int label_streams(AVFormatContext *format) {
  unsigned i;
  int changed = 0;
  if (!format || !format->iformat ||
      std::strcmp(format->iformat->name, "mpeg") != 0)
    return 0;
  for (i = 0; i < format->nb_streams; ++i) {
    AVCodecParameters *parameters = format->streams[i]->codecpar;
    if (format->streams[i]->id == SFD_VIDEO_STREAM_ID &&
        parameters->codec_type == AVMEDIA_TYPE_VIDEO &&
        parameters->codec_id == AV_CODEC_ID_NONE) {
      parameters->codec_id = AV_CODEC_ID_MPEG1VIDEO;
      changed = 1;
    } else if (format->streams[i]->id == SFD_AUDIO_STREAM_ID &&
               parameters->codec_type == AVMEDIA_TYPE_AUDIO &&
               parameters->codec_id == AV_CODEC_ID_NONE) {
      parameters->codec_id = AV_CODEC_ID_ADPCM_ADX;
      changed = 1;
    }
  }
  return changed;
}

int prime_stream(AVFormatContext *format, FmvSfd *sfd) {
  AVPacket *packet;
  unsigned packets = 0;
  int found = 0;
  if (!format || !sfd || !sfd->bootstrap_audio || !sfd->bootstrap_video ||
      av_seek_frame(format, -1, 0, AVSEEK_FLAG_BYTE) < 0)
    return 0;
  avformat_flush(format);
  packet = av_packet_alloc();
  if (!packet)
    return 0;
  while (packets++ < 256 && av_read_frame(format, packet) >= 0) {
    AVStream *stream =
        packet->stream_index >= 0 &&
                (unsigned)packet->stream_index < format->nb_streams
            ? format->streams[packet->stream_index]
            : NULL;
    if (stream && stream->id == SFD_VIDEO_STREAM_ID && packet->size >= 7) {
      int i;
      for (i = 0; i + 7 <= packet->size; ++i) {
        const uint8_t *data = packet->data + i;
        if (data[0] == 0 && data[1] == 0 && data[2] == 1 && data[3] == 0xb3) {
          stream->codecpar->width = (data[4] << 4) | (data[5] >> 4);
          stream->codecpar->height = ((data[5] & 0x0f) << 8) | data[6];
          if (stream->codecpar->format < 0)
            stream->codecpar->format = AV_PIX_FMT_YUV420P;
          found = stream->codecpar->width > 0 && stream->codecpar->height > 0;
          if (found && av_packet_ref(sfd->bootstrap_video, packet) < 0)
            found = 0;
          break;
        }
      }
    } else if (stream && stream->id == SFD_AUDIO_STREAM_ID &&
               packet->size > 0 && sfd->bootstrap_audio->size == 0) {
      if (av_packet_ref(sfd->bootstrap_audio, packet) < 0)
        break;
    }
    av_packet_unref(packet);
    if (found)
      break;
  }
  av_packet_free(&packet);
  return found;
}

} // namespace

int fmv_sfd_prepare(AVFormatContext *format, FmvSfd *sfd) {
  if (!sfd || !label_streams(format))
    return 0;
  sfd->bootstrap_video = av_packet_alloc();
  sfd->bootstrap_audio = av_packet_alloc();
  if (!sfd->bootstrap_video || !sfd->bootstrap_audio ||
      !prime_stream(format, sfd)) {
    fmv_sfd_close(sfd);
    return 0;
  }
  sfd->manual = 1;
  return 1;
}

void fmv_sfd_close(FmvSfd *sfd) {
  if (!sfd)
    return;
  av_packet_free(&sfd->bootstrap_audio);
  av_packet_free(&sfd->bootstrap_video);
  av_packet_free(&sfd->video_input);
  av_parser_close(sfd->video_parser);
  sfd->manual = 0;
}

int fmv_sfd_give_video(FmvSfd *sfd, const AVPacket *packet) {
  if (!sfd->video_input)
    sfd->video_input = av_packet_alloc();
  if (!sfd->video_input)
    return AVERROR(ENOMEM);
  sfd->video_input_read = 0;
  return av_packet_ref(sfd->video_input, packet);
}

int fmv_sfd_next_video(FmvSfd *sfd, AVCodecContext *codec, AVPacket *picture) {
  AVPacket *input = sfd->video_input;
  while (input && sfd->video_input_read < input->size) {
    uint8_t *output = NULL;
    int output_size = 0;
    const int consumed =
        av_parser_parse2(sfd->video_parser, codec, &output, &output_size,
                         input->data + sfd->video_input_read,
                         input->size - sfd->video_input_read, input->pts,
                         input->dts, input->pos);
    if (consumed < 0)
      return consumed;
    sfd->video_input_read += consumed;
    if (output_size > 0) {
      av_packet_unref(picture);
      const int result = av_packet_copy_props(picture, input);
      if (result < 0)
        return result;
      picture->data = output;
      picture->size = output_size;
      return 1;
    }
    if (consumed == 0)
      break;
  }
  if (input)
    av_packet_unref(input);
  sfd->video_input_read = 0;
  return 0;
}

int fmv_sfd_last_video(FmvSfd *sfd, AVCodecContext *codec, AVPacket *picture) {
  uint8_t *output = NULL;
  int output_size = 0;
  if (!sfd->video_parser || sfd->video_ended)
    return 0;
  sfd->video_ended = 1;
  const int result =
      av_parser_parse2(sfd->video_parser, codec, &output, &output_size, NULL, 0,
                       AV_NOPTS_VALUE, AV_NOPTS_VALUE, -1);
  if (result < 0)
    return result;
  if (output_size <= 0)
    return 0;
  av_packet_unref(picture);
  picture->data = output;
  picture->size = output_size;
  return 1;
}

} // namespace x2::media
