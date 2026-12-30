#include "rpf/tones.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdlib>
#include <iterator>
#include <system_error>
#include <vector>

#include "attenuation.h"
#include "half_width.h"

namespace rpf {

namespace {

struct Preset {
    const char* name;
    const Tone* tone;
};

// 用意した音色の値(DESIGN §8.5)。全部自作。公開後は変えない。1 番の E.Piano は kInitialTone。
// 1 行がオペレーター 1 つ: AR DR SR RR SL TL KS ML DT(3 が 0)SSG-EG。1 行めの 2 つは ALG と FB。
constexpr Tone kSynthBass{{2, 6,
      31, 13, 0, 9, 4, 31, 1, 1, 3, 0,  //
      31, 17, 0, 9, 5, 40, 1, 3, 3, 0,  //
      31, 14, 0, 9, 4, 27, 1, 1, 3, 0,  //
      31, 9, 3, 10, 2, 2, 1, 1, 3, 0},
     {0, 0, 0, 0}};
constexpr Tone kSlapBass{{2, 5,
      31, 19, 0, 9, 9, 16, 1, 8, 3, 0,  //
      31, 13, 4, 9, 5, 28, 0, 3, 3, 0,  //
      31, 11, 3, 9, 3, 24, 1, 1, 3, 0,  //
      31, 9, 5, 10, 2, 1, 1, 1, 3, 0},
     {0, 0, 0, 0}};
constexpr Tone kBrass{{4, 6,
      15, 9, 0, 8, 2, 22, 0, 1, 3, 0,  //
      18, 8, 0, 8, 1, 6, 0, 1, 3, 0,  //
      14, 9, 0, 8, 2, 26, 0, 1, 4, 0,  //
      17, 8, 0, 8, 1, 8, 0, 1, 2, 0},
     {0, 0, 0, 0}};
constexpr Tone kStrings{{4, 5,
      14, 6, 0, 5, 1, 33, 0, 1, 5, 0,  //
      11, 6, 0, 6, 1, 8, 0, 1, 5, 0,  //
      13, 6, 0, 5, 1, 36, 0, 2, 1, 0,  //
      11, 6, 0, 6, 1, 8, 0, 1, 1, 0},
     {0, 0, 0, 0}};
constexpr Tone kLeadSaw{{0, 7,
      31, 0, 0, 10, 0, 34, 0, 1, 3, 0,  //
      31, 0, 0, 10, 0, 42, 0, 1, 3, 0,  //
      31, 8, 0, 10, 1, 30, 0, 1, 3, 0,  //
      28, 8, 0, 10, 1, 3, 0, 1, 3, 0},
     {0, 0, 0, 0}};
constexpr Tone kLeadSquare{{4, 0,
      31, 0, 0, 10, 0, 31, 0, 2, 3, 0,  //
      29, 6, 0, 10, 1, 10, 0, 1, 3, 0,  //
      31, 0, 0, 10, 0, 36, 0, 2, 3, 0,  //
      29, 6, 0, 10, 1, 11, 0, 1, 4, 0},
     {0, 0, 0, 0}};
constexpr Tone kOrgan{{7, 3,
      31, 0, 0, 11, 0, 7, 0, 1, 3, 0,  //
      31, 0, 0, 11, 0, 13, 0, 2, 3, 0,  //
      31, 0, 0, 11, 0, 16, 0, 3, 3, 0,  //
      31, 0, 0, 11, 0, 24, 0, 8, 3, 0},
     {0, 0, 0, 0}};
constexpr Tone kBell{{4, 0,
      31, 6, 3, 5, 3, 36, 0, 7, 3, 0,  //
      31, 7, 4, 5, 2, 8, 1, 2, 3, 0,  //
      31, 5, 3, 5, 3, 34, 0, 5, 3, 0,  //
      31, 6, 3, 5, 2, 4, 1, 1, 3, 0},
     {0, 0, 0, 0}};
constexpr Tone kMarimba{{4, 0,
      31, 20, 0, 9, 15, 36, 1, 4, 3, 0,  //
      31, 12, 11, 7, 5, 1, 1, 1, 3, 0,  //
      31, 22, 0, 9, 15, 34, 1, 10, 3, 0,  //
      31, 18, 0, 9, 15, 16, 1, 4, 3, 0},
     {0, 0, 0, 0}};
constexpr Tone kClav{{2, 6,
      31, 10, 3, 10, 3, 34, 1, 4, 3, 0,  //
      31, 12, 4, 10, 4, 32, 1, 3, 3, 0,  //
      31, 9, 3, 10, 2, 25, 1, 1, 3, 0,  //
      31, 9, 7, 11, 2, 2, 1, 1, 3, 0},
     {0, 0, 0, 0}};
constexpr Tone kHarpsichord{{3, 5,
      31, 9, 2, 9, 2, 36, 1, 5, 3, 0,  //
      31, 8, 2, 9, 1, 28, 0, 1, 3, 0,  //
      31, 9, 2, 9, 2, 31, 1, 7, 3, 0,  //
      31, 9, 6, 10, 2, 2, 1, 1, 3, 0},
     {0, 0, 0, 0}};
constexpr Tone kFlute{{4, 7,
      31, 0, 0, 8, 0, 4, 0, 11, 3, 0,  //
      17, 13, 0, 9, 6, 36, 0, 1, 3, 0,  //
      18, 0, 0, 8, 0, 46, 0, 1, 3, 0,  //
      15, 5, 0, 8, 1, 1, 0, 1, 3, 0},
     {0, 0, 0, 0}};
constexpr Tone kPluck{{2, 3,
      31, 15, 5, 9, 5, 32, 1, 2, 3, 0,  //
      31, 17, 3, 9, 6, 34, 1, 5, 3, 0,  //
      31, 14, 4, 9, 4, 26, 1, 1, 3, 0,  //
      31, 12, 10, 9, 4, 0, 1, 1, 3, 0},
     {0, 0, 0, 0}};
constexpr Tone kMandolin{{4, 3,
      31, 16, 16, 9, 15, 30, 0, 3, 3, 1,  //
      31, 16, 16, 9, 15, 4, 0, 1, 3, 1,  //
      31, 16, 16, 9, 15, 36, 0, 5, 3, 1,  //
      31, 16, 16, 9, 15, 9, 0, 2, 3, 1},
     {0, 0, 0, 0}};
constexpr Tone kSine{{7, 0,
      31, 0, 0, 8, 0, 2, 0, 1, 3, 0,  //
      31, 0, 0, 8, 0, 127, 0, 1, 3, 0,  //
      31, 0, 0, 8, 0, 127, 0, 1, 3, 0,  //
      31, 0, 0, 8, 0, 127, 0, 1, 3, 0},
     {0, 0, 0, 0}};
constexpr Tone kTrumpet{{2, 5,
      18, 8, 0, 9, 1, 36, 0, 1, 3, 0,  //
      16, 8, 0, 9, 2, 36, 0, 1, 3, 0,  //
      15, 9, 0, 9, 2, 24, 0, 1, 3, 0,  //
      18, 7, 0, 9, 1, 1, 0, 1, 3, 0},
     {0, 0, 0, 0}};
constexpr Tone kVibraphone{{4, 0,
      31, 12, 0, 6, 15, 48, 0, 4, 3, 0,  //
      31, 6, 5, 6, 2, 3, 1, 1, 3, 0,  //
      31, 20, 0, 8, 15, 38, 1, 6, 3, 0,  //
      31, 11, 8, 7, 4, 18, 1, 4, 3, 0},
     {0, 0, 0, 0}};
constexpr Tone kGlocken{{4, 0,
      31, 14, 4, 6, 5, 44, 0, 5, 3, 0,  //
      31, 8, 6, 5, 2, 3, 1, 1, 3, 0,  //
      31, 18, 0, 6, 15, 34, 0, 10, 3, 0,  //
      31, 10, 8, 6, 3, 14, 1, 3, 3, 0},
     {0, 0, 0, 0}};
constexpr Tone kKoto{{4, 3,
      31, 13, 4, 7, 4, 27, 1, 3, 3, 0,  //
      31, 8, 6, 7, 3, 2, 1, 1, 3, 0,  //
      31, 18, 0, 7, 9, 26, 1, 7, 3, 0,  //
      31, 12, 8, 7, 4, 16, 1, 2, 3, 0},
     {0, 0, 0, 0}};
constexpr Tone kSteelDrum{{4, 2,
      31, 10, 4, 8, 3, 36, 1, 1, 3, 0,  //
      31, 10, 8, 7, 3, 4, 1, 1, 3, 0,  //
      31, 12, 5, 8, 4, 34, 1, 3, 3, 0,  //
      22, 11, 9, 7, 2, 9, 1, 2, 4, 0},
     {0, 0, 0, 0}};
constexpr Tone kMusicBox{{4, 0,
      31, 10, 0, 5, 15, 50, 0, 2, 3, 0,  //
      31, 9, 6, 5, 3, 2, 1, 1, 3, 0,  //
      31, 20, 0, 6, 15, 30, 1, 9, 3, 0,  //
      31, 17, 0, 6, 15, 14, 1, 6, 3, 0},
     {0, 0, 0, 0}};
constexpr Tone kGuitar{{2, 4,
      31, 15, 3, 8, 5, 37, 1, 2, 3, 0,  //
      31, 14, 4, 8, 4, 38, 1, 3, 3, 0,  //
      31, 10, 4, 8, 3, 31, 1, 1, 3, 0,  //
      31, 8, 6, 8, 2, 1, 1, 1, 3, 0},
     {0, 0, 0, 0}};
constexpr Tone kHarmonica{{4, 5,
      20, 4, 0, 9, 1, 28, 0, 2, 5, 0,  //
      18, 5, 0, 9, 1, 7, 0, 1, 4, 0,  //
      20, 4, 0, 9, 1, 24, 0, 1, 2, 0,  //
      18, 5, 0, 9, 1, 10, 0, 2, 2, 0},
     {0, 0, 0, 0}};
constexpr Tone kOboe{{4, 3,
      22, 5, 0, 9, 1, 30, 0, 1, 3, 0,  //
      18, 5, 0, 9, 1, 7, 0, 4, 3, 0,  //
      22, 5, 0, 9, 1, 36, 0, 1, 3, 0,  //
      18, 5, 0, 9, 1, 7, 0, 1, 3, 0},
     {0, 0, 0, 0}};
constexpr Tone kPipeOrgan{{5, 4,
      20, 0, 0, 7, 0, 42, 0, 1, 3, 0,  //
      17, 0, 0, 7, 0, 6, 0, 1, 4, 0,  //
      17, 0, 0, 7, 0, 14, 0, 2, 2, 0,  //
      18, 0, 0, 7, 0, 17, 0, 4, 3, 0},
     {0, 0, 0, 0}};
constexpr Tone kTimpani{{4, 7,
      31, 0, 0, 9, 0, 2, 0, 9, 3, 0,  //
      31, 18, 0, 9, 15, 12, 0, 1, 3, 0,  //
      31, 8, 3, 6, 3, 43, 0, 0, 3, 0,  //
      31, 9, 6, 6, 2, 1, 0, 1, 3, 0},
     {0, 0, 0, 0}};
constexpr Tone kUfo{{4, 0,
      31, 0, 0, 9, 0, 50, 0, 4, 3, 0,  //
      31, 14, 14, 9, 15, 4, 0, 4, 3, 3,  //
      31, 0, 0, 9, 0, 50, 0, 5, 3, 0,  //
      31, 14, 14, 9, 15, 5, 0, 5, 3, 7},
     {0, 0, 0, 0}};
constexpr Tone kLaser{{4, 2,
      31, 13, 8, 9, 8, 2, 0, 1, 3, 0,  //
      31, 9, 10, 10, 2, 6, 0, 1, 3, 0,  //
      31, 12, 8, 9, 8, 6, 0, 2, 4, 0,  //
      31, 9, 10, 10, 2, 8, 0, 2, 3, 0},
     {0, 0, 0, 0}};
constexpr Tone kMushi{{4, 0,
      31, 0, 0, 9, 0, 127, 0, 1, 3, 0,  //
      31, 20, 20, 9, 15, 4, 0, 8, 4, 3,  //
      31, 0, 0, 9, 0, 127, 0, 1, 3, 0,  //
      31, 19, 19, 9, 15, 7, 0, 8, 2, 3},
     {0, 0, 0, 0}};
constexpr Tone kTrain{{4, 7,
      31, 0, 0, 9, 0, 0, 0, 15, 3, 0,  //
      31, 13, 13, 9, 15, 10, 0, 2, 3, 1,  //
      31, 15, 15, 9, 15, 32, 0, 3, 3, 1,  //
      31, 15, 15, 9, 15, 3, 0, 2, 3, 1},
     {0, 0, 0, 0}};
constexpr Tone kRainDrop{{4, 0,
      31, 0, 0, 10, 0, 127, 0, 1, 3, 0,  //
      31, 16, 0, 8, 15, 3, 0, 1, 3, 0,  //
      31, 0, 0, 10, 0, 127, 0, 1, 3, 0,  //
      17, 16, 0, 8, 15, 6, 0, 4, 3, 0},
     {0, 0, 0, 0}};

// 番号の順。
constexpr std::array<Preset, 32> kPresets{{
    {"E.Piano", &kInitialTone},
    {"Synth Bass", &kSynthBass},
    {"Slap Bass", &kSlapBass},
    {"Brass", &kBrass},
    {"Strings", &kStrings},
    {"Lead Saw", &kLeadSaw},
    {"Lead Square", &kLeadSquare},
    {"Organ", &kOrgan},
    {"Bell", &kBell},
    {"Marimba", &kMarimba},
    {"Clav", &kClav},
    {"Harpsichord", &kHarpsichord},
    {"Flute", &kFlute},
    {"Pluck", &kPluck},
    {"Mandolin", &kMandolin},
    {"Sine", &kSine},
    {"Trumpet", &kTrumpet},
    {"Vibraphone", &kVibraphone},
    {"Glocken", &kGlocken},
    {"Koto", &kKoto},
    {"Steel Drum", &kSteelDrum},
    {"Music Box", &kMusicBox},
    {"Guitar", &kGuitar},
    {"Harmonica", &kHarmonica},
    {"Oboe", &kOboe},
    {"Pipe Organ", &kPipeOrgan},
    {"Timpani", &kTimpani},
    {"UFO", &kUfo},
    {"Laser", &kLaser},
    {"Mushi", &kMushi},
    {"Train", &kTrain},
    {"Rain Drop", &kRainDrop},
}};

const Preset* findPreset(int number) noexcept {
    const bool exists = number >= 0 && number < static_cast<int>(kPresets.size());
    return exists ? &kPresets[static_cast<std::size_t>(number)] : nullptr;
}

// つまみ k(-range〜+range)で、値を端へ寄せる。右(+)が長い側。どちらも、もう端の外なら動かさない。
int pull(int value, int k, int range, int longEnd, int shortEnd) noexcept {
    // レートはどれも、値が小さいほど長い
    if (k > 0 && value <= longEnd) return value;
    if (k < 0 && value >= shortEnd) return value;
    const int distance = ((k > 0 ? longEnd : shortEnd) - value) * std::abs(k);
    const int half = distance >= 0 ? range : -range;
    return value + (2 * distance + half) / (2 * range);  // 0 から遠い側への四捨五入
}

// 端の値は DESIGN §4.2。公開後は変えない。0 は「動かない」という別の意味なので触らない。
int pullAttack(int ar, int k) noexcept { return ar == 0 ? 0 : pull(ar, k, 31, 6, 31); }
int pullDecay(int rate, int k) noexcept { return rate == 0 ? 0 : pull(rate, k, 31, 4, 24); }
int pullRelease(int rr, int k) noexcept { return pull(rr, k, 15, 4, 15); }

// 音色定義の 1 行ぶんの並び。Tone の並びから、最後の SSG-EG を除いたもの。
constexpr int kTextOpParams = 9;
constexpr int kTextOpMax[kTextOpParams] = {31, 31, 31, 15, 15, 127, 3, 15, 3};

constexpr std::string_view kSsgEgTag = ";ssg-eg";
constexpr std::string_view kSlotTag = ";slot-dt";

// 符号を含めて 3 桁。
std::string threeDigits(int value) {
    const std::string digits = std::to_string(std::abs(value));
    const std::size_t width = value < 0 ? 2 : 3;
    return (value < 0 ? "-" : "") + std::string(width - std::min(width, digits.size()), '0') + digits;
}

struct Number {
    int value;
    bool hasSign;
};

// [+-]数字列 だけを読む。
bool parseInteger(std::string_view text, Number& number) noexcept {
    number.hasSign = !text.empty() && (text.front() == '+' || text.front() == '-');
    const bool isNegative = number.hasSign && text.front() == '-';
    if (number.hasSign) text.remove_prefix(1);
    if (text.empty() || text.find_first_not_of("0123456789") != std::string_view::npos) return false;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), number.value);
    if (result.ec != std::errc()) return false;
    if (isNegative) number.value = -number.value;
    return true;
}

