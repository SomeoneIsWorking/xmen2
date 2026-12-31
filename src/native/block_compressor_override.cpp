/*
 * The picture compressor of the two D3DX copies in the game, answered by
 * block_compressor.cpp: libIGGfx.dll makes the smaller levels of its textures
 * with one, XMen2.exe carries the other.
 *
 *   cdecl HRESULT encode(uint8_t *out, const float pixels[16][4])
 *
 * The guest's bodies hold up to six values on the x87 stack and give wrong
 * colours when earlier code has left some there (docs/issues/0309); these do
 * not use it. EAX is 0, and the x87 registers and control word are as before.
 */
#include "block_compressor.hpp"

#include "guest_memory.h"
#include "libiggfx_symbols.hpp"
#include "x86rt.h"
#include "x86rt_native.h"
#include "xmen2_symbols.hpp"

#include <array>
#include <cstdint>
#include <cstring>

namespace x2::native {
namespace {

namespace iggfx = x2::symbols::libiggfx;
namespace exe = x2::symbols::xmen2;

template <void (*Compress)(const BlockPixels &, std::uint8_t *),
          std::size_t Bytes>
void encode(CPU *C) {
  const std::uint32_t esp = C->reg[kX86pEsp];
  BlockPixels pixels;
  std::memcpy(pixels.data(), guest_memory_as<const float>(RD32(esp + 8u)),
              sizeof pixels);
  std::array<std::uint8_t, Bytes> block;
  Compress(pixels, block.data());
  std::memcpy(guest_memory_as<std::uint8_t>(RD32(esp + 4u)), block.data(),
              Bytes);
  C->reg[kX86pEax] = 0u;
  C->reg[kX86pEsp] = esp + 4u;
}

__attribute__((constructor)) void block_compressor_register() {
  constexpr auto dxt1 = encode<compress_dxt1, 8u>;
  constexpr auto dxt3 = encode<compress_dxt3, 16u>;
  constexpr auto dxt5 = encode<compress_dxt5, 16u>;
  x86_register_override("libIGGfx.dll", iggfx::d3dx_encode_dxt1, dxt1);
  x86_register_override("libIGGfx.dll", iggfx::d3dx_encode_dxt3, dxt3);
  x86_register_override("libIGGfx.dll", iggfx::d3dx_encode_dxt5, dxt5);
  x86_register_override("XMen2.exe", exe::d3dx_encode_dxt1, dxt1);
  x86_register_override("XMen2.exe", exe::d3dx_encode_dxt3, dxt3);
  x86_register_override("XMen2.exe", exe::d3dx_encode_dxt5, dxt5);
}

} // namespace
} // namespace x2::native
