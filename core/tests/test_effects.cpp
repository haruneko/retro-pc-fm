#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <random>
#include <string>
#include <vector>

#include "alloc_counter.h"
#include "attenuation.h"
#include "doctest.h"
#include "driver_rig.h"
#include "driver_score.h"

// ドライバーの工夫(ビブラート、高速切り替え、疑似エコー)を、レジスタの列で見る(DESIGN §3.8、§3.12、§3.14)。

using namespace rpf;
using Writes = DriverRig::Writes;

namespace {

constexpr double kRate = 48000.0;
constexpr int kMs = 48;  // 1 ms のサンプル数

void vib(DriverRig& rig, double delayMs, double rateHz, double cents, int track = 0) {
    rig.set(track, TrackParam::VibDelay, delayMs);
    rig.set(track, TrackParam::VibRate, rateHz);
    rig.set(track, TrackParam::VibDepth, cents);
    rig.set(track, TrackParam::Vib, 1);
}

// 1 区間が 1 ms = 48 サンプルの高速切り替え。
void arpTime(DriverRig& rig) {
    rig.set(ParamId::ArpMode, 0);
    rig.set(ParamId::ArpTime, 1);
}
void arp(DriverRig& rig) {
    arpTime(rig);
    rig.set(0, TrackParam::Arp, 1);
}

void arpPressOrder(DriverRig& rig) {
    arp(rig);
    rig.set(ParamId::ArpOrder, 1);
}

void echo(DriverRig& rig, int track = 0) { rig.set(track, TrackParam::Echo, 1); }
void nextNote(DriverRig& rig) {
    rig.set(ParamId::EchoEnd, 1);
    rig.driver.setPlaying(true);
}
constexpr int kEcho = 11;            // 初期値の Echo Level -4 で TL に足す数
constexpr int kEchoTime = 400 * kMs;  // Echo Time の初期値

// 初期の音色の、キャリア 2 つの TL に書く 2 つ。
Writes carriers(int channel, int added) {
    return {{kTl2 + channel, 2 + added, 0, 0}, {kTl4 + channel, 10 + added, 0, 0}};
}
RegisterWrite keyOff(int channel) { return {0x28, channel, 0, 0}; }

int addedTl(DriverRig& rig, int channel) { return rig.reg(kTl2 + channel) - 2; }

}  // namespace

// ---- ビブラート ----

namespace {

// 鳴らし直しから n サンプル後の値(セント)。遅れの後、0 から上がる三角波。
double vibratoAt(int n, int delay, int period, double cents) {
    if (n < delay) return 0.0;
    const double phase = std::fmod(static_cast<double>(n - delay) / period + 0.25, 1.0);
    return cents * (1.0 - 4.0 * std::fabs(phase - 0.5));
}

}  // namespace

TEST_CASE("ビブラート: 遅れの後、Rate の周期で Depth の分だけ上下する。上から始まる") {
    for (double rate : {48000.0, 192000.0}) {
        DriverRig rig(rate);
        const int ms = static_cast<int>(rate) / 1000;
        vib(rig, 10, 20, 100);
        rig.run(3);
        for (int pitch : {C, A}) {  // 2 回めは鳴らし直しで、遅れから数え直す
            rig.on(pitch);
            int wrong = 0, highest = 0, lowest = 1 << 14;
            for (int n = 0; n < 130 * ms; ++n) {
                rig.run();
                if (n < 4) continue;  // 待ちの間は前の音のまま
                const int pair = rig.pitchPair(0);
                const auto is = [&](int m) {
                    return pair == pairOf(pitch + vibratoAt(m, 10 * ms, 50 * ms, 100) / 100);
                };
                wrong += !is(n) && !is(n - 1) && !is(n + 1);  // 段の境目は、計算の誤差で 1 サンプルずれうる
                highest = std::max(highest, pair);
                lowest = std::min(lowest, pair);
            }
            CHECK(wrong == 0);
            CHECK(highest == pairOf(pitch + 1));
            CHECK(lowest == pairOf(pitch - 1));
        }
    }
}

TEST_CASE("ビブラート: つまみはトラックごと") {
    DriverRig rig(kRate);
    vib(rig, 5, 20, 50, 0), vib(rig, 1, 7, 100, 1), vib(rig, 0, 3, 200, 2);
    for (int ch = 0; ch < 3; ++ch) rig.on(C, ch);
    rig.run(200 * kMs);
    const Writes together = rig.take();
    const double knobs[3][3] = {{5, 20, 50}, {1, 7, 100}, {0, 3, 200}};
    for (int ch = 0; ch < 3; ++ch) {
        DriverRig alone(kRate);  // 同じつまみを Track 1 で鳴らした列
        vib(alone, knobs[ch][0], knobs[ch][1], knobs[ch][2]);
        alone.on(C);
        alone.run(200 * kMs);
        const Turns turns = turnsOf(together, ch);
        CHECK(turns.size() > 10);
        CHECK(turns == turnsOf(alone.take(), 0));
    }
}

TEST_CASE("ビブラート: スイッチがオフなら動かないが、時計は進む") {
    DriverRig rig(kRate), always(kRate);
    vib(rig, 5, 20, 100);
    vib(always, 5, 20, 100);
    rig.set(0, TrackParam::Vib, 0);
    rig.on(C), always.on(C);
    rig.run(20 * kMs), always.run(20 * kMs);
    CHECK(rig.pitchPair(0) == pairOf(C));
    CHECK(always.pitchPair(0) != pairOf(C));
    rig.set(0, TrackParam::Vib, 1);
    rig.run(), always.run();
    CHECK(rig.pitchPair(0) == always.pitchPair(0));
    rig.take(), always.take();
    rig.run(100 * kMs), always.run(100 * kMs);
    CHECK(rig.take() == always.take());
    rig.set(0, TrackParam::Vib, 0);
    rig.run();
    CHECK(rig.pitchPair(0) == pairOf(C));
}

TEST_CASE("ビブラート: 余韻にも効き、鍵にもほかのトラックにも触らない") {
    DriverRig rig(kRate);
    vib(rig, 0, 20, 100, 1);
    rig.on(C, 0), rig.on(C, 1);
    rig.run(10);
    rig.off(C, 1);
    rig.run(1);
    rig.take();
    rig.run(50 * kMs);
    const Writes writes = rig.take();
    CHECK(writes.size() > 20);
    for (const RegisterWrite& w : writes) CHECK((w.address == 0xA1 || w.address == 0xA5));
}

