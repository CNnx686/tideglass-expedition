#include "net/Room.h"

#include <winsock2.h>
#include <ws2tcpip.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <sstream>
#include <vector>

namespace tide {
namespace {

using Clock = std::chrono::steady_clock;
enum class Phase { Idle, Listening, Connecting, Greeting, Lobby, Battle, Closed, Failed };
constexpr int Protocol = 1;

void release(SOCKET& socket) {
    if (socket != INVALID_SOCKET) closesocket(socket);
    socket = INVALID_SOCKET;
}

bool nonblocking(SOCKET socket) {
    u_long enabled = 1;
    return ioctlsocket(socket, FIONBIO, &enabled) == 0;
}

std::string addresses(SOCKET socket) {
    INTERFACE_INFO interfaces[64]{};
    DWORD size = 0;
    std::vector<std::string> found;
    if (WSAIoctl(socket, SIO_GET_INTERFACE_LIST, nullptr, 0, interfaces,
                 sizeof(interfaces), &size, nullptr, nullptr) == 0) {
        for (DWORD i = 0; i < size / sizeof(INTERFACE_INFO); ++i) {
            const auto& entry = interfaces[i];
            if (!(entry.iiFlags & IFF_UP) || (entry.iiFlags & IFF_LOOPBACK)) continue;
            char address[INET_ADDRSTRLEN]{};
            if (inet_ntop(AF_INET, &entry.iiAddress.AddressIn.sin_addr, address, sizeof(address))) {
                found.emplace_back(address);
            }
        }
    }
    std::sort(found.begin(), found.end());
    found.erase(std::unique(found.begin(), found.end()), found.end());
    std::string result;
    for (const auto& address : found) result += (result.empty() ? "" : " / ") + address;
    return result.empty() ? "请用 ipconfig 查看房主 IPv4" : result;
}

template <class... Args>
bool fields(std::istringstream& stream, Args&... values) {
    std::string extra;
    return static_cast<bool>((stream >> ... >> values)) && !(stream >> extra);
}

bool roleCode(int value) { return value == 0 || value == 1; }

}  // namespace

struct Room::Impl {
    WSADATA data{};
    bool winsock = WSAStartup(MAKEWORD(2, 2), &data) == 0;
    SOCKET listener = INVALID_SOCKET;
    SOCKET peer = INVALID_SOCKET;
    bool owner = false;
    Phase phase = Phase::Idle;
    Clock::time_point deadline{};
    std::string incoming, outgoing, message;
    std::array<Role, 2> roles{{Role::Keeper, Role::Distiller}};
    std::array<bool, 2> prepared{{false, false}};
    std::unique_ptr<Combat> battle;
    unsigned long long sequence = 0;   // Accepted battle actions only.
    unsigned long long version = 0;    // Every visible UI change.
    bool pending = false;
    bool readySent = false;

    ~Impl() {
        release(peer);
        release(listener);
        if (winsock) WSACleanup();
    }

    std::string note(const std::string& value) {
        message = value;
        ++version;
        return value;
    }

    void stop(const std::string& reason) {
        release(listener);
        release(peer);
        outgoing.clear();
        incoming.clear();
        pending = false;
        const bool finished = battle && battle->state().outcome != Outcome::Playing;
        phase = finished ? Phase::Closed : Phase::Failed;
        note(finished ? "战斗已结算，对方已离开房间。" : reason);
    }

    void flush() {
        while (peer != INVALID_SOCKET && !outgoing.empty()) {
            const int sent = send(peer, outgoing.data(), static_cast<int>(outgoing.size()), 0);
            if (sent > 0) { outgoing.erase(0, static_cast<std::size_t>(sent)); continue; }
            if (sent == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) return;
            stop("连接中断，请返回大厅重新建房或加入。");
            return;
        }
    }

    void emit(const std::string& line) {
        if (peer == INVALID_SOCKET) return;
        outgoing += line + "\n";
        if (outgoing.size() > 65536) { stop("对方未接收房间消息。"); return; }
        flush();
    }

    void greet() {
        phase = Phase::Greeting;
        deadline = Clock::now() + std::chrono::seconds(8);
        note("已连接，正在核对游戏版本。");
        if (!owner) emit("HELLO " + std::to_string(Protocol));
    }

    void start(std::uint32_t seed) {
        battle = std::make_unique<Combat>(std::vector<Role>{roles[0], roles[1]}, Foe::Beacon, seed);
        phase = Phase::Battle;
        note("合作战开始，房主先行动。");
    }

    void publishLobby() {
        ++version;
        if (phase != Phase::Lobby) return;
        std::ostringstream snapshot;
        snapshot << "LOBBY " << static_cast<int>(roles[0]) << ' ' << prepared[0]
                 << ' ' << static_cast<int>(roles[1]) << ' ' << prepared[1];
        emit(snapshot.str());
        if (phase == Phase::Lobby && prepared[0] && prepared[1]) {
            const auto seed = static_cast<std::uint32_t>(Clock::now().time_since_epoch().count());
            start(seed);
            emit("START " + std::to_string(seed));
        }
    }

