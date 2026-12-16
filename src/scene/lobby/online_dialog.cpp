#include "online_dialog.hpp"
#include "online_dialog.h"
#include "../../global.hpp"
#include <Windows.h>
#include <array>
#include <stdexcept>

namespace frontage {
namespace {
constexpr std::array modes{backend::Mode::DUEL, backend::Mode::SIEGE, backend::Mode::CTF};

void update_deck(HWND dialog, const std::filesystem::path& deck) {
    SetDlgItemTextW(dialog, IDC_ONLINE_DECK, deck.empty() ? L"光の初期デッキ" : deck.c_str());
}

INT_PTR CALLBACK online_dialog(HWND dialog, UINT message, WPARAM command, LPARAM parameter) {
    if (message == WM_INITDIALOG) {
        SetWindowLongPtrW(dialog, DWLP_USER, parameter);
        const auto& options = *reinterpret_cast<const backend::OnlineOptions*>(parameter);
        SetDlgItemTextW(dialog, IDC_ONLINE_ADDRESS, options.address.c_str());
        SendDlgItemMessageW(dialog, IDC_ONLINE_ADDRESS, EM_SETLIMITTEXT, 300, 0);
        constexpr std::array labels{L"決闘", L"攻城戦", L"CTF"};
        for (size_t i = 0; i < modes.size(); ++i) {
            SendDlgItemMessageW(dialog, IDC_ONLINE_MODE, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(labels[i]));
        }
        const auto selected = options.mode == backend::Mode::CTF ? 2 : options.mode == backend::Mode::SIEGE ? 1 : 0;
        SendDlgItemMessageW(dialog, IDC_ONLINE_MODE, CB_SETCURSEL, selected, 0);
        CheckDlgButton(dialog, IDC_ONLINE_TLS, options.tls ? BST_CHECKED : BST_UNCHECKED);
        update_deck(dialog, options.deck);
        return TRUE;
    }
    if (message != WM_COMMAND) return FALSE;
    auto& options = *reinterpret_cast<backend::OnlineOptions*>(GetWindowLongPtrW(dialog, DWLP_USER));
    switch (LOWORD(command)) {
    case IDC_ONLINE_BROWSE:
        try {
            auto deck = choose_deck_file();
            if (!deck.empty()) options.deck = std::move(deck);
            update_deck(dialog, options.deck);
        } catch (const std::exception&) {
            MessageBoxW(dialog, L"デッキファイルの選択画面を開けませんでした。", L"Frontage", MB_OK | MB_ICONERROR);
        }
        return TRUE;
    case IDC_ONLINE_DEFAULT_DECK:
        options.deck.clear();
        update_deck(dialog, options.deck);
        return TRUE;
    case IDOK: {
        wchar_t address[301]{};
        GetDlgItemTextW(dialog, IDC_ONLINE_ADDRESS, address, int(std::size(address)));
        const std::wstring_view value(address);
        const auto first = value.find_first_not_of(L" \t");
        const auto last = value.find_last_not_of(L" \t");
        if (first == std::wstring_view::npos || value.find(L':', first) == std::wstring_view::npos) {
            MessageBoxW(dialog, L"サーバーを ホスト:ポート の形式で入力してください。", L"Frontage", MB_OK | MB_ICONINFORMATION);
            return TRUE;
        }
        const auto selected = SendDlgItemMessageW(dialog, IDC_ONLINE_MODE, CB_GETCURSEL, 0, 0);
        if (selected < 0 || size_t(selected) >= modes.size()) return TRUE;
        options.address.assign(value.substr(first, last - first + 1));
        options.mode = modes[size_t(selected)];
        options.tls = IsDlgButtonChecked(dialog, IDC_ONLINE_TLS) == BST_CHECKED;
        EndDialog(dialog, IDOK);
        return TRUE;
    }
    case IDCANCEL:
        EndDialog(dialog, IDCANCEL);
        return TRUE;
    default: return FALSE;
    }
}
}

bool configure_online_match(backend::OnlineOptions& options) {
    const auto result = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_ONLINE_MATCH),
        GetActiveWindow(), online_dialog, reinterpret_cast<LPARAM>(&options));
    if (result == -1) throw std::runtime_error("オンライン対戦の設定画面を開けませんでした");
    return result == IDOK;
}
}
