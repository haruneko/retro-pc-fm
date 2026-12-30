#include "doctest.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>

#include "driver_rig.h"
#include "rpf/synth.h"
#include "synth_player.h"

// 出力の上限と、処理時間の記録(DESIGN §2.5、§10.2)。

using namespace rpf;

TEST_CASE("上限: 用意した音色は、3 トラック同時に鳴らしてもチップの中で頭打ちにならない") {
    for (int number = 0; number < kNumTones; ++number) {
        const Tone* tone = presetTone(number);
        if (!tone) continue;
        CAPTURE(number);
        int worst = 0;
        // 高さで変わるのは速さの細かい差だけなので、1 番のほかは 3 半音ごと(サニタイザー付きで長くなりすぎるため)
        for (int pitch = 0; pitch < 128; pitch += number == 0 ? 1 : 3) {
            DriverRig rig(8000.0);
            for (int track = 0; track < kNumTracks; ++track) {
                rig.setTone(track, *tone);
                rig.on(pitch, track);
            }
            rig.run(1600);  // 0.2 秒
            worst = std::max(worst, rig.peakSince(0));
        }
        for (int pitch : {48, 72}) {  // 立ち上がりの遅い音と、うなりで後から大きくなる音
            DriverRig rig(8000.0);
            for (int track = 0; track < kNumTracks; ++track) {
                rig.setTone(track, *tone);
                rig.on(pitch, track);
            }
            rig.run(8000);  // 1 秒
            worst = std::max(worst, rig.peakSince(0));
        }
        MESSAGE("音色 " << number + 1 << " の最大値: " << worst);
        CHECK(worst < 32767);
        CHECK(worst > 8176);
    }
}

TEST_CASE("用意した音色: どの高さでも音が出て、鍵を離すと 4 秒のうちに無音になる") {
    for (int number = 0; presetTone(number); ++number) {
        for (int pitch : {36, 60, 84}) {
            CAPTURE(number);
            CAPTURE(pitch);
            Synth synth;
            synth.prepare(48000.0);
            const Signal held = play(synth, {program(0, 0, number), down(0, 0, pitch), up(24000, 0, pitch)}, 24001);
            CHECK(peakOf(held) > 0.05);
            Signal tail(4800);
            int blocks = 0;  // 0.1 秒ずつ
            for (; !synth.isSilent() && blocks < 40; ++blocks) synth.render(tail.data(), 4800);
            CHECK(blocks < 40);
        }
    }
}

TEST_CASE("Synth: 3 トラックを鳴らした処理時間を記録する") {
    for (const bool isLong : {true, false}) {
        const double rate = isLong ? 44100.0 : 192000.0;
        const int seconds = isLong ? 10 : 1;
        Synth synth;
        synth.prepare(rate);
        Events e = {set(0, ParamId::ArpMode, 0), set(0, ParamId::ArpTime, 1), set(0, slotDetuneParam(0), 5)};
        for (int track = 0; track < kNumTracks; ++track) {
            e = e + write(0, track, sineTone(31, 0, 7, 20)) +
                Events{set(0, track, TrackParam::Vib, 1), set(0, track, TrackParam::VibDelay, 0),
                       set(0, track, TrackParam::Arp, 1), down(0, track, 60 + track), down(0, track, 70 + track)};
        }
        for (const Event& v : e) v.apply(synth);
        std::vector<float> out(static_cast<std::size_t>(rate));
        const auto time = [&] {
            const auto start = std::chrono::steady_clock::now();
            for (int i = 0; i < seconds; ++i) synth.render(out.data(), static_cast<int>(out.size()));
            const std::chrono::duration<double, std::milli> ms = std::chrono::steady_clock::now() - start;
            return ms.count();
        };
        const double busy = time();
        CHECK(peakOf(out) > 0.01);
        synth.reset();
        const double silent = time();
        MESSAGE(seconds << " 秒ぶん @ " << rate << " Hz: " << busy << " ms、無音なら " << silent << " ms");
        CHECK(silent < busy / 5);
    }
}

TEST_CASE("上限: チップの中で頭打ちした音は、レート変換の後で切らない。どこまで超えるかを記録する") {
    // 変調を深くかけた 9 つのキャリアを最大の音量で重ね、上下に張り付く、角の立った波にする
    Tone loud = sineTone();
    loud.v[kToneAlg] = 5;
    loud.v[kToneFb] = 7;
    for (int op = 0; op < kNumOps; ++op) loud.v[toneIndex(op, OpParam::Tl)] = 0;
    for (double rate : {44100.0, 48000.0, 96000.0}) {
        CAPTURE(rate);
        double worst = 0.0;
        for (int pitch : {48, 60, 72, 84}) {
            Events e;
            for (int track = 0; track < kNumTracks; ++track) e = e + write(0, track, loud) + Events{down(0, track, pitch)};
            worst = std::max(worst, peakOf(play(e, static_cast<int>(rate) / 2, 512, rate)));
        }
        MESSAGE("頭打ちした音の山 @ " << rate << " Hz: " << worst);
        CHECK(worst > 1.1);
        CHECK(worst < 3.0);
    }
}

TEST_CASE("余韻: RR が 0 の音でも、いつかは無音になる") {
    // 一番長い余韻は、KS 0 の MIDI 0 で 184 秒(この場面の音程と KS を変えて測った)。ここでは速く消える KS 3 で見る
    Tone tone = sineTone(31, 0, 0);
    tone.v[toneIndex(0, OpParam::Ks)] = 3;
    Synth synth;
    synth.prepare(8000.0);
    play(synth, write(0, 0, tone) + Events{down(0, 0, 60), up(800, 0, 60)}, 801);
    const int n = samplesUntilSilent(synth, 30 * 8000);
    CHECK(n > 8000);
    CHECK(n < 30 * 8000);
}
