#pragma once

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>

namespace rpf {

// ある時点の音の集まりの写し。離した後も和音を回し続けるために持つ(DESIGN §3.14 の 7)。
class NoteGroup {
public:
    static constexpr int kNumPitches = 128;

    bool contains(int pitch) const noexcept;
    std::uint64_t seq(int pitch) const noexcept;  // 押した番号。無い音程では 0

private:
    friend class HeldNotes;
    std::bitset<kNumPitches> pitches_;
    std::array<std::uint64_t, kNumPitches> seqs_{};
};

// 受け口: 押さえている音と、同じ位置に届いたノートの解き方(DESIGN §3.2)。範囲外の音程は無視する。
// noteOn / noteOff は数を足すだけで、次のサンプルを作る直前の resolve() でまとめて解く。
// 届いた順は結果に関係しない。
class HeldNotes {
public:
    static constexpr int kNumPitches = NoteGroup::kNumPitches;

    void noteOn(int pitch, int velocity, int source) noexcept;
    void noteOff(int pitch) noexcept;
    bool hasPending() const noexcept { return pending_; }
    // 未処理のノートを解く。無かった位置でも呼んでよい(偽を返し、isNew() が全部偽になる)。
    bool resolve() noexcept;
    // 鳴らし直しをした時に呼ぶ。今ある音を「前から押されている音」にする。
    void markStruck() noexcept;
    // 押さえている音の seq() を、一番新しく押した時の番号にする。前の和音が全部離れ、新しい和音として
    // 鳴らし直す所で、並びの先頭を選ぶ前に呼ぶ(DESIGN §3.2)。前の和音と重なっていた音も、押した順に並ぶ。
    void orderByLastPress() noexcept;
    // 押さえている音と未処理を消す。
    void clear() noexcept;

    bool empty() const noexcept { return held_.none(); }
    bool contains(int pitch) const noexcept;
    // 以下の 3 つは、押さえている音程でだけ意味を持つ。範囲外は 0。
    std::uint64_t seq(int pitch) const noexcept;  // 押した番号。押さえている間の重ね打ちでは動かない
    int velocity(int pitch) const noexcept;       // 一番新しく押した時の値
    int source(int pitch) const noexcept;

    // 直前の resolve() の位置で新しく押された音程(長さ 0 の音符を除く)。
    bool isNew(int pitch) const noexcept;
    int highestNew() const noexcept;  // 無ければ -1

    // 前の鳴らし直しから押さえていた音が無くなり、新しい音だけになったか(DESIGN §3.7)。空なら偽。
    bool isAllFresh() const noexcept { return carried_.none() && held_.any(); }
    // 押さえている音の中で一番大きいベロシティ。空なら 0。
    int maxVelocity() const noexcept;

    // resolve() で空になった位置で呼ぶ。空になる直前の集まり。
    NoteGroup groupBeforeResolve() const noexcept;

private:
    struct Pitch {
        std::uint64_t seq = 0;
        std::uint64_t lastSeq = 0;  // 一番新しく押した時の番号
        // 最後の鳴らし直しより、前から押されている数と、後に押された数。
        std::uint32_t old = 0;
        std::uint32_t fresh = 0;
        int velocity = 0;
        int source = 0;
        // 未処理。ベロシティは最大、source は最小を残す。
        std::uint32_t pendingOn = 0;
        std::uint32_t pendingOff = 0;
        int pendingVelocity = 0;
        int pendingSource = 0;
    };

    std::array<Pitch, kNumPitches> pitches_{};
    std::bitset<kNumPitches> held_;     // old + fresh > 0
    std::bitset<kNumPitches> carried_;  // old > 0
    std::bitset<kNumPitches> new_;
    std::bitset<kNumPitches> before_;
    std::uint64_t nextSeq_ = 1;
    bool pending_ = false;
};

}  // namespace rpf
