#include "main_game.hpp"
#include "../global.hpp"
#include <frontage-game.h>
#ifdef _WIN32
#include <Windows.h>
#else
#include <dlfcn.h>
#include <unistd.h>
#include <cstdlib>
#endif
#include <algorithm>
#include <charconv>
#include <chrono>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>

namespace frontage::backend {
const char* mode_key(Mode mode) {
    switch (mode) {
    case Mode::DUEL: return "duel";
    case Mode::SIEGE: return "siege";
    case Mode::CTF: return "ctf";
    default: return "story";
    }
}
Mode read_mode(std::string_view name) {
    if (name == "story") return Mode::STORY;
    if (name == "duel") return Mode::DUEL;
    if (name == "siege") return Mode::SIEGE;
    if (name == "ctf") return Mode::CTF;
    throw std::invalid_argument("未対応の対戦モードです");
}
namespace {

struct ReplayExports {
    int (*start)(std::uint64_t) = nullptr;
    char* (*get)(std::uint64_t) = nullptr;
};
const ReplayExports& replay_exports() {
    // The recording functions are optional additions to ABI 2.
    static const ReplayExports functions = [] {
        ReplayExports result;
#ifdef _WIN32
        if (const auto module = GetModuleHandleW(L"frontage-game.dll")) {
            result.start = reinterpret_cast<decltype(result.start)>(GetProcAddress(module, "FrontageStartGameReplay"));
            result.get = reinterpret_cast<decltype(result.get)>(GetProcAddress(module, "FrontageGetGameReplay"));
        }
#else
        result.start = reinterpret_cast<decltype(result.start)>(dlsym(RTLD_DEFAULT, "FrontageStartGameReplay"));
        result.get = reinterpret_cast<decltype(result.get)>(dlsym(RTLD_DEFAULT, "FrontageGetGameReplay"));
#endif
        return result;
    }();
    return functions;
}

struct ComputerExports {
    std::uint64_t (*load)(char*) = nullptr;
    char* (*suggest)(std::uint64_t, std::uint64_t) = nullptr;
    int (*free)(std::uint64_t) = nullptr;
    int (*viewer)(std::uint64_t, int) = nullptr;
    bool available() const { return load && suggest && free && viewer; }
};
const ComputerExports& computer_exports() {
    // Trained models and the viewer are optional additions to ABI 2.
    static const ComputerExports functions = [] {
        ComputerExports result;
#ifdef _WIN32
        if (const auto module = GetModuleHandleW(L"frontage-game.dll")) {
            result.load = reinterpret_cast<decltype(result.load)>(GetProcAddress(module, "FrontageLoadPolicy"));
            result.suggest = reinterpret_cast<decltype(result.suggest)>(GetProcAddress(module, "FrontageSuggestCommand"));
            result.free = reinterpret_cast<decltype(result.free)>(GetProcAddress(module, "FrontageFreePolicy"));
            result.viewer = reinterpret_cast<decltype(result.viewer)>(GetProcAddress(module, "FrontageSetGameViewer"));
        }
#else
        result.load = reinterpret_cast<decltype(result.load)>(dlsym(RTLD_DEFAULT, "FrontageLoadPolicy"));
        result.suggest = reinterpret_cast<decltype(result.suggest)>(dlsym(RTLD_DEFAULT, "FrontageSuggestCommand"));
        result.free = reinterpret_cast<decltype(result.free)>(dlsym(RTLD_DEFAULT, "FrontageFreePolicy"));
        result.viewer = reinterpret_cast<decltype(result.viewer)>(dlsym(RTLD_DEFAULT, "FrontageSetGameViewer"));
#endif
        return result;
    }();
    return functions;
}

void require(bool condition, const char* error) {
    if (!condition) throw std::invalid_argument(error);
}
unsigned side(const Json& value) {
    const auto number = value.get<int>();
    require(number == 0 || number == 1, "Invalid player side");
    return unsigned(number);
}
Phase read_phase(const std::string& phase) {
    if (phase == "leader_select") return Phase::LEADER_SELECT;
    if (phase == "battle") return Phase::BATTLE;
    if (phase == "reward") return Phase::REWARD;
    if (phase == "branch") return Phase::BRANCH;
    if (phase == "merchant") return Phase::MERCHANT;
    if (phase == "won") return Phase::WON;
    if (phase == "lost") return Phase::LOST;
    if (phase == "ended") return Phase::ENDED;
    throw std::invalid_argument("Unknown Frontage game phase");
}
std::vector<MainCard> read_cards(const Json& cards) {
    require(cards.is_array(), "Expected a card list");
    std::vector<MainCard> result;
    for (const auto& c : cards) {
        MainCard card{c.at("key"), c.at("name"), c.at("kind"), c.at("cost"),
            c.value("hp", 0), c.value("attack", 0), c.value("range", 0), c.value("value", 0),
            c.value("material_cost", MaterialAmounts{}), c.value("required_lands", std::vector<std::string>{}),
            c.value("produces", std::string{}), {}};
        if (const auto effects = c.find("effects"); effects != c.end()) {
            for (const auto& effect : *effects)
                card.effects.push_back({effect.at("effect"), effect.at("target"), effect.at("amount")});
        }
        if (card.material_cost.empty() && card.cost > 0) card.material_cost.emplace("AETHER", card.cost);
        if (card.produces.empty() && card.kind == "land") card.produces = "AETHER";
        result.push_back(std::move(card));
    }
    return result;
}
Leader read_leader(const Json& value) {
    return {value.at("key"), value.at("name"), value.at("material"), value.at("skill"),
        value.at("skill_name"), value.at("description"), value.at("active"), value.at("target"),
        read_cards(value.value("starter_cards", Json::array()))};
}
unsigned position(std::string_view token, unsigned size) {
    require(token.size() == 2 && token[0] >= 'A' && token[1] >= '1' &&
        unsigned(token[0] - 'A') < size && unsigned(token[1] - '1') < size,
        "Invalid cell position");
    return unsigned(token[1] - '1') * size + unsigned(token[0] - 'A');
}

// Interpret the UI arguments of a legal command while preserving the exact text sent by Go.
MainCommand read_command(std::string text, const MainState& state) {
    MainCommand c;
    c.text = std::move(text);
    std::istringstream input(c.text);
    input >> c.kind;
    if (c.kind == "play" || c.kind == "reward" || c.kind == "buy" || c.kind == "remove" || c.kind == "leader") {
        std::string token;
        input >> token;
        int index = 0;
        const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), index);
        const size_t count = c.kind == "play" ? state.hand.size() :
            c.kind == "remove" ? state.deck.size() :
            c.kind == "leader" ? state.leader_choices.size() : state.choices.size();
        require(error == std::errc{} && end == token.data() + token.size() &&
            index > 0 && size_t(index) <= count, "Invalid legal command card index");
        c.index = index - 1;
    }
    if (c.kind == "move" || c.kind == "attack" || c.kind == "skill") {
        std::string token;
        input >> token;
        c.source = position(token, state.size);
        if (c.kind == "skill") require(bool(input >> c.skill), "Missing legal command skill");
    }
    for (std::string token; input >> token;) {
        c.targets.push_back(position(token, state.size));
    }
    return c;
}

