#include "doctest.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include <vector>

#include "alloc_counter.h"
#include "note_orders.h"
#include "rpf/synth.h"
#include "spectrum.h"
#include "synth_player.h"

// 全体をつないだ時の決まり(DESIGN §1.3、§7)。音色変更は test_synth_tone.cpp、エコーは test_synth_echo.cpp。

using namespace rpf;

namespace {

constexpr int C = 60, E = 64, G = 67, A = 69;
constexpr double kRate = 48000.0;

std::vector<double> allParams(const Synth& synth) {
    std::vector<double> v;
    for (const ParamInfo& p : paramTable()) v.push_back(synth.param(p.id));
    return v;
}

// 工夫、音色変更、ベンド、Mode の全部が動く場面。
Events busyScene() {
    Events e = {set(0, 0, TrackParam::Vib, 1),       set(0, 0, TrackParam::VibDelay, 20),
                set(0, 0, TrackParam::Echo, 1),      set(0, 1, TrackParam::Arp, 1),
                set(0, ParamId::ArpMode, 0),         set(0, ParamId::ArpTime, 7),
                set(0, 2, TrackParam::DetuneSw, 1),  set(0, slotDetuneParam(1), 30),
                set(0, ParamId::EchoTime, 60),       playing(0, true),
                down(100, 0, C),                     down(130, 1, C),
                down(130, 1, E),                     down(777, 2, G, 80),
                bend(900, 0, 0.5),                   program(1500, 0, 64),
                down(1501, 0, E),                    up(1501, 0, C),
                set(3001, 0, TrackParam::Volume, 118), up(4000, 0, E),
                up(5000, 1, C),                      up(5000, 1, E),
                program(5001, 2, 0),                 up(6000, 2, G),
                set(9000, ParamId::Mode, 1),         down(9000, 5, C),
                down(9000, 6, E),                    playing(12000, false),
                up(14000, 5, C),                     up(14000, 6, E)};
    return e;
}

}  // namespace

TEST_CASE("Synth: 遅れは 0.75 ms を切り上げたサンプル数(DESIGN §5.2)") {
    CHECK(Synth::latencySamples(44100.0) == 34);
    CHECK(Synth::latencySamples(48000.0) == 36);
    CHECK(Synth::latencySamples(88200.0) == 67);
    CHECK(Synth::latencySamples(96000.0) == 72);
    CHECK(Synth::latencySamples(192000.0) == 144);
}

TEST_CASE("Synth: 何もしなければ無音で、out を全部書く") {
    Synth synth;
    synth.prepare(48000.0);
    synth.reset();
    CHECK(synth.isSilent());
    CHECK(allZero(play(synth, {}, 512)));
    CHECK(synth.isSilent());
    synth.render(nullptr, 0);
}

TEST_CASE("Synth: パラメータは、初めは初期値で、書いた値が丸まって読める。未知の ID は無視する") {
    Synth synth;
    for (const ParamInfo& p : paramTable()) CHECK(synth.param(p.id) == p.defaultPlain);
    for (const ParamInfo& p : paramTable()) {
        CAPTURE(p.name);
        std::vector<double> want = allParams(synth);
        const double value = p.defaultPlain == p.maxPlain ? p.minPlain : p.maxPlain;
        want[static_cast<std::size_t>(&p - paramTable().data())] = value;
        synth.setParam(p.id, value);
        CHECK(allParams(synth) == want);  // ほかの値は変わらない(Simple を動かしても、詳細の値は同じ)
    }
    synth.setParam(trackParam(0, TrackParam::Volume), 1e9);
    CHECK(synth.param(trackParam(0, TrackParam::Volume)) == 127.0);
    synth.setParam(trackParam(0, TrackParam::Volume), 99.6);
    CHECK(synth.param(trackParam(0, TrackParam::Volume)) == 100.0);
    const std::vector<double> before = allParams(synth);
    synth.setParam(static_cast<ParamId>(0), 1);
    synth.setParam(static_cast<ParamId>(4001), 1);
    synth.setParam(slotDetuneParam(4), 1);
    CHECK(allParams(synth) == before);
    CHECK(synth.param(static_cast<ParamId>(4001)) == 0.0);

    // 音にも、丸めた値が使われる
    const Events note = {down(0, 0, C)};
    const auto detune = [&](double v) {
        return play(Events{set(0, 0, TrackParam::DetuneSw, 1), set(0, 0, TrackParam::Detune, v)} + note, 3000);
    };
    CHECK(detune(1000) == detune(64));
    CHECK(detune(1000) != detune(0));
}

