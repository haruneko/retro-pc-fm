#pragma once

namespace rpf {

// 遅れてかかるビブラート(DESIGN §3.12)。波形は三角波。
// スイッチがオフの間も advance を呼んで進め、返した値を使わない。
class Vibrato {
public:
    // 鳴らし直し。遅れは、この時の delayMs で数える(途中で変えても残りは変わらない)。
    void keyOn(double delayMs, double sampleRate) noexcept;
    // このサンプルの値(セント)を返して、1 サンプル進める。
    double advance(double rateHz, double depthCents, double sampleRate) noexcept;

private:
    long long delayLeft_ = 0;  // サンプル数
    double phase_ = 0.0;       // [0, 1)
};

}  // namespace rpf
