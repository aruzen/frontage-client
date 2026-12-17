//
// Created by morimoto_hibiki on 2025/12/11.
//

#include "piece.hpp"
#include "../resource/standard_buffers.hpp"

void Piece::set_id(std::uint32_t id) {
    this->id = id;
}

std::uint32_t Piece::get_id() const {
    return id;
}

bool Piece::get_info_update_flag() const {
    return info_update_flag;
}

void Piece::set_info_update_flag(bool flag) {
    info_update_flag = flag;
}

bool Piece::get_model_update_flag() const {
    return model_update_flag;
}

void Piece::set_model_update_flag(bool flag) {
    model_update_flag = flag;
}

std::uint32_t Piece::get_texture_index() const {
    return texture_index;
}

void Piece::set_texture_index(std::uint32_t index) {
    texture_index = index;
    info_update_flag = true;
}

Piece::DrawState Piece::get_draw_state() const {
    return draw_state;
}

void Piece::set_draw_state(DrawState state) {
    draw_state = state;
    info_update_flag = true;
}

aho::Mat4x4F &Piece::get_model() {
    return model;
}

void Piece::set_model(const aho::Mat4x4F &m) {
    model = m;
    model_update_flag = true;
}

std::uint32_t Piece::compile_state() {
    return ((std::uint32_t) draw_state << 28) + (texture_index << 20) + id;
}

Piece::Piece(std::uint32_t id, std::uint32_t texture_index, aho::Mat4x4F model) : id(id), texture_index(texture_index),
                                                                                  model(model),
                                                                                  info_update_flag(true),
                                                                                  model_update_flag(true) {}

PieceManager::PieceManager(aho::StandardEngine &e, vsl::PipelineLayout layout,
                           vsl::GraphicsPipeline pipeline, size_t board_size, std::vector<std::string> files)
        : e(e),
          board_size(board_size),
          images("pieces", files),
          texture_layout(layout),
          texture(pipeline),
          state_buffer(e._data->logical_device, sizeof(std::uint32_t) * board_size * board_size),
          model_buffer(e._data->logical_device, sizeof(aho::Mat4x4F) * board_size * board_size),
          vertex_buffer(e._data->logical_device, sizeof(aho::d3::PointF) * 4) {
    using namespace aho;
    using namespace aho::literals;

    X x(1.0f / (board_size + 1));
    Z z(1.0f / (board_size + 1));
    std::array<d3::PointF, 4> vertices = {
            d3::PointF{-x + 0.0_f_y + z},
            {-x + 0.0_f_y - z},
            {x + 0.0_f_y - z},
            {x + 0.0_f_y + z},
    };
    {
        vsl::StagingBuffer<> staging_buffer(e._data->logical_device, vertices.data(), vertices.size());
        vertex_buffer.copyByBuffer(e._data->command_manager, &staging_buffer);
    }
}

void PieceManager::update() {
    using namespace vsl;
    std::optional<BufferAccessor::LocalBufferHolder> state_holder = std::nullopt;
    std::optional<BufferAccessor::LocalBufferHolder> model_holder = std::nullopt;
    for (size_t i = 0; i < pieces.size(); i++) {
        if (pieces[i].get_info_update_flag()) {
            if (not state_holder.has_value())
                state_holder.emplace(state_buffer.data());
            auto src = pieces[i].compile_state();
            memcpy(((decltype(src) *) state_holder->data) + i, &src, sizeof(src));
            pieces[i].set_info_update_flag(false);
        }
        if (pieces[i].get_model_update_flag()) {
            if (not model_holder.has_value())
                model_holder.emplace(model_buffer.data());
            memcpy(((aho::Mat4x4F *) model_holder->data) + i, &pieces[i].get_model(), sizeof(aho::Mat4x4F));
            pieces[i].set_model_update_flag(false);
        }
    }
    if (state_holder)
        state_holder.reset();
    if (model_holder)
        model_holder.reset();
}

void PieceManager::add_piece(std::uint32_t id, std::uint32_t texture_index) {
    using namespace aho::matrix;
    pieces.emplace_back(id, texture_index,
                        make_move(aho::d3::VectorF(
                                (((id - 1) % board_size) - ((float) board_size - 1) / 2) * 2.0f / (board_size + 1),
                                (((id - 1) / board_size) - ((float) board_size - 1) / 2) * 2.0f / (board_size + 1),
                                0)));
    id_table[id] = static_cast<std::uint32_t>(pieces.size() - 1);
}

Piece* PieceManager::get_piece(std::uint32_t id) {
    auto it = id_table.find(id);
    if (it == id_table.end())
        return nullptr;
    return &pieces[it->second];
}

const Piece* PieceManager::get_piece(std::uint32_t id) const {
    auto it = id_table.find(id);
    if (it == id_table.end())
        return nullptr;
    return &pieces[it->second];
}

void draw(PieceManager &pm, VPMatrix &vpmat, aho::DrawPhase *phase) {
    using namespace vsl;
    if (pm.pieces.empty())
        return;

    auto &p = *phase;
    p << pm.texture
      << vpmat
      << vsl::command::BindGraphicResource(pm.images.resource,
                                           graphic_resource::BindingDestination::Graphics,
                                           pm.texture,
                                           1)
      << command::BindVertexBuffer(pm.vertex_buffer, pm.state_buffer, pm.model_buffer)
      << command::BindIndexBuffer(bufs::rect_indexes())
      << command::DrawInstance(6, pm.pieces.size());
}
