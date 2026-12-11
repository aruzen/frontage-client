#pragma once
#include "../scene.hpp"
#include "../../backend/main_game.hpp"

namespace frontage {
class MainGameScene : public Scene {
public:
    explicit MainGameScene(std::int64_t seed) : _seed(seed) {}
    void start(SceneID mode);
    void stop();
    void poll();
    void cancel_selection();
    void draw(Renderer& renderer, unsigned hovered) override;
    SceneID activate(unsigned id) override;
    const backend::MainState& state() const { return _session.state(); }
    backend::Stage status() const { return _session.status(); }
    const std::string& error() const { return _session.error(); }
    bool awaiting_handoff() const { return _handoff; }

    Rect cell_rect(unsigned cell) const;
    static constexpr Rect END_TURN{977, 485, 252, 50};
    static constexpr Rect BUILD{977, 419, 252, 50};
    static constexpr Rect CONTINUE{510, 398, 260, 54};
    static constexpr Rect LEFT_CHOICE{256, 304, 350, 64};
    static constexpr Rect RIGHT_CHOICE{674, 304, 350, 64};
    static constexpr Rect SKIP{826, 601, 244, 48};
    static constexpr Rect REMOVE{217, 601, 250, 48};
    static constexpr Rect NEXT_PAGE{858, 535, 210, 44};
    static constexpr size_t PAGE_SIZE = 8;
    static constexpr Rect hand_rect(size_t i) { return {40 + float(i) * 151, 624, 142, 143}; }
    static constexpr Rect choice_rect(size_t i) { return {217 + float(i) * 294, 302, 258, 245}; }
    static constexpr Rect deck_rect(size_t i) {
        return {219 + float(i % 4) * 218, 313 + float(i / 4) * 95, 205, 81};
    }
private:
    backend::MainSession _session;
    std::int64_t _seed;
    SceneID _mode = SceneID::STORY;
    std::optional<unsigned> _selected_cell;
    std::optional<size_t> _selected_card;
    std::vector<unsigned> _targets;
    bool _handoff = false, _remove_card = false;
    bool _ending_ctf_turn = false;
    size_t _page = 0;

    void draw_battle(Renderer& renderer, unsigned hovered);
    void draw_event(Renderer& renderer, unsigned hovered);
    void click_cell(unsigned cell);
    std::vector<const backend::MainCommand*> candidates() const;
    const backend::MainCommand* build_command() const;
    void submit(const backend::MainCommand* command);
};
}
