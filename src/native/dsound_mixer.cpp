#include "../diagnostics/last_seconds.hpp"
#include "kept_objects.h"
#include "x2_log.h"
/*
 * The DirectSound voice registry, software mixer and host playback stream.
 * See dsound_mixer.h for the boundary; dsound.cpp owns the COM surface above
 * it.
 */
#include "../config/environment.h"
#include "dsound_mixer.h"
#include "guest_clock.h"
#include "guest_heap.h"
#include "guest_memory.h"
#include "mix_limiter.h"
#include "movie_audio.h"
#include "win32_sdl.h"
#include <atomic>
#include <map>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#ifdef X2_WITH_SDL
#include <SDL3/SDL.h>
#endif

namespace x2::native {

namespace {

DSBuffer *g_buf;
int g_nbuf, g_capbuf;
unsigned long g_mix_callbacks, g_mix_frames, g_silent_advances;
unsigned long g_mix_nonzero;
float g_mix_peak;
x2::audio::MixLimiter g_limiter;
/* Stereo samples of sounds fading out, and how many of them were played. */
std::vector<float> g_tail;
std::size_t g_tail_at;
int g_primary_rate = 22050;
int g_audio_attempted, g_audio_silent;
double g_silent_time;

#ifdef X2_WITH_SDL
/* The stream lives as long as the run, since its lock is the mixer's; the
   device it plays through can be replaced under it. */
SDL_AudioStream *g_stream;
SDL_AudioDeviceID g_device;
std::atomic<bool> g_returned{false};
float *g_mix_scratch;
int g_mix_scratch_frames;

#endif

/* The guest's clock, not a private one: see guest_clock.h. Five copies of
   this read CLOCK_MONOTONIC directly, and the guest gates real logic on
   elapsed time, so any two of them disagreeing is a timing bug wearing a
   gameplay bug's clothes. */
double now_s(void) { return guest_clock_now_s(); }

} // namespace

void dsound_mixer_lock(void) {
#ifdef X2_WITH_SDL
  if (g_stream && SDL_WasInit(SDL_INIT_AUDIO))
    SDL_LockAudioStream(g_stream);
#endif
}

void dsound_mixer_unlock(void) {
#ifdef X2_WITH_SDL
  if (g_stream && SDL_WasInit(SDL_INIT_AUDIO))
    SDL_UnlockAudioStream(g_stream);
#endif
}

namespace {

float sample_at(const DSBuffer *b, uint64_t frame, int channel) {
  const unsigned char *p;
  uint64_t frames;
  int srcch;
  if (!b->data || !b->data->guest_data || !b->block_align)
    return 0.0f;
  frames = b->data->bytes / b->block_align;
  if (!frames)
    return 0.0f;
  frame %= frames;
  srcch = b->channels == 1 ? 0 : channel;
  if (srcch >= b->channels)
    srcch = b->channels - 1;
  p = (const unsigned char *)guest_memory_const_pointer(b->data->guest_data) +
      frame * b->block_align + (uint64_t)srcch * (b->bits / 8u);
  if (b->bits == 8)
    return ((float)p[0] - 128.0f) / 128.0f;
  if (b->bits == 16) {
    int16_t s;
    memcpy(&s, p, sizeof s);
    return (float)s / 32768.0f;
  }
  return 0.0f;
}

void advance_buffer(DSBuffer *b, double out_frames, double out_rate,
                    float *mix) {
  uint64_t nsrc;
  double step;
  float gain, gl, gr;
  int i;
  if (!b->playing || b->primary || !b->data || !b->block_align)
    return;
  nsrc = b->data->bytes / b->block_align;
  if (!nsrc) {
    b->playing = 0;
    return;
  }
  step = (double)(b->frequency ? b->frequency : b->sample_rate) / out_rate;
  gain = b->volume <= -10000 ? 0.0f : powf(10.0f, (float)b->volume / 2000.0f);
  gl = gr = gain;
  if (b->pan > 0)
    gl *= powf(10.0f, -(float)b->pan / 2000.0f);
  if (b->pan < 0)
    gr *= powf(10.0f, (float)b->pan / 2000.0f);
  for (i = 0; i < (int)out_frames; ++i) {
    uint64_t pos = (uint64_t)b->cursor_frames;
    if (pos >= nsrc) {
      if (!b->looping) {
        b->playing = 0;
        break;
      }
      b->cursor_frames = fmod(b->cursor_frames, (double)nsrc);
      pos = (uint64_t)b->cursor_frames;
    }
    if (mix) {
      uint64_t next = pos + 1u;
      float frac = (float)(b->cursor_frames - (double)pos);
      float l0, l1, r0, r1;
      if (next >= nsrc)
        next = b->looping ? 0u : pos;
      l0 = sample_at(b, pos, 0);
      l1 = sample_at(b, next, 0);
      r0 = sample_at(b, pos, 1);
      r1 = sample_at(b, next, 1);
      mix[i * 2 + 0] += (l0 + (l1 - l0) * frac) * gl;
      mix[i * 2 + 1] += (r0 + (r1 - r0) * frac) * gr;
    }
    b->cursor_frames += step;
  }
}

void mix_tail(float *mix, int frames) {
  const std::size_t wanted = static_cast<std::size_t>(frames) * 2u;
  for (std::size_t i = 0; i < wanted && g_tail_at < g_tail.size(); ++i)
    mix[i] += g_tail[g_tail_at++];
}

void mix_frames(float *mix, int frames, int rate) {
  int i;
  if (mix)
    memset(mix, 0, (size_t)frames * 2u * sizeof(float));
  for (i = 0; i < g_nbuf; ++i)
    if (g_buf[i].used)
      advance_buffer(&g_buf[i], frames, rate, g_buf[i].faded ? nullptr : mix);
  if (mix)
    mix_tail(mix, frames);
  x2::audio::movie_audio_mix(mix, frames, rate);
  if (mix) {
    g_limiter.apply(mix, frames, rate);
    for (i = 0; i < frames * 2; ++i) {
      if (fabsf(mix[i]) > g_mix_peak)
        g_mix_peak = fabsf(mix[i]);
      if (mix[i] != 0.0f)
        g_mix_nonzero++;
    }
  }
}
#ifdef X2_WITH_SDL
void SDLCALL audio_more(void *userdata, SDL_AudioStream *stream,
                        int additional_amount, int total_amount) {
  int frames = additional_amount / (int)(2u * sizeof(float));
  float *mix;
  (void)userdata;
  (void)total_amount;
  if (frames <= 0)
    return;
  if (frames > g_mix_scratch_frames) {
    float *next =
        (float *)realloc(g_mix_scratch, (size_t)frames * 2u * sizeof(float));
    if (!next)
      return;
    g_mix_scratch = next;
    g_mix_scratch_frames = frames;
  }
  mix = g_mix_scratch;
  mix_frames(mix, frames, g_primary_rate);
  x2::diagnostics::last_seconds().sound(
      {mix, static_cast<std::size_t>(frames) * 2u}, g_primary_rate);
  SDL_PutAudioStreamData(stream, mix, frames * 2 * (int)sizeof(float));
  g_mix_callbacks++;
  g_mix_frames += (unsigned long)frames;
}

SDL_AudioSpec playback_spec() {
  return SDL_AudioSpec{SDL_AUDIO_F32, 2, g_primary_rate};
}

/* SDL shows this event to watchers only: it never reaches the queue. */
bool SDLCALL note_return(void *userdata, SDL_Event *event) {
  (void)userdata;
  if (event->type == SDL_EVENT_DID_ENTER_FOREGROUND) {
    g_returned = true;
  }
  return true;
}

/* Open the default playback device and play the stream through it. */
bool attach_device() {
  const SDL_AudioSpec spec = playback_spec();
  g_device = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
  if (!g_device) {
    return false;
  }
  if (!SDL_BindAudioStream(g_device, g_stream)) {
    SDL_CloseAudioDevice(g_device);
    g_device = 0;
    return false;
  }
  return true;
}

} // namespace

#endif
void dsound_mixer_open_device(void) {
  if (g_audio_attempted)
    return;
  g_audio_attempted = 1;
  /*
   * A run with no window is a run nobody is listening to: an automated or
   * observational run should not seize the machine's speakers and talk over
   * whatever the user is actually doing.
   *
   * That is what the device selection below is for, but it must not cost
   * TIMING. Playback is not driven by the guest asking where the play cursor
   * is; it is driven by whoever owns the clock. The two devices here differ in
   * exactly that:
   *
   *   - the timed SILENT device is clocked by the guest, from the calls the
   *     guest happens to make (GetCurrentPosition / GetStatus / the channel
   *     poll). Silence and timing fidelity are then the same decision, and a
   *     guest that polls less often plays back slower than real time.
   *   - an SDL device is clocked by SDL's audio thread, which advances the
   *     cursors at the device's real cadence whether or not the guest asks.
   *
   * So when the run is hidden AND the caller has selected SDL's dummy driver,
   * take the SDL device anyway: the dummy driver consumes at the correct rate
   * and discards the samples, which is precisely "no sound" without lying
   * about time. `SDL_AUDIODRIVER=dummy` is that request. Only a hidden run with
   * no such request falls back to the guest-clocked silent device.
   */
  const char *driver =
      config_override_get(x2::config::ConfigOverride::SdlAudioDriver);
  /* "disk" writes the samples to a file instead: silent too. */
  const int want_sdl =
      driver && (!strcmp(driver, "dummy") || !strcmp(driver, "disk"));
  if (win32_sdl_windows_hidden() && !want_sdl) {
    x2_log_error("DSOUND: --no-window, so no host playback device is "
                 "opened -- using the timed SILENT device. Play cursors "
                 "still advance at %d Hz, so audio-gated logic (cutscene "
                 "advance, stream-complete waits) runs exactly as it "
                 "does with sound.\n",
                 g_primary_rate);
    g_audio_silent = 1;
    g_silent_time = now_s();
    return;
  }
#ifdef X2_WITH_SDL
  {
    if (!SDL_WasInit(SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO)) {
      x2_log_error("DSOUND: SDL audio init failed: %s -- using a "
                   "timed SILENT device; cursors still advance.\n",
                   SDL_GetError());
      g_audio_silent = 1;
      g_silent_time = now_s();
      return;
    }
    const SDL_AudioSpec spec = playback_spec();
    g_stream = SDL_CreateAudioStream(&spec, &spec);
    if (!g_stream ||
        !SDL_SetAudioStreamGetCallback(g_stream, audio_more, NULL) ||
        !attach_device() || !SDL_AddEventWatch(note_return, NULL)) {
      x2_log_error("DSOUND: no host playback stream: %s -- using a "
                   "timed SILENT device; cursors still advance.\n",
                   SDL_GetError());
      if (g_stream)
        SDL_DestroyAudioStream(g_stream);
      g_stream = NULL;
      g_audio_silent = 1;
      g_silent_time = now_s();
      return;
    }
    x2_log_error("DSOUND: SDL3 playback opened at %d Hz, stereo F32; "
                 "the game supplies PCM through DirectSound buffers.%s\n",
                 g_primary_rate,
                 win32_sdl_windows_hidden()
                     ? " Hidden run on SDL's dummy driver: cursors advance "
                       "on SDL's audio thread at the real device cadence, so "
                       "playback timing matches a player while staying silent."
                     : "");
  }
#else
  x2_log_error("DSOUND: built without SDL audio -- using a timed SILENT "
               "device; cursors still advance.\n");
  g_audio_silent = 1;
  g_silent_time = now_s();
#endif
}

void dsound_mixer_reopen_after_return(void) {
#ifdef X2_WITH_SDL
  if (!g_returned.exchange(false) || !g_stream ||
      !SDL_WasInit(SDL_INIT_AUDIO)) {
    return;
  }
  /* Closing joins the device's thread, which takes the stream's lock. */
  SDL_CloseAudioDevice(g_device);
  g_device = 0;
  if (!attach_device()) {
    x2_log_error("DSOUND: the playback device could not be opened again: %s. "
                 "The game stays silent until it is next brought back.\n",
                 SDL_GetError());
    return;
  }
  x2_log_error("DSOUND: playback device opened again (%lu mixer callback(s) "
               "so far)\n",
               g_mix_callbacks);
#endif
}

void dsound_mixer_tick_silent(void) {
  double t, elapsed;
  if (!g_audio_silent)
    return;
  t = now_s();
  elapsed = t - g_silent_time;
  if (elapsed <= 0.0)
    return;
  g_silent_time = t;
  mix_frames(NULL, (int)(elapsed * g_primary_rate), g_primary_rate);
  g_silent_advances++;
}

void dsound_mixer_fade_out(double seconds) {
  const int frames = (int)(seconds * g_primary_rate);
  if (frames <= 0)
    return;
  std::vector<float> tail((std::size_t)frames * 2u, 0.0f);
  dsound_mixer_lock();
  for (int i = 0; i < g_nbuf; ++i) {
    if (!g_buf[i].used || g_buf[i].faded)
      continue;
    DSBuffer ahead = g_buf[i]; /* the voice's own cursor stays where it is */
    advance_buffer(&ahead, frames, g_primary_rate, tail.data());
    g_buf[i].faded = 1;
  }
  for (int i = 0; i < frames; ++i) {
    const float gain = 1.0f - (float)i / (float)frames;
    tail[(std::size_t)i * 2u] *= gain;
    tail[(std::size_t)i * 2u + 1u] *= gain;
  }
  /* What is left of an earlier fade goes on falling as it did. */
  const std::size_t left = g_tail.size() - g_tail_at;
  if (tail.size() < left)
    tail.resize(left, 0.0f);
  for (std::size_t i = 0; i < left; ++i)
    tail[i] += g_tail[g_tail_at + i];
  g_tail = std::move(tail);
  g_tail_at = 0;
  dsound_mixer_unlock();
}

void dsound_mixer_fade_done(void) {
  dsound_mixer_lock();
  for (int i = 0; i < g_nbuf; ++i)
    g_buf[i].faded = 0;
  dsound_mixer_unlock();
}

void dsound_mixer_state(x2::kept::Stream &stream) {
  dsound_mixer_tick_silent();
  dsound_mixer_lock();
  stream.value(g_primary_rate);
  int device = g_audio_attempted;
  stream.value(device);
  auto count = static_cast<std::uint32_t>(g_nbuf);
  stream.count(count, sizeof(DSBuffer));
  if (stream.loading()) {
    free(g_buf);
    g_buf = static_cast<DSBuffer *>(calloc(count + 1u, sizeof *g_buf));
    if (!g_buf)
      throw x2::kept::Error("There is not enough memory.");
    g_nbuf = static_cast<int>(count);
    g_capbuf = g_nbuf + 1;
  }
  /* Voices that play the same sound share its samples. */
  std::map<std::uint32_t, SampleData *> samples;
  for (DSBuffer *b = g_buf; b < g_buf + count; ++b) {
    SampleData data = b->data ? *b->data : SampleData{};
    stream.raw(b, sizeof *b);
    stream.value(data);
    if (!stream.loading())
      continue;
    b->data = nullptr;
    if (b->used && data.guest_data) {
      SampleData *&shared = samples[data.guest_data];
      if (!shared) {
        shared = static_cast<SampleData *>(malloc(sizeof *shared));
        if (!shared)
          throw x2::kept::Error("There is not enough memory.");
        *shared = data;
      }
      b->data = shared;
    }
  }
  dsound_mixer_unlock();
  if (stream.loading() && device)
    dsound_mixer_open_device();
}

int dsound_mixer_rate(void) { return g_primary_rate; }

void dsound_mixer_set_rate(int hz) { g_primary_rate = hz; }

DSBuffer *dsound_mixer_voice_of(uint32_t guest) {
  int i;
  for (i = 0; i < g_nbuf; ++i) {
    if (g_buf[i].used && g_buf[i].guest == guest) {
      return &g_buf[i];
    }
  }
  return NULL;
}

namespace {

DSBuffer *claim(DSBuffer *b) {
  memset(b, 0, sizeof *b);
  b->used = 1;
  b->refs = 1;
  b->volume = 0;
  return b;
}

} // namespace

DSBuffer *dsound_mixer_alloc_voice(void) {
  int i;
  for (i = 0; i < g_nbuf; ++i) {
    if (!g_buf[i].used) {
      return claim(&g_buf[i]);
    }
  }
  if (g_nbuf == g_capbuf) {
    int cap = g_capbuf ? g_capbuf * 2 : 64;
    DSBuffer *next = (DSBuffer *)realloc(g_buf, (size_t)cap * sizeof *next);
    if (!next) {
      return NULL;
    }
    memset(next + g_capbuf, 0, (size_t)(cap - g_capbuf) * sizeof *next);
    g_buf = next;
    g_capbuf = cap;
  }
  g_nbuf = i + 1;
  return claim(&g_buf[i]);
}

void dsound_mixer_free_voice(DSBuffer *b) {
  if (b->data && --b->data->refs == 0) {
    if (b->data->guest_data) {
      guest_free(b->data->guest_data);
    }
    free(b->data);
  }
  b->data = NULL;
  b->playing = 0;
  b->used = 0;
}

void dsound_mixer_start(DSBuffer *b) {
  b->playing = 1;
  b->faded = 0;
}

void dsound_mixer_voice_counts(int *live, int *playing) {
  int i;
  *live = 0;
  *playing = 0;
  for (i = 0; i < g_nbuf; ++i) {
    if (g_buf[i].used) {
      (*live)++;
      if (g_buf[i].playing) {
        (*playing)++;
      }
    }
  }
}

void dsound_mixer_stats(DsoundMixerStats *out) {
  out->callbacks = g_mix_callbacks;
  out->frames = g_mix_frames;
  out->nonzero = g_mix_nonzero;
  out->silent_advances = g_silent_advances;
  out->peak = g_mix_peak;
  out->attempted = g_audio_attempted;
  out->silent = g_audio_silent;
}

/* A steady voice fades over one second at four frames a second, though it is
   stopped at once, and is not heard twice meanwhile. */
static int fade_selftest(void) {
  const int rate = g_primary_rate;
  const int16_t level[4] = {16384, 16384, 16384, 16384};
  SampleData d{guest_malloc(sizeof level), sizeof level, 2};
  DSBuffer *voice = dsound_mixer_alloc_voice();
  float mix[4] = {};
  int fails = 0;
  if (!d.guest_data || !voice)
    return 1;
  memcpy(guest_memory_pointer(d.guest_data), level, sizeof level);
  voice->data = &d;
  voice->channels = 1;
  voice->bits = 16;
  voice->block_align = 2;
  voice->sample_rate = 4;
  voice->playing = voice->looping = 1;
  g_primary_rate = 4;
  dsound_mixer_fade_out(1.0);
  mix_tail(mix, 1);
  advance_buffer(voice, 1, 4, voice->faded ? nullptr : mix);
  voice->playing = 0;
  mix_tail(mix + 2, 1);
  if (fabsf(mix[0] - 0.5f) > 0.001f || fabsf(mix[2] - 0.375f) > 0.001f ||
      voice->cursor_frames != 1.0)
    fails++;
  dsound_mixer_fade_done();
  if (voice->faded)
    fails++;
  g_primary_rate = rate;
  g_tail.clear();
  g_tail_at = 0;
  guest_free(d.guest_data);
  free(g_buf);
  g_buf = NULL;
  g_nbuf = g_capbuf = 0;
  return fails;
}

int dsound_mixer_selftest(void) {
  DSBuffer a, b;
  SampleData d;
  unsigned char pcm[8] = {0, 0, 0, 64, 0, 128, 0, 192};
  float mix[8];
  int fails = 0, i;
  memset(&a, 0, sizeof a);
  memset(&b, 0, sizeof b);
  memset(&d, 0, sizeof d);
  d.guest_data = guest_malloc(sizeof pcm);
  d.bytes = sizeof pcm;
  d.refs = 2;
  if (!d.guest_data) {
    x2_log_info("DSOUND mixer selftest: FAILED -- no guest PCM allocation\n");
    return 1;
  }
  memcpy(guest_memory_pointer(d.guest_data), pcm, sizeof pcm);
  a.used = b.used = 1;
  a.data = b.data = &d;
  a.channels = b.channels = 1;
  a.bits = b.bits = 16;
  a.block_align = b.block_align = 2;
  a.sample_rate = b.sample_rate = 4;
  a.frequency = b.frequency = 4;
  a.playing = b.playing = 1;
  a.looping = b.looping = 1;
  b.volume = -10000;
  memset(mix, 0, sizeof mix);
  advance_buffer(&a, 4, 4, mix);
  advance_buffer(&b, 4, 4, mix);
  if (a.cursor_frames != 4.0 || b.cursor_frames != 4.0 ||
      fabsf(mix[0]) > 0.0001f || mix[2] < 0.49f || mix[4] > -0.99f ||
      mix[6] > -0.49f) {
    fails++;
  }
  a.cursor_frames = 3.0;
  a.playing = 1;
  a.looping = 0;
  advance_buffer(&a, 2, 4, NULL);
  if (a.playing || a.cursor_frames != 4.0) {
    fails++;
  }
  guest_free(d.guest_data);
  /* Loading the tutorial uses more than 256 COM buffer objects. This drives
     the exact old failure class instead of testing a tiny happy path. */
  if (g_nbuf != 0) {
    x2_log_info("DSOUND mixer selftest: FAILED -- it needs an empty voice "
                "registry\n");
    return fails + 1;
  }
  fails += fade_selftest();
  for (i = 0; i < 300; i++) {
    if (!dsound_mixer_alloc_voice()) {
      fails++;
      break;
    }
  }
  if (g_nbuf != 300 || g_capbuf < 300) {
    fails++;
  }
  free(g_buf);
  g_buf = NULL;
  g_nbuf = g_capbuf = 0;
  x2_log_info(
      "DSOUND mixer selftest: %s -- shared PCM voices have independent "
      "cursors, mute and one-shot stop semantics; the registry grows past "
      "256 objects\n",
      fails ? "FAILED" : "PASSED");
  return fails;
}

} // namespace x2::native
