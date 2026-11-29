#include "Atlas.h"
#include "domain/Combat.h"
#include "net/Room.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace cocos2d;
using namespace tide;
using namespace atlas;

namespace {
enum class Page { Port, Crew, Route, Clash, Reward, Result, Radio, Lobby, Journal, Guide };
using Action = std::function<void()>;
struct Hit {
    Rect rect;
    Action action;
};
const std::array<CardKind, 3> offers{CardKind::Harpoon, CardKind::Breakwater, CardKind::Brine};
std::string num(int n) { return std::to_string(n); }
std::string roleName(Role r) { return r == Role::Keeper ? "守潮人" : "萃盐师"; }
std::string foeName(Foe f) {
    if (f == Foe::Skiff) return "雾帆逐浪者";
    return f == Foe::Crab ? "铜甲礁蟹" : "失序镜核";
}
Mark foeMark(Foe f) {
    return f == Foe::Crab ? Mark::Crab : (f == Foe::Skiff ? Mark::Ship : Mark::Tower);
}
Ink roleInk(Role r) { return r == Role::Keeper ? mint : violet; }
Mark cardMark(CardKind k) {
    if (k == CardKind::Spore || k == CardKind::Distill || k == CardKind::Brine) return Mark::Phial;
    if (k == CardKind::Plate || k == CardKind::Breakwater) return Mark::Shield;
    return k == CardKind::Crush ? Mark::Wave : Mark::Spear;
}
Ink cardInk(CardKind k) {
    const auto mark = cardMark(k);
    return mark == Mark::Phial ? violet : (mark == Mark::Shield ? mint : gold);
}
std::uint32_t seed() {
    return static_cast<std::uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count());
}

class Voyage final : public Scene {
   public:
    CREATE_FUNC(Voyage);
    bool init() override;
    void update(float dt) override;

   private:
    Atlas ink;
    Page page = Page::Port;
    Role chosen = Role::Keeper;
    Foe route = Foe::Skiff;
    std::vector<CardKind> bonus;
    std::unique_ptr<Combat> solo;
    std::unique_ptr<Room> radio;
    std::vector<Hit> hits;
    std::string notice, address;
    unsigned long long revision = 0;
    bool won = false;
    int logOffset = 0;
    void paint();
    void go(Page p) {
        page = p;
        notice.clear();
        paint();
    }
    void home() {
        radio.reset();
        solo.reset();
        bonus.clear();
        go(Page::Port);
    }
    const Combat* duel() const { return radio ? radio->combat() : solo.get(); }
    void dispatch(std::string result);
    void startSolo(Foe foe);
    void network(bool host);
    void input(EventKeyboard::KeyCode key);
    void text(const std::string&, float, float, float, Ink, float = 0, float = 0, bool = false);
    void hit(float, float, float, float, Action);
    void button(float, float, float, float, const std::string&, Action, bool = false);
    void head(const std::string&, const std::string&);
    void port();
    void crew();
    void map();
    void battle();
    void reward();
    void result();
    void setup();
    void lobby();
    void journal();
    void guide();
};

bool Voyage::init() {
    if (!Scene::init()) return false;
    auto touch = EventListenerTouchOneByOne::create();
    touch->onTouchBegan = [](Touch*, Event*) { return true; };
    touch->onTouchEnded = [this](Touch* t, Event*) {
        const Vec2 p = t->getLocation();
        for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
            if (it->rect.containsPoint({p.x, Height - p.y})) {
                Action action = it->action;
                action();
                return;
            }
        }
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(touch, this);
    auto keyboard = EventListenerKeyboard::create();
    keyboard->onKeyPressed = [this](EventKeyboard::KeyCode key, Event*) { input(key); };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(keyboard, this);
    scheduleUpdate();
    paint();
    return true;
}

