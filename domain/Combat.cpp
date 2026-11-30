#include "Combat.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace tide {
namespace {

std::string sailor(int index) {
    return "航员" + std::to_string(index + 1);
}

int absorb(int damage, int& shield, int& hp) {
    const int blocked = std::min(shield, damage);
    shield -= blocked;
    hp = std::max(0, hp - (damage - blocked));
    return blocked;
}

enum class RelicEffect { Shield, ExtraPoison };
struct RelicRule {
    const char* name;
    RelicTiming timing;
    RelicEffect effect;
    int amount;
};

RelicRule ruleFor(Relic relic) {
    switch (relic) {
    case Relic::LaunchPlate: return {"启航甲片", RelicTiming::BattleStart, RelicEffect::Shield, 3};
    case Relic::SaltPrism: return {"盐晶棱镜", RelicTiming::CardPlayed, RelicEffect::ExtraPoison, 1};
    case Relic::MooringClasp: return {"归港扣", RelicTiming::TurnEnd, RelicEffect::Shield, 2};
    }
    throw std::invalid_argument("未知遗物");
}

}  // namespace

const char* relicName(Relic relic) { return ruleFor(relic).name; }

CardInfo cardInfo(CardKind kind) {
    switch (kind) {
    case CardKind::Lance: return {"探潮矛", "造成 6 点伤害", 1, true};
    case CardKind::Plate: return {"铆钉甲", "获得 5 点护盾", 1, false};
    case CardKind::Spore: return {"盐孢", "施加 3 层中毒", 1, true};
    case CardKind::Crush: return {"盾浪", "造成 4 点伤害，再加自身护盾值（最多加 6）", 1, true};
    case CardKind::Distill: return {"析晶", "消耗最多 3 层毒，造成 3 加每层 5 点伤害", 1, true};
    case CardKind::Harpoon: return {"深潜索", "造成 16 点伤害", 2, true};
    case CardKind::Breakwater: return {"防波舱", "获得 9 点护盾", 1, false};
    case CardKind::Brine: return {"浓盐滴", "施加 5 层中毒", 1, true};
    }
    throw std::invalid_argument("未知卡牌");
}

Combat::Combat(std::vector<Role> roles, Foe foe, std::uint32_t seed,
               std::vector<CardKind> bonus) : random_(seed) {
    if (roles.empty() || roles.size() > 2) throw std::invalid_argument("需要一至两名航员");
    state_.foe = foe;
    switch (foe) {
    case Foe::Skiff: state_.enemyMaxHp = 28; break;
    case Foe::Crab: state_.enemyMaxHp = 34; break;
    case Foe::Beacon: state_.enemyMaxHp = 56; break;
    default: throw std::invalid_argument("未知敌人");
    }
    if (roles.size() == 2) state_.enemyMaxHp = state_.enemyMaxHp * 7 / 4;
    state_.enemyHp = state_.enemyMaxHp;
    state_.round = 1;
    state_.outcome = Outcome::Playing;
    const std::vector<CardKind> keeperDeck{
        CardKind::Lance, CardKind::Lance, CardKind::Lance, CardKind::Lance,
        CardKind::Plate, CardKind::Plate, CardKind::Crush, CardKind::Crush, CardKind::Spore};
    const std::vector<CardKind> distillerDeck{
        CardKind::Lance, CardKind::Lance, CardKind::Lance, CardKind::Plate,
        CardKind::Plate, CardKind::Spore, CardKind::Spore, CardKind::Spore,
        CardKind::Distill, CardKind::Distill};
    int nextUid = 1;
    for (Role role : roles) {
        if (role != Role::Keeper && role != Role::Distiller) throw std::invalid_argument("未知航员");
        Player p{};
        p.role = role;
        p.maxHp = role == Role::Keeper ? 32 : 28;
        p.hp = p.maxHp;
        p.relics = {Relic::LaunchPlate, Relic::SaltPrism, Relic::MooringClasp};
        const auto& deck = role == Role::Keeper ? keeperDeck : distillerDeck;
        for (CardKind kind : deck) p.draw.push_back({nextUid++, kind});
        for (CardKind kind : bonus) {
            cardInfo(kind);
            p.draw.push_back({nextUid++, kind});
        }
        std::shuffle(p.draw.begin(), p.draw.end(), random_);
        state_.players.push_back(std::move(p));
        triggerRelics(static_cast<int>(state_.players.size()) - 1, RelicTiming::BattleStart);
        supply(state_.players.back());
    }
    lockIntent();
}

