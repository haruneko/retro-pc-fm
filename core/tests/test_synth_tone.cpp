#include "doctest.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

#include "rpf/synth.h"
#include "synth_player.h"

// 音色の一覧、音色変更、自作の音色(DESIGN §4.5)。場面は tools/prototypes/fm-review2/store4.py から。
// 持ち越しをレジスタの列で見るのは test_tone_carry.cpp。

using namespace rpf;

namespace {

constexpr int C = 60, E = 64, G = 67;
constexpr int kU01 = kFirstUserTone;

// どのつまみも初期の音色と違う。
constexpr Tone kMine{{2, 3,
                      20, 9, 5, 9, 6, 30, 2, 3, 5, 0,   //
                      21, 8, 6, 10, 7, 31, 3, 4, 0, 0,  //
                      22, 7, 7, 11, 8, 32, 0, 5, 1, 0,  //
                      23, 6, 8, 12, 9, 13, 2, 6, 6, 3},
                     {0, 200, 0, -3}};

std::vector<double> allParams(const Synth& synth) {
    std::vector<double> v;
    for (const ParamInfo& p : paramTable()) v.push_back(synth.param(p.id));
    return v;
}
// トラックの今の値。Track 3 のほかの Slot Detune は 0。
Tone toneOf(const Synth& synth, int track) {
    Tone t{};
    t.v[kToneAlg] = static_cast<std::uint8_t>(synth.param(trackParam(track, TrackParam::Alg)));
    t.v[kToneFb] = static_cast<std::uint8_t>(synth.param(trackParam(track, TrackParam::Fb)));
    for (int op = 0; op < kNumOps; ++op) {
        for (int i = 0; i < kNumOpParams; ++i) {
            const auto p = static_cast<OpParam>(i);
            t.v[toneIndex(op, p)] =
                static_cast<std::uint8_t>(synth.param(opParam(track, op, p)) + (p == OpParam::Dt ? 3 : 0));
        }
        if (track == 2) t.slotDetune[op] = static_cast<std::int16_t>(synth.param(slotDetuneParam(op)));
    }
    return t;
}
ToneKnobs knobsOf(const Synth& synth, int track) {
    const auto value = [&](TrackParam p) { return static_cast<int>(synth.param(trackParam(track, p))); };
    return {value(TrackParam::Brightness), value(TrackParam::Attack), value(TrackParam::Decay), value(TrackParam::Release)};
}
bool isZero(const ToneKnobs& k) { return k.brightness == 0 && k.attack == 0 && k.decay == 0 && k.release == 0; }
int programOf(const Synth& synth, int track) {
    return static_cast<int>(synth.param(trackParam(track, TrackParam::Program)));
}
bool same(const Tone& a, const Tone& b) {
    return std::equal(a.v, a.v + kToneValues, b.v) && std::equal(a.slotDetune, a.slotDetune + kNumOps, b.slotDetune);
}
Tone withoutSlots(Tone t) {
    std::fill(t.slotDetune, t.slotDetune + kNumOps, std::int16_t{0});
    return t;
}

// どの値も初期値と違う Synth。
void fill(Synth& synth) {
    for (const ParamInfo& p : paramTable())
        synth.setParam(p.id, p.defaultPlain == p.maxPlain ? p.minPlain : p.maxPlain);
}

// 画面の STORE: 今の実効値を置いて、その番号を呼ぶ(DESIGN §4.5)。
void store(Synth& synth, int track, int number) {
    synth.setUserTone(number - kFirstUserTone, effectiveTone(toneOf(synth, track), knobsOf(synth, track)));
    synth.programChange(track, number);
}

}  // namespace

TEST_CASE("音色変更: トラックの 42 個が一覧の値、Simple の 4 つが 0 になり、番号が変わる。ほかは変わらない") {
    for (int track = 0; track < kNumTracks; ++track) {
        for (int number = 0; number < kNumTones; ++number) {
            CAPTURE(track);
            CAPTURE(number);
            Synth synth;
            fill(synth);
            synth.setUserTone(3, kMine);
            std::vector<double> want = allParams(synth);
            const Tone* tone = number == kU01 + 3 ? &kMine : number >= kU01 ? &kInitialTone : presetTone(number);
            const auto expect = [&](ParamId id, double v) {
                want[static_cast<std::size_t>(findParam(id) - paramTable().data())] = v;
            };
            if (tone) {
                expect(trackParam(track, TrackParam::Program), number);
                for (TrackParam p : {TrackParam::Brightness, TrackParam::Attack, TrackParam::Decay, TrackParam::Release})
                    expect(trackParam(track, p), 0);
                expect(trackParam(track, TrackParam::Alg), tone->v[0]);
                expect(trackParam(track, TrackParam::Fb), tone->v[1]);
                for (int op = 0; op < kNumOps; ++op) {
                    for (int i = 0; i < kNumOpParams; ++i)
                        expect(opParam(track, op, static_cast<OpParam>(i)), tone->v[2 + 10 * op + i] - (i == 8 ? 3 : 0));
                    if (track == 2) expect(slotDetuneParam(op), tone->slotDetune[op]);
                }
            }
            synth.programChange(track, number);
            CHECK(allParams(synth) == want);
        }
    }
}

