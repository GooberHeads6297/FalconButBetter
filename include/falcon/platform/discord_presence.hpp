#pragma once

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

namespace falcon {

// "Playing Falcon" on the player's Discord profile, over the pipe (Windows) or socket (Linux, macOS) a Discord app on the same machine listens on.
// Everything that waits happens on a thread of its own, so a Discord that is slow, closed or absent never holds a frame. Destroying it (or the game
// ending) closes the connection, which takes the presence down. Android's Discord has no such thing to connect to: there it does nothing.
class DiscordPresence {
public:
    DiscordPresence();
    ~DiscordPresence();
    DiscordPresence(const DiscordPresence&) = delete;
    DiscordPresence& operator=(const DiscordPresence&) = delete;

    // The two lines under the game's name. Cheap to call every frame: only a change is sent.
    void set(std::string details, std::string state);

private:
    void run();

    std::mutex mutex_;
    std::condition_variable wake_;
    std::string details_, state_;
    std::uint64_t revision_ = 0;  // 0: nothing to show yet
    bool stop_ = false;
    std::thread thread_;
};

}  // namespace falcon
