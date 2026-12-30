/* What a machine announces on the LAN, and how long it is remembered. */
#include "../src/net/lan_presence_policy.hpp"

#include <cstdio>

namespace {

namespace presence = x2::net::presence;

int failures = 0;

void check(const char *what, bool ok) {
  if (!ok) {
    std::printf("FAIL: %s\n", what);
    failures++;
  }
}

presence::LocalFacts playing(const char *map) {
  presence::LocalFacts facts;
  facts.map = map;
  return facts;
}

std::optional<presence::Phase> phase_of(const presence::LocalFacts &facts) {
  const auto announce = presence::local_announce(facts, "pc");
  if (!announce) {
    return std::nullopt;
  }
  return announce->phase;
}

} // namespace

int main() {
  using presence::Phase;
  check("an act map is a campaign",
        presence::is_campaign_map("act2/savage/savage1"));
  check("case does not matter", presence::is_campaign_map("Act1/Hq/hq1"));
  check("a briefing is a campaign",
        presence::is_campaign_map("briefing/briefing3_10"));
  check("the front end is not",
        !presence::is_campaign_map("menu/main_back") &&
            presence::is_front_end_map("menu/main_back"));
  check("the Danger Room is played in",
        !presence::is_front_end_map("dangerroom/dr1"));
  check("the boot map is not", !presence::is_campaign_map("main"));
  check("the Danger Room is not", !presence::is_campaign_map("dr/dr1"));
  check("a bonus map is not", !presence::is_campaign_map("bonus/b1"));
  check("no map is not", !presence::is_campaign_map(""));

  check("single player announces Playing",
        phase_of(playing("act1/a/a1")) == Phase::Playing);
  check("the front end announces nothing",
        !phase_of(playing("menu/main_back")));
  auto facts = playing("act1/a/a1");
  facts.directing = true;
  check("a re-form in progress announces nothing", !phase_of(facts));
  facts.hosting_lobby = true;
  facts.map = "menu/main_back";
  facts.session_players = 2u;
  const auto lobby = presence::local_announce(facts, "pc");
  check("a waiting lobby announces Lobby with its players",
        lobby && lobby->phase == Phase::Lobby && lobby->players == 2u);
  facts = playing("act1/a/a1");
  facts.session_players = 3u;
  check("a hosted game announces NetworkGame",
        phase_of(facts) == Phase::NetworkGame);
  facts.client = true;
  check("a client announces nothing", !phase_of(facts));

  presence::PeerTable table;
  const presence::Announce first{Phase::Playing, 1u, "one"};
  check("a new peer changes the list", table.heard(1u, first, 0.0));
  check("the same announce does not", !table.heard(1u, first, 1.0));
  check("a second peer changes it",
        table.heard(2u, {Phase::Lobby, 2u, "two"}, 1.5));
  check("peers stay in the order first heard",
        table.peers().size() == 2u && table.peers()[0].instance == 1u);
  check("a phase change changes it",
        table.heard(1u, {Phase::Lobby, 2u, "one"}, 2.0));
  check("a peer within its expiry stays",
        !table.expire(1.5 + presence::PeerTable::kExpirySeconds));
  check("a silent peer expires",
        table.expire(1.6 + presence::PeerTable::kExpirySeconds) &&
            table.peers().size() == 1u && table.find(1u) && !table.find(2u));
  /* One machine naming itself a million ways. */
  for (uint64_t sender = 100u; sender < 1000000u; sender++) {
    table.heard(sender, first, 5.0);
  }
  check("invented senders do not grow the list for ever",
        table.peers().size() == presence::PeerTable::kMaxPeers &&
            table.find(1u));

  /* A client's session emptied mid-level. */
  {
    const presence::SessionEnd left_behind{"act2/savage/savage1", true, true,
                                           false, false};
    check("a client left behind in a level follows its host",
          presence::should_follow_host(left_behind));
    presence::SessionEnd end = left_behind;
    end.left_by_choice = true;
    check("a player who chose to quit does not rejoin",
          !presence::should_follow_host(end));
    end = left_behind;
    end.client = false;
    check("a host has nobody to follow", !presence::should_follow_host(end));
    end = left_behind;
    end.knows_host = false;
    check("an unknown host cannot be followed",
          !presence::should_follow_host(end));
    end = left_behind;
    end.busy = true;
    check("a machine already waiting or directing is not redirected",
          !presence::should_follow_host(end));
    end = left_behind;
    end.map = "menu/main_back";
    check("a session that ended off a campaign map is not followed",
          !presence::should_follow_host(end));
  }

  /* Two players who met by code. */
  {
    check("a machine at its menus goes into its friend's game",
          presence::should_join_friend({true, false, false, false}));
    check("one without a friend goes nowhere",
          !presence::should_join_friend({false, false, false, false}));
    check("one that plays stays in its game",
          !presence::should_join_friend({true, true, false, false}));
    check("one in a lobby stays there",
          !presence::should_join_friend({true, false, true, false}));
    check("one that joins already is not sent again",
          !presence::should_join_friend({true, false, false, true}));
    presence::PeerTable met;
    met.heard(1u, first, 0.0);
    met.heard(2u, first, 0.0, true);
    check("a friend's game is told from the LAN's",
          !met.find(1u)->is_friend && met.find(2u)->is_friend);
  }

  {
    using presence::FriendVersion;
    const uint8_t newer = presence::kVersion + 1u;
    check("a friend heard in this version can play",
          presence::friend_version({0.0, true, {}}, 100.0) ==
              FriendVersion::Same);
    check("a friend just met is given time to speak",
          presence::friend_version({0.0, false, {}}, 5.0) ==
              FriendVersion::Same);
    check("one that stays silent is older",
          presence::friend_version({0.0, false, {}}, 20.0) ==
              FriendVersion::Older);
    check("one heard in another version is told apart",
          presence::friend_version({0.0, false, uint8_t{1}}, 1.0) ==
                  FriendVersion::Older &&
              presence::friend_version({0.0, false, newer}, 1.0) ==
                  FriendVersion::Newer);
  }

  if (failures) {
    std::printf("%d failure(s)\n", failures);
    return 1;
  }
  std::printf("lan presence policy: ok\n");
  return 0;
}
