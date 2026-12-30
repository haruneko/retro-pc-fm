#include "doctest.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <vector>

#include "alloc_counter.h"
#include "attenuation.h"
#include "chip.h"
#include "chip_rate.h"
#include "register_log.h"
#include "regs.h"

using namespace rpf;

namespace {

using Writes = std::vector<RegisterWrite>;

constexpr std::int16_t kNoDetune[kNumOps] = {0, 0, 0, 0};
constexpr int kOpOffset[kNumOps] = {0, 8, 4, 12};  // オペレーター 2 と 3 は、番地では入れ替わる

RegisterWrite reg(int address, int data) { return {address, data, 0, 0}; }

Tone with(Tone tone, int index, int value) {
    tone.v[index] = static_cast<std::uint8_t>(value);
    return tone;
}

// 書かれた後のレジスタの中身
std::map<int, int> contents(const Writes& writes) {
    std::map<int, int> m;
    for (const RegisterWrite& w : writes) m[w.address] = w.data;
    return m;
}

// 初めから全部書いた時と、a から b へ変えた時に書かれるもの
Writes changeTone(int channel, const Tone& a, const Tone& b, int attenuation = 0) {
    RegisterLog log;
    ChannelRegs regs(channel);
    regs.writeTone(log, a, attenuation);
    log.take();
    regs.writeTone(log, b, attenuation);
    return log.take();
}

// 音で確かめるための 1 チャンネル
struct Player {
    Chip chip;
    ChannelRegs regs{0};

    void press(const Tone& tone, int pitch) {
        regs.writeTone(chip, tone, 0);
        regs.writePitch(chip, toChipPitch(pitch), 0, kNoDetune);
        regs.writeKey(chip, true);
    }
    std::vector<int> record(double seconds) {
        std::vector<int> x(static_cast<std::size_t>(seconds * kChipRate));
        for (int& v : x) v = chip.clock();
        return x;
    }
};

int peakOf(const std::vector<int>& x) {
    int peak = 0;
    for (int v : x) peak = std::max(peak, std::abs(v));
    return peak;
}

// 上向きの 0 交差の間隔から測る
double frequencyOf(const std::vector<int>& x) {
    int first = -1, last = -1, count = 0;
    for (std::size_t i = 1; i < x.size(); ++i) {
        if (x[i - 1] >= 0 || x[i] < 0) continue;
        last = static_cast<int>(i);
        if (first < 0) first = last;
        ++count;
    }
    return count > 1 ? (count - 1) * kChipRate / (last - first) : 0.0;
}

// ALG 7 で、オペレーター 1 だけが鳴る正弦波
Tone sineTone() {
    Tone tone{};
    tone.v[kToneAlg] = 7;
    for (int op = 0; op < kNumOps; ++op) {
        tone.v[toneIndex(op, OpParam::Ar)] = 31;
        tone.v[toneIndex(op, OpParam::Rr)] = 15;
        tone.v[toneIndex(op, OpParam::Tl)] = op == 0 ? 0 : 127;
        tone.v[toneIndex(op, OpParam::Ml)] = 1;
        tone.v[toneIndex(op, OpParam::Dt)] = 3;
    }
    return tone;
}

}  // namespace

TEST_CASE("regs: 初めの発音で書く列。順は ALG / FB、オペレーター 1〜4、F-Number、鍵") {
    RegisterLog log;
    ChannelRegs regs(0);
    regs.writeTone(log, kInitialTone, 0);
    regs.writePitch(log, toChipPitch(60), 0, kNoDetune);
    regs.writeKey(log, true);
    CHECK(log.writes == Writes{
                            reg(0xB0, 0x2C),
                            // オペレーター 1
                            reg(0x30, 0x01), reg(0x40, 38), reg(0x50, 0x5F), reg(0x60, 8), reg(0x70, 0),
                            reg(0x80, 0x27), reg(0x90, 0),
                            // オペレーター 2
                            reg(0x38, 0x01), reg(0x48, 2), reg(0x58, 0x5F), reg(0x68, 7), reg(0x78, 2),
                            reg(0x88, 0x27), reg(0x98, 0),
                            // オペレーター 3
                            reg(0x34, 0x0E), reg(0x44, 45), reg(0x54, 0x5F), reg(0x64, 14), reg(0x74, 0),
                            reg(0x84, 0x47), reg(0x94, 0),
                            // オペレーター 4
                            reg(0x3C, 0x01), reg(0x4C, 10), reg(0x5C, 0x5F), reg(0x6C, 9), reg(0x7C, 3),
                            reg(0x8C, 0x37), reg(0x9C, 0),
                            // C4: BLOCK 4、618
                            reg(0xA4, 0x22), reg(0xA0, 0x6A), reg(0x28, 0xF0)});
}

