#pragma once
#include "../scene.hpp"

namespace frontage {
class LobbyScene : public Scene {
public:
    static constexpr Rect STORY_BUTTON{122, 348, 448, 56};
    static constexpr Rect CTF_BUTTON{122, 418, 448, 50};
    static constexpr Rect START_BUTTON{122, 482, 448, 50};
    static constexpr Rect SANDBOX_BUTTON{122, 546, 448, 50};
    void draw(Renderer& renderer, unsigned hovered) override;
    SceneID activate(unsigned id) override;
};
}
