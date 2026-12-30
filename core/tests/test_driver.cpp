#include "driver.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <random>
#include <vector>

#include "alloc_counter.h"
#include "attenuation.h"
#include "doctest.h"
#include "driver_rig.h"
#include "driver_score.h"
#include "note_orders.h"

using namespace rpf;

namespace {

void poly(DriverRig& rig) { rig.set(ParamId::Mode, 1); }

int tlOf(DriverRig& rig, int address, int base) { return rig.reg(address) - base; }

}  // namespace

TEST_CASE("Driver: チャンネル 1〜3 が Track 1〜3 = チップのチャンネル 1〜3 で、4〜16 は鳴らさない") {
    for (int channel = 0; channel < 16; ++channel) {
        CAPTURE(channel);
        DriverRig rig;
        rig.run(5);
        CHECK(rig.log.writes.empty());
        rig.on(C, channel);
        rig.run(5);
        rig.off(C, channel);
        rig.run(5);
        const auto writes = rig.take();
        if (channel >= 3) {
            CHECK(writes.empty());
            continue;
        }
        CHECK(turnsOf(writes, channel) == Turns{{5, C}, {10, kNone}});
        for (const RegisterWrite& w : writes) {
            const int owner = w.address == 0x28 ? w.data & 3 : belongsTo(w.address, channel) ? channel : -1;
            CHECK(owner == channel);
        }
    }
    DriverRig rig;
    rig.driver.noteOn(-1, C, 1.0);
    rig.driver.noteOn(16, C, 1.0);
    rig.driver.noteOn(0, -1, 1.0);
    rig.driver.noteOn(0, 128, 1.0);
    rig.driver.noteOn(0, C, 1.1);
    rig.driver.noteOn(0, C, -0.1);
    rig.driver.noteOn(0, C, std::numeric_limits<double>::quiet_NaN());
    rig.driver.noteOff(-1, C);
    rig.driver.noteOff(16, C);
    rig.driver.noteOff(0, 128);
    rig.run(5);
    CHECK(rig.log.writes.empty());
}

TEST_CASE("Driver: Poly は 16 チャンネルの全部を受け、範囲外は無視する") {
    for (int channel = -1; channel <= 16; ++channel) {
        CAPTURE(channel);
        DriverRig rig;
        poly(rig);
        rig.on(C, channel);
        rig.run(5);
        rig.off(C, channel);
        rig.run(5);
        CHECK(turnsOf(rig.take(), 0) == (channel < 0 || channel > 15 ? Turns{} : Turns{{0, C}, {5, kNone}}));
    }
}

TEST_CASE("Driver: 初めの発音の書く順(DESIGN §4.3)") {
    DriverRig rig;
    rig.on(C, 2);
    rig.on(E, 0);
    rig.run();
    std::vector<int> addresses;
    for (const RegisterWrite& w : rig.log.writes) {
        addresses.push_back(w.address);
        CHECK(w.chip == 0);  // 無音からは待たない
    }
    std::vector<int> expected;
    for (int ch : {0, 2}) {
        expected.push_back(0xB0 + ch);
        for (int op : {0, 8, 4, 12})
            for (int kind = 0x30; kind <= 0x90; kind += 0x10) expected.push_back(kind + op + ch);
        if (ch == 2) expected.push_back(0x27);
        for (int address : {0xA4 + ch, 0xA0 + ch, 0x28}) expected.push_back(address);
    }
    CHECK(addresses == expected);
}

