#include "doctest.h"

#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include "alloc_counter.h"
#include "rpf/params.h"
#include "rpf/tones.h"

using namespace rpf;

namespace {

constexpr double kNan = std::numeric_limits<double>::quiet_NaN();
constexpr double kInf = std::numeric_limits<double>::infinity();

constexpr ParamCurve kLin = ParamCurve::Linear;
constexpr ParamCurve kExp = ParamCurve::Exponential;
constexpr ParamCurve kSqr = ParamCurve::Square;
constexpr ParamCurve kCub = ParamCurve::Cubic;

struct Expected {
    std::uint32_t id;
    std::string name;
    double min, max, def;
    int steps;
    ParamCurve curve;
    bool list, saved;
};

// 実装の表を写さず DESIGN §6.1 から書き起こした値。うっかり変更を検出する。
const std::vector<Expected> kGlobal = {
    {100, "Mode", 0, 1, 0, 1, kLin, true, true},
    {110, "Arp Mode", 0, 1, 1, 1, kLin, true, true},
    {111, "Arp Time", 1, 200, 20, 0, kExp, false, true},
    {112, "Arp Sync", 0, 12, 8, 12, kLin, true, true},
    {113, "Arp Order", 0, 1, 0, 1, kLin, true, true},
    {120, "Bend Range", 0, 24, 2, 24, kLin, false, true},
    {141, "Volume Steps", 0, 1, 0, 1, kLin, true, true},
    {150, "Velocity", 0, 1, 1, 1, kLin, true, true},
    {170, "Echo Time", 50, 2000, 400, 0, kExp, false, true},
    {171, "Echo End", 0, 1, 0, 1, kLin, true, true},
    {200, "T1 Pitch Bend", 0, 1, 0.5, 0, kLin, false, false},
    {201, "T2 Pitch Bend", 0, 1, 0.5, 0, kLin, false, false},
    {202, "T3 Pitch Bend", 0, 1, 0.5, 0, kLin, false, false},
    {203, "Pitch Bend Others", 0, 1, 0.5, 0, kLin, false, false},
};

// ID は下 3 桁、名前は T1〜T3 を除いたもの。
const std::vector<Expected> kPerTrack = {
    {1, "Volume", 0, 127, 127, 127, kLin, false, true},
    {2, "Brightness", -32, 32, 0, 64, kLin, false, true},
    {3, "Attack", -31, 31, 0, 62, kLin, false, true},
    {4, "Decay", -31, 31, 0, 62, kLin, false, true},
    {5, "Release", -15, 15, 0, 30, kLin, false, true},
    {20, "Vib", 0, 1, 0, 1, kLin, true, true},
    {21, "Vib Delay", 0, 2000, 300, 0, kCub, false, true},
    {22, "Vib Rate", 0.1, 20, 6, 0, kExp, false, true},
    {23, "Vib Depth", 0, 200, 20, 0, kSqr, false, true},
    {30, "Detune Sw", 0, 1, 0, 1, kLin, true, true},
    {31, "Detune", -64, 64, 2, 128, kLin, false, true},
    {40, "Arp", 0, 1, 0, 1, kLin, true, true},
    {50, "Program", 0, 127, 0, 127, kLin, true, true},
    {60, "Echo", 0, 1, 0, 1, kLin, true, true},
    {61, "Echo Level", -15, 0, -4, 0, kLin, false, true},
    {100, "ALG", 0, 7, 4, 7, kLin, false, true},
    {101, "FB", 0, 7, 5, 7, kLin, false, true},
    {200, "Op1 AR", 0, 31, 31, 31, kLin, false, true},
    {201, "Op1 DR", 0, 31, 8, 31, kLin, false, true},
    {202, "Op1 SR", 0, 31, 0, 31, kLin, false, true},
    {203, "Op1 RR", 0, 15, 7, 15, kLin, false, true},
    {204, "Op1 SL", 0, 15, 2, 15, kLin, false, true},
    {205, "Op1 TL", 0, 127, 38, 127, kLin, false, true},
    {206, "Op1 KS", 0, 3, 1, 3, kLin, false, true},
    {207, "Op1 ML", 0, 15, 1, 15, kLin, false, true},
    {208, "Op1 DT", -3, 3, 0, 6, kLin, false, true},
    {209, "Op1 SSG-EG", 0, 8, 0, 8, kLin, true, true},
    {220, "Op2 AR", 0, 31, 31, 31, kLin, false, true},
    {221, "Op2 DR", 0, 31, 7, 31, kLin, false, true},
    {222, "Op2 SR", 0, 31, 2, 31, kLin, false, true},
    {223, "Op2 RR", 0, 15, 7, 15, kLin, false, true},
    {224, "Op2 SL", 0, 15, 2, 15, kLin, false, true},
    {225, "Op2 TL", 0, 127, 2, 127, kLin, false, true},
    {226, "Op2 KS", 0, 3, 1, 3, kLin, false, true},
    {227, "Op2 ML", 0, 15, 1, 15, kLin, false, true},
    {228, "Op2 DT", -3, 3, 0, 6, kLin, false, true},
    {229, "Op2 SSG-EG", 0, 8, 0, 8, kLin, true, true},
    {240, "Op3 AR", 0, 31, 31, 31, kLin, false, true},
    {241, "Op3 DR", 0, 31, 14, 31, kLin, false, true},
    {242, "Op3 SR", 0, 31, 0, 31, kLin, false, true},
    {243, "Op3 RR", 0, 15, 7, 15, kLin, false, true},
    {244, "Op3 SL", 0, 15, 4, 15, kLin, false, true},
    {245, "Op3 TL", 0, 127, 45, 127, kLin, false, true},
    {246, "Op3 KS", 0, 3, 1, 3, kLin, false, true},
    {247, "Op3 ML", 0, 15, 14, 15, kLin, false, true},
    {248, "Op3 DT", -3, 3, 0, 6, kLin, false, true},
    {249, "Op3 SSG-EG", 0, 8, 0, 8, kLin, true, true},
    {260, "Op4 AR", 0, 31, 31, 31, kLin, false, true},
    {261, "Op4 DR", 0, 31, 9, 31, kLin, false, true},
    {262, "Op4 SR", 0, 31, 3, 31, kLin, false, true},
    {263, "Op4 RR", 0, 15, 7, 15, kLin, false, true},
    {264, "Op4 SL", 0, 15, 3, 15, kLin, false, true},
    {265, "Op4 TL", 0, 127, 10, 127, kLin, false, true},
    {266, "Op4 KS", 0, 3, 1, 3, kLin, false, true},
    {267, "Op4 ML", 0, 15, 1, 15, kLin, false, true},
    {268, "Op4 DT", -3, 3, 0, 6, kLin, false, true},
    {269, "Op4 SSG-EG", 0, 8, 0, 8, kLin, true, true},
};

const std::vector<Expected> kTrack3Only = {
    {3900, "T3 FM3 Slot Detune 1", -255, 255, 0, 510, kLin, false, true},
    {3901, "T3 FM3 Slot Detune 2", -255, 255, 0, 510, kLin, false, true},
    {3902, "T3 FM3 Slot Detune 3", -255, 255, 0, 510, kLin, false, true},
    {3903, "T3 FM3 Slot Detune 4", -255, 255, 0, 510, kLin, false, true},
};

std::vector<Expected> expectedTable() {
    std::vector<Expected> all = kGlobal;
    for (std::uint32_t t = 1; t <= 3; ++t) {
        for (Expected e : kPerTrack) {
            e.id += t * 1000;
            e.name = "T" + std::to_string(t) + " " + e.name;
            all.push_back(e);
        }
    }
    all.insert(all.end(), kTrack3Only.begin(), kTrack3Only.end());
    return all;
}

bool near(double a, double b, double tolerance = 1e-9) { return std::fabs(a - b) <= tolerance; }

ParamId track1(TrackParam p) { return trackParam(0, p); }

// 段のあるものは全部の値、連続のものは 501 点。
std::vector<double> samplePlains(const ParamInfo& p) {
    std::vector<double> plains;
    const int points = p.stepCount > 0 ? p.stepCount : 500;
    for (int i = 0; i <= points; ++i) {
        plains.push_back(p.stepCount > 0 ? p.minPlain + i
                                         : normalizedToPlain(p.id, static_cast<double>(i) / points));
    }
    return plains;
}

}  // namespace