bool isSpace(char c) noexcept { return c == ' ' || c == '\t' || c == ',' || c == '@'; }

std::vector<std::string_view> split(std::string_view line) {
    std::vector<std::string_view> words;
    for (std::size_t i = 0; i < line.size();) {
        if (isSpace(line[i])) {
            ++i;
            continue;
        }
        std::size_t end = i;
        while (end < line.size() && !isSpace(line[end])) ++end;
        words.push_back(line.substr(i, end - i));
        i = end;
    }
    return words;
}

bool readSsgEg(const std::vector<std::string_view>& words, Tone& tone) noexcept {
    if (words.size() != 1 + kNumOps) return false;
    for (int op = 0; op < kNumOps; ++op) {
        const std::string_view word = words[static_cast<std::size_t>(op + 1)];
        Number n{};
        if (word != "off") {
            if (!parseInteger(word, n) || n.value < 0 || n.value > 7) return false;
            ++n.value;
        }
        tone.v[toneIndex(op, OpParam::SsgEg)] = static_cast<std::uint8_t>(n.value);
    }
    return true;
}

bool readSlotDetune(const std::vector<std::string_view>& words, Tone& tone) noexcept {
    if (words.size() != 1 + kNumOps) return false;
    for (int op = 0; op < kNumOps; ++op) {
        Number n{};
        if (!parseInteger(words[static_cast<std::size_t>(op + 1)], n) || n.value < -255 || n.value > 255) return false;
        tone.slotDetune[op] = static_cast<std::int16_t>(n.value);
    }
    return true;
}

