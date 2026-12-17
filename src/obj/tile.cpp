//
// Created by morimoto_hibiki on 2025/12/15.
//

#include "tile.hpp"
#include "../resource/standard_buffers.hpp"

std::uint32_t Tile::get_id() const {
    return id;
}

bool Tile::get_info_update_flag() const {
    return info_update_flag;
}

void Tile::set_info_update_flag(bool flag) {
    info_update_flag = flag;
}

bool Tile::get_model_update_flag() const {
    return model_update_flag;
}

void Tile::set_model_update_flag(bool flag) {
    model_update_flag = flag;
}

std::uint32_t Tile::get_texture_index() const {
    return texture_index;
}

void Tile::set_texture_index(std::uint32_t index) {
    texture_index = index;
    info_update_flag = true;
}

Tile::DrawState Tile::get_draw_state() const {
    return draw_state;
}

void Tile::set_draw_state(DrawState state) {
    draw_state = state;
    info_update_flag = true;
}

aho::Mat4x4F &Tile::get_model() {
    return model;
}

void Tile::set_model(const aho::Mat4x4F &m) {
    model = m;
    model_update_flag = true;
}

std::uint32_t Tile::compile_state() {
    return ((std::uint32_t) draw_state << 28) + (texture_index << 20) + id;
}

Tile::Tile(std::uint32_t id) : id(id) {}

TileManager::TileManager(aho::StandardEngine &e, vsl::PipelineLayout layout,
                         vsl::GraphicsPipeline pipeline, size_t board_size, std::vector<std::string> files)
        : e(e),
          images("tiles", files),
          texture_layout(layout),
          texture(pipeline),
          state_buffer(e._data->logical_device, sizeof(std::uint32_t) * board_size * board_size) {
    using namespace aho;
    X x(1.0f / (board_size + 1));
    Y y(1.0f / (board_size + 1));
    std::array<d2::PointF, 4> vertices = {
            d2::PointF{-x - y},
            {-x + y},
            {x + y},
            {x - y},
    };
    for (size_t i = 0; i < board_size; i++) {
        for (size_t j = 0; j < board_size; j++) {
            Tile tile(i * board_size + j + 1);
            tile.set_texture_index(i < board_size / 2 ? 0 :
                                   board_size / 2 < i ? 1 :
                                   j % 2 == 0 ? 0 : 1);
            tile.set_model(matrix::make_move(d3::VectorF(
                    (j - ((float) board_size - 1) / 2) * 2.0f / (board_size + 1),
                    (i - ((float) board_size - 1) / 2) * 2.0f / (board_size + 1),
                    0)));
            tiles.push_back(tile);
        }
    }
    std::vector<std::uint32_t> states;
    std::vector<Mat4x4F> models;
    states.reserve(board_size * board_size);
    models.reserve(board_size * board_size);
    for (auto &tile: tiles) {
        states.push_back(tile.compile_state());
        models.push_back(tile.get_model());
        tile.set_info_update_flag(false);
        tile.set_model_update_flag(false);
    }
    state_buffer.copy(states.data(), states.size());
    vertex_buffer.emplace(e._data->logical_device, e._data->command_manager, vertices.data(), vertices.size());
    model_buffer.emplace(e._data->logical_device, e._data->command_manager, models.data(), models.size());
}

void TileManager::update() {
    using namespace vsl;
    std::optional<BufferAccessor::LocalBufferHolder> holder = std::nullopt;
    for (size_t i = 0; i < tiles.size(); i++)
        if (tiles[i].get_info_update_flag()) {
            if (not holder.has_value())
                holder.emplace(state_buffer.data());
            auto src = tiles[i].compile_state();
            memcpy(((decltype(src) *) holder->data) + i, &src, sizeof(src));
            tiles[i].set_info_update_flag(false);
        }
    if (holder)
        holder.reset();
}

void draw(TileManager &tm, VPMatrix &vpmat, aho::DrawPhase *phase) {
    using namespace vsl;

    auto &p = *phase;
    p << tm.texture
      << vpmat
      << vsl::command::BindGraphicResource(tm.images.resource,
                                           graphic_resource::BindingDestination::Graphics,
                                           tm.texture,
                                           1)
      << command::BindVertexBuffer(*tm.vertex_buffer, tm.state_buffer, *tm.model_buffer)
      << command::BindIndexBuffer(bufs::rect_indexes())
      << command::DrawInstance(6, tm.tiles.size());
}