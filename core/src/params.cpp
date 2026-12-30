#include "rpf/params.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <system_error>

#include "half_width.h"
#include "rpf/tones.h"

namespace rpf {

namespace {

constexpr ParamCurve kLin = ParamCurve::Linear;
constexpr ParamCurve kExp = ParamCurve::Exponential;
constexpr ParamCurve kSqr = ParamCurve::Square;
constexpr ParamCurve kCub = ParamCurve::Cubic;

constexpr ParamId local(TrackParam p) noexcept { return static_cast<ParamId>(p); }

// 表の元になる行。トラックのものは、ID と名前を buildTable で仕上げる。
struct Row {
    ParamId id;
    const char* name;
    const char* unit;
    double minPlain;
    double maxPlain;
    double defaultPlain;
    int stepCount;
    ParamCurve curve;
    int decimals;
    bool isList;
    bool isSaved;
};

constexpr Row kGlobalRows[] = {
    {ParamId::Mode, "Mode", "", 0, 1, 0, 1, kLin, 0, true, true},
    {ParamId::ArpMode, "Arp Mode", "", 0, 1, 1, 1, kLin, 0, true, true},
    {ParamId::ArpTime, "Arp Time", "ms", 1, 200, 20, 0, kExp, 1, false, true},
    {ParamId::ArpSync, "Arp Sync", "", 0, 12, 8, 12, kLin, 0, true, true},
    {ParamId::ArpOrder, "Arp Order", "", 0, 1, 0, 1, kLin, 0, true, true},
    {ParamId::BendRange, "Bend Range", "st", 0, 24, 2, 24, kLin, 0, false, true},
    {ParamId::VolumeSteps, "Volume Steps", "", 0, 1, 0, 1, kLin, 0, true, true},
    {ParamId::Velocity, "Velocity", "", 0, 1, 1, 1, kLin, 0, true, true},
    {ParamId::EchoTime, "Echo Time", "ms", 50, 2000, 400, 0, kExp, 1, false, true},
    {ParamId::EchoEnd, "Echo End", "", 0, 1, 0, 1, kLin, 0, true, true},
    {ParamId::PitchBend1, "T1 Pitch Bend", "", 0, 1, 0.5, 0, kLin, 2, false, false},
    {ParamId::PitchBend2, "T2 Pitch Bend", "", 0, 1, 0.5, 0, kLin, 2, false, false},
    {ParamId::PitchBend3, "T3 Pitch Bend", "", 0, 1, 0.5, 0, kLin, 2, false, false},
    {ParamId::PitchBendOthers, "Pitch Bend Others", "", 0, 1, 0.5, 0, kLin, 2, false, false},
};

constexpr Row kTrackRows[] = {
    {local(TrackParam::Volume), "Volume", "", 0, 127, 127, 127, kLin, 0, false, true},
    {local(TrackParam::Brightness), "Brightness", "", -32, 32, 0, 64, kLin, 0, false, true},
    {local(TrackParam::Attack), "Attack", "", -31, 31, 0, 62, kLin, 0, false, true},
    {local(TrackParam::Decay), "Decay", "", -31, 31, 0, 62, kLin, 0, false, true},
    {local(TrackParam::Release), "Release", "", -15, 15, 0, 30, kLin, 0, false, true},
    {local(TrackParam::Vib), "Vib", "", 0, 1, 0, 1, kLin, 0, true, true},
    {local(TrackParam::VibDelay), "Vib Delay", "ms", 0, 2000, 300, 0, kCub, 1, false, true},
    {local(TrackParam::VibRate), "Vib Rate", "Hz", 0.1, 20, 6, 0, kExp, 2, false, true},
    {local(TrackParam::VibDepth), "Vib Depth", "ct", 0, 200, 20, 0, kSqr, 1, false, true},
    {local(TrackParam::DetuneSw), "Detune Sw", "", 0, 1, 0, 1, kLin, 0, true, true},
    {local(TrackParam::Detune), "Detune", "", -64, 64, 2, 128, kLin, 0, false, true},
    {local(TrackParam::Arp), "Arp", "", 0, 1, 0, 1, kLin, 0, true, true},
    {local(TrackParam::Program), "Program", "", 0, 127, 0, 127, kLin, 0, true, true},
    {local(TrackParam::Echo), "Echo", "", 0, 1, 0, 1, kLin, 0, true, true},
    {local(TrackParam::EchoLevel), "Echo Level", "", -15, 0, -4, 0, kLin, 1, false, true},
    {local(TrackParam::Alg), "ALG", "", 0, 7, kInitialTone.v[kToneAlg], 7, kLin, 0, false, true},
    {local(TrackParam::Fb), "FB", "", 0, 7, kInitialTone.v[kToneFb], 7, kLin, 0, false, true},
};

// OpParam の順。初期値は初期の音色から取る。
constexpr Row kOpRows[kNumOpParams] = {
    {{}, "AR", "", 0, 31, 0, 31, kLin, 0, false, true},
    {{}, "DR", "", 0, 31, 0, 31, kLin, 0, false, true},
    {{}, "SR", "", 0, 31, 0, 31, kLin, 0, false, true},
    {{}, "RR", "", 0, 15, 0, 15, kLin, 0, false, true},
    {{}, "SL", "", 0, 15, 0, 15, kLin, 0, false, true},
    {{}, "TL", "", 0, 127, 0, 127, kLin, 0, false, true},
    {{}, "KS", "", 0, 3, 0, 3, kLin, 0, false, true},
    {{}, "ML", "", 0, 15, 0, 15, kLin, 0, false, true},
    {{}, "DT", "", -3, 3, 0, 6, kLin, 0, false, true},
    {{}, "SSG-EG", "", 0, 8, 0, 8, kLin, 0, true, true},
};

constexpr Row kSlotDetuneRow{{}, "T3 FM3 Slot Detune ", "", -255, 255, 0, 510, kLin, 0, false, true};

// 名前を 1 文字ずつ組み立てる。長すぎれば、定数式にならずコンパイルが止まる。
struct NameWriter {
    ParamInfo& p;
    std::size_t length = 0;

