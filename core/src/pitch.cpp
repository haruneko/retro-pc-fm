#include "pitch.h"

#include <algorithm>
#include <cmath>

#include "chip_rate.h"

namespace rpf {

ChipPitch toChipPitch(double pitch) noexcept {
    const int block = static_cast<int>(std::clamp(std::floor(pitch / 12.0) - 1.0, 0.0, 7.0));
    const double frequency = 440.0 * std::exp2((pitch - 69.0) / 12.0);
    const double fnum = frequency * (1 << 20) / kChipRate / std::exp2(block - 1);
    return {block, static_cast<int>(std::floor(fnum + 0.5))};
}

int shiftedFnum(const ChipPitch& pitch, int steps) noexcept {
    return std::clamp(pitch.fnum + steps, kMinFnum, kMaxFnum);
}

}  // namespace rpf
