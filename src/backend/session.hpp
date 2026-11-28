#pragma once
#include "state.hpp"
#include <memory>

namespace frontage::backend {
class Session {
public:
    explicit Session(std::int64_t seed = 1);
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    void start();
    void stop();
    void poll();
    bool command(const std::string& command);
    const GameState& state() const;
private:
    struct Impl;
    std::unique_ptr<Impl> _impl;
};
}
