#include "game.hpp"
#include "../../global.hpp"
#include "../../resource/artwork.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace frontage {
namespace {
const std::array<std::string_view, 4> ART_KEYS{"card.soldier", "card.guardian", "card.archer", "card.scout"};
const std::array<std::string, 4> NAMES{"兵士", "守護者", "弓兵", "斥候"};
void draw_unit(Renderer& r, unsigned unit, Rect rect, unsigned id = 0, std::optional<Rect> clip = std::nullopt) {
    if (const auto* art = artwork(ART_KEYS[unit])) r.sprite(r.image(*art), rect, {}, id, clip);
    else r.text(NAMES[unit], rect.x + rect.width / 2, rect.y + rect.height / 3, 21, {}, id, true);
}
constexpr Color GOLD{.96f, .70f, .29f, 1};
constexpr Color MUTED{.43f, .55f, .58f, 1};
constexpr Color BLUE{.18f, .58f, .75f, 1};
constexpr Color RED{.86f, .34f, .20f, 1};
std::string coordinate(unsigned cell) {
    return std::string(1, char('A' + cell % Board::SIZE)) + std::to_string(cell / Board::SIZE + 1);
}
}
std::pair<float, float> GameScene::cell_center(unsigned cell) const {
    const float step = 76 * _zoom;
    return {466 + _pan_x + (float(cell % Board::SIZE) - 3) * step,
            411 + _pan_y + (float(cell / Board::SIZE) - 3) * step};
}
void GameScene::pan(float dx, float dy) {
    _pan_x = std::clamp(_pan_x + dx, -220.0f, 220.0f);
    _pan_y = std::clamp(_pan_y + dy, -180.0f, 180.0f);
}
void GameScene::zoom(float wheel) { _zoom = std::clamp(_zoom * std::exp(wheel * .09f), .65f, 1.55f); }
void GameScene::reset_camera() { _zoom = 1; _pan_x = 0; _pan_y = 0; }
void GameScene::draw(Renderer& r, unsigned hovered) {
    r.fill({0, 0, CANVAS_WIDTH, CANVAS_HEIGHT}, {.018f, .030f, .039f, 1});
    r.fill({0, 0, CANVAS_WIDTH, 74}, {.025f, .043f, .052f, 1});
    r.fill({0, 73, CANVAS_WIDTH, 1}, {.19f, .23f, .22f, 1});
    r.text("frontage", 31, 11, 50, GOLD, 0, false, true);
    r.text("LOCAL  /  配置サンドボックス", 264, 27, 20, {.62f, .69f, .68f, 1});
    r.button(BACK_BUTTON, "タイトルへ", action::BACK, hovered);

    r.fill({32, 96, 868, 650}, {.026f, .044f, .048f, 1});
    r.outline({32, 96, 868, 650}, {.12f, .19f, .19f, 1});
    r.text("THE FIELD", 54, 108, 18, MUTED, 0, false, true);
    r.text("7 x 7", 815, 108, 18, MUTED, 0, false, true);
    const float step = 76 * _zoom;
    const float side = step - 3;
    const auto& sand = r.image(artwork_or("tile.sand", "image/tile/maptile_sabaku.png"));
    const auto& grass = r.image(artwork_or("tile.grass", "image/tile/maptile_sogen_hana.png"));
    for (unsigned cell = 0; cell < Board::CELLS; ++cell) {
        const auto [x, y] = cell_center(cell);
        const Rect tile{x - side / 2, y - side / 2, side, side};
        const unsigned id = cell + 1;
        const auto unit = _board.unit_at(cell);
        const bool selected = unit && _board.selected() == unit;
        Color tint = cell / Board::SIZE < 3 ? Color{.55f, .44f, .30f, 1} : Color{.40f, .51f, .38f, 1};
        if (cell / Board::SIZE == 3) tint = {.49f, .48f, .34f, 1};
        if (id == hovered || selected) tint = {.85f, .80f, .56f, 1};
        r.sprite(cell / Board::SIZE < 3 ? sand : grass, tile, tint, id, BOARD_VIEW);
        if (_board.selected() && !unit) {
            r.outline({tile.x + 3, tile.y + 3, side - 6, side - 6}, {.29f, .60f, .52f, .65f}, 1, id, BOARD_VIEW);
            r.fill({x - 2, y - 2, 4, 4}, {.55f, .86f, .66f, .75f}, id, BOARD_VIEW);
        }
        if (unit) {
            const auto& piece = _board.units()[*unit];
            const Rect card{x - side * .40f, y - side * .44f, side * .80f, side * .84f};
            r.fill({card.x + 3, card.y + 4, card.width, card.height}, {0, 0, 0, .55f}, id, BOARD_VIEW);
            draw_unit(r, piece.artwork, card, id, BOARD_VIEW);
            r.fill({card.x, card.y + card.height - 4, card.width, 4}, piece.side ? RED : BLUE, id, BOARD_VIEW);
            r.outline(card, selected ? GOLD : (piece.side ? RED : BLUE), selected ? 3.0f : 1.0f, id, BOARD_VIEW);
        }
        if (selected || hovered == id) r.outline(tile, GOLD, 2, id, BOARD_VIEW);
    }
    if (_zoom <= 1.02f && _pan_x == 0 && _pan_y == 0) {
        for (unsigned i = 0; i < Board::SIZE; ++i) {
            const auto [x, y] = cell_center(i);
            r.text(std::string(1, char('A' + i)), x, 124, 18, MUTED, 0, true, true);
            const auto row = cell_center(i * Board::SIZE);
            r.text(std::to_string(i + 1), 177, row.second - 11, 18, MUTED, 0, true, true);
        }
    }
    r.fill({56, 708, 820, 1}, {.12f, .20f, .20f, 1});
    const auto selected = _board.selected();
    const std::string status = selected ? "選択中 : " + NAMES[_board.units()[*selected].artwork] + "  /  空きマスをクリックして移動"
                                       : "駒をクリックして選択  /  移動回数 " + std::to_string(_board.moves());
    r.text(status, 56, 716, 18, {.67f, .73f, .68f, 1});

    r.fill({930, 96, 318, 650}, {.029f, .048f, .055f, 1});
    r.outline({930, 96, 318, 650}, {.15f, .22f, .23f, 1});
    r.text(selected ? "SELECTED UNIT" : "YOUR PIECES", 954, 113, 23, GOLD, 0, false, true);
    if (selected) {
        const auto& unit = _board.units()[*selected];
        draw_unit(r, unit.artwork, {960, 158, 258, 258});
        r.outline({960, 158, 258, 258}, unit.side ? RED : BLUE, 2);
        r.text(NAMES[unit.artwork], 956, 433, 23, {.88f, .87f, .74f, 1});
        r.text(std::string(unit.side ? "朱の陣営" : "蒼の陣営") + "   /   " + coordinate(unit.cell), 956, 471, 20, MUTED);
        r.text("光っている空きマスへ移動できます。", 954, 521, 17, {.60f, .72f, .64f, 1});
    } else {
        for (unsigned i = 0; i < 4; ++i) {
            const Rect card{960.0f + (i % 2) * 134.0f, 160.0f + (i / 2) * 134.0f, 124, 124};
            draw_unit(r, i, card);
            r.outline(card, {.22f, .31f, .30f, 1});
        }
        r.text("8体の駒、2つの陣営。", 954, 442, 22, {.79f, .82f, .72f, 1});
        r.text("好きな駒を選んで、", 954, 486, 19, MUTED);
        r.text("空いているマスに動かしてみよう。", 954, 517, 18, MUTED);
    }
    r.button({954, 590, 270, 46}, "選択を解除", action::CANCEL, hovered);
    r.button(RESET_BUTTON, "初期配置に戻す", action::RESET, hovered);
    r.text("右クリック : 選択解除", 1089, 717, 16, MUTED, 0, true);

    r.button({32, 757, 168, 32}, "視点を戻す", action::CAMERA, hovered);
    r.text("WASD / 中ドラッグ : 移動    ホイール : 拡大縮小", 221, 762, 17, MUTED);
    r.text("R : 初期配置   ESC : 戻る", 965, 762, 17, MUTED);
}
SceneID GameScene::activate(unsigned id) {
    if (id == action::BACK) return SceneID::LOBBY;
    if (id == action::RESET) _board.reset();
    else if (id == action::CANCEL) _board.deselect();
    else if (id == action::CAMERA) reset_camera();
    else if (id >= 1 && id <= Board::CELLS) _board.click(id - 1);
    return SceneID::LOCAL_GAME;
}
}
