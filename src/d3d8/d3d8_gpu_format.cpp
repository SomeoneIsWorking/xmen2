#include "d3d8_gpu_format.h"

#include "d3d8_types.h"

GpuFormat d3d8_gpu_format(uint32_t d3dfmt) {
  switch (d3dfmt) {
  case D3DFMT_R8G8B8:
    return GPU_FMT_BGR8;
  case D3DFMT_A8R8G8B8:
  case D3DFMT_X8R8G8B8:
    return GPU_FMT_BGRA8;
  case D3DFMT_DXT1:
    return GPU_FMT_BC1;
  case D3DFMT_DXT2:
  case D3DFMT_DXT3:
    return GPU_FMT_BC2;
  case D3DFMT_DXT4:
  case D3DFMT_DXT5:
    return GPU_FMT_BC3;
  case D3DFMT_R5G6B5:
    return GPU_FMT_R5G6B5;
  case D3DFMT_X1R5G5B5:
    return GPU_FMT_X1R5G5B5;
  case D3DFMT_A1R5G5B5:
    return GPU_FMT_A1R5G5B5;
  case D3DFMT_A4R4G4B4:
    return GPU_FMT_A4R4G4B4;
  case D3DFMT_A8:
    return GPU_FMT_A8;
  default:
    return (GpuFormat)0;
  }
}