TEST_CASE("Synth: チャンネル 1〜3 が鳴り、4〜16 は Track モードでは数だけ増える") {
    for (int channel = 0; channel < 16; ++channel) {
        CAPTURE(channel);
        Synth synth;
        synth.prepare(kRate);
        const Signal x = play(synth, {down(10, channel, C), up(2000, channel, C)}, 4000);
        CHECK(allZero(x) == (channel >= 3));
        CHECK(synth.ignoredNoteCount() == (channel >= 3 ? 1u : 0u));
        for (int track = 0; track < 3; ++track) CHECK_FALSE(synth.isTrackActive(track));

        synth.setParam(ParamId::Mode, 1);
        CHECK_FALSE(allZero(play(synth, {down(10, channel, C)}, 1000)));
        CHECK(synth.ignoredNoteCount() == (channel >= 3 ? 1u : 0u));
    }
}

TEST_CASE("Synth: 範囲外のノート、ベンド、テンポ、番号は無視する") {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    Synth synth;
    synth.prepare(kRate);
    const std::vector<double> before = allParams(synth);
    synth.noteOn(-1, C, 1.0);
    synth.noteOn(16, C, 1.0);
    synth.noteOn(0, -1, 1.0);
    synth.noteOn(0, 128, 1.0);
    synth.noteOn(0, C, 1.1);
    synth.noteOn(0, C, nan);
    synth.noteOn(9, 128, 1.0);
    synth.noteOn(9, C, -0.1);
    synth.noteOff(0, 128);
    synth.noteOff(16, C);
    synth.setBend(4, 1.0);
    synth.setBend(0, nan);
    synth.setTempo(0.0);
    synth.setTempo(nan);
    synth.programChange(-1, 0);
    synth.programChange(3, 0);
    synth.programChange(0, -1);
    synth.programChange(0, 128);
    synth.setUserTone(-1, sineTone());
    synth.setUserTone(64, sineTone());
    CHECK(synth.isSilent());
    CHECK(synth.ignoredNoteCount() == 0);
    CHECK_FALSE(synth.isTrackActive(-1));
    CHECK_FALSE(synth.isTrackActive(3));
    CHECK(allParams(synth) == before);
    const Events scene = Events{set(0, 0, TrackParam::Arp, 1)} + Events{down(0, 0, C), down(0, 0, E)};
    CHECK(play(synth, scene, 9000) == play(scene, 9000));
}

TEST_CASE("Synth: 正弦波 1 つの山は 8176 / 32768。音程はサンプルレートによらない") {
    for (double rate : {44100.0, 48000.0, 88200.0, 96000.0, 192000.0}) {
        CAPTURE(rate);
        const int total = static_cast<int>(rate);
        const Signal x = play(write(0, 1, sineTone()) + Events{down(0, 1, A)}, total, 512, rate);
        const std::vector<double> steady(x.begin() + total / 4, x.end());
        CHECK(spectrum::amplitudeAt(steady, 440.104, rate) == doctest::Approx(8176.0 / 32768.0).epsilon(2e-3));
        CHECK(peakOf(part(x, total / 4, total)) == doctest::Approx(8176.0 / 32768.0).epsilon(2e-3));
    }
}

