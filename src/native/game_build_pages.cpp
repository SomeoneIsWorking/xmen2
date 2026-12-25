#include "game_build.h"

namespace x2::native {

/* XMen2.exe of the 2005 PC release, CRC32 38335BCF. */
const GameCodePage kGameCodePages[kGameCodePageCount] = {
    {0x00014000U, 0xe7053af9U}, {0x0003b000U, 0xa6c6770fU},
    {0x00063000U, 0x01ae031eU}, {0x0008b000U, 0xa1190acbU},
    {0x000b3000U, 0x208a9152U}, {0x000db000U, 0xb51fa475U},
    {0x00102000U, 0x9337c52aU}, {0x0012a000U, 0xe8088962U},
    {0x00152000U, 0x81f31ac5U}, {0x0017a000U, 0x3c851340U},
    {0x001a2000U, 0xd524a3b7U}, {0x001c9000U, 0xd5fe1534U},
    {0x001f1000U, 0xc377db51U}, {0x00219000U, 0x286105e1U},
    {0x00241000U, 0xd20dad16U}, {0x00269000U, 0x229d344cU},
};

} // namespace x2::native
