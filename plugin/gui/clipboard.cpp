#include "gui/clipboard.h"

#include <cstring>
#include <memory>

namespace rpf::gui {

namespace {

// 開いている間だけある。ほかのソフトが使っている間は開けないので、少し待って試し直す。
class OpenedClipboard {
public:
    explicit OpenedClipboard(HWND owner) {
        for (int i = 0; i < 5 && !isOpen_; ++i) {
            if (i > 0) Sleep(10);
            isOpen_ = OpenClipboard(owner) != 0;
        }
    }
    ~OpenedClipboard() {
        if (isOpen_) CloseClipboard();
    }
    OpenedClipboard(const OpenedClipboard&) = delete;
    OpenedClipboard& operator=(const OpenedClipboard&) = delete;
    explicit operator bool() const { return isOpen_; }

private:
    bool isOpen_ = false;
};

}  // namespace

bool writeClipboard(HWND owner, const std::string& utf8) {
    std::string text;
    for (char c : utf8) {
        if (c == '\n') text += '\r';
        text += c;
    }
    const int size = static_cast<int>(text.size()) + 1;  // 終わりの 0 も写す
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), size, nullptr, 0);
    std::unique_ptr<void, decltype(&GlobalFree)> memory(
        GlobalAlloc(GMEM_MOVEABLE, static_cast<SIZE_T>(length) * sizeof(wchar_t)), &GlobalFree);
    auto* wide = memory ? static_cast<wchar_t*>(GlobalLock(memory.get())) : nullptr;
    if (!wide) return false;
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), size, wide, length);
    GlobalUnlock(memory.get());

    const OpenedClipboard clipboard(owner);
    if (!clipboard || !EmptyClipboard() || !SetClipboardData(CF_UNICODETEXT, memory.get())) return false;
    memory.release();  // 渡した後は OS のもの
    return true;
}

std::optional<std::string> readClipboard(HWND owner) {
    const OpenedClipboard clipboard(owner);
    const HANDLE memory = clipboard ? GetClipboardData(CF_UNICODETEXT) : nullptr;
    const auto* wide = memory ? static_cast<const wchar_t*>(GlobalLock(memory)) : nullptr;
    if (!wide) return std::nullopt;
    const int length = static_cast<int>(wcsnlen(wide, GlobalSize(memory) / sizeof(wchar_t)));
    std::string text(static_cast<std::size_t>(WideCharToMultiByte(CP_UTF8, 0, wide, length, nullptr, 0, nullptr, nullptr)),
                     '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide, length, text.data(), static_cast<int>(text.size()), nullptr, nullptr);
    GlobalUnlock(memory);
    return text;
}

}  // namespace rpf::gui