    constexpr void put(char c) { p.name[length++] = c; }
    constexpr void put(const char* text) {
        while (*text != '\0') put(*text++);
    }
    constexpr void putNumber(int n) { put(static_cast<char>('0' + n)); }
};

// 名前のほかを写す。ParamInfo の行を丸ごと写す形にすると、MSVC では名前の配列が短いまま写り、書き足せない。
constexpr NameWriter fill(ParamInfo& p, const Row& row, ParamId id) {
    p.id = id;
    p.unit = row.unit;
    p.minPlain = row.minPlain;
    p.maxPlain = row.maxPlain;
    p.defaultPlain = row.defaultPlain;
    p.stepCount = row.stepCount;
    p.curve = row.curve;
    p.decimals = row.decimals;
    p.isList = row.isList;
    p.isSaved = row.isSaved;
    return NameWriter{p};
}

constexpr std::array<ParamInfo, kParamCount> buildTable() {
    std::array<ParamInfo, kParamCount> table{};
    std::size_t n = 0;
    for (const Row& row : kGlobalRows) fill(table[n++], row, row.id).put(row.name);
    for (int t = 0; t < kNumTracks; ++t) {
        for (const Row& row : kTrackRows) {
            NameWriter name = fill(table[n++], row, trackParam(t, static_cast<TrackParam>(row.id)));
            name.put('T');
            name.putNumber(t + 1);
            name.put(' ');
            name.put(row.name);
        }
        for (int op = 0; op < kNumOps; ++op) {
            for (int i = 0; i < kNumOpParams; ++i) {
                const OpParam which = static_cast<OpParam>(i);
                ParamInfo& p = table[n++];
                NameWriter name = fill(p, kOpRows[i], opParam(t, op, which));
                name.put('T');
                name.putNumber(t + 1);
                name.put(" Op");
                name.putNumber(op + 1);
                name.put(' ');
                name.put(kOpRows[i].name);
                // Tone は DT を 0 からの数で持つ。ほかは最小が 0 なので、そのまま。
                p.defaultPlain = p.minPlain + kInitialTone.v[toneIndex(op, which)];
            }
        }
    }
    for (int op = 0; op < kNumOps; ++op) {
        NameWriter name = fill(table[n++], kSlotDetuneRow, slotDetuneParam(op));
        name.put(kSlotDetuneRow.name);
        name.putNumber(op + 1);
    }
    return table;
}

constexpr std::array<ParamInfo, kParamCount> kTable = buildTable();

struct SyncValue {
    const char* name;
    double quarters;
};

constexpr std::array<SyncValue, 13> kSync{{
    {"1/4", 1.0},
    {"1/8", 1.0 / 2},
    {"1/8T", 1.0 / 3},
    {"1/16", 1.0 / 4},
    {"1/16T", 1.0 / 6},
    {"1/32", 1.0 / 8},
    {"1/32T", 1.0 / 12},
    {"1/64", 1.0 / 16},
    {"1/64T", 1.0 / 24},
    {"1/128", 1.0 / 32},
    {"1/128T", 1.0 / 48},
    {"1/256", 1.0 / 64},
    {"1/256T", 1.0 / 96},
}};

constexpr std::array<const char*, 9> kSsgEg{{"Off", "0", "1", "2", "3", "4", "5", "6", "7"}};

constexpr std::string_view kPlusMinus = "\xC2\xB1";  // UTF-8 の ±

bool isTrackParam(ParamId id, TrackParam p) noexcept {
    const std::uint32_t raw = static_cast<std::uint32_t>(id);
    return raw >= 1000 && raw % 1000 == static_cast<std::uint32_t>(p);
}

// 表にある ID だけを渡す。
bool isOpParam(ParamId id, OpParam p) noexcept {
    const std::uint32_t number = static_cast<std::uint32_t>(id) % 1000;
    return static_cast<std::uint32_t>(id) >= 1000 && number >= 200 && number < 280 &&
           number % 20 == static_cast<std::uint32_t>(p);
}

bool isPitchBend(ParamId id) noexcept { return id >= ParamId::PitchBend1 && id <= ParamId::PitchBendOthers; }

// Program 以外の選択肢。
const char* choiceName(ParamId id, int index) noexcept {
    if (isOpParam(id, OpParam::SsgEg)) return kSsgEg[static_cast<std::size_t>(index)];
    switch (id) {
        case ParamId::Mode: return index == 0 ? "Track" : "Poly";
        case ParamId::ArpMode: return index == 0 ? "Time" : "Sync";
        case ParamId::ArpSync: return kSync[static_cast<std::size_t>(index)].name;
        case ParamId::ArpOrder: return index == 0 ? "Low First" : "Press Order";
        case ParamId::VolumeSteps: return index == 0 ? "16 Steps" : "Smooth";
        case ParamId::EchoEnd: return index == 0 ? "Time" : "Next Note";
        default: return index == 0 ? "Off" : "On";
    }
}

double clampTo(const ParamInfo& p, double plain) noexcept {
    if (std::isnan(plain)) return p.defaultPlain;
    const double v = std::clamp(plain, p.minPlain, p.maxPlain);
    return p.stepCount > 0 ? std::floor(v + 0.5) : v;
}

// ホストのロケールで小数点が変わらないよう、printf と strtod は使わない。
// 丸めて 0 になる負の値に - を付けない。
std::string formatFixed(double value, int decimals) {
    std::array<char, 32> buffer{};
    const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), std::fabs(value),
                                      std::chars_format::fixed, decimals);
    const std::string magnitude(buffer.data(), result.ptr);
    const bool isZero = magnitude.find_first_not_of("0.") == std::string::npos;
    return value < 0.0 && !isZero ? "-" + magnitude : magnitude;
}

