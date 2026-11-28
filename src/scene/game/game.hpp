#pragma once
#include "../scene.hpp"
#include "../../obj/board.hpp"

namespace frontage {
class GameScene : public Scene {
public:
    static constexpr Rect BOARD_VIEW{56, 142, 820, 554};
    static constexpr Rect RESET_BUTTON{954, 658, 270, 46};
    static constexpr Rect BACK_BUTTON{1082, 18, 166, 38};
    void draw(Renderer& renderer, unsigned hovered) override;
    SceneID activate(unsigned id) override;
    void pan(float dx, float dy);
    void zoom(float wheel);
    void reset_camera();
    std::pair<float, float> cell_center(unsigned cell) const;
    const Board& board() const { return _board; }
    void deselect() { _board.deselect(); }
private:
    Board _board;
    float _zoom = 1, _pan_x = 0, _pan_y = 0;
};
}