    std::string apply(Combat& combat, int actor, char action, int uid, int target) const {
        return action == 'P' ? combat.play(actor, uid, target) : combat.end(actor);
    }

    std::string accept(int actor, char action, int uid, int target) {
        const auto reason = apply(*battle, actor, action, uid, target);
        if (!reason.empty()) return reason;
        ++sequence;
        note("双方已同步。");
        std::ostringstream accepted;
        accepted << "ACT " << sequence << ' ' << actor << ' ' << action << ' ' << uid << ' ' << target;
        emit(accepted.str());
        return {};
    }

    std::string submit(char action, int uid, int target) {
        if (phase != Phase::Battle) return note("当前没有可操作的合作战斗。");
        if (owner) {
            const auto reason = accept(0, action, uid, target);
            return reason.empty() ? reason : note(reason);
        }
        if (pending) return note("正在等待房主确认上一操作。");
        // Use precisely the same validation for immediate feedback on the guest.
        // The real state changes only when the host echoes the accepted action.
        Combat preview = *battle;
        const auto reason = apply(preview, 1, action, uid, target);
        if (!reason.empty()) return note(reason);
        std::ostringstream request;
        request << "REQ " << sequence << ' ' << action << ' ' << uid << ' ' << target;
        pending = true;
        note("等待房主确认。");
        emit(request.str());
        return phase == Phase::Failed ? message : std::string{};
    }

    void receive(const std::string& line) {
        std::istringstream in(line);
        std::string kind;
        in >> kind;
        if (phase == Phase::Greeting && kind == (owner ? "HELLO" : "WELCOME")) {
            int versionReceived;
            if (!fields(in, versionReceived) || versionReceived != Protocol) {
                stop("联机协议版本不同，请使用相同版本的游戏。");
                return;
            }
            phase = Phase::Lobby;
            note("队友已连接，请选择角色并准备。");
            if (owner) { emit("WELCOME " + std::to_string(Protocol)); publishLobby(); }
            return;
        }
        if (phase == Phase::Lobby && owner && kind == "PICK") {
            int choice;
            if (fields(in, choice) && roleCode(choice) && !prepared[1]) {
                roles[1] = static_cast<Role>(choice);
                publishLobby();
                return;
            }
        }
        if (phase == Phase::Lobby && owner && line == "READY") {
            prepared[1] = true;
            publishLobby();
            return;
        }
        if (phase == Phase::Lobby && !owner && kind == "LOBBY") {
            int r0, p0, r1, p1;
            if (fields(in, r0, p0, r1, p1) && roleCode(r0) && roleCode(p0)
                && roleCode(r1) && roleCode(p1)) {
                roles = {static_cast<Role>(r0), static_cast<Role>(r1)};
                prepared = {p0 == 1, p1 == 1};
                ++version;
                return;
            }
        }
        if (phase == Phase::Lobby && !owner && kind == "START" && prepared[0] && prepared[1]) {
            std::uint32_t seed;
            if (fields(in, seed)) { start(seed); return; }
        }
        if (phase == Phase::Battle && owner && kind == "REQ") {
            unsigned long long previous;
            char action;
            int uid, target;
            if (fields(in, previous, action, uid, target) && (action == 'P' || action == 'E')) {
                // The peer always owns player 1. Its request has no actor field.
                const auto reason = previous == sequence ? accept(1, action, uid, target)
                                                         : "战斗状态已更新，请重新操作。";
                if (!reason.empty()) emit("NO " + reason);
                return;
            }
        }
        if (phase == Phase::Battle && !owner && kind == "ACT") {
            unsigned long long next;
            int actor, uid, target;
            char action;
            if (fields(in, next, actor, action, uid, target) && next == sequence + 1
                && roleCode(actor) && (action == 'P' || action == 'E')
                && apply(*battle, actor, action, uid, target).empty()) {
                sequence = next;
                if (actor == 1) pending = false;
                note("双方已同步。");
                return;
            }
        }
        if (phase == Phase::Battle && !owner && line.compare(0, 3, "NO ") == 0) {
            pending = false;
            note(line.substr(3));
            return;
        }
        stop("房间消息与当前游戏版本或状态不一致。");
    }

