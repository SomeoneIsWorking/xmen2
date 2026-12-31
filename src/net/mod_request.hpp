#ifndef X2_MOD_REQUEST_HPP
#define X2_MOD_REQUEST_HPP

#include "../mods/mod_manifest.hpp"
#include "mod_download.hpp"

#include <array>
#include <optional>
#include <span>
#include <string>
#include <vector>

/* What a friend's mods are asked for with: the player's yes first, then only
   what the question said (plan 286). */
namespace x2::net::mod_request {

/* The question's entries; every other answer, or none, is no. */
inline constexpr int kYes = 0;
inline constexpr int kNo = 1;
inline const std::array<std::string, 2> kAnswers{"Copy and join",
                                                 "Do not join"};

/* Names whose mods they are, the mods and their size. */
std::string question(const std::string &host, const mods::ModSet &missing);

/* The first things to fetch, the lists of the mods' files; none without a
   yes. */
std::vector<Wanted> lists(const mods::ModSet &missing, int answer);

/* The files, when the lists hold what the question said and no more files than
   one mod may have; otherwise none. */
std::optional<std::vector<Wanted>>
files(const mods::ModSet &missing, std::span<const mods::Manifest> manifests);

} // namespace x2::net::mod_request

#endif
