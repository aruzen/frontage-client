#include "state.hpp"
#include <stdexcept>
#include <set>

namespace frontage::backend {
namespace {
void require(bool value, const char* message) { if (!value) throw std::invalid_argument(message); }
unsigned dimension(const Json& value) {
    const int result = value.get<int>();
    require(result > 0 && result <= 32, "Invalid game board dimension");
    return unsigned(result);
}
std::vector<Skill> read_skills(const Json& data) {
    std::vector<Skill> result;
    if (const auto values = data.find("skills"); values != data.end()) {
        require(values->is_array() && values->size() <= 32, "Invalid skills");
        std::set<std::string> keys;
        for (const auto& value : *values) {
            Skill skill{value.at("key"), value.at("name"), value.at("description"), value.at("structure"),
                value.at("cost"), value.at("targets"), value.value("available", false)};
            require(!skill.key.empty() && keys.insert(skill.key).second && skill.cost >= 0 && skill.targets >= 0,
                "Invalid or duplicate skill definition");
            result.push_back(std::move(skill));
        }
    }
    return result;
}
Card card_definition(const Json& data, bool instance) {
    Card card{instance ? data.at("id").get<std::string>() : "", data.at("key"), data.at("name"),
        data.at("description"), data.at("effect"), data.at("icon"), data.at("cost"), data.at("targets"),
        data.at("hp"), data.at("atk"), data.at("range"), data.value("move_range", 0), data.value("summon_value", 0),
        data.value("on_summon", std::string{}), read_skills(data)};
    require(card.move_range >= 0 && card.summon_value >= 0, "Invalid card metadata");
    return card;
}
}
void GameState::receive(const Json& response, std::uint64_t expected) {
    require(response.at("version") == 1 && response.at("engine") == "frontage/sample-game", "Unsupported sample-game protocol");
    require(response.at("id").get<std::uint64_t>() == expected, "Unexpected game response ID");
    GameState next;
    next.revision = revision + 1; next.request_id = expected; next.initialized = true; next.stage = Stage::READY;
    next.command_ok = response.at("ok").get<bool>();
    next.action_error = response.at("error").get<std::string>();
    if (response.at("events").is_array()) next.events = response.at("events").get<std::vector<std::string>>();
    const auto& data = response.at("state");
    next.snapshot = data;
    next.width = dimension(data.at("width")); next.height = dimension(data.at("height"));
    const int side_value = data.at("side"), turn_value = data.at("turn"), winner_value = data.at("winner");
    require(side_value >= 0 && side_value <= 1 && turn_value > 0 && winner_value >= -1 && winner_value <= 2, "Invalid game phase");
    next.side = unsigned(side_value); next.turn = unsigned(turn_value); next.winner = winner_value;
    next.over = data.at("over").get<bool>(); next.hint = data.at("hint").get<std::string>();
    const auto& player_data = data.at("players");
    require(player_data.is_array() && player_data.size() == 2, "Game requires two players");
    for (size_t i = 0; i < 2; ++i) {
        const auto& p = player_data[i];
        next.players[i] = {p.at("hp"), p.at("mana"), p.at("max_mana"), p.at("hand"), p.at("deck")};
    }
    const auto& hand_data = data.at("hand");
    require(hand_data.is_array() && hand_data.size() <= 32, "Invalid hand");
    for (const auto& c : hand_data) next.hand.push_back(card_definition(c, true));
    if (const auto catalogue_data = data.find("catalogue"); catalogue_data != data.end()) {
        require(catalogue_data->is_array() && catalogue_data->size() <= 256, "Invalid card catalogue");
        std::set<std::string> keys;
        for (const auto& c : *catalogue_data) {
            auto card = card_definition(c, false);
            require(!card.key.empty() && keys.insert(card.key).second, "Duplicate or empty catalogue key");
            next.catalogue.push_back(std::move(card));
        }
    }
    std::set<unsigned> occupied;
    for (const auto& p : data.at("pieces")) {
        const int x = p.at("x"), y = p.at("y"), piece_side = p.at("side");
        require(x >= 0 && unsigned(x) < next.width && y >= 0 && unsigned(y) < next.height && piece_side >= 0 && piece_side < 2, "Piece outside board");
        require(occupied.insert(unsigned(y) * next.width + unsigned(x)).second, "Overlapping game pieces");
        Piece piece{p.at("id"), p.at("key"), p.at("name"), p.at("icon"), unsigned(x), unsigned(y), unsigned(piece_side),
            p.at("hp"), p.at("max_hp"), p.at("atk"), p.at("range"), p.at("ready"), p.at("frozen"),
            p.value("shield", 0), p.value("poison_turns", 0), p.value("move_range", 0), read_skills(p)};
        require(piece.shield >= 0 && piece.poison_turns >= 0 && piece.move_range >= 0, "Invalid piece status");
        next.pieces.push_back(std::move(piece));
    }
    if (const auto values = data.find("structure_catalogue"); values != data.end()) {
        require(values->is_array() && values->size() <= 256, "Invalid structure catalogue");
        std::set<std::string> keys;
        for (const auto& value : *values) {
            StructureDefinition definition{value.at("key"), value.at("name"), value.at("description"), value.at("icon"), value.at("hp")};
            require(!definition.key.empty() && keys.insert(definition.key).second && definition.hp > 0, "Invalid structure definition");
            next.structure_catalogue.push_back(std::move(definition));
        }
    }
    if (const auto values = data.find("structures"); values != data.end()) {
        require(values->is_array(), "Invalid structures");
        std::set<unsigned> cells;
        for (const auto& value : *values) {
            const int x = value.at("x"), y = value.at("y"), owner = value.at("side");
            require(x >= 0 && unsigned(x) < next.width && y >= 0 && unsigned(y) < next.height && owner >= 0 && owner < 2,
                "Structure outside board");
            require(cells.insert(unsigned(y) * next.width + unsigned(x)).second, "Overlapping structures");
            Structure structure{value.at("id"), value.at("key"), value.at("name"), value.at("description"), value.at("icon"),
                unsigned(x), unsigned(y), unsigned(owner), value.at("hp"), value.at("max_hp"), value.at("shield")};
            require(structure.hp > 0 && structure.max_hp > 0 && structure.hp <= structure.max_hp && structure.shield >= 0,
                "Invalid structure state");
            next.structures.push_back(std::move(structure));
        }
    }
    for (const auto& c : data.at("legal")) {
        LegalCommand command{c.at("command"), c.at("kind"), c.at("card"), c.at("targets").get<std::vector<unsigned>>(), {}, std::nullopt};
        for (const auto cell : command.targets) require(cell < next.width * next.height, "Command target outside board");
        if (command.kind == "play") require(command.card >= 0 && size_t(command.card) < next.hand.size(), "Invalid hand index");
        if (command.kind == "skill") {
            const int source_cell = c.at("source");
            command.skill = c.at("skill").get<std::string>();
            require(source_cell >= 0 && unsigned(source_cell) < next.width * next.height && !command.skill.empty(), "Invalid skill source");
            command.source = unsigned(source_cell);
            const auto* actor = next.piece_at(*command.source);
            require(actor != nullptr, "Skill source has no unit");
            bool known = false;
            for (const auto& skill : actor->skills)
                if (skill.key == command.skill && size_t(skill.targets) == command.targets.size()) known = true;
            require(known, "Unknown skill command");
        }
        next.legal.push_back(std::move(command));
    }
    const auto& statistics = data.at("stats");
    next.stats = {statistics.at("effects"), statistics.at("moves"), statistics.at("attacks"), statistics.at("deaths"), statistics.at("cards").get<std::map<std::string, int>>(),
        statistics.value("skills", 0), statistics.value("structures_built", 0), statistics.value("structures_destroyed", 0)};
    require(next.stats.skills >= 0 && next.stats.structures_built >= 0 && next.stats.structures_destroyed >= 0, "Invalid construction statistics");
    *this = std::move(next);
}
const Piece* GameState::piece_at(unsigned cell) const {
    for (const auto& piece : pieces) if (piece.y * width + piece.x == cell) return &piece;
    return nullptr;
}
const Structure* GameState::structure_at(unsigned cell) const {
    for (const auto& structure : structures) if (structure.y * width + structure.x == cell) return &structure;
    return nullptr;
}
}