TEST_CASE("音色変更: 同じ番号でも毎回読み込む。Program を書くだけでは読み込まない") {
    Synth synth;
    synth.setUserTone(0, kMine);
    synth.programChange(1, kU01);
    synth.setParam(opParam(1, 2, OpParam::Tl), 99);
    synth.setParam(trackParam(1, TrackParam::Decay), 5);
    synth.programChange(1, kU01);
    CHECK(same(toneOf(synth, 1), withoutSlots(kMine)));
    CHECK(isZero(knobsOf(synth, 1)));

    synth.setParam(trackParam(1, TrackParam::Program), 0);
    CHECK(programOf(synth, 1) == 0);
    CHECK(same(toneOf(synth, 1), withoutSlots(kMine)));
}

TEST_CASE("自作の音色: 置いただけではトラックは変わらない。範囲外の値は丸まる。reset と prepare では消えない") {
    Synth synth;
    synth.programChange(0, kU01 + 63);
    synth.setUserTone(63, kMine);
    CHECK(same(toneOf(synth, 0), kInitialTone));
    synth.prepare(48000.0);
    synth.reset();
    CHECK(programOf(synth, 0) == kU01 + 63);
    synth.programChange(2, kU01 + 63);
    CHECK(same(toneOf(synth, 2), kMine));

    Tone wild;
    std::fill(wild.v, wild.v + kToneValues, std::uint8_t{255});
    for (std::int16_t& d : wild.slotDetune) d = -30000;
    synth.setUserTone(0, wild);
    synth.programChange(2, kU01);
    CHECK(synth.param(opParam(2, 3, OpParam::Tl)) == 127);
    CHECK(synth.param(opParam(2, 3, OpParam::Dt)) == 3);
    CHECK(synth.param(opParam(2, 3, OpParam::SsgEg)) == 8);
    CHECK(synth.param(trackParam(2, TrackParam::Alg)) == 7);
    CHECK(synth.param(slotDetuneParam(0)) == -255);
}

TEST_CASE("自作の音色: Track 3 で登録した Slot Detune が残り、呼び直すと戻る。Track 1、2 では使わない") {
    Synth synth;
    synth.setParam(slotDetuneParam(1), 200);
    synth.setParam(trackParam(2, TrackParam::Brightness), 9);
    store(synth, 2, kU01);
    const auto slots = [&] {
        std::vector<double> v;
        for (int op = 0; op < kNumOps; ++op) v.push_back(synth.param(slotDetuneParam(op)));
        return v;
    };
    CHECK(slots() == std::vector<double>{0, 200, 0, 0});
    synth.programChange(2, 0);
    CHECK(slots() == std::vector<double>{0, 0, 0, 0});
    synth.programChange(0, kU01);
    CHECK(slots() == std::vector<double>{0, 0, 0, 0});
    synth.programChange(2, kU01);
    CHECK(slots() == std::vector<double>{0, 200, 0, 0});

    // Track 1 で呼んだ音は、Slot Detune の無い音色と同じ
    Tone plain = effectiveTone(kInitialTone, {9, 0, 0, 0});
    const Events note = {down(0, 0, C)};
    Tone detuned = plain;
    detuned.slotDetune[1] = 200;
    CHECK(play(Events{userTone(0, 0, detuned), program(0, 0, kU01)} + note, 4000) ==
          play(Events{userTone(0, 0, plain), program(0, 0, kU01)} + note, 4000));
}

TEST_CASE("自作の音色: 登録の前と後で鳴る音は変わらない。今と同じ番号への上書きでも") {
    std::mt19937 rng(3);
    for (int i = 0; i < 20; ++i) {
        const int track = i % 3;
        const auto prepare = [&](Synth& s) {
            s.prepare(48000.0);
            s.setUserTone(0, kMine);
            s.programChange(track, kU01);
            std::mt19937 own(rng);
            const auto knob = [&](TrackParam p, int range) {
                s.setParam(trackParam(track, p), static_cast<int>(own() % static_cast<unsigned>(2 * range + 1)) - range);
            };
            knob(TrackParam::Brightness, 32);
            knob(TrackParam::Attack, 31);
            knob(TrackParam::Decay, 31);
            knob(TrackParam::Release, 15);
            s.setParam(trackParam(track, TrackParam::Volume), 120);
        };
        const Events notes = {down(0, track, C, 90), up(4000, track, C)};
        Synth plain, stored;
        prepare(plain);
        prepare(stored);
        REQUIRE_FALSE(isZero(knobsOf(stored, track)));
        store(stored, track, i % 2 ? kU01 : kU01 + 9);
        CHECK(isZero(knobsOf(stored, track)));
        CHECK(programOf(stored, track) == (i % 2 ? kU01 : kU01 + 9));
        CHECK(play(stored, notes, 8000) == play(plain, notes, 8000));
        // 音を鳴らしている間に登録しても変わらない
        const int number = kU01 + i;
        const Events during = {{2000, [=](Synth& s) { store(s, track, number); }}};
        Synth busy, quiet;
        prepare(busy);
        prepare(quiet);
        CHECK(play(busy, notes + during, 8000) == play(quiet, notes, 8000));
        rng.discard(4);
    }
}

