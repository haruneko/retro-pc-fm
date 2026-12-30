#pragma once

#include <array>

namespace rpf {

// チップのレート → ホストのレート(DESIGN §5.2)。窓付き sinc で、出力は latencySamples だけ遅れる。
//
// ホストの 1 サンプルの使い方: ChipTime::advance() の回数だけ push を呼び、最後に
// next(ChipTime::lead()) を 1 回呼ぶ。
class Resampler {
public:
    static int latencySamples(double sampleRate);
    static constexpr int kMemory = 128;  // 0 をこれだけ続けて push すると、出力は厳密に 0 になる

    void prepare(double sampleRate);  // 表の計算。オーディオスレッド以外から呼ぶ
    void reset();                     // 入れ物の中身を消す

    void push(double chipValue);
    double next(double lead) const;

private:
    static constexpr int kHalf = 42;  // 核の片側。0.75 ms は 41.6 個なので、その外は 0
    static constexpr int kTaps = 2 * kHalf;
    static constexpr int kOversample = 64;
    static constexpr int kRingSize = kMemory;
    static constexpr int kRingMask = kRingSize - 1;

    std::array<double, kTaps * kOversample + 1> kernel_{};
    std::array<double, kRingSize> ring_{};
    int newest_ = 0;
    double delay_ = 0.0;  // 核の中央が、ホストの今のサンプルの終わりからどれだけ前か(チップのサンプル)
};

}  // namespace rpf