TEST_CASE("Driver: 1 トラック 1 音の場面(DESIGN §3.3 の表)が、届く順によらない") {
    SUBCASE("A、B、A で、古い A のオフと新しい A のオンが同じ位置") {
        check({{0, {on(A)}}, {10, {on(B)}}, {20, {off(B)}}, {40, {off(A), on(A)}}, {50, {off(A)}}},
              {{{0, A}, {10, B}, {20, kNone}, {40, A}, {50, kNone}}});
    }
    SUBCASE("打ち直した A は、古い A のオフで切れない") {
        check({{0, {on(A)}}, {10, {on(B)}}, {20, {on(A)}}, {30, {off(A)}}, {35, {off(B)}}, {50, {off(A)}}},
              {{{0, A}, {10, B}, {20, A}, {50, kNone}}});
    }
    SUBCASE("長さ 0") {
        check({{0, {on(C), off(C)}}}, {});
        check({{0, {on(C)}}, {10, {on(D), off(D)}}}, {{{0, C}}});
    }
    SUBCASE("C のオフと D のオンが同じ位置") {
        check({{0, {on(C)}}, {10, {off(C), on(D)}}, {20, {off(D)}}}, {{{0, C}, {10, D}, {20, kNone}}});
    }
    SUBCASE("同じ音程の連打で、鳴らし直しが 1 回") {
        check({{0, {on(C)}}, {10, {off(C), on(C)}}, {20, {off(C)}}}, {{{0, C}, {10, C}, {20, kNone}}});
    }
    SUBCASE("A [0, 50]、B [20, 30]、A [40, 80]") {
        check({{0, {on(A)}}, {20, {on(B)}}, {30, {off(B)}}, {40, {on(A)}}, {50, {off(A)}}, {80, {off(A)}}},
              {{{0, A}, {20, B}, {30, kNone}, {40, A}, {80, kNone}}});
    }
    SUBCASE("同じ位置に 2 音なら高い方") { check({{0, {on(C), on(E)}}}, {{{0, E}}}); }
    SUBCASE("止めた音には戻らない") {
        check({{0, {on(C)}}, {10, {on(D)}}, {20, {off(D)}}}, {{{0, C}, {10, D}, {20, kNone}}});
    }
    SUBCASE("3 トラックは互いに関係しない") {
        check({{0, {on(C, 100, 0), on(E, 100, 1), on(G, 100, 2)}}, {10, {off(C, 0), on(D, 100, 1), off(G, 2)}}},
              {{{0, C}, {10, kNone}}, {{0, E}, {10, D}}, {{0, G}, {10, kNone}}});
    }
}

TEST_CASE("Driver: 和音の場面(DESIGN §3.4 の表)が、届く順によらない") {
    const Position ceg{on(C), on(E), on(G)};
    const Turn none{10, kNone};
    SUBCASE("C・G は押したまま、E → F") {
        check({{0, ceg}, {10, {off(E), on(F)}}}, {{{0, C}}, {{0, E}, {10, F}}, {{0, G}}}, poly);
    }
    SUBCASE("C は押したまま、E・G → F・A") {
        check({{0, ceg}, {10, {off(E), off(G), on(F), on(A)}}}, {{{0, C}}, {{0, E}, {10, F}}, {{0, G}, {10, A}}}, poly);
    }
    SUBCASE("C E G → C F A で、C も打ち直し") {
        check({{0, ceg}, {10, {off(C), off(E), off(G), on(C), on(F), on(A)}}},
              {{{0, C}, {10, C}}, {{0, E}, {10, F}}, {{0, G}, {10, A}}}, poly);
    }
    SUBCASE("4 音めは一番古い音を止める。押し直した C は、2 回めのオフで切れる") {
        check({{0, {on(C)}}, {1, {on(E)}}, {2, {on(G)}}, {10, {on(B)}}, {20, {off(B)}}, {30, {on(C)}}, {40, {off(C)}}, {50, {off(C)}}},
              {{{0, C}, {10, B}, {20, kNone}, {30, C}, {50, kNone}}, {{1, E}}, {{2, G}}}, poly);
    }
    SUBCASE("C E G の後、同じ位置で G を離して A") {
        check({{0, ceg}, {10, {off(G), on(A)}}}, {{{0, C}}, {{0, E}}, {{0, G}, {10, A}}}, poly);
    }
    SUBCASE("同じ位置に 4 音") {
        check({{0, {on(C), on(E), on(G), on(B)}}}, {{{0, B}}, {{0, E}}, {{0, G}}}, poly);
    }
    SUBCASE("長さ 0、余分なオフ") {
        check({{0, {on(C), off(C)}}, {10, {off(D)}}, {20, {on(D)}}}, {{{20, D}}}, poly);
    }
    SUBCASE("離した声は、離したのが古い順に使う") {
        check({{0, ceg}, {5, {off(G)}}, {10, {off(C)}}, {20, {on(D)}}, {21, {on(F)}}},
              {{{0, C}, none, {21, F}}, {{0, E}}, {{0, G}, {5, kNone}, {20, D}}}, poly);
    }
}

