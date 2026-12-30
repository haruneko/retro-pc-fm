#include <cstddef>
#include <vector>

#include "doctest.h"
#include "driver_rig.h"
#include "driver_score.h"

// 音色の持ち越しを、レジスタの列で見る(DESIGN §4.5)。場面は tools/prototypes/fm-review2/drv4.py から。

using namespace rpf;
using Writes = DriverRig::Writes;

namespace {

// どのつまみも初期の音色と違う。
constexpr Tone kOther{{2, 3,
                       20, 3, 5, 9, 6, 50, 2, 3, 5, 1,   //
                       21, 4, 6, 10, 7, 51, 3, 4, 0, 2,  //
                       22, 5, 7, 11, 8, 52, 0, 5, 1, 3,  //
                       23, 6, 8, 12, 9, 53, 2, 6, 6, 4},
                      {0, 0, 0, 0}};

// 音色変更。中核の Synth::programChange が Driver にすることと同じ。
void change(DriverRig& rig, int track, const Tone& tone = kOther) {
    rig.driver.keepTone(track);
    rig.setTone(track, tone);
    for (TrackParam p : {TrackParam::Brightness, TrackParam::Attack, TrackParam::Decay, TrackParam::Release})
        rig.set(track, p, 0);
}

// 音色のレジスタの中身($30〜$9E と $B0)。
std::vector<int> toneRegs(DriverRig& rig, int channel) {
    std::vector<int> regs = {rig.reg(0xB0 + channel)};
    for (int address = 0x30 + channel; address < 0xA0; address += 4) regs.push_back(rig.reg(address));
    return regs;
}
std::vector<int> toneRegsOf(const Tone& tone) {
    DriverRig rig;
    change(rig, 0, tone);
    rig.on(C);
    rig.run();
    return toneRegs(rig, 0);
}

int toneWrites(const Writes& writes) {
    int count = 0;
    for (const RegisterWrite& w : writes) count += w.address < 0xA0 ? w.address >= 0x30 : w.address >= 0xB0;
    return count;
}

}  // namespace

TEST_CASE("持ち越し: 音色変更の後、次に鍵を押すまで音色のレジスタを書かず、押す時にまとめて書く") {
    const std::vector<int> before = toneRegsOf(kInitialTone), after = toneRegsOf(kOther);
    REQUIRE(before != after);
    for (int channel = 0; channel < 3; ++channel) {
        CAPTURE(channel);
        DriverRig rig;
        rig.on(C, channel);
        rig.run(100);
        CHECK(toneRegs(rig, channel) == before);
        rig.take();
        change(rig, channel);
        rig.run(50);
        // 42 個と Simple の 4 つを動かしても変わらない。2 度めの音色変更でも
        rig.set(opParam(channel, 1, OpParam::Ar), 9);
        rig.set(channel, TrackParam::Release, 7);
        rig.run(10);
        change(rig, channel);
        rig.run(10);
        CHECK(rig.log.writes.empty());

        rig.on(D, channel);
        rig.run(5);
        CHECK(toneRegs(rig, channel) == after);
        const Writes writes = rig.take();
        REQUIRE(writes.size() > 4);
        CHECK(writes.front() == RegisterWrite{0x28, channel, 0, 0});
        CHECK(writes.back() == RegisterWrite{0x28, 0xF0 | channel, 0, 0});
        CHECK(writes[1].chip == writes.back().chip);
        CHECK(writes[1].chip > writes.front().chip);

        // 印は消えているので、つまみがすぐ効く
        rig.set(opParam(channel, 1, OpParam::Ar), 9);
        rig.run();
        CHECK(rig.take().size() == 1);
    }
}

TEST_CASE("持ち越し: 余韻とエコーも前の音色のまま。Volume、エコー、音程は今の値で動く") {
    for (const bool isEcho : {false, true}) {
        CAPTURE(isEcho);
        DriverRig rig;
        rig.set(0, TrackParam::Echo, isEcho);
        rig.set(0, TrackParam::VibDelay, 0);
        rig.on(C);
        rig.run(100);
        rig.off(C);
        rig.run(10);
        rig.take();
        change(rig, 0);
        rig.run(10);
        CHECK(rig.log.writes.empty());

        const int tl = rig.reg(kTl2);
        rig.set(0, TrackParam::Volume, 120);
        rig.run();
        CHECK(rig.reg(kTl2) == tl + 7);
        CHECK(rig.take().size() == 2);  // キャリアは、前の音色の 2 つ
        rig.set(0, TrackParam::EchoLevel, -1);
        rig.run();
        CHECK(rig.reg(kTl2) == tl + 7 + (isEcho ? 3 - 11 : 0));
        rig.driver.setBend(0, 1.0);
        rig.set(0, TrackParam::DetuneSw, 1);
        rig.run();
        CHECK(rig.pitchPair(0) == pairOf(D, 2));
        rig.take();
        rig.set(0, TrackParam::Vib, 1);
        rig.run(3000);
        CHECK_FALSE(rig.log.writes.empty());
        CHECK(toneWrites(rig.log.writes) == 0);
    }
}

