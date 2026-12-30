#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "held_notes.h"

namespace rpf {

// Poly の割り振り(DESIGN §3.4)。どの声がどの音程を鳴らすかの判断だけを持ち、声の実体は知らない。
class Poly {
public:
    static constexpr int kNumVoices = 3;

    enum class Action {
        None,
        Release,  // 離された(キーオフかエコー)
        Start,    // 鳴らし直す。音程は pitch()、ベロシティと source は受け口から引く
    };
    using Actions = std::array<Action, kNumVoices>;  // 声ごと

    // 受け口を resolve() で解いた後に、位置ごとに呼ぶ。離された声を空けてから、新しい音を低い順に割り振る。
    // 離した声を同じ位置で使い直した時は Start だけになる。
    Actions assign(HeldNotes& notes) noexcept;
    // どの声も使っていない状態に戻す。
    void clear() noexcept { *this = Poly{}; }

    int pitch(int voice) const noexcept { return at(voice).pitch; }  // 離した後も残る。使っていなければ -1
    bool isPressed(int voice) const noexcept { return at(voice).pressed; }

private:
    struct Voice {
        int pitch = -1;
        bool pressed = false;
        std::uint64_t onSeq = 0;   // 押した番号
        std::uint64_t offSeq = 0;  // 離した番号。使っていない声は 0
    };

    const Voice& at(int voice) const noexcept { return voices_[static_cast<std::size_t>(voice)]; }
    std::size_t choose(int pitch) const noexcept;

    std::array<Voice, kNumVoices> voices_{};
    std::uint64_t nextSeq_ = 1;
};

}  // namespace rpf
