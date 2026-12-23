#include "d3d8_pixel_shader_selftest.h"

#include "../native/x2_log.h"
#include "d3d8_com.h"
#include "d3d8_device.h"
#include "d3d8_selftest_call.h"
#include "d3d8_types.h"
#include "guest_heap.h"
#include "guest_memory.h"
#include "x86rt.h"

namespace x2::d3d8 {

/*
 * The pixel-shader handle, driven through the real device vtable.
 *
 * The engine's first call is `SetPixelShader(0)` -- MEASURED, not assumed: the
 * unimplemented-method report prints the pushed arguments, and this is what it
 * printed. Handle 0 is D3D8 for "no pixel shader, use the fixed-function
 * pipeline", which this backend implements, so answering it is faithful.
 *
 * A handle nothing created must be refused and leave the state alone, or the
 * fixed-function path would draw in a shader's place unsaid. The game's own
 * reflection program is created, bound, read back and deleted; one it does not
 * have is refused.
 *
 * Needs no GPU and no game: it is entirely about the handle and the stack.
 */
int d3d8_pixel_shader_selftest(void) {
  D3D8Object *dev;
  uint32_t args[1], out, hr;
  int fails = 0;

  x2_log_info(
      "\n=== d3d8 pixel-shader selftest: through the device vtable ===\n");
  d3d8_device_install();
  dev = d3d8_object_new(D3D8_IF_IDirect3DDevice8, NULL);
  if (!dev) {
    x2_log_info("d3d8 ps selftest: FAILED -- no device object.\n");
    return 1;
  }
  out = guest_malloc(4);

  args[0] = 0;
  hr = d3d8_selftest_call(dev, 88, args, 1); /* SetPixelShader(0) */
  if (hr != D3D_OK) {
    x2_log_info("d3d8 ps selftest: FAILED -- SetPixelShader(0) returned "
                "0x%08x, not D3D_OK. Handle 0 IS the fixed-function "
                "pipeline.\n",
                hr);
    fails++;
  }

  WR32(out, 0xA5A5A5A5u);
  args[0] = out;
  hr = d3d8_selftest_call(dev, 89, args, 1); /* GetPixelShader */
  if (hr != D3D_OK || RD32(out) != 0) {
    x2_log_info("d3d8 ps selftest: FAILED -- GetPixelShader returned 0x%08x "
                "and wrote 0x%08x; expected D3D_OK and 0.\n",
                hr, RD32(out));
    fails++;
  }

  args[0] = 0xDEADBEEFu;
  hr = d3d8_selftest_call(dev, 88, args, 1); /* no such handle */
  if (hr != D3DERR_INVALIDCALL) {
    x2_log_info("d3d8 ps selftest: FAILED -- SetPixelShader(0xdeadbeef) "
                "returned 0x%08x. A handle this host never created must be "
                "REFUSED, or the fixed-function path would draw in place of a "
                "shader nobody would see was missing.\n",
                hr);
    fails++;
  }

  WR32(out, 0xA5A5A5A5u);
  args[0] = out;
  d3d8_selftest_call(dev, 89, args, 1);
  if (RD32(out) != 0) {
    x2_log_info("d3d8 ps selftest: FAILED -- the refused handle 0x%08x was "
                "recorded anyway.\n",
                RD32(out));
    fails++;
  }

  args[0] = 0;
  hr = d3d8_selftest_call(dev, 89, args, 1); /* Get with NULL */
  if (hr != D3DERR_INVALIDCALL) {
    x2_log_info("d3d8 ps selftest: FAILED -- GetPixelShader(NULL) returned "
                "0x%08x, not D3DERR_INVALIDCALL.\n",
                hr);
    fails++;
  }

  static const uint32_t reflection[] = {
      0xffff0101u, 0x00000042u, 0xb00f0000u, 0x00000042u, 0xb00f0001u,
      0x00000042u, 0xb00f0002u, 0x00000005u, 0x80070001u, 0xb0e40001u,
      0xb0e40002u, 0x00000004u, 0x80070000u, 0x90e40000u, 0xb0e40000u,
      0x80e40001u, 0x40000005u, 0x80080000u, 0x90e40000u, 0xb0e40000u,
      0x0000ffffu};
  const uint32_t code = guest_malloc(sizeof reflection);
  for (unsigned i = 0; i < sizeof reflection / sizeof *reflection; i++)
    WR32(code + 4u * i, reflection[i]);
  uint32_t make[2] = {code, out};
  hr = d3d8_selftest_call(dev, 87, make, 2); /* CreatePixelShader */
  const uint32_t handle = RD32(out);
  args[0] = handle;
  uint32_t set = d3d8_selftest_call(dev, 88, args, 1);
  args[0] = out;
  d3d8_selftest_call(dev, 89, args, 1);
  const uint32_t bound = RD32(out);
  args[0] = handle;
  const uint32_t gone =
      d3d8_selftest_call(dev, 90, args, 1); /* DeletePixelShader */
  args[0] = out;
  d3d8_selftest_call(dev, 89, args, 1);
  if (hr != D3D_OK || !handle || set != D3D_OK || bound != handle ||
      gone != D3D_OK || RD32(out) != 0) {
    x2_log_info("d3d8 ps selftest: FAILED -- the reflection program: create "
                "0x%08x handle 0x%08x, set 0x%08x, bound 0x%08x, delete "
                "0x%08x, bound after it 0x%08x.\n",
                hr, handle, set, bound, gone, RD32(out));
    fails++;
  }
  WR32(code + 4u, 0x00000040u);
  hr = d3d8_selftest_call(dev, 87, make, 2);
  if (hr != D3DERR_INVALIDCALL || RD32(out) != 0) {
    x2_log_info("d3d8 ps selftest: FAILED -- an unknown program was "
                "accepted: 0x%08x, handle 0x%08x.\n",
                hr, RD32(out));
    fails++;
  }

  x2_log_info(
      "d3d8 ps selftest: %s\n",
      fails ? "FAILED"
            : "PASSED -- handle 0 selects the fixed-function pipeline, and a "
              "handle this host never created is refused");
  return fails;
}

} // namespace x2::d3d8
