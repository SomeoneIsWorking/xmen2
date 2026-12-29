/* A packet of a movie holds many pictures of a dark scene: the splitter hands
   them over one at a time, all of them, and the decoder reads each. */
#include "fmv_sfd.h"

// FFmpeg is a C library whose headers declare no C++ linkage.
extern "C" {
#include <libavcodec/avcodec.h>
}

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

constexpr int kPictures = 40;

class Bits {
public:
  void put(unsigned value, int count) {
    for (int bit = count - 1; bit >= 0; --bit) {
      if (used_ == 0)
        bytes.push_back(0);
      bytes.back() |=
          static_cast<std::uint8_t>(((value >> bit) & 1u) << (7 - used_));
      used_ = (used_ + 1) % 8;
    }
  }
  void start(unsigned code) {
    used_ = 0;
    put(0x100u | code, 32);
  }
  std::vector<std::uint8_t> bytes;

private:
  int used_ = 0;
};

/* One grey 16x16 MPEG-1 intra picture. */
void picture(Bits &out, int index) {
  out.start(0x00);
  out.put(static_cast<unsigned>(index), 10); /* temporal reference */
  out.put(1, 3);                             /* intra */
  out.put(0xffff, 16);
  out.put(0, 1);
  out.start(0x01); /* the only slice */
  out.put(8, 5);
  out.put(0, 1);
  out.put(1, 1); /* macroblock address increment 1 */
  out.put(1, 1); /* intra */
  for (int block = 0; block < 6; ++block) {
    out.put(block < 4 ? 4u : 0u, block < 4 ? 3 : 2); /* DC size 0 */
    out.put(2, 2);                                   /* end of block */
  }
}

std::vector<std::uint8_t> movie() {
  Bits out;
  out.start(0xb3);
  out.put(16, 12);
  out.put(16, 12);
  out.put(1, 4); /* square pixels */
  out.put(4, 4); /* 29.97 Hz */
  out.put(0x3ffff, 18);
  out.put(1, 1);
  out.put(20, 10);
  out.put(0, 3);
  out.start(0xb8);
  out.put(1u << 12, 25); /* time code, its marker bit */
  out.put(2, 2);         /* closed */
  for (int index = 0; index < kPictures; ++index)
    picture(out, index);
  return out.bytes;
}

} // namespace

int main() {
  using namespace x2::media;
  const std::vector<std::uint8_t> bytes = movie();
  AVPacket *packet = av_packet_alloc();
  AVPacket *split = av_packet_alloc();
  AVFrame *frame = av_frame_alloc();
  AVCodecContext *codec =
      avcodec_alloc_context3(avcodec_find_decoder(AV_CODEC_ID_MPEG1VIDEO));
  if (!packet || !split || !frame || !codec ||
      avcodec_open2(codec, codec->codec, nullptr) < 0 ||
      av_new_packet(packet, static_cast<int>(bytes.size())) < 0) {
    std::fprintf(stderr, "FMV splitter: FAILED -- no decoder\n");
    return 1;
  }
  std::memcpy(packet->data, bytes.data(), bytes.size());
  FmvSfd sfd{};
  sfd.video_parser = av_parser_init(AV_CODEC_ID_MPEG1VIDEO);
  int given = 0;
  int decoded = 0;
  bool one_each = fmv_sfd_give_video(&sfd, packet) >= 0;
  const auto decode = [&](const AVPacket *input) {
    int frames = 0;
    if (avcodec_send_packet(codec, input) < 0)
      one_each = false;
    while (avcodec_receive_frame(codec, frame) >= 0) {
      ++frames;
      av_frame_unref(frame);
    }
    one_each = one_each && (!input || frames <= 1);
    decoded += frames;
  };
  while (fmv_sfd_next_video(&sfd, codec, split) > 0) {
    ++given;
    decode(split);
  }
  const int before_last = given;
  while (fmv_sfd_last_video(&sfd, codec, split) > 0) {
    ++given;
    decode(split);
  }
  decode(nullptr);
  const bool passed = one_each && before_last == kPictures - 1 &&
                      given == kPictures && decoded == kPictures;
  std::printf("FMV splitter: %s -- %d of %d pictures given, %d decoded\n",
              passed ? "PASSED" : "FAILED", given, kPictures, decoded);
  fmv_sfd_close(&sfd);
  avcodec_free_context(&codec);
  av_frame_free(&frame);
  av_packet_free(&split);
  av_packet_free(&packet);
  return passed ? 0 : 1;
}