TEST_CASE("regs: チャンネルごとに番地がずれ、$27 はチャンネル 3 だけが書く") {
    for (int channel = 0; channel < kNumTracks; ++channel) {
        CAPTURE(channel);
        RegisterLog log;
        ChannelRegs regs(channel);
        regs.writeTone(log, kInitialTone, 0);
        for (const RegisterWrite& w : log.writes) CHECK((w.address & 3) == channel);
        CHECK(log.take().size() == 29);
        regs.writePitch(log, toChipPitch(60), 0, kNoDetune);
        Writes expected{reg(0xA4 + channel, 0x22), reg(0xA0 + channel, 0x6A)};
        if (channel == 2) expected.insert(expected.begin(), reg(0x27, 0x00));
        CHECK(log.take() == expected);
        regs.writeKey(log, true);
        regs.writeKey(log, false);
        CHECK(log.take() == Writes{reg(0x28, 0xF0 | channel), reg(0x28, channel)});
    }
}

TEST_CASE("regs: 音色の 42 個の、値の全部が、正しい番地の正しいビットに書かれる") {
    struct Field {
        OpParam param;
        int address;
        int shift;
        int max;
        int mask;
    };
    // DT と SSG-EG は、値を直してから書くので別に見る
    constexpr Field kFields[] = {
        {OpParam::Ar, 0x50, 0, 31, 0x1F}, {OpParam::Dr, 0x60, 0, 31, 0x1F}, {OpParam::Sr, 0x70, 0, 31, 0x1F},
        {OpParam::Rr, 0x80, 0, 15, 0x0F}, {OpParam::Sl, 0x80, 4, 15, 0xF0}, {OpParam::Tl, 0x40, 0, 127, 0x7F},
        {OpParam::Ks, 0x50, 6, 3, 0xC0},  {OpParam::Ml, 0x30, 0, 15, 0x0F},
    };
    for (int channel = 0; channel < kNumTracks; ++channel) {
        RegisterLog all;
        ChannelRegs(channel).writeTone(all, kInitialTone, 0);
        std::map<int, int> before = contents(all.writes);

        // 変えた 1 つだけが、ほかのビットを保って書かれる。同じ値なら何も書かれない
        const auto check = [&](int index, int value, int address, int mask, int bits) {
            CAPTURE(channel);
            CAPTURE(index);
            CAPTURE(value);
            const Writes writes = changeTone(channel, kInitialTone, with(kInitialTone, index, value));
            if (kInitialTone.v[index] == value) {
                CHECK(writes.empty());
            } else {
                CHECK(writes == Writes{reg(address, (before[address] & ~mask) | bits)});
            }
        };

        for (int alg = 0; alg < 8; ++alg) check(kToneAlg, alg, 0xB0 + channel, 0x07, alg);
        for (int fb = 0; fb < 8; ++fb) check(kToneFb, fb, 0xB0 + channel, 0x38, fb << 3);
        for (int op = 0; op < kNumOps; ++op) {
            const int offset = channel + kOpOffset[op];
            for (const Field& f : kFields) {
                for (int value = 0; value <= f.max; ++value) {
                    check(toneIndex(op, f.param), value, f.address + offset, f.mask, value << f.shift);
                }
            }
            constexpr int kDt[] = {7, 6, 5, 0, 1, 2, 3};  // -3〜+3
            for (int value = 0; value < 7; ++value) {
                check(toneIndex(op, OpParam::Dt), value, 0x30 + offset, 0x70, kDt[value] << 4);
            }
            for (int value = 0; value <= 8; ++value) {
                check(toneIndex(op, OpParam::SsgEg), value, 0x90 + offset, 0xFF, value == 0 ? 0 : value + 7);
            }
        }
    }
}

