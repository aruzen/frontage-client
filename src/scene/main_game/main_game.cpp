#include "main_game.hpp"
#include "../../global.hpp"
#include "../../resource/artwork.hpp"
#include <AHO/core/math/projection.hpp>
#include <algorithm>

namespace frontage {
namespace {
using backend::Phase;
using backend::Stage;
using backend::Mode;
constexpr Color GOLD{.98f, .77f, .38f, 1}, MUTED{.68f, .76f, .74f, 1};
constexpr Color BLUE{.40f, .80f, .95f, 1}, RED{.98f, .56f, .41f, 1};
constexpr Color PANEL{.029f, .053f, .060f, 1}, EDGE{.17f, .26f, .26f, 1};
constexpr Color TARGET{.56f, .95f, .66f, 1};
constexpr unsigned HANDOFF = 4001, BRANCH_LEFT = 4002, BRANCH_RIGHT = 4003, SKIP_EVENT = 4004;
constexpr unsigned REMOVE_CARD = 4005, PREVIOUS = 4006, NEXT = 4007, CHOICE_BASE = 4100, DECK_BASE = 4200;
constexpr unsigned CONFIRM = 4008, RANDOM = 4009, LEADER_BASE = 4300;
constexpr unsigned SAVE = 4400, FIRST_STEP = 4401, PREVIOUS_STEP = 4402, PLAY_REPLAY = 4403,
    NEXT_STEP = 4404, LAST_STEP = 4405;
constexpr auto REPLAY_INTERVAL = std::chrono::milliseconds(800);
constexpr Rect PREVIOUS_PAGE{219, 535, 210, 44};
constexpr Rect PREVIOUS_OFFER_PAGE{645, 257, 155, 36};
constexpr Rect LEADER_PREVIOUS{46, 698, 190, 40}, LEADER_NEXT{688, 698, 190, 40};
constexpr Rect BOARD_PANEL{310, 88, 624, 494};

class BoardPerspective {
public:
    explicit BoardPerspective(unsigned size) : _size(size), _step(2.f / float(size)) {}

    Rect cell(unsigned index) const { return {float(index % _size), float(index / _size), 1, 1}; }

    ProjectedPoint point(float column, float row, float height = 0) const {
        // The original board looks along the rows from a 45-degree elevation.
        static const auto camera = aho::matrix::make_perspective<aho::HandedCoordinate::LEFT,
            aho::DepthRange::ZERO_TO_ONE, aho::ClipY::DOWN>(aho::Degree{45}, BOARD_PANEL.width / BOARD_PANEL.height, .1f, 10.f) *
            aho::matrix::make_view(aho::d3::PointF{0, 2.08f, 2.08f}, aho::d3::PointF{0, 0, 0}, aho::d3::VectorF{0, 0, 1});
        const auto clip = aho::matrix::transform_homogeneous(camera,
            {column * _step - 1, row * _step - 1, height, 1});
        return {622 + clip[0] / clip[3] * BOARD_PANEL.width / 2,
            310 + clip[1] / clip[3] * BOARD_PANEL.height / 2, clip[3]};
    }

    Quad surface(Rect rect, float height = 0) const {
        return {{point(rect.x, rect.y, height), point(rect.x, rect.y + rect.height, height),
            point(rect.x + rect.width, rect.y + rect.height, height), point(rect.x + rect.width, rect.y, height)}};
    }

