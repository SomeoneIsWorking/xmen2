#include "x2_log.h"
/* libCriMovie guest ABI bridge. Decode, timing, and audio streaming belong to
 * src/media and src/audio; this file only translates the evidenced codec
 * methods and igMovieInfo layout into those narrow host interfaces. Every
 * retained guest body remains callable with X2_NATIVE_FMV=0. */
#include "dsound.h"
#include "fmv_player.h"
#include "fmv_probe.h"
#include "guest_memory.h"
#include "host_files.h"
#include "kept_state.h"
#include "movie.h"
#include "movie_audio.h"
#include "movie_image_layout.h"
#include "pe_map.h"
#include "threads.h"
#include "win_path.h"
#include "x86rt.h"
#include "x86rt_native.h"

#include "guest_body.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <string>

#include <lucent/cvar_c.h>

#define INFO_PATH 0x14u
#define INFO_WIDTH 0x20u
#define INFO_HEIGHT 0x24u
#define INFO_STATE 0x50u
#define INFO_IMAGE 0x58u
#define IMAGE_BYTES 0x30u
#define IMAGE_DATA 0x34u

typedef struct {
  uint32_t info;
  x2::media::FmvPlayer *player;
  int failed;
  int needs_copy;
} NativeMovie;

static NativeMovie g_native_movie;
static std::string g_movie_file; /* where the host has it */
/* Sound of a film gone on with that was heard before it was suspended. */
static size_t g_heard_frames;

/*
 * How many times the guest asked for each of the entry points this file
 * answers, and what the movie it was asking about is doing.
 *
 * A movie that stops advancing stops the whole product: the title waits for
 * its cutscene to report itself finished, and there is no timeout on that
 * wait. Without these numbers a wedged boot cannot say whether the GUEST
 * stopped asking or the PORT stopped answering, and the two are opposite
 * defects. Printed on every beat once anything has been asked, including the
 * beat where nothing moved.
 */
static struct {
  unsigned long load, unload, play, pause, check, next, frames;
} g_movie_calls;

static const char *movie_state_name(x2::media::FmvState state) {
  switch (state) {
  case x2::media::FmvState::Ready:
    return "READY";
  case x2::media::FmvState::Playing:
    return "PLAYING";
  case x2::media::FmvState::Paused:
    return "PAUSED";
  case x2::media::FmvState::Finished:
    return "FINISHED";
  case x2::media::FmvState::Failed:
    return "FAILED";
  default:
    return "?";
  }
}

namespace x2::native {
void movie_beat_report(void) {
  static unsigned long p_load, p_unload, p_play, p_check, p_next, p_frames;
  if (!g_movie_calls.load) {
    return;
  }
  x2_log_error(
      "[HB]           movie: %lu load(s) (+%lu), %lu unload(s) (+%lu), "
      "%lu play(s) (+%lu), %lu state poll(s) (+%lu), %lu frame "
      "ask(s) (+%lu), %lu frame(s) copied (+%lu)\n",
      g_movie_calls.load, g_movie_calls.load - p_load, g_movie_calls.unload,
      g_movie_calls.unload - p_unload, g_movie_calls.play,
      g_movie_calls.play - p_play, g_movie_calls.check,
      g_movie_calls.check - p_check, g_movie_calls.next,
      g_movie_calls.next - p_next, g_movie_calls.frames,
      g_movie_calls.frames - p_frames);
  if (g_native_movie.player) {
    x2_log_error("[HB]             the movie the guest holds is %s, and the "
                 "guest's own state word reads %u\n",
                 movie_state_name(x2::media::fmv_state(g_native_movie.player)),
                 g_native_movie.info ? RD32(g_native_movie.info + INFO_STATE)
                                     : 0u);
  } else {
    x2_log_error("[HB]             no movie is loaded, so nothing here is "
                 "waiting on this owner\n");
  }
  p_load = g_movie_calls.load;
  p_unload = g_movie_calls.unload;
  p_play = g_movie_calls.play;
  p_check = g_movie_calls.check;
  p_next = g_movie_calls.next;
  p_frames = g_movie_calls.frames;
}
} // namespace x2::native