TEST_CASE("ビブラート: 待ちの間に離された音は、前の音の揺れを変えない") {
    int abandoned = 0;
    for (int phase = 0; phase < 40; ++phase) {
        DriverRig rig(192000.0), alone(192000.0);
        for (DriverRig* r : {&rig, &alone}) {
            vib(*r, 1, 20, 100);
            r->run(phase);
            r->on(C);
            r->run(5000);
            r->off(C);
            r->run(100);
            r->on(C);
            r->run(5000);
            r->take();
        }
        rig.off(C), alone.off(C);
        rig.on(G);
        rig.run(), alone.run();
        rig.off(G);
        rig.run(4000), alone.run(4000);
        const Writes writes = rig.take();
        if (keysOf(writes).size() > 1) continue;
        ++abandoned;
        CHECK(rig.pitchPair(0) == alone.pitchPair(0));
        // 待ちの間に書かれるはずだった分だけ少ないことがある
        const Writes expected = alone.take();
        CHECK(writes.size() + 6 >= expected.size());
        REQUIRE(writes.size() > 100);
        REQUIRE(expected.size() > 100);
        CHECK(std::equal(writes.end() - 100, writes.end(), expected.end() - 100));
    }
    CHECK(abandoned > 10);
}

// ---- 高速切り替え ----

TEST_CASE("高速切り替え: 和音の場面が、届く順によらない") {
    const Position ceg{on(G), on(C), on(E)};
    SUBCASE("順に回す。切り替えでは鳴らし直さない") {
        check({{0, ceg}, {170, {off(C), off(E), off(G)}}, {300, {}}},
              {{{0, C}, {48, E, false}, {96, G, false}, {144, C, false}, {170, kNone}}}, arp, kRate);
    }
    SUBCASE("1 音だけなら鳴りっぱなし") { check({{0, {on(C)}}, {300, {}}}, {{{0, C}}}, arp, kRate); }
    SUBCASE("隙間なく次の和音へ移ると、鳴らし直して先頭から") {
        check({{0, ceg}, {70, {off(C), off(E), off(G), on(D), on(C)}}, {170, {}}},
              {{{0, C}, {48, E, false}, {70, C}, {118, D, false}, {166, C, false}}}, arp, kRate);
    }
    SUBCASE("1 サンプル重なる和音は、新しい和音だけになった時に鳴らし直す") {
        check({{0, ceg}, {70, {on(D), on(F)}}, {71, {off(C), off(E), off(G)}}, {120, {}}},
              {{{0, C}, {48, E, false}, {71, D}, {119, F, false}}}, arp, kRate);
    }
    SUBCASE("音を足すだけでは鳴らし直さない。足した音だけが残ると鳴らし直す") {
        check({{0, {on(C)}}, {20, {on(E)}}, {100, {off(C)}}, {200, {}}},
              {{{0, C}, {48, E, false}, {96, C, false}, {100, E}}}, arp, kRate);
    }
    SUBCASE("鳴っている音だけが離されたら、番が終わるまで鳴らす") {
        check({{0, ceg}, {60, {off(E)}}, {200, {}}},
              {{{0, C}, {48, E, false}, {96, G, false}, {144, C, false}, {192, G, false}}}, arp, kRate);
    }
    SUBCASE("長さ 0 の音符は、並びに入らない") {
        check({{0, {on(C)}}, {20, {on(E), off(E)}}, {200, {}}}, {{{0, C}}}, arp, kRate);
        check({{0, {on(E), off(E)}}, {200, {}}}, {}, arp, kRate);
    }
    SUBCASE("押した順") {
        check({{0, {on(G)}}, {1, {on(C)}}, {2, {on(E)}}, {150, {}}},
              {{{0, G}, {48, C, false}, {96, E, false}, {144, G, false}}}, arpPressOrder, kRate);
    }
    SUBCASE("テンポ同期。初期値は 1/64T") {
        const Setup sync = [](DriverRig& r) { r.set(0, TrackParam::Arp, 1); };
        check({{0, ceg}, {2995, {}}}, {{{0, C}, {1000, E, false}, {2000, G, false}, {3000, C, false}}},
              [&](DriverRig& r) { sync(r), r.driver.setTempo(120); }, kRate);
        check({{0, ceg}, {1400, {}}}, {{{0, C}, {500, E, false}, {1000, G, false}}}, [&](DriverRig& r) {
            sync(r);
            r.driver.setTempo(240);
            r.driver.setTempo(0);  // 無視する
            r.driver.setTempo(-1);
            r.driver.setTempo(std::numeric_limits<double>::quiet_NaN());
            r.driver.setTempo(std::numeric_limits<double>::infinity());
        }, kRate);
    }
    SUBCASE("長さと順番は 3 トラック共通で、スイッチと時計はトラックごと") {
        const Setup two = [](DriverRig& r) {
            arp(r);
            r.set(2, TrackParam::Arp, 1);
        };
        check({{0, {on(C, 100, 0), on(E, 100, 0), on(C, 100, 1), on(E, 100, 1)}}, {30, {on(D, 100, 2), on(F, 100, 2)}}, {90, {}}},
              {{{0, C}, {48, E, false}, {96, C, false}}, {{0, E}}, {{30, D}, {78, F, false}}}, two, kRate);
    }
    SUBCASE("Poly では働かない") {
        const Setup both = [](DriverRig& r) {
            arp(r);
            r.set(ParamId::Mode, 1);
        };
        check({{0, ceg}, {200, {}}}, {{{0, C}}, {{0, E}}, {{0, G}}}, both, kRate);
    }
}

namespace {

// 押した順で 1 サンプルごとに送った後の、回る順。first から始まるように回して返す。
std::vector<int> turningOrder(const Timeline& timeline, int first) {
    DriverRig rig(kRate);
    arpPressOrder(rig);
    for (const Position& events : timeline) {
        for (const NoteEvent& e : events) {
            if (e.isOn) rig.on(e.pitch, e.source, e.velocity);
            else rig.off(e.pitch, e.source);
        }
        rig.run();
    }
    rig.run(10 * kMs);
    std::vector<int> order;
    const auto now = [&] { return pitchOfPair(rig.pitchPair(0)); };
    while (std::find(order.begin(), order.end(), now()) == order.end()) {
        order.push_back(now());
        rig.run(kMs);
    }
    const auto head = std::find(order.begin(), order.end(), first);
    REQUIRE(head != order.end());
    std::rotate(order.begin(), head, order.end());
    return order;
}

}  // namespace