void read_battle(MainState& state, const Json& battle, Mode mode, std::optional<unsigned> recipient) {
    const int size = battle.at("size");
    require(size >= 1 && size <= 7, "Unsupported Frontage board size");
    state.size = unsigned(size);
    state.turn = battle.at("turn");
    state.objective = battle.at("objective").get<std::string>();
    state.active_side = side(battle.at("active_side"));
    state.hand_side = side(battle.at("hand_side"));
    state.winner = battle.at("winner");
    require(state.winner >= -1 && state.winner <= 2, "Invalid match result");
    const auto& players = battle.at("players");
    require(players.is_array() && players.size() == state.players.size(), "Expected two players");
    for (size_t i = 0; i < state.players.size(); ++i) {
        const auto& player = players[i];
        state.players[i] = {player.at("hand_count"), player.at("deck_count"),
            player.value("materials", MaterialAmounts{{"AETHER", player.at("supply").get<int>()}}),
            player.value("primary_material", std::string("AETHER"))};
    }
    state.hand = read_cards(battle.at("hand"));
    require(state.hand.size() <= 8 && state.hand.size() == size_t(state.players[state.hand_side].hand_count),
        "Unsupported hand size");
    require(state.hand_side == recipient.value_or(mode == Mode::STORY ? 0 : state.active_side),
        "Received another player's hand");
    const auto& cells = battle.at("cells");
    require(cells.is_array() && cells.size() == state.size * state.size, "Invalid cell count");
    for (const auto& data_cell : cells) {
        Cell cell{data_cell.at("position"), data_cell.at("blocked"), data_cell.at("castle"), {}, {}, {}};
        require(position(cell.position, state.size) == state.cells.size(), "Invalid board order");
        if (const auto land = data_cell.find("land"); land != data_cell.end()) {
            cell.land = Land{side(land->at("side")), land->at("income"), land->value("material", std::string("AETHER"))};
        }
        if (const auto wall = data_cell.find("wall"); wall != data_cell.end()) {
            cell.wall = Wall{side(wall->at("side")), wall->at("hp")};
        }
        if (const auto p = data_cell.find("piece"); p != data_cell.end()) {
            cell.piece = MainPiece{p->at("key"), p->at("name"), side(p->at("side")), p->at("hp"),
                p->at("max_hp"), p->at("attack"), p->at("ready"), p->value("skills", std::vector<std::string>{})};
        }
        state.cells.push_back(std::move(cell));
    }
}

