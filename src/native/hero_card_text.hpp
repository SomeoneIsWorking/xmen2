#ifndef X2_HERO_CARD_TEXT_HPP
#define X2_HERO_CARD_TEXT_HPP

#include <cstdint>

/* The words on a team menu hero card (CMenuItemCharSummary's draw,
   FUN_005bdf50), set for the console's taller font: with the port's they stand
   away from the line or bar under them (docs/issues/0279). */
namespace x2::native {

/* How far down, in the scene's units, the line submitted by the call that
   returns to `caller` moves; 0 for any other text. */
constexpr std::int32_t hero_card_text_drop(std::uint32_t caller) {
  constexpr std::int32_t kName = 5, kGauge = 6;
  switch (caller) {
  case 0x005be161u: /* the name */
  case 0x005be1cdu: /* the level beside it */
    return kName;
  case 0x005be2cfu: /* Health, or the price of a revival */
  case 0x005be33au: /* Energy */
    return kGauge;
  default:
    return 0;
  }
}

} // namespace x2::native

#endif