// 符号の無い DT は、原典のレジスタの書き方として読む: 4 は 0 と同じ、5〜7 は -1〜-3
bool readDt(Number n, int& dt) noexcept {
    dt = n.value;
    if (!n.hasSign && dt >= 4 && dt <= 7) dt = 4 - dt;
    return dt >= -3 && dt <= 3;
}

}  // namespace

std::string toneName(int number) {
    if (const Preset* preset = findPreset(number)) return preset->name;
    if (number < kFirstUserTone || number >= kNumTones) return "---";
    const int user = number - kFirstUserTone + 1;
    return (user < 10 ? "U0" : "U") + std::to_string(user);
}

const Tone* presetTone(int number) noexcept {
    const Preset* preset = findPreset(number);
    return preset ? preset->tone : nullptr;
}

bool isCarrier(int alg, int op) noexcept {
    // 下のビットがオペレーター 1
    constexpr int kCarriers[8] = {0b1000, 0b1000, 0b1000, 0b1000, 0b1010, 0b1110, 0b1110, 0b1111};
    return (kCarriers[alg] >> op & 1) != 0;
}

Tone effectiveTone(const Tone& tone, const ToneKnobs& knobs) noexcept {
    Tone out = tone;
    for (int op = 0; op < kNumOps; ++op) {
        const auto apply = [&](OpParam p, auto&& change) {
            std::uint8_t& v = out.v[toneIndex(op, p)];
            v = static_cast<std::uint8_t>(change(static_cast<int>(v)));
        };
        if (isCarrier(tone.v[kToneAlg], op)) {
            apply(OpParam::Ar, [&](int v) { return pullAttack(v, knobs.attack); });
            apply(OpParam::Dr, [&](int v) { return pullDecay(v, knobs.decay); });
            apply(OpParam::Sr, [&](int v) { return pullDecay(v, knobs.decay); });
            apply(OpParam::Rr, [&](int v) { return pullRelease(v, knobs.release); });
        } else {
            apply(OpParam::Tl, [&](int v) { return std::clamp(v - knobs.brightness, 0, 127); });
        }
    }
    return out;
}