TEST_CASE("Synth: 鍵を押してから音が出るまでの遅れは latencySamples") {
    // 立ち上がりは、チップの最初の値から。核の前半分だけ早く、小さな値が出る
    for (double rate : {44100.0, 48000.0, 96000.0, 192000.0}) {
        CAPTURE(rate);
        const Signal x = play(write(0, 0, sineTone()) + Events{down(1000, 0, 84)}, 3000, 512, rate);
        CHECK(allZero(part(x, 0, 1000)));
        // 0 から上がる正弦波の、初めの山は 1/4 周期(1046.5 Hz)の後
        const Signal first = part(x, 1000, 1000 + Synth::latencySamples(rate) + static_cast<int>(rate / 1046.5 / 2));
        const auto top = static_cast<double>(std::max_element(first.begin(), first.end()) - first.begin());
        CHECK(std::fabs(top - Synth::latencySamples(rate) - rate / 1046.5 / 4) < 2.5 * rate / 55466.0 + 1.0);
    }
}

TEST_CASE("Synth: 実効値を音で。Release と Attack を右に回し切っても、鳴りやみ、立ち上がる") {
    const auto level = [](const Signal& x, double seconds) {
        const int at = static_cast<int>(seconds * kRate);
        return peakOf(part(x, at, at + 2400));
    };
    const Signal tail = play({set(0, 0, TrackParam::Release, 15), down(0, 0, C), up(24000, 0, C)}, 24000 + 6 * 48000);
    CHECK(level(tail, 5.5) < level(tail, 0.4) * std::pow(10.0, -48.0 / 20.0));
    CHECK(level(tail, 1.0) > level(tail, 0.4) * 0.1);

    const Signal slow = play(write(0, 0, sineTone()) + Events{set(0, 0, TrackParam::Attack, 31), down(0, 0, C)}, 4 * 48000);
    CHECK(level(slow, 0.05) < 0.5 * level(slow, 3.5));
    CHECK(level(slow, 1.95) > 0.9 * level(slow, 3.5));
}

TEST_CASE("Synth: ベンドとテンポが効く") {
    const auto level = [](const Signal& x, double hz) {
        return spectrum::amplitudeAt(std::vector<double>(x.begin() + 4800, x.end()), hz, kRate);
    };
    const Events sines = write(0, 0, sineTone()) + write(0, 1, sineTone());
    const Signal x = play(sines + Events{bend(0, 1, 1.0), down(0, 0, A), down(0, 1, A)}, 52800);
    CHECK(level(x, 440.1) > 0.24);
    CHECK(level(x, 493.9) > 0.24);

    const Events arp = {set(0, 0, TrackParam::Arp, 1), down(0, 0, C), down(0, 0, E)};
    const auto tempo = [](double bpm) { return Events{{0, [=](Synth& s) { s.setTempo(bpm); }}}; };
    CHECK(play(tempo(120.0) + arp, 9600) == play(arp, 9600));
    CHECK(play(tempo(60.0) + arp, 9600) != play(arp, 9600));
}

TEST_CASE("Synth: どう区切って render しても、何回実行しても、ビット単位で同じ") {
    for (double rate : {44100.0, 96000.0, 192000.0}) {
        CAPTURE(rate);
        const Signal whole = play(busyScene(), 40000, 40000, rate);
        CHECK(peakOf(part(whole, 9100, 12000)) > 0.01);
        for (int block : {1, 7, 64, 512, 4096, 40000}) CHECK(play(busyScene(), 40000, block, rate) == whole);
    }
}