void Combat::triggerRelics(int actor, RelicTiming timing, bool appliedPoison) {
    Player& p = state_.players[actor];
    // Equipment order breaks ties between relics listening to the same event.
    for (Relic relic : p.relics) {
        const auto rule = ruleFor(relic);
        if (rule.timing != timing) continue;
        const std::string prefix = sailor(actor) + " · " + rule.name;
        switch (rule.effect) {
        case RelicEffect::Shield:
            p.shield += rule.amount;
            state_.log.push_back(prefix + " +" + std::to_string(rule.amount) + " 盾");
            break;
        case RelicEffect::ExtraPoison:
            if (appliedPoison) {
                state_.poison += rule.amount;
                state_.log.push_back(prefix + "：施毒再加 " + std::to_string(rule.amount) + " 层");
            }
            break;
        }
    }
}

void Combat::supply(Player& player) {
    if (state_.round > 1) {
        player.shield = player.role == Role::Keeper ? std::min(3, player.shield) : 0;
        if (player.shield > 0)
            state_.log.push_back("守潮人续盾 " + std::to_string(player.shield));
    }
    player.energy = 3;
    while (player.hand.size() < 5) {
        if (player.draw.empty()) {
            if (player.discard.empty()) break;
            player.draw.swap(player.discard);
            std::shuffle(player.draw.begin(), player.draw.end(), random_);
            state_.log.push_back("弃牌洗入抽牌堆");
        }
        player.hand.push_back(player.draw.back());
        player.draw.pop_back();
    }
}

void Combat::lockIntent() {
    const bool even = state_.round % 2 == 0;
    intentShield_ = 0;
    std::string move;
    if (state_.foe == Foe::Skiff) {
        intentAttack_ = even ? 8 : 5;
        move = even ? "撞舷" : "试探";
    } else if (state_.foe == Foe::Crab) {
        intentAttack_ = even ? 8 : 5;
        intentShield_ = even ? 0 : 5;
        move = even ? "裂钳" : "缩壳";
    } else if (state_.enemyHp * 2 <= state_.enemyMaxHp) {
        intentAttack_ = 11;
        move = "镜核过载";
    } else {
        intentAttack_ = even ? 8 : 6;
        intentShield_ = even ? 0 : 4;
        move = even ? "折光" : "聚焦";
    }
    state_.intent = move + " · 全员受击 " + std::to_string(intentAttack_);
    if (intentShield_) state_.intent += " · 敌方得盾 " + std::to_string(intentShield_);
    state_.log.push_back("第" + std::to_string(state_.round) + "轮意图：" + state_.intent);
}

std::string Combat::validateActor(int actor) const {
    if (state_.outcome != Outcome::Playing) return "战斗已结束";
    if (actor < 0 || actor >= static_cast<int>(state_.players.size())) return "未知航员";
    if (state_.players[actor].hp == 0) return "该航员已倒下";
    if (actor != state_.active) return "尚未轮到你行动";
    return {};
}

void Combat::hitEnemy(int damage) {
    const int blocked = absorb(damage, state_.enemyShield, state_.enemyHp);
    state_.log.push_back("敌盾抵挡 " + std::to_string(blocked) +
                         "，穿盾伤害 " + std::to_string(damage - blocked));
}

void Combat::checkVictory() {
    if (state_.enemyHp == 0) {
        state_.outcome = Outcome::Won;
        state_.log.push_back("敌人失去动力，战斗胜利");
    }
}