TEST_CASE("regs: 音量の分は、キャリアの TL だけに足され、127 で止まる") {
    for (int alg = 0; alg < 8; ++alg) {
        const Tone tone = with(kInitialTone, kToneAlg, alg);
        for (int attenuation : {0, 1, 40, 100, 127, 207}) {
            CAPTURE(alg);
            CAPTURE(attenuation);
            RegisterLog log;
            ChannelRegs(1).writeTone(log, tone, attenuation);
            std::map<int, int> m = contents(log.writes);
            for (int op = 0; op < kNumOps; ++op) {
                const int tl = tone.v[toneIndex(op, OpParam::Tl)];
                CHECK(m[0x41 + kOpOffset[op]] == (isCarrier(alg, op) ? std::min(tl + attenuation, 127) : tl));
            }
        }
    }
}

TEST_CASE("regs: 音量だけが変わると、キャリアの TL だけが書かれる") {
    RegisterLog log;
    ChannelRegs regs(0);
    regs.writeTone(log, kInitialTone, 0);
    log.take();
    regs.writeTone(log, kInitialTone, 8);
    CHECK(log.take() == Writes{reg(0x48, 10), reg(0x4C, 18)});
    regs.writeTone(log, kInitialTone, 8);
    CHECK(log.take().empty());
}

TEST_CASE("regs: ALG を変えると、キャリアが入れ替わったオペレーターが書き直される") {
    const Tone tone = kInitialTone;  // ALG 4: キャリアは 2 と 4
    // ALG 5: 3 がキャリアに加わる。音量の分 5 が足される
    CHECK(changeTone(0, tone, with(tone, kToneAlg, 5), 5) == Writes{reg(0xB0, 0x2D), reg(0x44, 50)});
    // ALG 3: 2 がキャリアでなくなる
    CHECK(changeTone(0, tone, with(tone, kToneAlg, 3), 5) == Writes{reg(0xB0, 0x2B), reg(0x48, 2)});

    // Simple の分も入れ替わる
    ToneKnobs knobs;
    knobs.brightness = 10;
    knobs.release = 15;
    CHECK(changeTone(0, effectiveTone(tone, knobs), effectiveTone(with(tone, kToneAlg, 5), knobs)) ==
          Writes{reg(0xB0, 0x2D), reg(0x44, 45), reg(0x84, 0x44)});
}

TEST_CASE("regs: 忘れると、全部書き直す") {
    for (int channel = 0; channel < kNumTracks; ++channel) {
        RegisterLog log;
        ChannelRegs regs(channel);
        const std::int16_t slots[kNumOps] = {1, 2, 3, 4};
        const auto writeAll = [&] {
            regs.writeTone(log, kInitialTone, 3);
            regs.writePitch(log, toChipPitch(64), 2, slots);
            return log.take();
        };
        const Writes first = writeAll();
        CHECK(first.size() == (channel == 2 ? 29u + 9u : 29u + 2u));
        CHECK(writeAll().empty());
        regs.forget();
        CHECK(writeAll() == first);
    }
}

TEST_CASE("regs: 音程は、変われば上位 → 下位の両方が書かれる。下位が同じオクターブ違いの 84 組も") {
    RegisterLog log;
    ChannelRegs regs(1);
    int pairs = 0;
    for (int note = 12; note + 12 < 108; ++note) {
        CAPTURE(note);
        const ChipPitch low = toChipPitch(note), high = toChipPitch(note + 12);
        CHECK(low.fnum == high.fnum);
        regs.writePitch(log, low, 0, kNoDetune);
        log.take();
        regs.writePitch(log, high, 0, kNoDetune);
        CHECK(log.take() == Writes{reg(0xA5, high.block << 3 | high.fnum >> 8), reg(0xA1, high.fnum & 0xFF)});
        regs.writePitch(log, high, 0, kNoDetune);
        CHECK(log.take().empty());
        ++pairs;
    }
    CHECK(pairs == 84);

    // 上位が同じでも、上位から書く
    regs.writePitch(log, {4, 618}, 0, kNoDetune);
    log.take();
    regs.writePitch(log, {4, 619}, 0, kNoDetune);
    CHECK(log.take() == Writes{reg(0xA5, 0x22), reg(0xA1, 0x6B)});
}

TEST_CASE("regs: 3 チャンネルを交互に動かしても、上位と下位の間にほかのチャンネルが入らない") {
    RegisterLog log;
    ChannelRegs regs[] = {ChannelRegs(0), ChannelRegs(1), ChannelRegs(2)};
    for (int i = 0; i < 300; ++i) {
        const int channel = i % 3;
        const ChipPitch pitch = toChipPitch(12 + (i * 37) % 96);
        regs[channel].writePitch(log, pitch, 0, kNoDetune);
        Writes writes = log.take();
        if (!writes.empty() && writes.front().address == 0x27) writes.erase(writes.begin());
        if (writes.empty()) continue;
        CHECK(writes == Writes{reg(0xA4 + channel, pitch.block << 3 | pitch.fnum >> 8),
                               reg(0xA0 + channel, pitch.fnum & 0xFF)});
    }
}

