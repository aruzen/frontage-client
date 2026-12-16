#pragma once
#include "main_game.hpp"
#include <memory>

namespace frontage::backend {
struct OnlineOptions {
    std::wstring address = L"127.0.0.1:8275";
    Mode mode = Mode::DUEL;
    std::filesystem::path deck;
    bool tls = false;
};

// The backend CLI owns matchmaking, revisions and TCP/TLS. Its JSON output
// contains the state for this connection and its stdin accepts legal commands.
class OnlineSession {
public:
    ~OnlineSession();
    void start(const OnlineOptions& options);
    void stop();
    bool poll();
    bool command(const MainCommand& command);
    Stage status() const { return _status; }
    const MainState& state() const { return _state; }
    const std::string& error() const { return _error; }
    std::optional<unsigned> side() const { return _side; }
private:
    struct Close { void operator()(void* handle) const; };
    using Handle = std::unique_ptr<void, Close>;
    void release_process();
    bool receive(std::string_view line);

    Handle _process, _input, _output;
    std::string _buffer, _error;
    MainState _state;
    Stage _status = Stage::OFFLINE;
    Mode _mode = Mode::DUEL;
    std::optional<unsigned> _side;
};
}