TEST_CASE("Driver: 無作為の場面で、届く順を変えても書かれる列が同じ") {
    std::mt19937 rng(5);
    int differences = 0;
    for (int scene = 0; scene < 300; ++scene) {
        Timeline timeline = randomTimeline(rng, 12, 6, 6);
        std::vector<int> times;
        for (int now = 0; times.size() < timeline.size(); now += 1 + static_cast<int>(rng() % 20)) times.push_back(now);
        for (Position& p : timeline)
            for (NoteEvent& e : p) e.source = static_cast<int>(rng() % 3);
        const double rate = kRates[scene % 3];
        const Setup setup = scene % 2 ? Setup(poly) : Setup([](DriverRig&) {});
        const auto first = play(times, timeline, setup, rate);
        for (int i = 0; i < 4; ++i) {
            for (Position& p : timeline) std::shuffle(p.begin(), p.end(), rng);
            differences += !sameTimes(play(times, timeline, setup, rate), first);
        }
    }
    CHECK(differences == 0);
}

// ---- 鳴らし直しの待ち(DESIGN §4.1) ----

TEST_CASE("待ち: 離すと押すの間にチップが 1 回以上進み、その間はそのチャンネルに書かない") {
    const std::function<void(DriverRig&)> scenes[] = {
        [](DriverRig& r) { r.off(C, 1), r.run(), r.on(C + 12, 1, 90); },  // 離した次のサンプルで別の音
        [](DriverRig& r) { r.off(C, 1), r.on(C + 12, 1, 90); },           // 同じサンプルで離して押す
        [](DriverRig& r) { r.on(C + 12, 1, 90); },                        // 押したまま次の音
    };
    for (double rate : kRates) {
        int waits[3] = {};
        for (int phase = 0; phase < 40; ++phase) {
            for (int i = 0; i < 3; ++i) {
                DriverRig rig(rate);
                rig.run(phase);
                rig.on(C, 1);
                rig.run(200);
                rig.take();
                scenes[i](rig);
                const long struck = rig.log.chip;
                rig.set(1, TrackParam::Volume, 100);  // 待ちの間のつまみも、押す時にまとめて書く
                rig.run(50);
                const auto writes = rig.take();
                const auto keys = keysOf(writes, 1);
                REQUIRE(keys.size() == 2);
                CHECK_FALSE(keys[0].down);
                CHECK(keys[1].down);
                CHECK(keys[1].chip > keys[0].chip);
                CHECK(keys[1].chip - keys[0].chip <= (i == 0 ? 3 : 1));  // 待つのは 1 回だけ
                waits[i] += keys[1].chip > struck;
                CHECK(turnsOf(writes, 1).back().pitch == C + 12);
                // 離した後に書かれた物は、全部、押す瞬間のもの
                for (const RegisterWrite& w : writes) {
                    if (!belongsTo(w.address, 1)) continue;
                    CHECK(w.chip == keys[1].chip);
                    CHECK(w.host == keys[1].host);
                }
            }
        }
        CAPTURE(rate);
        // 離した次のサンプルで待つのは、間にチップが進まなかった時だけ
        CHECK((waits[0] > 0) == (rate > 90000.0));
        CHECK(waits[0] < 40);
        CHECK(waits[1] == 40);
        CHECK(waits[2] == 40);
    }
}