TEST_CASE("params: 表が設計の固定値と一致する") {
    const std::vector<Expected> expected = expectedTable();
    REQUIRE(expected.size() == 189);
    REQUIRE(paramTable().size() == expected.size());
    std::size_t i = 0;
    for (const Expected& e : expected) {
        CAPTURE(e.id);
        const ParamInfo& p = paramTable()[i++];
        CHECK(static_cast<std::uint32_t>(p.id) == e.id);
        CHECK(std::string(p.name) == e.name);
        CHECK(p.minPlain == e.min);
        CHECK(p.maxPlain == e.max);
        CHECK(p.defaultPlain == e.def);
        CHECK(p.stepCount == e.steps);
        CHECK(p.curve == e.curve);
        CHECK(p.isList == e.list);
        CHECK(p.isSaved == e.saved);
        CHECK(findParam(e.id) == &p);
    }
}

TEST_CASE("params: 状態に保存するのは 185 個") {
    int saved = 0;
    for (const ParamInfo& p : paramTable()) saved += p.isSaved ? 1 : 0;
    CHECK(saved == 185);
}

TEST_CASE("params: 初期値は、1 番の音色と同じ") {
    for (int t = 0; t < kNumTracks; ++t) {
        REQUIRE(findParam(trackParam(t, TrackParam::Alg)) != nullptr);
        CHECK(findParam(trackParam(t, TrackParam::Alg))->defaultPlain == kInitialTone.v[kToneAlg]);
        CHECK(findParam(trackParam(t, TrackParam::Fb))->defaultPlain == kInitialTone.v[kToneFb]);
        for (int op = 0; op < kNumOps; ++op) {
            for (int i = 0; i < kNumOpParams; ++i) {
                const OpParam p = static_cast<OpParam>(i);
                CAPTURE(op);
                CAPTURE(i);
                const int offset = p == OpParam::Dt ? 3 : 0;
                CHECK(findParam(opParam(t, op, p))->defaultPlain + offset ==
                      kInitialTone.v[toneIndex(op, p)]);
            }
        }
    }
}

