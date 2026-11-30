#pragma once

#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace tide {

enum class Role { Keeper, Distiller };
enum class Foe { Skiff, Crab, Beacon };
enum class Outcome { Playing, Won, Lost };
enum class CardKind { Lance, Plate, Spore, Crush, Distill, Harpoon, Breakwater, Brine };

enum class Relic { LaunchPlate, SaltPrism, MooringClasp };
enum class RelicTiming { BattleStart, CardPlayed, TurnEnd };

const char* relicName(Relic relic);

struct Card {
    int uid;
    CardKind kind;
};

struct CardInfo {
    std::string name, description;
    int cost;
    bool enemyTarget;
};

CardInfo cardInfo(CardKind kind);

struct Player {
    Role role;
    int hp, maxHp, shield, energy;
    std::vector<Card> hand, draw, discard;
    std::vector<Relic> relics;
};

struct State {
    std::vector<Player> players;
    Foe foe;
    int enemyHp, enemyMaxHp, enemyShield, poison, active, round;
    Outcome outcome;
    std::string intent;
    std::vector<std::string> log;
};

class Combat {
public:
    Combat(std::vector<Role> roles, Foe foe, std::uint32_t seed,
           std::vector<CardKind> bonus = {});
    const State& state() const { return state_; }
    std::string play(int actor, int uid, int target);
    std::string end(int actor);

private:
    State state_{};
    std::mt19937 random_;
    int intentAttack_ = 0;
    int intentShield_ = 0;
    void supply(Player& player);
    void triggerRelics(int actor, RelicTiming timing, bool appliedPoison = false);
    void lockIntent();
    void enemyPhase();
    void hitEnemy(int damage);
    void checkVictory();
    std::string validateActor(int actor) const;
};

}  // namespace tide
