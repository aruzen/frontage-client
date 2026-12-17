#include "drawer/texture.hpp"
#include "global.hpp"
#include "scene/game/game.hpp"
#include "scene/lobby/lobby.hpp"
#include "scene/lobby/online_dialog.hpp"
#include "scene/main_game/main_game.hpp"
#include "scene/pve/pve.hpp"
#include <AHO/engine/standard_engine.hpp>
#include <AHO/io/key.hpp>
#include <AHO/io/mouse.hpp>
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <optional>
#include <string_view>
#include <thread>

namespace {
using namespace frontage;
struct Options {
    size_t frames = 0;
    bool help = false;
    SceneID initial = SceneID::LOBBY;
    std::filesystem::path verify, verify_engine, screenshot;
    std::filesystem::path verify_main_game, replays, replay;
    backend::OnlineOptions online;
    std::int64_t seed = 1;
};
Options parse_options(const std::vector<std::string>& argv) {
    Options options;
    const auto argc = argv.size();
    for (size_t i = 1; i < argc; ++i) {
        const std::string_view argument(argv[i]);
        if (argument == "--help") options.help = true;
        else if (argument == "--game" || argument == "--story" || argument == "--ctf" || argument == "--sandbox" ||
                 argument == "--duel" || argument == "--siege") {
            if (options.initial != SceneID::LOBBY) throw std::invalid_argument("Choose one starting mode");
            if (argument == "--game") options.initial = SceneID::PVE;
            if (argument == "--story") options.initial = SceneID::STORY;
            if (argument == "--ctf") options.initial = SceneID::CTF;
            if (argument == "--duel") options.initial = SceneID::DUEL;
            if (argument == "--siege") options.initial = SceneID::SIEGE;
            if (argument == "--sandbox") options.initial = SceneID::LOCAL_GAME;
        }
        else if (argument == "--ai" && i + 1 < argc) {
            if (options.initial != SceneID::LOBBY) throw std::invalid_argument("Choose one starting mode");
            const std::string_view mode(argv[++i]);
            if (mode == "duel") options.initial = SceneID::AI_DUEL;
            else if (mode == "ctf") options.initial = SceneID::AI_CTF;
            else throw std::invalid_argument("--ai requires duel or ctf");
        }
        else if (argument == "--replay" && i + 1 < argc) {
            if (options.initial != SceneID::LOBBY) throw std::invalid_argument("Choose one starting mode");
            options.initial = SceneID::REPLAY;
            options.replay = utf8_path(argv[++i]);
        }
        else if (argument == "--online" && i + 2 < argc) {
            if (options.initial != SceneID::LOBBY) throw std::invalid_argument("Choose one starting mode");
            options.initial = SceneID::ONLINE;
#ifdef _WIN32
            options.online.address = utf8_path(argv[++i]).wstring();
            options.online.mode = backend::read_mode(argv[++i]);
            if (options.online.address.empty() || options.online.mode == backend::Mode::STORY)
                throw std::invalid_argument("--online requires ADDRESS and duel, siege, or ctf");
#else
            throw std::invalid_argument("オンライン対戦はWindows版で利用できます");
#endif
        }
        else if (argument == "--deck" && i + 1 < argc) options.online.deck = utf8_path(argv[++i]);
        else if (argument == "--tls") options.online.tls = true;
        else if (argument == "--seed" && i + 1 < argc) {
            const std::string_view value(argv[++i]);
            const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), options.seed);
            if (error != std::errc{} || end != value.data() + value.size()) throw std::invalid_argument("--seed requires an integer");
        }
        else if (argument == "--frames" && i + 1 < argc) {
            const std::string_view value(argv[++i]);
            const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), options.frames);
            if (error != std::errc{} || end != value.data() + value.size() || options.frames == 0)
                throw std::invalid_argument("--frames requires a positive integer");
        } else if (argument == "--verify" && i + 1 < argc) options.verify = utf8_path(argv[++i]);
        else if (argument == "--verify-engine" && i + 1 < argc) options.verify_engine = utf8_path(argv[++i]);
        else if (argument == "--verify-main-game" && i + 2 < argc) {
            options.replays = utf8_path(argv[++i]);
            options.verify_main_game = utf8_path(argv[++i]);
        }
        else if (argument == "--screenshot" && i + 1 < argc) options.screenshot = utf8_path(argv[++i]);
        else throw std::invalid_argument("Unknown or incomplete argument: " + std::string(argument));
    }
    const int verification_modes = int(!options.verify.empty()) + int(!options.verify_engine.empty()) +
        int(!options.verify_main_game.empty());
    if (verification_modes && (options.frames || !options.screenshot.empty() || options.initial != SceneID::LOBBY ||
        verification_modes > 1))
        throw std::invalid_argument("Verification options must be used on their own");
    if (!options.screenshot.empty() && !options.frames) options.frames = 1;
    if (options.initial != SceneID::ONLINE && (!options.online.deck.empty() || options.online.tls))
        throw std::invalid_argument("--deck and --tls require --online");
    return options;
}
struct WindowGuard {
    aho::Window window;
    vsl::CommandManager commands;
    ~WindowGuard() {
        try { commands.wait_idle(); } catch (...) {}
        try { window.close(); } catch (...) {}
    }
};
Scene& scene_for(SceneID current, LobbyScene& lobby, GameScene& game, PveScene* pve = nullptr) {
    if (current == SceneID::PVE) {
        if (!pve) throw std::logic_error("PvE scene is required");
        return *pve;
    }
    return current == SceneID::LOBBY ? static_cast<Scene&>(lobby) : static_cast<Scene&>(game);
}
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
bool has_framebuffer(aho::Window window) {
    const auto size = window.frame_size();
    return size.value.x.value > 0 && size.value.y.value > 0;
}
void retry_verification_frame(aho::Window window) {
    if (has_framebuffer(window)) window.recreate_swapchain();
    else { window.restore(); std::this_thread::sleep_for(std::chrono::milliseconds(16)); }
}
void check_pixels(const aho::ImagePixels& pixels) {
    check(pixels.width > 0 && pixels.height > 0 && pixels.bytes.size() == size_t(pixels.width) * pixels.height * 4,
        "Screenshot dimensions or byte size are invalid");
    size_t lit = 0, dark = 0;
    for (size_t i = 0; i < pixels.bytes.size(); i += 4) {
        const auto brightest = std::max({std::to_integer<unsigned>(pixels.bytes[i]),
            std::to_integer<unsigned>(pixels.bytes[i + 1]), std::to_integer<unsigned>(pixels.bytes[i + 2])});
        if (brightest > 90) ++lit;
        if (brightest < 80) ++dark;
    }
    // Text-heavy panels have less bright area than the battlefield.
    const auto minimum = size_t(pixels.width) * pixels.height / 100;
    check(lit > minimum && dark > minimum, "Rendered frame appears blank");
}

