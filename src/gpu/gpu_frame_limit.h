#pragma once

namespace x2::gpu {

/*
 * X2_MAX_FRAMES: stop cleanly after this many presented frames, through the
 * path a SIGTERM takes.
 *
 * This game never stops on its own, so every measured run was ended by a
 * timeout, with the reports coming out of a signal handler. This is a FLAG
 * rather than an exit because stopping is not the renderer's business: the
 * heartbeat thread, which writes the reports, polls it.
 */
void gpu_frame_limit_note(unsigned long frames_presented);
int gpu_frame_limit_reached(void);

} // namespace x2::gpu