TEST_CASE("高速切り替え: 押した順の並びは、重ね打ちや前の和音との重なりで変わらない") {
    const auto check = [](const Timeline& timeline, const std::vector<int>& order) {
        forEachOrder(timeline, [&](const Timeline& t) { CHECK(turningOrder(t, order[0]) == order); });
    };
    SUBCASE("重ねて押しても、先の方を離しても変わらない") {
        check({{on(C)}, {on(E)}, {on(G)}, {on(C)}}, {C, E, G});
        check({{on(C), on(E), on(G)}, {on(C)}, {off(C)}}, {C, E, G});
    }
    SUBCASE("次の和音は、前の和音と重なっても重ならなくても、押した順") {
        check({{on(C), on(E), on(G)}, {off(C), off(E), off(G)}, {on(F)}, {on(A)}, {on(C)}}, {F, A, C});
        check({{on(C), on(E), on(G)}, {on(F)}, {on(A)}, {on(C)}, {off(C)}, {off(E)}, {off(G)}}, {F, A, C});
    }
    SUBCASE("離してから押し直した音は最後になる。同じ位置でもよい") {
        check({{on(C), on(E), on(G)}, {off(C)}, {on(C)}}, {E, G, C});
        check({{on(C), on(E), on(G)}, {off(C), on(C)}}, {E, G, C});
    }
    SUBCASE("前の和音が離れた所の鳴らし直しは、新しい和音で最初に押した音から") {
        ::check({{0, {on(C), on(E)}}, {10, {on(F)}}, {20, {on(C)}}, {30, {off(C), off(E)}}, {100, {}}},
                {{{0, C}, {30, F}, {78, C, false}}}, arpPressOrder, kRate);
    }
}

TEST_CASE("高速切り替え: 切り替えで書くのは F-Number だけ") {
    DriverRig rig(kRate);
    arp(rig);
    rig.on(C, 0, 40), rig.on(E, 0, 111), rig.on(G, 0, 60);
    rig.run();
    // ベロシティは、鳴らし直しの時の一番大きい値で、切り替えでは替わらない
    CHECK(addedTl(rig, 0) == velocityAttenuation(111, VolumeSteps::Sixteen));
    rig.on(B, 0, 127);
    rig.take();
    rig.run(48 * 40);
    const Writes writes = rig.take();
    CHECK(writes.size() == 80);
    for (std::size_t i = 0; i < writes.size(); ++i) CHECK(writes[i].address == (i % 2 == 0 ? 0xA4 : 0xA0));
}

TEST_CASE("高速切り替え: 切り替えでビブラートをやり直さない") {
    DriverRig rig(kRate), held(kRate);
    vib(rig, 5, 20, 50), vib(held, 5, 20, 50);
    arp(rig);
    rig.on(C), rig.on(C + 12), held.on(C);
    int wrong = 0;
    for (int i = 0; i < 100 * kMs; ++i) {
        rig.run(), held.run();
        const int octave = i / 48 % 2;
        wrong += rig.pitchPair(0) != held.pitchPair(0) + (octave << 11);
    }
    CHECK(wrong == 0);
}

TEST_CASE("高速切り替え: 待ちの間に切り替えが来ても、押す時の音程で鳴り始める") {
    for (int phase = 0; phase < 40; ++phase) {
        DriverRig rig(192000.0);
        arpTime(rig);
        rig.set(ParamId::ArpTime, 1.0 / 192.0);  // 1 サンプルごと
        rig.set(0, TrackParam::Arp, 1);
        rig.run(phase);
        rig.on(C);
        rig.run(200);
        rig.take();
        rig.off(C), rig.on(E), rig.on(G);
        const int start = static_cast<int>(rig.log.host);
        rig.run(20);
        const Turns turns = turnsOf(rig.take(), 0);
        const auto struck = std::find_if(turns.begin(), turns.end(), [](const Turn& t) { return t.isStruck && t.pitch != kNone; });
        REQUIRE(struck != turns.end());
        CHECK(struck->pitch == ((struck->time - start) % 2 == 0 ? E : G));
    }
}

TEST_CASE("高速切り替え: 待ちの間に Arp を切り替えても、来た音の側に効く") {
    int waited = 0;
    for (int phase = 0; phase < 40; ++phase) {
        for (bool turnsOn : {true, false}) {
            DriverRig rig(192000.0);
            arpTime(rig);
            rig.set(0, TrackParam::Arp, !turnsOn);
            rig.run(phase);
            rig.on(B);
            rig.run(100);
            rig.off(B), rig.on(C), rig.on(E);
            rig.run();
            waited += !rig.isKeyDown(0);
            rig.take();
            rig.set(0, TrackParam::Arp, turnsOn);
            rig.run(50);
            CHECK(rig.isKeyDown(0));
            CHECK(rig.pitchPair(0) == pairOf(C));  // オンなら並びの先頭、オフならその時の音程
        }
    }
    CHECK(waited > 20);
}

TEST_CASE("高速切り替え: ベンドはそのトラックのものが効く") {
    DriverRig rig(kRate);
    arpTime(rig);
    rig.set(1, TrackParam::Arp, 1);
    rig.driver.setBend(0, -1.0);
    rig.driver.setBend(1, 1.0);
    rig.on(C, 1), rig.on(E, 1);
    rig.run();
    CHECK(rig.pitchPair(1) == pairOf(C + 2));
    rig.run(48);
    CHECK(rig.pitchPair(1) == pairOf(E + 2));
}