TEST_CASE("params: 未知の ID") {
    for (std::uint32_t id : {0u, 99u, 101u, 130u, 140u, 160u, 204u, 1000u, 1010u, 1210u, 1270u, 1900u,
                             2903u, 3904u, 4001u, 0xffffffffu}) {
        CAPTURE(id);
        CHECK(findParam(id) == nullptr);
        const ParamId unknown = static_cast<ParamId>(id);
        double plain = 7.0;
        CHECK(clampPlain(unknown, 1.0) == 0.0);
        CHECK(normalizedToPlain(unknown, 1.0) == 0.0);
        CHECK(plainToNormalized(unknown, 1.0) == 0.0);
        CHECK(plainToText(unknown, 1.0).empty());
        CHECK_FALSE(textToPlain(unknown, "1", plain));
        CHECK(plain == 7.0);
    }
}

TEST_CASE("params: 正規化値と実値の往復") {
    for (const ParamInfo& p : paramTable()) {
        CAPTURE(p.name);
        CHECK(normalizedToPlain(p.id, 0.0) == p.minPlain);
        CHECK(normalizedToPlain(p.id, 1.0) == p.maxPlain);
        CHECK(plainToNormalized(p.id, p.minPlain) == 0.0);
        CHECK(plainToNormalized(p.id, p.maxPlain) == 1.0);
        CHECK(near(normalizedToPlain(p.id, plainToNormalized(p.id, p.defaultPlain)), p.defaultPlain));
        if (p.stepCount > 0) {
            for (int s = 0; s <= p.stepCount; ++s) {
                CAPTURE(s);
                const double plain = p.minPlain + s;
                CHECK(normalizedToPlain(p.id, plainToNormalized(p.id, plain)) == plain);
                // ホストが float で持っても同じ段に戻る。
                const float stored = static_cast<float>(plainToNormalized(p.id, plain));
                CHECK(normalizedToPlain(p.id, stored) == plain);
            }
        } else {
            for (int i = 0; i <= 1000; ++i) {
                const double n = i / 1000.0;
                CAPTURE(n);
                CHECK(near(plainToNormalized(p.id, normalizedToPlain(p.id, n)), n));
            }
        }
    }
}

