#include "pve.hpp"
#include "../../global.hpp"
#include "../../resource/artwork.hpp"
#include <algorithm>

namespace frontage {
namespace {
constexpr Color GOLD{.96f, .70f, .29f, 1}, MUTED{.43f, .55f, .58f, 1}, BLUE{.22f, .64f, .82f, 1}, RED{.85f, .38f, .22f, 1};
constexpr Color POISON{.58f, .85f, .32f, 1};
void button(Renderer& r, Rect rect, const std::string& label, unsigned id, unsigned hovered, bool enabled, bool primary = false) {
    if (enabled) r.button(rect, label, id, hovered, primary);
    else {
        r.fill(rect, {.035f, .05f, .055f, 1}); r.outline(rect, {.10f, .15f, .15f, 1});
        r.text(label, rect.x + rect.width / 2, rect.y + (rect.height - 24) / 2 - 2, 24, {.21f, .29f, .29f, 1}, 0, true);
    }
}
const char* art(const std::string& key) {
    if (const auto* generated = artwork("card." + key)) return generated->c_str();
    if (key == "soldier") return "image/piece/少年グルーシャ.png";
    if (key == "archer") return "image/piece/爛漫に咲く花・姫百子.png";
    if (key == "guardian") return "image/piece/旗将炎猿・ドモルドス.png";
    return nullptr;
}
void paragraph(Renderer& r, const std::string& value, float x, float y, float size, Color color, size_t columns = 15, unsigned rows = 3) {
    size_t start = 0, cursor = 0;
    float count = 0;
    unsigned row = 0;
    while (cursor < value.size() && row < rows) {
        const auto c = static_cast<unsigned char>(value[cursor]);
        if (c == '\n') {
            r.text(value.substr(start, cursor - start), x, y + row * (size + 8), size, color);
            start = ++cursor; count = 0; ++row; continue;
        }
        cursor += c < 0x80 ? 1 : (c < 0xe0 ? 2 : (c < 0xf0 ? 3 : 4));
        count += c < 0x80 ? .55f : 1.f;
        if (count >= float(columns) || cursor >= value.size()) {
            r.text(value.substr(start, cursor - start), x, y + row * (size + 8), size, color);
            start = cursor; count = 0; ++row;
        }
    }
}
}
void PveScene::clear_selection() { _card.reset(); _unit.reset(); _skill.reset(); _targets.clear(); }
bool PveScene::close_catalogue() { const bool open = _catalogue_open; _catalogue_open = false; return open; }
void PveScene::start() { close_catalogue(); _catalogue_page = 0; clear_selection(); _battle_log.clear(); _revision = 0; _session.start(); }
void PveScene::stop() { close_catalogue(); clear_selection(); _battle_log.clear(); _session.stop(); }
void PveScene::poll() {
    _session.poll();
    if (_revision != state().revision) {
        if (state().command_ok) clear_selection();
        _battle_log.insert(_battle_log.end(), state().events.begin(), state().events.end());
        if (_battle_log.size() > 12) _battle_log.erase(_battle_log.begin(), _battle_log.end() - 12);
        _revision = state().revision;
    }
}
std::pair<float, float> PveScene::cell_center(unsigned cell) const {
    const auto width = state().initialized ? state().width : 5;
    const auto height = state().initialized ? state().height : 5;
    const float step = std::min(82.0f, 410.0f / float(std::max(width, height)));
    return {466 + (float(cell % width) - float(width - 1) / 2) * step,
            346 + (float(cell / width) - float(height - 1) / 2) * step};
}
std::vector<const backend::LegalCommand*> PveScene::candidates() const {
    std::vector<const backend::LegalCommand*> result;
    if (state().stage != backend::Stage::READY || state().over) return result;
    for (const auto& c : state().legal) {
        if (_card) {
            if (c.kind != "play" || c.card != int(*_card) || c.targets.size() < _targets.size()) continue;
            if (!std::equal(_targets.begin(), _targets.end(), c.targets.begin())) continue;
        } else if (_skill && _unit) {
            if (c.kind != "skill" || c.source != _unit || c.skill != *_skill || c.targets.size() < _targets.size()) continue;
            if (!std::equal(_targets.begin(), _targets.end(), c.targets.begin())) continue;
        } else if (_unit) {
            if ((c.kind != "move" && c.kind != "attack") || c.targets.size() != 2 || c.targets[0] != *_unit) continue;
        } else continue;
        result.push_back(&c);
    }
    return result;
}
void PveScene::click_cell(unsigned cell) {
    if (state().stage != backend::Stage::READY || state().over) return;
    const auto available = candidates();
    const size_t target_index = _card || _skill ? _targets.size() : 1;
    for (const auto* c : available) {
        if (c->targets.size() <= target_index || c->targets[target_index] != cell) continue;
        if (c->targets.size() == target_index + 1) { command(c->command); return; }
        _targets.push_back(cell); return;
    }
    if (!_card && !_skill) {
        if (state().piece_at(cell) || state().structure_at(cell)) {
            const bool same = _unit == cell;
            clear_selection();
            if (!same) _unit = cell;
        }
    }
}
void PveScene::draw_catalogue(Renderer& r, unsigned hovered) {
    const auto& cards = state().catalogue;
    const auto pages = std::max(size_t(1), (cards.size() + CATALOGUE_PAGE_SIZE - 1) / CATALOGUE_PAGE_SIZE);
    _catalogue_page = std::min(_catalogue_page, pages - 1);
    r.fill({0, 0, CANVAS_WIDTH, CANVAS_HEIGHT}, {.018f, .030f, .039f, 1});
    r.fill({32, 88, 1216, 658}, {.026f, .044f, .048f, 1});
    r.outline({32, 88, 1216, 658}, MUTED);
    r.text("カード一覧 / " + std::to_string(cards.size()) + "種", 64, 108, 32, GOLD);
    r.text("ユニットと魔法の能力・効果を確認できます", 64, 152, 18, MUTED);
    r.button(CATALOGUE_CLOSE_BUTTON, "対戦へ戻る", action::CATALOGUE, hovered);
    const auto first = _catalogue_page * CATALOGUE_PAGE_SIZE;
    for (size_t i = first; i < std::min(first + CATALOGUE_PAGE_SIZE, cards.size()); ++i) {
        const auto& card = cards[i];
        const auto slot = i - first;
        const Rect rect{64 + float(slot % 4) * 294, 191 + float(slot / 4) * 238, 270, 220};
        r.fill(rect, {.04f, .07f, .08f, 1});
        r.outline(rect, {.14f, .23f, .25f, 1});
        r.text(std::to_string(i + 1) + " / " + (card.effect == "summon" ? "ユニット" : "魔法"), rect.x + 14, rect.y + 10, 16, MUTED);
        r.text(std::to_string(card.cost), rect.x + 246, rect.y + 8, 25, GOLD, 0, true, true);
        r.text(card.name, rect.x + 14, rect.y + 41, 23, GOLD);
        const auto detail = card.effect == "summon" ?
            "HP " + std::to_string(card.hp) + " / 攻撃 " + std::to_string(card.atk) + " / 射程 " + std::to_string(card.range) +
            (card.move_range > 0 ? " / 移動 " + std::to_string(card.move_range) : "") :
            (card.targets == 0 ? "対象指定なし" : "対象 " + std::to_string(card.targets) + "か所");
        if (const auto* picture = art(card.key)) {
            r.sprite(r.image(picture), {rect.x + 194, rect.y + 38, 60, 60});
            paragraph(r, detail, rect.x + 14, rect.y + 76, 13, BLUE, 12, 2);
        } else r.text(detail, rect.x + 14, rect.y + 78, 15, BLUE);
        paragraph(r, card.description, rect.x + 14, rect.y + 118, 16, {.67f, .75f, .73f, 1}, 15, 4);
    }
    button(r, CATALOGUE_PREVIOUS_BUTTON, "前のページ", action::CATALOGUE_PREVIOUS, hovered, _catalogue_page > 0);
    r.text(std::to_string(_catalogue_page + 1) + " / " + std::to_string(pages), 640, 689, 23, GOLD, 0, true, true);
    button(r, CATALOGUE_NEXT_BUTTON, "次のページ", action::CATALOGUE_NEXT, hovered, _catalogue_page + 1 < pages);
    r.text("ESC / 右クリック : 対戦へ戻る", 64, 762, 18, MUTED);
}
void PveScene::draw(Renderer& r, unsigned hovered) {
    if (_catalogue_open) { draw_catalogue(r, hovered); return; }
    const auto& s = state();
    const bool ready = s.stage == backend::Stage::READY && !s.over;
    r.fill({0, 0, CANVAS_WIDTH, CANVAS_HEIGHT}, {.018f, .030f, .039f, 1});
    r.fill({0, 0, CANVAS_WIDTH, 74}, {.025f, .043f, .052f, 1});
    r.fill({0, 73, CANVAS_WIDTH, 1}, {.19f, .23f, .22f, 1});
    r.text("frontage", 31, 11, 50, GOLD, 0, false, true);
    r.text("SAMPLE GAME / PVE", 264, 24, 25, {.62f, .69f, .68f, 1}, 0, false, true);
    r.text(s.turn ? "TURN " + std::to_string(s.turn) : "LOADING", 741, 24, 27, GOLD, 0, false, true);
    button(r, CATALOGUE_BUTTON, "カード一覧", action::CATALOGUE, hovered, !s.catalogue.empty());
    r.button({1082, 18, 166, 38}, "タイトルへ", action::BACK, hovered);
    r.fill({32, 96, 868, 650}, {.026f, .044f, .048f, 1});
    r.outline({32, 96, 868, 650}, {.12f, .19f, .19f, 1});
    r.text("THE FIELD / " + std::to_string(s.initialized ? s.width : 5) + " x " + std::to_string(s.initialized ? s.height : 5), 54, 108, 18, MUTED, 0, false, true);
    r.text("NPC CORE  " + std::to_string(s.players[1].hp), 660, 108, 20, RED, 0, false, true);
    const unsigned width = s.initialized ? s.width : 5, height = s.initialized ? s.height : 5;
    const float step = std::min(82.0f, 410.0f / float(std::max(width, height)));
    const auto& sand = r.image(artwork_or("tile.sand", "image/tile/maptile_sabaku.png"));
    const auto& grass = r.image(artwork_or("tile.grass", "image/tile/maptile_sogen_hana.png"));
    const auto available = candidates();
    for (unsigned cell = 0; cell < width * height; ++cell) {
        const auto [x, y] = cell_center(cell);
        const Rect tile{x - step / 2 + 1, y - step / 2 + 1, step - 2, step - 2};
        const unsigned id = ready ? cell + 1 : 0;
        bool target = false;
        const size_t index = _card || _skill ? _targets.size() : 1;
        for (const auto* c : available) if (c->targets.size() > index && c->targets[index] == cell) target = true;
        const Color tint = target ? Color{.75f, .83f, .52f, 1} : Color{.35f, .42f, .31f, 1};
        r.sprite(cell / width < height / 2 ? sand : grass, tile, tint, id);
        if (const auto* building = s.structure_at(cell)) {
            const Rect block{x - step * .38f, y - step * .37f, step * .76f, step * .70f};
            r.fill(block, {.08f, .095f, .10f, 1}, id);
            if (const auto* picture = artwork("structure." + building->key)) r.sprite(r.image(*picture), block, {}, id);
            else {
                for (int row = 0; row < 3; ++row) {
                    r.fill({block.x + 3, block.y + 4 + row * 13.f, block.width - 6, 10}, {.19f, .21f, .22f, 1}, id);
                    const float seam = row % 2 ? .65f : .35f;
                    r.fill({block.x + block.width * seam, block.y + 4 + row * 13.f, 2, 10}, {.05f, .06f, .07f, 1}, id);
                }
                r.text(building->icon.empty() ? "#" : building->icon, x, block.y - 1, 42, GOLD, id, true, true);
            }
            r.outline(block, building->side ? RED : BLUE, 2, id);
            r.fill({block.x, block.y + block.height - 13, block.width, 13}, {.012f, .025f, .03f, .95f}, id);
            r.text("HP " + std::to_string(building->hp), x, block.y + block.height - 15, 17, {}, id, true, true);
            if (building->shield > 0) {
                r.fill({tile.x + 2, tile.y + 2, 33, 18}, {.018f, .05f, .08f, .97f}, id);
                r.text("盾" + std::to_string(building->shield), tile.x + 4, tile.y + 2, 14, BLUE, id);
            }
        }
        if (const auto* p = s.piece_at(cell)) {
            const Rect portrait{x - step * .34f, y - step * .37f, step * .68f, step * .70f};
            r.fill(portrait, p->side ? Color{.13f, .047f, .03f, 1} : Color{.028f, .08f, .12f, 1}, id);
            if (const auto* image = art(p->key)) r.sprite(r.image(image), portrait, {}, id);
            else r.text(p->icon.empty() ? "F" : p->icon, x, portrait.y + 1, 48, GOLD, id, true, true);
            r.outline(portrait, p->side ? RED : BLUE, p->ready ? 2.0f : 1.0f, id);
            r.fill({portrait.x, portrait.y + portrait.height - 13, portrait.width, 13}, {.012f, .025f, .03f, .95f}, id);
            r.text(std::to_string(p->hp) + " / " + std::to_string(p->atk), x, portrait.y + portrait.height - 15, 17, {}, id, true, true);
            if (p->frozen) r.outline(portrait, {.45f, .85f, 1, 1}, 3, id);
            if (p->shield > 0) {
                r.fill({tile.x + 2, tile.y + 2, 33, 18}, {.018f, .05f, .08f, .97f}, id);
                r.text("盾" + std::to_string(p->shield), tile.x + 4, tile.y + 2, 14, BLUE, id);
            }
            if (p->poison_turns > 0) {
                r.fill({tile.x + tile.width - 35, tile.y + 2, 33, 18}, {.04f, .06f, .015f, .97f}, id);
                r.text("毒" + std::to_string(p->poison_turns), tile.x + tile.width - 33, tile.y + 2, 14, POISON, id);
            }
        }
        const bool selected_target = std::find(_targets.begin(), _targets.end(), cell) != _targets.end();
        if (target || selected_target || _unit == cell || hovered == cell + 1)
            r.outline(tile, target ? Color{.45f, .85f, .65f, 1} : GOLD, 2, id);
    }
    for (unsigned column = 0; column < width; ++column) {
        const auto [x, y] = cell_center(column);
        r.text(std::string(1, char('A' + column)), x, y - step / 2 - 19, 17, MUTED, 0, true, true);
    }
    for (unsigned row = 0; row < height; ++row) {
        const auto [x, y] = cell_center(row * width);
        r.text(std::to_string(row + 1), x - step / 2 - 15, y - 10, 17, MUTED, 0, true, true);
    }
    std::string preview_image, preview_name, preview_detail;
    Color preview_border = GOLD;
    const auto preview_card = _card ? _card :
        (hovered >= action::HAND_BASE && size_t(hovered - action::HAND_BASE) < s.hand.size() ?
            std::optional<size_t>(hovered - action::HAND_BASE) : std::nullopt);
    if (preview_card && *preview_card < s.hand.size()) {
        const auto& card = s.hand[*preview_card];
        if (const auto* picture = art(card.key)) preview_image = picture;
        preview_name = card.name;
        preview_detail = "COST " + std::to_string(card.cost) + (card.effect == "summon" ? " / UNIT" : " / SPELL");
    } else {
        const auto cell = _unit ? _unit : (hovered >= 1 && hovered <= width * height ? std::optional<unsigned>(hovered - 1) : std::nullopt);
        if (cell && s.piece_at(*cell)) {
            const auto& piece = *s.piece_at(*cell);
            if (const auto* picture = art(piece.key)) preview_image = picture;
            preview_name = piece.name;
            preview_detail = "HP " + std::to_string(piece.hp) + " / ATK " + std::to_string(piece.atk);
            preview_border = piece.side ? RED : BLUE;
        } else if (cell && s.structure_at(*cell)) {
            const auto& building = *s.structure_at(*cell);
            if (const auto* picture = artwork("structure." + building.key)) preview_image = *picture;
            preview_name = building.name;
            preview_detail = "HP " + std::to_string(building.hp) + " / " + std::to_string(building.max_hp);
            preview_border = building.side ? RED : BLUE;
        } else if (const auto* picture = artwork("card.core")) {
            preview_image = *picture; preview_name = "あなたのコア";
            preview_detail = "HP " + std::to_string(s.players[0].hp); preview_border = BLUE;
        }
    }
    if (!preview_image.empty()) {
        r.text("INSPECT", 56, 153, 19, GOLD, 0, false, true);
        r.fill({52, 180, 174, 174}, {.015f, .03f, .04f, 1});
        r.sprite(r.image(preview_image), {56, 184, 166, 166});
        r.outline({52, 180, 174, 174}, preview_border, 2);
        r.text(preview_name, 56, 370, 20, GOLD);
        r.text(preview_detail, 56, 408, 20, MUTED, 0, false, true);
    }
    const auto* skill_actor = _unit ? s.piece_at(*_unit) : nullptr;
    const bool show_skills = skill_actor && !skill_actor->skills.empty();
    if (show_skills) {
        r.text("SKILLS", 711, 153, 19, GOLD, 0, false, true);
        size_t description_index = 0;
        for (size_t i = 0; i < skill_actor->skills.size(); ++i) {
            const auto& skill = skill_actor->skills[i];
            bool legal = false;
            for (const auto& command : s.legal)
                if (command.kind == "skill" && command.source == _unit && command.skill == skill.key) legal = true;
            button(r, skill_rect(i), skill.name + " / " + std::to_string(skill.cost), action::SKILL_BASE + unsigned(i), hovered, ready && legal);
            if (_skill == skill.key || hovered == action::SKILL_BASE + i) description_index = i;
        }
        const auto& skill = skill_actor->skills[description_index];
        paragraph(r, skill.description, 711, skill_rect(skill_actor->skills.size()).y + 4, 15, MUTED, 10, 8);
    } else {
        r.text("BATTLE LOG", 711, 153, 19, GOLD, 0, false, true);
        const size_t first_event = _battle_log.size() > 5 ? _battle_log.size() - 5 : 0;
        for (size_t index = first_event; index < _battle_log.size(); ++index)
            paragraph(r, _battle_log[index], 711, 194 + float(index - first_event) * 65, 14, MUTED, 11, 2);
    }
    if (s.over) {
        r.fill({244, 267, 444, 140}, {.012f, .025f, .03f, .96f});
        r.outline({244, 267, 444, 140}, GOLD, 2);
        r.text(s.winner == 0 ? "VICTORY" : (s.winner == 1 ? "DEFEAT" : "DRAW"), 466, 280, 68, GOLD, 0, true, true);
        r.text(s.winner == 0 ? "あなたの勝利" : (s.winner == 1 ? "NPCの勝利" : "引き分け"), 466, 363, 26, {}, 0, true);
    }
    r.text("YOUR HAND / " + std::to_string(s.hand.size()) + "   CORE " + std::to_string(s.players[0].hp), 56, 553, 23, BLUE, 0, false, true);
    for (size_t index = 0; index < s.hand.size() && index < 8; ++index) {
        const auto& card = s.hand[index];
        const auto rect = hand_rect(index);
        const unsigned id = ready ? action::HAND_BASE + unsigned(index) : 0;
        bool playable = false;
        for (const auto& c : s.legal) if (c.kind == "play" && c.card == int(index)) playable = true;
        r.fill(rect, playable ? Color{.06f, .11f, .13f, 1} : Color{.04f, .055f, .06f, 1}, id);
        r.outline(rect, _card == index || hovered == id ? GOLD : MUTED, _card == index ? 2.0f : 1.0f, id);
        r.text(std::to_string(card.cost), rect.x + 7, rect.y + 2, 24, GOLD, id, false, true);
        if (const auto* image = art(card.key)) r.sprite(r.image(image), {rect.x + 12, rect.y + 23, 66, 66}, {}, id);
        else if (card.effect == "summon") r.text(card.icon.empty() ? "?" : card.icon, rect.x + 45, rect.y + 31, 40, BLUE, id, true, true);
        else r.text("魔", rect.x + 45, rect.y + 31, 35, GOLD, id, true);
        // Names remain inside the card, including the longer expansion unit names.
        const bool long_name = card.name.size() > 18;
        if (long_name) {
            // All text still uses the existing bitmap rasterizer; only layout wraps here.
            size_t split = 0;
            for (unsigned n = 0; n < 5 && split < card.name.size(); ++n) {
                const auto c = static_cast<unsigned char>(card.name[split]);
                split += c < 0x80 ? 1 : (c < 0xe0 ? 2 : (c < 0xf0 ? 3 : 4));
            }
            r.text(card.name.substr(0, split), rect.x + 45, rect.y + 83, 13, {}, id, true);
            r.text(card.name.substr(split), rect.x + 45, rect.y + 102, 13, {}, id, true);
        } else r.text(card.name, rect.x + 45, rect.y + 91, 14, {}, id, true);
    }
    std::string message = "手札を選んで対象へ / 味方の駒を選んで移動・攻撃・スキル";
    if (_card && *_card < s.hand.size()) message = s.hand[*_card].targets == 0 ? "右側の「このカードを使用」を押してください" :
        (_targets.empty() ? "光っている対象マスを選んでください" : "次の光っている対象マスを選んでください");
    if (_card && available.empty()) message = "いまはこのカードを使える対象・マナがありません";
    if (_unit && available.empty()) message = s.piece_at(*_unit) && s.piece_at(*_unit)->side == 1 ?
        "NPCの駒を確認しています / カードを選んで対象を指定" : "この駒はいま行動できません";
    if (show_skills && skill_actor->side == 0) message = "移動先・攻撃対象を選択 / スキルは盤面右のボタンから発動";
    if (_skill) message = "スキルの光っている対象マスを選んでください";
    if (_unit && s.structure_at(*_unit)) message = "建物を確認しています / カードや攻撃の対象にも指定できます";
    if (!s.action_error.empty()) message = s.action_error;
    if (s.stage == backend::Stage::STARTING) message = "サンプルゲームを準備しています";
    if (s.stage == backend::Stage::BUSY) message = "操作とNPCの行動を処理しています";
    if (s.stage == backend::Stage::ERROR_) message = "ゲームとの接続に失敗しました。やり直すかタイトルへ戻ってください。";
    if (s.over) message = "勝負がつきました。「最初からやり直す」で再挑戦できます。";
    r.text(message, 56, 718, 18, s.action_error.empty() ? MUTED : RED);
    r.fill({930, 96, 318, 650}, {.029f, .048f, .055f, 1});
    r.outline({930, 96, 318, 650}, {.15f, .22f, .23f, 1});
    r.text("LOCAL PVE", 954, 113, 25, GOLD, 0, false, true);
    r.text("あなた  HP " + std::to_string(s.players[0].hp) + "  マナ " + std::to_string(s.players[0].mana) + "/" + std::to_string(s.players[0].max_mana), 954, 159, 21, BLUE);
    r.text("NPC    HP " + std::to_string(s.players[1].hp) + "  マナ " + std::to_string(s.players[1].mana) + "/" + std::to_string(s.players[1].max_mana), 954, 199, 21, RED);
    r.text("山札 " + std::to_string(s.players[0].deck) + "枚  /  手札 " + std::to_string(s.hand.size()) + "枚", 954, 238, 19, MUTED);
    std::string title = "カードと駒を選択";
    std::string description = "敵のコアHPを0にすると勝利。召喚できるのは自陣2列です。";
    if (_card && *_card < s.hand.size()) { title = s.hand[*_card].name; description = s.hand[*_card].description; }
    else if (_unit) {
        if (const auto* unit = s.piece_at(*_unit)) {
            title = unit->name;
            description = "HP " + std::to_string(unit->hp) + "/" + std::to_string(unit->max_hp) + "  攻撃 " + std::to_string(unit->atk) +
                "\n射程 " + std::to_string(unit->range) + (unit->move_range > 0 ? "  移動 " + std::to_string(unit->move_range) : "") +
                "\n盾 " + std::to_string(unit->shield) + " / 毒 " + std::to_string(unit->poison_turns) + "手番" +
                (unit->frozen ? "\n凍結中" : (unit->ready ? "\n行動可能" : "\n行動済み"));
        } else if (const auto* building = s.structure_at(*_unit)) {
            title = building->name;
            description = "HP " + std::to_string(building->hp) + "/" + std::to_string(building->max_hp) + "  盾 " + std::to_string(building->shield) +
                "\n" + building->description;
        }
    }
    r.text(title, 954, 283, 24, GOLD);
    paragraph(r, description, 954, 316, 16, MUTED, 16, 4);
    const auto choices = candidates();
    const backend::LegalCommand* untargeted = nullptr;
    for (const auto* c : choices) if (c->kind == "play" && c->targets.empty()) untargeted = c;
    button(r, USE_BUTTON, "このカードを使用", action::USE_CARD, hovered, ready && untargeted);
    button(r, {954, 459, 270, 34}, "選択を解除", action::CANCEL, hovered, ready);
    button(r, END_BUTTON, "手番を終了 / NPCへ", action::PASS, hovered, ready, true);
    button(r, STEP_BUTTON, "おすすめの1手", action::STEP, hovered, ready);
    button(r, AUTO_BUTTON, "残りを自動対戦", action::AUTO, hovered, ready);
    r.button({954, 694, 270, 32}, "最初からやり直す", action::RECONNECT, hovered);
    if (s.over) r.text("撃破 " + std::to_string(s.stats.deaths) + " / 攻撃 " + std::to_string(s.stats.attacks) +
        " / 建設 " + std::to_string(s.stats.structures_built) + " / 建物破壊 " + std::to_string(s.stats.structures_destroyed), 32, 763, 18, GOLD);
    else r.text("右クリック : 選択解除   R : やり直す   ESC : タイトルへ", 32, 763, 18, MUTED);
}
SceneID PveScene::activate(unsigned id) {
    if (id == action::BACK) return SceneID::LOBBY;
    if (id == action::RECONNECT) { start(); return SceneID::PVE; }
    if (id == action::CATALOGUE && !state().catalogue.empty()) {
        _catalogue_open = !_catalogue_open; return SceneID::PVE;
    }
    if (_catalogue_open) {
        if (id == action::CANCEL) close_catalogue();
        else if (id == action::CATALOGUE_PREVIOUS && _catalogue_page > 0) --_catalogue_page;
        else if (id == action::CATALOGUE_NEXT && (_catalogue_page + 1) * CATALOGUE_PAGE_SIZE < state().catalogue.size()) ++_catalogue_page;
        return SceneID::PVE;
    }
    if (state().stage != backend::Stage::READY || state().over) return SceneID::PVE;
    if (id == action::PASS) command("end");
    else if (id == action::STEP) command("step");
    else if (id == action::AUTO) command("auto");
    else if (id == action::CANCEL) clear_selection();
    else if (id == action::USE_CARD) {
        for (const auto* candidate : candidates()) if (candidate->kind == "play" && candidate->targets.empty()) {
            const auto text = candidate->command; command(text); break;
        }
    } else if (id >= action::SKILL_BASE && _unit) {
        const auto* actor = state().piece_at(*_unit);
        const auto index = size_t(id - action::SKILL_BASE);
        if (actor && index < actor->skills.size()) {
            _skill = actor->skills[index].key; _targets.clear();
            for (const auto* candidate : candidates()) if (candidate->targets.empty()) {
                const auto text = candidate->command; command(text); break;
            }
        }
    } else if (id >= action::HAND_BASE && size_t(id - action::HAND_BASE) < state().hand.size()) {
        const auto index = size_t(id - action::HAND_BASE); clear_selection(); _card = index;
    } else if (id >= 1 && id <= state().width * state().height) click_cell(id - 1);
    return SceneID::PVE;
}
}
