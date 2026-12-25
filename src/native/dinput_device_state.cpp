#include "x2_log.h"
/* Polling policy for the DirectInput device snapshots returned to the game. */
#include "dinput_device_internal.h"
#include "guest_memory.h"

#include "../input/binding_capture.hpp"
#include "../input/driven_menus.hpp"
#include "dinput8_hotplug.h"
#include "dinput_fifo.h"
#include "dinput_joystick.h"
#include "dinput_pad.h"
#include "dinput_pad_virtual.h"
#include "dinput_script.h"
#include "dinput_system.h"
#include "gpu_device.h"
#include "guest_clock.h"
#include "input_record.h"
#include "joystick_neutral.h"
#include "player_input.h"

#include "stdcall_import.h"
#include <stdio.h>
#include <string.h>

namespace x2::native {

#define S_OK 0x00000000u
#define DIERR_INVALIDPARAM 0x80070057u
#define DIERR_NOTACQUIRED 0x8007000Cu
#define DIERR_INPUTLOST 0x8007001Eu

static void ret_get_state(CPU *C, uint32_t result) { ret_com(C, result, 2); }

static int joystick_active(uint32_t out, uint32_t bytes, int32_t lo,
                           int32_t hi) {
  int32_t mid = lo + (hi - lo) / 2;
  int32_t threshold = (hi - lo) / 10;
  uint32_t i;
  if (bytes < 49u)
    return 0;
  for (i = 0; i < 6u; i++) {
    int32_t value = (int32_t)RD32(out + i * 4u);
    if (value < mid - threshold || value > mid + threshold)
      return 1;
  }
  if (RD32(out + 32u) != 0xFFFFFFFFu)
    return 1;
  for (i = 48u; i < bytes && i < 80u; i++)
    if (*((unsigned char *)guest_memory_pointer(out + i)) & 0x80u)
      return 1;
  return 0;
}

static void write_neutral(const DInputDevice *device, uint32_t out,
                          uint32_t bytes) {
  if (device->kind == DINPUT_DEV_JOYSTICK)
    x2::input::joystick_write_neutral(guest_memory_pointer(out), bytes,
                                      device->axis_lo, device->axis_hi);
  else
    memset(guest_memory_pointer(out), 0, bytes);
}

static void record_state(const DInputDevice *device, uint32_t out,
                         uint32_t bytes) {
  const void *state = guest_memory_const_pointer(out);
  unsigned long frame = gpu_frames_presented();
  double now = guest_clock_elapsed_s();
  int pad = dinput_device_pad(device);
  if (device->kind == DINPUT_DEV_KEYBOARD)
    x2::input::input_record_keyboard(state, bytes, frame, now);
  else if (device->kind == DINPUT_DEV_JOYSTICK)
    x2::input::input_record_gamepad((unsigned)(pad < 0 ? 0 : pad),
                                    dinput_pad_persistent_id(pad), state, bytes,
                                    frame, now);
  else
    x2::input::input_record_mouse(state, bytes, frame, now);
}

void dinput_device_get_state(CPU *C, DInputDevice *device) {
  uint32_t bytes = A(1), out = A(2);
  int pad;

  if (!device || !out) {
    ret_get_state(C, DIERR_INVALIDPARAM);
    return;
  }
  if (!device->acquired) {
    ret_get_state(C, DIERR_NOTACQUIRED);
    return;
  }
  if (bytes != device->data_size) {
    x2_log_error("DINPUT8: GetDeviceState on the %s asked for %u bytes "
                 "but its data format declared %u. Refusing rather than "
                 "writing a state whose fields land somewhere else.\n",
                 dinput_device_kind_name(device->kind), bytes,
                 device->data_size);
    ret_get_state(C, DIERR_INVALIDPARAM);
    return;
  }
  pad = dinput_device_pad(device);
  if (device->kind == DINPUT_DEV_JOYSTICK && pad < 0) {
    device->acquired = 0;
    ret_get_state(C, DIERR_INPUTLOST);
    return;
  }
  device->polls++;
  if (device->kind == DINPUT_DEV_KEYBOARD) {
    unsigned long frame = gpu_frames_presented();
    dinput_pad_virtual_tick(frame);
    x2::native::dinput8_hotplug_pump(C);
    dinput_system_keyboard_state(out, bytes);
    /* Runs the control channel's commands, during a capture too. */
    x2::native::dinput_script_apply(C, out, bytes);
  }
  const bool driven = x2::input::menus_driven();
  if (x2::input::binding_capture_active() ||
      (driven && device->kind != DINPUT_DEV_KEYBOARD)) {
    write_neutral(device, out, bytes);
    record_state(device, out, bytes);
    ret_get_state(C, S_OK);
    return;
  }
  if (device->kind == DINPUT_DEV_KEYBOARD) {
    if (driven) {
      write_neutral(device, out, bytes);
      dinput_fifo_write_channel(out, bytes, x2::input::kDrivenMenusChannel);
    }
    x2::input::player_input_note_keyboard_state(
        guest_memory_as<const unsigned char>(out), bytes);
  } else if (device->kind == DINPUT_DEV_JOYSTICK) {
    x2::native::dinput_joystick_state(pad, device->axis_lo, device->axis_hi,
                                      out, bytes);
    if (joystick_active(out, bytes, device->axis_lo, device->axis_hi))
      x2::input::player_input_note_gamepad_activity(pad);
    x2::input::player_input_note_gamepad_state(
        pad, guest_memory_as<const unsigned char>(out), bytes);
  } else {
    dinput_system_mouse_state(out, bytes);
  }
  record_state(device, out, bytes);
  ret_get_state(C, S_OK);
}

} // namespace x2::native