TEST_CASE("regs: デチューンは F-Number に足され、BLOCK とオペレーターの DT は変わらない") {
    RegisterLog log;
    ChannelRegs regs(0);
    regs.writeTone(log, kInitialTone, 0);
    regs.writePitch(log, toChipPitch(60), 0, kNoDetune);
    log.take();
    regs.writePitch(log, toChipPitch(60), 2, kNoDetune);
    CHECK(log.take() == Writes{reg(0xA4, 0x22), reg(0xA0, 0x6C)});
    regs.writePitch(log, toChipPitch(60), -64, kNoDetune);
    CHECK(log.take() == Writes{reg(0xA4, 0x22), reg(0xA0, 0x2A)});
    regs.writePitch(log, {0, 50}, -64, kNoDetune);
    CHECK(log.take() == Writes{reg(0xA4, 0x00), reg(0xA0, 0x04)});
    regs.writePitch(log, toChipPitch(127), 64, kNoDetune);
    CHECK(log.take() == Writes{reg(0xA4, 0x3F), reg(0xA0, 0xFF)});
}

TEST_CASE("regs: FM3 Slot Detune。どれかが 0 でなければ、4 つの F-Number を別々に書く") {
    RegisterLog log;
    ChannelRegs regs(2);
    const ChipPitch c4 = toChipPitch(60);
    regs.writePitch(log, c4, 0, kNoDetune);
    CHECK(log.take() == Writes{reg(0x27, 0x00), reg(0xA6, 0x22), reg(0xA2, 0x6A)});

    const std::int16_t slots[kNumOps] = {1, -2, 3, 4};
    regs.writePitch(log, c4, 0, slots);
    CHECK(log.take() == Writes{reg(0x27, 0x40),                    //
                               reg(0xAD, 0x22), reg(0xA9, 0x6B),   // 1: 619
                               reg(0xAE, 0x22), reg(0xAA, 0x68),   // 2: 616
                               reg(0xAC, 0x22), reg(0xA8, 0x6D),   // 3: 621
                               reg(0xA6, 0x22), reg(0xA2, 0x6E)});  // 4: 622
    regs.writePitch(log, c4, 0, slots);
    CHECK(log.take().empty());

    // デチューンは 4 つに同じだけ足される
    regs.writePitch(log, c4, 2, slots);
    CHECK(log.take() == Writes{reg(0xAD, 0x22), reg(0xA9, 0x6D), reg(0xAE, 0x22), reg(0xAA, 0x6A),
                               reg(0xAC, 0x22), reg(0xA8, 0x6F), reg(0xA6, 0x22), reg(0xA2, 0x70)});

    // 1 つだけ変えると、その組だけ
    const std::int16_t one[kNumOps] = {1, 200, 3, 4};
    regs.writePitch(log, c4, 2, one);
    CHECK(log.take() == Writes{reg(0xAE, 0x23), reg(0xAA, 0x34)});

    // 全部 0 に戻すと、$A8〜$AE には書かない
    regs.writePitch(log, c4, 0, kNoDetune);
    CHECK(log.take() == Writes{reg(0x27, 0x00), reg(0xA6, 0x22), reg(0xA2, 0x6A)});

    // 足した後で 4〜2047 に丸める
    const std::int16_t wide[kNumOps] = {-255, 255, 0, 0};
    regs.writePitch(log, {0, 200}, 0, wide);
    std::map<int, int> m = contents(log.take());
    CHECK((m[0xAD] << 8 | m[0xA9]) == 4);
    CHECK((m[0xAE] << 8 | m[0xAA]) == 455);
    regs.writePitch(log, {7, 2000}, 0, wide);
    m = contents(log.take());
    CHECK((m[0xAD] << 8 | m[0xA9]) == (7 << 11 | 1745));
    CHECK((m[0xAE] << 8 | m[0xAA]) == (7 << 11 | 2047));
}

