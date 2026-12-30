#pragma once

// Synth を、接続部と同じ呼び方で鳴らして比べるための道具。

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <vector>

#include "doctest.h"
#include "rpf/synth.h"

using Signal = std::vector<float>;

struct Event {
    int at;
    std::function<void(rpf::Synth&)> apply;
};
using Events = std::vector<Event>;

inline Event down(int at, int ch, int pitch, int velocity = 127) {
    return {at, [=](rpf::Synth& s) { s.noteOn(ch, pitch, velocity / 127.0); }};
}
inline Event up(int at, int ch, int pitch) {
    return {at, [=](rpf::Synth& s) { s.noteOff(ch, pitch); }};
}
inline Event set(int at, rpf::ParamId id, double v) {
    return {at, [=](rpf::Synth& s) { s.setParam(id, v); }};
}
inline Event set(int at, int track, rpf::TrackParam p, double v) { return set(at, rpf::trackParam(track, p), v); }
inline Event bend(int at, int source, double v) {
    return {at, [=](rpf::Synth& s) { s.setBend(source, v); }};
}
inline Event playing(int at, bool v) {
    return {at, [=](rpf::Synth& s) { s.setPlaying(v); }};
}
inline Event program(int at, int track, int number) {
    return {at, [=](rpf::Synth& s) { s.programChange(track, number); }};
}
inline Event userTone(int at, int index, const rpf::Tone& tone) {
    return {at, [=](rpf::Synth& s) { s.setUserTone(index, tone); }};
}
inline Event stopAll(int at) {
    return {at, [](rpf::Synth& s) { s.stopAll(); }};
}

inline const Events kPoly = {set(0, rpf::ParamId::Mode, 1)};

// 位置の順に並べる。同じ位置では a が先。
inline Events operator+(const Events& a, const Events& b) {
    Events out;
    for (const Events* events : {&a, &b}) {
        for (const Event& e : *events) {
            const auto after = [](const Event& x, const Event& y) { return x.at < y.at; };
            out.insert(std::upper_bound(out.begin(), out.end(), e, after), e);
        }
    }
    return out;
}
inline Events later(Events events, int by) {
    for (Event& e : events) e.at += by;
    return events;
}

// 接続部と同じ手順: ホストのブロックごとに、変更の手前まで render してから適用する。
inline Signal play(rpf::Synth& synth, const Events& events, int total, int block = 512) {
    Signal out(static_cast<std::size_t>(total), 9.0f);
    std::size_t next = 0;
    for (int start = 0; start < total; start += block) {
        const int end = std::min(start + block, total);
        int pos = start;
        for (; next < events.size() && events[next].at < end; ++next) {
            synth.render(out.data() + pos, events[next].at - pos);
            pos = events[next].at;
            events[next].apply(synth);
        }
        synth.render(out.data() + pos, end - pos);
    }
    return out;
}
inline Signal play(const Events& events, int total, int block = 512, double rate = 48000.0) {
    rpf::Synth synth;
    synth.prepare(rate);
    synth.reset();
    return play(synth, events, total, block);
}

inline Signal part(const Signal& x, int from, int to) { return Signal(x.begin() + from, x.begin() + to); }
inline double peakOf(const Signal& x) {
    double peak = 0.0;
    for (float v : x) peak = std::max(peak, std::fabs(static_cast<double>(v)));
    return peak;
}
inline bool allZero(const Signal& x) { return peakOf(x) == 0.0; }

// 無音になるまでのサンプル数。limit までにならなければ limit。
inline int samplesUntilSilent(rpf::Synth& synth, int limit) {
    float x = 0.0f;
    int n = 0;
    for (; !synth.isSilent() && n < limit; ++n) synth.render(&x, 1);
    return n;
}

// 音色の 42 個を 1 つずつ書く。音色変更と違い、鳴っている音も変わる。Slot Detune は Track 3 だけ。
inline Events write(int at, int track, const rpf::Tone& tone) {
    Events e = {set(at, track, rpf::TrackParam::Alg, tone.v[rpf::kToneAlg]),
                set(at, track, rpf::TrackParam::Fb, tone.v[rpf::kToneFb])};
    for (int op = 0; op < rpf::kNumOps; ++op) {
        for (int i = 0; i < rpf::kNumOpParams; ++i) {
            const auto p = static_cast<rpf::OpParam>(i);
            const int v = tone.v[rpf::toneIndex(op, p)];
            e.push_back(set(at, rpf::opParam(track, op, p), p == rpf::OpParam::Dt ? v - 3 : v));
        }
        if (track == 2) e.push_back(set(at, rpf::slotDetuneParam(op), tone.slotDetune[op]));
    }
    return e;
}

// オペレーターが 4 つともキャリアの音。1 つだけが聞こえる正弦波。
inline rpf::Tone sineTone(int ar = 31, int sr = 0, int rr = 7, int tl = 0) {
    rpf::Tone t{};
    t.v[rpf::kToneAlg] = 7;
    for (int op = 0; op < rpf::kNumOps; ++op) {
        const auto put = [&](rpf::OpParam p, int v) { t.v[rpf::toneIndex(op, p)] = static_cast<std::uint8_t>(v); };
        put(rpf::OpParam::Ar, ar);
        put(rpf::OpParam::Sr, sr);
        put(rpf::OpParam::Rr, rr);
        put(rpf::OpParam::Tl, op == 0 ? tl : 127);
        put(rpf::OpParam::Ml, 1);
        put(rpf::OpParam::Dt, 3);
    }
    return t;
}
