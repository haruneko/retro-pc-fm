#include "attenuation.h"

#include <algorithm>
#include <cmath>

namespace rpf {

int velocityToInt(double velocity) noexcept {
    return static_cast<int>(std::clamp(std::floor(velocity * 127.0 + 0.5), 1.0, 127.0));
}

int velocityAttenuation(int velocity, VolumeSteps steps) noexcept {
    const int down = 127 - velocity;
    if (steps == VolumeSteps::Smooth) return (2 * down + 3) / 6;
    const int step = down / 8;
    return (8 * step + 2) / 3;  // MUCOM88 の v の 16 段と同じ数になる
}

int volumeAttenuation(int volume) noexcept { return 127 - volume; }

int echoAttenuation(double level) noexcept {
    // -2 などの整数がちょうど段の境目に当たる。正規化値から戻した時の誤差で 1 段下がらないよう、わずかに足す。
    constexpr double kTolerance = 1e-5;
    return static_cast<int>(std::floor((8.0 * -level + 2.0) / 3.0 + kTolerance));
}

}  // namespace rpf
