#include "falcon/platform/discord_presence.hpp"

#include "falcon/util/log.hpp"

#include <nlohmann/json.hpp>

#include <chrono>
#include <cerrno>
#include <cstdlib>
#include <ctime>

#ifdef _WIN32
#include <windows.h>
#elif !defined(__ANDROID__)
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cstring>
#endif

namespace falcon {
namespace {

// The application registered for Falcon, and the name of the picture uploaded to it.
constexpr const char* kClientId = "1588258020435951729";
constexpr const char* kImage = "falcon";

constexpr auto kRetry = std::chrono::seconds(15);    // Discord was not there
constexpr auto kSpacing = std::chrono::seconds(5);   // Discord takes five updates in twenty seconds

// A message is its opcode and its length (both 32-bit, little-endian), then JSON.
enum Opcode : std::uint32_t { Handshake = 0, Frame = 1, Close = 2 };

class Link {
public:
    ~Link() { close(); }

#ifdef _WIN32
    bool open() {
        for (int i = 0; i < 10; ++i) {
            const std::string path = "\\\\.\\pipe\\discord-ipc-" + std::to_string(i);
            pipe_ = CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            if (pipe_ != INVALID_HANDLE_VALUE) return true;
        }
        return false;
    }
    void close() {
        if (pipe_ != INVALID_HANDLE_VALUE) CloseHandle(pipe_);
        pipe_ = INVALID_HANDLE_VALUE;
        in_.clear();
    }
    bool write(const std::string& bytes) {
        DWORD written = 0;
        return WriteFile(pipe_, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) != 0 && written == bytes.size();
    }
    // Takes in what has arrived, without waiting. False when the other end is gone.
    bool receive() {
        for (;;) {
            DWORD there = 0;
            if (PeekNamedPipe(pipe_, nullptr, 0, nullptr, &there, nullptr) == 0) return false;
            if (there == 0) return true;
            char buffer[4096];
            DWORD got = 0;
            if (ReadFile(pipe_, buffer, there < sizeof buffer ? there : static_cast<DWORD>(sizeof buffer), &got, nullptr) == 0) return false;
            in_.append(buffer, got);
        }
    }
    static long processId() { return static_cast<long>(GetCurrentProcessId()); }
#elif !defined(__ANDROID__)
    bool open() {
        // Where Discord puts its socket: the runtime or temporary directory, or below it when it is a Flatpak or a Snap.
        static const char* const kVariables[] = {"XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP"};
        static const char* const kBelow[] = {"", "app/com.discordapp.Discord/", ".flatpak/com.discordapp.Discord/xdg-run/", "snap.discord/", "snap.discord-canary/",
                                             "app/dev.vencord.Vesktop/"};
        std::string bases[5];
        for (int i = 0; i < 4; ++i) {
            if (const char* value = std::getenv(kVariables[i]); value != nullptr) bases[i] = value;
        }
        bases[4] = "/tmp";
        for (const std::string& base : bases) {
            if (base.empty()) continue;
            for (const char* below : kBelow) {
                for (int i = 0; i < 10; ++i) {
                    if (connectTo(base + (base.back() == '/' ? "" : "/") + below + "discord-ipc-" + std::to_string(i))) return true;
                }
            }
        }
        return false;
    }
    void close() {
        if (socket_ >= 0) ::close(socket_);
        socket_ = -1;
        in_.clear();
    }
    bool write(const std::string& bytes) {
#ifdef MSG_NOSIGNAL
        constexpr int kFlags = MSG_NOSIGNAL;
#else
        constexpr int kFlags = 0;  // (macOS: SO_NOSIGPIPE, set on the socket)
#endif
        return send(socket_, bytes.data(), bytes.size(), kFlags) == static_cast<ssize_t>(bytes.size());
    }
    bool receive() {
        for (;;) {
            char buffer[4096];
            const ssize_t got = recv(socket_, buffer, sizeof buffer, MSG_DONTWAIT);
            if (got == 0) return false;
            if (got < 0) return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
            in_.append(buffer, static_cast<std::size_t>(got));
        }
    }
    static long processId() { return static_cast<long>(getpid()); }
#else
    bool open() { return false; }
    void close() {}
    bool write(const std::string&) { return false; }
    bool receive() { return false; }
    static long processId() { return 0; }
#endif

    bool message(Opcode opcode, const std::string& json) {
        std::string bytes;
        for (const std::uint32_t word : {static_cast<std::uint32_t>(opcode), static_cast<std::uint32_t>(json.size())}) {
            for (int i = 0; i < 4; ++i) bytes += static_cast<char>((word >> (8 * i)) & 0xFF);
        }
        return write(bytes + json);
    }

