#pragma once

// 音を書き出す道具(listen-wav、voices-wav)が使う、短い曲の書き方と鳴らし方。
// 1 行が 1 小節。「音名:長さ(16 分音符の数)」、r は休み、+ は和音。音名の後の ' は 1 つごとに弱く弾く。

#include <cstddef>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "rpf/synth.h"
#include "wav.h"

constexpr int kStep = 6000;  // 16 分音符のサンプル数(120 BPM)

inline int pitchOf(const std::string& name) {
    static const std::map<char, int> semitones{{'C', 0}, {'D', 2}, {'E', 4}, {'F', 5}, {'G', 7}, {'A', 9}, {'B', 11}};
    const std::size_t octave = name.find_first_of("0123456789");
    const int shift = name.at(1) == '#' ? 1 : name.at(1) == 'b' ? -1 : 0;
    return semitones.at(name.at(0)) + shift + 12 * (name.at(octave) - '0' + 1);
}

// ---- 鳴らし方 ----

// 時刻(サンプル)ごとの呼び出し。同じ時刻では、先に足したものが先(設定をノートより先に足す)。
class Song {
public:
    void set(rpf::ParamId id, double v, int at = 0) {
        add(at, [=](rpf::Synth& s) { s.setParam(id, v); });
    }
    void set(int track, rpf::TrackParam p, double v, int at = 0) { set(rpf::trackParam(track, p), v, at); }
    // 用意した音色を番号(0 から)で呼ぶ。
    void tone(int track, int number, int at = 0) {
        add(at, [=](rpf::Synth& s) { s.programChange(track, number); });
    }
    // at は 16 分音符の数。gate は、音符の長さのうち鍵を押している割合。
    void bar(int track, int at, const std::string& text, double gate = 0.9, double velocity = 1.0) {
        std::istringstream words(text);
        for (std::string word; words >> word;) {
            const std::size_t colon = word.find(':');
            const int length = std::stoi(word.substr(colon + 1));
            if (word[0] != 'r') {
                std::istringstream names(word.substr(0, colon));
                for (std::string name; std::getline(names, name, '+');) {
                    const double v = velocity * (name.back() == '\'' ? 0.75 : 1.0);
                    note(track, pitchOf(name), at * kStep, static_cast<int>(length * kStep * gate), v);
                }
            }
            at += length;
        }
    }

    // 最後のノートが離れてから 1.5 秒ぶんの余韻を付ける。
    std::vector<float> render() const {
        rpf::Synth synth;
        synth.prepare(kWavRate);
        synth.reset();
        synth.setTempo(120.0);
        std::vector<float> out;
        const auto runTo = [&](int at) {
            const std::size_t from = out.size();
            out.resize(static_cast<std::size_t>(at));
            synth.render(out.data() + from, at - static_cast<int>(from));
        };
        for (const auto& [at, calls] : calls_) {
            runTo(at);
            for (const Call& call : calls) call(synth);
        }
        runTo(calls_.rbegin()->first + kWavRate * 3 / 2);
        return out;
    }

private:
    using Call = std::function<void(rpf::Synth&)>;
    void add(int at, Call call) { calls_[at].push_back(std::move(call)); }
    void note(int track, int pitch, int at, int length, double velocity) {
        add(at, [=](rpf::Synth& s) { s.noteOn(track, pitch, velocity); });
        add(at + length, [=](rpf::Synth& s) { s.noteOff(track, pitch); });
    }
    std::map<int, std::vector<Call>> calls_;
};