static int native_fmv_enabled(void) {
  static int enabled = -1;
  static int announced;
  if (enabled < 0) {
    enabled = lucent_cvar_flag("native_fmv", 1) != 0;
  }
  if (!announced++)
    x2_log_info("movie: %s SFD playback; set X2_NATIVE_FMV=0 for the retained "
                "guest CriMovie bodies.\n",
                enabled ? "native FFmpeg" : "guest");
  return enabled;
}

static void movie_return(CPU *C, uint32_t value, int arguments) {
  C->reg[kX86pEax] = value;
  C->reg[kX86pEsp] += 4u + (uint32_t)arguments * 4u;
}

static int queue_movie_audio(void *userdata, const float *samples,
                             size_t frames, int sample_rate) {
  (void)userdata;
  (void)sample_rate;
  const size_t heard = std::min(frames, g_heard_frames);
  g_heard_frames -= heard;
  return x2::audio::movie_audio_queue(samples + heard * 2u, frames - heard);
}

static double queued_movie_audio(void *userdata) {
  (void)userdata;
  return x2::audio::movie_audio_queued_seconds();
}

static void close_native_movie(void) {
  x2::media::fmv_probe_end();
  if (g_native_movie.player)
    x2::media::fmv_report(g_native_movie.player);
  x2::media::fmv_close(g_native_movie.player);
  x2::audio::movie_audio_close();
  memset(&g_native_movie, 0, sizeof(g_native_movie));
  g_movie_file.clear();
  g_heard_frames = 0;
}

/* The film decoded up to `at_seconds`, silent and still; null and `error` when
   it cannot be. */
static x2::media::FmvPlayer *open_movie(const char *host_path,
                                        double at_seconds, char *error,
                                        size_t error_size) {
  const x2::media::X2FmvAudioSink sink = {nullptr, queue_movie_audio,
                                          queued_movie_audio};
  x2::media::FmvPlayer *player =
      x2::media::fmv_open(x2::native::host_open(host_path, O_RDONLY, 0),
                          host_path, &sink, error, error_size);
  if (!player)
    return nullptr;
  const int rate = x2::media::fmv_sample_rate(player);
  g_heard_frames = static_cast<size_t>(at_seconds * rate);
  x2::native::dsound_movie_audio_begin();
  const char *wrong = nullptr;
  if (!x2::audio::movie_audio_open(rate, at_seconds)) {
    wrong = "cannot allocate the SFD audio queue";
  } else {
    x2::media::fmv_begin_at(player, at_seconds);
    if (x2::media::fmv_update(player, at_seconds) < 0 ||
        !x2::media::fmv_decoded_frames(player))
      wrong = "no decodable video frame";
  }
  if (!wrong)
    return player;
  snprintf(error, error_size, "%s", wrong);
  x2::media::fmv_close(player);
  x2::audio::movie_audio_close();
  return nullptr;
}

static x2::media::FmvPlayer *movie_for(uint32_t info) {
  return g_native_movie.info == info ? g_native_movie.player : NULL;
}

namespace x2::native {
void movie_report(void) {
  x2::media::fmv_probe_report();
  if (g_native_movie.player)
    x2::media::fmv_report(g_native_movie.player);
}
} // namespace x2::native

static void x2_movie_load(CPU *C) {
  uint32_t info = RD32(C->reg[kX86pEsp] + 4u);
  uint32_t path_address = info ? RD32(info + INFO_PATH) : 0;
  const char *guest_path = guest_memory_as<const char>(path_address);
  const char *host_path;
  x2::media::FmvPlayer *player;
  char error[256];
  int replaced;
  g_movie_calls.load++;
  if (!native_fmv_enabled()) {
    x86_guest_body(C, "libCriMovie.dll", 0x10001ab0u);
    return;
  }
  if (!guest_path || !*guest_path) {
    movie_return(C, 0, 1);
    return;
  }
  replaced = k32_open_replaced(guest_path, 0);
  host_path = k32_open_path(guest_path, 0);
  error[0] = '\0';
  close_native_movie();
  x2::media::fmv_probe_begin(guest_path);
  player = open_movie(host_path, 0.0, error, sizeof error);
  k32_open_note(guest_path, player != NULL, replaced, host_path);
  if (!player) {
    x2_log_error("movie: native SFD load failed for '%s': %s\n", guest_path,
                 error[0] ? error : "unknown decoder error");
    x2::media::fmv_probe_end();
    movie_return(C, 0, 1);
    return;
  }
  g_movie_file = host_path;
  g_native_movie.info = info;
  g_native_movie.player = player;
  g_native_movie.needs_copy = 1;
  WR32(info + INFO_WIDTH, (uint32_t)x2::media::fmv_width(player));
  WR32(info + INFO_HEIGHT, (uint32_t)x2::media::fmv_height(player));
  x2_log_info("movie: loaded native MPEG-1/ADX SFD '%s' at %dx%d, %d Hz\n",
              guest_path, x2::media::fmv_width(player),
              x2::media::fmv_height(player),
              x2::media::fmv_sample_rate(player));
  movie_return(C, 1, 1);
}

