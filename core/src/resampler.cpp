#include "resampler.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "chip_rate.h"
#include "chip_time.h"

namespace rpf {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kHalfWidth = 0.00075 * kChipRate;  // 核の片側。41.6 個
constexpr double kBeta = 8.0;

double besselI0(double x) {
    double sum = 1.0;
    double term = 1.0;
    for (int k = 1; k < 100; ++k) {
        const double r = x / (2.0 * k);
        term *= r * r;
        sum += term;
    }
    return sum;
}

}  // namespace

// 0.75 ms の切り上げ。浮動小数点の丸めで 1 サンプル増えないよう、整数で計算する。
int Resampler::latencySamples(double sampleRate) {
    return static_cast<int>((3 * std::llround(sampleRate) + 3999) / 4000);
}

void Resampler::prepare(double sampleRate) {
    const double hostRate = static_cast<double>(ChipTime::hostRate(sampleRate));
    const double bandwidth = std::min(hostRate / kChipRate, 1.0);  // 遮断。チップのナイキスト比
    const double top = besselI0(kBeta);
    for (std::size_t i = 0; i < kernel_.size(); ++i) {
        const double t = static_cast<double>(i) / kOversample - kHalf;
        const double r = t / kHalfWidth;
        const double a = kPi * bandwidth * t;
        const double sinc = t == 0.0 ? 1.0 : std::sin(a) / a;
        kernel_[i] = std::fabs(r) > 1.0 ? 0.0 : bandwidth * sinc * besselI0(kBeta * std::sqrt(1.0 - r * r)) / top;
    }
    // レジスタに書くのはホストのサンプルの頭、next を呼ぶ時のチップはその終わりまで進んでいる。
    // 頭の時刻から数えて遅れがちょうど latencySamples になるよう、1 サンプル足す。
    delay_ = (latencySamples(hostRate) + 1) * kChipRate / hostRate;
    reset();
}

void Resampler::reset() {
    ring_.fill(0.0);
    newest_ = 0;
}

void Resampler::push(double chipValue) {
    newest_ = (newest_ + 1) & kRingMask;
    ring_[static_cast<std::size_t>(newest_)] = chipValue;
}

double Resampler::next(double lead) const {
    const double centre = delay_ - lead;  // 最後の値から何個前か
    const int whole = static_cast<int>(centre);
    const double start = (1.0 - (centre - whole)) * kOversample;
    const int index = std::min(static_cast<int>(start), kOversample - 1);
    const double a = start - index;
    // 一番新しい側で添字が最後の値を 1 つ越えることがあるが、そこの係数は 0(核の片側は 42 でなく 41.6)。
    const int first = newest_ - whole + kHalf - 1;
    double sum = 0.0;
    for (int k = 0; k < kTaps; ++k) {
        const std::size_t i = static_cast<std::size_t>(index + k * kOversample);
        const double h = (1.0 - a) * kernel_[i] + a * kernel_[i + 1];
        sum += h * ring_[static_cast<std::size_t>((first - k) & kRingMask)];
    }
    return sum;
}

}  // namespace rpf
