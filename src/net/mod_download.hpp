#ifndef X2_MOD_DOWNLOAD_HPP
#define X2_MOD_DOWNLOAD_HPP

#include "mod_share_protocol.hpp"
#include "piece_window.hpp"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

/* Things fetched by the digest of their content into a folder, each a file
   named by its digest (plan 286). One that is there already is not asked for,
   so a download that broke off goes on where it was. No network here: `due`
   says what to ask for, `came` takes what arrived. */
namespace x2::net {

struct Wanted {
  mods::Digest what{};
  std::uint64_t size = 0u;
};

class ModDownload {
public:
  ModDownload(std::filesystem::path folder, const std::vector<Wanted> &wanted);

  std::vector<mod_share::Get> due(double now);
  void came(const mod_share::Piece &piece, double now);
  /* The other side does not have it, or no longer gives it. */
  void gone(const mods::Digest &what);

  bool complete() const { return failure_.empty() && left_ == 0u; }
  /* Why it cannot go on, for the player; empty while it can. */
  const std::string &failure() const { return failure_; }
  std::uint64_t bytes() const { return bytes_; }
  std::uint64_t total() const { return total_; }

  /* Where a complete one is. */
  static std::filesystem::path place(const std::filesystem::path &folder,
                                     const mods::Digest &what);

private:
  struct Thing {
    mods::Digest what{};
    std::uint64_t size = 0u;
    std::uint64_t first = 0u; /* its first piece's number */
    std::uint64_t pieces = 0u;
    std::uint64_t come = 0u;
    bool spoiled = false;
    std::fstream file;
  };

  std::filesystem::path part(const Thing &thing) const;
  Thing *holding(std::uint64_t piece);
  void finish(Thing &thing);

  std::filesystem::path folder_;
  std::vector<Thing> things_;
  std::map<mods::Digest, std::size_t> at_;
  std::size_t left_ = 0u;
  std::uint64_t bytes_ = 0u;
  std::uint64_t total_ = 0u;
  std::string failure_;
  PieceWindow window_{0u};
  double began_ = -1.0;
};

} // namespace x2::net

#endif