void verify(aho::StandardEngine& engine, Renderer& renderer, const std::filesystem::path& directory) {
    std::filesystem::create_directories(directory);
    LobbyScene lobby;
    GameScene game;
    SceneID current = SceneID::LOBBY;
    auto window = engine.get_window();
    size_t submissions = 0, picks = 0;
    const auto draw = [&](std::optional<std::pair<float, float>> position, const char* filename) -> unsigned {
        for (int attempt = 0; attempt < 60; ++attempt) {
            check(aho::Window::Update() && window, "Verification window was closed");
            renderer.clear();
            scene_for(current, lobby, game).draw(renderer, 0);
            std::optional<PickRequest> request;
            if (position) {
                const auto [x, y] = renderer.canvas_to_pixel(position->first, position->second);
                check(x >= 0 && y >= 0, "Verification point is outside the framebuffer");
                request = PickRequest{unsigned(x), unsigned(y), true};
            }
            auto result = renderer.render(engine, request, filename != nullptr);
            if (!result.submitted) { retry_verification_frame(window); continue; }
            ++submissions;
            unsigned id = 0;
            if (position) { check(result.pick.has_value(), "GPU pick was not recorded"); id = read_id(*result.pick); ++picks; }
            if (filename) {
                check(result.capture.has_value(), "Screenshot was not recorded");
                const auto pixels = result.capture->read();
                check_pixels(pixels);
                save_png(directory / filename, pixels);
            }
            return id;
        }
        throw std::runtime_error("Could not acquire a verification frame");
    };
    const auto center = [](Rect rect) { return std::pair{rect.x + rect.width / 2, rect.y + rect.height / 2}; };
    auto id = draw(center(LobbyScene::SANDBOX_BUTTON), "01-title.png");
    check(id == action::SANDBOX, "Sandbox button GPU picking failed");
    current = lobby.activate(id);
    check(current == SceneID::LOCAL_GAME, "Title did not open the board");
    const auto origin = game.board().units()[0].cell;
    id = draw(game.cell_center(origin), "02-board.png");
    check(id == origin + 1, "Unit GPU picking failed");
    game.activate(id);
    check(game.board().selected() == 0, "Unit selection failed");
    draw(std::nullopt, "03-selected.png");
    constexpr unsigned destination = 24;
    id = draw(game.cell_center(destination), nullptr);
    check(id == destination + 1, "Empty tile GPU picking failed");
    game.activate(id);
    check(game.board().units()[0].cell == destination && game.board().moves() == 1, "Unit move failed");
    draw(std::nullopt, "04-moved.png");
    // Reuse every frame slot without a CPU readback wait between submissions.
    for (size_t i = 0; i < renderer.frame_count() * 5; ++i) draw(std::nullopt, nullptr);
    game.pan(72, -24); game.zoom(1);
    id = draw(game.cell_center(destination), "05-camera.png");
    check(id == destination + 1, "Picking after camera movement failed");
    const auto old_generation = renderer.generation();
    window.resize(1000, 700);
    id = draw(game.cell_center(destination), "06-resized.png");
    check(id == destination + 1 && renderer.generation() > old_generation, "Resize or high-DPI picking failed");
    const auto extent = renderer.extent();
    check(extent.first != 1280 || extent.second != 800, "Resize did not change framebuffer dimensions");
    id = draw(center(GameScene::RESET_BUTTON), nullptr);
    check(id == action::RESET, "Reset button GPU picking failed");
    game.activate(id);
    check(game.board().moves() == 0 && game.board().units()[0].cell == origin, "Board reset failed");
    game.reset_camera();
    // Repeated scene changes must not accumulate resize callbacks or stale resources.
    for (int i = 0; i < 4; ++i) {
        id = draw(center(GameScene::BACK_BUTTON), nullptr);
        check(id == action::BACK, "Back button GPU picking failed");
        current = game.activate(id);
        id = draw(center(LobbyScene::SANDBOX_BUTTON), nullptr);
        check(id == action::SANDBOX, "Re-entering the title failed");
        current = lobby.activate(id);
    }
    window.resize(1280, 800);
    id = draw(game.cell_center(origin), "07-restored.png");
    check(id == origin + 1, "Picking failed after repeated scene changes and resize");
    std::ofstream report(directory / "verification.txt");
    report << "PASS\nFrame slots: " << renderer.frame_count() << "\nSubmissions: " << submissions
           << "\nGPU picks: " << picks
           << "\nTitle, board, select, move, reset, pan, zoom, resize, scene re-entry, screenshot, frame-slot reuse: passed\n";
    check(bool(report), "Could not write verification report");
    std::cout << "Verification passed: " << submissions << " submissions, " << picks << " GPU picks, "
              << renderer.frame_count() << " frame slots; screenshots in " << directory.string() << '\n';
}

