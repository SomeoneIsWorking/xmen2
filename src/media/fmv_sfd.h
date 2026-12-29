#pragma once

struct AVCodecContext;
struct AVCodecParserContext;
struct AVFormatContext;
struct AVPacket;

namespace x2::media {

struct FmvSfd {
  AVCodecParserContext *video_parser;
  AVPacket *bootstrap_audio;
  AVPacket *bootstrap_video;
  /* The packet being split into its pictures, and how much of it is read. */
  AVPacket *video_input;
  int video_input_read;
  int video_ended;
  int manual;
};

void fmv_sfd_configure_probe(AVFormatContext *format);
int fmv_sfd_prepare(AVFormatContext *format, FmvSfd *sfd);
void fmv_sfd_close(FmvSfd *sfd);
/* Splits a packet of the file into pictures where the demuxer leaves that to
   the caller (`video_parser` set): give one packet, then take its pictures
   until there are none. A dark scene holds dozens in one packet. `picture`
   borrows its data until the next call. 1: a picture; 0: none left. */
int fmv_sfd_give_video(FmvSfd *sfd, const AVPacket *packet);
int fmv_sfd_next_video(FmvSfd *sfd, AVCodecContext *codec, AVPacket *picture);
/* The picture still held at the end of the file, once. */
int fmv_sfd_last_video(FmvSfd *sfd, AVCodecContext *codec, AVPacket *picture);

} // namespace x2::media
