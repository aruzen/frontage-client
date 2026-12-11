#include "main_game.hpp"
#include "../../global.hpp"
#include "../../resource/artwork.hpp"
#include <algorithm>

namespace frontage {
namespace {
using backend::Phase;
using backend::Stage;
constexpr Color GOLD{.98f, .77f, .38f, 1}, MUTED{.68f, .76f, .74f, 1};
constexpr Color BLUE{.40f, .80f, .95f, 1}, RED{.98f, .56f, .41f, 1};
constexpr Color PANEL{.029f, .053f, .060f, 1}, EDGE{.17f, .26f, .26f, 1};
constexpr Color TARGET{.56f, .95f, .66f, 1};
constexpr unsigned HANDOFF = 4001, BRANCH_LEFT = 4002, BRANCH_RIGHT = 4003, SKIP_EVENT = 4004;
constexpr unsigned REMOVE_CARD = 4005, PREVIOUS = 4006, NEXT = 4007, CHOICE_BASE = 4100, DECK_BASE = 4200;
constexpr Rect PREVIOUS_PAGE{219, 535, 210, 44};

Color side_color(unsigned side) { return side == 0 ? BLUE : RED; }
std::string player_name(unsigned side, bool ctf) {
    if (!ctf) return side == 0 ? "あなた" : "敵軍";
    return "プレイヤー " + std::to_string(side + 1);
}
std::pair<std::string, std::string> objective(const std::string& key) {
    if (key == "eliminate") return {"殲滅戦", "敵ユニットを全滅させる"};
    if (key == "siege") return {"攻城戦", "中央の城を占有して手番終了"};
    if (key == "boss") return {"ボス戦", "敵将を撃破する"};
    return {"旗取り", "敵の城を占有して手番終了"};
}
std::pair<std::string, std::string> card_detail(const backend::MainCard& card) {
    if (card.kind == "unit") return {"ユニット", "HP " + std::to_string(card.hp) +
        " / 攻撃 " + std::to_string(card.attack) + " / 射程 " + std::to_string(card.range)};
    if (card.kind == "land") return {"土地", "土地収入 +" + std::to_string(card.value)};
    if (card.kind == "damage") return {"魔法", std::to_string(card.value) + " ダメージ"};
    if (card.kind == "heal") return {"魔法", "HPを " + std::to_string(card.value) + " 回復"};
    if (card.kind == "teleport") return {"魔法", "味方ユニットを転移"};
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
    if (key == "leader") return artwork("card.core");
    if (key == "field") return artwork("tile.grass");
    if (key == "quarry") return artwork("tile.sand");
    return nullptr;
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
    if (const auto* art = picture(card.key)) {
        const float tone = playable ? 1.f : .65f;
        r.sprite(r.image(*art), {center - image_size / 2, rect.y + 8, image_size, image_size},
            {tone, tone, tone, 1}, id);
    }
    r.outline(rect, focus ? GOLD : EDGE, focus ? 2.f : 1.f, id);
    const auto kind = card_detail(card).first;
    r.text(card.name, center, rect.y + image_size + 14, 21, GOLD, id, true);
    r.text("資材 " + std::to_string(card.cost) + "  /  " + kind, center, rect.y + image_size + 42,
        16, MUTED, id, true);
}
}

void MainGameScene::start(SceneID mode) {
    _mode = mode;
    cancel_selection();
    _handoff = false;
    _ending_ctf_turn = false;
    _session.start(mode == SceneID::STORY ? backend::Mode::STORY : backend::Mode::CTF, _seed);
}
void MainGameScene::stop() { _session.stop(); }
void MainGameScene::cancel_selection() {
    _selected_card.reset();
    _selected_cell.reset();
    _targets.clear();
    _remove_card = false;
    _page = 0;
}
void MainGameScene::poll() {
    const bool was_playing = status() == Stage::BUSY && state().phase == Phase::BATTLE;
    const unsigned old_side = state().hand_side;
    if (_session.poll()) {
        _ending_ctf_turn = false;
        if (status() == Stage::READY && was_playing && _mode == SceneID::CTF &&
            state().phase == Phase::BATTLE && state().hand_side != old_side) {
            _handoff = true;
        }
    }
}
void MainGameScene::submit(const backend::MainCommand* command) {
    if (command && !_handoff && _session.command(*command)) {
        _ending_ctf_turn = _mode == SceneID::CTF && command->kind == "end";
        cancel_selection();
    }
}

Rect MainGameScene::cell_rect(unsigned cell) const {
    const auto size = state().size;
    const float step = std::min(134.f, 448.f / float(size));
    const float span = float(size) * step;
    return {622 - span / 2 + float(cell % size) * step + 1, 337 - span / 2 + float(cell / size) * step + 1,
        step - 2, step - 2};
}
std::vector<const backend::MainCommand*> MainGameScene::candidates() const {
    std::vector<const backend::MainCommand*> result;
    if (status() != Stage::READY || state().phase != Phase::BATTLE || _handoff) return result;
    for (const auto& c : state().legal) {
        const bool matches = _selected_card ? c.kind == "play" && c.index == int(*_selected_card) :
            _selected_cell && c.source == _selected_cell && (c.kind == "move" || c.kind == "attack");
        if (matches && c.targets.size() >= _targets.size() &&
            std::equal(_targets.begin(), _targets.end(), c.targets.begin())) result.push_back(&c);
    }
    return result;
}
const backend::MainCommand* MainGameScene::build_command() const {
    if (!_selected_cell) return nullptr;
    const auto& legal = state().legal;
    const auto it = std::ranges::find_if(legal, [&](const backend::MainCommand& c) {
        return c.source == _selected_cell && c.kind == "skill" && c.skill == "build" && c.targets.empty();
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
    if (!_selected_card) {
        _selected_cell = _selected_cell == cell ? std::nullopt : std::optional<unsigned>(cell);
    }
}

void MainGameScene::draw_battle(Renderer& r, unsigned hovered) {
    const auto& s = state();
    const bool ctf = _mode == SceneID::CTF;
    const bool ready = status() == Stage::READY;
    panel(r, {32, 88, 264, 494});
    panel(r, {310, 88, 624, 494});
    panel(r, {948, 88, 300, 494});
    for (unsigned side = 0; side < 2; ++side) {
        const auto& p = s.players[side];
        const float y = 112 + side * 94.f;
        r.fill({50, y + 4, 3, 60}, side_color(side));
        r.text(player_name(side, ctf), 65, y, 25, side_color(side));
        r.text("資材 " + std::to_string(p.supply), 65, y + 31, 24, GOLD);
        r.text("手札 " + std::to_string(p.hand_count) + " / 山札 " + std::to_string(p.deck_count),
            65, y + 60, 18, MUTED);
    }

    const auto [title, goal] = objective(s.objective);
    r.text(title, 976, 109, 33, GOLD);
    r.text(goal, 977, 161, 20, MUTED);
    r.text("手番 " + std::to_string(s.turn) + "  /  " + player_name(s.active_side, ctf),
        977, 201, 21, side_color(s.active_side));
    if (ctf) r.text("中央列で戦線が分かれます", 977, 241, 19, MUTED);
    else r.text("金貨 " + std::to_string(s.gold) + "  /  デッキ " + std::to_string(s.deck.size()) + " 枚",
        977, 241, 19, MUTED);

    const auto allowed = candidates();
    const auto& grass = r.image(artwork_or("tile.grass", "image/tile/maptile_sogen_hana.png"));
    const auto& sand = r.image(artwork_or("tile.sand", "image/tile/maptile_sabaku.png"));
    for (unsigned i = 0; i < s.cells.size(); ++i) {
        const auto& c = s.cells[i];
        const Rect tile = cell_rect(i);
        const float x = tile.x + tile.width / 2;
        if (c.blocked) {
            r.fill(tile, {.013f, .023f, .030f, 1});
            r.text("×", x, tile.y + tile.height * .31f, 22, EDGE, 0, true);
            continue;
        }
        const unsigned id = ready ? i + 1 : 0;
        const bool target = std::ranges::any_of(allowed, [&](const backend::MainCommand* command) {
            return command->targets.size() > _targets.size() && command->targets[_targets.size()] == i;
        });
        const auto tint = target ? Color{.80f, .88f, .66f, 1} : Color{.51f, .59f, .49f, 1};
        r.sprite(c.castle || i / s.size < s.size / 2 ? sand : grass, tile, tint, id);
        if (c.castle) {
            r.outline(tile, GOLD, 3, id);
            r.text("城", tile.x + tile.width - 15, tile.y + 1, 15, GOLD, id, true);
        }
        if (c.land) {
            r.fill({tile.x + 2, tile.y + tile.height - 17, tile.width - 4, 15}, PANEL, id);
            r.text("土地 +" + std::to_string(c.land->income), x, tile.y + tile.height - 17,
                13, side_color(c.land->side), id, true);
        }
        if (c.piece || c.wall) {
            const float icon = tile.width * .67f;
            const Rect token{x - icon / 2, tile.y + 4, icon, icon};
            const unsigned owner = c.piece ? c.piece->side : c.wall->side;
            const auto* art = c.piece ? picture(c.piece->key) : artwork("structure.barricade");
            r.fill(token, PANEL, id);
            if (art) r.sprite(r.image(*art), token, {}, id);
            else r.text(c.piece ? "兵" : "壁", x, token.y + icon * .15f, icon * .55f, GOLD, id, true);
            r.outline(token, side_color(owner), 2, id);
            r.fill({token.x, token.y + icon - 14, icon, 14}, PANEL, id);
            const auto stats = c.piece ? std::to_string(c.piece->hp) + "/" + std::to_string(c.piece->attack) :
                "HP " + std::to_string(c.wall->hp);
            r.text(stats, x, token.y + icon - 16, 16, c.piece && !c.piece->ready ? MUTED : Color{}, id, true, true);
        }
        if (target || _selected_cell == i || std::ranges::find(_targets, i) != _targets.end() || (hovered == id && id != 0))
            r.outline(tile, target ? TARGET : GOLD, 2, id);
    }
    for (unsigned i = 0; i < s.size; ++i) {
        const auto top = cell_rect(i);
        const auto left = cell_rect(i * s.size);
        r.text(s.cells[i].position.substr(0, 1), top.x + top.width / 2, top.y - 22, 20, MUTED, 0, true, true);
        r.text(std::to_string(i + 1), left.x - 17, left.y + left.height / 2 - 11, 20, MUTED, 0, true, true);
    }

    const bool hand_hover = hovered >= action::HAND_BASE && hovered - action::HAND_BASE < s.hand.size();
    auto card = _selected_card;
    if (hand_hover) card = hovered - action::HAND_BASE;
    if (card) {
        const auto& entry = s.hand[*card];
        const auto [kind, description] = card_detail(entry);
        r.text(entry.name, 54, 326, 26, GOLD);
        r.text(kind + "  /  資材 " + std::to_string(entry.cost), 54, 365, 21, MUTED);
        if (!description.empty()) r.text(description, 54, 401, 18, MUTED);
        if (const auto* art = picture(entry.key)) r.sprite(r.image(*art), {55, 439, 119, 119});
    } else {
        auto inspected = _selected_cell;
        if (!inspected && hovered > 0 && hovered <= s.cells.size()) inspected = hovered - 1;
        if (inspected) {
            const auto& c = s.cells[*inspected];
            float y = 321;
            r.text(c.position + (c.castle ? "  城" : ""), 55, y, 24, GOLD);
            if (c.piece) {
                r.text(c.piece->name, 55, y += 39, 24, side_color(c.piece->side));
                r.text("HP " + std::to_string(c.piece->hp) + "/" + std::to_string(c.piece->max_hp) +
                    "  攻撃 " + std::to_string(c.piece->attack), 55, y += 34, 21, MUTED);
                r.text(c.piece->ready ? "行動可能" : "行動済み", 55, y += 31, 18, MUTED);
            }
            if (c.wall) {
                r.text("防壁  HP " + std::to_string(c.wall->hp), 55, y += 37, 21, side_color(c.wall->side));
            }
            if (c.land) {
                r.text("土地収入 +" + std::to_string(c.land->income), 55, y + 36, 19, side_color(c.land->side));
            }
        }
    }

    if (status() == Stage::BUSY) r.text("操作を処理中…", 977, 297, 21, GOLD);
    else if (_selected_card) {
        const std::string instruction = allowed.empty() ? "今は使用できません" :
            (_targets.empty() ? "光るマスを選択" : "次の光るマスを選択");
        r.text(instruction, 977, 297, 21, GOLD);
    } else if (_selected_cell) {
        r.text(allowed.empty() ? "マスの詳細を表示中" : "光るマスへ移動・攻撃", 977, 297, 21, GOLD);
    } else r.text("手札か盤面の駒を選択", 977, 297, 21, MUTED);

    const auto* piece = _selected_cell && s.cells[*_selected_cell].piece ? &*s.cells[*_selected_cell].piece : nullptr;
    if (piece && std::ranges::find(piece->skills, "build") != piece->skills.end())
        command_button(r, BUILD, "建設", action::SKILL_BASE, hovered, ready && build_command());
    command_button(r, END_TURN, "手番を終了", action::PASS, hovered, ready && s.find("end"), true);
    r.text("右クリックで選択解除", 977, 548, 18, MUTED);

    r.text(player_name(s.hand_side, ctf) + "の手札", 42, 593, 21, side_color(s.hand_side));
    for (size_t i = 0; i < s.hand.size(); ++i) {
        const auto id = action::HAND_BASE + unsigned(i);
        draw_card(r, hand_rect(i), s.hand[i], ready ? id : 0, _selected_card == i || hovered == id,
            ready && s.find("play", int(i)));
    }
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
        r.text(reward ? "デッキへ加えるカードを1枚選んでください" :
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
            for (size_t i = 0; i < std::min(size_t{3}, s.choices.size()); ++i) {
                const auto id = CHOICE_BASE + unsigned(i);
                const auto& card = s.choices[i];
                auto face = choice_rect(i);
                face.height -= 26;
                const bool playable = ready && s.find(reward ? "reward" : "buy", int(i));
                draw_card(r, face, card, playable ? id : 0, hovered == id, playable);
                const auto detail = card_detail(card).second;
                if (!detail.empty()) r.text(detail, face.x + face.width / 2, face.y + face.height + 7, 18, MUTED, 0, true);
            }
        }
        if (!reward) command_button(r, REMOVE, _remove_card ? "購入に戻る" : "カードを除外", REMOVE_CARD,
            hovered, ready && (_remove_card || s.find("remove", 0)));
        command_button(r, SKIP, reward ? "報酬を見送る" : "商人を出る", SKIP_EVENT, hovered,
            ready && s.find(reward ? "skip" : "leave"));
        return;
    }
    const std::string result = s.phase == Phase::WON ? "ストーリークリア" :
        s.phase == Phase::LOST ? "攻略失敗" :
        s.winner == 2 ? "引き分け" : player_name(unsigned(s.winner), true) + "の勝利";
    r.text(result, 640, 261, 48, GOLD, 0, true);
    r.button(CONTINUE, "もう一度遊ぶ", action::RESET, hovered, true);
}

void MainGameScene::draw(Renderer& r, unsigned hovered) {
    const auto& s = state();
    r.fill({0, 0, CANVAS_WIDTH, CANVAS_HEIGHT}, {.016f, .029f, .037f, 1});
    r.fill({0, 0, CANVAS_WIDTH, 72}, PANEL);
    r.fill({0, 71, CANVAS_WIDTH, 1}, EDGE);
    r.text("frontage", 31, 8, 51, GOLD, 0, false, true);
    r.text(_mode == SceneID::CTF ? "ローカルCTF" : "ストーリー", 260, 22, 26, MUTED);
    if (s.stage) r.text("第 " + std::to_string(s.stage) + " 戦", 532, 24, 24, GOLD);
    r.button({1082, 17, 166, 38}, "タイトルへ", action::BACK, hovered);
    if (status() == Stage::STARTING || status() == Stage::OFFLINE || _ending_ctf_turn) {
        r.text(_ending_ctf_turn ? "手番を切り替えています…" : "ゲームを準備しています…",
            640, 324, 30, MUTED, 0, true);
    } else if (status() == Stage::ERROR_) {
        r.text("本編データを読み込めませんでした", 640, 251, 31, RED, 0, true);
        r.text(error(), 640, 312, 17, MUTED, 0, true);
        r.button(CONTINUE, "再試行", action::RESET, hovered, true);
    } else if (_handoff || s.phase != Phase::BATTLE) {
        draw_event(r, hovered);
    } else draw_battle(r, hovered);
    if (!s.action_error.empty() && status() == Stage::READY)
        r.text(s.action_error, 640, 772, 17, RED, 0, true);
}

SceneID MainGameScene::activate(unsigned id) {
    if (id == action::BACK) return SceneID::LOBBY;
    if (id == action::RESET && status() != Stage::BUSY) { start(_mode); return _mode; }
    if (status() != Stage::READY) return _mode;
    if (_handoff) {
        if (id == HANDOFF) _handoff = false;
        return _mode;
    }

    const auto& s = state();
    switch (s.phase) {
    case Phase::BATTLE:
        if (id == action::PASS) submit(s.find("end"));
        else if (id == action::SKILL_BASE) submit(build_command());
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
        } else if (id >= CHOICE_BASE && id - CHOICE_BASE < s.choices.size()) {
            submit(s.find(reward ? "reward" : "buy", int(id - CHOICE_BASE)));
        }
        break;
    }
    default: break;
    }
    return _mode;
}
}