TEST_CASE("戻す: 選ぶ直前の値を書き戻すと、番号も音も戻る") {
    Synth synth;
    synth.prepare(48000.0);
    synth.setUserTone(0, kMine);
    synth.programChange(2, kU01);
    synth.setParam(opParam(2, 0, OpParam::Tl), 25);
    synth.setParam(trackParam(2, TrackParam::Brightness), 3);
    const std::vector<double> before = allParams(synth);
    synth.programChange(2, 0);
    CHECK(allParams(synth) != before);
    for (std::size_t i = 0; i < before.size(); ++i) synth.setParam(paramTable()[i].id, before[i]);
    CHECK(allParams(synth) == before);

    Tone edited = kMine;
    edited.v[toneIndex(0, OpParam::Tl)] = 25;
    const Events notes = {down(0, 2, C)};
    CHECK(play(synth, notes, 4000) ==
          play(write(0, 2, edited) + Events{set(0, 2, TrackParam::Brightness, 3)} + notes, 4000));
}

TEST_CASE("音色変更: 無音から鳴らした音と、同じ位置のノートは、新しい音色で鳴る") {
    const Events notes = {down(1000, 2, C), up(9000, 2, C)};
    const Signal want = play(write(0, 2, kMine) + notes, 20000);
    REQUIRE(want != play(notes, 20000));
    for (const int at : {500, 1000}) {
        CHECK(play(Events{userTone(0, 5, kMine), program(at, 2, kU01 + 5)} + notes, 20000) == want);
    }
    // 音色変更と同じ位置に、42 個のオートメーションの点があれば、点の値が勝つ
    const auto tl = [](int at) { return Events{set(at, opParam(2, 3, OpParam::Tl), 7)}; };
    CHECK(play(Events{userTone(0, 5, kMine), program(1000, 2, kU01 + 5)} + tl(1000) + notes, 20000) ==
          play(write(0, 2, kMine) + tl(0) + notes, 20000));
}

TEST_CASE("持ち越し: 鳴っている音は、何回変えても前の音色のまま鳴り終わる。次の音から新しい音色") {
    const Events setup = {userTone(0, 0, kMine), userTone(0, 1, sineTone())};
    const Events before = setup + Events{down(0, 0, C)};
    const Events off = {up(20000, 0, C)};
    const int total = 40000;
    const Signal plain = play(before + off, total);
    CHECK(play(before + Events{program(9000, 0, kU01)} + off, total) == plain);
    CHECK(play(before + Events{program(9000, 0, kU01), program(9500, 0, kU01 + 1), program(9500, 0, 0)} + off, total) == plain);
    CHECK(play(before + off + Events{program(21000, 0, kU01), program(22000, 0, kU01 + 1)}, total) == plain);
    CHECK(play(before + Events{program(9000, 0, kU01)} + write(10000, 0, sineTone()) + off, total) == plain);
    // ほかのトラックの音色変更と、空きの番号では、持ち越しにならない
    const Events edited = write(10000, 0, sineTone());
    CHECK(play(before + Events{program(9000, 1, kU01), program(9000, 0, 40)} + edited + off, total) ==
          play(before + edited + off, total));
    CHECK(play(before + edited + off, total) != plain);

    const Events next = {down(12000, 0, G)};
    const Signal want = play(before + write(12000, 0, kMine) + next, total);
    CHECK(play(before + Events{program(9000, 0, kU01)} + next, total) == want);
    // 印は次の音で消えるので、つまみも効く
    CHECK(play(before + Events{program(9000, 0, kU01)} + next + edited, total) !=
          play(before + Events{program(9000, 0, kU01)} + next, total));
}

TEST_CASE("持ち越し: 無音、stopAll、reset で消える") {
    for (int how = 0; how < 3; ++how) {
        CAPTURE(how);
        Synth synth;
        synth.prepare(48000.0);
        play(synth, {userTone(0, 0, sineTone(31, 0, 15)), program(0, 0, kU01), down(0, 0, C), program(500, 0, 0)}, 1000);
        if (how == 0) synth.noteOff(0, C);
        if (how == 1) synth.stopAll();
        if (how == 2) synth.reset();
        REQUIRE(samplesUntilSilent(synth, 100000) < 100000);
        const Events notes = Events{down(0, 0, C)} + write(1000, 0, kMine);
        CHECK(play(synth, notes, 5000) == play(notes, 5000));
    }
}
