// OS のクリップボードの読み書き。使っている人のものに触らないよう、別のウィンドウ ステーションの中で試す。
#include "doctest.h"

#include <thread>

#include "gui/clipboard.h"

using rpf::gui::readClipboard;
using rpf::gui::writeClipboard;

namespace {

// 今のプロセスの別のスレッドで、自分だけのクリップボードを持って f を走らせる。作れなければ false。
template <class F>
bool runApart(F f) {
    const HWINSTA original = GetProcessWindowStation();
    const HWINSTA station = CreateWindowStationW(nullptr, 0, GENERIC_ALL, nullptr);
    if (!station) return false;
    bool isApart = false;
    if (SetProcessWindowStation(station)) {
        const HDESK desktop = CreateDesktopW(L"rpf", nullptr, nullptr, 0, GENERIC_ALL, nullptr);
        std::thread([&] {
            if (!desktop || !SetThreadDesktop(desktop)) return;
            const HWND owner = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
            if (!owner) return;
            isApart = true;
            f(owner);
            DestroyWindow(owner);
        }).join();
        if (desktop) CloseDesktop(desktop);
        SetProcessWindowStation(original);
    }
    CloseWindowStation(station);
    return isApart;
}

}  // namespace

TEST_CASE("クリップボード: 書いた文字が、改行は CRLF で読める。文字が無ければ空") {
    const DWORD before = GetClipboardSequenceNumber();
    std::optional<std::string> empty = "x", text, replaced;
    bool isWritten = false;
    const bool isRun = runApart([&](HWND owner) {
        OpenClipboard(owner);
        EmptyClipboard();
        CloseClipboard();
        empty = readClipboard(owner);
        isWritten = writeClipboard(owner, "@001 004\n; \xE9\x9F\xB3\n");
        text = readClipboard(owner);
        writeClipboard(owner, "b");
        replaced = readClipboard(owner);
    });
    if (!isRun) {
        MESSAGE("別のウィンドウ ステーションを作れないので、試していない");
        return;
    }
    CHECK_FALSE(empty);
    CHECK(isWritten);
    CHECK(text == "@001 004\r\n; \xE9\x9F\xB3\r\n");
    CHECK(replaced == "b");
    CHECK(GetClipboardSequenceNumber() == before);  // 人のクリップボードは変わっていない
}