TEST_CASE("持ち越し: 音色変更と同じ位置の音は新しい音色。押さえたままの音に高速切り替えで足した音は前の音色") {
    DriverRig rig;
    rig.on(C);
    rig.run(100);
    change(rig, 0);
    rig.on(D);
    rig.run(5);
    CHECK(toneRegs(rig, 0) == toneRegsOf(kOther));

    DriverRig arp;
    arp.set(ParamId::ArpMode, 0);
    arp.set(ParamId::ArpTime, 1);
    arp.set(0, TrackParam::Arp, 1);
    arp.on(C);
    arp.run(100);
    arp.take();
    change(arp, 0);
    arp.on(E);
    arp.run(200);
    const Writes writes = arp.take();
    CHECK(turnsOf(writes, 0).size() >= 3);  // C と E が入れ替わっている
    CHECK(keysOf(writes).empty());
    CHECK(toneWrites(writes) == 0);
    arp.off(C), arp.off(E), arp.on(G);  // 次の鳴らし直し
    arp.run(5);
    CHECK(toneRegs(arp, 0) == toneRegsOf(kOther));
}

TEST_CASE("持ち越し: 待ちの間の音色変更では、先に来た音が前の音色で鳴る。待ちを捨てても、余韻は変わらない") {
    const std::vector<int> before = toneRegsOf(kInitialTone), after = toneRegsOf(kOther);
    for (double rate : kRates) {
        CAPTURE(rate);
        int waited = 0, wrong = 0, changed = 0;
        for (int shift = 0; shift < 40; ++shift) {
            for (const bool isReleased : {false, true}) {
                DriverRig rig(rate);
                rig.on(C);
                rig.run(200 + shift);
                rig.take();
                rig.on(E);
                rig.run(1);
                const bool isWaiting = !rig.isKeyDown(0);
                waited += isWaiting;
                rig.take();
                change(rig, 0);
                if (isReleased) rig.off(E);
                rig.run(50);
                wrong += toneRegs(rig, 0) != before;
                if (isWaiting && isReleased) changed += !rig.log.writes.empty();
                rig.on(G);
                rig.run(5);
                wrong += toneRegs(rig, 0) != after;
            }
        }
        CHECK((waited > 0) == (rate > 50000.0));
        CHECK(wrong == 0);
        CHECK(changed == 0);
    }
}

TEST_CASE("持ち越し: Poly では Track 1 の音色変更で 3 声とも。ほかのトラックの音色変更は関係しない") {
    const std::vector<int> before = toneRegsOf(kInitialTone), after = toneRegsOf(kOther);
    DriverRig rig;
    rig.set(ParamId::Mode, 1);
    rig.on(C), rig.on(E), rig.on(G);
    rig.run(100);
    rig.take();
    change(rig, 1);
    change(rig, 2);
    rig.run(10);
    CHECK(rig.log.writes.empty());
    rig.set(0, TrackParam::Brightness, 1);
    rig.run();
    CHECK(rig.take().size() == 6);  // 持ち越しになっていないので、つまみが効く
    rig.set(0, TrackParam::Brightness, 0);
    rig.run();
    change(rig, 0);
    rig.run(10);
    for (int ch = 0; ch < 3; ++ch) CHECK(toneRegs(rig, ch) == before);
    rig.off(E), rig.on(F);
    rig.run(5);
    CHECK(toneRegs(rig, 0) == before);
    CHECK(toneRegs(rig, 1) == after);
    CHECK(toneRegs(rig, 2) == before);

    // Track に戻した後の余韻は、3 声とも Track 1 の設定のまま
    rig.set(ParamId::Mode, 0);
    rig.run(5);
    rig.take();
    change(rig, 0, kInitialTone);
    change(rig, 1, kInitialTone);
    rig.run(5);
    CHECK(rig.take().empty());
}

TEST_CASE("持ち越し: Slot Detune も前の音色の値のまま。次の音で新しい値になる") {
    constexpr int kSplit[] = {0x27, 0xA2, 0xA6, 0xA8, 0xA9, 0xAA, 0xAC, 0xAD, 0xAE};
    const auto split = [&](DriverRig& rig) {
        std::vector<int> regs;
        for (int address : kSplit) regs.push_back(rig.reg(address));
        return regs;
    };
    DriverRig rig;
    rig.set(slotDetuneParam(1), 200);
    rig.on(C, 2);
    rig.run(50);
    const std::vector<int> sounding = split(rig);
    CHECK(sounding[0] == 0x40);
    change(rig, 2);
    rig.run(10);
    CHECK(split(rig) == sounding);
    rig.off(C, 2);
    rig.set(ParamId::Mode, 1);
    rig.run(10);
    CHECK(split(rig) == sounding);
    rig.on(C), rig.on(D), rig.on(E);
    rig.run(5);
    CHECK(rig.reg(0x27) == 0x00);

    Tone detuned = kOther;
    detuned.slotDetune[1] = 100;
    DriverRig next;
    next.on(C, 2);
    next.run(50);
    change(next, 2, detuned);
    next.run(5);
    CHECK(next.reg(0x27) == 0x00);
    next.on(D, 2);
    next.run(5);
    CHECK(next.reg(0x27) == 0x40);
}
