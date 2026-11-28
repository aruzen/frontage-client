#pragma once
#include "../scene.hpp"
#include "../../backend/session.hpp"

namespace frontage {
class PveScene : public Scene {
public:
    static constexpr Rect END_BUTTON{954, 510, 270, 48};
    static constexpr Rect STEP_BUTTON{954, 576, 270, 40};
    static constexpr Rect AUTO_BUTTON{954, 632, 270, 40};
    static constexpr Rect USE_BUTTON{954, 408, 270, 40};
    static constexpr Rect CATALOGUE_BUTTON{884, 18, 178, 38};
    static constexpr Rect CATALOGUE_PREVIOUS_BUTTON{380, 681, 160, 40};
    static constexpr Rect CATALOGUE_NEXT_BUTTON{740, 681, 160, 40};
    static constexpr Rect CATALOGUE_CLOSE_BUTTON{1054, 108, 160, 38};
    static constexpr size_t CATALOGUE_PAGE_SIZE = 8;
    static constexpr Rect hand_rect(size_t index) { return {60 + float(index) * 101, 584, 90, 120}; }
    static constexpr Rect skill_rect(size_t index) { return {711, 199 + float(index) * 56, 166, 44}; }
    explicit PveScene(std::int64_t seed = 1) : _session(seed) {}
    void start();
    void stop();
    void poll();
    bool close_catalogue();
    void draw(Renderer& renderer, unsigned hovered) override;
    SceneID activate(unsigned id) override;
    bool command(const std::string& command) { clear_selection(); return _session.command(command); }
    const backend::GameState& state() const { return _session.state(); }
    std::pair<float, float> cell_center(unsigned cell) const;
private:
    backend::Session _session;
    std::optional<size_t> _card;
    std::optional<unsigned> _unit;
    std::optional<std::string> _skill;
    std::vector<unsigned> _targets;
    std::vector<std::string> _battle_log;
    std::uint64_t _revision = 0;
    bool _catalogue_open = false;
    size_t _catalogue_page = 0;
    void clear_selection();
    void draw_catalogue(Renderer& renderer, unsigned hovered);
    std::vector<const backend::LegalCommand*> candidates() const;
    void click_cell(unsigned cell);
};
}
