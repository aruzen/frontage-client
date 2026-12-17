//
// Created by morimoto_hibiki on 2025/12/19.
//

#include <AHO/aho.hpp>

#include "game.hpp"
#include "../../utils/pipeline_helper.hpp"
#include "../../drawer/texture.hpp"
#include "../../utils/operators.hpp"
#include "../../resource/standard_buffers.hpp"
#include "../../define.hpp"
#include "../../obj/tile.hpp"
#include "../../obj/piece.hpp"
#include "../../obj/card.hpp"

#include <tuple>
#include <span>

void GameScene::load(aho::StandardEngine e, GlobalContext &gctx) {
    using namespace vsl;
    using namespace aho;

    auto &device = e._data->logical_device;
    auto &command_manager = e._data->command_manager;
    auto &swapchain = e.boot_window->_data2->swapchain;

    IDPickingRenderPass picking_render_pass{swapchain};
    auto pick_base =  gctx.base_layout.copy().add(pipeline_layout::IDPicking());

    auto convert_per_instance = [](auto &generated) {
        if (generated.vertex_input->definitions.size() < 3) {
            loggingln("error: tile_texture vertex input");
            return;
        }
        loggingln(generated.vertex_input->definitions.size());
        std::vector<pipeline_layout::VertexInputShapeDefinition>& defs = generated.vertex_input->definitions;
        generated.vertex_input->definitions = std::vector<pipeline_layout::VertexInputShapeDefinition>{
                // 原因不明だがでspirv-reflectの配列の順番が入れ替わる、詰め直す方法を見直したいがAPIが見当たらない
#ifdef _MSC_VER
                defs[2], defs[0], defs[1]
#elifdef __APPLE_CC__
                defs[1], defs[2], defs[0]
#endif
        };
        defs = generated.vertex_input->definitions;
        defs[1].updateTiming = pipeline_layout::VertexInputShapeDefinition::UpdateTiming::NextInstance;
        defs[2].updateTiming = pipeline_layout::VertexInputShapeDefinition::UpdateTiming::NextInstance;
    };

    auto [tile_texture_layout, tile_texture] = ::utils::build_reflected_pipeline(
            device, RenderPassAccessor{picking_render_pass._data}/*FIXME 禁じ手*/, pick_base,
            PATH_NORMALIZE("shaders/specialize/tile_texture.vert.spv"),
            PATH_NORMALIZE("shaders/specialize/tile_texture.frag.spv"),
            convert_per_instance
    );

    auto [piece_texture_layout, piece_texture] = ::utils::build_reflected_pipeline(
            device, RenderPassAccessor{picking_render_pass._data}/*FIXME 禁じ手*/, pick_base,
            PATH_NORMALIZE("shaders/specialize/piece_texture.vert.spv"),
            PATH_NORMALIZE("shaders/specialize/piece_texture.frag.spv"),
            convert_per_instance
    );

    auto [card_texture_layout, card_texture] = ::utils::build_reflected_pipeline(
            device, RenderPassAccessor{picking_render_pass._data}/*FIXME 禁じ手*/, pick_base,
            PATH_NORMALIZE("shaders/specialize/card_texture.vert.spv"),
            PATH_NORMALIZE("shaders/specialize/card_texture.frag.spv"),
            convert_per_instance
    );

    data.emplace(Data{
            .engine = e,
            .gctx = &gctx,
            .vpmat = VPMatrix(VPMatrix::Data{}),
            .tile_texture_layout = tile_texture_layout,
            .tile_texture = tile_texture,
            .piece_texture_layout = piece_texture_layout,
            .piece_texture = piece_texture,
            .card_texture_layout = card_texture_layout,
            .card_texture = card_texture,
            .picking_render_pass = picking_render_pass,
            .picking_frame_buffer = {swapchain, picking_render_pass}
    });
}

void GameScene::unload() {
    data.reset();
}

