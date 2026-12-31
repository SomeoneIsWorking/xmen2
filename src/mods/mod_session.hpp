#ifndef X2_MOD_SESSION_HPP
#define X2_MOD_SESSION_HPP

#include "hero_entries.hpp"

#include <functional>
#include <optional>
#include <string>
#include <vector>

/* The mods the game plays with. A change on the Mods page counts from the next
   game that is started or loaded, or, when no hero comes or goes, the next
   level. */
namespace x2::mods {

/* The folder of the library. */
std::string mods_folder();

/* The host file a mod gives for `place`, a path in the install in small
   letters, or null. A mod's English file counts for every language that
   neither the mod nor the install has the file in. */
const char *mod_file(const std::string &place,
                     const std::function<bool()> &in_install);

/* The library was changed. */
void mods_changed();
/* A game is about to be started or loaded, and every change counts from here.
   True when the list of heroes is another one now. */
bool mods_game_begins();
/* Whether a change waits for that. */
bool mods_wait();
/* From the next game that begins it is played with these mods in this order,
   whichever are on; none for the player's own choice again. */
void mods_play(std::optional<std::vector<std::string>> names);
/* The mods the game is played with now, in the order they count. */
std::vector<std::string> mods_names_in_play();
/* Whether all of them are still in the folder. */
bool mods_there(const std::vector<std::string> &names);
/* The game loads a level: a change counts that adds and takes away no hero. */
void mods_level_loads();
/* Another number after each change that came to count. */
unsigned mods_in_play();

/* Whether a mod that is on adds heroes or changes them. */
bool mods_add_heroes();
/* data/herostat and the packages of portraits with them in. `there` tells
   whether the install has a file. */
std::optional<Node> with_mod_heroes(const Node &retail, const FileThere &there,
                                    std::string *why);
std::optional<Node> with_mod_portraits(const Node &retail, std::string *why);
/* The unlock number of an added hero, who is always there to choose. The game
   numbers the heroes by their place in the list, from 1. */
bool mod_hero_unlocked(int id);
/* Of the hero who took the place of the stand-in nobody plays; 0 when none
   did. */
int mod_hero_added();
/* How many come behind the game's heroes, and their list. While they are read,
   it is what data/herostat opens. */
std::size_t mods_more_heroes();
std::optional<Node> with_more_heroes(const Node &retail, std::string *why);
void mods_read_more_heroes(bool now);
bool mods_more_heroes_read();

/* What the player should know of this run's mods; empty when all is well. */
std::string mods_trouble();

/* The game came as far as its menu or a level, so the mods let it start. */
void mods_let_it_start();

} // namespace x2::mods

#endif