void Voyage::text(const std::string& value, float x, float y, float size, Ink c, float w, float h,
                  bool mono) {
    if (value.empty()) return;
    auto label =
        Label::createWithSystemFont(value, mono ? "Consolas" : "Microsoft YaHei", size, Size(w, h));
    label->setAnchorPoint({0, 1});
    label->setPosition(x, Height - y);
    label->setTextColor(Color4B(c));
    addChild(label, 2);
}
void Voyage::hit(float x, float y, float w, float h, Action fn) {
    hits.push_back({Rect(x, y, w, h), std::move(fn)});
}
void Voyage::button(float x, float y, float w, float h, const std::string& label, Action action,
                    bool primary) {
    ink.box(x, y, w, h, primary ? mint : panel);
    ink.outline(x, y, w, h, primary ? mint : line);
    text(label, x + 17, y + (h - 26) / 2, 19, primary ? deep : paper, w - 26, 30);
    hit(x, y, w, h, std::move(action));
}
void Voyage::head(const std::string& section, const std::string& title) {
    text("T I D E G L A S S   /   " + section, 42, 23, 15, mint, 0, 0, true);
    text(title, 40, 52, 36, paper);
    button(1040, 40, 120, 43, "返回港口", [this] { home(); });
    ink.stroke(40, 114, 1160, 114, line);
}
void Voyage::paint() {
    hits.clear();
    removeAllChildren();
    ink.node = DrawNode::create();
    addChild(ink.node);
    ink.box(0, 0, Width, Height, sea);
    switch (page) {
        case Page::Port:
            port();
            break;
        case Page::Crew:
            crew();
            break;
        case Page::Route:
            map();
            break;
        case Page::Clash:
            battle();
            break;
        case Page::Reward:
            reward();
            break;
        case Page::Result:
            result();
            break;
        case Page::Radio:
            setup();
            break;
        case Page::Lobby:
            lobby();
            break;
        case Page::Journal:
            journal();
            break;
        case Page::Guide:
            guide();
            break;
    }
    if (!notice.empty()) {
        ink.box(40, 694, 1120, 36, rgb(0x3a302b));
        ink.box(40, 694, 3, 36, gold);
        text(notice, 52, 698, 17, paper, 1090, 28);
    }
}
void Voyage::port() {
    ink.chart(608, 28, 552, 644);
    const float cx = 883, cy = 320;
    ink.ring(cx, cy, 179, line);
    ink.ring(cx, cy, 150, line);
    ink.disc(cx, cy, 110, rgb(0x173b43));
    ink.ring(cx, cy, 110, rgb(0x36747b));
    ink.symbol(Mark::Tower, cx, cy + 6, 1.57f, mint);
    text("N", cx - 5, cy - 206, 16, gold, 0, 0, true);
    text("CH. I     /     THE MIRROR COAST", 635, 615, 17, mint, 0, 0, true);
    text("T I D E G L A S S   /   E X P E D I T I O N", 52, 58, 16, mint, 0, 0, true);
    ink.stroke(54, 104, 534, 104, line);
    text("潮镜远征", 47, 142, 78, paper);
    text("镜海失去了灯光。", 54, 261, 29, paper);
    text("选择航线，用手中的牌穿过守卫，\n重新点亮主灯塔。", 56, 323, 22, dim, 490, 90);
    button(54, 448, 440, 60, "单人启航", [this] { go(Page::Crew); }, true);
    button(54, 525, 211, 56, "双人联机", [this] {
        address.clear();
        go(Page::Radio);
    });
    button(282, 525, 212, 56, "航行手册", [this] { go(Page::Guide); });
    text("第一章   /   镜岸航道", 54, 636, 18, dim);
}
void Voyage::crew() {
    head("CREW", "选择领航员");
    for (int i = 0; i < 2; i++) {
        Role r = i ? Role::Distiller : Role::Keeper;
        float x = 40 + 568.f * i;
        Ink c = roleInk(r);
        ink.chart(x, 138, 552, 378);
        ink.ring(x + 276, 306, 111, line);
        ink.symbol(i ? Mark::Phial : Mark::Shield, x + 276, 307, 1.53f, c);
        text(i ? "SALT ALCHEMIST" : "TIDE WARDEN", x + 23, 164, 16, c, 0, 0, true);
        text(roleName(r), x + 22, 429, 40, paper);
        text(i ? "以毒层持续削弱敌人，或消耗毒层引爆伤害。"
               : "积攒护盾，跨回合保留最多 3 点，并借盾反击。",
             x + 5, 547, 20, dim, 548, 66);
        button(
            x, 622, 552, 55, "使用" + roleName(r),
            [this, r] {
                chosen = r;
                bonus.clear();
                go(Page::Route);
            },
            true);
    }
}
void Voyage::map() {
    head("CHAPTER I", "第一章 · 镜岸航道");
    ink.chart(40, 141, 710, 501);
    float ys[] = {393, 269, 486, 386}, xs[] = {115, 361, 361, 668};
    for (int i = 1; i <= 2; i++) {
        ink.stroke(xs[0], ys[0], xs[i], ys[i], line, 3);
        ink.stroke(xs[i], ys[i], xs[3], ys[3], line, 3);
    }
    for (int i = 0; i < 4; i++) {
        ink.disc(xs[i], ys[i], i == 0 ? 10 : 39, panel);
        ink.ring(xs[i], ys[i], i == 0 ? 10 : 39, i == 3 ? gold : mint);
    }
    ink.symbol(Mark::Ship, 361, 270, .43f, mint);
    ink.symbol(Mark::Crab, 361, 487, .44f, gold);
    ink.symbol(Mark::Tower, 668, 387, .42f, gold);
    text("港湾", 79, 422, 18, dim);
    text("外湾", 337, 321, 18, paper);
    text("礁脊", 339, 537, 18, paper);
    text("主灯塔", 632, 445, 18, paper);
    text("航线选择", 785, 179, 31, paper);
    text("领航员  /  " + roleName(chosen), 786, 248, 20, mint);
    text("两条航线都通往主灯塔。\n击败守卫后，选一张补给牌。", 786, 302, 20, dim, 360, 104);
    auto sail = [this](Foe f) {
        route = f;
        startSolo(f);
    };
    button(786, 448, 371, 60, "穿过外湾  ·  雾帆逐浪者", [sail] { sail(Foe::Skiff); }, true);
    button(786, 531, 371, 60, "绕行礁脊  ·  铜甲礁蟹", [sail] { sail(Foe::Crab); });
    hit(313, 218, 100, 140, [sail] { sail(Foe::Skiff); });
    hit(313, 434, 100, 140, [sail] { sail(Foe::Crab); });
}
void Voyage::startSolo(Foe foe) {
    solo = std::make_unique<Combat>(std::vector<Role>{chosen}, foe, seed(), bonus);
    go(Page::Clash);
}
void Voyage::dispatch(std::string response) {
    notice = std::move(response);
    if (duel() && duel()->state().outcome != Outcome::Playing) {
        won = duel()->state().outcome == Outcome::Won;
        if (!radio && won && duel()->state().foe != Foe::Beacon)
            go(Page::Reward);
        else
            go(Page::Result);
    } else
        paint();
}
void Voyage::battle() {
    if (!duel()) return;
    const State& s = duel()->state();
    int me = radio ? radio->localPlayer() : 0;
    const auto& self = s.players.at(me);
    bool myTurn = s.active == me;
    text(radio ? "CO-OP    /    合作战" : "CHAPTER I    /    镜岸航道", 40, 18, 16, mint);
    text(foeName(s.foe), 40, 45, 34, paper);
    text("第 " + num(s.round) + " 轮   /   " + (myTurn ? "你行动" : "队友行动"), 365, 54, 23,
         myTurn ? mint : gold);
    button(842, 36, 147, 43, "战斗日志", [this] {
        logOffset = 0;
        go(Page::Journal);
    });
    button(1003, 36, 157, 43, "返回港口", [this] { home(); });
    ink.chart(40, 101, 480, 235);
    ink.ring(165, 211, 81, line);
    ink.symbol(foeMark(s.foe), 165, 214, .95f, s.foe == Foe::Beacon ? gold : mint);
    text("敌方状态", 274, 129, 19, dim);
    text(num(s.enemyHp) + " / " + num(s.enemyMaxHp), 274, 162, 29, paper, 0, 0, true);
    ink.box(275, 215, 211, 6, line);
    ink.box(275, 215, 211.f * s.enemyHp / std::max(1, s.enemyMaxHp), 6, gold);
    ink.box(269, 238, 229, 48, deep);
    text("盾 " + num(s.enemyShield) + "     毒 " + num(s.poison), 274, 246, 21, violet);
    ink.box(535, 101, 625, 235, panel);
    ink.box(535, 101, 4, 235, gold);
    text("敌人意图", 559, 119, 17, gold);
    text(s.intent, 559, 148, 22, paper, 583, 62);
    ink.stroke(558, 209, 1135, 209, line);
    text(roleName(self.role) + "   生命 " + num(self.hp) + "/" + num(self.maxHp) + "   盾 " +
             num(self.shield),
         559, 218, 21, paper, 583, 34);
    text("能量 " + num(self.energy) + " / 3    抽牌 " + num(static_cast<int>(self.draw.size())) +
             "    弃牌 " + num(static_cast<int>(self.discard.size())),
         559, 257, 19, mint);
    if (radio) {
        const auto& ally = s.players.at(1 - me);
        text("队友 " + roleName(ally.role) + "    生命 " + num(ally.hp) + "    盾 " +
                 num(ally.shield) + "    能量 " + num(ally.energy),
             559, 296, 15, dim);
    } else {
        std::string gear = "航具";
        for (const auto relic : self.relics) gear += "    " + std::string(relicName(relic));
        text(gear, 559, 298, 15, dim);
    }
    text("手牌", 40, 353, 25, paper);
    text(myTurn ? "点击卡牌打出" : "等待队友行动", 114, 360, 17, dim);
    button(
        962, 347, 198, 43, "结束我的回合",
        [this, me] { dispatch(radio ? radio->end() : solo->end(me)); }, myTurn);
    const float top = 404, w = 211, gap = 16;
    for (size_t i = 0; i < self.hand.size(); ++i) {
        auto card = self.hand[i];
        auto def = cardInfo(card.kind);
        Ink c = cardInk(card.kind);
        float x = 40 + (w + gap) * i;
        ink.box(x, top, w, 216, panel);
        ink.outline(x, top, w, 216, (myTurn && self.energy >= def.cost) ? c : line);
        ink.box(x, top, w, 4, c);
        ink.disc(x + 25, top + 27, 15, c);
        text(num(def.cost), x + 19, top + 13, 21, deep, 0, 0, true);
        text(def.enemyTarget ? "目标 / 敌方" : "目标 / 自身", x + 51, top + 16, 15, dim);
        ink.symbol(cardMark(card.kind), x + w * .5f, top + 76, .50f, c);
        text(def.name, x + 16, top + 106, 24, paper, w - 27, 36);
        text(def.description, x + 16, top + 148, 17, dim, w - 28, 64);
        int target = def.enemyTarget ? -1 : me;
        hit(x, top, w, 216, [this, card, target, me] {
            dispatch(radio ? radio->play(card.uid, target) : solo->play(me, card.uid, target));
        });
    }
    std::string latest;
    for (auto it = s.log.rbegin(); it != s.log.rend() && latest.size() < 110; ++it)
        latest = *it + (latest.empty() ? "" : "  /  " + latest);
    text(latest, 41, 641, 17, dim, 1118, 46);
}
void Voyage::reward() {
    head("SALVAGE", "航道已清 · 选择一张补给牌");
    text("将一张牌永久加入本次航行的牌组。整备后恢复生命，下一站是主灯塔。", 42, 140, 21, dim);
    for (size_t i = 0; i < offers.size(); i++) {
        auto k = offers[i];
        auto def = cardInfo(k);
        float x = 40 + i * 380.f;
        auto c = cardInk(k);
        ink.chart(x, 203, 360, 294);
        ink.symbol(cardMark(k), x + 180, 321, 1.28f, c);
        text(num(def.cost) + " 能量", x + 17, 221, 18, c);
        text(def.name, x + 18, 406, 32, paper);
        text(def.description, x + 5, 525, 19, dim, 350, 68);
        button(
            x, 606, 360, 60, "装入牌组，进入灯塔",
            [this, k] {
                bonus = {k};
                startSolo(Foe::Beacon);
            },
            true);
    }
}
void Voyage::result() {
    head("AFTER ACTION", won ? "远征成功" : "远征结束");
    ink.chart(40, 145, 520, 503);
    ink.symbol(Mark::Tower, 300, 390, 1.93f, won ? mint : red);
    text(won ? "灯塔再次照亮镜海。" : "航线信号已中断。", 600, 222, 36, paper, 540, 70);
    text(radio ? "双人合作战已结算。"
               : "第一章 · " + std::string(route == Foe::Crab ? "礁脊航线" : "外湾航线"),
         603, 318, 23, dim);
    text("战斗轮数   " + num(duel() ? duel()->state().round : 0), 603, 375, 21, mint);
    button(
        602, 481, 504, 59, radio ? "返回港口" : "重新启航",
        [this] {
            if (radio)
                home();
            else {
                solo.reset();
                bonus.clear();
                go(Page::Crew);
            }
        },
        true);
    if (duel())
        button(602, 561, 504, 55, "查看最终战斗日志", [this] {
            logOffset = 0;
            go(Page::Journal);
        });
}
void Voyage::setup() {
    head("RADIO", "双人联机");
    text("创建房间", 46, 185, 32, paper);
    text("房主开放房间后，把局域网 IPv4 地址告诉队友。\n双方各自选择角色并准备后，合力挑战镜核。",
         46, 260, 20, dim, 538, 110);
    button(45, 426, 490, 61, "创建局域网房间", [this] { network(true); }, true);
    ink.stroke(580, 162, 580, 635, line);
    text("加入队友", 618, 185, 32, paper);
    text("输入房主 IPv4 地址", 619, 260, 21, dim);
    ink.box(618, 320, 532, 68, deep);
    ink.outline(618, 320, 532, 68, mint);
    text(address.empty() ? "例如 192.168.1.10" : address, 635, 338, 24,
         address.empty() ? dim : paper);
    button(620, 426, 530, 61, "连接房间", [this] { network(false); });
    text("使用主键盘数字和句点，退格删除，回车连接。\n同一局域网  /  TCP 47631", 620, 535, 17, dim,
         527, 85);
}
void Voyage::network(bool host) {
    radio = std::make_unique<Room>();
    auto error = host ? radio->host() : radio->join(address);
    if (!error.empty()) {
        radio.reset();
        notice = error;
        paint();
        return;
    }
    revision = radio->revision();
    go(Page::Lobby);
}
void Voyage::lobby() {
    head("READY ROOM", "协作准备室");
    text(radio->status(), 41, 131, 20, gold, 1110, 62);
    for (int i = 0; i < 2; i++) {
        float x = 40 + 568.f * i;
        auto r = radio->role(i);
        ink.chart(x, 202, 552, 255);
        ink.symbol(r == Role::Keeper ? Mark::Shield : Mark::Phial, x + 416, 323, .96f, roleInk(r));
        text(std::string(i ? "客机" : "房主") + (radio->localPlayer() == i ? "  /  你" : ""),
             x + 21, 230, 18, dim);
        text(roleName(r), x + 21, 287, 34, paper);
        text(radio->isReady(i) ? "已准备" : "等待准备", x + 21, 378, 21,
             radio->isReady(i) ? mint : gold);
    }
    text("你的角色", 42, 484, 19, dim);
    button(40, 531, 247, 55, "使用守潮人", [this] { dispatch(radio->select(Role::Keeper)); });
    button(302, 531, 247, 55, "使用萃盐师", [this] { dispatch(radio->select(Role::Distiller)); });
    button(609, 531, 550, 55, "准备出战", [this] { dispatch(radio->ready()); }, true);
}
void Voyage::journal() {
    head("LOGBOOK", "战斗日志");
    const auto& entries = duel()->state().log;
    int end = std::max(0, static_cast<int>(entries.size()) - logOffset);
    int begin = std::max(0, end - 12);
    for (int i = begin; i < end; i++) {
        float y = 139 + (i - begin) * 36.f;
        text(num(i + 1), 48, y, 17, mint, 70, 32, true);
        text(entries[i], 120, y, 19, paper, 1015, 35);
    }
    button(42, 624, 200, 53, "更早的记录", [this, count = static_cast<int>(entries.size())] {
        logOffset = std::min(logOffset + 12, std::max(0, count - 1));
        paint();
    });
    button(256, 624, 201, 53, "更新的记录", [this] {
        logOffset = std::max(0, logOffset - 12);
        paint();
    });
    button(
        838, 624, 322, 53, "返回战斗画面",
        [this] {
            if (duel()->state().outcome == Outcome::Playing)
                go(Page::Clash);
            else
                dispatch("");
        },
        true);
}
void Voyage::guide() {
    head("FIELD MANUAL", "航行手册");
    const std::array<std::pair<const char*, const char*>, 4> rows{
        {{"01    出牌",
          "每次行动补给 3 "
          "能量和手牌。点击一张牌按标注目标结算。结束行动时弃掉剩余手牌，抽牌堆用尽就洗回弃牌堆。"},
         {"02    盾与毒",
          "直接伤害先扣盾。中毒在敌方行动前穿盾扣血，再减少一层。守潮人下轮可保留最多 3 "
          "盾，萃盐师可消耗毒层引爆。"},
         {"03    航具",
          "每位领航员同时携带三种航具。开战获得 3 盾，施毒牌追加 1 毒，每次结束自己的行动获得 2 "
          "盾。"},
         {"04    合作",
          "在同一局域网运行相同版本。房主创建，客机输入房主 "
          "IPv4，双方各自准备。每轮按房主、客机、敌方的顺序行动。"}}};
    for (size_t i = 0; i < rows.size(); ++i) {
        float y = 150 + i * 120.f;
        ink.stroke(40, y + 96, 1160, y + 96, line);
        text(rows[i].first, 51, y + 12, 25, mint);
        text(rows[i].second, 299, y + 12, 22, paper, 839, 79);
    }
}
void Voyage::update(float) {
    if (!radio) return;
    radio->poll();
    if (revision == radio->revision()) return;
    revision = radio->revision();
    if (radio->failed() && (!duel() || duel()->state().outcome == Outcome::Playing)) {
        auto reason = radio->status();
        radio.reset();
        page = Page::Radio;
        notice = reason;
        paint();
        return;
    }
    if (duel() && (page == Page::Lobby || page == Page::Clash || page == Page::Journal)) {
        if (page == Page::Lobby) page = Page::Clash;
        if (page == Page::Journal && duel()->state().outcome == Outcome::Playing) {
            paint();
            return;
        }
        if (page == Page::Clash && !radio->status().empty()) notice = radio->status();
        dispatch(notice);
        return;
    }
    paint();
}
void Voyage::input(EventKeyboard::KeyCode key) {
    using K = EventKeyboard::KeyCode;
    if (page != Page::Radio) return;
    if (key >= K::KEY_0 && key <= K::KEY_9 && address.size() < 15)
        address += char('0' + int(key) - int(K::KEY_0));
    else if (key == K::KEY_PERIOD && address.size() < 15)
        address += '.';
    else if (key == K::KEY_BACKSPACE && !address.empty())
        address.pop_back();
    else if (key == K::KEY_ENTER || key == K::KEY_KP_ENTER) {
        network(false);
        return;
    } else
        return;
    notice.clear();
    paint();
}

class HarbourApp final : public Application {
   public:
    bool applicationDidFinishLaunching() override {
        auto* director = Director::getInstance();
        auto* view = GLViewImpl::createWithRect("Tideglass Expedition", Rect(0, 0, 1080, 666));
        if (!view) return false;
        director->setOpenGLView(view);
        view->setDesignResolutionSize(Width, Height, ResolutionPolicy::SHOW_ALL);
        director->setDisplayStats(false);
        director->setAnimationInterval(1.f / 60);
        director->runWithScene(Voyage::create());
        return true;
    }
    void applicationDidEnterBackground() override {}
    void applicationWillEnterForeground() override {}
};
}  // namespace

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    HarbourApp app;
    return app.run();
}
