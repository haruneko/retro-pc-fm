#include "vibrato.h"

#include <cmath>

namespace rpf {

namespace {

// 0 から +1、-1 を通って 0 に戻る。phase は [0, 1)。
double triangle(double phase) noexcept {
    if (phase < 0.25) return 4.0 * phase;
    if (phase < 0.75) return 2.0 - 4.0 * phase;
    return 4.0 * phase - 4.0;
}

}  // namespace

void Vibrato::keyOn(double delayMs, double sampleRate) noexcept {
    delayLeft_ = std::llround(delayMs * sampleRate / 1000.0);
    phase_ = 0.0;
}

double Vibrato::advance(double rateHz, double depthCents, double sampleRate) noexcept {
    if (delayLeft_ > 0) {
        --delayLeft_;
        return 0.0;
    }
    const double cents = depthCents * triangle(phase_);
    phase_ += rateHz / sampleRate;
    phase_ -= std::floor(phase_);
    return cents;
}

}  // namespace rpf
