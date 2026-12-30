#pragma once

#include <cmath>
#include <cstdint>

#include "rpf/params.h"

namespace rpf {

// 1 区間の長さ(サンプル、小数あり、最小 1)。DESIGN §3.12。
double intervalFromMs(double ms, double sampleRate) noexcept;
double intervalFromTempo(double quarterRatio, double bpm, double sampleRate) noexcept;

// 高速切り替えの時計と、今の音(DESIGN §3.12)。
// 1 サンプルごとに「due() なら advance() → サンプルを作る → tick()」と呼ぶ。
// 長さを計算するのは start() と advance() の時だけでよい。
//
// Notes は音の集まり。bool contains(int pitch) と std::uint64_t seq(int pitch) を持つ型なら何でもよい
// (受け口 HeldNotes と、離す直前の写し NoteGroup)。途中で別の集まりに替えてもよい。
class Stepper {
public:
    static constexpr int kNumPitches = 128;

    // 並びの先頭から始め、時計を 0 に戻す。集合は空でないこと。
    template <class Notes>
    void start(const Notes& notes, ArpOrder order, double interval) noexcept {
        k_ = 0;
        next_ = interval;
        select(notes, order, true);
    }

    bool due() const noexcept { return static_cast<double>(k_) + kRounding >= next_; }
    // 次の音へ進み、interval をこれから始まる区間の長さにする。集合が空なら音は変えない。
    template <class Notes>
    void advance(const Notes& notes, ArpOrder order, double interval) noexcept {
        // 端数を捨てないよう、k ではなく前の時刻に足す。
        // 整数ぶんを両方から引くのは、値を小さく保って丸め誤差を溜めないため。
        const double whole = std::floor(next_);
        k_ -= static_cast<std::int64_t>(whole);
        next_ = next_ - whole + interval;
        select(notes, order, false);
    }
    void tick() noexcept { ++k_; }

    int pitch() const noexcept { return pitch_; }

private:
    // 44.1 × 10 のようにちょうどサンプル上に来る区切りが、足し算の丸めで 1 サンプル遅れるのを防ぐ。
    static constexpr double kRounding = 1e-6;

    template <class Notes>
    void select(const Notes& notes, ArpOrder order, bool fromHead) noexcept {
        const auto key = [&](int p) {
            return order == ArpOrder::LowFirst ? static_cast<std::uint64_t>(p) : notes.seq(p);
        };
        const std::uint64_t current =
            order == ArpOrder::LowFirst ? static_cast<std::uint64_t>(pitch_) : seq_;

        int head = -1;
        int following = -1;
        for (int p = 0; p < kNumPitches; ++p) {
            if (!notes.contains(p)) continue;
            if (head < 0 || key(p) < key(head)) head = p;
            if (key(p) > current && (following < 0 || key(p) < key(following))) following = p;
        }

        const int chosen = (fromHead || following < 0) ? head : following;
        if (chosen < 0) return;
        pitch_ = chosen;
        seq_ = notes.seq(chosen);
    }

    std::int64_t k_ = 0;
    double next_ = 0.0;
    // 今の音の鍵。集合から消えても、続きの位置を決めるために覚えておく。
    int pitch_ = 0;
    std::uint64_t seq_ = 0;
};

}  // namespace rpf