TEST_CASE("params: 範囲外と非数") {
    for (const ParamInfo& p : paramTable()) {
        CAPTURE(p.name);
        CHECK(clampPlain(p.id, -10000.0) == p.minPlain);
        CHECK(clampPlain(p.id, 10000.0) == p.maxPlain);
        CHECK(clampPlain(p.id, -kInf) == p.minPlain);
        CHECK(clampPlain(p.id, kInf) == p.maxPlain);
        CHECK(clampPlain(p.id, kNan) == p.defaultPlain);
        CHECK(clampPlain(p.id, p.defaultPlain) == p.defaultPlain);
        CHECK(normalizedToPlain(p.id, -0.1) == p.minPlain);
        CHECK(normalizedToPlain(p.id, 1.1) == p.maxPlain);
        CHECK(near(normalizedToPlain(p.id, kNan), p.defaultPlain));
        CHECK(plainToNormalized(p.id, -10000.0) == 0.0);
        CHECK(plainToNormalized(p.id, 10000.0) == 1.0);
    }
    CHECK(clampPlain(ParamId::BendRange, 2.4) == 2.0);
    CHECK(clampPlain(ParamId::BendRange, 2.6) == 3.0);
    CHECK(clampPlain(track1(TrackParam::Detune), -2.4) == -2.0);
    CHECK(clampPlain(track1(TrackParam::Detune), -2.6) == -3.0);
    CHECK_FALSE(std::signbit(clampPlain(track1(TrackParam::Detune), -0.4)));
}

TEST_CASE("params: カーブと段の境目") {
    CHECK(near(normalizedToPlain(ParamId::ArpTime, 0.5), std::sqrt(200.0)));
    CHECK(near(normalizedToPlain(ParamId::EchoTime, 0.5), 50.0 * std::sqrt(40.0)));
    CHECK(near(normalizedToPlain(track1(TrackParam::VibDelay), 0.5), 250.0));
    CHECK(near(normalizedToPlain(track1(TrackParam::VibRate), 0.5), 0.1 * std::sqrt(200.0)));
    CHECK(near(normalizedToPlain(track1(TrackParam::VibDepth), 0.5), 50.0));
    CHECK(near(normalizedToPlain(track1(TrackParam::EchoLevel), 0.5), -7.5));
    CHECK(near(normalizedToPlain(ParamId::PitchBend1, 0.25), 0.25));
    // 段は正規化値を等分する(VST3 の段階値と同じ割り方)。
    CHECK(normalizedToPlain(track1(TrackParam::Vib), 0.499) == 0.0);
    CHECK(normalizedToPlain(track1(TrackParam::Vib), 0.5) == 1.0);
    CHECK(normalizedToPlain(track1(TrackParam::Alg), 0.124) == 0.0);
    CHECK(normalizedToPlain(track1(TrackParam::Alg), 0.125) == 1.0);
    CHECK(normalizedToPlain(track1(TrackParam::Brightness), 0.5) == 0.0);
}

// 音色変更は、ホストから n / 127 で届く(DESIGN §6.2)。
TEST_CASE("params: Program の正規化値は番号 / 127") {
    for (int n = 0; n < kNumTones; ++n) {
        CAPTURE(n);
        CHECK(normalizedToPlain(track1(TrackParam::Program), n / 127.0) == n);
        CHECK(near(plainToNormalized(track1(TrackParam::Program), n), n / 127.0));
    }
}

TEST_CASE("params: ベンドの両極値") {
    CHECK(pitchBendToBipolar(0.0) == -1.0);
    CHECK(pitchBendToBipolar(0.5) == 0.0);
    CHECK(pitchBendToBipolar(0.75) == 0.5);
    CHECK(pitchBendToBipolar(1.0) == 1.0);
    CHECK(pitchBendToBipolar(-3.0) == -1.0);
    CHECK(pitchBendToBipolar(3.0) == 1.0);
    CHECK(pitchBendToBipolar(kNan) == 0.0);
}

