#include "net/Room.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <chrono>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <utility>

namespace {
using namespace tide;
using Clock = std::chrono::steady_clock;

void check(bool pass, const std::string& reason) {
    if (!pass) throw std::runtime_error(reason);
}

void success(const std::string& result) { check(result.empty(), result); }

void pauseTick() { std::this_thread::sleep_for(std::chrono::milliseconds(1)); }

// Preserve relic slots, card order and event order when comparing the two peers.
unsigned int fingerprint(const State& s) {
    std::ostringstream out;
    out << static_cast<int>(s.foe) << ' ' << s.enemyHp << ' ' << s.enemyMaxHp << ' '
        << s.enemyShield << ' ' << s.poison << ' ' << s.active << ' ' << s.round << ' '
        << static_cast<int>(s.outcome) << '/' << s.intent;
    for (const auto& p : s.players) {
        out << '|' << static_cast<int>(p.role) << ',' << p.hp << ',' << p.maxHp << ','
            << p.shield << ',' << p.energy;
        for (Relic relic : p.relics) out << '#' << static_cast<int>(relic);
        for (const auto* pile : {&p.hand, &p.draw, &p.discard}) {
            out << '/';
            for (const auto& c : *pile) out << c.uid << ':' << static_cast<int>(c.kind) << ',';
        }
    }
    for (const auto& event : s.log) out << '|' << event;
    unsigned int hash = 2166136261u;
    for (unsigned char c : out.str()) hash = (hash ^ c) * 16777619u;
    return hash;
}

void checkRelicSlotOrder() {
    const Combat battle({Role::Keeper, Role::Distiller}, Foe::Beacon, 42);
    const auto initial = fingerprint(battle.state());
    State copy = battle.state();
    check(fingerprint(copy) == initial, "identical battle states must have the same digest");
    auto& guestRelics = copy.players.at(1).relics;
    check(guestRelics.at(0) != guestRelics.at(1), "scenario requires two different relics");
    std::swap(guestRelics[0], guestRelics[1]);
    check(fingerprint(copy) != initial, "state digest missed a change in guest relic slot order");
}

template<class Condition>
void pollUntil(Room& room, Condition done, const char* reason) {
    const auto deadline = Clock::now() + std::chrono::seconds(10);
    while (!done()) {
        room.poll();
        check(!room.failed(), room.status());
        check(Clock::now() < deadline, reason);
        pauseTick();
    }
}

void rawRequests() {
    Room room;
    check(!room.join("invalid").empty() && room.failed(), "invalid IPv4 accepted");
    success(room.host());
    const auto invitation = room.status();
    check(!room.ready().empty() && room.status() == invitation, "early ready hid the room address");
    SOCKET client = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    check(client != INVALID_SOCKET, "raw socket");
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(Room::Port);
    check(connect(client, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0, "raw connect");
    auto write = [client](const std::string& data) {
        check(send(client, data.data(), static_cast<int>(data.size()), 0) == static_cast<int>(data.size()), "raw send");
    };
    write("HEL");
    room.poll();
    check(!room.connected() && !room.failed(), "fragmented greeting failed");
    write("LO 1\nPICK 1\nREADY\n");
    pollUntil(room, [&] { return room.isReady(1); }, "coalesced lobby messages");
    success(room.ready());
    check(room.combat() != nullptr, "raw start");
    const auto initial = fingerprint(room.combat()->state());
    // Request player 1's end on player 0's turn, then submit a stale sequence.
    write("REQ 0 E 0 0\nREQ 999 E 0 0\n");
    u_long enabled = 1;
    check(ioctlsocket(client, FIONBIO, &enabled) == 0, "raw nonblocking");
    std::string replies;
    pollUntil(room, [&] {
        char bytes[2048];
        const int n = recv(client, bytes, sizeof(bytes), 0);
        if (n > 0) replies.append(bytes, static_cast<std::size_t>(n));
        const auto first = replies.find("\nNO ");
        return first != std::string::npos && replies.find("\nNO ", first + 1) != std::string::npos;
    }, "host did not reject two invalid requests");
    check(fingerprint(room.combat()->state()) == initial, "rejected request changed combat");
    closesocket(client);
    const auto timeout = Clock::now() + std::chrono::seconds(3);
    while (!room.failed() && Clock::now() < timeout) { room.poll(); pauseTick(); }
    check(room.failed() && !room.connected(), "disconnect during battle");
}

// Drive exactly the public functions used by the graphical game. A guest waits
// for its hand or turn to change before choosing the next command.
unsigned int finishBattle(Room& room) {
    pollUntil(room, [&] { return room.connected(); }, "connection timed out");
    const int player = room.localPlayer();
    success(room.select(player == 0 ? Role::Distiller : Role::Keeper));
    success(room.ready());
    pollUntil(room, [&] { return room.combat() != nullptr; }, "battle start timed out");
    check(room.combat()->state().players[0].role == Role::Distiller &&
          room.combat()->state().players[1].role == Role::Keeper, "role selection not synchronized");

    bool havePrevious = false;
    unsigned int previous = 0;
    bool played = false;
    const auto deadline = Clock::now() + std::chrono::seconds(25);
    for (;;) {
        room.poll();
        check(!room.failed(), room.status());
        check(Clock::now() < deadline, "battle failed to finish");
        const auto& s = room.combat()->state();
        if (s.outcome != Outcome::Playing) {
            check(played, "local player never played a card");
            std::cout << (player == 0 ? "Host " : "Guest ") << "finished round " << s.round
                      << " result=" << (s.outcome == Outcome::Won ? "win" : "loss") << '\n';
            // Valid exit codes are distinct from test errors, and fit signed int.
            return 0x10000000u | (fingerprint(s) & 0x0fffffffu);
        }
        const auto current = fingerprint(s);
        if (s.active == player && (!havePrevious || current != previous)) {
            previous = current;
            havePrevious = true;
            check(!room.play(-555, -1).empty(), "foreign/missing card accepted");
            check(fingerprint(s) == current, "invalid card altered resources");
            const auto& p = s.players[player];
            const Card* choice = nullptr;
            for (const auto& c : p.hand) {
                const auto info = cardInfo(c.kind);
                if (info.cost > p.energy) continue;
                if (!choice || (info.enemyTarget && !cardInfo(choice->kind).enemyTarget)) choice = &c;
            }
            if (choice) {
                const auto target = cardInfo(choice->kind).enemyTarget ? -1 : player;
                success(room.play(choice->uid, target));
                played = true;
            } else { success(room.end()); }
        }
        pauseTick();
    }
}

struct Child {
    PROCESS_INFORMATION process{};
    Child() {
        std::wstring path(32768, L'\0');
        const DWORD length = GetModuleFileNameW(nullptr, &path[0], static_cast<DWORD>(path.size()));
        check(length != 0 && length < path.size(), "test executable path");
        path.resize(length);
        std::wstring command = L"\"" + path + L"\" --guest";
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        check(CreateProcessW(path.c_str(), &command[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                             nullptr, nullptr, &startup, &process) != 0, "spawn guest process");
        CloseHandle(process.hThread);
    }
    ~Child() {
        if (WaitForSingleObject(process.hProcess, 0) == WAIT_TIMEOUT) {
            TerminateProcess(process.hProcess, 2);
            WaitForSingleObject(process.hProcess, 3000);
        }
        CloseHandle(process.hProcess);
    }
};
}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string(argv[1]) == "--guest") {
            Room room;
            success(room.join("127.0.0.1"));
            return static_cast<int>(finishBattle(room));
        }
        checkRelicSlotOrder();
        rawRequests();
        Room room;
        success(room.host());
        Child guest;
        const auto result = finishBattle(room);
        check(WaitForSingleObject(guest.process.hProcess, 10000) == WAIT_OBJECT_0, "guest did not finish");
        DWORD remote;
        check(GetExitCodeProcess(guest.process.hProcess, &remote) && remote == result,
              "end states differ between the two processes");
        room.poll();
        check(!room.failed() && room.combat()->state().outcome != Outcome::Playing,
              "peer exit lost the terminal result");
        std::cout << "Two-process TCP replay matched. State digest: " << result << '\n';
    } catch (const std::exception& e) {
        std::cerr << "Room test failed: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
