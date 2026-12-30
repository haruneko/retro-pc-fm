#include "doctest.h"

#include <cmath>
#include <string>
#include <vector>

#include "rpf/synth.h"
#include "synth_player.h"

// 疑似エコーのうち、全体をつながないと見えない分(DESIGN §3.14、§7)。声の状態とレジスタの列は test_effects.cpp。
// 5b の場面は tools/prototypes/fm-review2/echo5b.cpp から。

using namespace rpf;

namespace {

constexpr int C = 60, E = 64, G = 67;
constexpr int kMs = 48;  // 1 ms のサンプル数

Events echo(int track, double ms = 400) {
    return {set(0, track, TrackParam::Echo, 1), set(0, ParamId::EchoTime, ms)};
}
const Events kNextNote = {set(0, ParamId::EchoEnd, 1), playing(0, true)};

// events を鳴らした後の Synth。
struct Player {
    Synth synth;
    explicit Player(const Events& events, int total, double rate = 48000.0) {
        synth.prepare(rate);
        play(synth, events, total);
    }
    bool isLit(int track = 0) const { return synth.isTrackActive(track); }
    void run(int count) { play(synth, {}, count); }
};

}  // namespace

TEST_CASE("エコー: 次の音が来なくても、Echo Time と音色の余韻の後に無音になる") {
    struct Sound {
        std::string name;
        Tone tone;
        double seconds;  // Echo Time の後の鳴り終わり(DESIGN §3.14 の表。8192 サンプルの待ちを含む)
    };
    Tone chord = sineTone(31, 0, 7, 20);
    for (int op = 1; op < 3; ++op) {
        chord.v[toneIndex(op, OpParam::Tl)] = static_cast<std::uint8_t>(20 + 4 * op);
        chord.v[toneIndex(op, OpParam::Ml)] = static_cast<std::uint8_t>(2 * op);
    }
    const Sound sounds[] = {{"E.Piano", kInitialTone, 1.0},
                            {"減らない音", chord, 1.0},
                            {"余韻の長い音", sineTone(31, 0, 2, 20), 20.0},
                            {"立ち上がりの遅い音", sineTone(8, 0, 4, 20), 6.0}};
    for (const Sound& sound : sounds) {
        CAPTURE(sound.name);
        Player p(write(0, 0, sound.tone) + echo(0) + Events{down(0, 0, C), up(300 * kMs, 0, C)}, 699 * kMs);
        CHECK(p.isLit());
        CHECK_FALSE(p.synth.isSilent());
        p.run(2 * kMs);
        CHECK_FALSE(p.isLit());
        const int limit = static_cast<int>(sound.seconds * 48000);
        const int n = samplesUntilSilent(p.synth, limit);
        CHECK(n < limit);
        CHECK(n > 8000);
    }
}

TEST_CASE("エコー: stopEchoes、再生の停止、スイッチのオフ、Mode の変更で、エコー中の声だけがその場で離れる") {
    const Event ends[] = {{0, [](Synth& s) { s.stopEchoes(); }},
                          playing(0, false),
                          set(0, 0, TrackParam::Echo, 0),
                          set(0, ParamId::EchoEnd, 0)};
    for (const Event& end : ends) {
        Player p(write(0, 0, sineTone()) + echo(0) + echo(1) + kNextNote +
                     Events{down(0, 0, C), down(0, 1, E), up(100, 0, C)},
                 1000 * kMs);
        CHECK(p.isLit(0));
        end.apply(p.synth);
        p.run(1);
        CHECK_FALSE(p.isLit(0));
        CHECK(p.isLit(1));  // 押している音は続く
    }
    Player p(echo(0) + Events{down(0, 0, C), up(100, 0, C)}, 200);
    p.synth.setParam(ParamId::Mode, 1);
    p.run(1);
    CHECK_FALSE(p.isLit(0));
}

TEST_CASE("エコー: 再生中に押した音は、止めた後に離してもエコーにならない。再生していない時に弾いた音はなる") {
    Player stopped(echo(0) + Events{playing(0, true), down(0, 0, C), playing(1000, false), up(1000, 0, C)}, 1001);
    CHECK_FALSE(stopped.isLit());
    Player played(echo(0) + Events{down(0, 0, C), up(1000, 0, C)}, 1001);
    CHECK(played.isLit());
}