TEST_CASE("Arp をオンにした時(DESIGN §3.8)") {
    DriverRig rig(kRate);
    arpTime(rig);
    const auto turnOn = [&] { rig.set(0, TrackParam::Arp, 1); };
    const auto turns = [&] { return turnsOf(rig.take(), 0); };
    SUBCASE("鳴っていれば、並びの先頭から。鳴らし直さない") {
        rig.on(C);
        rig.run(10);
        rig.on(E);
        rig.run(10);
        turnOn();
        rig.run(100);
        CHECK(turns() == Turns{{0, C}, {10, E}, {20, C, false}, {68, E, false}, {116, C, false}});
    }
    SUBCASE("押されているのに鳴っていない音があれば、その場で鳴らし直す") {
        rig.on(C);
        rig.run(10);
        rig.on(D);
        rig.run(10);
        rig.off(D);
        rig.run(10);
        turnOn();
        rig.run(100);
        CHECK(turns() == Turns{{0, C}, {10, D}, {20, kNone}, {30, C}});
    }
    SUBCASE("その時の押した順の並びは、重ね打ちで変わらない") {
        arpPressOrder(rig);
        rig.set(0, TrackParam::Arp, 0);
        for (int pitch : {C, E, C, D}) {
            rig.on(pitch);
            rig.run(10);
        }
        rig.off(D);
        rig.run(10);
        rig.take();
        turnOn();
        rig.run(60);
        CHECK(turns() == Turns{{50, C}, {98, E, false}});
    }
    SUBCASE("エコーの間でも同じで、元の音量に戻る") {
        echo(rig);
        rig.on(C);
        rig.run(10);
        rig.on(D);
        rig.run(10);
        rig.off(D);
        rig.run(10);
        CHECK(addedTl(rig, 0) == kEcho);
        turnOn();
        rig.run(100);
        CHECK(turns() == Turns{{0, C}, {10, D}, {30, C}});
        CHECK(addedTl(rig, 0) == 0);
    }
    SUBCASE("受け口が空なら、余韻もエコーもそのまま") {
        echo(rig);
        rig.on(C);
        rig.run(10);
        rig.off(C);
        rig.run(10);
        rig.take();
        turnOn();
        rig.run(300);
        CHECK(rig.take().empty());
        CHECK(addedTl(rig, 0) == kEcho);
    }
    SUBCASE("何も押していなければ何も起きない") {
        turnOn();
        rig.run(100);
        CHECK(rig.take().empty());
    }
    SUBCASE("同じ位置で離された音は鳴らさない") {
        rig.on(C);
        rig.run(10);
        rig.on(D);
        rig.run(10);
        rig.off(D);
        rig.run(10);
        turnOn();
        rig.off(C);
        rig.run(100);
        CHECK(turns() == Turns{{0, C}, {10, D}, {20, kNone}});
    }
    SUBCASE("オフの間に後から足した音だけになっていても、その後のノートも含めて鳴らし直さない") {
        rig.on(C);
        turnOn();
        rig.run(10);
        rig.on(E);
        rig.run(50);
        rig.set(0, TrackParam::Arp, 0);  // E が鳴っている
        rig.run(10);
        rig.off(C);
        rig.run(10);
        turnOn();
        rig.run(10);
        rig.on(G);
        rig.run(60);
        rig.off(E);  // オンにする前の音が全部離れれば、ふつうに鳴らし直す
        rig.run(10);
        CHECK(turns() == Turns{{0, C}, {48, E, false}, {128, G, false}, {150, G}});
    }
    SUBCASE("オンにするのと同じ位置に届いたノートでも、鳴らし直さない") {
        rig.on(C);
        turnOn();
        rig.run(10);
        rig.on(E);
        rig.run(10);
        rig.set(0, TrackParam::Arp, 0);
        rig.run(10);
        rig.off(C);
        rig.on(G);
        turnOn();
        rig.run(100);
        CHECK(turns() == Turns{{0, C}, {78, E, false}, {126, G, false}});
    }
}

TEST_CASE("Arp をオフにした時(DESIGN §3.8)") {
    DriverRig rig(kRate);
    arp(rig);
    rig.on(C), rig.on(E);
    const auto turnOff = [&] { rig.set(0, TrackParam::Arp, 0); };
    const auto turns = [&] { return turnsOf(rig.take(), 0); };
    SUBCASE("鳴っている音が押されていれば、その音程で鳴り続ける") {
        rig.run(60);
        turnOff();
        rig.run(200);
        rig.off(C);
        rig.run(100);
        rig.off(E);
        rig.run(100);
        CHECK(turns() == Turns{{0, C}, {48, E, false}, {360, kNone}});
    }
    SUBCASE("押されていなければキーオフ。Echo がオンでもエコーにしない") {
        echo(rig);
        rig.run(60);
        rig.off(E);
        rig.run(10);
        turnOff();
        rig.run(100);
        CHECK(turns() == Turns{{0, C}, {48, E, false}, {70, kNone}});
        CHECK(addedTl(rig, 0) == 0);
    }
    SUBCASE("同じ位置で離された音は、ふつうに離した音(エコーに入る)") {
        echo(rig);
        rig.run(60);
        turnOff();
        rig.off(E);
        rig.run(100);
        CHECK(turns() == Turns{{0, C}, {48, E, false}});
        CHECK(addedTl(rig, 0) == kEcho);
    }
    SUBCASE("エコーで回っている間なら、その時の音程でエコーが続く") {
        echo(rig);
        rig.run(20);
        rig.off(C), rig.off(E);
        rig.run(40);
        turnOff();
        rig.run(200);
        rig.set(0, TrackParam::Arp, 1);
        rig.run(200);
        CHECK(turns() == Turns{{0, C}, {48, E, false}});
        CHECK(addedTl(rig, 0) == kEcho);
    }
}

// ---- 疑似エコー ----

TEST_CASE("エコー: 離しても鍵を離さず、キャリアの TL だけをエコーの分増やす") {
    const int expected[] = {0, 3, 6, 8, 11, 14, 16, 19, 22, 24, 27, 30, 32, 35, 38, 40};  // DESIGN §3.14
    for (int x = 0; x <= 15; ++x) {
        CAPTURE(x);
        DriverRig rig(kRate);
        echo(rig, 1);
        rig.set(1, TrackParam::EchoLevel, -x);
        rig.on(C, 1);
        rig.run(100);
        rig.take();
        rig.off(C, 1);
        rig.run(kEchoTime);
        const Writes entered = rig.take();
        CHECK(entered == (x == 0 ? Writes{} : carriers(1, expected[x])));
        for (const RegisterWrite& w : entered) CHECK(w.host == 100);
        rig.run(1000);
        const Writes ended = rig.take();  // TL は増えたまま
        REQUIRE(ended == Writes{keyOff(1)});
        CHECK(ended[0].host == 100 + kEchoTime);
    }
}

