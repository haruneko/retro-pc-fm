#pragma once

#include <algorithm>
#include <cstddef>
#include <functional>
#include <map>
#include <ostream>
#include <vector>

#include "doctest.h"
#include "driver_rig.h"
#include "note_orders.h"

// 場面(どの時刻に何が届くか)を Driver で鳴らして、鍵と音程の列を見る道具。

inline constexpr int C = 60, D = 62, E = 64, F = 65, G = 67, A = 69, B = 71;
inline constexpr int kTl2 = 0x48, kTl4 = 0x4C;  // 初期の音色のキャリア(オペレーター 2 と 4)の TL
inline constexpr double kRates[] = {44100.0, 96000.0, 192000.0};

// 鳴っている音が変わった所。
inline constexpr int kNone = -1;  // 鍵を離したままになった
struct Turn {
    int time;  // ホストのサンプル
    int pitch;
    bool isStruck = true;  // 偽なら、鍵を押したまま音程だけが変わった
};
inline bool operator==(const Turn& a, const Turn& b) {
    return a.time == b.time && a.pitch == b.pitch && a.isStruck == b.isStruck;
}
inline std::ostream& operator<<(std::ostream& o, const Turn& t) {
    return o << '{' << t.time << ',' << t.pitch << (t.isStruck ? "" : ",false") << '}';
}
using Turns = std::vector<Turn>;

inline int pitchOfPair(int pair) {
    for (int p = 0; p < 128; ++p)
        if (pairOf(p) == pair) return p;
    return -2;
}

inline Turns turnsOf(const DriverRig::Writes& writes, int channel) {
    Turns turns;
    int high = 0, low = 0;
    const auto dropAt = [&](int time, bool isStruck) {
        if (!turns.empty() && turns.back().time == time && turns.back().isStruck == isStruck) turns.pop_back();
    };
    for (const RegisterWrite& w : writes) {
        const int time = static_cast<int>(w.host);
        if (w.address == 0xA4 + channel) high = w.data;
        if (w.address == 0xA0 + channel) {
            low = w.data;
            turns.push_back({time, pitchOfPair(high << 8 | low), false});
        }
        if (w.address != 0x28 || (w.data & 3) != channel) continue;
        if (w.data < 0xF0) {
            turns.push_back({time, kNone});
        } else {
            dropAt(time, false);  // 押す前に書いた音程
            dropAt(time, true);   // 押し直すために離した分
            turns.push_back({time, pitchOfPair(high << 8 | low)});
        }
    }
    return turns;
}

using Score = std::map<int, Position>;  // ホストのサンプル → ノート(source はチャンネル)
using Setup = std::function<void(DriverRig&)>;

inline DriverRig::Writes play(const std::vector<int>& times, const Timeline& timeline, const Setup& setup,
                              double rate = 44100.0) {
    DriverRig rig(rate);
    setup(rig);
    for (std::size_t i = 0; i < times.size(); ++i) {
        rig.run(times[i] - static_cast<int>(rig.log.host));
        for (const NoteEvent& e : timeline[i]) {
            if (e.isOn) rig.on(e.pitch, e.source, e.velocity);
            else rig.off(e.pitch, e.source);
        }
    }
    rig.run(10);
    return rig.take();
}

inline bool sameTimes(const DriverRig::Writes& a, const DriverRig::Writes& b) {
    return a == b && std::equal(a.begin(), a.end(), b.begin(), [](const RegisterWrite& x, const RegisterWrite& y) {
               return x.host == y.host && x.chip == y.chip;
           });
}

// どの順で届いても、書かれる列の全部が同じで、チャンネルごとに expected のとおり鳴る。
inline void check(const Score& score, const std::vector<Turns>& expected,
                  const Setup& setup = [](DriverRig&) {}, double rate = 44100.0) {
    std::vector<int> times;
    Timeline timeline;
    for (const auto& [time, events] : score) {
        times.push_back(time);
        timeline.push_back(events);
    }
    const DriverRig::Writes first = play(times, timeline, setup, rate);
    for (std::size_t ch = 0; ch < 3; ++ch) {
        CAPTURE(ch);
        CHECK(turnsOf(first, static_cast<int>(ch)) == (ch < expected.size() ? expected[ch] : Turns{}));
    }
    int differences = 0;
    forEachOrder(timeline, [&](const Timeline& shuffled) {
        differences += !sameTimes(play(times, shuffled, setup, rate), first);
    });
    CHECK(differences == 0);
}
