#pragma once
#include <frontage_json.hpp>
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace frontage::backend {
using Json = nlohmann::json;
enum class Stage { OFFLINE, STARTING, READY, BUSY, ERROR_ };
struct Player { int hp = 0, mana = 0, max_mana = 0, hand = 0, deck = 0; };
struct Skill {
    std::string key, name, description, structure;
    int cost = 0, targets = 0;
    bool available = false;
};
struct Card {
    std::string id, key, name, description, effect, icon;
    int cost = 0, targets = 0, hp = 0, atk = 0, range = 0;
    int move_range = 0, summon_value = 0;
    std::string on_summon;
    std::vector<Skill> skills;
};
struct Piece {
    std::string id, key, name, icon;
    unsigned x = 0, y = 0, side = 0;
    int hp = 0, max_hp = 0, atk = 0, range = 0;
    bool ready = false, frozen = false;
    int shield = 0, poison_turns = 0, move_range = 0;
    std::vector<Skill> skills;
};
struct StructureDefinition {
    std::string key, name, description, icon;
    int hp = 0;
};
struct Structure {
    std::string id, key, name, description, icon;
    unsigned x = 0, y = 0, side = 0;
    int hp = 0, max_hp = 0, shield = 0;
};
struct LegalCommand {
    std::string command, kind;
    int card = -1;
    std::vector<unsigned> targets;
    std::string skill;
    std::optional<unsigned> source;
};
struct Statistics {
    int effects = 0, moves = 0, attacks = 0, deaths = 0;
    std::map<std::string, int> cards;
    int skills = 0, structures_built = 0, structures_destroyed = 0;
};
struct GameState {
    Stage stage = Stage::OFFLINE;
    bool initialized = false, over = false, command_ok = true;
    unsigned width = 0, height = 0, side = 0, turn = 0;
    int winner = -1;
    std::uint64_t revision = 0, request_id = 0;
    std::array<Player, 2> players;
    std::vector<Card> hand, catalogue;
    std::vector<Piece> pieces;
    std::vector<Structure> structures;
    std::vector<StructureDefinition> structure_catalogue;
    std::vector<LegalCommand> legal;
    std::vector<std::string> events;
    Statistics stats;
    std::string hint, error, action_error;
    Json snapshot;
    void receive(const Json& response, std::uint64_t expected);
    const Piece* piece_at(unsigned cell) const;
    const Structure* structure_at(unsigned cell) const;
};
}
