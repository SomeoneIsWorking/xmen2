#pragma once

#include <cstdint>

/*
 * The voice registry, the software mixer and the host playback stream.
 *
 * DSOUND.DLL's COM surface is a translation layer: it turns guest calls into
 * voice state. What that state MEANS -- how a cursor advances, how two voices
 * that share one PCM allocation stay independent, when a one-shot stops, and
 * where the frames go -- belongs here, with the SDL stream that pulls them.
 *
 * A voice is allocated without a guest object: the caller binds one. That
 * keeps every COM detail (the vtable pointer, the guest refcount word) on the
 * other side of this boundary, so the mixer can be exercised without a guest.
 */

namespace x2::native {

struct SampleData {
  uint32_t guest_data;
  uint32_t bytes;
  unsigned refs;
};

struct DSBuffer {
  int used, primary;
  uint32_t guest;
  unsigned refs;
  uint32_t flags;
  uint16_t format_tag, channels, block_align, bits;
  uint32_t sample_rate, avg_bytes;
  SampleData *data;
  double cursor_frames;
  uint32_t frequency;
  int32_t volume, pan;
  int playing, looping, locked;
  int faded; /* heard through the falling tail instead, until its next Play */
  unsigned long plays, locks;
};

/* What the mixer has actually done. `attempted` says a device was asked for
   at all, so a report can tell "never opened" from "open and silent". */
struct DsoundMixerStats {
  unsigned long callbacks, frames, nonzero, silent_advances;
  float peak;
  int attempted, silent;
};

void dsound_mixer_open_device(void);
/* Once the player has come back to the app, play through a newly opened device.
   Called on every pump of the window's events: Android can end the old device's
   stream while another app is in front, and an ended stream asks for no more
   sound and reports nothing. */
void dsound_mixer_reopen_after_return(void);
/* Advance every cursor on the wall clock when the device is the timed SILENT
   one. A no-op with a real host stream, whose callback does the advancing. */
void dsound_mixer_tick_silent(void);

void dsound_mixer_lock(void);
void dsound_mixer_unlock(void);

int dsound_mixer_rate(void);
void dsound_mixer_set_rate(int hz);

/* An unbound voice: used, one reference, full volume, no guest object. */
DSBuffer *dsound_mixer_alloc_voice(void);
DSBuffer *dsound_mixer_voice_of(uint32_t guest);
/* Drop this voice's PCM reference and return it to the free list. Call under
   the mixer lock: the callback walks the same array. */
void dsound_mixer_free_voice(DSBuffer *b);
/* The voice plays from its cursor, and is heard. Call under the lock. */
void dsound_mixer_start(DSBuffer *b);
void dsound_mixer_voice_counts(int *live, int *playing);

/* Fade out everything that plays now without anyone waiting for it: what the
   voices would play for `seconds` is mixed ahead into a falling tail, and the
   voices themselves are not heard until dsound_mixer_fade_done or their next
   Play. The caller may stop and free them meanwhile. */
void dsound_mixer_fade_out(double seconds);
void dsound_mixer_fade_done(void);

void dsound_mixer_stats(DsoundMixerStats *out);
int dsound_mixer_selftest(void);

} // namespace x2::native