TEST_CASE("エコー: Next Note は、再生中でなければ Time とビット単位で同じ") {
    const Events notes = write(0, 0, sineTone()) + echo(0, 50) +
                         Events{down(0, 0, C), up(4000, 0, C), down(12000, 0, E), up(13000, 0, E)};
    const Events nextNote = {set(0, ParamId::EchoEnd, 1)};
    const Signal time = play(notes, 40000);
    CHECK(play(notes + nextNote, 40000) == time);
    CHECK(play(notes + nextNote + Events{playing(0, false)}, 40000) == time);
    CHECK(play(notes + Events{playing(0, true)}, 40000) == time);
    CHECK(play(notes + kNextNote, 40000) != time);
}

TEST_CASE("エコー: Next Note で再生中なら、次の音まで続く。Poly では使われなかった声も次の音で離れる") {
    const Events sines = write(0, 0, sineTone());
    // Echo Level が 0 なら、押し続けた音と同じ
    CHECK(play(sines + echo(0, 50) + kNextNote + Events{set(0, 0, TrackParam::EchoLevel, 0), down(0, 0, C), up(1000, 0, C), down(90000, 0, E)}, 96000) ==
          play(sines + Events{down(0, 0, C), down(90000, 0, E)}, 96000));

    Player p(kPoly + echo(0, 50) + kNextNote + sines + Events{down(0, 0, C), down(0, 0, E), up(100, 0, C), up(100, 0, E)}, 48000);
    CHECK(p.isLit(0));
    CHECK(p.isLit(1));
    play(p.synth, {down(0, 0, G)}, 10);
    CHECK_FALSE(p.isLit(0));
    CHECK_FALSE(p.isLit(1));
    CHECK(p.isLit(2));
}

TEST_CASE("エコー: Next Note でも、減って消えた音は Echo Time を過ぎれば無音に入り、次の音は初回と同じ") {
    for (double rate : {44100.0, 96000.0, 192000.0}) {
        CAPTURE(rate);
        const Events setup = write(0, 0, sineTone(31, 10, 7, 31)) + echo(0) + kNextNote;
        const Events notes = {down(0, 0, C), up(100, 0, C)};
        Player p(setup + notes, 101, rate);
        const int n = samplesUntilSilent(p.synth, static_cast<int>(10 * rate));
        MESSAGE("減って消えるエコーが終わるまで " << n / rate << " 秒 @ " << rate << " Hz");
        CHECK(n < 4 * rate);
        CHECK(n > 2 * rate);
        CHECK_FALSE(p.isLit());
        CHECK(play(p.synth, notes, 20000) == play(setup + notes, 20000, 512, rate));
    }
    // 立ち上がらないキャリアが混ざっていても終わる
    Tone partly = sineTone(31, 24);
    partly.v[toneIndex(3, OpParam::Ar)] = 0;
    Player mixed(write(0, 0, partly) + echo(0, 50) + kNextNote + Events{down(0, 0, C), up(100, 0, C)}, 48000);
    CHECK(mixed.synth.isSilent());
    // Echo Time を過ぎるまでは終わらない
    Player p(write(0, 0, sineTone(31, 24)) + echo(0, 2000) + kNextNote + Events{down(0, 0, C), up(100, 0, C)}, 1999 * kMs);
    CHECK(p.isLit());
    p.run(150);
    CHECK_FALSE(p.isLit());
    CHECK(p.synth.isSilent());
}

TEST_CASE("エコー: 立ち上がりの遅い音は、音が出る前に切られない") {
    const Tone slow = sineTone(3, 0, 7, 31);
    const Events level = {set(0, 0, TrackParam::EchoLevel, 0)};
    for (double rate : {44100.0, 96000.0, 192000.0}) {
        CAPTURE(rate);
        const int total = static_cast<int>(rate);
        const Events setup = write(0, 0, slow) + level;
        const Signal held = play(setup + Events{down(0, 0, C)}, total, 512, rate);
        REQUIRE(allZero(part(held, 0, total / 3)));
        REQUIRE_FALSE(allZero(held));
        CHECK(play(setup + echo(0, 50) + kNextNote + Events{down(0, 0, C), up(50, 0, C)}, total, 512, rate) == held);
    }
    // 前の音が聞こえていても、数えるのは最後に鍵を押してから
    const Events before = write(0, 0, sineTone(31, 24, 15)) + level + Events{userTone(0, 0, slow), down(0, 0, C)} +
                          Events{program(24000, 0, kFirstUserTone), down(24000, 0, E)};
    const Signal held = play(before, 96000);
    REQUIRE_FALSE(allZero(part(held, 80000, 96000)));
    CHECK(play(before + echo(0, 50) + kNextNote + Events{up(24050, 0, E)}, 96000) == held);
}

