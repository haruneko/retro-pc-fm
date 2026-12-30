#include "poly.h"

#include <utility>

namespace rpf {

Poly::Actions Poly::assign(HeldNotes& notes) noexcept {
    Actions actions{};
    for (std::size_t i = 0; i < voices_.size(); ++i) {
        Voice& v = voices_[i];
        if (!v.pressed || notes.contains(v.pitch)) continue;
        v.pressed = false;
        v.offSeq = nextSeq_++;
        actions[i] = Action::Release;
    }

    const int highest = notes.highestNew();
    if (highest < 0) return actions;
    for (int pitch = 0; pitch <= highest; ++pitch) {
        if (!notes.isNew(pitch)) continue;
        const std::size_t i = choose(pitch);
        Voice& v = voices_[i];
        v.pitch = pitch;
        v.pressed = true;
        v.onSeq = nextSeq_++;
        actions[i] = Action::Start;
    }
    notes.markStruck();
    return actions;
}

std::size_t Poly::choose(int pitch) const noexcept {
    for (std::size_t i = 0; i < voices_.size(); ++i) {
        if (voices_[i].pitch == pitch) return i;
    }
    // 小さいほど先に使う。押されていない声を先に、離したのが古い順。全部押されていれば、押したのが古い順。
    const auto rank = [&](std::size_t i) {
        const Voice& v = voices_[i];
        return std::make_pair(v.pressed, v.pressed ? v.onSeq : v.offSeq);
    };
    std::size_t best = 0;
    for (std::size_t i = 1; i < voices_.size(); ++i) {
        if (rank(i) < rank(best)) best = i;
    }
    return best;
}

}  // namespace rpf
