#pragma once

#define NOMINMAX
#include <windows.h>

#include <optional>
#include <string>

// OS のクリップボードの文字(UTF-8)。FM だけで使う。
// 画面のテストは、使っている人のクリップボードに触らないよう、この 2 つを差し替える(tests/fake_clipboard.cpp)。
namespace rpf::gui {

// 改行は CRLF にして置く。ほかのソフトが使っていて開けなければ false。
bool writeClipboard(HWND owner, const std::string& utf8);
// 文字が無いか、開けなければ空。
std::optional<std::string> readClipboard(HWND owner);

}  // namespace rpf::gui