char lower(char c) noexcept { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(),
                      [](char x, char y) { return lower(x) == lower(y); });
}

std::string_view trim(std::string_view s) noexcept {
    const std::size_t first = s.find_first_not_of(" \t");
    if (first == std::string_view::npos) return {};
    return s.substr(first, s.find_last_not_of(" \t") - first + 1);
}

// 全角とマイナスに見える文字を半角に揃え、空白を捨て、英字を小文字にする。
std::string simplify(std::string_view utf8) {
    std::string out;
    for (char c : toHalfWidth(utf8)) {
        if (c != ' ' && c != '\t') out += lower(c);
    }
    return out;
}

// [+-](数字列[.数字列] | .数字列) だけを読む。from_chars は指数表記や inf も読むので、先に形を確かめる。
bool parseNumber(std::string_view text, double& value) noexcept {
    double sign = 1.0;
    if (!text.empty() && (text.front() == '+' || text.front() == '-')) {
        sign = text.front() == '-' ? -1.0 : 1.0;
        text.remove_prefix(1);
    }
    const std::size_t point = std::min(text.find('.'), text.size());
    const std::string_view whole = text.substr(0, point);
    const std::string_view fraction = text.substr(std::min(point + 1, text.size()));
    const auto isDigits = [](std::string_view s) {
        return s.find_first_not_of("0123456789") == std::string_view::npos;
    };
    if ((whole.empty() && fraction.empty()) || !isDigits(whole) || !isDigits(fraction)) return false;
    double v = 0.0;
    const auto result =
        std::from_chars(text.data(), text.data() + text.size(), v, std::chars_format::fixed);
    if (result.ec == std::errc::result_out_of_range) {
        // 型からはみ出すのは、大きすぎる時と、0 に近すぎる時
        const bool isHuge = whole.find_first_not_of('0') != std::string_view::npos;
        v = isHuge ? std::numeric_limits<double>::infinity() : 0.0;
    }
    value = sign * v;
    return true;
}

