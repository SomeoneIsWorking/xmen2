#pragma once

#include <string>

namespace x2::native {

/* Where the port keeps what is its own, such as mods: beside the saves, or on
 * Android, where those can lie in a document tree, in the app's folder. */
std::string user_data_folder();

/* Keep the port's files in the folder RecompLauncher names, when it does; one
 * with no saves starts from a copy of the player's own.
 * On Windows a folder still without saves gets a copy of the original game's.
 * Returns 0 when it names one that is not an absolute path. */
int user_data_follow_launcher();

/* A package's recordings and live-session file go with its user data, not its
 * working directory. */
void user_data_place_artifacts();

} // namespace x2::native