TEST_CASE("Synth: 同じ位置のノートは、届く順によらずビット単位で同じ") {
    std::mt19937 rng(11);
    const auto below = [&](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
    int differences = 0, sounded = 0;
    for (int scene = 0; scene < 100; ++scene) {
        Timeline timeline = randomTimeline(rng, 8, 5, 6);
        for (Position& p : timeline)
            for (NoteEvent& e : p) e.source = below(3);
        const int gap = 1 + below(300), changeAt = below(8);
        const bool changesTone = below(2) == 0;
        Events setup = {set(0, ParamId::Mode, below(2)), set(0, ParamId::EchoEnd, below(2)), playing(0, below(2) == 0),
                        set(0, ParamId::ArpMode, 0), set(0, ParamId::ArpTime, 1), userTone(0, 0, sineTone())};
        for (int track = 0; track < 3; ++track) {
            setup.push_back(set(0, track, TrackParam::Echo, below(2)));
            setup.push_back(set(0, track, TrackParam::Arp, below(2)));
        }
        const auto sound = [&] {
            Events e = setup;
            for (std::size_t i = 0; i < timeline.size(); ++i) {
                const int at = static_cast<int>(i) * gap;
                if (changesTone && static_cast<int>(i) == changeAt) e.push_back(program(at, 0, 64));
                for (const NoteEvent& n : timeline[i])
                    e.push_back(n.isOn ? down(at, n.source, n.pitch, n.velocity) : up(at, n.source, n.pitch));
            }
            return play(e, 3000, 512, scene % 2 ? 96000.0 : 44100.0);
        };
        const Signal first = sound();
        sounded += !allZero(first);
        for (int i = 0; i < 2; ++i) {
            for (Position& p : timeline) std::shuffle(p.begin(), p.end(), rng);
            differences += sound() != first;
        }
    }
    CHECK(differences == 0);
    CHECK(sounded > 60);
}

TEST_CASE("無音: 余韻が消えると無音になり、次の音は初回とビット単位で同じ") {
    Tone slow = sineTone(8, 0, 8, 10);
    const Events notes = {down(0, 0, C), down(300, 1, E), up(4000, 0, C), up(5000, 1, E)};
    for (double rate : {44100.0, 96000.0}) {
        for (const Tone& tone : {kInitialTone, slow}) {
            for (int length : {1, 37, 5000, 20011}) {
                CAPTURE(rate);
                CAPTURE(length);
                const Events setup = Events{userTone(0, 0, tone), program(0, 0, 64)};
                Synth fresh;
                fresh.prepare(rate);
                const Signal want = play(fresh, setup + notes, 30000);
                REQUIRE_FALSE(allZero(want));

                Synth synth;
                synth.prepare(rate);
                // 前に鳴らすのは別の音色。3 本とも
                play(synth, {down(0, 0, G), down(3, 1, C), down(5, 2, 40), up(length + 5, 0, G), up(length + 5, 1, C),
                             up(length + 5, 2, 40)},
                     length + 10);
                CHECK_FALSE(synth.isSilent());
                CHECK(samplesUntilSilent(synth, 500000) < 500000);
                CHECK(allZero(play(synth, {}, length)));
                CHECK(play(synth, setup + notes, 30000) == want);
            }
        }
    }
}

TEST_CASE("無音: 8192 回続けて 0 になるまでは無音にしない。鍵を押している間は、いつまでも無音にしない") {
    // 音が出てから止まるまでが決まっている音: RR 15 の正弦波
    Synth synth;
    synth.prepare(kRate);
    play(synth, write(0, 0, sineTone(31, 0, 15)) + Events{down(0, 0, C)}, 1000);
    synth.noteOff(0, C);
    Signal x(1);
    int lastSound = 0, n = 0;
    for (; !synth.isSilent() && n < 100000; ++n) {
        synth.render(x.data(), 1);
        if (x[0] != 0.0f) lastSound = n;
    }
    const double wait = 8192 * kRate / 55466.67;
    CHECK(n - lastSound > wait - 80);
    CHECK(n - lastSound < wait + 2);

    // 減って消えた音、立ち上がらない音、聞こえない音
    for (const Tone& tone : {sineTone(31, 20), sineTone(0), sineTone(31, 0, 7, 127)}) {
        Synth held;
        held.prepare(kRate);
        CHECK(play(held, write(0, 0, tone) + Events{down(0, 0, C)}, 96000).back() == 0.0f);
        CHECK_FALSE(held.isSilent());
        CHECK(held.isTrackActive(0));
        held.noteOff(0, C);
        CHECK(samplesUntilSilent(held, 20000) < 20000);
    }
}

TEST_CASE("無音: 音が出る前に離しても、その後に聞こえる余韻を切らない") {
    // 低い正弦波は、位相が 0 の近くにいる初めのうち、チップの出力が 0 のまま
    const Events note = write(0, 0, sineTone(31, 0, 5, 40)) + Events{down(0, 0, 0), up(8, 0, 0)};
    CHECK(peakOf(play(note, 48000, 512, 192000.0)) > 0.005);
}

TEST_CASE("無音: 減り切った音を押したまま次の音を弾いても、鳴らし直しの待ちの間に無音へ入らない") {
    for (int shift = 0; shift < 20; ++shift) {
        CAPTURE(shift);
        Synth synth;
        synth.prepare(192000.0);
        play(synth, write(0, 0, sineTone(31, 24)) + Events{down(0, 0, C)}, 96000 + shift);
        CHECK_FALSE(allZero(play(synth, {down(0, 0, E)}, 2000)));
        CHECK(synth.isTrackActive(0));
    }
}

TEST_CASE("無音: 未処理のノートがあれば無音ではない。止められた音が残っていても無音になる") {
    Synth synth;
    synth.prepare(kRate);
    synth.noteOn(0, C, 1.0);
    CHECK_FALSE(synth.isSilent());
    synth.noteOff(0, C);  // 長さ 0
    CHECK_FALSE(synth.isSilent());
    CHECK(allZero(play(synth, {}, 1)));
    CHECK(synth.isSilent());

    // C は E に止められ、押されたまま
    play(synth, {down(0, 0, C), down(100, 0, E), up(200, 0, E)}, 300);
    CHECK(samplesUntilSilent(synth, 100000) < 100000);
    // Arp をオンにすると、残っている音が鳴り始める
    synth.setParam(trackParam(0, TrackParam::Arp), 1);
    CHECK_FALSE(synth.isSilent());
    CHECK_FALSE(allZero(play(synth, {}, 1000)));
    synth.setParam(trackParam(0, TrackParam::Arp), 0);
    synth.noteOff(0, C);
    CHECK(samplesUntilSilent(synth, 100000) < 100000);

    // 何も鳴らさないノートをはさんでも、次の音は初回と同じ
    const Events notes = {down(50, 0, C)};
    CHECK(play(synth, Events{up(7, 0, C)} + notes, 5000) == play(notes, 5000));
}

TEST_CASE("Synth: 明かりは、鍵が押されている間だけ点く。待ちとエコーの間も点き、余韻では消える") {
    Synth synth;
    synth.prepare(192000.0);
    const auto lights = [&] {
        std::vector<bool> v;
        for (int track = 0; track < 3; ++track) v.push_back(synth.isTrackActive(track));
        return v;
    };
    using Lights = std::vector<bool>;
    synth.setParam(trackParam(1, TrackParam::Echo), 1);
    play(synth, {down(0, 0, C), down(0, 1, E)}, 100);
    CHECK(lights() == Lights{true, true, false});
    play(synth, {up(0, 0, C), up(0, 1, E)}, 1);
    CHECK(lights() == Lights{false, true, false});
    synth.stopEchoes();
    play(synth, {}, 1);
    CHECK(lights() == Lights{false, false, false});
    CHECK_FALSE(synth.isSilent());

    synth.noteOn(2, C, 1.0);
    play(synth, {}, 100);
    int off = 0;
    for (int i = 0; i < 200; ++i) {  // 1 サンプルずつ見て、鳴らし直しで消えない
        synth.noteOn(2, i % 2 ? C : E, 1.0);
        synth.noteOff(2, i % 2 ? E : C);
        play(synth, {}, 1);
        off += !synth.isTrackActive(2);
    }
    CHECK(off == 0);

    // Poly では、3 つの声の状態
    synth.reset();
    synth.setParam(ParamId::Mode, 1);
    play(synth, {down(0, 0, C), down(0, 0, E)}, 10);
    CHECK(lights() == Lights{true, true, false});
    // 無音になると、割り振りは初めの状態に戻る
    play(synth, {up(0, 0, C), up(0, 0, E)}, 10);
    CHECK(samplesUntilSilent(synth, 500000) < 500000);
    play(synth, {down(0, 0, G)}, 10);
    CHECK(lights() == Lights{true, false, false});
}

TEST_CASE("再生の開始: stopAll の後は初めの状態から。前の音は約 1.5 ms で消える") {
    struct Case {
        double rate;
        int tail;
    };
    const Events next = {down(0, 0, C), down(40, 1, E), up(900, 0, C), program(1500, 1, 0), down(1600, 1, G)};
    for (const Case& c : {Case{44100.0, 68}, Case{48000.0, 73}, Case{96000.0, 145}}) {
        CAPTURE(c.rate);
        const Events setup = {set(0, 1, TrackParam::Echo, 1)};
        std::vector<Signal> wants;
        const int gaps[] = {0, 1, 30, 500};  // 残りが出ている途中と、消えた後
        for (int gap : gaps) wants.push_back(play(setup + later(next, gap), 4000, 512, c.rate));
        int longest = 0;
        for (int at = 3000; at < 3024; ++at) {
            const Events before = setup + Events{playing(0, true), down(0, 0, C), down(0, 1, E), up(1000, 1, E),
                                                 up(2990, 0, C)};
            const Signal quiet = play(before + Events{stopAll(at)}, at + 500, 512, c.rate);
            for (int i = at; i < at + 500; ++i)
                if (quiet[static_cast<std::size_t>(i)] != 0.0f) longest = std::max(longest, i - at + 1);
            // どこで始めても、残りの後は初めから鳴らした時と同じ
            const std::size_t n = static_cast<std::size_t>(at % 4);
            CAPTURE(gaps[n]);
            const Signal got = play(before + Events{stopAll(at)} + later(next, at + gaps[n]), at + 4000, 512, c.rate);
            CHECK(part(got, at + c.tail, at + 4000) == part(wants[n], c.tail, 4000));
        }
        CHECK(longest <= c.tail);
        CHECK(longest >= c.tail - 1);
    }
}

TEST_CASE("再生の開始: stopAll は押さえている音も未処理のノートも消し、すぐ無音になる") {
    Synth synth;
    synth.prepare(kRate);
    play(synth, {down(0, 0, C), down(0, 1, C)}, 100);
    synth.noteOn(2, C, 1.0);
    synth.stopAll();
    for (int track = 0; track < 3; ++track) CHECK_FALSE(synth.isTrackActive(track));
    CHECK(samplesUntilSilent(synth, 1000) < 128);
    CHECK(allZero(play(synth, {up(0, 0, C)}, 3000)));
    // Poly の割り振りも、押さえていた音も残らない
    synth.setParam(ParamId::Mode, 1);
    play(synth, {down(0, 0, C), down(10, 0, E)}, 100);
    synth.stopAll();
    play(synth, {down(0, 0, E)}, 10);
    CHECK(synth.isTrackActive(0));
    CHECK_FALSE(synth.isTrackActive(1));
}

TEST_CASE("Synth: reset と prepare の後は初回と同じ。設定、ベンド、テンポ、再生中の印は残る") {
    const auto setUp = [](Synth& s) {
        s.setUserTone(7, sineTone(20));
        s.programChange(1, kFirstUserTone + 7);
        s.setParam(trackParam(0, TrackParam::Echo), 1);
        s.setParam(ParamId::EchoEnd, 1);
        s.setParam(trackParam(1, TrackParam::Arp), 1);
        s.setBend(0, -0.7);
        s.setTempo(97.0);
        s.setPlaying(true);
    };
    const Events notes = {down(10, 0, C), up(3000, 0, C), down(3000, 1, C), down(3000, 1, E)};
    for (double rate : {44100.0, 96000.0}) {
        Synth fresh;
        fresh.prepare(rate);
        setUp(fresh);
        const Signal want = play(fresh, notes, 60000);
        CHECK(fresh.isTrackActive(0));  // Next Note のエコーが続いている
        for (const bool prepares : {false, true}) {
            Synth synth;
            synth.prepare(prepares ? 48000.0 : rate);
            setUp(synth);
            play(synth, {down(0, 0, C), down(7, 1, G), down(9, 2, G)}, 1234);
            if (prepares) synth.prepare(rate);
            else synth.reset();
            CHECK(synth.isSilent());
            CHECK(play(synth, notes, 60000) == want);
        }
    }
}

TEST_CASE("Synth: 演奏中に確保しない") {
    Synth synth;
    synth.prepare(96000.0);
    synth.reset();
    std::vector<float> out(64);
    const Tone tone = sineTone(31, 0, 15);
    const long before = allocationCount();
    int silences = 0;
    for (int i = 0; i < 3000; ++i) {
        const bool isBusy = i % 1000 < 400;  // 残りで無音まで待つ
        if (isBusy) {
            synth.noteOn(i % 5, 40 + i % 7, 0.5);
            if (i % 3 == 0) synth.programChange(i % 3, i % 2 ? 0 : 64);
            if (i % 50 == 0) synth.setUserTone(0, tone);
            if (i % 90 == 0) synth.setParam(ParamId::Mode, i % 180 == 0);
            synth.setParam(trackParam(i % 3, TrackParam::Arp), i % 4 == 0);
            synth.setParam(trackParam(i % 3, TrackParam::Echo), i % 5 == 0);
            synth.setBend(i % 4, 0.1);
            synth.setPlaying(i % 70 < 50);
            if (i % 130 == 0) synth.stopAll();
        }
        for (int channel = 0; channel < 5; ++channel) synth.noteOff(channel, 40 + (i - channel + 35) % 7);
        if (i % 1000 == 400) synth.stopAll();
        synth.render(out.data(), 64);
        silences += synth.isSilent();
    }
    synth.stopEchoes();
    synth.reset();
    CHECK(allocationCount() == before);
    CHECK(silences > 100);
}

TEST_CASE("Synth: 無作為の列で、全部離して止めれば、明かりが消えて無音になる") {
    std::mt19937 rng(12);
    const auto below = [&](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
    constexpr double kRates[] = {44100.0, 96000.0, 192000.0};
    int stuck = 0, noisy = 0;
    for (int scene = 0; scene < 100; ++scene) {
        Synth synth;
        synth.prepare(kRates[scene % 3]);
        // 待つ時間を短くするため、余韻の短い 2 つの音色で
        synth.setUserTone(0, sineTone(31, 0, 15, 20));
        synth.setUserTone(1, sineTone(31, 12, 15, 0));
        for (int track = 0; track < 3; ++track) synth.programChange(track, 64);
        synth.setParam(ParamId::Mode, below(2));
        synth.setParam(ParamId::EchoEnd, below(2));
        synth.setParam(ParamId::EchoTime, 50);
        for (int track = 0; track < 3; ++track) {
            synth.setParam(trackParam(track, TrackParam::Echo), below(3) > 0);
            synth.setParam(trackParam(track, TrackParam::Arp), below(5) < 2);
        }
        bool isPlaying = below(2) == 0;
        synth.setPlaying(isPlaying);
        std::vector<NoteEvent> held;
        for (int i = 3 + below(23); i > 0; --i) {
            const int what = below(100);
            if (what < 50) {
                held.push_back(on(C + below(6), 100, below(3)));
                synth.noteOn(held.back().source, held.back().pitch, 1.0);
            } else if (what < 85 && !held.empty()) {
                const auto it = held.begin() + below(static_cast<int>(held.size()));
                synth.noteOff(it->source, it->pitch);
                held.erase(it);
            } else if (what < 90) {
                synth.setParam(ParamId::Mode, below(2));
            } else if (what < 95) {
                synth.programChange(below(3), 64 + below(2));
            } else if (what < 97) {
                synth.setPlaying(isPlaying = !isPlaying);
            }
            play(synth, {}, below(7));
        }
        const bool stopsFirst = below(2) == 0;
        if (stopsFirst) synth.setPlaying(false);
        for (const NoteEvent& e : held) synth.noteOff(e.source, e.pitch);
        play(synth, {}, 3);
        synth.setPlaying(false);
        play(synth, {}, 11000);  // 再生していない時に弾いた音は、Echo Time(50 ms)まで続く
        for (int track = 0; track < 3; ++track) stuck += synth.isTrackActive(track);
        noisy += samplesUntilSilent(synth, 500000) == 500000;
    }
    CHECK(stuck == 0);
    CHECK(noisy == 0);
}
