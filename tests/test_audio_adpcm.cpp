/*
 * Exercises the shipping ADPCM overrides (override_00616770 /
 * override_00616880) through real guest memory, checked against an independent
 * IMA reference decoder written from the published algorithm -- not a copy of
 * the code under test.
 */
#include "audio_adpcm.h"
#include "guest_memory.h"
#include "x86rt.h"
#include "x86rt_native.h"
#include "xmen2_symbols.hpp"

#include "platform_mman.h"
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int native_stubs_registered(const char *module, uint32_t linked_ep);

namespace x2::native {

/* The differential gate (audio_adpcm_verify.cpp) needs the engine; this test
   exercises the decode path only, so it stands in with a no-op. */
void audio_adpcm_verify_or_abort(const CPU *C, uint32_t ep, uint32_t out,
                                 uint32_t out_bytes, uint32_t pp, uint32_t ip,
                                 const int32_t *pred0, const int32_t *idx0,
                                 const int32_t *native_pred,
                                 const int32_t *native_idx, int channels) {
  (void)C;
  (void)ep;
  (void)out;
  (void)out_bytes;
  (void)pp;
  (void)ip;
  (void)pred0;
  (void)idx0;
  (void)native_pred;
  (void)native_idx;
  (void)channels;
}

} // namespace x2::native

enum {
  ARENA = 0x30000000u,
  ARENA_SIZE = 0x00100000u,
  IN = ARENA + 0x1000u,
  OUT = ARENA + 0x8000u,
  STATE = ARENA + 0x100u,
  STACK = ARENA + 0x40000u,
};

static unsigned failures;

/* Independent IMA ADPCM, from the spec: step table by index, index adjusted by
   {-1,-1,-1,-1,2,4,6,8}, diff = step/8 + step*bit2 + step/2*bit1 + step/4*bit0,
   predictor +/- diff clamped to int16. Deliberately phrased differently from
   the implementation under test. */
static const int ref_step[89] = {
    7,     8,     9,     10,    11,    12,    13,    14,    16,    17,
    19,    21,    23,    25,    28,    31,    34,    37,    41,    45,
    50,    55,    60,    66,    73,    80,    88,    97,    107,   118,
    130,   143,   157,   173,   190,   209,   230,   253,   279,   307,
    337,   371,   408,   449,   494,   544,   598,   658,   724,   796,
    876,   963,   1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,
    2272,  2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,
    5894,  6484,  7132,  7845,  8630,  9493,  10442, 11487, 12635, 13899,
    15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};