TEST_CASE("待ち: 待っている間に離されたら押さず、前の音は何も変わらない") {
    for (double rate : {96000.0, 192000.0}) {
        int abandoned = 0;
        for (int phase = 0; phase < 40; ++phase) {
            for (bool toPoly : {false, true}) {  // Mode を変えた時は、来た音の設定が前の音と違う
                DriverRig rig(rate);
                rig.set(2, TrackParam::Volume, 90);
                rig.set(slotDetuneParam(1), 40);
                rig.run(phase);
                rig.on(C, 2);
                rig.run(200);
                rig.take();
                if (toPoly) rig.set(ParamId::Mode, 1);
                rig.on(G, 0, 10), rig.on(A, 0, 10), rig.on(B, 2, 10);
                rig.run();
                const bool pressed = keysOf(rig.log.writes, 2).back().down;
                rig.off(G, 0), rig.off(A, 0), rig.off(B, 2), rig.off(C, 2);
                rig.run(300);
                const auto writes = rig.take();
                CHECK_FALSE(keysOf(writes, 2).back().down);
                if (pressed) continue;
                ++abandoned;
                CHECK(keysOf(writes, 2).size() == 1);
                for (const RegisterWrite& w : writes) CHECK_FALSE(belongsTo(w.address, 2));
            }
        }
        CAPTURE(rate);
        CHECK(abandoned > 10);
    }
}

TEST_CASE("待ち: 音でも、鳴らし直しの直後に減衰がやり直されている") {
    for (double rate : kRates) {
        const int half = static_cast<int>(rate / 2), window = static_cast<int>(rate / 50);
        for (int phase = 0; phase < 40; ++phase) {
            DriverRig rig(rate);
            rig.run(phase);
            std::size_t start = rig.sound.size();
            rig.on(A);
            rig.run(window);
            const int fresh = rig.peakSince(start);
            rig.run(half);
            start = rig.sound.size();
            rig.run(window);
            const int decayed = rig.peakSince(start);
            rig.off(A);
            rig.run();
            start = rig.sound.size();
            rig.on(A);
            rig.run(window);
            CHECK(decayed < 0.7 * fresh);
            CHECK(rig.peakSince(start) > 0.95 * fresh);
        }
    }
}

// ---- 音程 ----

TEST_CASE("ベンド: 声 n は source n-1 の値で動き、幅は全体で 1 つ") {
    DriverRig rig;
    rig.on(C, 0), rig.on(E, 1), rig.on(G, 2);
    rig.run();
    rig.take();
    rig.driver.setBend(1, 0.5);
    rig.run(3);
    CHECK(rig.take() == DriverRig::Writes{{0xA5, pairOf(E + 1) >> 8, 0, 0}, {0xA1, pairOf(E + 1) & 0xFF, 0, 0}});
    rig.set(ParamId::BendRange, 12);
    rig.run();
    CHECK(rig.pitchPair(1) == pairOf(E + 6));
    CHECK(rig.pitchPair(0) == pairOf(C));
    rig.driver.setBend(1, -7.0);  // 丸める
    rig.run();
    CHECK(rig.pitchPair(1) == pairOf(E - 12));
    rig.driver.setBend(1, std::numeric_limits<double>::quiet_NaN());
    rig.driver.setBend(-1, 1.0);
    rig.driver.setBend(4, 1.0);
    rig.driver.setBend(3, 1.0);  // Track モードでは、どの声も使わない
    rig.run();
    CHECK(rig.pitchPair(0) == pairOf(C));
    CHECK(rig.pitchPair(1) == pairOf(E - 12));
    CHECK(rig.pitchPair(2) == pairOf(G));
    // 余韻にも効く
    rig.off(E, 1);
    rig.run();
    rig.driver.setBend(1, 0.0);
    rig.run();
    CHECK(rig.pitchPair(1) == pairOf(E));
}