TEST_CASE("エコー: 次の音は、離す → チップ 1 回 → 元の TL → 押す") {
    for (int after : {100, kEchoTime + 100}) {  // エコーの間と、エコーの後の余韻の間
        CAPTURE(after);
        DriverRig rig(kRate);
        echo(rig);
        rig.on(C);
        rig.run(100);
        rig.off(C);
        rig.run(after);
        rig.take();
        rig.on(C);
        rig.run(10);
        const Writes writes = rig.take();
        Writes expected = carriers(0, 0);
        expected.push_back({0x28, 0xF0, 0, 0});
        if (after == 100) expected.insert(expected.begin(), keyOff(0));
        REQUIRE(writes == expected);
        if (after == 100) CHECK(writes[1].chip > writes[0].chip);
        rig.run(2 * kEchoTime);
        CHECK(rig.take().empty());
    }
}

TEST_CASE("エコー: Echo Level と Volume は今の値、Echo Time は入った時の値を使う") {
    DriverRig rig(kRate);
    echo(rig);
    rig.on(C);
    rig.run(10);
    rig.off(C);
    rig.run(10);
    rig.set(ParamId::EchoTime, 50);
    rig.set(0, TrackParam::EchoLevel, -1);
    rig.run();
    CHECK(addedTl(rig, 0) == 3);
    rig.set(0, TrackParam::Volume, 120);
    rig.run();
    CHECK(addedTl(rig, 0) == 10);
    rig.take();
    rig.run(kEchoTime);
    const Writes writes = rig.take();
    REQUIRE(writes == Writes{keyOff(0)});
    CHECK(writes[0].host == 10 + kEchoTime);
    // 余韻の間も、下げたまま今の値で動く
    rig.set(0, TrackParam::EchoLevel, -2);
    rig.run();
    CHECK(addedTl(rig, 0) == 7 + 6);
}

TEST_CASE("エコー: ベンド、デチューン、ビブラートは効き続ける") {
    DriverRig rig(kRate);
    echo(rig);
    vib(rig, 0, 20, 100);
    rig.set(0, TrackParam::Vib, 0);
    rig.on(C);
    rig.run(10);
    rig.off(C);
    rig.run(10);
    rig.driver.setBend(0, 0.5);
    rig.set(0, TrackParam::DetuneSw, 1);
    rig.run();
    CHECK(rig.pitchPair(0) == pairOf(C + 1, 2));
    rig.set(0, TrackParam::Vib, 1);
    rig.take();
    rig.run(50 * kMs);
    CHECK(rig.take().size() > 20);
}

TEST_CASE("エコー: スイッチのオフ、Mode の変更、停止で、その場で離す") {
    const std::vector<std::function<void(DriverRig&)>> ends = {
        [](DriverRig& r) { r.set(1, TrackParam::Echo, 0); },
        [](DriverRig& r) { r.set(ParamId::Mode, 1); },
        [](DriverRig& r) { r.driver.setPlaying(false); },
        [](DriverRig& r) { r.driver.stopEchoes(); },
        [](DriverRig& r) { r.set(ParamId::EchoEnd, 0); },  // もう Echo Time を過ぎている
    };
    for (std::size_t i = 0; i < ends.size(); ++i) {
        CAPTURE(i);
        DriverRig rig(kRate);
        for (int track = 0; track < 3; ++track) echo(rig, track);
        nextNote(rig);
        rig.on(C, 1);
        rig.run(100);
        rig.off(C, 1);
        rig.run(3 * kEchoTime);
        rig.set(0, TrackParam::Echo, 0);  // ほかのトラックは関係しない
        rig.run(100);
        CHECK(rig.isKeyDown(1));
        rig.take();
        ends[i](rig);
        rig.run(kEchoTime);
        const Writes writes = rig.take();
        REQUIRE(writes == Writes{keyOff(1)});  // 音量も跳ね上がらない
        CHECK(writes[0].host == 200 + 3 * kEchoTime);
    }
}

TEST_CASE("エコー: 停止は、押している音と、エコーでない音には触らない") {
    DriverRig rig(kRate);
    echo(rig);
    rig.on(C, 0), rig.on(E, 1);
    rig.run(10);
    rig.driver.setPlaying(true);
    rig.take();
    rig.driver.stopEchoes();
    rig.driver.setPlaying(false);
    rig.run(10);
    CHECK(rig.take().empty());
    // 止まっている間の false は、何もしない
    rig.off(C, 0);
    rig.on(C, 0);
    rig.run(10);
    rig.off(C, 0);
    rig.run(10);
    rig.take();
    rig.driver.setPlaying(false);
    rig.run(10);
    CHECK(rig.take().empty());
    CHECK(addedTl(rig, 0) == kEcho);
}

TEST_CASE("エコー: 再生中に来た音は、停止とオフのどちらが先でも、止めた後に残らない") {
    for (double rate : kRates) {
        for (bool stopFirst : {false, true}) {
            for (int gap : {0, 1, 5}) {
                for (int held : {1, 200}) {  // 1 は、鳴らし直しの待ちの間に止める場合を含む
                    CAPTURE(stopFirst);
                    CAPTURE(gap);
                    DriverRig rig(rate);
                    echo(rig);
                    nextNote(rig);
                    rig.on(E);
                    rig.run(200);
                    rig.off(E), rig.on(C);
                    rig.run(held);
                    if (stopFirst) rig.driver.setPlaying(false);
                    else rig.off(C);
                    rig.run(gap);
                    if (stopFirst) rig.off(C);
                    else rig.driver.setPlaying(false);
                    rig.run(10);
                    CHECK_FALSE(rig.isKeyDown(0));
                    if (stopFirst) CHECK(addedTl(rig, 0) == 0);  // エコーに入っていない
                    // 止めた後に弾いた音は、ふつうにエコーに入る
                    rig.on(C);
                    rig.run(10);
                    rig.off(C);
                    rig.run(10);
                    CHECK(rig.isKeyDown(0));
                    CHECK(addedTl(rig, 0) == kEcho);
                }
            }
        }
    }
}