TEST_CASE("regs: FM3 Slot Detune は、チャンネル 1、2 では使わない") {
    const std::int16_t slots[kNumOps] = {1, 2, 3, 4};
    for (int channel : {0, 1}) {
        RegisterLog a, b;
        ChannelRegs(channel).writePitch(a, toChipPitch(60), 0, slots);
        ChannelRegs(channel).writePitch(b, toChipPitch(60), 0, kNoDetune);
        CHECK(a.writes == b.writes);
        CHECK(a.writes.size() == 2);
    }
}

TEST_CASE("regs: 書く間、メモリを確保しない") {
    Chip chip;
    ChannelRegs regs(2);
    const std::int16_t slots[kNumOps] = {1, 2, 3, 4};
    ToneKnobs knobs;
    const long before = allocationCount();
    for (int i = 0; i < 100; ++i) {
        knobs.brightness = i % 32;
        const int attenuation = velocityAttenuation(velocityToInt(i / 100.0), VolumeSteps::Smooth) +
                                volumeAttenuation(100) + echoAttenuation(-i / 10.0);
        regs.writeTone(chip, effectiveTone(kInitialTone, knobs), attenuation);
        regs.writePitch(chip, toChipPitch(i), i % 64, slots);
        regs.writeKey(chip, i % 2 == 0);
    }
    regs.forget();
    CHECK(allocationCount() == before);
}

TEST_CASE("regs と Chip: A4 が 440.1 Hz、C4 → C5 が 523 Hz。3 チャンネルとも") {
    for (int channel = 0; channel < kNumTracks; ++channel) {
        CAPTURE(channel);
        Player p;
        p.regs = ChannelRegs(channel);
        p.press(sineTone(), 69);
        CHECK(frequencyOf(p.record(4)) == doctest::Approx(440.104).epsilon(2e-5));
        p.regs.writePitch(p.chip, toChipPitch(60), 0, kNoDetune);
        p.record(0.01);
        CHECK(frequencyOf(p.record(2)) == doctest::Approx(261.5).epsilon(2e-4));
        p.regs.writePitch(p.chip, toChipPitch(72), 0, kNoDetune);
        p.record(0.01);
        CHECK(frequencyOf(p.record(2)) == doctest::Approx(523.1).epsilon(2e-4));
    }
}

TEST_CASE("regs と Chip: FM3 Slot Detune のずれが、そのオペレーターの音に出る") {
    for (int op = 0; op < kNumOps; ++op) {
        CAPTURE(op);
        Tone tone = sineTone();
        for (int o = 0; o < kNumOps; ++o) tone.v[toneIndex(o, OpParam::Tl)] = o == op ? 0 : 127;
        std::int16_t slots[kNumOps] = {10, 20, 30, 40};
        Chip chip;
        ChannelRegs regs(2);
        regs.writeTone(chip, tone, 0);
        regs.writePitch(chip, toChipPitch(69), 0, slots);
        regs.writeKey(chip, true);
        std::vector<int> x(static_cast<std::size_t>(kChipRate * 2));
        for (int& v : x) v = chip.clock();
        const double expected = (1040 + slots[op]) * 8.0 * kChipRate / (1 << 20);
        CHECK(frequencyOf(x) == doctest::Approx(expected).epsilon(1e-4));
    }
}

TEST_CASE("regs と Chip: 初期の音色で Release を右に回し切っても、離して 5 秒以内に -48 dB を下回る") {
    ToneKnobs knobs;
    knobs.release = 15;
    Player p;
    p.press(effectiveTone(kInitialTone, knobs), 60);
    p.record(0.3);
    const int held = peakOf(p.record(0.02));
    p.regs.writeKey(p.chip, false);
    p.record(4.9);
    CHECK(held > 1000);
    CHECK(peakOf(p.record(0.1)) < held * std::pow(10.0, -48.0 / 20.0));
}

TEST_CASE("regs と Chip: 初期の音色で Attack を右に回し切っても、2 秒以内に山の 90% に届く") {
    ToneKnobs knobs;
    knobs.attack = 31;
    Player p;
    p.press(effectiveTone(kInitialTone, knobs), 60);
    const std::vector<int> x = p.record(6);
    const int peak = peakOf(x);
    CHECK(peak > 1000);
    const auto reached = std::find_if(x.begin(), x.end(), [&](int v) { return std::abs(v) >= peak * 0.9; });
    const double seconds = static_cast<double>(reached - x.begin()) / kChipRate;
    CHECK(seconds < 2.0);
    CHECK(seconds > 0.1);  // つまみが効いている
}
