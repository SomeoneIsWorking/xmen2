/*
 * How each owner of host objects writes them for a suspended game and makes
 * them again. suspended_image.cpp calls these, when loading with the game's
 * memory and the plain values (X2_KEEP) already in place. They throw
 * x2::kept::Error.
 */
#pragma once

#include "kept_state.h"

namespace x2::native {

class HostDirectory;

void guest_clock_state(x2::kept::Stream &stream);
void k32_handles_state(x2::kept::Stream &stream);
void guest_threads_state(x2::kept::Stream &stream);
/* A film plays: threads run beside the main one, which are not kept. */
bool guest_threads_beside_main();
void crt_files_state(x2::kept::Stream &stream);
void crt_onexit_state(x2::kept::Stream &stream);
void host_directory_state(HostDirectory *&directory, x2::kept::Stream &stream);
void win32_window_state(x2::kept::Stream &stream);
void dinput_device_registry_state(x2::kept::Stream &stream);
void dsound_mixer_state(x2::kept::Stream &stream);

/* Only when loading: the functions behind the objects the game holds, at the
   addresses it knows them by. */
void dinput_object_again(void);
void dinput8_object_again(void);
void dinput_devices_again(void);
void dsound_objects_again(void);
void options_commands_again(void);

} // namespace x2::native
