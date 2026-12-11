#pragma once
#include "state.hpp"
#include <future>
#include <string_view>

namespace frontage::backend {
enum class Mode { STORY, CTF };
enum class Phase { BATTLE, REWARD, BRANCH, MERCHANT, WON, LOST, ENDED };

struct MainCard {
    std::string key, name, kind;
    int cost, hp, attack, range, value;
};
struct MainPiece {
    std::string key, name;
    unsigned side;
    int hp, max_hp, attack;
    bool ready;
    std::vector<std::string> skills;
};
struct Land { unsigned side; int income; };
struct Wall { unsigned side; int hp; };
struct Cell {
    std::string position;
    bool blocked, castle;
    std::optional<Land> land;
    std::optional<MainPiece> piece;
    std::optional<Wall> wall;
};
struct MainPlayer { int supply, hand_count, deck_count; };
struct MainCommand {
    std::string text, kind;
    int index = -1;
    std::optional<unsigned> source;
    std::vector<unsigned> targets;
    std::string skill;
};
struct MainState {
    Phase phase = Phase::BATTLE;
    unsigned stage = 0, size = 0, turn = 0, active_side = 0, hand_side = 0;
    int gold = 0, winner = -1;
    std::string objective, action_error;
    std::array<MainPlayer, 2> players{};
    std::vector<Cell> cells;
    std::vector<MainCard> hand, choices, deck;
    std::vector<MainCommand> legal;
    const MainCommand* find(std::string_view kind, int index = -1) const;
};

// One DLL call at a time. Keep the last complete snapshot while Go processes an action.
class MainSession {
public:
    MainSession() = default;
    ~MainSession();
    MainSession(const MainSession&) = delete;
    MainSession& operator=(const MainSession&) = delete;
    void start(Mode mode, std::int64_t seed);
    void stop();
    bool command(const MainCommand& command);
    bool poll();
    Stage status() const { return _status; }
    const MainState& state() const { return _state; }
    const std::string& error() const { return _error; }
private:
    Mode _mode = Mode::STORY;
    std::uint64_t _handle = 0;
    Stage _status = Stage::OFFLINE;
    MainState _state;
    std::string _error;
    std::future<MainState> _pending;
};
}