void verify_engine(aho::StandardEngine& engine, Renderer& renderer, const Options& options) {
    const auto& directory = options.verify_engine;
    std::filesystem::create_directories(directory);
    PveScene game(options.seed);
    auto window = engine.get_window();
    renderer.clear(); game.draw(renderer, 0); renderer.clear();
    game.start();
    size_t submissions = 0, clicks = 0;
    const auto draw = [&](std::optional<Rect> button, const char* filename) {
        for (int attempt = 0; attempt < 60; ++attempt) {
            check(aho::Window::Update() && window, "Engine verification window was closed");
            game.poll();
            if (game.state().stage == backend::Stage::ERROR_) throw std::runtime_error(game.state().error);
            renderer.clear(); game.draw(renderer, 0);
            std::optional<PickRequest> request;
            if (button) {
                const auto [x, y] = renderer.canvas_to_pixel(button->x + button->width / 2, button->y + button->height / 2);
                request = PickRequest{unsigned(x), unsigned(y), true};
            }
            auto result = renderer.render(engine, request, filename != nullptr);
            if (!result.submitted) { retry_verification_frame(window); continue; }
            ++submissions;
            unsigned id = 0;
            if (button) { check(result.pick.has_value(), "Game button pick was not recorded"); id = read_id(*result.pick); ++clicks; }
            if (filename) {
                const auto pixels = result.capture->read(); check_pixels(pixels); save_png(directory / filename, pixels);
            }
            return id;
        }
        throw std::runtime_error("Could not acquire a game verification frame");
    };
    const auto wait_ready = [&] {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(65);
        while (game.state().stage != backend::Stage::READY) {
            check(std::chrono::steady_clock::now() < deadline, "Timed out waiting for sample-game state");
            draw(std::nullopt, nullptr);
        }
    };
    const auto click_hand = [&](size_t index) {
        const auto id = draw(PveScene::hand_rect(index), nullptr);
        check(id == action::HAND_BASE + index, "Hand card GPU pick failed");
        game.activate(id);
    };
    const auto click_cell = [&](unsigned cell) {
        const auto [x, y] = game.cell_center(cell);
        const auto id = draw(Rect{x - 1, y - 1, 2, 2}, nullptr);
        check(id == cell + 1, "Game tile or unit GPU pick failed");
        game.activate(id);
    };
    wait_ready();
    check(game.state().width == 5 && game.state().height == 5 && game.state().hand.size() == 6 &&
          game.state().pieces.size() == 2 && game.state().players[0].hp == 20, "Sample-game did not initialize");
    check(game.state().catalogue.size() == 25 && game.state().players[0].deck == 44 && game.state().players[1].deck == 44 &&
          !game.state().structure_catalogue.empty(), "The supplied DLL is missing the construction expansion");
    auto original_card = game.state().hand[0].id;
    draw(std::nullopt, "01-start.png");
    const auto before_catalogue = game.state().snapshot;
    auto catalogue_id = draw(PveScene::CATALOGUE_BUTTON, nullptr);
    check(catalogue_id == action::CATALOGUE, "Catalogue button GPU pick failed");
    game.activate(catalogue_id);
    draw(std::nullopt, "00-cards-1.png");
    const auto pages = (game.state().catalogue.size() + PveScene::CATALOGUE_PAGE_SIZE - 1) / PveScene::CATALOGUE_PAGE_SIZE;
    for (size_t page = 1; page < pages; ++page) {
        catalogue_id = draw(PveScene::CATALOGUE_NEXT_BUTTON, nullptr);
        check(catalogue_id == action::CATALOGUE_NEXT, "Catalogue next-page GPU pick failed");
        game.activate(catalogue_id);
        const auto filename = "00-cards-" + std::to_string(page + 1) + ".png";
        draw(std::nullopt, filename.c_str());
    }
    check(draw(PveScene::CATALOGUE_NEXT_BUTTON, nullptr) == 0, "Catalogue advanced past the final page");
    catalogue_id = draw(PveScene::CATALOGUE_PREVIOUS_BUTTON, nullptr);
    check(catalogue_id == action::CATALOGUE_PREVIOUS, "Catalogue previous-page GPU pick failed");
    game.activate(catalogue_id);
    game.activate(action::PASS);
    check(game.state().snapshot == before_catalogue && game.state().stage == backend::Stage::READY,
          "Browsing the catalogue changed the game state");
    catalogue_id = draw(PveScene::CATALOGUE_CLOSE_BUTTON, nullptr);
    check(catalogue_id == action::CATALOGUE, "Catalogue return button GPU pick failed");
    game.activate(catalogue_id);
    check(game.state().hand[5].key == "architect", "Architect is missing from the starting hand");
    click_hand(5); click_cell(16); wait_ready(); // play 6 B4
    check(game.state().piece_at(16) && !game.state().piece_at(16)->skills[0].available,
          "Summoned architect should not have an available skill");
    click_cell(16);
    check(draw(PveScene::skill_rect(0), "12-architect.png") == 0, "Unavailable skill button was enabled");
    const auto before_build = game.state().snapshot;
    check(game.command("skill B4 build"), "Could not submit invalid build probe"); wait_ready();
    check(!game.state().command_ok && game.state().snapshot == before_build, "Invalid build changed the live state");
    click_hand(3); click_cell(16); wait_ready(); // play 4 B4 (haste)
    check(game.state().command_ok && game.state().piece_at(16)->skills[0].available, "Haste did not enable construction");
    click_cell(16);
    const auto build_id = draw(PveScene::skill_rect(0), "13-build-ready.png");
    check(build_id == action::SKILL_BASE, "Construction skill GPU pick failed");
    game.activate(build_id); wait_ready();
    check(game.state().command_ok && !game.state().piece_at(16) && game.state().structure_at(16) &&
          game.state().structure_at(16)->hp == 6 && game.state().structure_at(16)->side == 0 && game.state().players[0].mana == 0 &&
          game.state().stats.skills == 1 && game.state().stats.structures_built == 1 && game.state().stats.deaths == 0,
          "Construction UI did not replace the architect with an owned barricade");
    const auto construction_state = game.state().snapshot;
    click_cell(16);
    draw(std::nullopt, "14-barricade.png");
    game.activate(action::RECONNECT); wait_ready();
    original_card = game.state().hand[0].id;
    check(game.state().hand[0].key == "soldier", "Sample starting hand changed");
    click_hand(0); click_cell(16); wait_ready(); // play 1 B4
    check(game.state().command_ok && game.state().piece_at(16) && !game.state().piece_at(16)->ready &&
          game.state().players[0].mana == 3 && game.state().hand.size() == 5, "Go summon rules did not apply");
    draw(std::nullopt, "02-summoned.png");
    const auto before_invalid = game.state().snapshot;
    check(game.command("move B4 B3"), "Could not submit invalid-action probe");
    wait_ready();
    check(!game.state().command_ok && game.state().snapshot == before_invalid, "Go engine did not reject summoning sickness atomically");
    check(game.state().hand[2].key == "haste", "Haste hand index changed");
    click_hand(2); click_cell(16); wait_ready(); // play 3 B4
    check(game.state().command_ok && game.state().piece_at(16)->ready, "Go haste effect did not enable the unit");
    click_cell(16); click_cell(11); wait_ready(); // move B4 B3
    check(game.state().command_ok && game.state().piece_at(11) && !game.state().piece_at(16) && game.state().stats.moves == 1,
          "Go movement did not update the board");
    draw(std::nullopt, "03-moved.png");
    check(game.state().hand[1].key == "fireball", "Fireball hand index changed");
    click_hand(1); click_cell(2); wait_ready(); // play 2 C1
    check(game.state().command_ok && game.state().players[1].hp == 16 && game.state().players[0].mana == 0,
          "Go fireball damage or mana cost did not apply");
    draw(std::nullopt, "04-fireball.png");
    const auto end_id = draw(PveScene::END_BUTTON, nullptr);
    check(end_id == action::PASS, "End-turn GPU pick failed");
    game.activate(end_id); wait_ready();
    check(game.state().command_ok && game.state().turn == 3 && game.state().side == 0, "NPC did not respond and return the turn");
    draw(std::nullopt, "05-npc.png");
    window.resize(1000, 700);
    draw(std::nullopt, "06-resized.png");
    const auto auto_id = draw(PveScene::AUTO_BUTTON, nullptr);
    check(auto_id == action::AUTO, "Autoplay GPU pick failed");
    game.activate(auto_id); wait_ready();
    const auto final_state = game.state();
    check(final_state.command_ok && final_state.over && final_state.winner >= 0 && final_state.winner <= 2 &&
          final_state.stats.attacks > 0 && final_state.stats.effects > 5 && final_state.stats.cards.size() >= 3,
          "Real sample-game combat did not complete");
    draw(std::nullopt, "07-result.png");
    game.activate(action::RECONNECT); wait_ready();
    check(game.state().turn == 1 && game.state().hand.size() == 6 && game.state().players[0].hp == 20 &&
          game.state().players[1].hp == 20 && game.state().hand[0].id != original_card,
          "Restart did not create a fresh Go game");
    draw(std::nullopt, "08-restarted.png");
    // Exercise the same card/target UI with Go's recommendations, including expansion cards.
    window.resize(1280, 800);
    bool saw_shield = false, saw_poison = false, saw_scout = false, saw_structure = false;
    unsigned replay_commands = 0, replay_plays = 0, replay_skills = 0;
    const auto use_button = [&](Rect rect, unsigned expected) {
        const auto id = draw(rect, nullptr);
        check(id == expected, "Recommended action button GPU pick failed");
        game.activate(id);
    };
    for (; !game.state().over && replay_commands < 600; ++replay_commands) {
        const auto& legal = game.state().legal;
        const auto hint = std::find_if(legal.begin(), legal.end(), [&](const auto& c) { return c.command == game.state().hint; });
        check(hint != legal.end(), "Go recommendation was not a legal command");
        const auto command = *hint;
        const auto request = game.state().request_id;
        if (command.kind == "play") {
            click_hand(size_t(command.card));
            if (command.targets.empty()) use_button(PveScene::USE_BUTTON, action::USE_CARD);
            else for (const auto target : command.targets) click_cell(target);
            ++replay_plays;
        } else if (command.kind == "skill") {
            check(command.source.has_value(), "Recommended skill has no source");
            const auto* actor = game.state().piece_at(*command.source);
            check(actor != nullptr, "Recommended skill actor is missing");
            const auto skill = std::find_if(actor->skills.begin(), actor->skills.end(), [&](const auto& s) { return s.key == command.skill; });
            check(skill != actor->skills.end(), "Recommended skill metadata is missing");
            const auto index = size_t(skill - actor->skills.begin());
            click_cell(*command.source);
            use_button(PveScene::skill_rect(index), action::SKILL_BASE + unsigned(index));
            for (const auto target : command.targets) click_cell(target);
            ++replay_skills;
        } else if (command.kind == "move" || command.kind == "attack") {
            check(command.targets.size() == 2, "Go movement or attack has invalid targets");
            click_cell(command.targets[0]); click_cell(command.targets[1]);
        } else {
            check(command.kind == "end", "Unsupported Go recommendation");
            use_button(PveScene::END_BUTTON, action::PASS);
        }
        wait_ready();
        check(game.state().command_ok && game.state().request_id == request + 1,
              "Card/target UI did not submit exactly the Go recommendation");
        if (game.state().over) continue;
        if (!saw_structure && !game.state().structures.empty()) {
            const auto& building = game.state().structures[0];
            click_cell(building.y * game.state().width + building.x);
            draw(std::nullopt, "15-replay-building.png");
            game.activate(action::CANCEL); saw_structure = true;
        }
        for (const auto& piece : game.state().pieces) {
            const char* filename = nullptr;
            if (!saw_shield && piece.shield > 0) { saw_shield = true; filename = "09-shield.png"; }
            if (!saw_poison && piece.poison_turns > 0) { saw_poison = true; filename = "10-poison.png"; }
            if (!saw_scout && piece.move_range == 2) { saw_scout = true; filename = "11-scout.png"; }
            if (filename) {
                click_cell(piece.y * game.state().width + piece.x);
                draw(std::nullopt, filename);
                game.activate(action::CANCEL);
            }
        }
    }
    check(game.state().over && replay_plays > 0, "GPU replay of the expanded game did not finish");
    std::ofstream replay(directory / "expanded-game.json");
    replay << game.state().snapshot.dump(2);
    game.stop();
    std::ofstream snapshot(directory / "finished-game.json");
    snapshot << final_state.snapshot.dump(2);
    std::ofstream construction(directory / "construction.json");
    construction << construction_state.dump(2);
    std::ofstream report(directory / "verification.txt");
    report << "PASS: real Go sample-game\nSeed: " << options.seed << "\nWinner: " << final_state.winner
           << "\nTurn: " << final_state.turn << "\nEffects: " << final_state.stats.effects
           << "\nMoves: " << final_state.stats.moves << "\nAttacks: " << final_state.stats.attacks
           << "\nDeaths: " << final_state.stats.deaths << "\nCard types used: " << final_state.stats.cards.size()
           << "\nCatalogue: " << final_state.catalogue.size()
           << "\nSkills: " << final_state.stats.skills << "\nBuilt: " << final_state.stats.structures_built
           << "\nStructures destroyed: " << final_state.stats.structures_destroyed
           << "\nGPU replay commands: " << replay_commands << "\nGPU replay card plays: " << replay_plays
           << "\nGPU replay skills: " << replay_skills << "\nLive structures: " << saw_structure
           << "\nLive shield / poison / scout: " << saw_shield << " / " << saw_poison << " / " << saw_scout
           << "\nGPU clicks: " << clicks << "\nSubmissions: " << submissions
           << "\nConstruction skill, unavailable skill, structure picking, catalogue pagination, summon, invalid-action isolation, haste, move, fireball, mana, hand, NPC, result, restart and resize: passed\n";
    check(bool(report) && bool(snapshot) && bool(replay) && bool(construction), "Could not write game verification evidence");
    std::cout << "Go sample-game verification passed: summon, haste, move, spell, NPC, combat and result; "
              << final_state.stats.attacks << " attacks, " << final_state.stats.effects << " effects, " << clicks << " GPU clicks\n";
}

