#pragma once
#include "../scene.hpp"
#include "../../backend/online.hpp"
#include <chrono>

namespace frontage {
class MainGameScene : public Scene {
public:
    explicit MainGameScene(std::int64_t seed) : _seed(seed) {}
    void start(SceneID mode);
    void start_online(const backend::OnlineOptions& options);
    bool open_replay(const std::filesystem::path& path = {});
    void stop();
    void poll();
    void cancel_selection();
    void draw(Renderer& renderer, unsigned hovered) override;
    SceneID activate(unsigned id) override;
    const backend::MainState& state() const;
    backend::Stage status() const;
    const std::string& error() const;
    bool awaiting_handoff() const { return _handoff; }
    bool can_save_replay() const { return !_handoff && _session.can_save_replay(); }
    void save_replay(const std::filesystem::path& path) const { _session.save_replay(path); }

    std::pair<float, float> cell_center(unsigned cell) const;
    static constexpr Rect END_TURN{977, 485, 252, 50};
    static constexpr Rect SKILL{977, 419, 252, 50};
    static constexpr Rect CONFIRM_LEADER{926, 625, 299, 53};
    static constexpr Rect RANDOM_LEADER{926, 698, 299, 40};
    static constexpr Rect CONTINUE{510, 398, 260, 54};
    static constexpr Rect LEFT_CHOICE{256, 304, 350, 64};
    static constexpr Rect RIGHT_CHOICE{674, 304, 350, 64};
    static constexpr Rect SKIP{826, 601, 244, 48};
    static constexpr Rect REMOVE{217, 601, 250, 48};
    static constexpr Rect NEXT_PAGE{858, 535, 210, 44};
    static constexpr Rect NEXT_OFFER_PAGE{909, 257, 155, 36};
    static constexpr Rect SAVE_REPLAY{870, 17, 182, 38};
    static constexpr Rect REPLAY_FIRST{670, 17, 68, 38};
    static constexpr Rect REPLAY_PREVIOUS{750, 17, 68, 38};
    static constexpr Rect REPLAY_PLAY{830, 17, 74, 38};
    static constexpr Rect REPLAY_NEXT{916, 17, 68, 38};
    static constexpr Rect REPLAY_LAST{996, 17, 68, 38};
    static constexpr size_t PAGE_SIZE = 8;
    static constexpr size_t OFFER_PAGE_SIZE = 3;
    static constexpr size_t LEADER_PAGE_SIZE = 12;
    static constexpr Rect leader_rect(size_t slot) {
        return {46 + float(slot % 4) * 212, 169 + float(slot / 4) * 172, 198, 158};
    }
    static constexpr Rect hand_rect(size_t i) { return {40 + float(i) * 151, 624, 142, 143}; }
    static constexpr Rect choice_rect(size_t i) { return {217 + float(i) * 294, 302, 258, 245}; }
    static constexpr Rect deck_rect(size_t i) {
        return {219 + float(i % 4) * 218, 313 + float(i / 4) * 95, 205, 81};
    }
private:
    backend::MainSession _session;
    backend::OnlineSession _online;
    std::int64_t _seed;
    SceneID _scene = SceneID::STORY;
    backend::Mode _mode = backend::Mode::STORY;
    std::optional<unsigned> _selected_cell;
    std::optional<size_t> _selected_card;
    std::optional<size_t> _selected_leader;
    std::vector<unsigned> _targets;
    bool _handoff = false, _remove_card = false;
    bool _ending_local_turn = false, _targeting_skill = false;
    size_t _page = 0;
    std::optional<backend::MainReplay> _replay;
    size_t _step = 0;
    std::optional<std::chrono::steady_clock::time_point> _next_replay_step;
    std::string _replay_error, _save_notice;

    bool reviewing() const { return _replay.has_value() || !_replay_error.empty(); }
    bool online() const { return _scene == SceneID::ONLINE; }
    bool computer() const { return _scene == SceneID::AI_DUEL || _scene == SceneID::AI_CTF; }
    bool versus() const { return _mode != backend::Mode::STORY; }
    // "あなた" and "AI" against the computer, otherwise the player number.
    std::string side_name(unsigned side) const;
    std::string result_text(const backend::MainState& state) const;
    void seek_replay(size_t step);
    void draw_replay_controls(Renderer& renderer, unsigned hovered);
    SceneID activate_replay(unsigned id);
    void draw_battle(Renderer& renderer, unsigned hovered);
    void draw_board(Renderer& renderer, unsigned hovered, const std::vector<const backend::MainCommand*>& allowed);
    void draw_event(Renderer& renderer, unsigned hovered);
    void draw_leader_select(Renderer& renderer, unsigned hovered);
    void click_cell(unsigned cell);
    std::vector<const backend::MainCommand*> candidates() const;
    const backend::MainPiece* selected_piece() const;
    const backend::Leader* leader_for(const backend::MainPiece& piece) const;
    std::string_view active_skill() const;
    const backend::MainCommand* skill_command() const;
    void submit(const backend::MainCommand* command);
};
}