static int16_t ref_decode_nibble(unsigned n, int *pred, int *idx) {
  static const int adj[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
  int s = ref_step[*idx];
  int m = (int)(n & 7u);
  long d = s / 8;
  if (m & 4)
    d += s;
  if (m & 2)
    d += s / 2;
  if (m & 1)
    d += s / 4;
  long p = *pred + ((n & 8u) ? -d : d);
  if (p > 32767)
    p = 32767;
  if (p < -32768)
    p = -32768;
  *pred = (int)p;
  *idx += adj[m];
  if (*idx < 0)
    *idx = 0;
  if (*idx > 88)
    *idx = 88;
  return (int16_t)p;
}

static void put_bytes(uint32_t addr, const uint8_t *b, uint32_t n) {
  for (uint32_t i = 0; i < n; i++)
    WR8(addr + i, b[i]);
}

static void call_override(void (*fn)(CPU *), uint32_t out, uint32_t in,
                          int32_t count, uint32_t state) {
  CPU c;
  memset(&c, 0, sizeof c);
  c.reg[kX86pEsp] = STACK;
  WR32(STACK + 0u, 0xdeadbeefu); /* return address */
  WR32(STACK + 4u, out);
  WR32(STACK + 8u, in);
  WR32(STACK + 12u, (uint32_t)count);
  WR32(STACK + 16u, state);      /* predictor pointer */
  WR32(STACK + 20u, state + 8u); /* step-index pointer */
  fn(&c);
  if (c.reg[kX86pEsp] != STACK + 4u) {
    fprintf(stderr,
            "override left esp at %08x, want %08x (cdecl pops the "
            "return address only)\n",
            c.reg[kX86pEsp], STACK + 4u);
    failures++;
  }
}

static void test_mono(void) {
  uint8_t in[24];
  for (unsigned i = 0; i < sizeof in; i++)
    in[i] = (uint8_t)(0x93u * (i + 1)); /* arbitrary but deterministic */
  put_bytes(IN, in, sizeof in);

  const int32_t count = 40;
  WR32(STATE + 0u, 0u);  /* predictor */
  WR32(STATE + 8u, 20u); /* step index */
  call_override(x2::native::override_00616770, OUT, IN, count, STATE);

  int pred = 0, idx = 20;
  for (int32_t i = 0; i < count; i++) {
    unsigned nib =
        (i & 1) ? (unsigned)(in[i >> 1] >> 4) : (unsigned)(in[i >> 1] & 0x0fu);
    int16_t want = ref_decode_nibble(nib, &pred, &idx);
    int16_t got = (int16_t)RD16(OUT + (uint32_t)(i * 2));
    if (got != want) {
      fprintf(stderr, "mono sample %d: got %d, want %d\n", i, got, want);
      failures++;
    }
  }
  if ((int32_t)RD32(STATE + 0u) != pred || (int32_t)RD32(STATE + 8u) != idx) {
    fprintf(stderr, "mono state: predictor %d/%d, index %d/%d\n",
            (int32_t)RD32(STATE + 0u), pred, (int32_t)RD32(STATE + 8u), idx);
    failures++;
  }
}

static void test_stereo(void) {
  uint8_t in[32];
  for (unsigned i = 0; i < sizeof in; i++)
    in[i] = (uint8_t)(0x2fu * i + 0x11u);
  put_bytes(IN, in, sizeof in);

  const int32_t frames = 24;
  WR32(STATE + 0u, 100);  /* left predictor  */
  WR32(STATE + 4u, -50);  /* right predictor */
  WR32(STATE + 8u, 5u);   /* left index  */
  WR32(STATE + 12u, 60u); /* right index */
  call_override(x2::native::override_00616880, OUT, IN, frames, STATE);

  int lp = 100, rp = -50, li = 5, ri = 60;
  for (int32_t i = 0; i < frames; i++) {
    int16_t wl = ref_decode_nibble(in[i] & 0x0fu, &lp, &li);
    int16_t wr = ref_decode_nibble((unsigned)in[i] >> 4, &rp, &ri);
    int16_t gl = (int16_t)RD16(OUT + (uint32_t)(i * 4));
    int16_t gr = (int16_t)RD16(OUT + (uint32_t)(i * 4 + 2));
    if (gl != wl || gr != wr) {
      fprintf(stderr, "stereo frame %d: got L%d R%d, want L%d R%d\n", i, gl, gr,
              wl, wr);
      failures++;
    }
  }
  if ((int32_t)RD32(STATE + 0u) != lp || (int32_t)RD32(STATE + 4u) != rp ||
      (int32_t)RD32(STATE + 8u) != li || (int32_t)RD32(STATE + 12u) != ri) {
    fprintf(stderr, "stereo state mismatch\n");
    failures++;
  }
}

/* Combat music: two stereo tracks take turns every 8192 frames of one ADPCM
   stream. Encodes two that way, reads it as the game's music streams do, and
   listens for the clicks between the pieces. */
static double track_sound(int track, int frame, int side) {
  const double hertz = track == 0 ? 220.0 : 330.0;
  const double level = side == 0 ? 9000.0 : 6000.0;
  const double lift = track == 0 ? 2500.0 : -2500.0;
  return lift + (level * sin(6.283185307 * hertz * frame / 22050.0));
}

static unsigned encode_nibble(int want, int *pred, int *idx) {
  unsigned best = 0;
  long best_error = LONG_MAX;
  for (unsigned n = 0; n < 16u; n++) {
    int p = *pred, i = *idx;
    const long error = labs((long)ref_decode_nibble(n, &p, &i) - want);
    if (error < best_error) {
      best_error = error;
      best = n;
    }
  }
  ref_decode_nibble(best, pred, idx);
  return best;
}

static double worst_step(const int16_t *sound, int frames) {
  double worst = 0.0;
  for (int i = 64; i < frames; i++) {
    const double bend =
        sound[i * 2] - (2.0 * sound[(i - 1) * 2]) + sound[(i - 2) * 2];
    worst = fmax(worst, fabs(bend));
  }
  return worst;
}

static void test_two_tracks(void) {
  enum { PIECE = 8192, READS = 3, FRAMES = PIECE * READS };
  const uint32_t music_file =
      x2::symbols::xmen2::g_MusicFiles + (3u * 0x28u) + 0x18u;
  const uint32_t codes_at = ARENA + 0x50000u, sound_at = ARENA + 0x60000u;
  static int16_t tracks[2][FRAMES * 2];
  int pred[2] = {0, 0}, idx[2] = {0, 0};
  for (uint32_t i = 0; i < 16u; i += 4u)
    WR32(music_file + i, 0u);
  for (int read = 0; read < READS; read++) {
    for (int i = 0; i < PIECE * 2; i++) {
      const int track = i / PIECE, frame = (read * PIECE) + (i % PIECE);
      const unsigned left =
          encode_nibble((int)track_sound(track, frame, 0), &pred[0], &idx[0]);
      const unsigned right =
          encode_nibble((int)track_sound(track, frame, 1), &pred[1], &idx[1]);
      WR8(codes_at + (uint32_t)i, (uint8_t)(left | (right << 4)));
    }
    call_override(x2::native::override_00616880, sound_at, codes_at, PIECE * 2,
                  music_file);
    for (int track = 0; track < 2; track++)
      guest_memory_read(sound_at + (uint32_t)(track * PIECE * 4),
                        &tracks[track][read * PIECE * 2], PIECE * 4);
  }
  for (int track = 0; track < 2; track++) {
    const double worst = worst_step(tracks[track], FRAMES);
    if (worst > 900.0) {
      fprintf(stderr, "track %d clicks: a bend of %.0f\n", track, worst);
      failures++;
    }
  }
}

/* The step index is guest memory: outside the table it reads the table's
   nearest end, never what lies beside it. */
static void test_step_index_outside_table(void) {
  const int32_t cases[][2] = {
      {89, 88}, {0x40000000, 88}, {-1, 0}, {INT32_MIN, 0}};
  for (const auto &c : cases) {
    int32_t predictor = 0, index = c[0], want_predictor = 0, want_index = c[1];
    x2::native::ima_adpcm_step(7u, &predictor, &index);
    x2::native::ima_adpcm_step(7u, &want_predictor, &want_index);
    if (predictor != want_predictor || index != want_index) {
      fprintf(stderr, "step index %d: got %d/%d, want %d/%d\n", c[0], predictor,
              index, want_predictor, want_index);
      failures++;
    }
  }
}

int main(void) {
  if (guest_memory_init() != 0 ||
      guest_memory_map_fixed(ARENA, ARENA_SIZE,
                             x2::native::kProtRead | x2::native::kProtWrite) !=
          0 ||
      guest_memory_map_fixed(
          x2::symbols::xmen2::g_MusicFiles & ~0xffffu, 0x10000u,
          x2::native::kProtRead | x2::native::kProtWrite) != 0) {
    fprintf(stderr, "could not map the test arena\n");
    return 1;
  }

  test_mono();
  test_stereo();
  test_two_tracks();
  test_step_index_outside_table();

  if (!native_stubs_registered("XMen2.exe", 0x00616770u) ||
      !native_stubs_registered("XMen2.exe", 0x00616880u)) {
    fprintf(stderr, "the constructor did not register both ADPCM overrides\n");
    failures++;
  }

  if (failures) {
    fprintf(stderr, "%u failure(s)\n", failures);
    return 1;
  }
  puts("audio_adpcm: ok");
  return 0;
}
