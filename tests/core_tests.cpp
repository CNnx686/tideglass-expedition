#include "../domain/Combat.h"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <set>
#include <sstream>
#include <stdexcept>

namespace {
using namespace tide;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int findCard(const Player& p, CardKind kind) {
    for (Card card : p.hand) if (card.kind == kind) return card.uid;
    return -1;
}

int countCard(const Player& p, CardKind kind) {
    int count = 0;
    for (auto pile : {&p.hand, &p.draw, &p.discard})
        for (Card card : *pile) if (card.kind == kind) ++count;
    return count;
}

std::string snapshot(const Combat& game) {
    const State& s = game.state();
    std::ostringstream out;
    out << s.round << ',' << s.active << ',' << static_cast<int>(s.foe) << ','
        << s.enemyHp << ',' << s.enemyMaxHp << ',' << s.enemyShield << ',' << s.poison
        << ',' << static_cast<int>(s.outcome) << ',' << s.intent;
    for (const Player& p : s.players) {
        out << '/' << static_cast<int>(p.role) << ',' << p.hp << ',' << p.maxHp << ','
            << p.shield << ',' << p.energy;
        for (Relic relic : p.relics) out << '#' << static_cast<int>(relic);
        for (auto pile : {&p.hand, &p.draw, &p.discard}) {
            out << '|';
            for (Card card : *pile) out << card.uid << ':' << static_cast<int>(card.kind) << ',';
        }
    }
    for (const auto& line : s.log) out << '/' << line;
    return out.str();
}

void checkOwnership(const Combat& game) {
    std::set<int> unique;
    for (const Player& p : game.state().players)
        for (auto pile : {&p.hand, &p.draw, &p.discard})
            for (Card c : *pile) require(unique.insert(c.uid).second, "card duplicated across piles");
}

void playKind(Combat& game, CardKind kind) {
    int actor = game.state().active;
    int uid = findCard(game.state().players[actor], kind);
    require(uid != -1, "scenario requires a missing card");
    require(game.play(actor, uid, cardInfo(kind).enemyTarget ? -1 : actor).empty(), "valid card refused");
}

template<typename Predicate>
Combat scenario(Role role, Foe foe, std::vector<CardKind> bonus, Predicate ready) {
    for (unsigned seed = 0; seed < 2000; ++seed) {
        Combat game({role}, foe, seed, bonus);
        if (ready(game)) return game;
    }
    throw std::runtime_error("no seed for scenario");
}

void invalidCommandsAndShuffle() {
    Combat game({Role::Keeper, Role::Distiller}, Foe::Beacon, 612);
    const auto& s = game.state();
    const std::vector<Relic> loadout{Relic::LaunchPlate, Relic::SaltPrism, Relic::MooringClasp};
    for (const Player& p : s.players)
        require(p.relics == loadout, "expected all three relics in fixed slot order");
    require(s.log[0].find(relicName(loadout.front())) != std::string::npos &&
            s.log[1].find(relicName(loadout.front())) != std::string::npos, "start relic missing on either sailor");
    auto previous = snapshot(game);
    require(!game.end(1).empty() && !game.end(-1).empty(), "invalid actor accepted");
    require(!game.play(0, s.players[1].hand[0].uid, -1).empty(), "foreign card accepted");
    auto c = s.players[0].hand[0];
    require(!game.play(0, c.uid, cardInfo(c.kind).enemyTarget ? 0 : -1).empty(), "invalid target accepted");
    require(!game.play(0, -1, -1).empty() && !game.play(99, c.uid, -1).empty(), "bad id accepted");
    require(snapshot(game) == previous, "rejection mutated state");
    for (int i = 0; i < 3; ++i) {
        c = s.players[0].hand[0];
        require(game.play(0, c.uid, cardInfo(c.kind).enemyTarget ? -1 : 0).empty(), "cost-one card failed");
    }
    c = s.players[0].hand[0];
    previous = snapshot(game);
    require(!game.play(0, c.uid, cardInfo(c.kind).enemyTarget ? -1 : 0).empty(), "overspend accepted");
    require(snapshot(game) == previous, "energy refusal mutated state");
    require(game.end(0).empty() && s.active == 1 && s.round == 1, "end prematurely ran enemy stage");
    require(s.log[s.log.size()-2].find("结束行动") != std::string::npos &&
            s.log.back().find(relicName(Relic::MooringClasp)) != std::string::npos,
            "end-turn relic failed to follow base effect before next sailor");
    require(s.players[0].hand.empty() && s.players[0].discard.size() == 5, "end failed to discard hand");
    require(game.end(1).empty() && s.round == 2 && s.active == 0, "next round not supplied");
    const auto& p = s.players[0];
    require(p.hand.size() == 5 && p.draw.size() == 4 && p.discard.empty() && p.energy == 3,
            "reshuffle or energy refill incorrect");
    checkOwnership(game);
}

void shieldAndPoison() {
    for (Role role : {Role::Keeper, Role::Distiller}) {
        Combat game = scenario(role, Foe::Skiff, {}, [](const Combat& g) {
            return findCard(g.state().players[0], CardKind::Plate) != -1;
        });
        const auto& p = game.state().players[0];
        require(p.shield == 3, "start relic missing");
        playKind(game, CardKind::Plate);
        require(game.end(0).empty(), "end failed");
        require(p.shield == (role == Role::Keeper ? 3 : 0) && p.hp == p.maxHp, "shield carry incorrect");
    }
    Combat combo = scenario(Role::Distiller, Foe::Beacon, {}, [](const Combat& g) {
        const Player& p = g.state().players[0];
        return findCard(p, CardKind::Spore) != -1 && findCard(p, CardKind::Distill) != -1;
    });
    playKind(combo, CardKind::Spore);
    require(combo.state().poison == 4, "poison-card relic missing");
    const auto& log = combo.state().log;
    require(log[log.size()-2].find("施加") != std::string::npos &&
            log.back().find("盐晶棱镜") != std::string::npos, "relic ran before base effect");
    playKind(combo, CardKind::Distill);
    require(combo.state().poison == 1 && combo.state().enemyHp == 38, "distill damage incorrect");

    for (unsigned seed = 0; ; ++seed) {
        require(seed < 2000, "shield test scenario not found");
        Combat shield({Role::Distiller}, Foe::Crab, seed);
        shield.end(0);
        const auto& s = shield.state();
        if (findCard(s.players[0], CardKind::Lance) == -1 ||
            findCard(s.players[0], CardKind::Spore) == -1) continue;
        require(s.enemyShield == 5, "enemy intent failed to apply shield");
        playKind(shield, CardKind::Spore);
        Combat poison = shield;
        poison.end(0);
        require(poison.state().enemyHp == 30 && poison.state().poison == 3, "poison failed to bypass shield");
        playKind(shield, CardKind::Lance);
        require(s.enemyShield == 0 && s.enemyHp == 33, "direct damage failed to consume shield first");
        break;
    }

    Combat lethal = scenario(Role::Keeper, Foe::Skiff, std::vector<CardKind>(12, CardKind::Brine),
        [](const Combat& g) {
            const auto& hand = g.state().players[0].hand;
            return std::count_if(hand.begin(), hand.end(), [](Card c){ return c.kind == CardKind::Brine; }) >= 3;
        });
    for (int i = 0; i < 3; ++i) playKind(lethal, CardKind::Brine);
    lethal.end(0);
    int hp = lethal.state().players[0].hp;
    auto turnStart = lethal.state().log.size();
    lethal.end(0);
    require(lethal.state().outcome == Outcome::Won && lethal.state().players[0].hp == hp, "lethal poison failed");
    for (auto i = turnStart; i < lethal.state().log.size(); ++i)
        require(lethal.state().log[i].find("敌方执行") == std::string::npos, "dead enemy executed intent");
}

void intentAndDefeat() {
    Combat game = scenario(Role::Distiller, Foe::Beacon, {CardKind::Brine}, [](const Combat& g) {
        const auto& p = g.state().players[0];
        return findCard(p, CardKind::Brine) != -1 &&
            std::count_if(p.hand.begin(), p.hand.end(), [](Card c){ return c.kind == CardKind::Distill; }) == 2;
    });
    auto intent = game.state().intent;
    playKind(game, CardKind::Brine);
    playKind(game, CardKind::Distill);
    playKind(game, CardKind::Distill);
    require(game.state().enemyHp == 20 && game.state().intent == intent, "intent changed mid-round");
    game.end(0);
    require(game.state().intent.find("11") != std::string::npos, "low-health boss failed to adapt");

    Combat crew({Role::Keeper, Role::Distiller}, Foe::Beacon, 7);
    bool survivedAlone = false;
    while (crew.state().outcome == Outcome::Playing) {
        const auto& s = crew.state();
        if (s.players[1].hp == 0) {
            survivedAlone = true;
            auto before = snapshot(crew);
            require(!crew.end(1).empty() && snapshot(crew) == before, "dead player accepted");
            require(s.active == 0, "active player dead");
        }
        require(s.round < 100 && crew.end(s.active).empty(), "infinite or invalid round");
    }
    require(survivedAlone && crew.state().outcome == Outcome::Lost, "party-loss handling incorrect");
    auto before = snapshot(crew);
    require(!crew.play(0, 1, -1).empty() && !crew.end(0).empty() && snapshot(crew) == before,
            "terminal state accepted commands");
}

int priority(CardKind c, const State& s) {
    switch (c) {
    case CardKind::Distill: return s.poison >= 3 ? 25 : 3;
    case CardKind::Brine: return 21;
    case CardKind::Spore: return s.poison < 5 ? 16 : 8;
    case CardKind::Crush: return 4 + std::min(s.players[s.active].shield, 6);
    case CardKind::Lance: return 6;
    case CardKind::Harpoon: return 12;
    case CardKind::Breakwater: return 2;
    case CardKind::Plate: return 1;
    }
    return 0;
}

void finishBattle(Combat& game) {
    while (game.state().outcome == Outcome::Playing) {
        const auto& s = game.state();
        const Player& p = s.players[s.active];
        require(s.round < 100, "simulation timed out");
        int best = -1;
        for (int i = 0; i < static_cast<int>(p.hand.size()); ++i) {
            if (cardInfo(p.hand[i].kind).cost > p.energy) continue;
            if (best < 0 || priority(p.hand[i].kind, s) > priority(p.hand[best].kind, s)) best = i;
        }
        if (best < 0) require(game.end(s.active).empty(), "simulation could not end");
        else playKind(game, p.hand[best].kind);
        checkOwnership(game);
    }
    require(game.state().outcome == Outcome::Won, "sample route not winnable");
}

void campaignMatrixAndReplay() {
    for (unsigned seed = 1; seed <= 10; ++seed) {
        for (Role role : {Role::Keeper, Role::Distiller}) {
            for (Foe route : {Foe::Skiff, Foe::Crab}) {
                Combat first({role}, route, seed);
                finishBattle(first);
                for (CardKind reward : {CardKind::Harpoon, CardKind::Breakwater, CardKind::Brine}) {
                    Combat boss({role}, Foe::Beacon, seed + 1, {reward});
                    require(countCard(boss.state().players[0], reward) == 1, "reward missing from deck");
                    finishBattle(boss);
                }
            }
        }
    }
    Combat host({Role::Keeper, Role::Distiller}, Foe::Beacon, 0x1234);
    Combat join({Role::Keeper, Role::Distiller}, Foe::Beacon, 0x1234);
    finishBattle(host);
    finishBattle(join);
    require(snapshot(host) == snapshot(join), "same-seed game histories diverged");
}
}  // namespace

int main() {
    try {
        invalidCommandsAndShuffle();
        shieldAndPoison();
        intentAndDefeat();
        campaignMatrixAndReplay();
        std::cout << "Passed core scenarios, 40 route wins, 120 rewarded boss wins and two-peer replay.\n";
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
