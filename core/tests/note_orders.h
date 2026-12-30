#pragma once

#include <algorithm>
#include <cstddef>
#include <random>
#include <vector>

// 同じ位置に届いたノートの、届く順を入れ替えるための道具(DESIGN §3.2)。
struct NoteEvent {
    bool isOn;
    int pitch;
    int velocity;
    int source;
};

inline NoteEvent on(int pitch, int velocity = 100, int source = 0) {
    return {true, pitch, velocity, source};
}
inline NoteEvent off(int pitch, int source = 0) { return {false, pitch, 0, source}; }

using Position = std::vector<NoteEvent>;  // 同じ位置に届いたノート
using Timeline = std::vector<Position>;

template <class Notes>
void send(Notes& notes, const Position& events) {
    for (const NoteEvent& e : events) {
        if (e.isOn) notes.noteOn(e.pitch, e.velocity, e.source);
        else notes.noteOff(e.pitch);
    }
}

// 位置ごとの並びを全部組み合わせて visit(入れ替えた Timeline) を呼ぶ。戻り値は組み合わせの数。
template <class Visit>
long forEachOrder(const Timeline& timeline, Visit visit) {
    std::vector<std::vector<std::size_t>> order;
    for (const Position& p : timeline) {
        order.emplace_back(p.size());
        for (std::size_t i = 0; i < p.size(); ++i) order.back()[i] = i;
    }
    for (long count = 1;; ++count) {
        Timeline shuffled(timeline.size());
        for (std::size_t t = 0; t < timeline.size(); ++t) {
            for (std::size_t i : order[t]) shuffled[t].push_back(timeline[t][i]);
        }
        visit(shuffled);
        std::size_t t = 0;
        while (t < order.size() && !std::next_permutation(order[t].begin(), order[t].end())) ++t;
        if (t == order.size()) return count;
    }
}

// 重なり、打ち直し、長さ 0、余分なオフが混ざるよう、狭い音域で作った乱数のノート。
inline Timeline randomTimeline(std::mt19937& rng, int positions, int maxEvents, int pitches) {
    const auto below = [&](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
    Timeline timeline(static_cast<std::size_t>(positions));
    for (Position& p : timeline) {
        for (int i = below(maxEvents + 1); i > 0; --i) {
            const int pitch = 60 + below(pitches);
            p.push_back(below(2) == 0 ? on(pitch, 1 + below(127), below(4)) : off(pitch));
        }
    }
    return timeline;
}
