#pragma once

namespace rpf {

// チップの時間の元(DESIGN §2.3、§5.1)。音程の計算とレート変換の両方がここから引く。
inline constexpr int kChipClockHz = 3'993'600;
inline constexpr int kClocksPerChipSample = 72;
inline constexpr double kChipRate = static_cast<double>(kChipClockHz) / kClocksPerChipSample;  // 55466.67 Hz

}  // namespace rpf