MainState read_snapshot(const Json& data, Mode mode, std::optional<unsigned> recipient = std::nullopt) {
    require(data.at("mode") == mode_key(mode), "Unexpected Frontage game mode");
    MainState state;
    state.phase = read_phase(data.at("phase"));
    state.stage = data.value("stage", 0u);
    state.gold = data.at("gold");
    state.deck = read_cards(data.value("deck", Json::array()));
    state.choices = read_cards(data.at("choices"));
    if (const auto leaders = data.find("leaders"); leaders != data.end()) {
        require(leaders->is_array() && leaders->size() == state.leaders.size(), "Invalid leader assignments");
        for (size_t i = 0; i < state.leaders.size(); ++i) {
            if (!(*leaders)[i].is_null()) state.leaders[i] = read_leader((*leaders)[i]);
        }
    }
    if (state.phase == Phase::LEADER_SELECT) {
        state.select_side = side(data.at("select_side"));
        const auto& leaders = data.at("leader_choices");
        require(leaders.is_array() && !leaders.empty(), "Missing leader choices");
        for (const auto& leader : leaders) state.leader_choices.push_back(read_leader(leader));
    } else {
        read_battle(state, data.at("battle"), mode, recipient);
    }
    return state;
}

void read_legal(MainState& state, const Json& data) {
    const auto& legal = data.at("legal");
    require(legal.is_array(), "Expected a legal command list");
    for (const auto& text : legal) state.legal.push_back(read_command(text.get<std::string>(), state));
}

std::optional<unsigned> deciding_side(const MainState& state) {
    if (state.phase == Phase::LEADER_SELECT) return state.select_side;
    if (state.phase == Phase::BATTLE) return state.active_side;
    return std::nullopt;
}

// With a viewer, the DLL shows only that side's hand, so the other side's
// legal commands would index cards this state does not have. Leave them out.
// Leader choices are public, and the player makes them for both sides.
MainState read_state(char* value, Mode mode, std::optional<unsigned> viewer = std::nullopt) {
    const std::unique_ptr<char, decltype(&FrontageFreeString)> owned(value, FrontageFreeString);
    if (!owned) throw std::runtime_error("Frontage game DLL returned no JSON");
    const auto response = Json::parse(owned.get());
    const auto& data = response.at("state");
    const auto error = response.value("error", std::string{});
    if (data.is_null()) throw std::runtime_error(error.empty() ? "Frontage game DLL returned no state" : error);
    auto state = read_snapshot(data, mode, viewer);
    if (!response.at("ok").get<bool>()) state.action_error = error.empty() ? "操作が拒否されました" : error;
    if (!viewer || state.phase == Phase::LEADER_SELECT || deciding_side(state).value_or(*viewer) == *viewer) read_legal(state, data);
    return state;
}
}

MainState read_online_snapshot(const Json& packet, Mode mode, unsigned recipient) {
    const auto& data = packet.at("state");
    auto state = read_snapshot(data, mode, recipient);
    state.action_error = packet.value("error", std::string{});
    if (const auto winner = packet.find("winner"); winner != packet.end()) {
        state.winner = winner->get<int>();
        require(state.winner >= 0 && state.winner <= 2, "Invalid online result");
        state.result_reason = packet.value("reason", std::string{});
        state.phase = Phase::ENDED;
    } else if ((state.phase == Phase::LEADER_SELECT && state.select_side == recipient) ||
               (state.phase == Phase::BATTLE && state.active_side == recipient)) {
        read_legal(state, data);
    }
    return state;
}

