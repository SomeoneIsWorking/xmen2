#pragma once

namespace x2::native {

/* First-run gate for main(): when this is the packaged product route and
 * GAME_PC_DIR is neither configured nor already in the environment, use the
 * remembered installation or ask for one (the setup screen on desktop, the
 * setup activity's source on Android) and publish it into GAME_PC_DIR.
 * An `install_dir` given on the command line (a launcher's pick) must hold
 * XMen2.exe itself; it is published without being remembered.
 * Returns 0 to continue, 1 if the player selected nothing (caller exits 0),
 * 2 on a publish error (caller exits 1), kInstallRefused when `install_dir` is
 * not a usable installation (caller exits with it). Any other launch shape
 * returns 0. */
inline constexpr int kInstallRefused = 3;
int install_setup_resolve_env(int appimage_product, const char *install_dir);

} // namespace x2::native
