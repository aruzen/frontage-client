#pragma once
#include "../scene.hpp"

namespace frontage {
class LobbyScene : public Scene {
public:
    static constexpr Rect STORY_BUTTON{122, 311, 448, 50};
    static constexpr Rect CTF_BUTTON{122, 404, 140, 44};
    static constexpr Rect DUEL_BUTTON{276, 404, 140, 44};
    static constexpr Rect SIEGE_BUTTON{430, 404, 140, 44};
    static constexpr Rect AI_CTF_BUTTON{276, 458, 140, 40};
    static constexpr Rect AI_DUEL_BUTTON{430, 458, 140, 40};
    static constexpr Rect ONLINE_BUTTON{122, 510, 448, 40};
    static constexpr Rect START_BUTTON{122, 560, 448, 40};
    static constexpr Rect SANDBOX_BUTTON{122, 610, 448, 40};
    static constexpr Rect REPLAY_BUTTON{122, 660, 448, 40};
    static constexpr Rect EXIT_BUTTON{122, 708, 448, 34};
    void draw(Renderer& renderer, unsigned hovered) override;
    SceneID activate(unsigned id) override;
};
}