TEST_CASE("params: Arp Sync の並びと四分音符比") {
    const struct {
        const char* name;
        double quarters;
    } expected[] = {{"1/4", 1.0},         {"1/8", 1.0 / 2},    {"1/8T", 1.0 / 3},   {"1/16", 1.0 / 4},
                    {"1/16T", 1.0 / 6},   {"1/32", 1.0 / 8},   {"1/32T", 1.0 / 12}, {"1/64", 1.0 / 16},
                    {"1/64T", 1.0 / 24},  {"1/128", 1.0 / 32}, {"1/128T", 1.0 / 48}, {"1/256", 1.0 / 64},
                    {"1/256T", 1.0 / 96}};
    int i = 0;
    for (const auto& e : expected) {
        CAPTURE(i);
        CHECK(plainToText(ParamId::ArpSync, i) == e.name);
        CHECK(arpSyncQuarters(i++) == e.quarters);
    }
    CHECK(i == 13);
    CHECK(arpSyncQuarters(-1) == 1.0);
    CHECK(arpSyncQuarters(13) == 1.0 / 96);
}

TEST_CASE("params: 音の処理から呼ぶ関数はメモリを確保しない") {
    const long before = allocationCount();
    double sum = 0.0;
    for (const ParamInfo& p : paramTable()) {
        sum += clampPlain(p.id, 1.0) + plainToNormalized(p.id, normalizedToPlain(p.id, 0.3));
    }
    sum += pitchBendToBipolar(0.2) + arpSyncQuarters(3);
    CHECK(allocationCount() == before);
    CHECK(std::isfinite(sum));
}

TEST_CASE("params: 選択肢の文字") {
    CHECK(plainToText(ParamId::Mode, 0) == "Track");
    CHECK(plainToText(ParamId::Mode, 1) == "Poly");
    CHECK(plainToText(ParamId::ArpMode, 0) == "Time");
    CHECK(plainToText(ParamId::ArpMode, 1) == "Sync");
    CHECK(plainToText(ParamId::ArpOrder, 0) == "Low First");
    CHECK(plainToText(ParamId::ArpOrder, 1) == "Press Order");
    CHECK(plainToText(ParamId::VolumeSteps, 0) == "16 Steps");
    CHECK(plainToText(ParamId::VolumeSteps, 1) == "Smooth");
    CHECK(plainToText(ParamId::EchoEnd, 0) == "Time");
    CHECK(plainToText(ParamId::EchoEnd, 1) == "Next Note");
    for (ParamId id : {ParamId::Velocity, track1(TrackParam::Vib), track1(TrackParam::DetuneSw),
                       track1(TrackParam::Arp), track1(TrackParam::Echo)}) {
        CHECK(plainToText(id, 0) == "Off");
        CHECK(plainToText(id, 1) == "On");
    }
    const char* ssgEg[] = {"Off", "0", "1", "2", "3", "4", "5", "6", "7"};
    int i = 0;
    for (const char* s : ssgEg) CHECK(plainToText(opParam(2, 3, OpParam::SsgEg), i++) == s);
}