void verify_main_game(aho::StandardEngine& engine, Renderer& renderer, const Options& options) {
    std::filesystem::create_directories(options.verify_main_game);
    MainGameScene game(42);
    LobbyScene lobby;
    auto window = engine.get_window();
    unsigned clicks = 0;
    const auto frame = [&](Scene& scene, std::optional<Rect> hit, const char* screenshot = nullptr) {
        for (int attempt = 0; attempt < 60; ++attempt) {
            check(aho::Window::Update() && window, "Main-game verification window was closed");
            renderer.clear();
            scene.draw(renderer, 0);
            std::optional<PickRequest> pick;
            if (hit) {
                const auto [x, y] = renderer.canvas_to_pixel(hit->x + hit->width / 2, hit->y + hit->height / 2);
                pick = PickRequest{unsigned(x), unsigned(y), true};
            }
            auto result = renderer.render(engine, pick, screenshot != nullptr);
            if (!result.submitted) { retry_verification_frame(window); continue; }
            if (screenshot) {
                check(result.capture.has_value(), "Main-game frame was not captured");
                const auto pixels = result.capture->read();
                check_pixels(pixels);
                save_png(options.verify_main_game / screenshot, pixels);
            }
            if (hit) {
                check(result.pick.has_value(), "Main-game GPU pick was not recorded");
                return read_id(*result.pick);
            }
            return 0u;
        }
        throw std::runtime_error("Could not draw a main-game verification frame");
    };
    const auto click = [&](Rect rect) {
        const auto id = frame(game, rect);
        check(id != 0, "Main-game control was not clickable");
        ++clicks;
        return game.activate(id);
    };
    const auto cell_hit = [&](unsigned cell) {
        const auto [x, y] = game.cell_center(cell);
        return Rect{x - 1, y - 1, 2, 2};
    };
    const auto click_cell = [&](unsigned cell) {
        const auto id = frame(game, cell_hit(cell));
        if (id != cell + 1) throw std::runtime_error("Wrong projected cell ID at " + game.state().cells.at(cell).position);
        ++clicks;
        game.activate(id);
    };
    const auto wait_ready = [&] {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        while (game.status() != backend::Stage::READY) {
            game.poll();
            if (game.status() == backend::Stage::ERROR_) throw std::runtime_error(game.error());
            check(std::chrono::steady_clock::now() < deadline, "Timed out waiting for main-game state");
            if (game.status() != backend::Stage::READY) frame(game, std::nullopt);
        }
        if (!game.state().action_error.empty()) throw std::runtime_error(game.state().action_error);
    };
    const auto play = [&](const std::string& text) {
        const auto& legal = game.state().legal;
        const auto found = std::ranges::find(legal, text, &backend::MainCommand::text);
        if (found == legal.end()) throw std::runtime_error("Replay command is not legal: " + text);
        const auto command = *found;
        if (command.kind == "leader") {
            click(MainGameScene::leader_rect(command.index));
            click(MainGameScene::CONFIRM_LEADER);
        } else if (command.kind == "end") click(MainGameScene::END_TURN);
        else if (command.kind == "merchant") click(MainGameScene::LEFT_CHOICE);
        else if (command.kind == "pray") click(MainGameScene::RIGHT_CHOICE);
        else if (command.kind == "reward" || command.kind == "buy") {
            const auto index = size_t(command.index);
            for (size_t page = 0; page < index / MainGameScene::OFFER_PAGE_SIZE; ++page) click(MainGameScene::NEXT_OFFER_PAGE);
            click(MainGameScene::choice_rect(index % MainGameScene::OFFER_PAGE_SIZE));
        }
        else if (command.kind == "skip" || command.kind == "leave") click(MainGameScene::SKIP);
        else if (command.kind == "remove") {
            click(MainGameScene::REMOVE);
            const auto index = size_t(command.index);
            for (size_t page = 0; page < index / MainGameScene::PAGE_SIZE; ++page) click(MainGameScene::NEXT_PAGE);
            click(MainGameScene::deck_rect(index % MainGameScene::PAGE_SIZE));
        } else {
            if (command.kind == "play") click(MainGameScene::hand_rect(command.index));
            if (command.source) click_cell(*command.source);
            if (command.kind == "skill") click(MainGameScene::SKILL);
            if (command.skill == "flare") frame(game, std::nullopt, "00b-skill-targeting.png");
            for (const auto target : command.targets) click_cell(target);
        }
        if (game.status() != backend::Stage::BUSY) throw std::runtime_error("Replay did not submit: " + text);
        wait_ready();
    };
    const auto open = [&](Rect rect, SceneID expected) {
        const auto next = lobby.activate(frame(lobby, rect));
        check(next == expected, "Title did not open the requested main-game mode");
        game.start(next);
        wait_ready();
    };
    const auto replay_lines = [&](const char* file) {
        std::ifstream input(options.replays / file);
        check(bool(input), "Cannot open backend replay fixture");
        std::vector<std::string> lines;
        for (std::string line; std::getline(input, line);) {
            if (line.ends_with('\r')) line.pop_back();
            if (!line.empty()) lines.push_back(line);
        }
        return lines;
    };

    using backend::Phase;
    open(LobbyScene::STORY_BUTTON, SceneID::STORY);
    const bool leaders = game.state().phase == Phase::LEADER_SELECT;
    const bool factions = leaders && !game.state().leader_choices.front().starter_cards.empty();
    unsigned construction_cell = 6;
    if (leaders) {
        check(game.state().cells.empty() && game.state().select_side == 0 && game.state().leader_choices.size() == 12,
            "Leader selection appeared after the board was created");
        click(MainGameScene::leader_rect(1));
        frame(game, std::nullopt, "00-leaders.png");
        click(MainGameScene::CONFIRM_LEADER);
        wait_ready();
        check(game.state().leaders[0] && game.state().leaders[0]->skill == "flare", "Wrong leader was assigned");
        play(factions ? "play 2 C3" : "play 5 C3");
        play("end");
        const auto& land = game.state().cells.at(8).land;
        const std::string material = factions ? "PYRO" : "NATURO";
        check(land && land->material == material && game.state().players[0].materials.at(material) >= 1,
            "Land income did not retain its material type");
        const auto flare = std::ranges::find(game.state().legal, "flare", &backend::MainCommand::skill);
        check(flare != game.state().legal.end() && flare->targets.size() == 1, "Missing target for the leader skill");
        const auto command = *flare;
        const auto cell = command.targets.front();
        const auto hp = game.state().cells.at(cell).piece.value().hp;
        play(command.text);
        const auto& target = game.state().cells.at(cell).piece;
        check(target && target->hp == hp - 2, "Targeted leader skill did not hit the chosen unit");
        frame(game, std::nullopt, "00b-leader-skill.png");
        if (!factions) {
            open(LobbyScene::STORY_BUTTON, SceneID::STORY);
            play("leader 1");
            play("play 5 C3");
            play("end");
            play("end");
            play("play 6 C3");
            construction_cell = 8;
        }
    } else play("play 3 A3");
    frame(game, std::nullopt, "01-story.png");
    if (factions) {
        open(LobbyScene::CTF_BUTTON, SceneID::CTF);
        play("leader 9");
        play("leader 6");
        click(MainGameScene::CONTINUE);
        play("end");
        click(MainGameScene::CONTINUE);
        if (game.state().cells.at(7).piece) play("play 1 A2");
        else {
            play("play 2 A2");
            play("play 1 A3");
            click_cell(14);
            check(frame(game, MainGameScene::SKILL) == 0, "Construction was enabled before the builder could act");
        }
        play("skill A2 build");
        construction_cell = 7;
    } else {
        click_cell(construction_cell);
        check(frame(game, MainGameScene::SKILL) == 0, "Construction was enabled before the architect could act");
        play("end");
        play(leaders ? "skill C3 build" : "skill A3 build");
    }
    const auto& built = game.state().cells.at(construction_cell);
    check(!built.piece && built.land && built.wall && built.wall->side == (factions ? 1u : 0u),
        "Construction did not replace the architect while preserving the land");
    frame(game, std::nullopt, "01b-wall.png");
    open(LobbyScene::STORY_BUTTON, SceneID::STORY);
    const auto story = replay_lines("story-seed42.txt");
    unsigned previous_stage = 1;
    for (const auto& command : story) {
        play(command);
        const auto& state = game.state();
        if (state.stage != previous_stage) {
            check((state.stage == 2 && state.size == 5) || (state.stage == 3 && state.size == 7),
                "Story board did not expand");
            frame(game, std::nullopt, state.stage == 2 ? "04-siege.png" : "05-boss.png");
            previous_stage = state.stage;
        }
        if (state.phase == Phase::REWARD && state.stage == 1) frame(game, std::nullopt, "02-reward.png");
        if (state.phase == Phase::MERCHANT) frame(game, std::nullopt, "03-merchant.png");
    }
    check(game.state().phase == Phase::WON && game.state().stage == 3, "Story did not reach the final victory");
    frame(game, std::nullopt, "06-victory.png");
    click(MainGameScene::CONTINUE);
    wait_ready();
    check(leaders ? game.state().phase == Phase::LEADER_SELECT :
        game.state().stage == 1 && game.state().size == 3, "Story restart did not restore its opening screen");

    for (const auto& command : story) {
        play(command);
        if (game.state().phase == Phase::MERCHANT) break;
    }
    check(game.state().phase == Phase::MERCHANT, "Story replay did not reach the merchant");
    if (factions) {
        for (int page = 0; page < 5; ++page) click(MainGameScene::NEXT_OFFER_PAGE);
        frame(game, std::nullopt, "03b-merchant-pages.png");
    }
    auto remaining = game.state().deck;
    check(remaining.size() > MainGameScene::PAGE_SIZE, "Merchant replay deck does not have a second page");
    remaining.erase(remaining.begin() + MainGameScene::PAGE_SIZE);
    play("remove 9");
    const auto& deck = game.state().deck;
    check(game.state().stage == 2 && std::ranges::equal(deck, remaining, {}, &backend::MainCard::key, &backend::MainCard::key),
        "Merchant removed the wrong card from the second page");

    open(LobbyScene::CTF_BUTTON, SceneID::CTF);
    if (!leaders) frame(game, std::nullopt, "07-ctf.png");
    unsigned handoffs = 0;
    bool saw_required_lands = false;
    const auto ctf = replay_lines("ctf-seed42.txt");
    for (const auto& command : ctf) {
        play(command);
        if (game.awaiting_handoff()) {
            check(frame(game, MainGameScene::hand_rect(0), handoffs ? nullptr : "08-handoff.png") == 0,
                "CTF hand was exposed during player handoff");
            click(MainGameScene::CONTINUE);
            check(!game.awaiting_handoff(), "Incoming player could not reveal the hand");
            if (leaders && handoffs == 0) {
                frame(game, std::nullopt, "07-ctf.png");
                check(frame(game, cell_hit(3)) == 0, "The projected divider must not be clickable");
            }
            ++handoffs;
        }
        if (leaders && !saw_required_lands && game.state().phase == Phase::BATTLE) {
            const auto& hand = game.state().hand;
            const auto card = std::ranges::find(hand, "ember_treant", &backend::MainCard::key);
            if (card != hand.end()) {
                check(card->material_cost.at("PYRO") == 1 && card->material_cost.at("NATURO") == 1 &&
                    card->required_lands.size() == 2, "Missing multi-material cost or land requirements");
                const auto index = size_t(card - hand.begin());
                check(!game.state().find("play", int(index)), "Card was playable without its required lands");
                click(MainGameScene::hand_rect(index));
                frame(game, std::nullopt, "08b-required-lands.png");
                click(MainGameScene::hand_rect(index));
                saw_required_lands = true;
            }
        }
    }
    check(handoffs > 0 && game.state().phase == Phase::ENDED && game.state().winner == 0,
        "CTF did not reach the expected result");
    if (leaders) check(handoffs > 1 && game.state().leaders[0] && game.state().leaders[1] && (factions || saw_required_lands),
        "CTF replay did not cover both leader choices and the expected cards");
    frame(game, std::nullopt, "09-ctf-result.png");
    if (game.can_save_replay()) {
        const auto path = options.verify_main_game / "ctf-recorded.jsonl";
        check(frame(game, MainGameScene::SAVE_REPLAY) != 0, "Replay save button was missing at the result");
        game.save_replay(path);
        game.save_replay(path);
        const auto recorded = backend::load_replay(path);
        check(recorded.mode == backend::Mode::CTF && recorded.frames.size() == ctf.size() + 1 &&
            recorded.frames.front().command.empty() && recorded.frames.back().command == ctf.back(),
            "Recorded frames did not match the live game");
        check(game.open_replay(path) && game.status() == backend::Stage::READY, "Saved replay could not be opened");
        check(game.state().phase == Phase::LEADER_SELECT, "Replay did not start at the recorded first frame");
        check(click(MainGameScene::REPLAY_NEXT) == SceneID::REPLAY && game.state().select_side == 1,
            "Replay did not advance to the second leader choice");
        click(MainGameScene::REPLAY_PREVIOUS);
        check(game.state().select_side == 0, "Replay did not return to the initial leader choice");
        click(MainGameScene::REPLAY_PLAY);
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while (game.state().select_side == 0 && std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            game.poll();
        }
        check(game.state().select_side == 1, "Replay autoplay did not advance");
        click(MainGameScene::REPLAY_LAST);
        check(game.state().phase == Phase::ENDED && game.state().winner == 0, "Replay lost the recorded result");
        check(frame(game, MainGameScene::END_TURN) == 0, "Replay allowed a live turn command");
        frame(game, std::nullopt, "10-replay-result.png");
        click(MainGameScene::REPLAY_FIRST);
        check(game.state().phase == Phase::LEADER_SELECT && game.state().select_side == 0, "Replay did not rewind");
        std::cout << "Replay verification passed: " << recorded.frames.size() << " recorded states, save, rewind and autoplay\n";
    }
    // Against the computer: the player passes every turn, so the duel model must win, and the player
    // must never see the computer's hand or be able to act during its turn.
    if (backend::computer_available(backend::Mode::DUEL)) {
        const auto wait_computer = [&] {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(120);
            bool blocked = false;
            while (game.status() != backend::Stage::READY) {
                game.poll();
                if (game.status() == backend::Stage::ERROR_) throw std::runtime_error(game.error());
                check(std::chrono::steady_clock::now() < deadline, "Timed out waiting for the computer");
                const auto& s = game.state();
                if (s.phase == Phase::BATTLE) check(s.hand_side == 0, "The computer's hand was shown to the player");
                if (!blocked && s.phase == Phase::BATTLE && s.active_side == 1) {
                    check(frame(game, MainGameScene::END_TURN) == 0, "The player could end the computer's turn");
                    blocked = true;
                } else if (game.status() != backend::Stage::READY) frame(game, std::nullopt);
            }
        };
        open(LobbyScene::AI_DUEL_BUTTON, SceneID::AI_DUEL);
        check(game.state().phase == Phase::LEADER_SELECT && game.state().select_side == 0,
            "The player did not choose the first leader against the computer");
        frame(game, std::nullopt, "11-ai-leader.png");
        const auto choose_player_leader = [&] {
            check(frame(game, MainGameScene::RANDOM_LEADER) == 0, "The player's own leader could be randomized");
            click(MainGameScene::leader_rect(0));
            click(MainGameScene::CONFIRM_LEADER);
            wait_computer();
            check(game.state().phase == Phase::LEADER_SELECT && game.state().select_side == 1,
                "The player could not choose the computer's leader");
        };
        const auto check_battle = [&] {
            wait_computer();
            check(game.state().phase == Phase::BATTLE && game.state().leaders[1] && game.state().active_side == 0 &&
                !game.awaiting_handoff(), "The computer's leader was not set or the turn was not handed back");
        };
        choose_player_leader();
        click(MainGameScene::RANDOM_LEADER);
        check_battle();
        const auto random_leader = game.state().leaders[1]->key;
        open(LobbyScene::AI_DUEL_BUTTON, SceneID::AI_DUEL);
        choose_player_leader();
        const auto& choices = game.state().leader_choices;
        const size_t choice = choices.at(3).key == random_leader ? 4 : 3;
        const auto chosen_leader = choices.at(choice).key;
        click(MainGameScene::leader_rect(choice));
        frame(game, std::nullopt, "11b-ai-opponent.png");
        click(MainGameScene::CONFIRM_LEADER);
        check_battle();
        check(game.state().leaders[1]->key == chosen_leader, "The computer did not get the chosen leader");
        frame(game, std::nullopt, "12-ai-battle.png");
        unsigned turns = 0;
        while (game.state().phase == Phase::BATTLE) {
            check(++turns < 200, "The computer did not finish the duel");
            check(game.state().active_side == 0 && game.state().find("end"), "The player's turn did not come back");
            click(MainGameScene::END_TURN);
            wait_computer();
        }
        check(game.state().phase == Phase::ENDED && game.state().winner == 1,
            "The computer lost to a player who only ends turns");
        frame(game, std::nullopt, "13-ai-result.png");
        std::cout << "AI verification passed: the duel model won in " << turns << " turns without showing its hand\n";
    } else {
        std::cout << "AI verification skipped: no duel model or policy exports\n";
    }
    std::cout << "Main-game UI verification passed: construction, 3 story battles, reward, merchant buy and remove, prayer, "
              << "restart, CTF result, " << handoffs << " private handoffs and " << clicks << " GPU clicks\n";
}

