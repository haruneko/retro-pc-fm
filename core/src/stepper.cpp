#include "stepper.h"

namespace rpf {

namespace {

// 非数も 1 に落とす。
double atLeastOne(double samples) noexcept { return samples > 1.0 ? samples : 1.0; }

}  // namespace

double intervalFromMs(double ms, double sampleRate) noexcept {
    return atLeastOne(ms * sampleRate / 1000.0);
}

double intervalFromTempo(double quarterRatio, double bpm, double sampleRate) noexcept {
    return atLeastOne(quarterRatio * 60.0 / bpm * sampleRate);
}

}  // namespace rpf