TEST_CASE("ベンド: Poly では、音符が来たチャンネルの値が効く") {
    DriverRig rig;
    poly(rig);
    rig.driver.setBend(1, 1.0);
    rig.driver.setBend(3, -1.0);
    rig.on(C, 0), rig.on(E, 1), rig.on(G, 9);
    rig.run();
    CHECK(rig.pitchPair(0) == pairOf(C));
    CHECK(rig.pitchPair(1) == pairOf(E + 2));
    CHECK(rig.pitchPair(2) == pairOf(G - 2));
}

TEST_CASE("デチューン: オンの間、F-Number に段がそのまま足される") {
    DriverRig rig;
    rig.on(C, 0), rig.on(C, 1);
    rig.run();
    rig.set(0, TrackParam::Detune, 5);
    rig.take();
    rig.run();
    CHECK(rig.take().empty());  // スイッチがオフ
    rig.set(0, TrackParam::DetuneSw, 1);
    rig.run();
    CHECK(rig.take().size() == 2);  // F-Number だけ
    CHECK(rig.pitchPair(0) == pairOf(C) + 5);
    CHECK(rig.pitchPair(1) == pairOf(C));
    rig.set(0, TrackParam::DetuneSw, 0);
    rig.run();
    CHECK(rig.pitchPair(0) == pairOf(C));
    rig.set(0, TrackParam::DetuneSw, 1);
    rig.run();
    CHECK(rig.pitchPair(0) == pairOf(C) + 5);
    // 範囲に丸まる。BLOCK は変わらない
    rig.set(0, TrackParam::Detune, 64);
    rig.on(127, 0);
    rig.run();
    CHECK(rig.pitchPair(0) == (7 << 11 | 2047));
}

// ---- Poly の設定 ----

TEST_CASE("Poly: 3 チャンネルとも Track 1 の設定で鳴る") {
    DriverRig rig;
    poly(rig);
    for (int track = 0; track < 3; ++track) {
        rig.set(track, TrackParam::Alg, track + 1);
        rig.set(track, TrackParam::Volume, 127 - track);
        rig.set(track, TrackParam::DetuneSw, 1);
        rig.set(track, TrackParam::Detune, 10 * track);
    }
    rig.set(slotDetuneParam(1), 40);
    rig.on(C, 5), rig.on(E, 0), rig.on(G, 2);
    rig.run();
    for (int ch = 0; ch < 3; ++ch) {
        CHECK((rig.reg(0xB0 + ch) & 7) == 1);
        CHECK(rig.reg(kTl4 + ch) == 10);
        for (int address = 0x30; address < 0xA0; address += 4)
            if ((address & 0xF) + ch < 16) CHECK(rig.reg(address + ch) == rig.reg(address));
    }
    CHECK(rig.pitchPair(0) == pairOf(C));
    CHECK(rig.pitchPair(2) == pairOf(G));
    CHECK(rig.reg(0x27) == 0);
    CHECK(rig.reg(0xA8) == -1);
    rig.take();
    rig.set(1, TrackParam::Volume, 5);
    rig.run();
    CHECK(rig.take().empty());
    rig.set(0, TrackParam::Volume, 120);
    rig.run();
    CHECK(rig.take().size() == 3);  // 声ごとに、キャリア 1 つ
}

