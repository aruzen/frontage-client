#pragma once
#include "../scene.hpp"

namespace frontage {
class LobbyScene : public Scene {
public:
    static constexpr Rect STORY_BUTTON{122, 311, 448, 50};
    static constexpr Rect CTF_BUTTON{122, 404, 140, 44};
    static constexpr Rect DUEL_BUTTON{276, 404, 140, 44};
    static constexpr Rect SIEGE_BUTTON{430, 404, 140, 44};
    static constexpr Rect ONLINE_BUTTON{122, 462, 448, 46};
    static constexpr Rect START_BUTTON{122, 522, 448, 46};
    static constexpr Rect SANDBOX_BUTTON{122, 582, 448, 46};
    static constexpr Rect REPLAY_BUTTON{122, 642, 448, 46};
    void draw(Renderer& renderer, unsigned hovered) override;
    SceneID activate(unsigned id) override;
};
}