int tlAtVolume(int tl, int volume) noexcept { return std::min(tl + volumeAttenuation(volume), 127); }

std::string toneToText(int number, const Tone& tone) {
    std::string text = "; Retro-PC-FM tone\n; NM ALG FB\n@" + threeDigits(number + 1) + " " +
                       threeDigits(tone.v[kToneAlg]) + " " + threeDigits(tone.v[kToneFb]) +
                       "\n;  AR  DR  SR  RR  SL  TL  KS  ML  DT AMS\n";
    for (int op = 0; op < kNumOps; ++op) {
        text += " ";
        for (int i = 0; i < kTextOpParams; ++i) {
            const OpParam p = static_cast<OpParam>(i);
            const int value = tone.v[toneIndex(op, p)];
            text += " " + threeDigits(p == OpParam::Dt ? value - 3 : value);
        }
        text += " 000\n";  // AMS。このチップには無い
    }
    // 原典の音色定義に無いものは、コメントの行にする
    text += ";SSG-EG";
    for (int op = 0; op < kNumOps; ++op) {
        const int value = tone.v[toneIndex(op, OpParam::SsgEg)];
        text += value == 0 ? " off" : " " + std::to_string(value - 1);
    }
    text += "\n";
    if (std::any_of(std::begin(tone.slotDetune), std::end(tone.slotDetune), [](int d) { return d != 0; })) {
        text += ";SLOT-DT";
        for (int d : tone.slotDetune) text += " " + std::to_string(d);
        text += "\n";
    }
    return text;
}

