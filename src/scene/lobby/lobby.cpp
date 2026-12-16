#include "lobby.hpp"
#include "../../global.hpp"
#include "../../resource/artwork.hpp"

namespace frontage {
void LobbyScene::draw(Renderer& r, unsigned hovered) {
    r.sprite(r.image(artwork_or("title", "image/title_back.png")), {0, 0, CANVAS_WIDTH, CANVAS_HEIGHT}, {.65f, .65f, .65f, 1});
    r.fill({0, 0, CANVAS_WIDTH, CANVAS_HEIGHT}, {.012f, .021f, .028f, .24f});
    r.fill({80, 88, 536, 662}, {.014f, .027f, .034f, .93f});
    r.outline({80, 88, 536, 662}, {.37f, .30f, .18f, 1});
    r.fill({122, 132, 48, 3}, {.88f, .62f, .25f, 1});
    r.text("A TACTICAL FANTASY BOARD", 182, 126, 20, {.70f, .63f, .46f, 1}, 0, false, true);
    r.text("frontage", 115, 164, 132, {1, .87f, .58f, 1}, 0, false, true);
    r.button(STORY_BUTTON, "ストーリー", action::STORY, hovered, true);
    r.text("ローカル対戦", 122, 374, 20, {.70f, .63f, .46f, 1});
    r.button(CTF_BUTTON, "CTF", action::CTF, hovered);
    r.button(DUEL_BUTTON, "決闘", action::DUEL, hovered);
    r.button(SIEGE_BUTTON, "攻城戦", action::SIEGE, hovered);
    r.button(ONLINE_BUTTON, "オンライン対戦", action::ONLINE, hovered);
    r.button(START_BUTTON, "サンプルゲーム", action::START, hovered);
    r.button(SANDBOX_BUTTON, "配置プレビュー", action::SANDBOX, hovered);
    r.button(REPLAY_BUTTON, "リプレイを開く", action::REPLAY, hovered);
    r.button({122, 702, 448, 34}, "終了する", action::EXIT, hovered);
    r.text("FRONTAGE", 1240, 752, 20, {.83f, .76f, .59f, 1}, 0, true, true);
}
SceneID LobbyScene::activate(unsigned id) {
    if (id == action::STORY) return SceneID::STORY;
    if (id == action::CTF) return SceneID::CTF;
    if (id == action::DUEL) return SceneID::DUEL;
    if (id == action::SIEGE) return SceneID::SIEGE;
    if (id == action::ONLINE) return SceneID::ONLINE;
    if (id == action::START) return SceneID::PVE;
    if (id == action::SANDBOX) return SceneID::LOCAL_GAME;
    if (id == action::REPLAY) return SceneID::REPLAY;
    if (id == action::EXIT) return SceneID::STOP;
    return SceneID::LOBBY;
}
}
