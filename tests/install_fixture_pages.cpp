#include "install_fixture.hpp"

namespace x2::native {
namespace {
constexpr GameCodePage page(std::size_t index) {
  const auto bytes = install_fixture::code_page(index);
  return {.rva = static_cast<std::uint32_t>(install_fixture::kCodeRva +
                                            index * kGameCodePageSize),
          .crc32 = crc32_of(bytes.data(), bytes.size())};
}
} // namespace

const GameCodePage kGameCodePages[kGameCodePageCount] = {
    page(0),  page(1),  page(2),  page(3), page(4),  page(5),
    page(6),  page(7),  page(8),  page(9), page(10), page(11),
    page(12), page(13), page(14), page(15)};

} // namespace x2::native