// 頭の番号 1〜128 か、名前で読む。番号があれば名前は見ない。
// 違う音色を黙って選ばないよう、範囲外の番号は端に寄せない。
bool parseProgram(std::string_view text, double& plain) {
    const std::size_t digits = std::min(text.find_first_not_of("0123456789"), text.size());
    if (digits > 0) {
        if (digits < text.size() && text[digits] != ' ' && text[digits] != '\t') return false;
        int number = 0;
        const auto result = std::from_chars(text.data(), text.data() + digits, number);
        if (result.ec != std::errc() || number < 1 || number > kNumTones) return false;
        plain = number - 1;
        return true;
    }
    const std::string empty = toneName(-1);
    for (int i = 0; i < kNumTones; ++i) {
        const std::string name = toneName(i);
        if (name != empty && equalsIgnoreCase(text, name)) {
            plain = i;
            return true;
        }
    }
    return false;
}

}  // namespace

const std::array<ParamInfo, kParamCount>& paramTable() noexcept { return kTable; }

const ParamInfo* findParam(std::uint32_t id) noexcept {
    const auto found = std::lower_bound(
        kTable.begin(), kTable.end(), id,
        [](const ParamInfo& p, std::uint32_t wanted) { return static_cast<std::uint32_t>(p.id) < wanted; });
    return found != kTable.end() && static_cast<std::uint32_t>(found->id) == id ? &*found : nullptr;
}

double clampPlain(ParamId id, double plain) noexcept {
    const ParamInfo* p = findParam(id);
    return p ? clampTo(*p, plain) : 0.0;
}

double normalizedToPlain(ParamId id, double normalized) noexcept {
    const ParamInfo* p = findParam(id);
    if (!p) return 0.0;
    if (std::isnan(normalized)) return p->defaultPlain;
    const double n = std::clamp(normalized, 0.0, 1.0);
    if (p->stepCount > 0) {
        return p->minPlain + std::min<double>(p->stepCount, std::floor(n * (p->stepCount + 1)));
    }
    const double width = p->maxPlain - p->minPlain;
    switch (p->curve) {
        case ParamCurve::Exponential:
            return clampTo(*p, p->minPlain * std::pow(p->maxPlain / p->minPlain, n));
        case ParamCurve::Square: return p->minPlain + width * n * n;
        case ParamCurve::Cubic: return p->minPlain + width * n * n * n;
        case ParamCurve::Linear: break;
    }
    return p->minPlain + width * n;
}

