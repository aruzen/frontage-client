#include <frontage-client.h>
#include <frontage_json.hpp>
#include "backend/state.hpp"
#include <array>
#include <atomic>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <set>
#include <thread>

namespace {
using Json = nlohmann::json;
void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
Json decode(char* raw) {
    const std::unique_ptr<char, decltype(&FreeSampleGameString)> text(raw, FreeSampleGameString);
    check(bool(text), "C API returned a null JSON string");
    return Json::parse(text.get());
}
struct Game {
    uint64_t id;
    explicit Game(int64_t seed) : id(CreateSampleGame(seed)) { check(id != 0, "C API could not create a game"); }
    ~Game() { if (id) CloseSampleGame(id); }
    Json state() { return decode(GetSampleGameState(id)); }
    Json command(std::string text) { return decode(ApplySampleGameCommand(id, text.data())); }
};
void verify_construction() {
    Game game(1);
    frontage::backend::GameState state;
    state.receive(game.state(), 0);
    const auto apply = [&](const std::string& text) { state.receive(game.command(text), state.request_id + 1); };
    check(state.hand.size() == 6 && state.hand.back().key == "architect" && state.hand.back().skills.size() == 1 &&
          state.hand.back().skills[0].key == "build", "Architect skill metadata is missing");
    apply("play 6 B4");
    check(state.command_ok && state.piece_at(16) && state.piece_at(16)->key == "architect" &&
          !state.piece_at(16)->skills[0].available, "Newly summoned architect skill should be unavailable");
    const auto before = state.snapshot;
    apply("skill B4 build");
    check(!state.command_ok && state.snapshot == before, "Rejected build changed the game state");
    apply("play 4 B4");
    check(state.command_ok && state.piece_at(16)->skills[0].available, "Haste did not enable the architect skill");
    bool legal = false;
    for (const auto& command : state.legal)
        if (command.kind == "skill" && command.source == 16 && command.skill == "build" && command.targets.empty()) legal = true;
    check(legal, "Build source/skill legal command is missing");
    apply("skill B4 build");
    check(state.command_ok && !state.piece_at(16) && state.structure_at(16) && state.structure_at(16)->side == 0 &&
          state.structure_at(16)->hp == 6 && state.players[0].mana == 0 && state.stats.skills == 1 &&
          state.stats.structures_built == 1 && state.stats.deaths == 0, "Build did not replace the architect with an owned barricade");
    const auto built = state.snapshot;
    apply("skill B4 build");
    check(!state.command_ok && state.snapshot == built, "Repeated build changed the structure");
    apply("end");
    check(state.command_ok && state.structure_at(16), "Barricade did not survive the opening NPC response");
    const auto after_npc = state.snapshot;
    check(state.players[0].mana >= state.hand[0].cost, "Occupancy probe has insufficient mana");
    apply("play 1 B4");
    check(!state.command_ok && state.snapshot == after_npc, "Summoning onto a structure was accepted");
    std::cout << "Construction: skill metadata, availability, rejection isolation, build and occupied tile passed\n";
}
void verify_expansion() {
    std::set<std::string> definitions, played;
    bool saw_shield = false, saw_poison = false, saw_scout_move = false, saw_build = false, saw_structure = false;
    int built = 0, destroyed = 0;
    for (const auto seed : {1, 2, 3, 7, 42, 99}) {
        Game game(seed);
        frontage::backend::GameState state;
        state.receive(game.state(), 0);
        check(state.catalogue.size() == 25 && state.hand.size() == 6 && state.players[0].deck == 44 && state.players[1].deck == 44,
              "The supplied DLL is missing the 25-card / 50-card-deck construction expansion");
        for (const auto& card : state.catalogue) {
            definitions.insert(card.key);
            if (card.key == "scout") check(card.move_range == 2 && card.icon == "R", "Scout metadata was lost");
            if (card.key == "cleric") check(card.on_summon == "heal" && card.summon_value == 3, "Cleric metadata was lost");
            if (card.key == "sage") check(card.on_summon == "draw" && card.summon_value == 1, "Sage metadata was lost");
        }
        for (unsigned step = 0; !state.over && step < 1600; ++step) {
            saw_structure = saw_structure || !state.structures.empty();
            for (const auto& piece : state.pieces) {
                saw_shield = saw_shield || piece.shield > 0;
                saw_poison = saw_poison || piece.poison_turns > 0;
            }
            for (const auto& legal : state.legal) {
                if (legal.kind == "skill" && legal.skill == "build" && legal.source) saw_build = true;
                if (legal.kind != "move" || legal.targets.size() != 2) continue;
                const auto* piece = state.piece_at(legal.targets[0]);
                const auto to = legal.targets[1];
                if (piece && piece->key == "scout" && piece->move_range == 2 &&
                    std::abs(int(piece->x) - int(to % state.width)) + std::abs(int(piece->y) - int(to / state.width)) == 2)
                    saw_scout_move = true;
            }
            state.receive(game.command("step"), state.request_id + 1);
            check(state.command_ok, "Expansion AI step was rejected");
        }
        check(state.over && state.stats.attacks > 0, "Expansion combat did not complete");
        for (const auto& [key, count] : state.stats.cards) if (count > 0) played.insert(key);
        built += state.stats.structures_built; destroyed += state.stats.structures_destroyed;
    }
    check(definitions.size() == 25 && played == definitions, "Six seeded games did not execute every expansion card");
    check(saw_shield && saw_poison && saw_scout_move, "Live shield, poison, or scout legal moves were not received");
    check(saw_build && saw_structure && built > 0 && destroyed > 0, "Construction, structures or destruction were not received");
    std::cout << "Expansion: all 25 cards played over 6 seeded games; live poison, shield, scout movement and construction passed\n";
}
}
int main() {
    try {
        check(SampleGameAPIVersion() == 1, "Wrong sample-game ABI version");
        check(InitClient(nullptr) == -1 && CloseClient() == 0, "Legacy client API changed");
        CardView card{}; BoardView board{};
        FreeCardView(&card); FreeBoardView(&board);
        FreeCardView(nullptr); FreeBoardView(nullptr); FreeSampleGameString(nullptr);
        check(!decode(GetSampleGameState(0)).at("ok").get<bool>() && CloseSampleGame(0) == -1, "Invalid handle was accepted");
        Game first(1), second(2);
        const auto initial = first.state();
        check(initial.at("engine") == "frontage/sample-game" && initial.at("state").at("hand").size() == 6 &&
              initial.at("state").at("pieces").size() == 2, "Initial C API state is invalid");
        const auto summoned = first.command("play 1 B4");
        check(summoned.at("ok").get<bool>() && summoned.at("id") == 1 &&
              summoned.at("state").at("players")[0].at("mana") == 3, "C API summon failed");
        const auto rejected = first.command("move B4 B3");
        check(!rejected.at("ok").get<bool>() && rejected.at("id") == 2 &&
              rejected.at("state") == summoned.at("state"), "Rejected C API command changed the live state");
        const auto null_command = decode(ApplySampleGameCommand(first.id, nullptr));
        check(!null_command.at("ok").get<bool>() && null_command.at("state") == summoned.at("state"), "Null command was not rejected atomically");
        const auto isolated = second.state();
        check(isolated.at("state").at("hand").size() == 6 && isolated.at("state").at("players")[0].at("mana") == 4,
              "Independent C API games shared state");
        check(first.command("play 3 B4").at("ok").get<bool>() && first.command("move B4 B3").at("ok").get<bool>(),
              "C API haste or move failed");
        std::array<Json, 2> results;
        std::array<std::exception_ptr, 2> errors{};
        {
            std::jthread a([&] { try { results[0] = first.command("auto"); } catch (...) { errors[0] = std::current_exception(); } });
            std::jthread b([&] { try { results[1] = second.command("auto"); } catch (...) { errors[1] = std::current_exception(); } });
        }
        for (size_t i = 0; i < 2; ++i) {
            if (errors[i]) std::rethrow_exception(errors[i]);
            check(results[i].at("ok").get<bool>() && results[i].at("state").at("over").get<bool>() &&
                  results[i].at("state").at("stats").at("attacks").get<int>() > 0, "Concurrent C API combat did not finish");
        }
        check(CancelSampleGame(first.id) == 0, "C API cancellation failed");
        {
            Game cancellable(42);
            std::atomic<bool> completed{false};
            Json interrupted;
            std::jthread running([&] { interrupted = cancellable.command("auto"); completed.store(true); });
            while (!completed.load()) {
                check(CancelSampleGame(cancellable.id) == 0, "In-flight cancellation failed");
                std::this_thread::yield();
            }
            running.join();
            check(interrupted.at("state").at("width") == 5, "Cancellation lost the authoritative game state");
        }
        const auto closed = first.id;
        check(CloseSampleGame(closed) == 0 && CloseSampleGame(closed) == -1, "C API close was not safe for invalid handles");
        first.id = 0;
        check(!decode(GetSampleGameState(closed)).at("ok").get<bool>(), "Closed handle was reused");
        verify_construction(); verify_expansion();
        std::cout << "Provided DLL: ABI, ownership, isolated games, invalid commands, concurrent combat, cancel and close passed\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
