#pragma once
#include "../drawer/texture.hpp"

namespace frontage {
enum class SceneID { STOP, LOBBY, LOCAL_GAME, PVE, STORY, DUEL, SIEGE, CTF, REPLAY, ONLINE, AI_DUEL, AI_CTF };
namespace action {
inline constexpr unsigned START = 1001, EXIT = 1002, BACK = 1003, RESET = 1004, CANCEL = 1005, CAMERA = 1006;
inline constexpr unsigned SANDBOX = 1007, PASS = 1103, RECONNECT = 1104, HAND_BASE = 2000;
inline constexpr unsigned USE_CARD = 1105, STEP = 1106, AUTO = 1107;
inline constexpr unsigned CATALOGUE = 1108, CATALOGUE_PREVIOUS = 1109, CATALOGUE_NEXT = 1110;
inline constexpr unsigned SKILL_BASE = 3000;
inline constexpr unsigned STORY = 1008, CTF = 1009, REPLAY = 1010, DUEL = 1011, SIEGE = 1012, ONLINE = 1013;
inline constexpr unsigned AI_DUEL = 1014, AI_CTF = 1015;
}
class Scene {
public:
    virtual ~Scene() = default;
    virtual void draw(Renderer& renderer, unsigned hovered) = 0;
    virtual SceneID activate(unsigned id) = 0;
};
}