TEST_CASE("エコー: 待ちの間に離した音は、エコーにせず、押さずに終わる") {
    for (double rate : {96000.0, 192000.0}) {
        for (bool isLowered : {false, true}) {  // 前の音が、エコーの後の余韻か
            int abandoned = 0;
            for (int phase = 0; phase < 40; ++phase) {
                DriverRig rig(rate);
                echo(rig);
                rig.set(ParamId::EchoTime, 1);
                rig.run(phase);
                rig.on(C);
                rig.run(200);
                if (isLowered) rig.off(C);
                rig.run(static_cast<int>(rate / 1000) - (isLowered ? 0 : 1));
                rig.take();
                rig.on(E);
                rig.run();
                const bool waits = !rig.isKeyDown(0);
                rig.off(E);
                if (!isLowered) rig.off(C);
                rig.run();
                if (!waits) continue;
                ++abandoned;
                CHECK(rig.take() == Writes{keyOff(0)});
                rig.run(1000);
                CHECK(rig.take().empty());
                CHECK(addedTl(rig, 0) == (isLowered ? kEcho : 0));
            }
            CAPTURE(rate);
            CAPTURE(isLowered);
            CHECK(abandoned > 10);
        }
    }
}

TEST_CASE("エコー: Echo Time の終わりと次の音が同じサンプルでも、次の音が鳴る") {
    for (double rate : kRates) {
        const int length = static_cast<int>(rate / 1000);
        for (int phase = 0; phase < 40; ++phase) {
            for (int shift : {-2, -1, 0, 1, 2}) {
                DriverRig rig(rate);
                echo(rig);
                rig.set(ParamId::EchoTime, 1);
                rig.run(phase);
                rig.on(C);
                rig.run(200);
                rig.off(C);
                rig.run(length + shift);
                rig.on(E);
                rig.run(50);
                CHECK(rig.isKeyDown(0));
                CHECK(rig.pitchPair(0) == pairOf(E));
                CHECK(addedTl(rig, 0) == 0);
            }
        }
    }
}

TEST_CASE("エコー: 次の音に止められた音はエコーにならない") {
    DriverRig rig(kRate);
    echo(rig);
    rig.on(C);
    rig.run(10);
    rig.on(D);
    rig.run(10);
    CHECK(addedTl(rig, 0) == 0);
    rig.take();
    rig.off(C);
    rig.run(10);
    CHECK(rig.take().empty());
    rig.off(D);
    rig.run(10);
    CHECK(rig.take() == carriers(0, kEcho));
}

TEST_CASE("エコー: Next Note は、再生中の間だけ、次の音まで離さない") {
    const auto timesOf = [](const Setup& setup) {
        DriverRig rig(kRate);
        echo(rig);
        setup(rig);
        rig.on(C);
        rig.run(100);
        rig.off(C);
        rig.run(3 * kEchoTime);
        rig.on(E);
        rig.run(100);
        return rig.take();
    };
    const Writes inTime = timesOf([](DriverRig&) {});
    CHECK(sameTimes(timesOf([](DriverRig& r) { r.set(ParamId::EchoEnd, 1); }), inTime));
    CHECK(sameTimes(timesOf([](DriverRig& r) { nextNote(r), r.driver.setPlaying(false); }), inTime));
    CHECK(sameTimes(timesOf([](DriverRig& r) { r.driver.setPlaying(true); }), inTime));
    CHECK(turnsOf(inTime, 0) == Turns{{0, C}, {100 + kEchoTime, kNone}, {100 + 3 * kEchoTime, E}});
    CHECK(turnsOf(timesOf(nextNote), 0) == Turns{{0, C}, {100 + 3 * kEchoTime, E}});
}

TEST_CASE("エコー: 高速切り替えは、離す直前の和音を同じ時計で回し続ける") {
    const Setup setup = [](DriverRig& r) {
        arp(r);
        echo(r);
        r.set(ParamId::EchoTime, 5);  // 240 サンプル
    };
    check({{0, {on(C), on(E), on(G)}}, {60, {off(C), off(E), off(G)}}, {400, {}}},
          {{{0, C}, {48, E, false}, {96, G, false}, {144, C, false}, {192, E, false}, {240, G, false}, {288, C, false}, {300, kNone}}},
          setup, kRate);
    // 先に離した音は入らない。次の和音は先頭から鳴らし直す
    check({{0, {on(C), on(E), on(G)}}, {60, {off(E)}}, {70, {off(C), off(G)}}, {200, {on(D), on(F)}}, {250, {}}},
          {{{0, C}, {48, E, false}, {96, G, false}, {144, C, false}, {192, G, false}, {200, D}, {248, F, false}}},
          setup, kRate);
    // 押した順のまま回る
    check({{0, {on(G)}}, {1, {on(C)}}, {2, {on(E)}}, {60, {off(C), off(E), off(G)}}, {150, {}}},
          {{{0, G}, {48, C, false}, {96, E, false}, {144, G, false}}}, [&](DriverRig& r) {
              setup(r);
              r.set(ParamId::ArpOrder, 1);
          }, kRate);
}

TEST_CASE("エコー: Poly では声ごとに働き、設定は Track 1") {
    DriverRig rig(kRate);
    rig.set(ParamId::Mode, 1);
    const auto run = [&] {
        rig.run(10);
        return rig.take();
    };
    echo(rig, 1), echo(rig, 2);
    rig.on(C), rig.on(E), rig.on(G);
    run();
    rig.off(E);
    CHECK(run() == Writes{keyOff(1)});  // Track 1 のスイッチがオフ
    echo(rig);
    rig.on(E);
    run();
    rig.off(G);
    CHECK(run() == carriers(2, kEcho));
    rig.off(C);
    CHECK(run() == carriers(0, kEcho));
    // 次の音はエコーの古い声から。Time では、使われなかった声は自分の Echo Time まで続く
    rig.on(A);
    CHECK(turnsOf(run(), 2).back().pitch == A);
    CHECK(rig.isKeyDown(0));
    CHECK(addedTl(rig, 0) == kEcho);
    CHECK(addedTl(rig, 1) == 0);
    CHECK(addedTl(rig, 2) == 0);
    rig.run(kEchoTime);
    CHECK_FALSE(rig.isKeyDown(0));
    CHECK(rig.isKeyDown(1));
    CHECK(rig.isKeyDown(2));
}

