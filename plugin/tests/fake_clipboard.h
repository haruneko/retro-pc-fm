#pragma once

#include <optional>
#include <string>

// 画面のテストで、OS のクリップボードの代わりになるもの。
namespace fake {

struct Clipboard {
    std::optional<std::string> text;  // 空なら、文字が無い
    bool isBusy = false;              // ほかのソフトが使っていて開けない
};
Clipboard& clipboard();

}  // namespace fake