    // The next whole message that has arrived, if there is one.
    bool next(std::uint32_t& opcode, std::string& json) {
        if (in_.size() < 8) return false;
        const auto word = [this](std::size_t at) {
            std::uint32_t value = 0;
            for (int i = 0; i < 4; ++i) value |= static_cast<std::uint32_t>(static_cast<unsigned char>(in_[at + static_cast<std::size_t>(i)])) << (8 * i);
            return value;
        };
        const std::uint32_t length = word(4);
        if (in_.size() - 8 < length) return false;
        opcode = word(0);
        json = in_.substr(8, length);
        in_.erase(0, 8 + static_cast<std::size_t>(length));
        return true;
    }

private:
#ifdef _WIN32
    HANDLE pipe_ = INVALID_HANDLE_VALUE;
#elif !defined(__ANDROID__)
    bool connectTo(const std::string& path) {
        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        if (path.size() >= sizeof address.sun_path) return false;
        std::memcpy(address.sun_path, path.c_str(), path.size() + 1);
        const int fd = socket(AF_UNIX, SOCK_STREAM, 0);
        if (fd < 0) return false;
        if (connect(fd, reinterpret_cast<const sockaddr*>(&address), sizeof address) != 0) {
            ::close(fd);
            return false;
        }
#ifdef SO_NOSIGPIPE
        const int on = 1;
        setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
        socket_ = fd;
        return true;
    }
    int socket_ = -1;
#endif
    std::string in_;
};

}  // namespace

DiscordPresence::DiscordPresence() {
#ifndef __ANDROID__
    thread_ = std::thread([this] { run(); });
#endif
}

DiscordPresence::~DiscordPresence() {
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    wake_.notify_all();
    if (thread_.joinable()) thread_.join();
}

void DiscordPresence::set(std::string details, std::string state) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (revision_ != 0 && details == details_ && state == state_) return;
    details_ = std::move(details);
    state_ = std::move(state);
    ++revision_;
    wake_.notify_all();
}

void DiscordPresence::run() {
    using Clock = std::chrono::steady_clock;
    const bool verbose = std::getenv("FALCON_DISCORD_LOG") != nullptr;
    const auto started = static_cast<long long>(std::time(nullptr));  // (Discord counts "elapsed" from this)
    Link link;
    bool connected = false, ready = false;
    std::uint64_t sent = 0;
    std::uint64_t nonce = 0;
    Clock::time_point nextTry{}, nextSend{};

    std::unique_lock<std::mutex> lock(mutex_);
    while (!stop_) {
        const std::uint64_t revision = revision_;
        const std::string details = details_, state = state_;
        lock.unlock();

        const auto now = Clock::now();
        const auto drop = [&] {
            link.close();
            connected = ready = false;
            sent = 0;
            nextTry = now + kRetry;
        };
        if (!connected && now >= nextTry) {
            nextTry = now + kRetry;
            const nlohmann::json hello = {{"v", 1}, {"client_id", kClientId}};
            connected = link.open() && link.message(Handshake, hello.dump());
            if (!connected) link.close();
        }
        if (connected && !link.receive()) drop();
        std::uint32_t opcode = 0;
        std::string text;
        while (connected && link.next(opcode, text)) {
            const nlohmann::json message = nlohmann::json::parse(text, nullptr, false);
            if (opcode == Close) {
                falcon::log::line("discord: closed the connection\n");
                drop();
            } else if (message.is_object()) {
                const std::string event = message.contains("evt") && message["evt"].is_string() ? message["evt"].get<std::string>() : std::string();
                if (event == "READY") {
                    ready = true;
                    falcon::log::line("discord: connected\n");
                } else if (event == "ERROR") {
                    falcon::log::line("discord: refused the presence: %s\n", message.value("data", nlohmann::json::object()).dump().c_str());
                } else if (verbose) {
                    falcon::log::line("discord: %s\n", message.value("data", nlohmann::json::object()).dump().c_str());
                }
            }
        }
        if (ready && revision != sent && now >= nextSend) {
            nlohmann::json activity = {{"details", details},
                                             {"timestamps", {{"start", started}}},
                                             {"assets", {{"large_image", kImage}, {"large_text", "Falcon"}}}};
            if (!state.empty()) activity["state"] = state;  // (Discord refuses an empty line)
            const nlohmann::json command = {{"cmd", "SET_ACTIVITY"}, {"args", {{"pid", Link::processId()}, {"activity", activity}}}, {"nonce", std::to_string(++nonce)}};
            // (a name that is not UTF-8 must not end the thread)
            if (link.message(Frame, command.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace))) {
                sent = revision;
                nextSend = now + kSpacing;
            } else {
                drop();
            }
        }

        lock.lock();
        if (!stop_) wake_.wait_for(lock, std::chrono::milliseconds(500));
    }
}

}  // namespace falcon
