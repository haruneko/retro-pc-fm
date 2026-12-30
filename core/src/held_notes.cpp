#include "held_notes.h"

#include <algorithm>

namespace rpf {

namespace {

constexpr bool valid(int pitch) noexcept { return pitch >= 0 && pitch < HeldNotes::kNumPitches; }
constexpr std::size_t index(int pitch) noexcept { return static_cast<std::size_t>(pitch); }

// count から取れるだけ取り、残りを返す。
std::uint32_t takeFrom(std::uint32_t& count, std::uint32_t wanted) noexcept {
    const std::uint32_t taken = std::min(count, wanted);
    count -= taken;
    return wanted - taken;
}

}  // namespace

bool NoteGroup::contains(int pitch) const noexcept { return valid(pitch) && pitches_[index(pitch)]; }

std::uint64_t NoteGroup::seq(int pitch) const noexcept {
    return valid(pitch) ? seqs_[index(pitch)] : 0;
}

void HeldNotes::noteOn(int pitch, int velocity, int source) noexcept {
    if (!valid(pitch)) return;
    Pitch& p = pitches_[index(pitch)];
    p.pendingVelocity = p.pendingOn == 0 ? velocity : std::max(p.pendingVelocity, velocity);
    p.pendingSource = p.pendingOn == 0 ? source : std::min(p.pendingSource, source);
    ++p.pendingOn;
    pending_ = true;
}

void HeldNotes::noteOff(int pitch) noexcept {
    if (!valid(pitch)) return;
    ++pitches_[index(pitch)].pendingOff;
    pending_ = true;
}

bool HeldNotes::resolve() noexcept {
    new_.reset();
    if (!pending_) return false;
    pending_ = false;
    before_ = held_;

    // 低い順に見るので、同じ位置の押した番号は音程の順になる。
    for (std::size_t i = 0; i < pitches_.size(); ++i) {
        Pitch& p = pitches_[i];
        // オフは古い方から当てる。余りは同じ位置のオンと打ち消し、それでも余れば捨てる。
        const std::uint32_t surplus = takeFrom(p.fresh, takeFrom(p.old, p.pendingOff));
        if (p.pendingOn > surplus) {
            p.lastSeq = nextSeq_++;
            if (p.old == 0 && p.fresh == 0) p.seq = p.lastSeq;
            p.fresh += p.pendingOn - surplus;
            p.velocity = p.pendingVelocity;
            p.source = p.pendingSource;
            new_[i] = true;
        }
        p.pendingOn = 0;
        p.pendingOff = 0;
        held_[i] = p.old > 0 || p.fresh > 0;
        carried_[i] = p.old > 0;
    }
    return true;
}

void HeldNotes::markStruck() noexcept {
    for (Pitch& p : pitches_) {
        p.old += p.fresh;
        p.fresh = 0;
    }
    carried_ = held_;
}

void HeldNotes::orderByLastPress() noexcept {
    for (std::size_t i = 0; i < pitches_.size(); ++i) {
        if (held_[i]) pitches_[i].seq = pitches_[i].lastSeq;
    }
}

void HeldNotes::clear() noexcept {
    pitches_.fill(Pitch{});
    held_.reset();
    carried_.reset();
    new_.reset();
    before_.reset();
    pending_ = false;
}

bool HeldNotes::contains(int pitch) const noexcept { return valid(pitch) && held_[index(pitch)]; }

std::uint64_t HeldNotes::seq(int pitch) const noexcept {
    return valid(pitch) ? pitches_[index(pitch)].seq : 0;
}

int HeldNotes::velocity(int pitch) const noexcept {
    return valid(pitch) ? pitches_[index(pitch)].velocity : 0;
}

int HeldNotes::source(int pitch) const noexcept {
    return valid(pitch) ? pitches_[index(pitch)].source : 0;
}

bool HeldNotes::isNew(int pitch) const noexcept { return valid(pitch) && new_[index(pitch)]; }

int HeldNotes::highestNew() const noexcept {
    if (new_.none()) return -1;
    int pitch = kNumPitches - 1;
    while (!new_[index(pitch)]) --pitch;
    return pitch;
}

int HeldNotes::maxVelocity() const noexcept {
    int loudest = 0;
    for (std::size_t i = 0; i < pitches_.size(); ++i) {
        if (held_[i]) loudest = std::max(loudest, pitches_[i].velocity);
    }
    return loudest;
}

NoteGroup HeldNotes::groupBeforeResolve() const noexcept {
    // 離されただけの音程の番号は書き換わらないので、今の番号がそのまま使える。
    NoteGroup group;
    group.pitches_ = before_;
    for (std::size_t i = 0; i < pitches_.size(); ++i) {
        if (before_[i]) group.seqs_[i] = pitches_[i].seq;
    }
    return group;
}

}  // namespace rpf