TEST_CASE("Mode を変えると全部の鍵が離れ、余韻は前のトラックの設定のまま") {
    DriverRig rig;
    rig.set(1, TrackParam::Fb, 2);
    rig.set(slotDetuneParam(1), 40);
    rig.on(C, 0), rig.on(E, 1), rig.on(G, 2);
    rig.run(20);
    CHECK(rig.reg(0x27) == 0x40);
    rig.take();
    rig.set(ParamId::Mode, 1);
    rig.run(20);
    auto writes = rig.take();
    REQUIRE(writes.size() == 3);
    for (int ch = 0; ch < 3; ++ch) CHECK((writes[static_cast<std::size_t>(ch)] == RegisterWrite{0x28, ch, 0, 0}));
    // 余韻は、鳴っていたトラックのつまみに従う
    rig.set(0, TrackParam::Fb, 7);
    rig.set(1, TrackParam::Fb, 3);
    rig.run();
    writes = rig.take();
    REQUIRE(writes.size() == 2);
    CHECK(writes[0].address == 0xB0);
    CHECK(writes[1].address == 0xB1);
    CHECK((writes[1].data >> 3) == 3);
    // 前の音のオフは何もしない。前の音と同じ音程でも、未使用の声から割り振る
    rig.off(C, 0), rig.off(E, 1), rig.off(G, 2);
    rig.run();
    CHECK(rig.take().empty());
    rig.on(G), rig.on(A), rig.on(B);
    rig.run(3);
    CHECK(turnsOf(rig.log.writes, 0).back().pitch == G);
    CHECK((rig.reg(0xB1) >> 3) == 7);
    CHECK(rig.reg(0x27) == 0);
    CHECK(rig.pitchPair(2) == pairOf(B));
    // 同じ位置の Mode の後のノートは、新しい Mode で受ける
    rig.set(ParamId::Mode, 0);
    rig.on(C, 2);
    rig.run(3);
    rig.take();
    CHECK(rig.reg(0x27) == 0x40);
    CHECK(rig.reg(0xAE) == (pairOf(C, 40) >> 8));
    // 同じ値を書いても何も起きない
    rig.set(ParamId::Mode, 0);
    rig.run(3);
    CHECK(rig.take().empty());
}

TEST_CASE("Mode を変えた位置の未処理のノートは捨てる") {
    DriverRig rig;
    rig.on(C);
    rig.set(ParamId::Mode, 1);
    rig.run(5);
    rig.set(ParamId::Mode, 0);
    rig.run(5);
    CHECK(rig.take().empty());
}

TEST_CASE("Mode を変えて戻すと、押さえていた音も、声の割り振りも残っていない") {
    DriverRig rig;
    poly(rig);
    rig.on(C), rig.on(E), rig.on(G);
    rig.run(5);
    rig.set(ParamId::Mode, 0);
    rig.run(5);
    poly(rig);
    rig.run(5);
    rig.take();
    rig.on(G);  // 前に G を鳴らした声 3 ではなく、声 1
    rig.run(5);
    rig.off(G);  // 前の G の分が残っていれば、切れない
    rig.run(5);
    const auto keys = keysOf(rig.take());
    REQUIRE(keys.size() == 2);
    CHECK(keys[0].channel == 0);
    CHECK_FALSE(keys[1].down);
}

// ---- 音量と、つまみを変えた時 ----

