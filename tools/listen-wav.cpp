// 中核の音を耳で確かめるための短い曲を WAV(48 kHz、16 bit、モノラル)に書き出す。中核の出力に手を加えない。
// 使い方: listen-wav 出力先    ビルドは tools/listen-wav.sh が行う
// 長さ、最大の音量などを表にし、10〜20 秒でない、無音、音量の上限(1.0)に届いた、のどれかなら 1 で終わる。

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

#include "rpf/synth.h"
#include "song.h"
#include "wav.h"

using namespace rpf;

namespace {

constexpr int kBar = 16;     // 1 小節の 16 分音符の数

// ---- 用意した音色の番号(0 から) ----
constexpr int kEPiano = 0, kSynthBass = 1, kBrass = 3, kStrings = 4, kLeadSaw = 5;

// ---- 曲(この道具のために書いたもの) ----
// 書き方は song.h。

const char* const kPianoPhrase[6] = {
    "D4:3 F4':1 A4:2 E5:4 D5':2 C5:4", "Bb3:3 D4':1 F4:2 C5:4 A4':2 F4:4", "G3:3 Bb3':1 D4:2 A4:4 G4':2 F4:4",
    "A3:3 C#4':1 E4:2 Bb4:4 A4':2 G4:4", "D4:2 A4':2 F5:4 E5:2 C5':2 A4:4", "D4+F4+A4:12 r:4",
};
const char* const kBassPhrase[6] = {
    "D2:2 r:1 D2':1 D3:2 D2:2 C2:2 D2':1 F2:1 A2:4", "Bb1:2 r:1 Bb1':1 Bb2:2 Bb1:2 A1:2 Bb1':1 D2:1 F2:4",
    "G1:2 r:1 G1':1 G2:2 G1:2 F1:2 G1':1 Bb1:1 D2:4", "A1:2 r:1 A1':1 A2:2 A1:2 E2:2 G2':1 A2:1 C#3:4",
    "D2:2 D3':1 D2:1 C3:2 A2:2 F2:2 E2':1 D2:1 A1:4", "D2:12 r:4",
};
const char* const kBrassPhrase[6] = {
    "F4:2 F4':1 r:1 G4:2 A4:6 r:4", "D4:2 D4':1 r:1 F4:2 G4:6 r:4", "Bb4:2 A4':1 r:1 G4:2 D5:8 r:2",
    "C#5:2 A4':1 r:1 E4:2 A4:8 r:2", "D5:3 r:1 C5:3 r:1 A4:3 r:1 F4:4", "D4:12 r:4",
};
const char* const kStringsPhrase[6] = {
    "A4:16", "Bb4:8 D5:8", "C5:10 Bb4:6", "A4:16", "F5:8 E5:8", "D5:14 r:2",
};
const char* const kLeadPhrase[6] = {
    "D5:3 E5:1 F5:4 A5:2 G5':1 F5:1 E5:4", "D5:3 C5':1 Bb4:4 r:2 D5:2 F5:4", "G5:3 F5':1 E5:2 D5:2 Bb4:4 D5:4",
    "C#5:4 E5:2 A5:6 r:4", "F5:2 E5':1 D5:1 A5:4 C6:2 A5':2 G5:2 E5:2", "D5:12 r:4",
};

// 3 トラックの曲。
const char* const kSongLead[8] = {
    "r:4 A4:2 D5:2 E5:3 F5':1 E5:4", "D5:6 C5':2 A4:8", "r:4 G4:2 Bb4:2 D5:3 E5':1 F5:4", "E5:6 C#5':2 E5:8",
    "F5:3 G5':1 A5:4 G5:2 F5':2 E5:4", "F5:3 D5':1 Bb4:4 r:2 D5:2 F5:4", "G5:4 F5:2 E5':2 D5:3 E5':1 C#5:4", "D5:16",
};
const char* const kSongPiano[8] = {
    "F4:2 A4':2 C5':2 A4':2 F4:2 A4':2 D5':2 A4':2", "F4:2 A4':2 C5':2 A4':2 E4:2 A4':2 C5':2 A4':2",
    "D4:2 G4':2 Bb4':2 G4':2 D4:2 G4':2 Bb4':2 G4':2", "E4:2 G4':2 C#5':2 G4':2 E4:2 A4':2 C#5':2 A4':2",
    "D4:2 F4':2 A4':2 F4':2 E4:2 A4':2 C5':2 A4':2", "D4:2 F4':2 Bb4':2 F4':2 D4:2 F4':2 Bb4':2 F4':2",
    "D4:2 G4':2 Bb4':2 G4':2 E4:2 G4':2 C#5':2 G4':2", "D4:4 F4':4 A4':8",
};
const char* const kSongBass[8] = {
    "D2:3 D2':1 r:2 D2:2 A1:2 C2:2 D2:4", "D2:3 D2':1 r:2 D2:2 C2:2 E2:2 A1:4", "G1:3 G1':1 r:2 G1:2 D2:2 F2:2 G2:4",
    "A1:3 A1':1 r:2 A1:2 E2:2 G2:2 A2:4", "D2:3 D2':1 r:2 D2:2 A1:3 A1':1 C2:4", "Bb1:3 Bb1':1 r:2 Bb1:2 F2:2 D2:2 Bb1:4",
    "G1:3 G1':1 r:2 Bb1:2 A1:3 A1':1 E2:4", "D2:16",
};

// ---- 鳴らし方 ----

// 1 つの音色だけで 6 小節。和音のある E.Piano は Poly にする。
Song tonePhrase(int tone, const char* const (&phrase)[6], Mode mode = Mode::Track, double gate = 0.9) {
    Song song;
    song.set(ParamId::Mode, static_cast<double>(mode));
    song.tone(0, tone);
    for (int b = 0; b < 6; ++b) song.bar(0, b * kBar, phrase[b], gate);
    return song;
}

void vibrato(Song& song, int track, double delayMs, double cents, int at = 0) {
    song.set(track, TrackParam::VibDelay, delayMs, at);
    song.set(track, TrackParam::VibRate, 5.5, at);
    song.set(track, TrackParam::VibDepth, cents, at);
    song.set(track, TrackParam::Vib, 1, at);
}

// Lead Saw、E.Piano、Synth Bass の 3 本。
Song threeTracks() {
    Song song;
    song.tone(0, kLeadSaw);
    song.tone(1, kEPiano);
    song.tone(2, kSynthBass);
    song.set(0, TrackParam::Volume, 122);
    vibrato(song, 0, 300, 20);
    for (int b = 0; b < 8; ++b) {
        song.bar(0, b * kBar, kSongLead[b]);
        song.bar(1, b * kBar, kSongPiano[b]);
        song.bar(2, b * kBar, kSongBass[b]);
    }
    return song;
}

// 1〜3 小節: 高速切り替え。4 小節: 2 本を同じ高さで。5 小節: 片方だけデチューン。6〜7 小節: 遅れビブラート。
Song arpDetuneVibrato() {
    Song song;
    song.tone(0, kBrass);
    song.set(0, TrackParam::Arp, 1);
    song.bar(0, 0, "D4+F4+A4:16", 0.95);
    song.bar(0, kBar, "Bb3+D4+F4:16", 0.95);
    song.bar(0, 2 * kBar, "A3+C#4+E4:14", 0.95);

    const int unison = 3 * kBar;
    song.set(0, TrackParam::Arp, 0, unison * kStep);
    for (int track : {0, 1}) {
        song.tone(track, kLeadSaw, unison * kStep);
        song.set(track, TrackParam::Volume, 121, unison * kStep);
        for (int b = 3; b < 5; ++b) song.bar(track, b * kBar, "D4:4 F4:4 A4:6 r:2");
    }
    song.set(1, TrackParam::DetuneSw, 1, 4 * kBar * kStep);

    song.tone(0, kStrings, 5 * kBar * kStep);
    vibrato(song, 0, 500, 40, 5 * kBar * kStep);
    song.bar(0, 5 * kBar, "A4:16", 0.95);
    song.bar(0, 6 * kBar, "D5:14", 0.95);
    return song;
}

// 前半はオフ、後半は同じ旋律でオン。
Song echoOffThenOn() {
    static const char* const kSparse[3] = {
        "A4:2 r:2 D5:2 r:2 F5:2 r:6", "E5:2 r:2 C5:2 r:2 A4:2 r:6", "Bb4:2 r:2 A4:2 r:2 D4:2 r:6",
    };
    Song song;
    song.tone(0, kLeadSaw);
    song.set(0, TrackParam::Echo, 1, 3 * kBar * kStep);
    for (int b = 0; b < 6; ++b) song.bar(0, b * kBar, kSparse[b % 3]);
    return song;
}

// 同じ 2 小節を、Brightness -16、0、+16 で。
Song brightness() {
    Song song;
    song.set(ParamId::Mode, static_cast<double>(Mode::Poly));
    for (int part = 0; part < 3; ++part) {
        song.set(0, TrackParam::Brightness, 16 * (part - 1), 2 * part * kBar * kStep);
        song.bar(0, 2 * part * kBar, kPianoPhrase[0]);
        song.bar(0, (2 * part + 1) * kBar, "D4+F4+A4:12 r:4");
    }
    return song;
}

// 同じ音を、ベロシティ 127 から少しずつ弱く、また強く弾く。段の違いだけが変わる。
Song volumeSteps(VolumeSteps steps) {
    static const char* const kNames[4] = {"D4", "F4", "A4", "F4"};
    constexpr int kNotes = 48;
    Song song;
    song.set(ParamId::VolumeSteps, static_cast<double>(steps));
    song.tone(0, kBrass);
    for (int i = 0; i < kNotes; ++i) {
        const int fromEdge = std::min(i, kNotes - 1 - i);
        song.bar(0, 2 * i, std::string(kNames[i % 4]) + ":2", 0.9, (127 - 4 * fromEdge) / 127.0);
    }
    return song;
}

bool save(const std::string& path, const std::string& name, const Song& song) {
    const std::vector<float> x = song.render();
    double peak = 0.0, power = 0.0;
    std::size_t silence = 0, longest = 0;  // 続けて無音の長さ(終わりの余韻を除く)
    for (float v : x) {
        peak = std::max(peak, std::fabs(static_cast<double>(v)));
        power += static_cast<double>(v) * static_cast<double>(v);
        if (std::fabs(v) < 1e-4f) {
            ++silence;
        } else {
            longest = std::max(longest, silence);
            silence = 0;
        }
    }
    const double seconds = static_cast<double>(x.size()) / kWavRate;
    const double rms = std::sqrt(power / static_cast<double>(x.size()));
    Samples samples;
    for (float v : x) samples.push_back(toSample(v));
    const bool written = writeWav(path + "/" + name, samples);
    const bool ok = written && seconds >= 10.0 && seconds <= 20.0 && rms > 0.01 && peak < 1.0;
    std::printf("%s %-42s %5.2f 秒  最大 %.3f (%5.1f dBFS)  平均 %5.1f dBFS  途中の一番長い無音 %.2f 秒\n", ok ? "良い" : "だめ",
                name.c_str(), seconds, peak, 20.0 * std::log10(peak), 20.0 * std::log10(rms),
                static_cast<double>(longest) / kWavRate);
    return ok;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("使い方: listen-wav 出力先\n");
        return 2;
    }
    const std::string out = argv[1];
    bool ok = true;
    ok = save(out, "01a_tone_epiano.wav", tonePhrase(kEPiano, kPianoPhrase, Mode::Poly)) && ok;
    ok = save(out, "01b_tone_synth_bass.wav", tonePhrase(kSynthBass, kBassPhrase)) && ok;
    ok = save(out, "01c_tone_brass.wav", tonePhrase(kBrass, kBrassPhrase)) && ok;
    ok = save(out, "01d_tone_strings.wav", tonePhrase(kStrings, kStringsPhrase, Mode::Track, 0.95)) && ok;
    ok = save(out, "01e_tone_lead_saw.wav", tonePhrase(kLeadSaw, kLeadPhrase)) && ok;
    ok = save(out, "02_song_saw_epiano_bass.wav", threeTracks()) && ok;
    ok = save(out, "03_arp_then_detune_then_vibrato.wav", arpDetuneVibrato()) && ok;
    ok = save(out, "04_echo_off_then_on.wav", echoOffThenOn()) && ok;
    ok = save(out, "05_brightness_minus_zero_plus.wav", brightness()) && ok;
    ok = save(out, "06a_velocity_16steps.wav", volumeSteps(VolumeSteps::Sixteen)) && ok;
    ok = save(out, "06b_velocity_smooth.wav", volumeSteps(VolumeSteps::Smooth)) && ok;
    return ok ? 0 : 1;
}
