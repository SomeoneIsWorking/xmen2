/* save_adoption.h -- a new save folder starts from the player's own saves. */
#pragma once

#include <filesystem>
#include <string>

namespace x2::save {

enum class SaveAdoption {
  Kept,    /* `folder` has saves already, or `own` has none */
  Adopted, /* `folder` now holds a copy of `own` */
  Failed,  /* `why` says what stopped it; `folder` is as it was */
};

/* When `folder` holds no save, fills it with a copy of `own`, the folder the
   player's saves are in. A file `folder` already has is kept, `own` is only
   read, and `folder` changes in one step once the whole copy is made, so a
   stopped start leaves nothing half copied and the next one begins again. */
SaveAdoption save_adopt(const std::filesystem::path &own,
                        const std::filesystem::path &folder, std::string *why);

} // namespace x2::save