TEST_CASE("params: 数の文字列化(表示と、入力欄に最初に入る文字)") {
    const struct {
        ParamId id;
        double plain;
        const char* shown;
        const char* typed;
    } cases[] = {
        {ParamId::BendRange, 2, "±2 st", "2"},
        {ParamId::BendRange, 24, "±24 st", "24"},
        {ParamId::ArpTime, 20, "20.0 ms", "20.0"},
        {ParamId::ArpTime, 1.26, "1.3 ms", "1.3"},
        {ParamId::ArpTime, 999, "200.0 ms", "200.0"},
        {ParamId::EchoTime, 400, "400.0 ms", "400.0"},
        {track1(TrackParam::VibDelay), 300, "300.0 ms", "300.0"},
        {track1(TrackParam::VibDelay), -0.0, "0.0 ms", "0.0"},
        {track1(TrackParam::VibRate), 6, "6.00 Hz", "6.00"},
        {track1(TrackParam::VibRate), 0.1, "0.10 Hz", "0.10"},
        {track1(TrackParam::VibDepth), 20, "20.0 ct", "20.0"},
        {track1(TrackParam::Volume), 127, "127", "127"},
        {track1(TrackParam::Alg), 4, "4", "4"},
        {track1(TrackParam::Fb), 0, "0", "0"},
        {opParam(1, 2, OpParam::Tl), 45, "45", "45"},
        {track1(TrackParam::Brightness), 5, "+5", "+5"},
        {track1(TrackParam::Brightness), 0, "0", "0"},
        {track1(TrackParam::Brightness), -0.0, "0", "0"},
        {track1(TrackParam::Attack), -5, "-5", "-5"},
        {track1(TrackParam::Decay), 31, "+31", "+31"},
        {track1(TrackParam::Release), -15, "-15", "-15"},
        {track1(TrackParam::Detune), 2, "+2", "+2"},
        {slotDetuneParam(1), 12, "+12", "+12"},
        {slotDetuneParam(3), -255, "-255", "-255"},
        {opParam(0, 0, OpParam::Dt), 3, "+3", "+3"},
        {opParam(0, 0, OpParam::Dt), 0, "0", "0"},
        {opParam(0, 0, OpParam::Dt), -1, "-1", "-1"},
        {track1(TrackParam::EchoLevel), -4, "-4.0", "-4.0"},
        {track1(TrackParam::EchoLevel), -7.25, "-7.2", "-7.2"},
        {track1(TrackParam::EchoLevel), 0, "0.0", "0.0"},
        {track1(TrackParam::EchoLevel), -0.04, "0.0", "0.0"},
        {ParamId::PitchBend1, 0, "-1.00", "-1.00"},
        {ParamId::PitchBend2, 0.5, "+0.00", "+0.00"},
        {ParamId::PitchBend3, 0.4999, "+0.00", "+0.00"},
        {ParamId::PitchBendOthers, 1, "+1.00", "+1.00"},
    };
    for (const auto& c : cases) {
        CAPTURE(static_cast<std::uint32_t>(c.id));
        CAPTURE(c.plain);
        CHECK(plainToText(c.id, c.plain) == c.shown);
        CHECK(plainToText(c.id, c.plain, false) == c.typed);
    }
}

TEST_CASE("params: 表示した文字列を読み戻すと同じ表示になる") {
    for (const ParamInfo& p : paramTable()) {
        for (double plain : samplePlains(p)) {
            for (bool withUnit : {true, false}) {
                const std::string text = plainToText(p.id, plain, withUnit);
                CAPTURE(p.name);
                CAPTURE(text);
                double back = kNan;
                REQUIRE(textToPlain(p.id, text, back));
                CHECK(plainToText(p.id, back, withUnit) == text);
                if (p.stepCount > 0) CHECK(back == plain);
            }
        }
    }
}

namespace {

struct Typed {
    std::string text;
    double value;
};

void checkReadable(ParamId id, const std::vector<Typed>& cases) {
    for (const Typed& c : cases) {
        CAPTURE(static_cast<std::uint32_t>(id));
        CAPTURE(c.text);
        double plain = kNan;
        CHECK(textToPlain(id, c.text, plain));
        CHECK(plain == c.value);
        CHECK_FALSE((plain == 0.0 && std::signbit(plain)));
    }
}

void checkUnreadable(ParamId id, const std::vector<std::string>& texts) {
    for (const std::string& text : texts) {
        CAPTURE(static_cast<std::uint32_t>(id));
        CAPTURE(text);
        double plain = 7.0;
        CHECK_FALSE(textToPlain(id, text, plain));
        CHECK(plain == 7.0);
    }
}

}  // namespace