MainReplay load_replay(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("リプレイファイルを開けません");
    std::string line;
    if (!std::getline(input, line)) throw std::runtime_error("リプレイファイルが空です");
    const auto header = Json::parse(line, nullptr, false);
    require(header.is_object() && header.contains("format") && header["format"] == "frontage-replay" &&
        header.contains("version") && header["version"] == 1, "未対応のリプレイ形式またはバージョンです");
    MainReplay replay;
    while (std::getline(input, line)) {
        if (line.find_first_not_of(" \t\r") == std::string::npos) continue;
        try {
            const auto frame = Json::parse(line);
            const auto& data = frame.at("state");
            auto command = frame.value("command", std::string{});
            require(command.empty() == replay.frames.empty(), "Invalid replay command");
            if (replay.frames.empty()) {
                replay.mode = read_mode(data.at("mode").get<std::string>());
            }
            replay.frames.push_back({std::move(command), read_snapshot(data, replay.mode)});
        } catch (const std::exception&) {
            throw std::runtime_error("リプレイの手数 " + std::to_string(replay.frames.size()) + " を読み込めません");
        }
    }
    if (input.bad()) throw std::runtime_error("リプレイファイルの読み込みに失敗しました");
    require(!replay.frames.empty(), "リプレイに初期状態がありません");
    return replay;
}

const MainCommand* MainState::find(std::string_view kind, int index) const {
    const auto it = std::ranges::find_if(legal, [&](const MainCommand& c) {
        return c.kind == kind && c.index == index;
    });
    return it == legal.end() ? nullptr : &*it;
}
MainSession::~MainSession() { stop(); }

std::filesystem::path computer_model(Mode mode) {
    return executable_directory() / "models" / (std::string(mode_key(mode)) + ".safetensors");
}
bool computer_available(Mode mode) {
    std::error_code error;
    return (mode == Mode::DUEL || mode == Mode::CTF) && computer_exports().available() &&
        std::filesystem::is_regular_file(computer_model(mode), error);
}

