#include "session.hpp"
#include <frontage-client.h>
#include <atomic>
#include <cstdio>
#include <functional>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>

namespace frontage::backend {
namespace {
std::string copy_result(char* value) {
    const std::unique_ptr<char, decltype(&FreeSampleGameString)> result(value, FreeSampleGameString);
    if (!result) throw std::runtime_error("Frontage DLL returned no sample-game state");
    return std::string(result.get());
}
}
struct Session::Impl {
    std::int64_t seed;
    GameState state;
    std::atomic<std::uint64_t> handle{0};
    std::uint64_t request_id = 0;
    std::jthread worker;
    std::mutex result_mutex;
    struct Result { std::string json, error; };
    std::optional<Result> pending;

    explicit Impl(std::int64_t seed) : seed(seed) {}
    ~Impl() { cleanup(); }
    void cleanup() {
        if (worker.joinable()) {
            worker.request_stop();
            if (const auto game = handle.load()) CancelSampleGame(game);
            worker.join();
        }
        if (const auto game = handle.exchange(0)) CloseSampleGame(game);
        std::lock_guard lock(result_mutex);
        pending.reset();
    }
    void run(std::function<std::string(std::stop_token)> operation) {
        if (worker.joinable()) worker.join();
        worker = std::jthread([this, operation = std::move(operation)](std::stop_token stop) {
            Result result;
            try { result.json = operation(stop); }
            catch (const std::exception& error) { result.error = error.what(); }
            if (!stop.stop_requested()) {
                std::lock_guard lock(result_mutex);
                pending = std::move(result);
            }
        });
    }
    void poll() {
        std::optional<Result> result;
        {
            std::lock_guard lock(result_mutex);
            result = std::move(pending); pending.reset();
        }
        if (!result) return;
        try {
            if (!result->error.empty()) throw std::runtime_error(result->error);
            state.receive(Json::parse(result->json), request_id);
        } catch (const std::exception& error) {
            state.stage = Stage::ERROR_; state.error = error.what();
            std::fprintf(stderr, "Frontage DLL: %s\n", error.what());
        }
    }
};
Session::Session(std::int64_t seed) : _impl(std::make_unique<Impl>(seed)) {}
Session::~Session() = default;
void Session::start() {
    stop();
    auto& data = *_impl;
    data.state.stage = Stage::STARTING; data.request_id = 0;
    data.run([&data](std::stop_token stop) {
        if (SampleGameAPIVersion() != 1) throw std::runtime_error("Unsupported Frontage sample-game DLL version");
        if (stop.stop_requested()) return std::string{};
        const auto game = CreateSampleGame(data.seed);
        if (!game) throw std::runtime_error("Frontage DLL could not create the sample game");
        data.handle.store(game);
        if (stop.stop_requested()) return std::string{};
        return copy_result(GetSampleGameState(game));
    });
}
void Session::stop() { _impl->cleanup(); _impl->state = {}; }
void Session::poll() { _impl->poll(); }
bool Session::command(const std::string& command) {
    auto& data = *_impl;
    if (data.state.stage != Stage::READY || command.size() > 4096) return false;
    data.state.stage = Stage::BUSY; ++data.request_id;
    data.run([&data, text = command](std::stop_token stop) mutable {
        if (stop.stop_requested()) return std::string{};
        return copy_result(ApplySampleGameCommand(data.handle.load(), text.data()));
    });
    return true;
}
const GameState& Session::state() const { return _impl->state; }
}