static void x2_movie_unload(CPU *C) {
  uint32_t info = RD32(C->reg[kX86pEsp] + 4u);
  g_movie_calls.unload++;
  if (!native_fmv_enabled()) {
    x86_guest_body(C, "libCriMovie.dll", 0x10001fa0u);
    return;
  }
  if (!movie_for(info)) {
    movie_return(C, 0, 1);
    return;
  }
  close_native_movie();
  movie_return(C, 1, 1);
}

static void x2_movie_play(CPU *C) {
  uint32_t info = RD32(C->reg[kX86pEsp] + 4u);
  x2::media::FmvPlayer *player;
  g_movie_calls.play++;
  if (!native_fmv_enabled()) {
    x86_guest_body(C, "libCriMovie.dll", 0x10002040u);
    return;
  }
  player = movie_for(info);
  if (!player) {
    movie_return(C, 0, 1);
    return;
  }
  WR32(info + INFO_STATE, 0u);
  x2::media::fmv_play(player);
  x2::audio::movie_audio_play();
  movie_return(C, 1, 1);
}

static void x2_movie_pause(CPU *C) {
  uint32_t info = RD32(C->reg[kX86pEsp] + 4u);
  uint32_t state = RD32(C->reg[kX86pEsp] + 8u);
  x2::media::FmvPlayer *player;
  g_movie_calls.pause++;
  if (!native_fmv_enabled()) {
    x86_guest_body(C, "libCriMovie.dll", 0x100020c0u);
    return;
  }
  player = movie_for(info);
  if (!player) {
    movie_return(C, 0, 2);
    return;
  }
  WR32(info + INFO_STATE, state);
  x2::media::fmv_pause(player, state != 0u);
  x2::audio::movie_audio_pause(state != 0u);
  movie_return(C, 1, 2);
}

static void x2_movie_check_state(CPU *C) {
  uint32_t info = RD32(C->reg[kX86pEsp] + 4u);
  x2::media::FmvPlayer *player;
  x2::media::FmvState state;
  g_movie_calls.check++;
  if (!native_fmv_enabled()) {
    x86_guest_body(C, "libCriMovie.dll", 0x10002140u);
    return;
  }
  player = movie_for(info);
  if (!player || g_native_movie.failed) {
    movie_return(C, 0, 1);
    return;
  }
  state = x2::media::fmv_state(player);
  if (state == x2::media::FmvState::Finished)
    WR32(info + INFO_STATE, 2u);
  if (state == x2::media::FmvState::Failed)
    WR32(info + INFO_STATE, 3u);
  movie_return(C, state != x2::media::FmvState::Failed, 1);
}

