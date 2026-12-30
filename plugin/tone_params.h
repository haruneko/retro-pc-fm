#pragma once

#include <array>
#include <cstdint>

#include "rpf/params.h"
#include "rpf/tones.h"

// 音色とパラメータの対応。音色変更の接続部のうち、FM に固有の所はここに集める
// (tone_link と process_block は、音色の中身を知らない)。
namespace rpf {

inline constexpr int kNumUserTones = kNumTones - kFirstUserTone;

// 音色変更で書き換わるパラメータ(Program を除く)。
// 並びは、音色の 42 個、Brightness、Attack、Decay、Release。Track 3 は続けて FM3 Slot Detune 1〜4。
inline constexpr int kMaxToneParams = kToneValues + 4 + kNumOps;
constexpr int toneParamCount(int track) noexcept {
    return track == 2 ? kMaxToneParams : kMaxToneParams - kNumOps;
}
ParamId toneParam(int track, int i) noexcept;  // i は 0〜toneParamCount(track) - 1

// 1 トラックの音色番号と、上の並びの実値。使わない後ろの要素は 0。
struct TrackTone {
    int number = 0;
    std::array<double, kMaxToneParams> values{};
};

// 音色を呼んだ後の値(Simple の 4 つは 0)。
TrackTone calledTone(int track, int number, const Tone& tone) noexcept;
// 音色の 42 個が同じか。Simple の 4 つと Slot Detune は数えない(画面の「直した印」。DESIGN §8.5)。
bool hasSameTone(const TrackTone& a, const TrackTone& b) noexcept;
// 初期の音色と同じか(自作の番号の、初めの値)。
bool isInitialTone(const Tone& tone) noexcept;
// 今鳴る音を、42 個だけで決まる音色にしたもの(DESIGN §4.5「自作の音色の登録」)。
Tone effectiveTone(int track, const TrackTone& now) noexcept;

// 状態に書く 1 音色の値。42 個に続けて FM3 Slot Detune 1〜4(DESIGN §6.4)。
inline constexpr int kToneItems = kToneValues + kNumOps;
std::int16_t toneItem(const Tone& tone, int i) noexcept;
void setToneItem(Tone& tone, int i, int value) noexcept;  // 範囲外は丸める

}  // namespace rpf
