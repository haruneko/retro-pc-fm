#include "half_width.h"

namespace rpf {

namespace {

bool isContinuation(char c) noexcept { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }

}  // namespace

std::string toHalfWidth(std::string_view utf8) {
    std::string out;
    for (std::size_t i = 0; i < utf8.size(); ++i) {
        char c = utf8[i];
        // 揃える対象は、どれも 3 バイトの文字
        if ((static_cast<unsigned char>(c) & 0xF0) == 0xE0 && i + 2 < utf8.size() &&
            isContinuation(utf8[i + 1]) && isContinuation(utf8[i + 2])) {
            const int code = (c & 0x0F) << 12 | (utf8[i + 1] & 0x3F) << 6 | (utf8[i + 2] & 0x3F);
            if (code >= 0xFF01 && code <= 0xFF5E) {
                c = static_cast<char>(code - 0xFEE0);
            } else if (code == 0x2212 || code == 0x30FC || code == 0x2010 || code == 0x2013 ||
                       code == 0x2014) {
                c = '-';
            } else if (code == 0x3000) {
                c = ' ';
            } else {
                out += utf8.substr(i, 3);
                i += 2;
                continue;
            }
            i += 2;
        }
        out += c;
    }
    return out;
}

}  // namespace rpf