int run(const Options& options) {
    aho::StandardEngine engine("frontage");
    auto window = engine.get_window();
    WindowGuard close{window, window.render_context().commands()};
    window.resize(1280, 800);
    Renderer renderer(window);
    if (!options.verify.empty()) { verify(engine, renderer, options.verify); return 0; }
    if (!options.verify_engine.empty()) { verify_engine(engine, renderer, options); return 0; }
    if (!options.verify_main_game.empty()) { verify_main_game(engine, renderer, options); return 0; }
    LobbyScene lobby;
    GameScene game;
    PveScene pve(options.seed);
    MainGameScene main_game(options.seed);
    auto current = SceneID::LOBBY;
    aho::InputManager inputs(window);
    auto mouse = inputs.get<aho::input::Mouse>();
    using Key = aho::input::KeyCode;
    const auto keys = inputs.get<aho::input::Keys>(Key::ESCAPE, Key::ENTER, Key::R, Key::HOME, Key::F12, Key::W, Key::S, Key::A, Key::D);
    const auto [escape, enter, reset, home, screenshot, up, down, left, right] = keys->keys;
    std::optional<aho::ImageReadbackTicket> hover;
    unsigned hovered = 0;
    size_t hover_generation = 0, frames = 0;
    SceneID hover_scene = current;
    const auto local_main_game = [](SceneID scene) {
        return scene == SceneID::STORY || scene == SceneID::CTF || scene == SceneID::DUEL || scene == SceneID::SIEGE ||
            scene == SceneID::AI_DUEL || scene == SceneID::AI_CTF;
    };
    const auto in_main_game = [&](SceneID scene) {
        return local_main_game(scene) || scene == SceneID::REPLAY || scene == SceneID::ONLINE;
    };
    const auto active_scene = [&]() -> Scene& {
        if (in_main_game(current)) return main_game;
        return scene_for(current, lobby, game, &pve);
    };
#ifdef _WIN32
    auto last_online = options.online;
#endif
    const auto transition = [&](SceneID next, bool initial = false) {
        if (next == SceneID::REPLAY && !main_game.open_replay(initial ? options.replay : std::filesystem::path{})) return;
#ifdef _WIN32
        if (next == SceneID::ONLINE && !initial) {
            auto selected = last_online;
            if (!configure_online_match(selected)) return;
            last_online = std::move(selected);
        }
#endif
        if (current == SceneID::PVE && next != SceneID::PVE) pve.stop();
        if (in_main_game(current) && current != next) main_game.stop();
        if (next == SceneID::PVE && current != SceneID::PVE) {
            renderer.clear(); pve.draw(renderer, 0); renderer.clear(); pve.start();
        }
        if (local_main_game(next) && current != next) main_game.start(next);
#ifdef _WIN32
        if (next == SceneID::ONLINE) main_game.start_online(last_online);
#endif
        current = next; hover.reset(); hovered = 0;
    };
    if (options.initial != SceneID::LOBBY) transition(options.initial, true);
    auto previous = std::chrono::steady_clock::now();
    while (aho::Window::Update() && window && current != SceneID::STOP) {
        inputs.update();
        if (current == SceneID::PVE) pve.poll();
        if (in_main_game(current)) main_game.poll();
        if (!has_framebuffer(window)) {
            hover.reset(); hovered = 0;
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
            continue;
        }
        const auto now = std::chrono::steady_clock::now();
        const float delta = std::clamp(std::chrono::duration<float>(now - previous).count(), 0.0f, .05f);
        previous = now;
        if (hover && hover->ready()) {
            if (hover_generation == renderer.generation() && hover_scene == current) hovered = read_id(*hover);
            hover.reset();
        }
        bool invalidate = false;
        if (escape->down()) {
            if (current == SceneID::PVE) { if (!pve.close_catalogue()) transition(SceneID::LOBBY); }
            else if (current == SceneID::LOCAL_GAME && game.board().selected()) game.deselect();
            else transition(current == SceneID::LOBBY ? SceneID::STOP : SceneID::LOBBY);
            invalidate = true;
        }
        if (enter->down() && current == SceneID::LOBBY) { transition(SceneID::STORY); invalidate = true; }
        if (reset->down() && current == SceneID::PVE) { pve.start(); invalidate = true; }
        if (current == SceneID::PVE && mouse->right_click()->up()) { pve.activate(action::CANCEL); invalidate = true; }
        if (in_main_game(current)) {
            if (reset->down()) { main_game.activate(action::RESET); invalidate = true; }
            if (mouse->right_click()->up()) { main_game.cancel_selection(); invalidate = true; }
        }
        if (current == SceneID::LOCAL_GAME) {
            if (reset->down()) { game.activate(action::RESET); invalidate = true; }
            if (home->down()) { game.reset_camera(); invalidate = true; }
            if (mouse->right_click()->up()) { game.deselect(); invalidate = true; }
            const float dx = float(right->pressed()) - float(left->pressed());
            const float dy = float(down->pressed()) - float(up->pressed());
            const auto wheel = mouse->wheel()->state().value.y.value;
            if (dx || dy || wheel) {
                game.pan(-dx * delta * 240, -dy * delta * 240);
                game.zoom(float(wheel)); invalidate = true;
            }
            if (mouse->middle_button()->pressed()) {
                const auto cursor_delta = mouse->cursor()->delta();
                const auto [width, height] = renderer.extent();
                const auto logical = window.window_size();
                const auto begin = renderer.pixel_to_canvas(0, 0);
                const auto end = renderer.pixel_to_canvas(float(cursor_delta.value.x.value * width / logical.value.x.value),
                                                          float(cursor_delta.value.y.value * height / logical.value.y.value));
                game.pan(end.first - begin.first, end.second - begin.second); invalidate = true;
            }
        }
        if (current == SceneID::STOP) break;
        if (invalidate) { hover.reset(); hovered = 0; }
        renderer.clear();
        active_scene().draw(renderer, hovered);
        const bool capture = screenshot->down() || (!options.screenshot.empty() && frames + 1 == options.frames);
        std::optional<PickRequest> request;
        const auto cursor = mouse->cursor()->state();
        const auto logical = window.window_size();
        const auto [width, height] = renderer.extent();
        if (mouse->cursor()->focused() && logical.value.x.value > 0 && logical.value.y.value > 0) {
            const double x = cursor.value.x.value * width / logical.value.x.value;
            const double y = cursor.value.y.value * height / logical.value.y.value;
            if (x >= 0 && y >= 0 && x < width && y < height && (!hover || mouse->left_click()->up()))
                request = PickRequest{unsigned(x), unsigned(y), mouse->left_click()->up()};
            else if (x < 0 || y < 0 || x >= width || y >= height) { hovered = 0; hover.reset(); }
        }
        auto result = renderer.render(engine, request, capture);
        if (!result.submitted) {
            hover.reset(); hovered = 0;
            if (has_framebuffer(window)) window.recreate_swapchain();
            continue;
        }
        if (result.pick && request) {
            if (request->click) {
                const auto next = active_scene().activate(read_id(*result.pick));
                if (next != current) transition(next);
                hover.reset(); hovered = 0;
            } else {
                hover = std::move(result.pick);
                hover_generation = renderer.generation(); hover_scene = current;
            }
        }
        if (result.capture) {
            const auto path = options.screenshot.empty() ? screenshot_path() : options.screenshot;
            save_png(path, result.capture->read());
            std::cout << "Screenshot saved: " << path.string() << '\n';
        }
        ++frames;
        if (options.frames && frames >= options.frames) break;
    }
    return 0;
}
}
#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    try {
        std::vector<std::string> arguments;
        arguments.reserve(size_t(argc));
        for (int i = 0; i < argc; ++i) {
#ifdef _WIN32
            const auto utf8 = std::filesystem::path(argv[i]).u8string();
            arguments.emplace_back(reinterpret_cast<const char*>(utf8.data()), utf8.size());
#else
            arguments.emplace_back(argv[i]);
#endif
        }
        const auto options = parse_options(arguments);
        if (options.help) {
            std::cout << "frontage_client [--story | --duel | --siege | --ctf | --game | --sandbox | --replay FILE] [--seed N] [--frames N] [--screenshot PATH]\n"
                         "frontage_client --ai duel|ctf [--seed N]\n"
#ifdef _WIN32
                         "frontage_client --online HOST:PORT duel|siege|ctf [--deck FILE] [--tls]\n"
#endif
                         "frontage_client --verify DIRECTORY\n"
                         "frontage_client --verify-engine DIRECTORY [--seed N]\n"
                         "frontage_client --verify-main-game REPLAY_DIRECTORY OUTPUT_DIRECTORY\n"
                         "Story/CTF: select a card or unit then a highlighted tile. --game opens the sample game.\n"
                         "R/reset, Esc/back, right click/cancel, F12/screenshot. Sandbox: WASD/middle drag/pan, wheel/zoom, Home/camera.\n";
            return 0;
        }
        return run(options);
    } catch (const std::exception& error) {
        std::cerr << "Frontage: " << error.what() << '\n';
    }
    return 1;
}