bool textToTone(std::string_view utf8, Tone& tone) {
    std::string text = toHalfWidth(utf8);
    for (char& c : text) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }

    Tone read{};
    std::vector<Number> numbers;
    for (std::size_t begin = 0; begin < text.size();) {
        const std::size_t end = std::min(text.find_first_of("\r\n", begin), text.size());
        std::string line = text.substr(begin, end - begin);
        begin = end + 1;

        const std::vector<std::string_view> words = split(line);
        if (!words.empty() && words[0] == kSsgEgTag && !readSsgEg(words, read)) return false;
        if (!words.empty() && words[0] == kSlotTag && !readSlotDetune(words, read)) return false;

        line.erase(std::min(line.find(';'), line.size()));
        // = からタブまでは音色名
        for (std::size_t name; (name = line.find('=')) != std::string::npos;) {
            line.erase(name, std::min(line.find('\t', name), line.size()) - name);
        }
        for (std::string_view word : split(line)) {
            Number n{};
            if (!parseInteger(word, n)) return false;
            numbers.push_back(n);
        }
    }

    // 頭の番号と、行の終わりの AMS は、あれば捨てる
    const std::size_t count = numbers.size();
    if (count != 38 && count != 39 && count != 42 && count != 43) return false;
    const bool hasAms = count >= 42;
    auto next = numbers.begin() + (count == 39 || count == 43 ? 1 : 0);

    for (int index : {kToneAlg, kToneFb}) {
        const int value = (next++)->value;
        if (value < 0 || value > 7) return false;
        read.v[index] = static_cast<std::uint8_t>(value);
    }
    for (int op = 0; op < kNumOps; ++op) {
        for (int i = 0; i < kTextOpParams; ++i) {
            const Number n = *next++;
            const OpParam p = static_cast<OpParam>(i);
            int value = n.value;
            if (p == OpParam::Dt) {
                if (!readDt(n, value)) return false;
                value += 3;
            } else if (value < 0 || value > kTextOpMax[i]) {
                return false;
            }
            read.v[toneIndex(op, p)] = static_cast<std::uint8_t>(value);
        }
        if (hasAms) ++next;
    }
    tone = read;
    return true;
}

}  // namespace rpf
