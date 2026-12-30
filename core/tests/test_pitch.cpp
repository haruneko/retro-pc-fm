#include "doctest.h"

#include <cmath>

#include "chip_rate.h"
#include "pitch.h"

using namespace rpf;

namespace {

double frequencyOf(const ChipPitch& p) {
    return p.fnum * std::exp2(p.block - 1) * kChipRate / (1 << 20);
}

double cents(double a, double b) { return 1200.0 * std::log2(a / b); }

}  // namespace

TEST_CASE("pitch: BLOCK 4 の 12 音は DESIGN §2.4 の数") {
    constexpr int kExpected[] = {618, 655, 694, 735, 779, 825, 874, 926, 981, 1040, 1102, 1167};
    for (int i = 0; i < 12; ++i) {
        CAPTURE(i);
        const ChipPitch p = toChipPitch(60 + i);
        CHECK(p.block == 4);
        CHECK(p.fnum == kExpected[i]);
    }
}

TEST_CASE("pitch: BLOCK はオクターブ。MIDI 12〜107 は、どのオクターブも同じ F-Number") {
    for (int note = 12; note < 108; ++note) {
        CAPTURE(note);
        const ChipPitch p = toChipPitch(note);
        CHECK(p.block == note / 12 - 1);
        CHECK(p.fnum == toChipPitch(60 + note % 12).fnum);
    }
}

TEST_CASE("pitch: 端の音") {
    // BLOCK 0 より下は、F-Number が半分になる
    CHECK(toChipPitch(0).block == 0);
    CHECK(toChipPitch(0).fnum == 309);
    CHECK(toChipPitch(11).block == 0);
    CHECK(toChipPitch(11).fnum == 584);
    CHECK(toChipPitch(12).block == 0);
    CHECK(toChipPitch(12).fnum == 618);
    // BLOCK 7 より上は、F-Number が増え、117 からはチップの上限で止まる
    CHECK(toChipPitch(108).block == 7);
    CHECK(toChipPitch(116).block == 7);
    CHECK(shiftedFnum(toChipPitch(116), 0) == 1963);
    CHECK(toChipPitch(117).block == 7);
    CHECK(shiftedFnum(toChipPitch(117), 0) == kMaxFnum);
    CHECK(toChipPitch(127).block == 7);
    CHECK(shiftedFnum(toChipPitch(127), 0) == kMaxFnum);
}

TEST_CASE("pitch: ずれは最大で半段。音符の間の音程でも") {
    for (double p = 12.0; p < 116.0; p += 0.013) {
        const ChipPitch chip = toChipPitch(p);
        const double f = 440.0 * std::exp2((p - 69.0) / 12.0);
        const double step = frequencyOf({chip.block, 1});
        REQUIRE(std::fabs(frequencyOf(chip) - f) <= step * 0.5001);
        REQUIRE(std::fabs(cents(frequencyOf(chip), f)) < 1.45);
    }
}

TEST_CASE("pitch: オクターブの境を越えると BLOCK が変わる") {
    CHECK(toChipPitch(71.99).block == 4);
    CHECK(toChipPitch(72.0).block == 5);
    CHECK(toChipPitch(59.99).block == 3);
    CHECK(toChipPitch(71.99).fnum > toChipPitch(72.0).fnum);
}

TEST_CASE("pitch: 段はそのまま足され、4〜2047 に丸まる") {
    const ChipPitch c4 = toChipPitch(60);
    CHECK(shiftedFnum(c4, 0) == 618);
    CHECK(shiftedFnum(c4, 2) == 620);
    CHECK(shiftedFnum(c4, -64) == 554);
    CHECK(shiftedFnum({0, 10}, -6) == 4);
    CHECK(shiftedFnum({0, 10}, -7) == 4);
    CHECK(shiftedFnum({7, 2040}, 8) == 2047);
    // 丸めるのは足した後
    CHECK(shiftedFnum({7, 2100}, -64) == 2036);

    // 一番低くなる組み合わせ: ベンド -24 半音、ビブラート -200 セント、デチューン -64、Slot Detune -255
    CHECK(shiftedFnum(toChipPitch(0 - 24 - 2), -64 - 255) == kMinFnum);
    CHECK(shiftedFnum(toChipPitch(127 + 24 + 2), 64 + 255) == kMaxFnum);
}
