#include "online.hpp"
#ifdef _WIN32
#include "../global.hpp"
#include <Windows.h>
#include <algorithm>
#include <stdexcept>

namespace frontage::backend {
namespace {
std::wstring quote_argument(std::wstring_view value) {
    // Escape for the Windows argv parser. Launch the executable directly.
    std::wstring quoted = L"\"";
    size_t slashes = 0;
    for (const auto ch : value) {
        if (ch == L'\\') { ++slashes; continue; }
        quoted.append(ch == L'"' ? slashes * 2 + 1 : slashes, L'\\');
        quoted.push_back(ch);
        slashes = 0;
    }
    quoted.append(slashes * 2, L'\\');
    quoted.push_back(L'"');
    return quoted;
}
}

void OnlineSession::Close::operator()(void* handle) const { CloseHandle(handle); }
OnlineSession::~OnlineSession() { release_process(); }

void OnlineSession::start(const OnlineOptions& options) {
    stop();
    _mode = options.mode;
    try {
        const auto cli = executable_directory() / "frontage.exe";
        const auto deck = options.deck.empty() ? executable_directory() / "frontage-starter-deck.json" : options.deck;
        if (!std::filesystem::is_regular_file(cli)) throw std::runtime_error("対戦用の frontage.exe が見つかりません");
        if (!std::filesystem::is_regular_file(deck)) throw std::runtime_error("対戦に使うデッキファイルが見つかりません");
        if (options.address.empty() || options.mode == Mode::STORY)
            throw std::runtime_error("対戦モードとサーバーのアドレスを指定してください");

        SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
        HANDLE read = nullptr, write = nullptr;
        if (!CreatePipe(&read, &write, &attributes, 0)) throw std::runtime_error("対戦用の入力を開けません");
        Handle child_input(read), input(write);
        if (!CreatePipe(&read, &write, &attributes, 0)) throw std::runtime_error("対戦用の出力を開けません");
        Handle output(read), child_output(write);
        if (!SetHandleInformation(input.get(), HANDLE_FLAG_INHERIT, 0) ||
            !SetHandleInformation(output.get(), HANDLE_FLAG_INHERIT, 0))
            throw std::runtime_error("対戦用の入出力を設定できません");

        std::wstring command_line = quote_argument(cli.native()) + L" -json -connect=" + quote_argument(options.address) +
            L" -mode=" + std::filesystem::path(mode_key(options.mode)).wstring() +
            L" -deck=" + quote_argument(std::filesystem::absolute(deck).native());
        if (options.tls) command_line += L" -tls";
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdInput = child_input.get();
        startup.hStdOutput = startup.hStdError = child_output.get();
        PROCESS_INFORMATION process{};
        if (!CreateProcessW(cli.c_str(), command_line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
            nullptr, nullptr, &startup, &process))
            throw std::runtime_error("対戦用の frontage.exe を起動できません");
        const Handle thread(process.hThread);
        _process.reset(process.hProcess);
        _input = std::move(input);
        _output = std::move(output);
        _status = Stage::STARTING;
    } catch (const std::exception& error) {
        _error = error.what();
        _status = Stage::ERROR_;
    }
}

void OnlineSession::release_process() {
    _input.reset();
    _output.reset();
    if (_process && WaitForSingleObject(_process.get(), 500) == WAIT_TIMEOUT) {
        TerminateProcess(_process.get(), 1);
        WaitForSingleObject(_process.get(), 500);
    }
    _process.reset();
}
void OnlineSession::stop() {
    release_process();
    _buffer.clear();
    _error.clear();
    _state = {};
    _side.reset();
    _status = Stage::OFFLINE;
}

bool OnlineSession::receive(std::string_view line) {
    if (line.empty() || line == "\r") return false;
    const auto packet = Json::parse(line, nullptr, false);
    if (!packet.is_object()) throw std::runtime_error(std::string(line));
    if (!packet.contains("state")) {
        _state.action_error = packet.at("error").get<std::string>();
        if (_side) _status = Stage::READY;
        return true;
    }
    const int side = packet.at("side");
    if (side < 0 || side > 1 || (_side && *_side != unsigned(side)))
        throw std::runtime_error("対戦サーバーの陣営情報が一致しません");
    _state = read_online_snapshot(packet, _mode, unsigned(side));
    _side = unsigned(side);
    _status = Stage::READY;
    return true;
}

bool OnlineSession::poll() {
    if (!_process) return false;
    try {
        DWORD available = 0;
        if (!PeekNamedPipe(_output.get(), nullptr, 0, nullptr, &available, nullptr)) {
            if (GetLastError() != ERROR_BROKEN_PIPE) throw std::runtime_error("対戦の応答を読み込めません");
            if (!_buffer.empty()) receive(_buffer);
            if (_state.phase != Phase::ENDED) throw std::runtime_error("対戦サーバーとの接続が終了しました");
            release_process();
            return true;
        }
        if (!available) return false;
        char bytes[16384];
        DWORD count = 0;
        if (!ReadFile(_output.get(), bytes, std::min(available, DWORD(sizeof(bytes))), &count, nullptr))
            throw std::runtime_error("対戦の応答を読み込めません");
        _buffer.append(bytes, count);
        // The backend limits a TCP frame body to 1 MiB.
        if (_buffer.size() > 2 * 1024 * 1024) throw std::runtime_error("対戦状態が大きすぎます");
        bool updated = false;
        size_t first = 0;
        for (auto end = _buffer.find('\n'); end != std::string::npos; end = _buffer.find('\n', first)) {
            updated = receive(std::string_view(_buffer).substr(first, end - first)) || updated;
            first = end + 1;
        }
        _buffer.erase(0, first);
        return updated;
    } catch (const std::exception& error) {
        _error = error.what();
        _status = Stage::ERROR_;
        release_process();
        return true;
    }
}

bool OnlineSession::command(const MainCommand& command) {
    if (_status != Stage::READY || !_input) return false;
    const auto line = command.text + '\n';
    DWORD written = 0;
    if (!WriteFile(_input.get(), line.data(), DWORD(line.size()), &written, nullptr) || written != line.size()) {
        _status = Stage::ERROR_;
        _error = "対戦サーバーへ操作を送信できません";
        release_process();
        return false;
    }
    _status = Stage::BUSY;
    return true;
}
}
#else
namespace frontage::backend {
OnlineSession::~OnlineSession() = default;
void OnlineSession::Close::operator()(void*) const {}
void OnlineSession::start(const OnlineOptions&) {
    _error = "オンライン対戦はWindows版で利用できます";
    _status = Stage::ERROR_;
}
void OnlineSession::stop() {
    _error.clear();
    _status = Stage::OFFLINE;
}
bool OnlineSession::poll() { return false; }
bool OnlineSession::command(const MainCommand&) { return false; }
}
#endif