// ここから下は DESIGN §6.6 と、前作の「読み方の表」。
TEST_CASE("params: 文字の読み方: 時間") {
    checkReadable(ParamId::ArpTime,
                  {{"20", 20}, {"20.0", 20}, {"20ms", 20}, {"20 MS", 20}, {" 2 0 ", 20},
                   {"２０ｍｓ", 20}, {"２０ＭＳ", 20}, {"+20", 20}, {"＋２０", 20}, {"20.", 20},
                   {"\t20\t", 20}, {"　２０　ｍｓ　", 20}, {"12.5", 12.5}, {"１２．５", 12.5},
                   // 範囲の外は近いほうの端
                   {".5", 1}, {"0", 1}, {"-5", 1}, {"ー５", 1}, {"0.99", 1},
                   {"999", 200}, {"200.01", 200}, {"5000 ms", 200}});
    checkUnreadable(ParamId::ArpTime,
                    {"", "  ", "　", "abc", "ms", "20 st", "20 ms x", "1.2.3", "nan", "inf", "+-3",
                     "--3", "1e1", "1E1", "１ｅ１", "1e999", "1,5", "１，５", "0x10", "±20", ".", "+",
                     "-", "20msms", "三"});
    checkReadable(track1(TrackParam::VibDelay),
                  {{"0", 0}, {"-0", 0}, {"12.34", 12.34}, {"45 ms", 45}, {"2001", 2000},
                   // マイナスに見える 5 文字: − ー ‐ – —
                   {"\u22123", 0}, {"\u30FC3", 0}, {"\u20103", 0}, {"\u20133", 0}, {"\u20143", 0}});
    checkReadable(ParamId::EchoTime, {{"400", 400}, {"49 ms", 50}, {"3000", 2000}});
}

TEST_CASE("params: 文字の読み方: Vib Rate と Vib Depth") {
    checkReadable(track1(TrackParam::VibRate),
                  {{"6", 6}, {"6.00 Hz", 6}, {"6hz", 6}, {"６ＨＺ", 6}, {"0", 0.1}, {"99", 20}});
    checkUnreadable(track1(TrackParam::VibRate), {"6 ms", "hz", "6 h"});
    checkReadable(track1(TrackParam::VibDepth),
                  {{"20", 20}, {"20.0 ct", 20}, {"20CT", 20}, {"-1", 0}, {"201", 200}});
    checkUnreadable(track1(TrackParam::VibDepth), {"20 cent", "ct"});
}

TEST_CASE("params: 文字の読み方: Bend Range") {
    checkReadable(ParamId::BendRange,
                  {{"12", 12}, {"±7 st", 7}, {"±7", 7}, {"± 7 ST", 7}, {"５ｓｔ", 5}, {"+3", 3},
                   {"0", 0}, {"24", 24},
                   // 整数に四捨五入
                   {"2.5", 3}, {"2.4", 2}, {"2.49", 2}, {"23.6", 24}, {".5", 1}, {".4", 0},
                   {"99", 24}, {"24.4", 24}, {"-4", 0}, {"±-4", 0}});
    checkUnreadable(ParamId::BendRange, {"", "st", "±", "12ms", "2 semitones", "±±2", "2±", "1e1"});
}

TEST_CASE("params: 文字の読み方: 単位の無い整数") {
    checkReadable(track1(TrackParam::Volume),
                  {{"100", 100}, {"１００", 100}, {"99.5", 100}, {"128", 127}, {"-1", 0}});
    checkReadable(opParam(0, 0, OpParam::Ar), {{"031", 31}, {"32", 31}, {"+5", 5}});
    checkReadable(opParam(0, 0, OpParam::Ks), {{"3", 3}, {"4", 3}});
    checkUnreadable(track1(TrackParam::Volume), {"", "100 ms", "±5", "0x10", "1e1"});
}

TEST_CASE("params: 文字の読み方: 符号つきの整数") {
    for (TrackParam p : {TrackParam::Brightness, TrackParam::Attack, TrackParam::Decay}) {
        checkReadable(track1(p), {{"+5", 5}, {"5", 5}, {"-5", -5}, {"ー５", -5}, {"0", 0}, {"-0", 0},
                                  {"-0.4", 0}, {"-2.6", -3}});
    }
    checkReadable(track1(TrackParam::Brightness), {{"33", 32}, {"-33", -32}});
    checkReadable(track1(TrackParam::Release), {{"16", 15}, {"-16", -15}});
    checkReadable(slotDetuneParam(0), {{"200", 200}, {"-300", -255}, {"+300", 255}});
    // セントではないことを、打ち間違いで気付けるように読まない。
    checkReadable(track1(TrackParam::Detune), {{"2", 2}, {"+2", 2}, {"-64", -64}, {"-65", -64}});
    checkUnreadable(track1(TrackParam::Detune), {"2ct", "+2 ct", "２ｃｔ", "2 CT"});
}

