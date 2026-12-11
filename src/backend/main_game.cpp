#include "main_game.hpp"
#include <frontage-game.h>
#include <algorithm>
#include <charconv>
#include <chrono>
#include <memory>
#include <sstream>
#include <stdexcept>

namespace frontage::backend {
namespace {
const char* mode_key(Mode mode) { return mode == Mode::STORY ? "story" : "ctf"; }

void require(bool condition, const char* error) {
    if (!condition) throw std::invalid_argument(error);
}
unsigned side(const Json& value) {
    const auto number = value.get<int>();
    require(number == 0 || number == 1, "Invalid player side");
    return unsigned(number);
}
Phase read_phase(const std::string& phase) {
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
        result.push_back({c.at("key"), c.at("name"), c.at("kind"), c.at("cost"),
            c.value("hp", 0), c.value("attack", 0), c.value("range", 0), c.value("value", 0)});
    }
    return result;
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
    if (c.kind == "play" || c.kind == "reward" || c.kind == "buy" || c.kind == "remove") {
        std::string token;
        input >> token;
        int index = 0;
        const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), index);
        const size_t count = c.kind == "play" ? state.hand.size() :
            c.kind == "remove" ? state.deck.size() : state.choices.size();
        require(error == std::errc{} && end == token.data() + token.size() &&
            index > 0 && size_t(index) <= count, "Invalid legal command card index");
        c.index = index - 1;
    }
    if (c.kind == "move" || c.kind == "attack" || c.kind == "skill") {
        std::string token;
        input >> token;
        c.source = position(token, state.size);
        if (c.kind == "skill") {
            require(bool(input >> c.skill), "Missing legal command skill");
        }
    }
    for (std::string token; input >> token;) {
        c.targets.push_back(position(token, state.size));
    }
    return c;
}

MainState read_state(char* value, Mode mode) {
    const std::unique_ptr<char, decltype(&FrontageFreeString)> owned(value, FrontageFreeString);
    if (!owned) throw std::runtime_error("Frontage game DLL returned no JSON");
    const auto response = Json::parse(owned.get());
    const auto& data = response.at("state");
    const bool ok = response.at("ok");
    const auto error = response.value("error", std::string{});
    if (data.is_null()) throw std::runtime_error(error.empty() ? "Frontage game DLL returned no state" : error);
    require(data.at("mode") == mode_key(mode), "Unexpected Frontage game mode");
    MainState state;
    if (!ok) state.action_error = error.empty() ? "操作が拒否されました" : error;
    state.phase = read_phase(data.at("phase"));
    state.stage = data.value("stage", 0u);
    state.gold = data.at("gold");
    state.deck = read_cards(data.value("deck", Json::array()));
    state.choices = read_cards(data.at("choices"));
    const auto& battle = data.at("battle");
    const int size = battle.at("size");
    require(size >= 1 && size <= 7, "Unsupported Frontage board size");
    state.size = unsigned(size);
    state.turn = battle.at("turn");
    state.objective = battle.at("objective");
    state.active_side = side(battle.at("active_side"));
    state.hand_side = side(battle.at("hand_side"));
    state.winner = battle.at("winner");
    require(state.winner >= -1 && state.winner <= 2, "Invalid match result");
    const auto& players = battle.at("players");
    require(players.is_array() && players.size() == state.players.size(), "Expected two players");
    for (size_t i = 0; i < state.players.size(); ++i) {
        const auto& player = players[i];
        state.players[i] = {player.at("supply"), player.at("hand_count"), player.at("deck_count")};
    }
    state.hand = read_cards(battle.at("hand"));
    require(state.hand.size() <= 8 && state.hand.size() == size_t(state.players[state.hand_side].hand_count),
        "Unsupported hand size");
    require(mode != Mode::CTF || state.hand_side == state.active_side, "Received inactive CTF hand");
    const auto& cells = battle.at("cells");
    require(cells.is_array() && cells.size() == state.size * state.size, "Invalid cell count");
    for (const auto& data_cell : cells) {
        Cell cell{data_cell.at("position"), data_cell.at("blocked"), data_cell.at("castle"), {}, {}, {}};
        require(position(cell.position, state.size) == state.cells.size(), "Invalid board order");
        if (const auto land = data_cell.find("land"); land != data_cell.end()) {
            cell.land = Land{side(land->at("side")), land->at("income")};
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
    const auto& legal = data.at("legal");
    require(legal.is_array(), "Expected a legal command list");
    for (const auto& text : legal) state.legal.push_back(read_command(text.get<std::string>(), state));
    return state;
}
}

const MainCommand* MainState::find(std::string_view kind, int index) const {
    const auto it = std::ranges::find_if(legal, [&](const MainCommand& c) {
        return c.kind == kind && c.index == index;
    });
    return it == legal.end() ? nullptr : &*it;
}
MainSession::~MainSession() { stop(); }

void MainSession::start(Mode mode, std::int64_t seed) {
    stop();
    _mode = mode;
    _pending = std::async(std::launch::async, [this, mode, seed] {
        if (FrontageGameAPIVersion() != 1) throw std::runtime_error("Unsupported Frontage game API version");
        std::string name = mode_key(mode);
        _handle = FrontageCreateGame(name.data(), seed);
        if (!_handle) throw std::runtime_error("Could not start Frontage game");
        return read_state(FrontageGetGameState(_handle), mode);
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
    _handle = 0;
    _state = {};
    _error.clear();
    _status = Stage::OFFLINE;
}
bool MainSession::command(const MainCommand& command) {
    if (_status != Stage::READY) return false;
    _pending = std::async(std::launch::async, [handle = _handle, mode = _mode, text = command.text]() mutable {
        return read_state(FrontageApplyGameCommand(handle, text.data()), mode);
    });
    _status = Stage::BUSY;
    return true;
}
bool MainSession::poll() {
    if (!_pending.valid() || _pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
    try {
        _state = _pending.get();
        _status = Stage::READY;
    } catch (const std::exception& error) {
        _error = error.what();
        _status = Stage::ERROR_;
    }
    return true;
}
}
