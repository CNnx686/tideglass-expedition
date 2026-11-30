#pragma once

#include "domain/Combat.h"

#include <memory>
#include <string>

namespace tide {

// The Cocos update loop owns this room and calls poll() once per frame.
class Room {
public:
    static constexpr int Port = 47631;
    Room();
    ~Room();
    Room(const Room&) = delete;
    Room& operator=(const Room&) = delete;

    std::string host();
    std::string join(const std::string& ipv4);
    void poll();
    void close();
    std::string select(Role role);
    std::string ready();
    std::string play(int uid, int target);
    std::string end();

    bool isHost() const;
    bool connected() const;
    bool failed() const;
    int localPlayer() const;
    bool isReady(int player) const;
    Role role(int player) const;
    const Combat* combat() const;
    std::string status() const;
    unsigned long long revision() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace tide
