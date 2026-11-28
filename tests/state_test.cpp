#include "backend/state.hpp"
#include <iostream>
#include <stdexcept>

namespace {
using namespace frontage::backend;
void check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
template<class Callback> void rejects(Callback callback) {
    bool rejected = false;
    try { callback(); } catch (const std::exception&) { rejected = true; }
    check(rejected, "Invalid backend snapshot was accepted");
}
}
int main() {
    try {
        const Json player{{"hp", 20}, {"mana", 4}, {"max_mana", 4}, {"hand", 0}, {"deck", 24}};
        Json packet{{"version", 1}, {"engine", "frontage/sample-game"}, {"id", 0}, {"ok", true}, {"error", ""}, {"events", nullptr},
            {"state", {{"width", 5}, {"height", 5}, {"side", 0}, {"turn", 1}, {"winner", -1}, {"over", false}, {"hint", "end"},
                {"players", Json::array({player, player})}, {"pieces", Json::array()}, {"hand", Json::array()},
                {"legal", Json::array({{{"command", "end"}, {"kind", "end"}, {"card", 0}, {"targets", Json::array()}}})},
                {"stats", {{"effects", 0}, {"moves", 0}, {"attacks", 0}, {"deaths", 0}, {"cards", Json::object()}}}}}};
        GameState state;
        state.receive(packet, 0);
        check(state.width == 5 && state.turn == 1 && state.hand.empty() && state.legal[0].command == "end", "Game snapshot changed server state");
        const auto original = state.snapshot;
        auto rejected = packet;
        rejected["version"] = 99;
        rejects([&] { state.receive(rejected, 0); });
        rejects([&] { state.receive(packet, 1); });
        rejected = packet; rejected["state"]["width"] = -1;
        rejects([&] { state.receive(rejected, 0); });
        check(state.snapshot == original && state.revision == 1, "Rejected snapshot partly changed the live state");
        packet["ok"] = false; packet["error"] = "illegal command";
        state.receive(packet, 0);
        check(!state.command_ok && state.action_error == "illegal command" && state.snapshot == original, "Game rejection changed board state");
        // Additive version-1 fields are optional for older DLLs, but must survive when present.
        check(state.catalogue.empty(), "Old version-1 packets invented a catalogue");
        const Json scout{{"key", "scout"}, {"name", "風走りの斥候"}, {"description", "距離2以内へ移動"},
            {"effect", "summon"}, {"icon", "R"}, {"cost", 1}, {"targets", 1}, {"hp", 2}, {"atk", 1}, {"range", 1},
            {"move_range", 2}, {"on_summon", ""}, {"summon_value", 0}};
        auto cleric = scout;
        cleric["key"] = "cleric"; cleric["on_summon"] = "heal"; cleric["summon_value"] = 3;
        packet["state"]["catalogue"] = Json::array({scout, cleric});
        auto instance = scout; instance["id"] = "card-1";
        packet["state"]["hand"] = Json::array({instance});
        packet["state"]["pieces"] = Json::array({{{"id", "unit-1"}, {"key", "scout"}, {"name", "風走りの斥候"}, {"icon", "R"},
            {"x", 1}, {"y", 3}, {"side", 1}, {"hp", 2}, {"max_hp", 2}, {"atk", 1}, {"range", 1},
            {"ready", false}, {"frozen", true}, {"shield", 3}, {"poison_turns", 2}, {"move_range", 2}}});
        state.receive(packet, 0);
        check(state.catalogue.size() == 2 && state.catalogue[1].on_summon == "heal" && state.catalogue[1].summon_value == 3 &&
              state.hand[0].move_range == 2, "Expansion card metadata was lost");
        check(state.piece_at(16) && state.piece_at(16)->shield == 3 && state.piece_at(16)->poison_turns == 2 &&
              state.piece_at(16)->move_range == 2 && state.piece_at(16)->frozen, "Expansion unit statuses were lost");
        const auto expanded = state.snapshot;
        rejected = packet; rejected["state"]["pieces"][0]["poison_turns"] = -1;
        rejects([&] { state.receive(rejected, 0); });
        rejected = packet; rejected["state"]["catalogue"].push_back(scout);
        rejects([&] { state.receive(rejected, 0); });
        check(state.snapshot == expanded && state.revision == 3, "Rejected expansion packet partly changed live state");
        const Json build{{"key", "build"}, {"name", "建設"}, {"description", "同じマスに防壁を建てる"},
            {"structure", "barricade"}, {"cost", 1}, {"targets", 0}};
        auto architect = scout;
        architect["key"] = "architect"; architect["skills"] = Json::array({build});
        packet["state"]["catalogue"].push_back(architect);
        packet["state"]["hand"][0]["skills"] = Json::array({build});
        auto active_skill = build; active_skill["available"] = true;
        packet["state"]["pieces"][0]["skills"] = Json::array({active_skill});
        packet["state"]["structure_catalogue"] = Json::array({{{"key", "barricade"}, {"name", "防壁"}, {"description", "移動先をふさぐ建物"}, {"icon", "#"}, {"hp", 6}}});
        packet["state"]["structures"] = Json::array({{{"id", "building-1"}, {"key", "barricade"}, {"name", "防壁"},
            {"description", "移動先をふさぐ建物"}, {"icon", "#"}, {"x", 1}, {"y", 3}, {"side", 0}, {"hp", 4}, {"max_hp", 6}, {"shield", 2}}});
        packet["state"]["legal"].push_back({{"command", "skill B4 build"}, {"kind", "skill"}, {"card", 0},
            {"source", 16}, {"skill", "build"}, {"targets", Json::array()}});
        packet["state"]["stats"]["skills"] = 2;
        packet["state"]["stats"]["structures_built"] = 2;
        packet["state"]["stats"]["structures_destroyed"] = 1;
        state.receive(packet, 0);
        check(state.catalogue.back().skills[0].key == "build" && state.hand[0].skills[0].cost == 1 &&
              state.piece_at(16)->skills[0].available, "Skill definitions or availability were lost");
        check(state.structure_at(16) && state.structure_at(16)->hp == 4 && state.structure_at(16)->shield == 2 &&
              state.structure_catalogue[0].hp == 6, "The independent structure layer was lost");
        check(state.legal.back().source == 16 && state.legal.back().skill == "build" && state.legal.back().targets.empty() &&
              state.stats.skills == 2 && state.stats.structures_destroyed == 1, "Skill command or construction statistics were lost");
        const auto construction = state.snapshot;
        rejected = packet; rejected["state"]["legal"].back()["source"] = 25;
        rejects([&] { state.receive(rejected, 0); });
        rejected = packet; rejected["state"]["legal"].back()["skill"] = "missing";
        rejects([&] { state.receive(rejected, 0); });
        rejected = packet; rejected["state"]["structures"].push_back(rejected["state"]["structures"][0]);
        rejects([&] { state.receive(rejected, 0); });
        rejected = packet; rejected["state"]["structures"][0]["hp"] = -1;
        rejects([&] { state.receive(rejected, 0); });
        check(state.snapshot == construction && state.revision == 4, "Rejected construction packet partly changed live state");
        std::cout << "Backend version, response correlation, validation and rejected-action checks passed\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
