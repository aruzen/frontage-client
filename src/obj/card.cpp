//
// Created by morimoto_hibiki on 2025/12/11.
//

#include "card.hpp"
#include "../resource/standard_buffers.hpp"
#include "../define.hpp"
#include "../thirdparty/stb_image_write.h"
#include <algorithm>
#include <cctype>
#include <filesystem>

void Card::set_id(std::uint32_t id) {
    this->id = id;
}

std::uint32_t Card::get_id() const {
    return id;
}

bool Card::get_info_update_flag() const {
    return info_update_flag;
}

void Card::set_info_update_flag(bool flag) {
    info_update_flag = flag;
}

bool Card::get_model_update_flag() const {
    return model_update_flag;
}

void Card::set_model_update_flag(bool flag) {
    model_update_flag = flag;
}

std::uint32_t Card::get_texture_index() const {
    return texture_index;
}

void Card::set_texture_index(std::uint32_t index) {
    texture_index = index;
    info_update_flag = true;
}

Card::DrawState Card::get_draw_state() const {
    return draw_state;
}

void Card::set_draw_state(DrawState state) {
    draw_state = state;
    info_update_flag = true;
}

aho::Mat4x4F &Card::get_model() {
    return model;
}

void Card::set_model(const aho::Mat4x4F &m) {
    model = m;
    model_update_flag = true;
}

std::uint32_t Card::compile_state() {
    return ((std::uint32_t) draw_state << 28) + (texture_index << 20) + id;
}

Card::Card(std::uint32_t id, std::uint32_t texture_index, aho::Mat4x4F model) : id(id), texture_index(texture_index),
                                                                                model(model),
                                                                                info_update_flag(true),
                                                                                model_update_flag(true) {}

CardManager::CardManager(aho::StandardEngine &e, vsl::PipelineLayout layout,
                         vsl::GraphicsPipeline pipeline, size_t board_size,
                         std::vector<std::tuple<Card::Type, std::string>> files)
        : e(e),
          board_size(board_size),
          texture_layout(layout),
          texture(pipeline),
          state_buffer(e._data->logical_device, sizeof(std::uint32_t) * board_size * board_size),
          model_buffer(e._data->logical_device, sizeof(aho::Mat4x4F) * board_size * board_size),
          vertex_buffer(e._data->logical_device, sizeof(aho::d2::PointF) * 4),
          card_frame(PATH_NORMALIZE("resource/image/card_frame.png")) {
    using namespace aho;
    using namespace aho::literals;

    {
        auto icon_dir = std::filesystem::path(PATH_NORMALIZE("resource/image/icon"));
        if (std::filesystem::exists(icon_dir) && std::filesystem::is_directory(icon_dir)) {
            for (const auto &entry: std::filesystem::directory_iterator(icon_dir)) {
                if (!entry.is_regular_file()) continue;
                auto stem = entry.path().stem().string();
                std::transform(stem.begin(), stem.end(), stem.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                std::optional<Card::Type> type = std::nullopt;
                if (stem == "piece") type = Card::Type::Piece;
                else if (stem == "charm") type = Card::Type::Charm;
                else if (stem == "structure") type = Card::Type::Structure;
                else if (stem == "magic") type = Card::Type::Magic;
                else if (stem == "skill") type = Card::Type::Skill;
                if (!type) continue;
                card_icons.insert_or_assign(*type, utils::StbiImage(entry.path().string()).resize(0.25));
            }
        }
    }

    X x(1.0f / (board_size + 1));
    Y y(1.0f / (board_size + 1));
    std::array<d2::PointF, 4> vertices = {
            d2::PointF{-x - y},
            {-x + y},
            {x + y},
            {x - y},
    };
    {
        vsl::StagingBuffer<> staging_buffer(e._data->logical_device, vertices.data(), vertices.size());
        vertex_buffer.copyByBuffer(e._data->command_manager, &staging_buffer);
    }

    std::vector<utils::StbiImage> stbi_images;
    for (const auto &path: files) {
        auto card = card_frame.copy();
        card.blit(std::move(utils::StbiImage(std::get<1>(path))));
        card.blit(std::move(card_icons[std::get<0>(path)].copy()));
        stbi_images.emplace_back(std::move(card));
    }

    images = ImageArray("cards", stbi_images[0].width, stbi_images[0].height, stbi_images[0].channel, stbi_images.size(),
                        stbi_images | std::views::transform([](const utils::StbiImage& c) { return c.data; })
                                    | std::ranges::to<std::vector>());
}

void CardManager::update() {
    using namespace vsl;
    std::optional<BufferAccessor::LocalBufferHolder> state_holder = std::nullopt;
    std::optional<BufferAccessor::LocalBufferHolder> model_holder = std::nullopt;
    for (size_t i = 0; i < cards.size(); i++) {
        if (cards[i].get_info_update_flag()) {
            if (not state_holder.has_value())
                state_holder.emplace(state_buffer.data());
            auto src = cards[i].compile_state();
            memcpy(((decltype(src) *) state_holder->data) + i, &src, sizeof(src));
        }
        if (cards[i].get_model_update_flag()) {
            if (not model_holder.has_value())
                model_holder.emplace(model_buffer.data());
            memcpy(((aho::Mat4x4F *) model_holder->data) + i, &cards[i].get_model(), sizeof(aho::Mat4x4F));
        }
    }
    if (state_holder)
        state_holder.reset();
    if (model_holder)
        model_holder.reset();
}

void CardManager::add_card(std::uint32_t id, std::uint32_t texture_index) {
    using namespace aho::matrix;
    cards.emplace_back(id, texture_index,
                       make_move(aho::d3::VectorF(1.0f * ((id - 1) % board_size) / (board_size + 1),
                                                  1.0f * ((id - 1) / board_size) / (board_size + 1),
                                                  0.0f)));
}

void draw(CardManager &cm, VPMatrix &vpmat, aho::DrawPhase *phase) {
    using namespace vsl;
    if (cm.cards.empty())
        return;

    auto &p = *phase;
    p << cm.texture
      << vpmat
      << vsl::command::BindGraphicResource(cm.images->resource,
                                           graphic_resource::BindingDestination::Graphics,
                                           cm.texture,
                                           1)
      << command::BindVertexBuffer(cm.vertex_buffer, cm.state_buffer, cm.model_buffer)
      << command::BindIndexBuffer(bufs::rect_indexes())
      << command::DrawInstance(6, cm.cards.size());
}