std::string Combat::play(int actor, int uid, int target) {
    const auto error = validateActor(actor);
    if (!error.empty()) return error;
    Player& p = state_.players[actor];
    const auto it = std::find_if(p.hand.begin(), p.hand.end(),
                                 [uid](const Card& card) { return card.uid == uid; });
    if (it == p.hand.end()) return "手中没有这张牌";
    const Card card = *it;
    const CardInfo info = cardInfo(card.kind);
    if (p.energy < info.cost) return "能量不足";
    if (target != (info.enemyTarget ? -1 : actor)) return "目标与卡牌不符";

    p.energy -= info.cost;
    p.hand.erase(it);
    p.discard.push_back(card);
    state_.log.push_back(sailor(actor) + " · " + info.name + "（-" + std::to_string(info.cost) + " 能量）");
    bool appliedPoison = false;
    switch (card.kind) {
    case CardKind::Lance: hitEnemy(6); break;
    case CardKind::Harpoon: hitEnemy(16); break;
    case CardKind::Plate:
    case CardKind::Breakwater: {
        const int gained = card.kind == CardKind::Plate ? 5 : 9;
        p.shield += gained;
        state_.log.push_back("获得 " + std::to_string(gained) + " 盾");
        break;
    }
    case CardKind::Crush: hitEnemy(4 + std::min(6, p.shield)); break;
    case CardKind::Distill: {
        const int spent = std::min(3, state_.poison);
        state_.poison -= spent;
        state_.log.push_back("析出 " + std::to_string(spent) + " 层毒");
        hitEnemy(3 + 5 * spent);
        break;
    }
    case CardKind::Spore:
    case CardKind::Brine: {
        const int gained = card.kind == CardKind::Spore ? 3 : 5;
        state_.poison += gained;
        state_.log.push_back("施加 " + std::to_string(gained) + " 层中毒");
        appliedPoison = true;
        break;
    }
    }
    triggerRelics(actor, RelicTiming::CardPlayed, appliedPoison);
    checkVictory();
    return {};
}

std::string Combat::end(int actor) {
    const auto error = validateActor(actor);
    if (!error.empty()) return error;
    Player& p = state_.players[actor];
    p.discard.insert(p.discard.end(), p.hand.begin(), p.hand.end());
    p.hand.clear();
    p.energy = 0;
    state_.log.push_back(sailor(actor) + " 结束行动");
    triggerRelics(actor, RelicTiming::TurnEnd);
    for (int next = actor + 1; next < static_cast<int>(state_.players.size()); ++next) {
        if (state_.players[next].hp > 0) {
            state_.active = next;
            return {};
        }
    }
    enemyPhase();
    return {};
}

void Combat::enemyPhase() {
    if (state_.poison > 0) {
        state_.enemyHp = std::max(0, state_.enemyHp - state_.poison);
        state_.log.push_back("中毒绕盾造成 " + std::to_string(state_.poison) + " 伤害");
        --state_.poison;
        state_.log.push_back("中毒衰减为 " + std::to_string(state_.poison) + " 层");
        checkVictory();
        if (state_.outcome != Outcome::Playing) return;
    }
    state_.enemyShield = intentShield_;
    state_.log.push_back("敌方执行：" + state_.intent);
    int firstAlive = -1;
    for (int i = 0; i < static_cast<int>(state_.players.size()); ++i) {
        Player& p = state_.players[i];
        if (p.hp == 0) continue;
        const int blocked = absorb(intentAttack_, p.shield, p.hp);
        state_.log.push_back(sailor(i) + " 抵挡 " + std::to_string(blocked) +
                             "，剩余生命 " + std::to_string(p.hp));
        if (p.hp == 0) state_.log.push_back(sailor(i) + " 倒下");
        else if (firstAlive < 0) firstAlive = i;
    }
    if (firstAlive < 0) {
        state_.outcome = Outcome::Lost;
        state_.log.push_back("全体倒下，战斗失败");
        return;
    }
    ++state_.round;
    state_.active = firstAlive;
    for (Player& p : state_.players) if (p.hp > 0) supply(p);
    lockIntent();
}

}  // namespace tide