TEST_CASE("エコー: Poly の Next Note では、次の音で残りのエコーが終わり、同じ位置で離された音はエコーに入らない") {
    const Setup polyNext = [](DriverRig& r) {
        r.set(ParamId::Mode, 1);
        echo(r);
        nextNote(r);
    };
    SUBCASE("使われなかったエコーの声も離れる") {
        DriverRig rig(kRate);
        polyNext(rig);
        rig.on(C), rig.on(E), rig.on(G);
        rig.run(10);
        rig.off(C), rig.off(E);
        rig.run(2 * kEchoTime);
        CHECK(rig.isKeyDown(0));
        CHECK(rig.isKeyDown(1));
        rig.on(A);
        rig.run(10);
        CHECK(rig.pitchPair(0) == pairOf(A));
        CHECK(rig.isKeyDown(0));
        CHECK_FALSE(rig.isKeyDown(1));
        CHECK(addedTl(rig, 1) == kEcho);  // 余韻の頭で跳ね上がらない
        CHECK(rig.isKeyDown(2));
    }
    SUBCASE("C を押したまま E → F") {
        for (bool playing : {true, false}) {
            CAPTURE(playing);
            DriverRig rig(kRate);
            polyNext(rig);
            rig.driver.setPlaying(playing);
            rig.on(C), rig.on(E);
            rig.run(10);
            rig.off(E), rig.on(F);
            rig.run(10);
            CHECK(rig.pitchPair(2) == pairOf(F));
            CHECK(rig.isKeyDown(0));
            CHECK(rig.isKeyDown(1) == !playing);
            CHECK(addedTl(rig, 1) == (playing ? 0 : kEcho));
        }
    }
    SUBCASE("離されただけならエコーに入る") {
        DriverRig rig(kRate);
        polyNext(rig);
        rig.on(C), rig.on(E);
        rig.run(10);
        rig.off(E);
        rig.run(10);
        CHECK(rig.isKeyDown(1));
        CHECK(addedTl(rig, 1) == kEcho);
    }
}

TEST_CASE("エコー: Mode の変更では、押していた音もエコーにならない") {
    DriverRig rig(kRate);
    for (int track = 0; track < 3; ++track) echo(rig, track);
    rig.on(C, 0), rig.on(E, 1);
    rig.run(10);
    rig.take();
    rig.set(ParamId::Mode, 1);
    rig.run(10);
    CHECK(rig.take() == Writes{keyOff(0), keyOff(1)});
}

TEST_CASE("エコー: 音でも、入った後と終わった後に山が上がらず、次の音で戻る") {
    struct Sound {
        std::string name;
        int alg, fb;
        int op[4][4];  // オペレーターごとに AR DR SR RR
        int sl[4], tl[4], ml[4];
        bool isSlow;
    };
    // DESIGN §3.14 の試作の 4 つ
    const Sound sounds[] = {
        {"E.Piano", 4, 5, {{31, 8, 0, 7}, {31, 7, 2, 7}, {31, 14, 0, 7}, {31, 9, 3, 7}}, {2, 2, 4, 3}, {38, 2, 45, 10}, {1, 1, 14, 1}, false},
        {"減らない音", 7, 0, {{31, 0, 0, 7}, {31, 0, 0, 7}, {31, 0, 0, 7}, {31, 0, 0, 7}}, {0, 0, 0, 0}, {20, 24, 30, 127}, {1, 2, 4, 1}, false},
        {"余韻の長い音", 7, 0, {{31, 0, 0, 2}, {31, 0, 0, 2}, {31, 0, 0, 2}, {31, 0, 0, 2}}, {0, 0, 0, 0}, {20, 127, 127, 127}, {1, 1, 1, 1}, false},
        {"立ち上がりの遅い音", 7, 0, {{8, 0, 0, 4}, {31, 0, 0, 4}, {31, 0, 0, 4}, {31, 0, 0, 4}}, {0, 0, 0, 0}, {20, 127, 127, 127}, {1, 1, 1, 1}, true},
    };
    for (const Sound& sound : sounds) {
        CAPTURE(sound.name);
        DriverRig rig(kRate);
        rig.set(0, TrackParam::Alg, sound.alg);
        rig.set(0, TrackParam::Fb, sound.fb);
        for (int op = 0; op < 4; ++op) {
            const auto set = [&](OpParam p, int v) { rig.set(opParam(0, op, p), v); };
            for (int i = 0; i < 4; ++i) set(static_cast<OpParam>(i), sound.op[op][i]);
            set(OpParam::Sl, sound.sl[op]);
            set(OpParam::Tl, sound.tl[op]);
            set(OpParam::Ml, sound.ml[op]);
            set(OpParam::Ks, sound.alg == 4 ? 1 : 0);
        }
        echo(rig);
        const auto peak = [&] {  // 20 ms の山
            const std::size_t start = rig.sound.size();
            rig.run(20 * kMs);
            return rig.peakSince(start);
        };
        rig.on(C);
        int held = 0;
        for (int i = 0; i < 15; ++i) held = peak();
        rig.off(C);
        const int first = peak();
        CHECK(first < 0.6 * held);
        int previous = first;
        const auto falls = [&](int count) {
            int rise = 0;
            for (int i = 0; i < count; ++i) {
                const int next = peak();
                rise = std::max(rise, next - previous);
                previous = next;
            }
            return rise;
        };
        const int inEcho = falls(19);
        if (sound.isSlow) CHECK(inEcho > 0);  // 立ち上がりは続く
        else CHECK(inEcho <= first / 50 + 2);
        CHECK(rig.isKeyDown(0));
        CHECK(falls(25) <= first / 50 + 2);
        CHECK_FALSE(rig.isKeyDown(0));
        rig.on(C);
        int again = 0;
        for (int i = 0; i < 15; ++i) again = peak();
        CHECK(again > 0.95 * held);
        if (!sound.isSlow) CHECK(again < 1.05 * held);  // 遅い音は、今の減衰から立ち上がるので前より大きい
    }
}

// ---- まとめて ----