static void x2_movie_next_frame(CPU *C) {
  uint32_t info = RD32(C->reg[kX86pEsp] + 4u);
  x2::media::FmvPlayer *player;
  uint32_t image, data, bytes;
  size_t pitch;
  int changed;
  g_movie_calls.next++;
  if (!native_fmv_enabled()) {
    x86_guest_body(C, "libCriMovie.dll", 0x100021c0u);
    return;
  }
  player = movie_for(info);
  if (!player || g_native_movie.failed) {
    movie_return(C, 0, 1);
    return;
  }
  x2::native::dsound_movie_audio_tick();
  changed =
      x2::media::fmv_update(player, x2::audio::movie_audio_played_seconds());
  if (changed >= 0 && g_native_movie.needs_copy)
    changed = 1;
  if (changed > 0) {
    image = RD32(info + INFO_IMAGE);
    data = image ? RD32(image + IMAGE_DATA) : 0;
    bytes = image ? RD32(image + IMAGE_BYTES) : 0;
    if (!x2::native::movie_image_pitch(x2::media::fmv_width(player),
                                       x2::media::fmv_height(player), bytes,
                                       &pitch))
      pitch = 0;
    if (!data || !pitch ||
        !x2::media::fmv_copy_bgra(player, guest_memory_pointer(data), bytes,
                                  pitch)) {
      x2_log_error("movie: igImage storage is invalid for the %dx%d "
                   "native SFD frame (data=0x%08x bytes=%u)\n",
                   x2::media::fmv_width(player), x2::media::fmv_height(player),
                   data, bytes);
      g_native_movie.failed = 1;
      WR32(info + INFO_STATE, 3u);
      changed = -1;
    } else {
      x2::media::fmv_probe_padded(guest_memory_as<const uint8_t>(data), bytes,
                                  pitch);
      g_native_movie.needs_copy = 0;
    }
  }
  if (x2::media::fmv_state(player) == x2::media::FmvState::Finished)
    WR32(info + INFO_STATE, 2u);
  else if (changed < 0 ||
           x2::media::fmv_state(player) == x2::media::FmvState::Failed)
    WR32(info + INFO_STATE, 3u);
  if (changed > 0) {
    g_movie_calls.frames++;
  }
  movie_return(C, changed > 0, 1);
}

/* ---------------------------------------------------------------------
 * libCriMovie 0x10002520 -- the movie decoder's spin partner (issue #57).
 *
 * GUEST PROTOCOL, read off the disassembly, not inferred: across a global
 * lock, the decoder (libCriMovie 0x10002630) and this partner rendezvous on
 * the flag at libCriMovie+0x572b0. The partner
 *
 *     1000252f  MOV [0x100572b0], 1        -- arm the flag
 *     1000255d  CMP ESI, 0x2dc6c0          -- then, up to 3,000,000 times:
 *        SetThreadPriority(decoder, [0x10057294])   via EDI = [0x10042070]
 *        ResumeThread(decoder)                      via EBX = [0x1004206c]
 *        ... until the flag clears; ESI counts the retries, and ESI == 0x2dc6c0
 *        on the way out is the out-of-patience error (FUN_10008370).
 *     1000257a  SetThreadPriority(decoder, [0x100572a8])  -- restore
 *     RET 4+0, EAX = that SetThreadPriority call's return (1 in this port).
 *
 * The decoder clears the flag to 0 and parks -- SuspendThread on ITSELF via
 * [0x10042058], the park path at 0x1000266d -- at its very next loop top
 * whenever the flag is 1, whether or not it has work to do. The flag being 1
 * is the signal "park now so I can see you caught up", and the spin is a poll
 * for the park. It is NOT a general run-to-park on every resume: it is armed
 * explicitly, before we wait, and the arm is exactly what guarantees the
 * decoder parks instead of continuing.
 *
 * SO THE SPIN IS REPLACED, not just yielded on: arm the flag, resume the
 * decoder once the way a single spin iteration would, then BLOCK until the
 * flag clears. One resume is enough because the decoder, once runnable, clears
 * the flag at its loop top by the same logic the spin polled for. If it has
 * not parked within a generous bound, DEFER to the retained body, which spins
 * exactly as today -- the override cannot make the load window worse, only
 * better, and "deferred" is logged when that happens, never silent.
 */

#define LCR_FLAG 0x572b0u /* 1 = "park now"; the decoder zeroes it        */
#define LCR_SPIN_PRIO                                                          \
  0x57294u                     /* the priority the spin raises the decoder to  \
                                */
#define LCR_REST_PRIO 0x572a8u /* the priority restored before returning */
#define LCR_DECODER 0x14a1fcu  /* the decoder thread's own handle  */
#define LCR_MAX_WAITS 1000u    /* 1 ms waits; on expiry, defer to the spin    */

