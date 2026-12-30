#include "fake_clipboard.h"

#include "gui/clipboard.h"

namespace fake {

Clipboard& clipboard() {
    static Clipboard instance;
    return instance;
}

}  // namespace fake

namespace rpf::gui {

bool writeClipboard(HWND, const std::string& utf8) {
    if (fake::clipboard().isBusy) return false;
    fake::clipboard().text = utf8;
    return true;
}

std::optional<std::string> readClipboard(HWND) {
    return fake::clipboard().isBusy ? std::nullopt : fake::clipboard().text;
}

}  // namespace rpf::gui
