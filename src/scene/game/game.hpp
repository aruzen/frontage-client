//
// Created by morimoto_hibiki on 2025/12/19.
//

#ifndef FRONTAGE_CLIENT_GAME_HPP
#define FRONTAGE_CLIENT_GAME_HPP

#include <AHO/aho.hpp>
#include "../scene.hpp"
#include "../../resource/image.hpp"
#include "../../resource/mvp.hpp"

#include "../../obj/tile.hpp"

class GameScene : public Scene {
public:
    static constexpr uint32_t board_size = 7;
private:
    struct Data {
        aho::StandardEngine engine;
        GlobalContext *gctx;
        VPMatrix vpmat;

        vsl::PipelineLayout tile_texture_layout;
        vsl::GraphicsPipeline tile_texture;
        vsl::PipelineLayout piece_texture_layout;
        vsl::GraphicsPipeline piece_texture;
        vsl::PipelineLayout card_texture_layout;
        vsl::GraphicsPipeline card_texture;

        vsl::IDPickingRenderPass picking_render_pass;
        vsl::FrameBuffer picking_frame_buffer;
    };
    std::optional<Data> data;
public:
    void load(aho::StandardEngine e, GlobalContext &gctx) override;

    void unload() override;

    SceneID transfer() override;
};

#endif //FRONTAGE_CLIENT_GAME_HPP