    void outline(Renderer& r, Rect rect, float width, Color tint, unsigned id) const {
        r.fill_quad(surface({rect.x, rect.y, rect.width, width}), tint, id, BOARD_PANEL);
        r.fill_quad(surface({rect.x, rect.y + rect.height - width, rect.width, width}), tint, id, BOARD_PANEL);
        r.fill_quad(surface({rect.x, rect.y, width, rect.height}), tint, id, BOARD_PANEL);
        r.fill_quad(surface({rect.x + rect.width - width, rect.y, width, rect.height}), tint, id, BOARD_PANEL);
    }

private:
    unsigned _size;
    float _step;
};

Rect inset(Rect rect, float amount) {
    return {rect.x + amount, rect.y + amount, rect.width - 2 * amount, rect.height - 2 * amount};
}

Color side_color(unsigned side) { return side == 0 ? BLUE : RED; }
Color material_color(std::string_view material) {
    if (material == "PYRO" || material == "BLOOD") return RED;
    if (material == "HYDRO" || material == "MELO" || material == "AERO") return BLUE;
    if (material == "NATURO") return TARGET;
    if (material == "GEO" || material == "ALLEGRO") return GOLD;
    if (material == "PRIMA") return {.83f, .71f, 1.f, 1};
    return {.89f, .88f, .75f, 1};
}
void lines(Renderer& r, std::string_view text, float x, float y, float font, unsigned columns, Color color) {
    size_t first = 0;
    unsigned width = 0;
    for (size_t cursor = 0; cursor < text.size();) {
        const auto ch = static_cast<unsigned char>(text[cursor]);
        const size_t bytes = ch < 0x80 ? 1 : ch < 0xe0 ? 2 : ch < 0xf0 ? 3 : 4;
        cursor = std::min(cursor + bytes, text.size());
        width += ch < 0x80 ? 1 : 2;
        if (width >= columns * 2 || cursor == text.size()) {
            r.text(std::string(text.substr(first, cursor - first)), x, y, font, color);
            y += font + 5;
            width = 0;
            first = cursor;
        }
    }
}
std::string player_name(unsigned side, bool versus) {
    if (!versus) return side == 0 ? "あなた" : "敵軍";
    return "プレイヤー " + std::to_string(side + 1);
}
std::string match_result(const backend::MainState& state) {
    if (state.phase == Phase::WON) return "ストーリークリア";
    if (state.phase == Phase::LOST) return "攻略失敗";
    return state.winner == 2 ? "引き分け" : player_name(unsigned(state.winner), true) + "の勝利";
}
std::pair<std::string, std::string> objective(const std::string& key) {
    if (key == "eliminate") return {"殲滅戦", "敵ユニットを全滅させる"};
    if (key == "siege") return {"攻城戦", "中央の城を占有して手番終了"};
    if (key == "boss") return {"ボス戦", "敵将を撃破する"};
    if (key == "duel") return {"決闘", "相手のリーダーを撃破する"};
    if (key == "assault") return {"攻城戦", "先攻は中央の城を取って手番終了"};
    return {"旗取り", "敵の城を占有して手番終了"};
}
std::string effect_label(const backend::CardEffect& effect) {
    const auto amount = std::to_string(effect.amount);
    if (effect.effect == "damage") return amount + "ダメージ";
    if (effect.effect == "heal") return "HP " + amount + "回復";
    if (effect.effect == "move") return "転移";
    if (effect.effect == "refresh") return "再行動";
    if (effect.effect == "draw") return amount + "枚引く";
    if (effect.effect == "increase_attack") return "攻撃力 +" + amount;
    return effect.effect;
}
std::string effect_target(std::string_view target) {
    if (target == "selected_ally_piece" || target == "selected_ally_unit") return "味方";
    if (target == "selected_enemy_piece" || target == "selected_enemy") return "敵";
    if (target == "casting_unit") return "発動元";
    if (target == "own_core") return "自分のコア";
    return {};
}
std::pair<std::string, std::string> card_detail(const backend::MainCard& card) {
    if (card.kind == "unit") return {"ユニット", "HP " + std::to_string(card.hp) +
        " / 攻撃 " + std::to_string(card.attack) + " / 射程 " + std::to_string(card.range)};
    if (card.kind == "land") return {"土地", card.produces + " +" + std::to_string(card.value) + " / 自手番"};
    if (card.kind == "damage") return {"魔法", std::to_string(card.value) + " ダメージ"};
    if (card.kind == "heal") return {"魔法", "HPを " + std::to_string(card.value) + " 回復"};
    if (card.kind == "teleport") return {"魔法", "味方ユニットを転移"};
    if (card.kind == "refresh") return {"魔法", "味方ユニットを再行動可能にする"};
    if (card.kind == "draw") return {"魔法", "山札から " + std::to_string(card.value) + " 枚引く"};
    if (card.kind == "composite") {
        std::string detail;
        for (const auto& effect : card.effects) {
            if (!detail.empty()) detail += " → ";
            detail += effect_label(effect);
        }
        return {"複合魔法", detail};
    }
    return {card.kind, {}};
}
const std::string* picture(const std::string& key) {
    if (const auto* path = artwork("card." + key)) return path;
    // Reuse the original artwork for related main-game cards.
    if (key == "guard") return artwork("card.soldier");
    if (key == "knight" || key == "boss") return artwork("card.guardian");
    if (key == "bolt") return artwork("card.chain_lightning");
    if (key == "meteor") return artwork("card.fireball");
    if (key == "repair") return artwork("card.heal");
    if (key == "gate") return artwork("card.blink");
    if (key == "leader" || key.starts_with("leader_")) return artwork("card.core");
    if (key == "ember_treant" || key == "sanctuary_golem" || key == "triune_guard") return artwork("card.guardian");
    if (key == "mist_gate") return artwork("card.blink");
    if (key == "blood_oath" || key == "prima_beacon") return artwork("card.chain_lightning");
    if (key == "time_mender") return artwork("card.heal");
    if (key == "land_naturo") return artwork("tile.grass");
    if (key.starts_with("land_")) return artwork("tile.sand");
    if (key == "field") return artwork("tile.grass");
    if (key == "quarry") return artwork("tile.sand");
    return nullptr;
}
const std::string* unit_picture(const std::string& key) {
    if (const auto* art = picture(key)) return art;
    if (key.starts_with("geo_")) return artwork("card.guardian");
    if (key.starts_with("aero_") || key.starts_with("melo_")) return artwork("card.scout");
    if (key.starts_with("hydro_") || key.starts_with("paleo_")) return artwork("card.sage");
    if (key.starts_with("prima_") || key.starts_with("faith_")) return artwork("card.cleric");
    return artwork("card.soldier");
}
const std::string* card_picture(const backend::MainCard& card) {
    if (const auto* art = picture(card.key)) return art;
    if (card.kind == "unit") return unit_picture(card.key);
    const auto& effect = card.kind == "composite" && !card.effects.empty() ? card.effects.front().effect : card.kind;
    if (effect == "damage") return artwork("card.fireball");
    if (effect == "heal") return artwork("card.heal");
    if (effect == "teleport" || effect == "move") return artwork("card.blink");
    if (effect == "refresh" || effect == "increase_attack") return artwork("card.haste");
    if (effect == "draw") return artwork("card.insight");
    return nullptr;
}
std::string material_cost(const backend::MainCard& card, bool compact) {
    if (card.material_cost.empty()) return "コストなし";
    std::string result;
    for (const auto& [name, count] : card.material_cost) {
        if (!result.empty()) result += compact ? "  " : " / ";
        result += (compact ? name.substr(0, 3) : name) + " " + std::to_string(count);
    }
    return result;
}
std::string required_lands(const backend::MainCard& card) {
    std::string result;
    for (const auto& name : card.required_lands) {
        if (!result.empty()) result += " + ";
        result += name;
    }
    return result;
}
void panel(Renderer& r, Rect rect) {
    r.fill(rect, PANEL);
    r.outline(rect, EDGE);
}
void command_button(Renderer& r, Rect rect, const std::string& label, unsigned id, unsigned hovered,
                    bool enabled, bool primary = false) {
    if (enabled) {
        r.button(rect, label, id, hovered, primary);
    } else {
        r.fill(rect, PANEL);
        r.outline(rect, EDGE);
        r.text(label, rect.x + rect.width / 2, rect.y + (rect.height - 24) / 2 - 2,
            24, {.43f, .51f, .51f, 1}, 0, true);
    }
}
void draw_card(Renderer& r, Rect rect, const backend::MainCard& card, unsigned id, bool focus, bool playable) {
    const float center = rect.x + rect.width / 2;
    const float image_size = std::min(rect.width - 18, rect.height - 64);
    r.fill(rect, playable ? Color{.062f, .105f, .112f, 1} : PANEL, id);
    if (const auto* art = card_picture(card)) {
        const float tone = playable ? 1.f : .65f;
        r.sprite(r.image(*art), {center - image_size / 2, rect.y + 8, image_size, image_size},
            {tone, tone, tone, 1}, id);
    }
    r.outline(rect, focus ? GOLD : EDGE, focus ? 2.f : 1.f, id);
    r.text(card.name, center, rect.y + image_size + 14, 21, GOLD, id, true);
    const bool free_land = !card.produces.empty() && card.material_cost.empty();
    const auto label = free_land ? card.produces + " +" + std::to_string(card.value) :
        material_cost(card, rect.width < 180 && card.material_cost.size() > 1);
    r.text(label, center, rect.y + image_size + 42, 16, free_land ? material_color(card.produces) : MUTED, id, true);
}
}

void MainGameScene::start(SceneID mode) {
    stop();
    _scene = mode;
    switch (mode) {
    case SceneID::DUEL: case SceneID::AI_DUEL: _mode = Mode::DUEL; break;
    case SceneID::SIEGE: _mode = Mode::SIEGE; break;
    case SceneID::CTF: case SceneID::AI_CTF: _mode = Mode::CTF; break;
    default: _mode = Mode::STORY; break;
    }
    // The player moves first; the computer takes the second side, as the CLI's -ai does.
    if (computer()) _session.start(_mode, _seed, backend::ComputerOptions{backend::computer_model(_mode), 1});
    else _session.start(_mode, _seed);
}
std::string MainGameScene::side_name(unsigned side) const {
    if (computer()) {
        if (const auto ai = _session.computer_side()) return side == *ai ? "AI" : "あなた";
    }
    return player_name(side, versus());
}
std::string MainGameScene::result_text(const backend::MainState& s) const {
    if (computer() && s.phase == Phase::ENDED && (s.winner == 0 || s.winner == 1))
        return side_name(unsigned(s.winner)) + "の勝利";
    return match_result(s);
}
void MainGameScene::start_online(const backend::OnlineOptions& options) {
    stop();
    _scene = SceneID::ONLINE;
    _mode = options.mode;
    _online.start(options);
}
bool MainGameScene::open_replay(const std::filesystem::path& path) {
    try {
        const auto selected = path.empty() ? choose_replay_file(false) : path;
        if (selected.empty()) return false;
        stop();
        _scene = SceneID::REPLAY;
        _replay = backend::load_replay(selected);
        _mode = _replay->mode;
    } catch (const std::exception& error) {
        stop();
        _scene = SceneID::REPLAY;
        _replay_error = error.what();
    }
    return true;
}
void MainGameScene::stop() {
    _session.stop();
    _online.stop();
    _replay.reset();
    _step = 0;
    _next_replay_step.reset();
    _replay_error.clear();
    _save_notice.clear();
    _handoff = _ending_local_turn = false;
    cancel_selection();
}
const backend::MainState& MainGameScene::state() const {
    if (_replay) return _replay->frames[_step].state;
    return online() ? _online.state() : _session.state();
}
Stage MainGameScene::status() const {
    if (_replay) return Stage::READY;
    if (!_replay_error.empty()) return Stage::ERROR_;
    return online() ? _online.status() : _session.status();
}
const std::string& MainGameScene::error() const {
    if (!_replay_error.empty()) return _replay_error;
    return online() ? _online.error() : _session.error();
}
void MainGameScene::cancel_selection() {
    _selected_card.reset();
    _selected_cell.reset();
    _selected_leader.reset();
    _targeting_skill = false;
    _targets.clear();
    _remove_card = false;
    _page = 0;
}
void MainGameScene::poll() {
    if (online()) {
        if (_online.poll()) cancel_selection();
        return;
    }
    if (reviewing()) {
        const auto now = std::chrono::steady_clock::now();
        if (_next_replay_step && now >= *_next_replay_step) {
            seek_replay(_step + 1);
            if (_next_replay_step) _next_replay_step = now + REPLAY_INTERVAL;
        }
        return;
    }
    const bool was_playing = status() == Stage::BUSY && state().phase == Phase::BATTLE;
    const bool second_leader = status() == Stage::BUSY && state().phase == Phase::LEADER_SELECT && state().select_side == 1;
    const unsigned old_side = state().hand_side;
    if (_session.poll()) {
        _ending_local_turn = false;
        if (status() == Stage::READY && versus() && !computer() && state().phase == Phase::BATTLE &&
            (second_leader || (was_playing && state().hand_side != old_side))) {
            _handoff = true;
        }
    }
}
void MainGameScene::submit(const backend::MainCommand* command) {
    if (command && !_handoff && (online() ? _online.command(*command) : _session.command(*command))) {
        _ending_local_turn = !online() && !computer() && versus() && command->kind == "end";
        cancel_selection();
    }
}

std::pair<float, float> MainGameScene::cell_center(unsigned cell) const {
    const BoardPerspective board(state().size);
    const auto tile = board.cell(cell);
    const auto point = board.point(tile.x + .5f, tile.y + .5f);
    return {point.x, point.y};
}
std::vector<const backend::MainCommand*> MainGameScene::candidates() const {
    std::vector<const backend::MainCommand*> result;
    if (reviewing() || status() != Stage::READY || state().phase != Phase::BATTLE || _handoff) return result;
    const auto skill = _targeting_skill ? active_skill() : std::string_view{};
    for (const auto& c : state().legal) {
        const bool matches = _selected_card ? c.kind == "play" && c.index == int(*_selected_card) :
            _selected_cell && c.source == _selected_cell &&
                (_targeting_skill ? c.kind == "skill" && c.skill == skill :
                    c.kind == "move" || c.kind == "attack");
        if (matches && c.targets.size() >= _targets.size() &&
            std::equal(_targets.begin(), _targets.end(), c.targets.begin())) result.push_back(&c);
    }
    return result;
}
const backend::MainPiece* MainGameScene::selected_piece() const {
    if (!_selected_cell) return nullptr;
    const auto& piece = state().cells[*_selected_cell].piece;
    return piece ? &*piece : nullptr;
}
const backend::Leader* MainGameScene::leader_for(const backend::MainPiece& piece) const {
    const auto& leader = state().leaders[piece.side];
    return leader && leader->key == piece.key ? &*leader : nullptr;
}
std::string_view MainGameScene::active_skill() const {
    if (const auto* piece = selected_piece()) {
        if (const auto* leader = leader_for(*piece)) return leader->active ? std::string_view(leader->skill) : std::string_view{};
        if (std::ranges::find(piece->skills, "build") != piece->skills.end()) return "build";
    }
    return {};
}
const backend::MainCommand* MainGameScene::skill_command() const {
    const auto skill = active_skill();
    if (skill.empty()) return nullptr;
    const auto& legal = state().legal;
    const auto it = std::ranges::find_if(legal, [&](const backend::MainCommand& c) {
        return c.source == _selected_cell && c.kind == "skill" && c.skill == skill;
    });
    return it == legal.end() ? nullptr : &*it;
}
void MainGameScene::click_cell(unsigned cell) {
    if (state().cells[cell].blocked) return;
    for (const auto* c : candidates()) {
        if (c->targets.size() <= _targets.size() || c->targets[_targets.size()] != cell) continue;
        if (c->targets.size() == _targets.size() + 1) submit(c);
        else _targets.push_back(cell);
        return;
    }
    if (!_selected_card && !_targeting_skill) {
        _selected_cell = _selected_cell == cell ? std::nullopt : std::optional<unsigned>(cell);
    }
}

void MainGameScene::draw_board(Renderer& r, unsigned hovered, const std::vector<const backend::MainCommand*>& allowed) {
    const auto& s = state();
    const BoardPerspective board(s.size);
    const bool ready = status() == Stage::READY;
    const auto& grass = r.image(artwork_or("tile.grass", "image/tile/maptile_sogen_hana.png"));
    const auto& sand = r.image(artwork_or("tile.sand", "image/tile/maptile_sabaku.png"));
    const float size = float(s.size);
    const float rim = size * .015f;
    const float front_edge = size + rim;
    const Rect table{-rim, -rim, size + 2 * rim, size + 2 * rim};
    const auto surface = board.surface(table);
    const auto underside = board.surface(table, -.075f);
    r.fill_quad(board.surface({-2 * rim, -rim, size + 4 * rim, size + 3 * rim}, -.09f),
        {.010f, .018f, .021f, 1}, 0, BOARD_PANEL);
    r.fill_quad({{surface[1], underside[1], underside[2], surface[2]}}, {.15f, .10f, .060f, 1}, 0, BOARD_PANEL);
    r.fill_quad(surface, {.035f, .043f, .036f, 1}, 0, BOARD_PANEL);
    board.outline(r, table, rim * .38f, {.27f, .23f, .15f, 1}, 0);

    // The board surface owns the picking ID, including highlights and land markers.
    for (unsigned i = 0; i < s.cells.size(); ++i) {
        const auto& cell = s.cells[i];
        const auto tile = board.cell(i);
        if (cell.blocked) {
            r.fill_quad(board.surface(inset(tile, .035f)), {.016f, .029f, .037f, 1}, 0, BOARD_PANEL);
            const auto center = board.point(tile.x + .5f, tile.y + .5f);
            r.text("×", center.x, center.y - 10, 20, EDGE, 0, true);
            continue;
        }
        const unsigned id = ready ? i + 1 : 0;
        const bool target = std::ranges::any_of(allowed, [&](const backend::MainCommand* command) {
            return command->targets.size() > _targets.size() && command->targets[_targets.size()] == i;
        });
        const auto face = inset(tile, .014f);
        const Color tint = target ? Color{.86f, .97f, .70f, 1} : Color{.66f, .69f, .56f, 1};
        r.sprite_quad(cell.castle || i / s.size < s.size / 2 ? sand : grass, board.surface(face), tint, id, BOARD_PANEL);
        if (cell.castle) {
            r.fill_quad(board.surface(inset(tile, .10f)), {.41f, .24f, .062f, .36f}, id, BOARD_PANEL);
            board.outline(r, inset(tile, .10f), .045f, GOLD, id);
        }
        if (cell.land) {
            const auto badge = board.surface({tile.x + .06f, tile.y + .72f, .88f, .23f});
            r.fill_quad(badge, {.011f, .022f, .027f, .95f}, id, BOARD_PANEL);
            r.fill_quad(board.surface({tile.x + .06f, tile.y + .72f, .035f, .23f}),
                side_color(cell.land->side), id, BOARD_PANEL);
        }
        const bool selected = _selected_cell == i || std::ranges::find(_targets, i) != _targets.end();
        if (target || selected || (id && id == hovered))
            board.outline(r, inset(tile, .04f), .045f, target ? TARGET : GOLD, id);
    }

    for (unsigned i = 0; i < s.cells.size(); ++i) {
        const auto& cell = s.cells[i];
        if (cell.blocked) continue;
        const auto tile = board.cell(i);
        const unsigned id = ready ? i + 1 : 0;
        if (cell.castle) {
            const auto marker = board.point(tile.x + .78f, tile.y + .10f);
            r.text("城", marker.x, marker.y - 5, 14, GOLD, id, true);
        }
        if (cell.land) {
            const auto marker = board.point(tile.x + .51f, tile.y + .83f);
            r.text(cell.land->material + "+" + std::to_string(cell.land->income), marker.x, marker.y - 7,
                14, material_color(cell.land->material), id, true, true);
        }
        if (!cell.piece && !cell.wall) continue;

        const auto foot = board.point(tile.x + .5f, tile.y + .64f);
        const float tile_width = board.point(tile.x + 1, tile.y + .64f).x - board.point(tile.x, tile.y + .64f).x;
        const float icon_size = std::min(tile_width * .58f, 88.f);
        const Rect token{foot.x - icon_size / 2, foot.y - icon_size, icon_size, icon_size};
        const unsigned owner = cell.piece ? cell.piece->side : cell.wall->side;
        const auto* art = cell.piece ? unit_picture(cell.piece->key) : artwork("structure.barricade");
        const auto* leader = cell.piece ? leader_for(*cell.piece) : nullptr;
        const auto tint = leader && !artwork("card." + leader->key) ? material_color(leader->material) : Color{};
        r.fill_quad(board.surface({tile.x + .19f, tile.y + .48f, .62f, .24f}),
            {.006f, .012f, .012f, .73f}, id, BOARD_PANEL);
        r.fill(token, PANEL, id, BOARD_PANEL);
        if (art) r.sprite(r.image(*art), token, tint, id, BOARD_PANEL);
        else r.text(cell.piece ? "兵" : "壁", foot.x, token.y + icon_size * .15f, icon_size * .55f, GOLD, id, true);
        r.outline(token, side_color(owner), 2, id, BOARD_PANEL);
        r.fill({token.x, foot.y - 13, icon_size, 13}, PANEL, id, BOARD_PANEL);
        const auto stats = cell.piece ? std::to_string(cell.piece->hp) + "/" + std::to_string(cell.piece->attack) :
            "HP " + std::to_string(cell.wall->hp);
        r.text(stats, foot.x, foot.y - 14, 15, cell.piece && !cell.piece->ready ? MUTED : Color{}, id, true, true);
    }
    for (unsigned i = 0; i < s.size; ++i) {
        const float middle = float(i) + .5f;
        const auto file = board.point(middle, front_edge);
        const auto rank = board.point(-rim, middle);
        r.text(s.cells[i].position.substr(0, 1), file.x, file.y + 17, 20, MUTED, 0, true, true);
        r.text(std::to_string(i + 1), rank.x - 16, rank.y - 10, 19, MUTED, 0, true, true);
    }
}

void MainGameScene::draw_battle(Renderer& r, unsigned hovered) {
    const auto& s = state();
    const bool board_is_ctf = _mode == Mode::CTF;
    const bool ready = status() == Stage::READY;
    panel(r, {32, 88, 264, 494});
    panel(r, BOARD_PANEL);
    panel(r, {948, 88, 300, 494});
    for (unsigned side = 0; side < 2; ++side) {
        const auto& p = s.players[side];
        const float y = 107 + side * 139.f;
        r.fill({50, y + 4, 3, 45}, side_color(side));
        r.text(side_name(side) + (online() && _online.side() == side ? "（あなた）" : ""),
            62, y, 20, side_color(side));
        if (s.leaders[side]) r.text(s.leaders[side]->name, 62, y + 24, 18, GOLD);
        r.text("手札 " + std::to_string(p.hand_count) + " / 山札 " + std::to_string(p.deck_count),
            62, y + 47, 16, MUTED);
        auto materials = p.materials;
        materials.try_emplace(p.primary_material, 0);
        for (const auto& cell : s.cells) {
            if (cell.land && cell.land->side == side) materials.try_emplace(cell.land->material, 0);
        }
        size_t i = 0;
        for (const auto& [name, amount] : materials) {
            r.text(name + " " + std::to_string(amount), 54 + float(i % 3) * 77, y + 70 + float(i / 3) * 15,
                18, material_color(name), 0, false, true);
            ++i;
        }
    }

    const auto [title, goal] = objective(s.objective);
    r.text(title, 976, 109, 33, GOLD);
    r.text(goal, 977, 161, 18, MUTED);
    r.text("手番 " + std::to_string(s.turn) + "  /  " + side_name(s.active_side),
        977, 201, 21, side_color(s.active_side));
    if (board_is_ctf) r.text("中央列で戦線が分かれます", 977, 241, 19, MUTED);
    else if (_mode == Mode::SIEGE) r.text("後攻は40手番守り切ると勝利", 977, 241, 19, MUTED);
    else if (!versus()) r.text("金貨 " + std::to_string(s.gold) + "  /  デッキ " + std::to_string(s.deck.size()) + " 枚",
        977, 241, 19, MUTED);

    const auto allowed = candidates();
    draw_board(r, hovered, allowed);

    const bool hand_hover = hovered >= action::HAND_BASE && hovered - action::HAND_BASE < s.hand.size();
    auto card = _selected_card;
    if (hand_hover) card = hovered - action::HAND_BASE;
    if (card) {
        const auto& entry = s.hand[*card];
        const auto [kind, description] = card_detail(entry);
        r.text(entry.name, 54, 388, 24, GOLD);
        r.text(kind, 54, 418, 18, MUTED);
        if (entry.kind == "composite") {
            for (size_t i = 0; i < entry.effects.size(); ++i) {
                const auto& effect = entry.effects[i];
                const auto target = effect_target(effect.target);
                r.text(std::to_string(i + 1) + ". " + (target.empty() ? "" : target + "に") + effect_label(effect),
                    977, 337 + float(i) * 24, 19, GOLD);
            }
        } else if (!description.empty()) r.text(description, 54, 447, 17, MUTED);
        lines(r, material_cost(entry, false), 54, 472, 17, 13, GOLD);
        if (!entry.required_lands.empty()) {
            r.text("必要な土地", 54, 519, 17, MUTED);
            lines(r, required_lands(entry), 54, 544, 16, 14, TARGET);
        }
    } else {
        auto inspected = _selected_cell;
        if (!inspected && hovered > 0 && hovered <= s.cells.size()) inspected = hovered - 1;
        if (inspected) {
            const auto& c = s.cells[*inspected];
            float y = 388;
            r.text(c.position + (c.castle ? "  城" : ""), 55, y, 24, GOLD);
            if (c.piece) {
                r.text(c.piece->name, 55, y += 31, 23, side_color(c.piece->side));
                r.text("HP " + std::to_string(c.piece->hp) + "/" + std::to_string(c.piece->max_hp) +
                    "  攻撃 " + std::to_string(c.piece->attack), 55, y += 29, 20, MUTED);
                r.text(c.piece->ready ? "行動可能" : "行動済み", 55, y += 27, 17, MUTED);
            }
            if (c.wall) {
                r.text("防壁  HP " + std::to_string(c.wall->hp), 55, y += 27, 20, side_color(c.wall->side));
            }
            if (c.land) {
                r.text("土地 " + c.land->material + " +" + std::to_string(c.land->income), 55, y + 28, 17,
                    material_color(c.land->material));
            }
        }
    }

    if (reviewing()) {
        if (s.phase != Phase::BATTLE) r.text(match_result(s), 977, 297, 23, GOLD);
    } else if (computer() && _session.computer_turn()) {
        r.text("AIが考えています…", 977, 297, 21, GOLD);
    } else if (status() == Stage::BUSY) r.text("操作を処理中…", 977, 297, 21, GOLD);
    else if (online() && _online.side() != s.active_side)
        r.text("相手の手番です", 977, 297, 21, MUTED);
    else if (_selected_card) {
        const std::string instruction = allowed.empty() ? "今は使用できません" :
            (_targets.empty() ? "光るマスを選択" : "次の光るマスを選択");
        r.text(instruction, 977, 297, 21, GOLD);
    } else if (_targeting_skill) r.text("光るスキル対象を選択", 977, 297, 21, GOLD);
    else if (_selected_cell) {
        r.text(allowed.empty() ? "マスの詳細を表示中" : "光るマスへ移動・攻撃", 977, 297, 21, GOLD);
    } else r.text("手札か盤面の駒を選択", 977, 297, 21, MUTED);

    if (!reviewing()) {
        const auto* piece = card ? nullptr : selected_piece();
        const auto* leader = piece ? leader_for(*piece) : nullptr;
        if (leader) {
            r.text(leader->active ? "固有スキル" : leader->skill_name + " / 常時", 977, 329, 19, GOLD);
            lines(r, leader->description, 977, 354, 17, 14, MUTED);
            if (leader->active) command_button(r, SKILL, leader->skill_name, action::SKILL_BASE, hovered, ready && skill_command(), _targeting_skill);
        } else if (!card && active_skill() == "build") {
            command_button(r, SKILL, "建設", action::SKILL_BASE, hovered, ready && skill_command());
        }
        command_button(r, END_TURN, "手番を終了", action::PASS, hovered, ready && s.find("end"), true);
        r.text("右クリックで選択解除", 977, 548, 18, MUTED);
    }

    r.text(side_name(s.hand_side) + "の手札", 42, 593, 21, side_color(s.hand_side));
    if (computer() && !_session.computer_command().empty())
        r.text("AIの直前の操作  " + _session.computer_command(), 300, 593, 18, MUTED);
    for (size_t i = 0; i < s.hand.size(); ++i) {
        const auto id = action::HAND_BASE + unsigned(i);
        draw_card(r, hand_rect(i), s.hand[i], ready ? id : 0, _selected_card == i || hovered == id,
            reviewing() || (online() && _online.side() != s.active_side) || (ready && s.find("play", int(i))));
    }
}

void MainGameScene::draw_leader_select(Renderer& r, unsigned hovered) {
    const auto& s = state();
    const unsigned side = *s.select_side;
    const bool ready = status() == Stage::READY;
    r.text("リーダーを選択", 46, 96, 36, GOLD);
    if (versus()) {
        const auto label = online() ? (_online.side() == side ? "あなたの選択" : "相手が選択中") :
            computer() ? (_session.computer_side() == side ? "AIのリーダーとデッキ" : "あなたの選択") :
            player_name(side, true) + "の選択";
        r.text(label, 360, 104, 24, side_color(side));
        if (side == 1 && s.leaders[0])
            r.text("先攻  " + s.leaders[0]->name, 630, 110, 19, BLUE);
    }
    const size_t first = _page * LEADER_PAGE_SIZE;
    const size_t last = std::min(first + LEADER_PAGE_SIZE, s.leader_choices.size());
    for (size_t i = first; i < last; ++i) {
        const auto& leader = s.leader_choices[i];
        const auto rect = leader_rect(i - first);
        const unsigned id = ready && (reviewing() || online() || s.find("leader", int(i))) ? LEADER_BASE + unsigned(i - first) : 0;
        const bool focus = _selected_leader == i || (id && hovered == id);
        const auto color = material_color(leader.material);
        r.fill(rect, focus ? Color{.075f, .125f, .135f, 1} : PANEL, id);
        r.outline(rect, focus ? GOLD : EDGE, focus ? 2.f : 1.f, id);
        r.fill({rect.x + 12, rect.y + 14, 4, 71}, color, id);
        if (const auto* image = picture(leader.key)) {
            const auto* own_art = artwork("card." + leader.key);
            r.sprite(r.image(*image), {rect.x + 24, rect.y + 14, 76, 76}, own_art ? Color{} : color, id);
        }
        r.text(leader.material, rect.x + 109, rect.y + 25, 19, color, id, false, true);
        r.text(leader.active ? "発動" : "常時", rect.x + 111, rect.y + 52, 16, MUTED, id);
        r.text(leader.name, rect.x + 15, rect.y + 98, 23, GOLD, id);
        r.text(leader.skill_name, rect.x + 15, rect.y + 127, 18, MUTED, id);
    }
    if (s.leader_choices.size() > LEADER_PAGE_SIZE) {
        command_button(r, LEADER_PREVIOUS, "前のページ", PREVIOUS, hovered, ready && _page > 0);
        command_button(r, LEADER_NEXT, "次のページ", NEXT, hovered, ready && last < s.leader_choices.size());
    }

    panel(r, {903, 169, 345, 510});
    if (_selected_leader) {
        const auto& leader = s.leader_choices[*_selected_leader];
        const auto color = material_color(leader.material);
        r.text(leader.name, 926, 190, 26, GOLD);
        r.text(leader.material, 926, 232, 25, color, 0, false, true);
        if (const auto* image = picture(leader.key)) {
            const auto* own_art = artwork("card." + leader.key);
            r.sprite(r.image(*image), {1143, 190, 82, 82}, own_art ? Color{} : color);
        }
        r.text(leader.skill_name, 926, 295, 25, GOLD);
        r.text(leader.active ? (leader.target ? "発動 / 対象を選択" : "発動") : "常時効果",
            926, 333, 18, MUTED);
        lines(r, leader.description, 926, 360, 20, 14, MUTED);
        if (!leader.starter_cards.empty()) {
            r.text(online() ? "リーダーの部族カード" : "初期デッキの部族カード", 926, 465, 20, GOLD);
            for (size_t i = 0; i < std::min(size_t{5}, leader.starter_cards.size()); ++i) {
                const auto& card = leader.starter_cards[i];
                const float y = 496 + float(i) * 24;
                if (const auto* art = card_picture(card))
                    r.sprite(r.image(*art), {926, y - 1, 21, 21});
                r.text(card.name, 958, y, 18, MUTED);
                r.text(material_cost(card, false), 1130, y + 1, 17, color);
            }
        }
    } else {
        r.text("固有スキル", 926, 195, 29, GOLD);
        lines(r, reviewing() ? "候補をクリックすると固有スキルと初期デッキを確認できます。" :
            "候補をクリックしてスキルを確認し、リーダーを決定してください。", 926, 253, 22, 12, MUTED);
    }
    if (!reviewing()) command_button(r, CONFIRM_LEADER, "このリーダーに決定", CONFIRM, hovered,
        ready && _selected_leader && s.find("leader", int(*_selected_leader)), true);
    if (_session.choosing_computer_leader()) command_button(r, RANDOM_LEADER, "おまかせ", RANDOM, hovered, true);
}

void MainGameScene::draw_event(Renderer& r, unsigned hovered) {
    const auto& s = state();
    const bool ready = status() == Stage::READY;
    panel(r, {193, 137, 894, 539});
    if (_handoff) {
        r.text(player_name(s.hand_side, true) + "の手番", 640, 239, 46, side_color(s.hand_side), 0, true);
        r.text("操作する人が交代したら、手札を表示してください。", 640, 321, 23, MUTED, 0, true);
        r.button(CONTINUE, "手札を表示", HANDOFF, hovered, true);
        return;
    }
    if (s.phase == Phase::BRANCH) {
        r.text("次の戦いへ", 640, 212, 42, GOLD, 0, true);
        command_button(r, LEFT_CHOICE, "商人へ", BRANCH_LEFT, hovered, ready && s.find("merchant"));
        command_button(r, RIGHT_CHOICE, "祈りを捧げる", BRANCH_RIGHT, hovered, ready && s.find("pray"));
        r.text("金貨でカードを購入・除外", 431, 395, 21, MUTED, 0, true);
        r.text("次戦の開始資材を増やす", 849, 395, 21, MUTED, 0, true);
        r.text("自陣の土地・防壁・資材は次の戦いへ", 640, 552, 23, MUTED, 0, true);
        return;
    }
    if (s.phase == Phase::REWARD || s.phase == Phase::MERCHANT) {
        const bool reward = s.phase == Phase::REWARD;
        r.text(reward ? "勝利報酬" : "商人", 219, 163, 40, GOLD);
        r.text("金貨 " + std::to_string(s.gold) + "  /  デッキ " + std::to_string(s.deck.size()) + " 枚",
            931, 183, 20, MUTED, 0, true);
        r.text(reviewing() ? (reward ? "報酬候補" : "販売カード") : reward ? "デッキへ加えるカードを1枚選んでください" :
            (_remove_card ? "金貨1枚を使って除外するカードを選択" : "金貨1枚でカードを購入して次の戦いへ"),
            219, 223, 24, MUTED);
        if (_remove_card) {
            const size_t first = _page * PAGE_SIZE;
            const size_t last = std::min(first + PAGE_SIZE, s.deck.size());
            for (size_t index = first; index < last; ++index) {
                const auto id = DECK_BASE + unsigned(index - first);
                const auto& card = s.deck[index];
                command_button(r, deck_rect(index - first), card.name, id, hovered,
                    ready && s.find("remove", int(index)));
            }
            r.text(std::to_string(_page + 1) + " / " + std::to_string((s.deck.size() + PAGE_SIZE - 1) / PAGE_SIZE),
                640, 545, 23, GOLD, 0, true, true);
            command_button(r, PREVIOUS_PAGE, "前のページ", PREVIOUS, hovered, _page > 0);
            command_button(r, NEXT_PAGE, "次のページ", NEXT, hovered, last < s.deck.size());
        } else {
            const size_t first = _page * OFFER_PAGE_SIZE;
            const size_t last = std::min(first + OFFER_PAGE_SIZE, s.choices.size());
            for (size_t i = first; i < last; ++i) {
                const auto id = CHOICE_BASE + unsigned(i - first);
                const auto& card = s.choices[i];
                auto face = choice_rect(i - first);
                face.height -= 26;
                const bool playable = ready && s.find(reward ? "reward" : "buy", int(i));
                draw_card(r, face, card, playable ? id : 0, hovered == id, playable || reviewing());
                const auto detail = card_detail(card).second;
                if (!detail.empty()) r.text(detail, face.x + face.width / 2, face.y + face.height + 7, 18, MUTED, 0, true);
                if (!card.required_lands.empty()) {
                    r.text("必要な土地", face.x + 9, face.y + face.height + 34, 16, MUTED);
                    r.text(required_lands(card), face.x + 9, face.y + face.height + 55, 17, TARGET);
                }
            }
            if (s.choices.size() > OFFER_PAGE_SIZE) {
                const auto pages = (s.choices.size() + OFFER_PAGE_SIZE - 1) / OFFER_PAGE_SIZE;
                r.text(std::to_string(_page + 1) + " / " + std::to_string(pages), 855, 265, 20, GOLD, 0, true, true);
                command_button(r, PREVIOUS_OFFER_PAGE, "前のページ", PREVIOUS, hovered, ready && _page > 0);
                command_button(r, NEXT_OFFER_PAGE, "次のページ", NEXT, hovered, ready && last < s.choices.size());
            }
        }
        if (!reward && !reviewing()) command_button(r, REMOVE, _remove_card ? "購入に戻る" : "カードを除外", REMOVE_CARD,
            hovered, ready && (_remove_card || s.find("remove", 0)));
        if (!reviewing()) command_button(r, SKIP, reward ? "報酬を見送る" : "商人を出る", SKIP_EVENT, hovered,
            ready && s.find(reward ? "skip" : "leave"));
        return;
    }
    r.text(result_text(s), 640, 261, 48, GOLD, 0, true);
    if (s.result_reason == "opponent_disconnected")
        r.text("相手との接続が終了しました", 640, 337, 24, MUTED, 0, true);
    if (!online()) r.button(CONTINUE, "もう一度遊ぶ", action::RESET, hovered, true);
}

void MainGameScene::seek_replay(size_t step) {
    const auto last = _replay->frames.size() - 1;
    _step = std::min(step, last);
    if (_step == last) _next_replay_step.reset();
    cancel_selection();
}

void MainGameScene::draw_replay_controls(Renderer& r, unsigned hovered) {
    const auto last = _replay->frames.size() - 1;
    command_button(r, REPLAY_FIRST, "最初", FIRST_STEP, hovered, _step > 0);
    command_button(r, REPLAY_PREVIOUS, "前へ", PREVIOUS_STEP, hovered, _step > 0);
    command_button(r, REPLAY_PLAY, _next_replay_step ? "停止" : "再生", PLAY_REPLAY, hovered, last > 0, true);
    command_button(r, REPLAY_NEXT, "次へ", NEXT_STEP, hovered, _step < last);
    command_button(r, REPLAY_LAST, "最後", LAST_STEP, hovered, _step < last);
    const auto& command = _replay->frames[_step].command;
    auto length = std::min(command.size(), size_t{100});
    while (length < command.size() && (static_cast<unsigned char>(command[length]) & 0xc0) == 0x80) --length;
    r.text("手数 " + std::to_string(_step) + " / " + std::to_string(last) + "     " +
        (command.empty() ? "記録開始時" : command.substr(0, length)), 42, 772, 18, GOLD);
}

void MainGameScene::draw(Renderer& r, unsigned hovered) {
    const auto& s = state();
    r.fill({0, 0, CANVAS_WIDTH, CANVAS_HEIGHT}, {.016f, .029f, .037f, 1});
    r.fill({0, 0, CANVAS_WIDTH, 72}, PANEL);
    r.fill({0, 71, CANVAS_WIDTH, 1}, EDGE);
    r.text("frontage", 31, 8, 51, GOLD, 0, false, true);
    const std::string mode = _mode == Mode::DUEL ? "決闘" : _mode == Mode::SIEGE ? "攻城戦" :
        _mode == Mode::CTF ? "CTF" : "ストーリー";
    const auto title = reviewing() ? (_replay ? "リプレイ / " + mode : "リプレイ") :
        online() ? "オンライン / " + mode : computer() ? "AI対戦 / " + mode : versus() ? "ローカル / " + mode : mode;
    r.text(title, 260, 22, reviewing() ? 21.f : 26.f, MUTED);
    if (s.stage && s.phase != Phase::LEADER_SELECT) r.text("第 " + std::to_string(s.stage) + " 戦", 532, 24, 24, GOLD);
    r.button({1082, 17, 166, 38}, "タイトルへ", action::BACK, hovered);
    if (can_save_replay())
        r.button(SAVE_REPLAY, "リプレイを保存", SAVE, hovered);
    if (status() == Stage::STARTING || status() == Stage::OFFLINE || _ending_local_turn) {
        r.text(online() ? "対戦相手を待っています…" :
            _ending_local_turn ? "手番を切り替えています…" : "ゲームを準備しています…",
            640, 324, 30, MUTED, 0, true);
    } else if (status() == Stage::ERROR_) {
        r.text(online() ? "対戦サーバーに接続できませんでした" :
            reviewing() ? "リプレイを開けませんでした" : computer() ? "AI対戦を続けられませんでした" :
            "本編データを読み込めませんでした", 640, 251, 31, RED, 0, true);
        lines(r, error(), 215, 312, 17, 49, MUTED);
        if (!reviewing() && !online()) r.button(CONTINUE, "再試行", action::RESET, hovered, true);
    } else if (s.phase == Phase::LEADER_SELECT) {
        draw_leader_select(r, hovered);
    } else if (_replay && (s.phase == Phase::WON || s.phase == Phase::LOST || s.phase == Phase::ENDED)) {
        draw_battle(r, hovered);
    } else if (_handoff || s.phase != Phase::BATTLE) {
        draw_event(r, hovered);
    } else draw_battle(r, hovered);
    if (_replay) draw_replay_controls(r, hovered);
    else if (!s.action_error.empty() && status() == Stage::READY)
        r.text(s.action_error, 640, 772, 17, RED, 0, true);
    else if (!_save_notice.empty())
        r.text(_save_notice, 640, 772, 17, GOLD, 0, true);
}

SceneID MainGameScene::activate_replay(unsigned id) {
    if (!_replay) return SceneID::REPLAY;
    const auto last = _replay->frames.size() - 1;
    if (id == PLAY_REPLAY && last > 0) {
        if (_next_replay_step) _next_replay_step.reset();
        else {
            if (_step == last) seek_replay(0);
            _next_replay_step = std::chrono::steady_clock::now() + REPLAY_INTERVAL;
        }
    } else if (id == FIRST_STEP || id == PREVIOUS_STEP || id == NEXT_STEP || id == LAST_STEP) {
        _next_replay_step.reset();
        if (id == FIRST_STEP) seek_replay(0);
        if (id == PREVIOUS_STEP && _step > 0) seek_replay(_step - 1);
        if (id == NEXT_STEP) seek_replay(_step + 1);
        if (id == LAST_STEP) seek_replay(last);
    } else if (state().phase == Phase::LEADER_SELECT) {
        if (id == PREVIOUS && _page > 0) { --_page; _selected_leader.reset(); }
        if (id == NEXT && (_page + 1) * LEADER_PAGE_SIZE < state().leader_choices.size()) { ++_page; _selected_leader.reset(); }
        if (id >= LEADER_BASE && id - LEADER_BASE < LEADER_PAGE_SIZE) {
            const size_t index = _page * LEADER_PAGE_SIZE + id - LEADER_BASE;
            if (index < state().leader_choices.size()) _selected_leader = index;
        }
    } else if (state().phase == Phase::REWARD || state().phase == Phase::MERCHANT) {
        if (id == PREVIOUS && _page > 0) --_page;
        if (id == NEXT && (_page + 1) * OFFER_PAGE_SIZE < state().choices.size()) ++_page;
    } else if (id > 0 && id <= state().cells.size()) {
        const bool same = _selected_cell == id - 1;
        cancel_selection();
        if (!same) _selected_cell = id - 1;
    } else if (id >= action::HAND_BASE && id - action::HAND_BASE < state().hand.size()) {
        const bool same = _selected_card == id - action::HAND_BASE;
        cancel_selection();
        if (!same) _selected_card = id - action::HAND_BASE;
    }
    return SceneID::REPLAY;
}

SceneID MainGameScene::activate(unsigned id) {
    if (id == action::BACK) return SceneID::LOBBY;
    if (reviewing()) return activate_replay(id);
    if (id == action::RESET && !online() && status() != Stage::BUSY) { start(_scene); return _scene; }
    if (status() != Stage::READY) return _scene;
    if (_handoff) {
        if (id == HANDOFF) _handoff = false;
        return _scene;
    }
    if (id == SAVE && can_save_replay()) {
        try {
            const auto path = choose_replay_file(true);
            if (!path.empty()) {
                save_replay(path);
                _save_notice = "リプレイを保存しました";
            }
        } catch (const std::exception& error) {
            _save_notice = error.what();
        }
        return _scene;
    }
    if (id != 0) _save_notice.clear();

    const auto& s = state();
    switch (s.phase) {
    case Phase::LEADER_SELECT: {
        if (id == CONFIRM && _selected_leader) submit(s.find("leader", int(*_selected_leader)));
        else if (id == RANDOM) { if (_session.randomize_computer_leader()) cancel_selection(); }
        else if (id == PREVIOUS && _page > 0) { --_page; _selected_leader.reset(); }
        else if (id == NEXT && (_page + 1) * LEADER_PAGE_SIZE < s.leader_choices.size()) { ++_page; _selected_leader.reset(); }
        else if (id >= LEADER_BASE && id - LEADER_BASE < LEADER_PAGE_SIZE) {
            const size_t index = _page * LEADER_PAGE_SIZE + id - LEADER_BASE;
            if (index < s.leader_choices.size() && (online() || s.find("leader", int(index)))) _selected_leader = index;
        }
        break;
    }
    case Phase::BATTLE:
        if (id == action::PASS) submit(s.find("end"));
        else if (id == action::SKILL_BASE) {
            if (const auto* skill = skill_command()) {
                if (skill->targets.empty()) submit(skill);
                else {
                    _targeting_skill = !_targeting_skill;
                    _targets.clear();
                }
            }
        }
        else if (id >= action::HAND_BASE && id - action::HAND_BASE < s.hand.size()) {
            const size_t index = id - action::HAND_BASE;
            const bool was_selected = _selected_card == index;
            cancel_selection();
            if (!was_selected) {
                _selected_card = index;
                const auto* command = s.find("play", int(index));
                if (command && command->targets.empty()) submit(command);
            }
        } else if (id > 0 && id <= s.cells.size()) click_cell(id - 1);
        break;
    case Phase::BRANCH:
        if (id == BRANCH_LEFT) submit(s.find("merchant"));
        if (id == BRANCH_RIGHT) submit(s.find("pray"));
        break;
    case Phase::REWARD:
    case Phase::MERCHANT: {
        const bool reward = s.phase == Phase::REWARD;
        if (id == SKIP_EVENT) submit(s.find(reward ? "skip" : "leave"));
        else if (id == REMOVE_CARD && !reward && (_remove_card || s.find("remove", 0))) {
            _remove_card = !_remove_card;
            _page = 0;
        } else if (_remove_card) {
            if (id == PREVIOUS && _page > 0) --_page;
            else if (id == NEXT && (_page + 1) * PAGE_SIZE < s.deck.size()) ++_page;
            else if (id >= DECK_BASE && id - DECK_BASE < PAGE_SIZE)
                submit(s.find("remove", int(_page * PAGE_SIZE + id - DECK_BASE)));
        } else if (id == PREVIOUS && _page > 0) {
            --_page;
        } else if (id == NEXT && (_page + 1) * OFFER_PAGE_SIZE < s.choices.size()) {
            ++_page;
        } else if (id >= CHOICE_BASE && id - CHOICE_BASE < OFFER_PAGE_SIZE) {
            submit(s.find(reward ? "reward" : "buy", int(_page * OFFER_PAGE_SIZE + id - CHOICE_BASE)));
        }
        break;
    }
    default: break;
    }
    return _scene;
}
}