double plainToNormalized(ParamId id, double plain) noexcept {
    const ParamInfo* p = findParam(id);
    if (!p) return 0.0;
    const double v = clampTo(*p, plain);
    const double linear = (v - p->minPlain) / (p->maxPlain - p->minPlain);
    switch (p->curve) {
        case ParamCurve::Exponential:
            return std::log(v / p->minPlain) / std::log(p->maxPlain / p->minPlain);
        case ParamCurve::Square: return std::sqrt(linear);
        case ParamCurve::Cubic: return std::cbrt(linear);
        case ParamCurve::Linear: break;
    }
    return linear;
}

double pitchBendToBipolar(double plain) noexcept {
    return (clampPlain(ParamId::PitchBend1, plain) - 0.5) * 2.0;
}

double arpSyncQuarters(int index) noexcept {
    const int last = static_cast<int>(kSync.size()) - 1;
    return kSync[static_cast<std::size_t>(std::clamp(index, 0, last))].quarters;
}

std::string plainToText(ParamId id, double plain, bool withUnit) {
    const ParamInfo* p = findParam(id);
    if (!p) return {};
    const double v = clampTo(*p, plain);
    if (isTrackParam(id, TrackParam::Program)) {
        const int number = static_cast<int>(v);
        const std::string digits = std::to_string(number + 1);
        return std::string(3 - digits.size(), '0') + digits + " " + toneName(number);
    }
    if (p->isList) return choiceName(id, static_cast<int>(v));
    if (isPitchBend(id)) {
        const std::string number = formatFixed(pitchBendToBipolar(v), p->decimals);
        return number.front() == '-' ? number : "+" + number;
    }
    std::string number = formatFixed(v, p->decimals);
    // 0 をまたぐつまみは符号つきで見せる。
    if (p->minPlain < 0.0 && v > 0.0) number.insert(0, 1, '+');
    if (!withUnit || p->unit[0] == '\0') return number;
    if (id == ParamId::BendRange) number.insert(0, kPlusMinus);
    return number + " " + p->unit;
}

bool textToPlain(ParamId id, std::string_view utf8, double& plain) {
    const ParamInfo* p = findParam(id);
    if (!p) return false;
    if (p->isList) {
        const std::string_view name = trim(utf8);
        if (isTrackParam(id, TrackParam::Program)) return parseProgram(name, plain);
        for (int i = 0; i <= p->stepCount; ++i) {
            if (equalsIgnoreCase(name, choiceName(id, i))) {
                plain = i;
                return true;
            }
        }
        return false;
    }
    const std::string simplified = simplify(utf8);
    std::string_view text = simplified;
    const std::string_view unit = p->unit;
    if (text.size() >= unit.size() && equalsIgnoreCase(text.substr(text.size() - unit.size()), unit)) {
        text.remove_suffix(unit.size());
    }
    if (id == ParamId::BendRange && text.substr(0, kPlusMinus.size()) == kPlusMinus) {
        text.remove_prefix(kPlusMinus.size());
    }
    double value = 0.0;
    if (!parseNumber(text, value)) return false;
    const bool hasSign = text.front() == '+' || text.front() == '-';
    if (isPitchBend(id)) value = value / 2.0 + 0.5;
    if (isTrackParam(id, TrackParam::EchoLevel) && !hasSign) value = -value;
    if (isOpParam(id, OpParam::Dt) && !hasSign) {
        // 原典のレジスタの書き方: 4 は 0 と同じ、5〜7 は -1〜-3
        value = std::floor(value + 0.5);
        if (value >= 8.0) return false;
        if (value >= 4.0) value = 4.0 - value;
    }
    plain = clampTo(*p, value) + 0.0;  // -0 を 0 にする
    return true;
}

}  // namespace rpf
