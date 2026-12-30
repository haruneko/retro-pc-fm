#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "rpf/params.h"

namespace rpf {

inline constexpr int kToneValues = 42;

// 音色の 42 個(並びと値は DESIGN §4.5)と、FM3 Slot Detune 1〜4。
// 後の 4 つは Track 3 で呼んだ時だけ使う。用意した音色では 0。
struct Tone {
    std::uint8_t v[kToneValues];
    std::int16_t slotDetune[kNumOps];
};

// Tone::v の場所。DT は -3〜+3 を 0〜6 で、SSG-EG はオフを 0、形 0〜7 を 1〜8 で持つ。
inline constexpr int kToneAlg = 0;
inline constexpr int kToneFb = 1;
constexpr int toneIndex(int op, OpParam p) noexcept { return 2 + kNumOpParams * op + static_cast<int>(p); }

// 初期の音色(1 番 E.Piano)。パラメータの初期値もここから取る。値は DESIGN §6.1。
inline constexpr Tone kInitialTone{{4, 5,
                                    // AR DR SR RR SL TL KS ML DT SSG-EG
                                    31, 8, 0, 7, 2, 38, 1, 1, 3, 0,     //
                                    31, 7, 2, 7, 2, 2, 1, 1, 3, 0,      //
                                    31, 14, 0, 7, 4, 45, 1, 14, 3, 0,   //
                                    31, 9, 3, 7, 3, 10, 1, 1, 3, 0},
                                   {0, 0, 0, 0}};

inline constexpr int kNumTones = 128;
inline constexpr int kFirstUserTone = 64;  // ここから U01〜U64

// 音色の名前。number は 0〜127。空きの番号と範囲外は "---"。
// メモリを確保しうるので、オーディオスレッドから呼ばない。
std::string toneName(int number);

// 用意した音色。number は 0〜127。空きの番号、自作の番号、範囲外は nullptr。
const Tone* presetTone(int number) noexcept;

// 音を出す側のオペレーター(キャリア)か。alg は 0〜7、op は 0〜3。
bool isCarrier(int alg, int op) noexcept;

// Simple のつまみのうち、音色に掛ける 4 つ。0 が「音色のまま」。
struct ToneKnobs {
    int brightness = 0;  // -32〜+32
    int attack = 0;      // -31〜+31
    int decay = 0;       // -31〜+31
    int release = 0;     // -15〜+15
};

// 音色に Simple のつまみを掛けた値(実効値。DESIGN §4.2)。式は公開後に変えない。
// Volume、ベロシティ、エコーの分は入らない。オーディオスレッドから呼べる。
Tone effectiveTone(const Tone& tone, const ToneKnobs& knobs) noexcept;

// キャリアの TL に、Volume(0〜127)の分を足した値。画面に出す実効値に使う。
int tlAtVolume(int tl, int volume) noexcept;

// クリップボードに出し入れする音色の文字(DESIGN §6.7)。並びは原典の音色定義と同じ。
// 以下はメモリを確保しうるので、オーディオスレッドから呼ばない。
// number は 0〜127。slotDetune は、どれかが 0 でない時だけ行になる(Track 3 でなければ 0 を渡す)。
std::string toneToText(int number, const Tone& tone);
// 読めなければ false を返し tone を変えない。範囲外の値も、丸めずに「読めない」とする。
bool textToTone(std::string_view utf8, Tone& tone);

}  // namespace rpf