void x2_override_10002520(CPU *C) {
  static int mode = -1; /* -1 unknown, 0 wait, 1 spin */
  static int said;
  const X86Module *m;
  uint32_t base = 0;
  uint32_t handle;
  unsigned long waits;
  int deferred;

  if (mode < 0) {
    const char *e = lucent_cvar_text("spin");
    mode = (e && *e && *e != '0' && !strcmp(e, "spin")) ? 1 : 0;
  }
  if (mode) { /* the CONTROL: run as shipped */
    x86_guest_body(C, "libCriMovie.dll", 0x10002520u);
    return;
  }

  for (m = x86_modules(); m; m = m->next)
    if (!strcmp(m->name, "libCriMovie.dll")) {
      base = *m->base;
      break;
    }
  if (!base) {
    x2_log_error("override: libCriMovie 0x10002520 cannot find the "
                 "module; deferring the spin to the original body.\n");
    x86_guest_body(C, "libCriMovie.dll", 0x10002520u);
    return;
  }

  if (!said++)
    x2_log_info(
        "override: libCriMovie 0x10002520, the decoder rendezvous spin, "
        "is WAITED FOR rather than spun (issue #57).\n"
        "  Set X2_SPIN=spin to run the original 3,000,000-iteration "
        "resume loop instead -- the control this treatment is judged "
        "against.\n");

  WR32(base + LCR_FLAG, 1u); /* arm, as 0x1000252f */
  guest_thread_priority_set(
      (int32_t)RD32(base + LCR_SPIN_PRIO)); /* the spin's raise */
  handle = RD32(base + LCR_DECODER);
  guest_thread_resume(handle); /* one spin iteration */

  for (waits = 0; waits < LCR_MAX_WAITS && RD32(base + LCR_FLAG) == 1u; waits++)
    guest_cond_wait_us(1000u); /* give the decoder CPU */

  deferred = (RD32(base + LCR_FLAG) == 1u);
  if (deferred) {
    x2_log_error("override: libCriMovie 0x10002520: the decoder did not "
                 "clear the flag within %lu ms of being resumed. "
                 "DEFERRING to the original spin, which is the faithful "
                 "behaviour the override exists to avoid -- logged so "
                 "the fallback is never silent.\n",
                 waits);
    x86_guest_body(C, "libCriMovie.dll",
                   0x10002520u); /* spins as today; sets EAX */
    return;
  }

  guest_thread_priority_set((int32_t)RD32(base + LCR_REST_PRIO)); /* restore */
  C->reg[kX86pEax] =
      1u; /* the port's SetThreadPriority returns 1; same as the body */
  C->reg[kX86pEsp] += 4u; /* RET: the body pops only its own return address */
}

/* A film that plays goes on at the same second. */
static void movie_state(x2::kept::Stream &stream) {
  using x2::media::FmvState;
  uint32_t info = g_native_movie.info;
  std::string file = g_movie_file;
  double at = 0.0;
  auto state = FmvState::Ready;
  if (g_native_movie.player) {
    at = x2::audio::movie_audio_played_seconds();
    state = x2::media::fmv_state(g_native_movie.player);
  }
  stream.value(info);
  stream.text(file);
  stream.value(at);
  stream.value(state);
  if (!stream.loading() || !info)
    return;
  char error[256] = "";
  g_native_movie.player = open_movie(file.c_str(), at, error, sizeof error);
  if (!g_native_movie.player) {
    x2_log_error("movie: '%s' could not go on: %s\n", file.c_str(), error);
    throw x2::kept::Error("The film could not go on.");
  }
  g_native_movie.info = info;
  g_native_movie.needs_copy = 1;
  g_movie_file = file;
  if (state == FmvState::Playing || state == FmvState::Finished) {
    x2::media::fmv_play(g_native_movie.player);
    x2::audio::movie_audio_play();
  } else if (state == FmvState::Paused) {
    x2::media::fmv_pause(g_native_movie.player, 1);
  }
}
X2_KEEP_BY(movie_state);

__attribute__((constructor)) static void x2_movie_register_overrides(void) {
  x86_register_override("libCriMovie.dll", 0x10001ab0, x2_movie_load);
  x86_register_override("libCriMovie.dll", 0x10001fa0, x2_movie_unload);
  x86_register_override("libCriMovie.dll", 0x10002040, x2_movie_play);
  x86_register_override("libCriMovie.dll", 0x100020c0, x2_movie_pause);
  x86_register_override("libCriMovie.dll", 0x10002140, x2_movie_check_state);
  x86_register_override("libCriMovie.dll", 0x100021c0, x2_movie_next_frame);
  x86_register_override("libCriMovie.dll", 0x10002520, x2_override_10002520);
}
