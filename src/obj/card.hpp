//
// Created by morimoto_hibiki on 2025/12/11.
//

#ifndef FRONTAGE_CLIENT_CARD_HPP
#define FRONTAGE_CLIENT_CARD_HPP

#include "../resource/image.hpp"

#include "../resource/mvp.hpp"
#include "../resource/image.hpp"
#include "../utils/stbi_utils.hpp"
#include <AHO/aho.hpp>

class Card {
public:
    enum class DrawState : std::uint32_t {
        None = 0,
        MouseOver = 1,
        Slected = 2
    };

    enum class Type {
        Piece,
        Charm,
        Structure,
        Magic,
        Skill,
    };
private:
    bool info_update_flag = false;
    bool model_update_flag = false;

    std::uint32_t id = 0, texture_index = 0;
    Type type;
    DrawState draw_state = DrawState::None;

    aho::Mat4x4F model;
public:
    Card(std::uint32_t id, std::uint32_t texture_index, aho::Mat4x4F model);

    void set_id(std::uint32_t id);
    std::uint32_t get_id() const;

    bool get_info_update_flag() const;
    void set_info_update_flag(bool flag);

    bool get_model_update_flag() const;
    void set_model_update_flag(bool flag);

    std::uint32_t get_texture_index() const;
    void set_texture_index(std::uint32_t index);

    DrawState get_draw_state() const;
    void set_draw_state(DrawState state);

    aho::Mat4x4F &get_model();
    void set_model(const aho::Mat4x4F &m);

    std::uint32_t compile_state();
};

struct CardManager {
    using HostCoherentbuffer
            = vsl::Buffer<vsl::MemoryType::VertexBuffer,
            vsl::MemoryProperty::HostCoherent | vsl::MemoryProperty::HostVisible>;

    CardManager(aho::StandardEngine &e, vsl::PipelineLayout layout,
                 vsl::GraphicsPipeline pipeline, size_t board_size, std::vector<std::tuple<Card::Type, std::string>> names);

    aho::StandardEngine &e;
    size_t board_size;

    utils::StbiImage card_frame;
    std::map<Card::Type, utils::StbiImage> card_icons;
    vsl::PipelineLayout texture_layout;
    vsl::GraphicsPipeline texture;

    std::optional<ImageArray> images;
    std::map<std::string, std::uint32_t> image_table;

    std::vector<Card> cards;
    vsl::DeviceLocalBuffer<vsl::MemoryType::VertexBuffer> vertex_buffer;
    HostCoherentbuffer state_buffer, model_buffer;

    void add_card(std::uint32_t id, std::uint32_t texture_index);

    void update();
};

void draw(CardManager& pm, VPMatrix& vpmat, aho::DrawPhase *phase = aho::THREAD_LOCAL_DRAW_PHASE);

#endif //FRONTAGE_CLIENT_CARD_HPP
