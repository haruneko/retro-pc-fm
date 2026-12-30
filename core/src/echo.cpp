#include "echo.h"

#include <cmath>

namespace rpf {

void EchoState::reset() noexcept { *this = EchoState{}; }

void EchoState::endForNextNote() noexcept {
    echoing_ = false;
    noEcho_ = false;
}

bool EchoState::tryEnter(double echoTimeMs, double sampleRate) noexcept {
    if (noEcho_) return false;
    echoing_ = lowered_ = true;
    elapsed_ = 0;
    length_ = std::llround(echoTimeMs * sampleRate / 1000.0);
    return true;
}

bool EchoState::endNow() noexcept {
    const bool was = echoing_;
    echoing_ = false;
    return was;
}

bool EchoState::endForStop(bool pressed) noexcept {
    // 押していた音のオフが停止より後に届いても、そこからエコーに入らないようにする。
    if (pressed) noEcho_ = true;
    return endNow();
}

bool EchoState::advance(bool hold) noexcept {
    if (!echoing_) return false;
    if (!hold && elapsed_ >= length_) return endNow();
    // hold の間も数える。途中で Time に変えたら、過ぎていればその場で終わる。
    ++elapsed_;
    return false;
}

}  // namespace rpf
