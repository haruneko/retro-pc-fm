#pragma once

#include <string>
#include <string_view>

namespace rpf {

// 全角とマイナスに見える文字を半角に揃える。
// 揃える対象でない文字(± や、壊れた UTF-8)はそのまま残す。
std::string toHalfWidth(std::string_view utf8);

}  // namespace rpf