TEST_CASE("ベロシティ: 鍵を押す時に決まり、オフなら足されない") {
    DriverRig rig;
    for (int velocity : {1, 7, 8, 64, 100, 119, 120, 127}) {
        CAPTURE(velocity);
        rig.set(ParamId::Velocity, 1);
        rig.set(ParamId::VolumeSteps, 0);
        rig.on(C, 0, velocity);
        rig.run(3);
        const int sixteen = velocityAttenuation(velocity, VolumeSteps::Sixteen);
        const int smooth = velocityAttenuation(velocity, VolumeSteps::Smooth);
        CHECK(tlOf(rig, kTl2, 2) == sixteen);
        CHECK(tlOf(rig, kTl4, 10) == sixteen);
        CHECK(rig.reg(0x40) == 38);  // キャリアでない
        // 鳴っている途中の切り替えは、覚えているベロシティからすぐ書き直す
        rig.set(ParamId::VolumeSteps, 1);
        rig.run();
        CHECK(tlOf(rig, kTl2, 2) == smooth);
        rig.set(ParamId::Velocity, 0);
        rig.run();
        CHECK(tlOf(rig, kTl2, 2) == 0);
        CHECK(tlOf(rig, kTl4, 10) == 0);
        rig.set(ParamId::Velocity, 1);
        rig.run();
        CHECK(tlOf(rig, kTl2, 2) == smooth);
        // 離しても変わらない
        rig.off(C);
        rig.run();
        CHECK(tlOf(rig, kTl2, 2) == smooth);
    }
    // 別のトラックの音符では変わらない
    rig.on(C, 0, 64);
    rig.run(3);
    const int before = rig.reg(kTl2);
    rig.on(D, 1, 127);
    rig.on(C, 0, 1), rig.off(C, 0), rig.off(C, 0);  // 長さ 0
    rig.run(3);
    CHECK(rig.reg(kTl2) == before);
}

TEST_CASE("Volume はどちらの Volume Steps でも 1 刻みで効く") {
    for (int steps : {0, 1}) {
        DriverRig rig;
        rig.set(ParamId::VolumeSteps, steps);
        rig.on(C);
        for (int volume = 127; volume >= 0; --volume) {
            rig.set(0, TrackParam::Volume, volume);
            rig.run();
            REQUIRE(rig.reg(kTl2) == std::min(127, 2 + 127 - volume));
        }
    }
}

TEST_CASE("値を変えたら、そのサンプルで 1 回だけ書く。同じ値は書かない") {
    DriverRig rig;
    rig.on(C, 1);
    rig.run(10);
    rig.take();
    rig.set(opParam(1, 1, OpParam::Tl), 33);
    rig.run(10);
    auto writes = rig.take();
    REQUIRE(writes.size() == 1);
    CHECK(writes[0] == RegisterWrite{kTl2 + 1, 33, 0, 0});
    CHECK(writes[0].host == 10);
    rig.set(opParam(1, 1, OpParam::Tl), 33);
    rig.run(10);
    CHECK(rig.take().empty());
    // Simple のつまみは、鳴る値だけを変える
    rig.set(1, TrackParam::Brightness, 8);
    rig.run(10);
    CHECK(rig.take() == DriverRig::Writes{{0x41, 30, 0, 0}, {0x45, 37, 0, 0}});
    rig.set(1, TrackParam::Release, -15);
    rig.run(10);
    CHECK(rig.take() == DriverRig::Writes{{0x89, 0x2F, 0, 0}, {0x8D, 0x3F, 0, 0}});
    // ALG を変えると、キャリアが入れ替わったオペレーターの値も書き直す
    rig.set(1, TrackParam::Alg, 0);
    rig.run();
    writes = rig.take();
    CHECK(writes == DriverRig::Writes{{0xB1, 5 << 3, 0, 0}, {kTl2 + 1, 25, 0, 0}, {0x89, 0x27, 0, 0}});
    // まだ鳴らしていないトラックには書かない
    rig.set(0, TrackParam::Alg, 0);
    rig.run();
    CHECK(rig.take().empty());
}

TEST_CASE("Driver: 確保しない") {
    DriverRig rig(96000.0);
    rig.sound.reserve(200000);
    rig.log.writes.reserve(200000);
    const long before = allocationCount();
    for (int i = 0; i < 3000; ++i) {
        if (i % 700 == 0) rig.set(ParamId::Mode, (i / 700) % 2);
        rig.on(40 + i % 50, i % 4, 1 + i % 127);
        if (i % 3 == 0) rig.off(40 + i % 41, i % 4);
        rig.set(0, TrackParam::Fb, i % 8);
        rig.driver.setBend(0, (i % 100) / 100.0);
        rig.run(1);
    }
    CHECK(allocationCount() == before);
}