TEST_CASE("工夫: オフの間はつまみの値によらず、オンに戻せば同じ列になる") {
    const auto knobs = [](DriverRig& r) {
        arpTime(r);
        vib(r, 1, 20, 100);
        r.set(0, TrackParam::Detune, 9);
        r.set(0, TrackParam::EchoLevel, -2);
    };
    const auto switches = [](DriverRig& r, double on) {
        for (TrackParam p : {TrackParam::Vib, TrackParam::DetuneSw, TrackParam::Arp, TrackParam::Echo}) r.set(0, p, on);
    };
    const auto scene = [](DriverRig& r) {
        r.on(C), r.on(E);
        r.run(500);
        r.off(C), r.off(E);
        r.run(500);
        return r.take();
    };
    DriverRig plain(kRate), off(kRate), again(kRate), effective(kRate);
    knobs(off), switches(off, 0);
    CHECK(sameTimes(scene(off), scene(plain)));
    knobs(again), switches(again, 1), switches(again, 0), switches(again, 1);
    knobs(effective), switches(effective, 1);
    const Writes writes = scene(effective);
    CHECK(sameTimes(scene(again), writes));
    CHECK(writes.size() > 60);
}

namespace {

// 工夫の組み合わせを無作為に決める。
void randomize(DriverRig& rig, std::mt19937& rng) {
    const auto chance = [&](int percent) { return static_cast<int>(rng() % 100) < percent; };
    rig.set(ParamId::Mode, chance(40));
    rig.set(ParamId::ArpMode, 0);
    rig.set(ParamId::ArpTime, 0.05);
    rig.set(ParamId::ArpOrder, chance(50));
    rig.set(ParamId::EchoTime, chance(50) ? 0.05 : 0.3);
    rig.set(ParamId::EchoEnd, chance(50));
    for (int track = 0; track < 3; ++track) {
        rig.set(track, TrackParam::Echo, chance(70));
        rig.set(track, TrackParam::Arp, chance(40));
    }
    rig.driver.setPlaying(chance(50));
}

}  // namespace

TEST_CASE("工夫: 無作為の場面で、届く順を変えても書かれる列が同じ") {
    std::mt19937 rng(6);
    int differences = 0;
    for (int scene = 0; scene < 300; ++scene) {
        Timeline timeline = randomTimeline(rng, 12, 6, 6);
        std::vector<int> times;
        for (int now = 0; times.size() < timeline.size(); now += 1 + static_cast<int>(rng() % 30)) times.push_back(now);
        for (Position& p : timeline)
            for (NoteEvent& e : p) e.source = static_cast<int>(rng() % 3);
        const unsigned seed = rng();
        const Setup setup = [&](DriverRig& r) {
            std::mt19937 own(seed);
            randomize(r, own);
        };
        const Writes first = play(times, timeline, setup, kRates[scene % 3]);
        for (int i = 0; i < 4; ++i) {
            for (Position& p : timeline) std::shuffle(p.begin(), p.end(), rng);
            differences += !sameTimes(play(times, timeline, setup, kRates[scene % 3]), first);
        }
    }
    CHECK(differences == 0);
}

TEST_CASE("工夫: 無作為の列で、全部離して止めた後に、鍵が下がったままにならない") {
    std::mt19937 rng(7);
    const auto below = [&](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
    int stuck = 0, sounded = 0;
    for (int scene = 0; scene < 5000; ++scene) {
        DriverRig rig(kRates[scene % 3]);
        randomize(rig, rng);
        bool playing = below(2) == 0;
        rig.driver.setPlaying(playing);
        std::vector<NoteEvent> held;
        for (int i = 3 + below(23); i > 0; --i) {
            const int what = below(100);
            if (what < 50) {
                held.push_back(on(C + below(6), 100, below(3)));
                rig.on(held.back().pitch, held.back().source);
            } else if (what < 85) {
                if (!held.empty()) {
                    const auto it = held.begin() + below(static_cast<int>(held.size()));
                    rig.off(it->pitch, it->source);
                    held.erase(it);
                }
            } else if (what < 90) {
                rig.set(ParamId::Mode, below(2));
            } else if (what < 94) {
                rig.set(below(3), TrackParam::Arp, below(2));
            } else if (what < 96) {
                rig.set(below(3), TrackParam::Echo, below(2));
            } else if (what < 98) {
                rig.driver.setPlaying(playing = !playing);
            } else {
                rig.set(ParamId::EchoEnd, below(2));
            }
            rig.run(below(7));
        }
        const bool stopFirst = below(2) == 0;
        if (stopFirst) rig.driver.setPlaying(false);
        for (const NoteEvent& e : held) rig.off(e.pitch, e.source);
        rig.run(3);
        rig.driver.setPlaying(false);
        rig.run(100);
        for (int ch = 0; ch < 3; ++ch) {
            stuck += rig.isKeyDown(ch);
            sounded += rig.reg(0xB0 + ch) >= 0;
        }
    }
    CHECK(stuck == 0);
    CHECK(sounded > 5000);
}

TEST_CASE("工夫: ありえないサンプルレートは、チップの時間と同じく 8000 Hz として動く") {
    const auto scene = [](double rate) {
        DriverRig rig(rate);
        vib(rig, 0, 20, 100);
        arp(rig);
        echo(rig);
        rig.on(C), rig.on(E);
        rig.run(500);
        rig.off(C), rig.off(E);
        rig.run(8000);
        return rig.take();
    };
    const Writes expected = scene(8000.0);
    const KeyEvent last = keysOf(expected).back();
    CHECK_FALSE(last.down);
    CHECK(last.host == 500 + 3200);  // Echo Time の 400 ms
    for (double rate : {0.0, -1.0, 7999.0}) CHECK(sameTimes(scene(rate), expected));
}

TEST_CASE("工夫: 確保しない") {
    DriverRig rig(96000.0);
    rig.sound.reserve(200000);
    rig.log.writes.reserve(200000);
    arpTime(rig);
    for (int track = 0; track < 3; ++track) {
        vib(rig, 0, 20, 100, track);
        echo(rig, track);
        rig.set(track, TrackParam::Arp, 1);
    }
    const long before = allocationCount();
    for (int i = 0; i < 3000; ++i) {
        if (i % 700 == 0) rig.set(ParamId::Mode, (i / 700) % 2);
        rig.on(40 + i % 5, i % 4, 1 + i % 127);
        if (i % 3 == 0)
            for (int pitch = 40; pitch < 45; ++pitch) rig.off(pitch, i % 4);
        if (i % 50 == 0) rig.driver.setPlaying(i % 100 == 0);
        rig.driver.setTempo(100 + i % 50);
        rig.run(1);
    }
    CHECK(allocationCount() == before);
}
