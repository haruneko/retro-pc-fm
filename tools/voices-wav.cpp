// 用意した音色の試し聞きの WAV(48 kHz、16 bit、モノラル)を書き出す。中核の出力に手を加えない。
// 使い方: voices-wav 出力先 [測定用の出力先]    ビルドは tools/voices-wav.sh が行う
// 1 音色 1 本(強く弾いた後、同じフレーズを弱く)と、全部を 2 秒ずつ鳴らす 1 本。
// 測定用は、音色ごとに低い音、中の音、高い音を 1 つずつ 2 秒押して離したもの。tools/measure-voices.py が読む。

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "rpf/tones.h"
#include "song.h"
#include "wav.h"

using namespace rpf;

namespace {

constexpr int kHalf = 12;                 // フレーズの半分(16 分音符の数)。1.5 秒
constexpr double kSoft = 64.0 / 127.0;    // 弱いほうのベロシティ
constexpr int kProbeHold = 2 * kWavRate;  // 測定用の音を押している長さ

// その音色らしい音域の、短いフレーズ(この道具のために書いたもの)。first と second が 12 ずつ。書き方は song.h。
struct Phrase {
    const char* first;
    const char* second;
    Mode mode;
    double gate;
    const char* range[3];  // 測る音: 低い、中、高い
};

constexpr Mode kMono = Mode::Track, kPoly = Mode::Poly;
const Phrase kPhrases[] = {
    /* E.Piano */ {"D4+F4+C5:4 A4':2 E5:3 D5':1 A4:2", "Bb3+D4+A4:4 F4':2 C5:2 A4:4", kPoly, 0.95, {"C3", "C4", "C5"}},
    /* Synth Bass */ {"D2:2 D2':1 D3:1 r:1 C2:1 D2:2 F2:2 A1:2", "Bb1:2 Bb1':1 Bb2:1 r:1 A1:1 C2:2 D2:4", kMono, 0.9, {"E1", "D2", "D3"}},
    /* Slap Bass */ {"E2:2 E2':1 E3:1 r:1 D3:1 E2:1 G2:1 A2:2 r:1 B2:1", "E2:2 G2':1 E3:1 r:1 D3:1 B2:1 A2:1 E2:4", kMono, 0.85, {"E1", "E2", "E3"}},
    /* Brass */ {"F4:2 F4':1 r:1 A4:2 C5:4 r:2", "Bb4:2 A4':1 r:1 G4:2 F4:5 r:1", kMono, 0.9, {"A3", "F4", "D5"}},
    /* Strings */ {"A4:8 G4:4", "Bb4:6 A4:6", kMono, 0.98, {"G3", "A4", "A5"}},
    /* Lead Saw */ {"D5:3 E5':1 F5:3 G5':1 A5:4", "G5:2 F5':1 E5':1 C5:2 D5:6", kMono, 0.92, {"D4", "D5", "D6"}},
    /* Lead Square */ {"G4:2 B4:1 D5:1 G5:4 F#5:2 D5:2", "E5:3 D5':1 B4:2 G4:6", kMono, 0.92, {"G4", "G5", "G6"}},
    /* Organ */ {"C4+E4+G4:4 C4+F4+A4:4 D4+F4+B4:4", "C4+E4+G4:3 r:1 E4+G4+C5:8", kPoly, 0.95, {"C3", "C4", "C5"}},
    /* Bell */ {"G5:4 D5:4 E5:4", "B4:4 D5:8", kPoly, 0.95, {"C4", "C5", "C6"}},
    /* Marimba */ {"C5:1 E5:1 G4:1 C5:1 A4:1 C5:1 F5:1 A4:1 G4:2 B4:2", "C5:1 G4:1 E4:1 G4:1 C5:1 D5:1 E5:1 G5:1 C5:4", kPoly, 0.8, {"C3", "C4", "C5"}},
    /* Clav */ {"D3:1 D4':1 r:1 F3:1 G3:1 r:1 D4:1 C4':1 A3:1 r:1 G3:2", "D3:1 D4':1 r:1 A3:1 C4:1 r:1 F3+A3+D4:2 r:1 C4':1 D3:2", kPoly, 0.75, {"D3", "D4", "D5"}},
    /* Harpsichord */ {"D4:1 F4:1 A4:1 D5:1 C#5:1 A4:1 E5:1 C#5:1 D5:1 F5:1 E5:1 D5:1", "Bb4:1 G4:1 E4:1 G4:1 A4:1 G4:1 F4:1 E4:1 D4+F4+A4:4", kPoly, 0.9, {"C3", "C4", "C5"}},
    /* Flute */ {"A5:4 B5:1 C6:1 B5:2 G5:4", "E5:2 G5:2 F5:1 E5:1 D5:6", kMono, 0.95, {"D4", "A5", "D6"}},
    /* Pluck */ {"E4:1 B4:1 E5:1 G5:1 F#5:1 D5:1 B4:1 F#4:1 G4:1 B4:1 D5:1 G5:1", "C5:1 E5:1 G5:1 C6:1 B5:1 G5:1 D5:1 B4:1 E4:1 G4:1 E5:2", kPoly, 0.8, {"E3", "E4", "E5"}},
    /* Mandolin */ {"D5:4 F#5:4 A5:4", "G5:3 E5:3 D5:6", kMono, 0.97, {"G3", "D5", "A5"}},
    /* Sine */ {"C5:4 D5:2 E5:2 G5:4", "F5:2 D5:2 C5:8", kMono, 0.92, {"C3", "C4", "C6"}},
    /* Trumpet */ {"D4:1 D4':1 G4:2 B4:2 D5:6", "C5:2 A4':1 r:1 F#4:2 G4:6", kMono, 0.9, {"A3", "C5", "A5"}},
    /* Vibraphone */ {"C4+E4+B4:4 D5:2 B4:2 G4:4", "A4+C5+E5:4 D5:2 G4:6", kPoly, 0.98, {"F3", "C4", "C5"}},
    /* Glocken */ {"E6:2 C6:1 D6:1 G6:4 F6:1 E6:1 C6:2", "A5:2 C6:2 B5:2 G5:2 C6:4", kPoly, 0.95, {"G5", "C6", "G6"}},
    /* Koto */ {"D4:3 Eb4:1 G4:2 A4:2 Bb4:1 A4:1 G4:2", "D5:1 Bb4:1 A4:1 G4:1 Eb4:2 D4+A4:6", kPoly, 0.98, {"G3", "D4", "D5"}},
    /* Steel Drum */ {"G4:2 B4:1 D5:2 G5:1 E5:2 D5:1 B4:1 C5:2", "A4:1 C5:1 E5:2 D5:1 B4:1 A4:2 G4+B4:4", kPoly, 0.9, {"C4", "C5", "C6"}},
    /* Music Box */ {"E6:1 G6:1 B5:2 C6:1 E6:1 A5:2 D6:2 F6:2", "G5+D6:2 B5:1 F6:1 E6:2 D6:2 C6:4", kPoly, 0.95, {"C5", "C6", "C7"}},
    /* Guitar */ {"A2:1 E3:1 C4:1 E4:1 B3:1 E4:1 G2:1 D3:1 B3:1 D4:1 G3:1 D4:1", "F2:1 C3:1 A3:1 C4:1 E4:1 C4:1 E2+B2+G#3:3 E4':1 G#3:2", kPoly, 0.98, {"E2", "A3", "E4"}},
    /* Harmonica */ {"G4:3 A4':1 C5:4 E5:2 D5:2", "C5:1 A4:1 G4+B4:4 E4:1 G4:1 C5:4", kPoly, 0.95, {"C4", "C5", "C6"}},
    /* Oboe */ {"A4:3 Bb4':1 A4:1 G4:1 E5:4 D5:2", "C#5:2 Bb4:2 A4:2 G4:1 F4:1 A4:4", kMono, 0.97, {"C4", "A4", "A5"}},
    /* Pipe Organ */ {"D4+A4+D5:4 C4+G4+E5:4 Bb3+F4+D5:4", "A3+E4+C#5:4 D3+A3+D4:8", kPoly, 0.97, {"C3", "C4", "C5"}},
    /* Timpani */ {"D2:3 D2':1 A2:4 D2:2 A2':1 A2:1", "D2:1 D2':1 D2:1 D2':1 A2:2 E2:2 D2:4", kMono, 0.95, {"C2", "F2", "C3"}},
    /* UFO */ {"C5:12", "F5:6 D5:6", kMono, 0.98, {"C4", "C5", "C6"}},
    /* Laser */ {"C5:3 C5:3 G5:2 G5:2 C5:2", "C6:1 C6:1 C6:1 G5:1 C5:4 E4:4", kMono, 0.95, {"C4", "C5", "C6"}},
    /* Mushi */ {"C5:5 r:1 C5:5 r:1", "C5:3 r:1 D5:3 r:1 C5:3 r:1", kMono, 0.98, {"A4", "C5", "E5"}},
    /* Train */ {"C2:12", "C2:6 E2:6", kMono, 0.99, {"C2", "C3", "C4"}},
    /* Rain Drop */ {"C5:2 G5:1 E5:3 D6:1 A5:2 C5:3", "E6:1 C6:2 G5:2 B4:3 F5:1 C6:3", kPoly, 0.9, {"C4", "C5", "C6"}},
};
constexpr int kVoices = static_cast<int>(sizeof kPhrases / sizeof kPhrases[0]);

void play(Song& song, int number, int at, const std::string& notes, double velocity) {
    song.set(ParamId::Mode, static_cast<double>(kPhrases[number].mode), at * kStep);
    song.tone(0, number, at * kStep);
    song.bar(0, at, notes, kPhrases[number].gate, velocity);
}

bool save(const std::string& path, const std::vector<float>& x, double shortest, double longest) {
    double peak = 0.0;
    Samples samples;
    for (float v : x) {
        peak = std::max(peak, std::fabs(static_cast<double>(v)));
        samples.push_back(toSample(v));
    }
    const double seconds = static_cast<double>(x.size()) / kWavRate;
    const bool ok = writeWav(path, samples) && seconds >= shortest && seconds <= longest && peak > 0.05 && peak < 1.0;
    if (!ok) std::printf("だめ: %s %.2f 秒 最大 %.3f\n", path.c_str(), seconds, peak);
    return ok;
}

std::string fileName(int number) {
    std::string name = toneName(number);
    std::replace(name.begin(), name.end(), ' ', '-');
    return (number < 9 ? "0" : "") + std::to_string(number + 1) + "_" + name;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("使い方: voices-wav 出力先 [測定用の出力先]\n");
        return 2;
    }
    const std::string out = std::string(argv[1]) + "/";
    bool ok = presetTone(kVoices - 1) && !presetTone(kVoices);
    if (!ok) std::printf("だめ: フレーズの数と、用意した音色の数が違う\n");
    Song all;
    for (int n = 0; ok && n < kVoices; ++n) {
        const Phrase& p = kPhrases[n];
        const std::string notes = std::string(p.first) + " " + p.second;
        Song song;
        play(song, n, 0, notes, 1.0);
        play(song, n, 2 * kHalf, notes, kSoft);
        ok = save(out + fileName(n) + ".wav", song.render(), 5.0, 8.0) && ok;
        play(all, n, n * (kHalf + 4), p.first, 1.0);
        for (int i = 0; argc > 2 && i < 3; ++i) {
            Synth synth;
            synth.prepare(kWavRate);
            synth.programChange(0, n);
            synth.noteOn(0, pitchOf(p.range[i]), 1.0);
            std::vector<float> x(kProbeHold * 3);
            synth.render(x.data(), kProbeHold);
            synth.noteOff(0, pitchOf(p.range[i]));
            synth.render(x.data() + kProbeHold, 2 * kProbeHold);
            ok = save(std::string(argv[2]) + "/" + fileName(n) + "_" + std::to_string(i) + "_" +
                          std::to_string(pitchOf(p.range[i])) + ".wav", x, 6.0, 6.0) && ok;
        }
    }
    ok = ok && save(out + "00_all.wav", all.render(), 60.0, 70.0);
    if (ok) std::printf("書き出した: %d 音色と、全部を続けた 1 本\n", kVoices);
    return ok ? 0 : 1;
}