void MainSession::start(Mode mode, std::int64_t seed, std::optional<ComputerOptions> computer) {
    stop();
    _mode = mode;
    _computer = std::move(computer);
    _pending = std::async(std::launch::async, [this, mode, seed, computer = _computer] {
        const auto version = FrontageGameAPIVersion();
        if (version != 1 && version != 2) throw std::runtime_error("Unsupported Frontage game API version");
        if (version == 1 && (mode == Mode::DUEL || mode == Mode::SIEGE))
            throw std::runtime_error("決闘と攻城戦には本編C API v2が必要です");
        std::string name = mode_key(mode);
        _handle = FrontageCreateGame(name.data(), seed);
        if (!_handle) throw std::runtime_error("Could not start Frontage game");
        const auto& replay = replay_exports();
        _recording = replay.start && replay.get && replay.start(_handle) == 0;
        std::optional<unsigned> viewer;
        if (computer) {
            const auto& exports = computer_exports();
            if (!exports.available())
                throw std::runtime_error("AIとの対戦には FrontageLoadPolicy と FrontageSetGameViewer を公開する本編C APIが必要です");
            require(computer->side <= 1, "Invalid computer side");
            const auto utf8 = computer->model.u8string();
            std::string path(reinterpret_cast<const char*>(utf8.data()), utf8.size());
            _policy = exports.load(path.data());
            if (!_policy) throw std::runtime_error("AIのモデルを読み込めません: " + path);
            viewer = 1 - computer->side;
            if (exports.viewer(_handle, int(*viewer)) != 0) throw std::runtime_error("AI対戦の表示を設定できません");
        }
        return Update{read_state(FrontageGetGameState(_handle), mode, viewer), {}};
    });
    _status = Stage::STARTING;
}
void MainSession::stop() {
    // The main-game ABI has no cancellation entry point. Finish the current call before closing.
    if (_pending.valid()) {
        _pending.wait();
        _pending = {};
    }
    if (_handle) FrontageCloseGame(_handle);
    if (_policy) computer_exports().free(_policy);
    _handle = _policy = 0;
    _recording = false;
    _computer.reset();
    _next_computer.reset();
    _computer_command.clear();
    _state = {};
    _error.clear();
    _status = Stage::OFFLINE;
}
bool MainSession::computer_turn() const {
    return _computer && _status != Stage::ERROR_ && _status != Stage::STARTING &&
        _state.phase == Phase::BATTLE && _state.active_side == _computer->side;
}
bool MainSession::choosing_computer_leader() const {
    return _computer && _status == Stage::READY && _state.phase == Phase::LEADER_SELECT &&
        _state.select_side == _computer->side;
}
bool MainSession::randomize_computer_leader() {
    if (!choosing_computer_leader()) return false;
    play_computer();
    _status = Stage::BUSY;
    return true;
}
void MainSession::play_computer() {
    const auto viewer = 1 - _computer->side;
    _pending = std::async(std::launch::async, [handle = _handle, policy = _policy, mode = _mode, viewer] {
        const std::unique_ptr<char, decltype(&FrontageFreeString)> owned(
            computer_exports().suggest(handle, policy), FrontageFreeString);
        if (!owned) throw std::runtime_error("AIの応答がありません");
        const auto suggestion = Json::parse(owned.get());
        if (!suggestion.value("ok", false))
            throw std::runtime_error("AIが手を選べませんでした: " + suggestion.value("error", std::string{}));
        auto command = suggestion.at("command").get<std::string>();
        auto state = read_state(FrontageApplyGameCommand(handle, command.data()), mode, viewer);
        // Go only suggests legal commands. A rejection would repeat forever, so stop here.
        if (!state.action_error.empty())
            throw std::runtime_error("AIの操作 " + command + " が拒否されました: " + state.action_error);
        return Update{std::move(state), std::move(command)};
    });
}
void MainSession::save_replay(const std::filesystem::path& path) const {
    if (!can_save_replay()) throw std::runtime_error("リプレイを保存できる状態ではありません");
    const std::unique_ptr<char, decltype(&FrontageFreeString)> data(replay_exports().get(_handle), FrontageFreeString);
    if (!data) throw std::runtime_error("バックエンドからリプレイを取得できません");

    // Write beside the destination so the existing file survives a failed write.
    const auto directory = std::filesystem::absolute(path).parent_path();
#ifdef _WIN32
    wchar_t temporary_name[MAX_PATH]{};
    if (!GetTempFileNameW(directory.c_str(), L"fgr", 0, temporary_name))
        throw std::runtime_error("保存先に一時ファイルを作成できません");
    const std::filesystem::path temporary(temporary_name);
#else
    auto temporary_name = (directory / ".frontage-replay-XXXXXX").string();
    const int descriptor = mkstemp(temporary_name.data());
    if (descriptor == -1) throw std::runtime_error("保存先に一時ファイルを作成できません");
    close(descriptor);
    const std::filesystem::path temporary(temporary_name);
#endif
    try {
        std::ofstream output(temporary, std::ios::binary);
        output << data.get();
        output.close();
        if (!output) throw std::runtime_error("リプレイを書き込めません");
        std::filesystem::rename(temporary, path);
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        throw std::runtime_error("リプレイを保存できませんでした");
    }
}
bool MainSession::command(const MainCommand& command) {
    if (_status != Stage::READY) return false;
    std::optional<unsigned> viewer;
    if (_computer) viewer = 1 - _computer->side;
    _pending = std::async(std::launch::async, [handle = _handle, mode = _mode, viewer, text = command.text]() mutable {
        return Update{read_state(FrontageApplyGameCommand(handle, text.data()), mode, viewer), {}};
    });
    _status = Stage::BUSY;
    return true;
}
bool MainSession::poll() {
    if (!_pending.valid()) {
        if (_next_computer && std::chrono::steady_clock::now() >= *_next_computer) {
            _next_computer.reset();
            play_computer();
        }
        return false;
    }
    if (_pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
    try {
        auto update = _pending.get();
        _state = std::move(update.state);
        if (!update.computer_command.empty()) _computer_command = std::move(update.computer_command);
        _status = Stage::READY;
    } catch (const std::exception& error) {
        _error = error.what();
        _status = Stage::ERROR_;
        return true;
    }
    // Keep the player's input closed until the computer has finished its decisions.
    if (computer_turn()) {
        _status = Stage::BUSY;
        _next_computer = std::chrono::steady_clock::now() + COMPUTER_INTERVAL;
    }
    return true;
}
}
