#pragma once

#include "gpu_draw.h"

#include <cstdint>

/*
 * D3D format to backend format.
 *
 * Returns 0 for anything this backend does not have, and the CALLER refuses
 * with the D3D name -- rather than substituting a format that "looks close",
 * which produces a texture that samples wrong and gets blamed on the art.
 */
GpuFormat d3d8_gpu_format(uint32_t d3dfmt);
