#pragma once

#include <cmath>
#include <cstdint>

#include "chip_rate.h"

namespace rpf {

// ホストの 1 サンプルごとにチップを何回進めるか(DESIGN §5.1)。
// 比を整数の分数のまま持つので、丸めの誤差が溜まらない。
class ChipTime {
public:
    void prepare(double sampleRate) {
        unitsPerChip_ = kClocksPerChipSample / kCommon * hostRate(sampleRate);
        reset();
    }
    void reset() { units_ = 0; }  // 端数を 0 にする

    // ホストの 1 サンプルぶん進め、その間にチップを進める回数を返す。
    int advance() {
        units_ += kUnitsPerHost;
        int clocks = 0;
        for (; units_ >= unitsPerChip_; units_ -= unitsPerChip_) ++clocks;
        return clocks;
    }

    // チップの最後の値から、ホストの今のサンプルの終わりまで。チップのサンプルで数えて 0 以上 1 未満。
    double lead() const { return static_cast<double>(units_) / static_cast<double>(unitsPerChip_); }

    // 比に使う整数のサンプルレート。ありえない値で advance が終わらなくならないよう、下を止める。
    static std::int64_t hostRate(double sampleRate) {
        const std::int64_t rate = std::llround(sampleRate);
        return rate < kMinHostRate ? kMinHostRate : rate;
    }

private:
    static constexpr int kCommon = 24;  // クロックの数と 72 の公約数
    static_assert(kChipClockHz % kCommon == 0 && kClocksPerChipSample % kCommon == 0);
    static constexpr std::int64_t kUnitsPerHost = kChipClockHz / kCommon;  // 166,400
    static constexpr std::int64_t kMinHostRate = 8000;

    std::int64_t units_ = 0;
    std::int64_t unitsPerChip_ = kClocksPerChipSample / kCommon * 48000;
};

}  // namespace rpf
