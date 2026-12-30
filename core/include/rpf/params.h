#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace rpf {

inline constexpr int kNumTracks = 3;
inline constexpr int kNumOps = 4;
inline constexpr int kNumOpParams = 10;

// ID・範囲・カーブ・段階は公開後に変えない(既存の曲が開けなくなる)。
// トラックごとのものは下の関数で作る。番号の全部は DESIGN §6.1。
enum class ParamId : std::uint32_t {
    Mode = 100,
    ArpMode = 110,
    ArpTime = 111,
    ArpSync = 112,
    ArpOrder = 113,
    BendRange = 120,
    VolumeSteps = 141,
    Velocity = 150,
    EchoTime = 170,
    EchoEnd = 171,
    PitchBend1 = 200,
    PitchBend2 = 201,
    PitchBend3 = 202,
    PitchBendOthers = 203,
};

// トラックごとのパラメータの、ID の下 3 桁。
enum class TrackParam : std::uint32_t {
    Volume = 1,
    Brightness = 2,
    Attack = 3,
    Decay = 4,
    Release = 5,
    Vib = 20,
    VibDelay = 21,
    VibRate = 22,
    VibDepth = 23,
    DetuneSw = 30,
    Detune = 31,
    Arp = 40,
    Program = 50,
    Echo = 60,
    EchoLevel = 61,
    Alg = 100,
    Fb = 101,
};

// オペレーターごとのつまみ。番号は ID の下 1 桁で、音色の形(Tone)の並びでもある。
enum class OpParam : std::uint32_t { Ar = 0, Dr, Sr, Rr, Sl, Tl, Ks, Ml, Dt, SsgEg };

// track は 0〜2、op は 0〜3。範囲は確かめない。
constexpr ParamId trackParam(int track, TrackParam p) noexcept {
    return static_cast<ParamId>(1000u * static_cast<std::uint32_t>(track + 1) + static_cast<std::uint32_t>(p));
}
constexpr ParamId opParam(int track, int op, OpParam p) noexcept {
    return trackParam(track, static_cast<TrackParam>(200u + 20u * static_cast<std::uint32_t>(op) +
                                                     static_cast<std::uint32_t>(p)));
}
// FM3 Slot Detune 1〜4。Track 3 だけにある。
constexpr ParamId slotDetuneParam(int op) noexcept {
    return static_cast<ParamId>(3900u + static_cast<std::uint32_t>(op));
}

// 選択肢の番号。実値としてそのまま保存される。
enum class Mode { Track = 0, Poly = 1 };
enum class ArpMode { Time = 0, Sync = 1 };
enum class ArpOrder { LowFirst = 0, PressOrder = 1 };
enum class VolumeSteps { Sixteen = 0, Smooth = 1 };
enum class EchoEnd { Time = 0, NextNote = 1 };

// Square と Cubic は、最小値からの幅に正規化値の 2 乗、3 乗を掛ける。
enum class ParamCurve { Linear, Exponential, Square, Cubic };

struct ParamInfo {
    ParamId id;
    char name[24];     // トラックのものは頭に T1〜T3 が付く
    const char* unit;  // 無ければ空文字列
    double minPlain;
    double maxPlain;
    double defaultPlain;
    int stepCount;     // VST3 と同じ数え方: 0 = 連続、n = n + 1 個の値
    ParamCurve curve;
    int decimals;      // 表示の小数の桁数
    bool isList;       // 値に名前が付いた選択肢か
    bool isSaved;      // 状態に保存するか(演奏情報は保存しない)
};

inline constexpr int kParamCount = 189;

// ID の小さい順に並ぶ。
const std::array<ParamInfo, kParamCount>& paramTable() noexcept;

// 未知の ID なら nullptr。ホストや保存データの生の値をそのまま渡せる。
const ParamInfo* findParam(std::uint32_t id) noexcept;
inline const ParamInfo* findParam(ParamId id) noexcept {
    return findParam(static_cast<std::uint32_t>(id));
}

// ここから 3 つはオーディオスレッドから呼べる。未知の ID には 0 を返す。
// 範囲外は丸め、段階のあるものは最も近い段にする。非数は初期値にする。
double clampPlain(ParamId id, double plain) noexcept;
double normalizedToPlain(ParamId id, double normalized) noexcept;
double plainToNormalized(ParamId id, double plain) noexcept;

// PitchBend の実値(0〜1)を Synth::setBend の値(-1〜+1)にする。
double pitchBendToBipolar(double plain) noexcept;

// Arp Sync の番号 → 四分音符を 1 とした長さ。範囲外の番号は丸める。
double arpSyncQuarters(int index) noexcept;

// 以下はメモリを確保しうるので、オーディオスレッドから呼ばない。
// 文字列は UTF-8(Bend Range の表示に ± を含む)。
// withUnit = false は、数値の入力欄に最初に入れる文字(Bend Range の ± も付けない)。
std::string plainToText(ParamId id, double plain, bool withUnit = true);
// 読み方は DESIGN §6.6。範囲外は丸める。読めなければ false を返し plain を変えない。
bool textToPlain(ParamId id, std::string_view utf8, double& plain);

}  // namespace rpf