namespace {

// Track 2 で弾いた最後の音がエコーになっても、押し続けた時と同じに鳴るか。Echo Level は 0 にする。
// 押すのは at の時。離す頃まで、Track 1 の余韻が聞こえている。
bool isEchoWhole(const Events& setup, int at, int pitch, int total, double rate = 48000.0) {
    const Events notes = setup + write(0, 0, sineTone(31, 0, 10)) +
                         Events{set(0, 1, TrackParam::EchoLevel, 0), down(at - 1000, 0, G), down(at, 1, pitch), up(at + 100, 0, G)};
    const Signal held = play(notes, total, 512, rate);
    // 出力 0 が 148 ms より長く続いた後に、音が出てくる場面であること
    REQUIRE(allZero(part(held, at + total / 8, at + total / 4)));
    REQUIRE_FALSE(allZero(part(held, total * 3 / 4, total)));
    return play(notes + later(echo(1, 50) + kNextNote, at) + Events{up(at + 100, 1, pitch)}, total, 512, rate) == held;
}

}  // namespace

TEST_CASE("エコー: 立ち上がりの遅い音は、ほかのトラックの余韻が先に聞こえていても、音が出る前に切られない") {
    for (double rate : {44100.0, 96000.0}) {
        CAPTURE(rate);
        CHECK(isEchoWhole(write(0, 1, sineTone(3, 0, 7, 31)), 1000, C, static_cast<int>(rate), rate));
    }
    // 立ち上がりが終わる間際まで音が出ない
    CHECK(isEchoWhole(write(0, 1, sineTone(4, 0, 7, 102)), 1000, 24, 6 * 48000));
    // 同じ音色で弾き直すと、立ち上がりも頭から
    const Tone slow = sineTone(6, 0, 15, 102);
    CHECK(isEchoWhole(write(0, 1, slow) + Events{down(0, 1, 26), up(118000, 1, 26)}, 120000, 24, 200000));
    // 途中で AR が遅くなった
    CHECK(isEchoWhole(write(0, 1, sineTone(9, 0, 7, 94)) + Events{set(6000, opParam(1, 0, OpParam::Ar), 4)}, 1000, 24, 6 * 48000));
}

TEST_CASE("エコー: SSG-EG で後から聞こえてくる音も、ほかの余韻に隠れて切られない") {
    // 形 4 は 0 から始まり、減る速さで逆に大きくなる
    Tone rising = sineTone(31, 0, 7, 94);
    rising.v[toneIndex(0, OpParam::Dr)] = 8;
    rising.v[toneIndex(0, OpParam::Sl)] = 15;
    rising.v[toneIndex(0, OpParam::SsgEg)] = 5;
    const Events setup = write(0, 0, sineTone(31, 0, 10)) + write(0, 1, rising) +
                         Events{set(0, 1, TrackParam::EchoLevel, 0), down(0, 0, G), down(1000, 1, C), up(1100, 0, G)};
    const Signal held = play(setup, 96000);
    REQUIRE(allZero(part(held, 24000, 32000)));
    REQUIRE_FALSE(allZero(part(held, 48000, 96000)));
    const bool isSame = play(setup + echo(1, 50) + kNextNote + Events{up(1100, 1, C)}, 96000) == held;
    CHECK(isSame);
}

TEST_CASE("エコー: 一度も音が出ないエコーと、ほかの鍵が押されている間のエコーは、終わらせない") {
    const Events notes = {down(0, 0, C), up(100, 0, C)};
    Player quiet(write(0, 0, sineTone(31, 0, 7, 127)) + echo(0, 50) + kNextNote + notes, 3 * 48000);
    CHECK(quiet.isLit());
    CHECK_FALSE(quiet.synth.isSilent());
    quiet.synth.setPlaying(false);
    CHECK(samplesUntilSilent(quiet.synth, 10) < 10);

    const Tone fading = sineTone(31, 24);
    Player held(write(0, 0, fading) + write(0, 1, fading) + echo(0, 50) + kNextNote + notes + Events{down(0, 1, E)}, 48000);
    CHECK(held.isLit(0));
    held.synth.noteOff(1, E);
    held.run(1);
    CHECK_FALSE(held.isLit(0));
    CHECK(held.synth.isSilent());
}
