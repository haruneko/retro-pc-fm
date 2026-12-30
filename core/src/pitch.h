#pragma once

namespace rpf {

// F-Number の範囲。0〜3 は、DT が低い側の時に高い音へ回り込む(DESIGN §2.1)。
inline constexpr int kMinFnum = 4;
inline constexpr int kMaxFnum = 2047;

// チップに書く音程。fnum は、ずらす分を足す前の値で、範囲に丸めていない。
struct ChipPitch {
    int block;  // 0〜7。オクターブそのもの(C4 が 4)
    int fnum;
};

// 音程(MIDI の番号に、ベンドとビブラートを足した小数。69 = 440 Hz)→ チップの段(DESIGN §2.4)。
ChipPitch toChipPitch(double pitch) noexcept;

// デチューンなどの段を足した F-Number。丸めるのは全部足した後の 1 回だけで、BLOCK は変えない。
int shiftedFnum(const ChipPitch& pitch, int steps) noexcept;

}  // namespace rpf
