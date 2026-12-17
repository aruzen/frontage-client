#pragma once
#include "state.hpp"
#include <chrono>
#include <filesystem>
#include <future>
#include <string_view>

namespace frontage::backend {
enum class Mode { STORY, DUEL, SIEGE, CTF };
const char* mode_key(Mode mode);
Mode read_mode(std::string_view name);
enum class Phase { LEADER_SELECT, BATTLE, REWARD, BRANCH, MERCHANT, WON, LOST, ENDED };
using MaterialAmounts = std::map<std::string, int>;

struct CardEffect {
    std::string effect, target;
    int amount;
};
struct MainCard {
    std::string key, name, kind;
    int cost, hp, attack, range, value;
    MaterialAmounts material_cost;
    std::vector<std::string> required_lands;
    std::string produces;
    std::vector<CardEffect> effects;
};
struct Leader {
    std::string key, name, material, skill, skill_name, description;
    bool active, target;
    std::vector<MainCard> starter_cards;
};
struct MainPiece {
    std::string key, name;
    unsigned side;
    int hp, max_hp, attack;
    bool ready;
    std::vector<std::string> skills;
};
struct Land { unsigned side; int income; std::string material; };
struct Wall { unsigned side; int hp; };
struct Cell {
    std::string position;
    bool blocked, castle;
    std::optional<Land> land;
    std::optional<MainPiece> piece;
    std::optional<Wall> wall;
};
struct MainPlayer { int hand_count, deck_count; MaterialAmounts materials; std::string primary_material; };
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
    std::string objective, action_error, result_reason;
    std::array<MainPlayer, 2> players{};
    std::optional<unsigned> select_side;
    std::array<std::optional<Leader>, 2> leaders;
    std::vector<Cell> cells;
    std::vector<MainCard> hand, choices, deck;
    std::vector<Leader> leader_choices;
    std::vector<MainCommand> legal;
    const MainCommand* find(std::string_view kind, int index = -1) const;
};
MainState read_online_snapshot(const Json& packet, Mode mode, unsigned side);

struct MainReplayFrame {
    std::string command;
    MainState state;
};
struct MainReplay {
    Mode mode = Mode::STORY;
    std::vector<MainReplayFrame> frames;
};
MainReplay load_replay(const std::filesystem::path& path);

// A trained model playing one side of a duel or CTF through the game DLL.
struct ComputerOptions {
    std::filesystem::path model;
    unsigned side = 1;
};
// The released model for a mode beside the executable, models/<mode>.safetensors.
std::filesystem::path computer_model(Mode mode);
bool computer_available(Mode mode);

// One DLL call at a time. Keep the last complete snapshot while Go processes an action.
class MainSession {
public:
    // Pause between the computer's commands so the player can follow them.
    static constexpr auto COMPUTER_INTERVAL = std::chrono::milliseconds(450);
    MainSession() = default;
    ~MainSession();
    MainSession(const MainSession&) = delete;
    MainSession& operator=(const MainSession&) = delete;
    void start(Mode mode, std::int64_t seed, std::optional<ComputerOptions> computer = std::nullopt);
    void stop();
    bool command(const MainCommand& command);
    bool poll();
    bool can_save_replay() const { return _status == Stage::READY && _recording; }
    void save_replay(const std::filesystem::path& path) const;
    Stage status() const { return _status; }
    const MainState& state() const { return _state; }
    const std::string& error() const { return _error; }
    std::optional<unsigned> computer_side() const { return _computer ? std::optional(_computer->side) : std::nullopt; }
    // True while the computer plays its battle turn; the player's commands wait until it returns.
    bool computer_turn() const;
    // The player picks the computer's leader, and with it the starter deck.
    bool choosing_computer_leader() const;
    // Leave that choice to the seed instead.
    bool randomize_computer_leader();
    const std::string& computer_command() const { return _computer_command; }
private:
    struct Update {
        MainState state;
        std::string computer_command;
    };
    void play_computer();

    Mode _mode = Mode::STORY;
    std::uint64_t _handle = 0, _policy = 0;
    bool _recording = false;
    Stage _status = Stage::OFFLINE;
    MainState _state;
    std::string _error, _computer_command;
    std::optional<ComputerOptions> _computer;
    std::optional<std::chrono::steady_clock::time_point> _next_computer;
    std::future<Update> _pending;
};
}