    void pump() {
        if (phase == Phase::Listening) {
            peer = ::accept(listener, nullptr, nullptr);
            if (peer == INVALID_SOCKET) {
                if (WSAGetLastError() != WSAEWOULDBLOCK) stop("无法接入队友。");
                return;
            }
            release(listener);
            if (!nonblocking(peer)) { stop("无法配置队友连接。"); return; }
            greet();
        }
        if (phase == Phase::Connecting || phase == Phase::Greeting) {
            if (Clock::now() >= deadline) { stop("连接超时，请核对房主 IPv4 和网络。"); return; }
        }
        if (phase == Phase::Connecting) {
            fd_set writable, errors;
            FD_ZERO(&writable); FD_ZERO(&errors);
            FD_SET(peer, &writable); FD_SET(peer, &errors);
            timeval instant{};
            const int count = ::select(0, nullptr, &writable, &errors, &instant);
            if (!count) return;
            int error = 0;
            int length = sizeof(error);
            if (count < 0 || getsockopt(peer, SOL_SOCKET, SO_ERROR,
                reinterpret_cast<char*>(&error), &length) != 0 || error != 0) {
                stop("无法连接房主，请核对地址并确认房间已创建。"); return;
            }
            greet();
        }
        flush();
        char buffer[4096];
        // Bound work per game frame. Partial lines survive until the next poll.
        for (int batch = 0; batch < 4 && peer != INVALID_SOCKET; ++batch) {
            const int count = recv(peer, buffer, sizeof(buffer), 0);
            if (count == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) return;
            if (count <= 0) { stop("队友已断开连接，请返回菜单。"); return; }
            incoming.append(buffer, static_cast<std::size_t>(count));
            while (peer != INVALID_SOCKET) {
                const auto end = incoming.find('\n');
                if ((end == std::string::npos ? incoming.size() : end) > 1024) {
                    stop("房间消息过长。"); return;
                }
                if (end == std::string::npos) break;
                const auto line = incoming.substr(0, end);
                incoming.erase(0, end + 1);
                receive(line);
            }
        }
    }
};

Room::Room() : impl_(std::make_unique<Impl>()) {}
Room::~Room() = default;

void Room::close() {
    const auto next = impl_->version + 1;
    impl_ = std::make_unique<Impl>();
    impl_->version = next;
}

std::string Room::host() {
    close();
    auto& room = *impl_;
    room.owner = true;
    room.listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(Port);
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    if (!room.winsock || room.listener == INVALID_SOCKET || !nonblocking(room.listener)
        || bind(room.listener, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0
        || listen(room.listener, 1) != 0) {
        room.stop("无法建房，请确认端口 47631 可用。"); return room.message;
    }
    room.phase = Phase::Listening;
    room.note("等待队友加入 · " + addresses(room.listener));
    return {};
}

std::string Room::join(const std::string& ipv4) {
    close();
    auto& room = *impl_;
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(Port);
    if (inet_pton(AF_INET, ipv4.c_str(), &address.sin_addr) != 1) {
        room.stop("请输入房主的 IPv4 地址。"); return room.message;
    }
    room.peer = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (!room.winsock || room.peer == INVALID_SOCKET || !nonblocking(room.peer)) {
        room.stop("无法初始化网络连接。"); return room.message;
    }
    const int result = connect(room.peer, reinterpret_cast<const sockaddr*>(&address), sizeof(address));
    if (result == 0) { room.greet(); return {}; }
    if (WSAGetLastError() != WSAEWOULDBLOCK) {
        room.stop("无法连接到这个地址。"); return room.message;
    }
    room.phase = Phase::Connecting;
    room.deadline = Clock::now() + std::chrono::seconds(8);
    room.note("正在连接房主。");
    return {};
}

void Room::poll() { impl_->pump(); }

std::string Room::select(Role selected) {
    auto& room = *impl_;
    if (!roleCode(static_cast<int>(selected))) return room.note("角色无效。");
    if ((!room.owner || room.phase != Phase::Listening) && room.phase != Phase::Lobby)
        return room.note("请在房间内选择角色。");
    if (room.prepared[localPlayer()] || room.readySent) return room.note("准备后已锁定角色。");
    if (room.owner) { room.roles[0] = selected; room.publishLobby(); }
    else { room.emit("PICK " + std::to_string(static_cast<int>(selected))); }
    return room.phase == Phase::Failed ? room.message : std::string{};
}

std::string Room::ready() {
    auto& room = *impl_;
    if (room.phase != Phase::Lobby) return room.note("请等待队友连接后准备。");
    if (room.prepared[localPlayer()] || room.readySent) return {};
    if (room.owner) { room.prepared[0] = true; room.publishLobby(); }
    else {
        room.readySent = true;
        room.note("准备已提交，等待房主确认。");
        room.emit("READY");
    }
    return room.phase == Phase::Failed ? room.message : std::string{};
}

std::string Room::play(int uid, int target) { return impl_->submit('P', uid, target); }
std::string Room::end() { return impl_->submit('E', 0, 0); }
bool Room::isHost() const { return impl_->owner; }
bool Room::connected() const { return impl_->phase == Phase::Lobby || impl_->phase == Phase::Battle; }
bool Room::failed() const { return impl_->phase == Phase::Failed; }
int Room::localPlayer() const { return impl_->owner ? 0 : 1; }
bool Room::isReady(int player) const { return roleCode(player) && impl_->prepared[player]; }
Role Room::role(int player) const { return roleCode(player) ? impl_->roles[player] : Role::Keeper; }
const Combat* Room::combat() const { return impl_->battle.get(); }
std::string Room::status() const { return impl_->message; }
unsigned long long Room::revision() const { return impl_->version; }

}  // namespace tide
