#pragma once
#include "../scene.hpp"

namespace frontage {
class LobbyScene : public Scene {
public:
    static constexpr Rect START_BUTTON{122, 442, 448, 60};
    static constexpr Rect SANDBOX_BUTTON{122, 520, 448, 48};
    void draw(Renderer& renderer, unsigned hovered) override;
    SceneID activate(unsigned id) override;
};
}