TEST_CASE("params: 文字の読み方: DT は符号つきと、原典のレジスタの書き方") {
    checkReadable(opParam(1, 2, OpParam::Dt),
                  {{"+0", 0}, {"+1", 1}, {"+3", 3}, {"+4", 3}, {"＋２", 2}, {"-0", 0}, {"-1", -1},
                   {"-3", -3}, {"-4", -3}, {"-7", -3}, {"ー２", -2},
                   {"0", 0}, {"1", 1}, {"2", 2}, {"3", 3}, {"4", 0}, {"5", -1}, {"6", -2},
                   {"7", -3}, {"７", -3}, {"007", -3}});
    checkUnreadable(opParam(1, 2, OpParam::Dt),
                    {"8", "10", "７７", std::string(400, '9'), "", "+", "2ct", "+-1", "1e0"});
}

TEST_CASE("params: 文字の読み方: Echo Level は符号が無くても読む") {
    checkReadable(track1(TrackParam::EchoLevel),
                  {{"4", -4}, {"-4", -4}, {"４", -4}, {"2.5", -2.5}, {"0", 0}, {"-0", 0}, {"15", -15},
                   {"16", -15}, {"-99", -15}, {"+4", 0}});
    checkUnreadable(track1(TrackParam::EchoLevel), {"", "4 dB", "±4"});
}

TEST_CASE("params: 文字の読み方: Pitch Bend") {
    checkReadable(ParamId::PitchBend1, {{"-0.5", 0.25}, {"+1", 1}, {"0", 0.5}, {"5", 1}, {"-5", 0}});
}

TEST_CASE("params: 文字の読み方: 選択肢は名前で読む") {
    checkReadable(ParamId::ArpSync, {{" 1/64t ", 8}, {"1/4", 0}});
    checkReadable(ParamId::ArpOrder, {{"\tPRESS ORDER ", 1}});
    checkReadable(ParamId::VolumeSteps, {{"16 steps", 0}, {"smooth", 1}});
    checkReadable(opParam(0, 1, OpParam::SsgEg), {{"off", 0}, {"0", 1}, {"7", 8}});
    checkUnreadable(ParamId::ArpSync, {"", "１／６４", "1 / 64", "1/65", "1/6", "3"});
    checkUnreadable(ParamId::ArpOrder, {"PressOrder"});
    checkUnreadable(opParam(0, 1, OpParam::SsgEg), {"8", "-1", "on"});
}

TEST_CASE("params: Program の文字") {
    const ParamId id = trackParam(1, TrackParam::Program);
    CHECK(plainToText(id, 0) == "001 E.Piano");
    CHECK(plainToText(id, 16) == "017 Trumpet");
    CHECK(plainToText(id, 32) == "033 ---");
    CHECK(plainToText(id, 64) == "065 U01");
    CHECK(plainToText(id, 127) == "128 U64");
    CHECK(plainToText(id, 64, false) == "065 U01");
    // 頭の番号があれば名前は見ない。無ければ名前で探す。
    checkReadable(id, {{"001 E.Piano", 0}, {"1", 0}, {" 65 ", 64}, {"065 U01", 64}, {"033 ---", 32}, {"steel drum", 20},
                       {"128", 127}, {"65 anything", 64}, {"e.piano", 0}, {"U01", 64}, {"u64", 127}});
    // 違う音色を黙って選ばないよう、範囲外の番号は端に寄せない。
    checkUnreadable(id, {"", " ", "0", "129", "-1", "1.5", "12x", "U65", "---", "Nothing",
                         std::string(400, '9')});
}

TEST_CASE("params: 文字の読み方: 桁が多すぎる数と壊れた文字") {
    // 数の型からはみ出しても、範囲の外として扱う。
    const std::string nines(400, '9');
    const ParamId delay = track1(TrackParam::VibDelay);
    checkReadable(delay, {{nines, 2000}, {"-" + nines, 0}, {"0." + std::string(400, '0') + "1", 0}});
    checkReadable(track1(TrackParam::Detune), {{nines, 64}, {"-" + nines, -64}});
    const std::vector<std::string> broken = {"\xE3", "\xE3\x83", "3\xFF", "\xE3" "33",
                                             std::string("3\0", 2), "\xED\xA0\x80"};
    for (const ParamInfo& p : paramTable()) checkUnreadable(p.id, broken);
}