SceneID GameScene::transfer() {
    using namespace aho;
    using namespace vsl;
    using namespace aho::literals;

    auto &[vulkan_instance, physical_device, device, command_manager, graphic_resource_manager, synchro_manager]
            = *data->engine._data;
    auto &main_window = data->engine.boot_window.value();
    auto &[surface, swapchain, render_pass,
            frame_buffer, image_available, render_finish, in_flight]
            = *data->engine.boot_window.value()._data2;

    std::vector<std::string> tile_names = {
            "maptile_sabaku",
            "maptile_sogen_hana",
    };

    std::vector<std::string> piece_names = {
            "少年グルーシャ",
            "爛漫に咲く花・姫百子",
            "生まれたばかりの灯・ベビードレイク",
            "旗将炎猿・ドモルドス",
    };

    auto make_title_path = std::views::transform([](const auto &n) {
        return PATH_NORMALIZE("resource/image/tile/") + n + ".png";
    }) | std::ranges::to<std::vector>();

    auto make_piece_path = std::views::transform([](const auto &n) {
        return PATH_NORMALIZE("resource/image/piece/") + n + ".png";
    }) | std::ranges::to<std::vector>();

    TileManager tile_manager(data->engine, data->tile_texture_layout, data->tile_texture, board_size,
                             tile_names | make_title_path);
    PieceManager piece_manager(data->engine, data->piece_texture_layout, data->piece_texture, board_size,
                               piece_names | make_piece_path);

    CardManager card_manager(data->engine, data->piece_texture_layout, data->piece_texture, board_size,
                             {{Card::Type::Piece, PATH_NORMALIZE("resource/image/piece/少年グルーシャ.png")},
                              {Card::Type::Piece, PATH_NORMALIZE("resource/image/piece/爛漫に咲く花・姫百子.png")}});

    piece_manager.add_piece(45, 0);
    card_manager.add_card(44, 0);

    d2::VectorI size = main_window.frame_size();
    d2::VectorI center = size / 2;
    d2::VectorD window_per_frame_buffer, frame_buffer_per_ndc;
    {
        auto window = main_window.window_size().cast<double>();
        window_per_frame_buffer = d2::VectorD{
            size.value.x.value / window.value.x.value,
            size.value.y.value / window.value.y.value
        };
        frame_buffer_per_ndc = d2::VectorD{
            1.0 / window.value.x.value,
            1.0 / window.value.y.value
        };
    };
    data->vpmat.set(VPMatrix::Data{
            .view = matrix::make_view(d3::PointF(0.0f, 2.0f, 2.0f),
                                      d3::PointF(0.0f, 0.0f, 0.0f),
                                      d3::VectorF(0.0f, 0.0f, 1.0f)),
            .proj = matrix::make_perspective(45.0_deg,
                                             data->gctx->viewport.width / (float) data->gctx->viewport.height,
                                             0.1f, 10.0f),
    });

    main_window.add_plugin<window::WindowResizeHookPlugin>([&](aho::window::Window *w) {
        size = w->frame_size();
        center = size / 2;
        data->vpmat.set_proj(
              matrix::make_perspective(45.0_deg, size.value.x.value / (float) size.value.y.value, 0.1f, 10.0f));
        data->picking_render_pass.recreate_buffer(size.value.x.value, size.value.y.value);
        data->picking_frame_buffer = FrameBuffer(w->_data2->swapchain, data->picking_render_pass);
    });


    InputManager input_manager(main_window);
    auto mouse = input_manager.get<input::Mouse>();
    auto [move_front,
        move_back,
        move_left,
        move_right,
        move_up,
        move_down,
        mode_key,
        restart_key] = input_manager.get<input::Keys>(
            input::KeyCode::W,
            input::KeyCode::S,
            input::KeyCode::A,
            input::KeyCode::D,
            input::KeyCode::R,
            input::KeyCode::F,
            input::KeyCode::I,
            input::KeyCode::Enter)->keys;

    d3::PointF position(0.0, -0.3, -0.9), before_position(0.0, 0.0, 0.0);
    size_t frame = 0;
    size_t clicked = 0, overed = 0;
    while (aho::Window::Update() && main_window && input_manager) {
        using namespace product::hadamard;
        float delta = 0;
        std::optional<std::uint32_t> id;
        bool update_instance = false, update_view = false;

        auto cursor_pos = (_Vector(mouse->cursor()->state().value) * window_per_frame_buffer).cast<uint32_t>();
        {
            static auto prev = std::chrono::steady_clock::now();
            auto current = std::chrono::steady_clock::now();
            delta = std::chrono::duration<float>(current - prev).count();
            prev = current;
        }

        if (in(Vector(0, 0), main_window.frame_size(), cursor_pos.cast<int>())) {
            id = data->picking_render_pass.read(command_manager, in_flight, cursor_pos.value.x.value, cursor_pos.value.y.value);
        }

        // =============================================================

        if (id && 0 < *id && *id <= board_size*board_size) {
            if (mouse->leftClick()->up() && clicked != *id) {
                if (clicked != 0) {
                    tile_manager.tiles[clicked - 1].set_draw_state(Tile::DrawState::None);
                    tile_manager.tiles[clicked - 1].set_draw_state(Tile::DrawState::None);
                }
                if (*id != 0)
                    tile_manager.tiles[*id - 1].set_draw_state(Tile::DrawState::Slected);
                clicked = *id;
            } else if (overed != *id) {
                if (overed != 0 && tile_manager.tiles[overed - 1].get_draw_state() == Tile::DrawState::MouseOver)
                    tile_manager.tiles[overed - 1].set_draw_state(Tile::DrawState::None);
                if (*id != 0 && tile_manager.tiles[*id - 1].get_draw_state() == Tile::DrawState::None)
                    tile_manager.tiles[*id - 1].set_draw_state(Tile::DrawState::MouseOver);
                overed = *id;
            }
        }

        if (mouse->leftClick()->pressed())
            position.value = position.value + (_Vector(mouse->cursor()->delta().value) * frame_buffer_per_ndc * 2.2).cast<float>().value;
        if (move_front->pressed())
            position.value -= 1.0_f_y * Y(delta);
        if (move_back->pressed())
            position.value += 1.0_f_y * Y(delta);
        if (move_left->pressed())
            position.value -= 1.0_f_x * X(delta);
        if (move_right->pressed())
            position.value += 1.0_f_x * X(delta);
        if (move_up->pressed())
            position.value -= 0.5_f_z * Z(delta);
        if (move_down->pressed())
            position.value += 0.5_f_z * Z(delta);
        if (0.1 < std::abs(mouse->wheel()->state().value.y.value))
            position.value -= Z(mouse->wheel()->state().value.y.value * 0.1);
        if (not equales(before_position, position)) {
            // この X, Y, Zオブジェクトは設計見直す必要がありそう
            auto z = abs(position.value.z.value);
            if (position.value.z != before_position.value.z) {
                auto zdiff = (before_position.value.z - position.value.z).value;
                position.value.x.value *= 1 + zdiff;
                position.value.y.value *= 1 + zdiff;
            }
            if (position.value.z < -1.5_f_z)
                position.value.z = -1.5_f_z;
            if (0.0_f_z < position.value.z)
                position.value.z = 0;
            if (z / 2 < std::abs(position.value.x.value))
                position.value.x.value = position.value.x.value < 0 ? -z / 2 : z / 2;
            if (position.value.y.value < -2*z)
                position.value.y.value = -2*z;
            if (-0.5*z < position.value.y.value)
                position.value.y.value = -0.5 * z;
            std::cout << delta << " " << position.value << std::endl;
            data->vpmat.set_view(matrix::make_view(d3::PointF(0.0f, 2.0f, 2.0f) + _Vector(position.value),
                                                   position,
                                                   d3::VectorF(0.0f, 0.0f, 1.0f)));
            before_position = position;
        }

        tile_manager.update();
        piece_manager.update();
        card_manager.update();

        // =============================================================

        {
            DrawPhase phase(data->engine, [&](auto &s) {
                s << command::IDPickingRenderPassBegin(data->picking_render_pass, data->picking_frame_buffer);
            });
            phase << data->gctx->viewport << data->gctx->scissor;
            phase << pack(tile_manager, data->vpmat);
            phase << pack(piece_manager, data->vpmat);
            phase << pack(card_manager, data->vpmat);
        }
        frame++;
    }
    return SceneID::Stop;
}
