#include "tone_link.h"

#include <cstddef>
#include <limits>
#include <thread>

#include "rpf/synth.h"

namespace rpf {

namespace {

// 版の番号つきの入れ物の順序: 書く側は「奇数 → 中身 → 偶数」、読む側は「番号 → 中身 → 番号」。
// 中身を release で書き acquire で読むので、書きかけの中身を見た時は、2 度めの番号が必ず変わっている。
constexpr auto kRelease = std::memory_order_release;
constexpr auto kAcquire = std::memory_order_acquire;
constexpr auto kRelaxed = std::memory_order_relaxed;

// どのパラメータの範囲にも無い値。SDK の設定が /fp:fast なので、非数は使わない(比べた結果が当てにならない)。
constexpr double kNoEdit = std::numeric_limits<double>::lowest();

std::size_t at(int i) noexcept { return static_cast<std::size_t>(i); }

std::size_t tableIndex(ParamId id) noexcept {
    return static_cast<std::size_t>(findParam(id) - paramTable().data());
}

// 音色変更で書き換わるパラメータを、番号も入れて順に渡す。最後が番号。
template <class Visit>
void forEachItem(int track, Visit&& visit) noexcept {
    const int count = toneParamCount(track);
    for (int i = 0; i < count; ++i) visit(i, toneParam(track, i));
    visit(kMaxToneParams, trackParam(track, TrackParam::Program));
}
double item(const TrackTone& tone, int i) noexcept { return i == kMaxToneParams ? tone.number : tone.values[at(i)]; }
void setItem(TrackTone& tone, int i, double value) noexcept {
    if (i == kMaxToneParams) tone.number = static_cast<int>(value);
    else tone.values[at(i)] = value;
}

bool isSameTone(const Tone& a, const Tone& b) noexcept {
    for (int i = 0; i < kToneItems; ++i) {
        if (toneItem(a, i) != toneItem(b, i)) return false;
    }
    return true;
}

}  // namespace

ToneLink::ToneLink() {
    for (std::size_t i = 0; i < coreValues_.size(); ++i) {
        sentValues_[i].store(paramTable()[i].defaultPlain, kRelaxed);
        coreValues_[i].store(paramTable()[i].defaultPlain, kRelaxed);
        current_[i].store(paramTable()[i].defaultPlain, kRelaxed);
        edits_[i].store(kNoEdit, kRelaxed);
        shown_[i] = paramTable()[i].defaultPlain;
        toneTrack_[i] = -1;
    }
    for (int track = 0; track < kNumTracks; ++track) {
        forEachItem(track, [&](int, ParamId id) { toneTrack_[tableIndex(id)] = track; });
    }
    for (int n = 0; n < kNumUserTones; ++n) sendTone(n);
}

// ---- 操作側

void ToneLink::beginSend() noexcept { version_.store(version_.load(kRelaxed) + 1, kRelaxed); }
void ToneLink::endSend() noexcept { version_.store(version_.load(kRelaxed) + 1, kRelease); }

void ToneLink::sendTone(int index) noexcept {
    for (int i = 0; i < kToneItems; ++i) {
        sentTones_[at(index)][at(i)].store(toneItem(userTones_[at(index)], i), kRelease);
    }
}

void ToneLink::sendRequest(int track, Kind kind, const TrackTone& result) noexcept {
    SharedRequest& r = sentRequests_[at(track)];
    r.serial.store(++requestSerial_[at(track)], kRelease);
    r.kind.store(static_cast<int>(kind), kRelease);
    for (int i = 0; i <= kMaxToneParams; ++i) {
        r.tone[at(i)].store(item(result, i), kRelease);
        r.before[at(i)].store(item(before_[at(track)], i), kRelease);
    }
}

bool ToneLink::isWaiting(int track) const noexcept {
    return doneRequest_[at(track)].load(kAcquire) != requestSerial_[at(track)];
}

void ToneLink::request(int track, Kind kind, const TrackTone& result) noexcept {
    // 前の頼みごとがまだなら、その前の編集も列に残っている。
    const bool isLate = isWaiting(track);
    forEachItem(track, [&](int i, ParamId id) {
        const double now = current_[tableIndex(id)].load(kAcquire);
        // 動かして元の値へ戻した編集も、列に残っている。
        const bool isEdited = now != shown_[tableIndex(id)] || edits_[tableIndex(id)].load(kAcquire) != kNoEdit;
        if (!isLate || isEdited) setItem(before_[at(track)], i, now);
    });
    // 選んだ番号は、届くまで編集として扱う。前に選んだ番号の印も、この後の編集が書き換えるまで残す。
    const std::size_t program = tableIndex(trackParam(track, TrackParam::Program));
    const double number = shown_[program];
    const double picked = edits_[program].load(kAcquire);
    markShown(track, result);
    dropEdits(track);
    if (kind == Kind::Pick) {
        shown_[program] = number;
        edits_[program].store(picked, kRelease);
    }
    sendRequest(track, kind, result);
}

void ToneLink::markShown(int track, const TrackTone& tone) noexcept {
    forEachItem(track, [&](int i, ParamId id) { shown_[tableIndex(id)] = item(tone, i); });
}

void ToneLink::dropEdits(int track) noexcept {
    forEachItem(track, [&](int, ParamId id) { edits_[tableIndex(id)].store(kNoEdit, kRelease); });
}

void ToneLink::load(const PluginState& state) {
    const std::lock_guard lock(mutex_);
    userTones_ = state.tones;
    isStored_ = state.isStored;
    beginSend();
    sentLoad_.store(++loadSerial_, kRelease);
    for (std::size_t i = 0; i < state.values.size(); ++i) sentValues_[i].store(state.values[i], kRelease);
    for (int n = 0; n < kNumUserTones; ++n) sendTone(n);
    for (int track = 0; track < kNumTracks; ++track) {
        TrackTone& loaded = before_[at(track)];
        forEachItem(track, [&](int i, ParamId id) { setItem(loaded, i, state.values[tableIndex(id)]); });
        markShown(track, loaded);
        dropEdits(track);
        sendRequest(track, Kind::None, loaded);
    }
    endSend();
}

void ToneLink::call(int track, const TrackTone& result) {
    const std::lock_guard lock(mutex_);
    beginSend();
    request(track, Kind::Call, result);
    endSend();
}

void ToneLink::store(int index, const Tone& tone, int track, const TrackTone& result) {
    const std::lock_guard lock(mutex_);
    userTones_[at(index)] = tone;
    isStored_[at(index)] = true;
    beginSend();
    sendTone(index);
    request(track, Kind::Call, result);
    endSend();
}

void ToneLink::restore(int track, const TrackTone& result) {
    const std::lock_guard lock(mutex_);
    beginSend();
    request(track, Kind::Restore, result);
    endSend();
}

void ToneLink::pick(int track, const TrackTone& result) {
    const std::lock_guard lock(mutex_);
    beginSend();
    request(track, Kind::Pick, result);
    endSend();
}

void ToneLink::changed(ParamId id, double plain) noexcept { current_[tableIndex(id)].store(plain, kRelease); }

void ToneLink::edited(ParamId id, double plain) noexcept {
    const std::lock_guard lock(mutex_);
    const std::size_t n = tableIndex(id);
    std::atomic<double>& edit = edits_[n];
    // 頼んだ音色が中核にまだ入っていなければ、中核の値は古い。画面に出した音色の値と比べる。
    const bool isLate = toneTrack_[n] >= 0 && isWaiting(toneTrack_[n]);
    const double before = isLate ? shown_[n] : coreValues_[n].load(kAcquire);
    // 値の変わらない編集は、ホストが捨てて届かないことがある。
    if (edit.load(kAcquire) == kNoEdit && plain == before) return;
    edit.store(plain, kRelease);
}

UserTones ToneLink::userTones() const {
    const std::lock_guard lock(mutex_);
    return userTones_;
}

StoredMarks ToneLink::storedMarks() const {
    const std::lock_guard lock(mutex_);
    return isStored_;
}

void ToneLink::save(PluginState& state) const {
    const std::lock_guard lock(mutex_);
    state.tones = userTones_;
    state.isStored = isStored_;
}

bool ToneLink::takeWritten(int track, TrackTone& tone) {
    const std::lock_guard lock(mutex_);
    const Written& w = written_[at(track)];
    // 書く側は 1 度に 50 個ほどしか書かないので、読み直しはすぐ終わる。
    for (;;) {
        const std::uint32_t version = w.version.load(kAcquire);
        if (version == seen_[at(track)]) return false;
        if (version % 2 != 0) {
            std::this_thread::yield();
            continue;
        }
        const std::uint32_t serial = w.serial.load(kAcquire);
        TrackTone core;
        TrackTone read;
        forEachItem(track, [&](int i, ParamId id) {
            const std::size_t n = tableIndex(id);
            // 編集を中核の値より先に読む。届いて消えていれば、中核の値はそれより新しい。
            const double edit = edits_[n].load(kAcquire);
            const double value = coreValues_[n].load(kAcquire);
            const double now = current_[n].load(kAcquire);
            // 編集の後にホストが別の値を知らせていれば、もう編集の値ではない。
            const bool isOnTheWay = now == edit;
            setItem(core, i, value);
            setItem(read, i, isOnTheWay ? now : value);
        });
        if (w.version.load(kRelaxed) != version) continue;
        seen_[at(track)] = version;
        // 後から出した頼みごとか読み込みより前の値。写すと、新しい値を古い値で上書きする。
        if (serial != requestSerial_[at(track)]) return false;
        markShown(track, core);
        tone = read;
        return true;
    }
}

// ---- オーディオスレッド

bool ToneLink::copyIncoming() noexcept {
    const std::uint32_t version = version_.load(kAcquire);
    if (version == receivedVersion_ || version % 2 != 0) return false;
    incomingLoad_ = sentLoad_.load(kAcquire);
    for (std::size_t i = 0; i < incomingValues_.size(); ++i) {
        incomingValues_[i] = sentValues_[i].load(kAcquire);
    }
    for (std::size_t n = 0; n < incomingTones_.size(); ++n) {
        for (int i = 0; i < kToneItems; ++i) {
            setToneItem(incomingTones_[n], i, sentTones_[n][at(i)].load(kAcquire));
        }
    }
    for (std::size_t track = 0; track < incomingRequests_.size(); ++track) {
        const SharedRequest& from = sentRequests_[track];
        Request& to = incomingRequests_[track];
        to.serial = from.serial.load(kAcquire);
        to.kind = static_cast<Kind>(from.kind.load(kAcquire));
        for (int i = 0; i <= kMaxToneParams; ++i) {
            setItem(to.tone, i, from.tone[at(i)].load(kAcquire));
            setItem(to.before, i, from.before[at(i)].load(kAcquire));
        }
    }
    if (version_.load(kRelaxed) != version) return false;
    receivedVersion_ = version;
    return true;
}

unsigned ToneLink::receive(Synth& synth) noexcept {
    superseding_ = 0;
    if (!copyIncoming()) return 0;
    for (int n = 0; n < kNumUserTones; ++n) {
        if (isSameTone(coreTones_[at(n)], incomingTones_[at(n)])) continue;
        coreTones_[at(n)] = incomingTones_[at(n)];
        synth.setUserTone(n, coreTones_[at(n)]);
    }
    if (incomingLoad_ != receivedLoad_) {
        receivedLoad_ = incomingLoad_;
        for (std::size_t i = 0; i < incomingValues_.size(); ++i) {
            const ParamInfo& p = paramTable()[i];
            if (!p.isSaved) continue;
            synth.setParam(p.id, incomingValues_[i]);
            coreValues_[i].store(synth.param(p.id), kRelease);
        }
    }
    for (int track = 0; track < kNumTracks; ++track) {
        const Request& r = incomingRequests_[at(track)];
        if (r.serial == receivedRequest_[at(track)]) continue;
        receivedRequest_[at(track)] = r.serial;
        isPickWaiting_[at(track)] = r.kind == Kind::Pick;
        if (r.kind == Kind::None || r.kind == Kind::Pick) continue;
        if (r.kind == Kind::Call) {
            synth.programChange(track, r.tone.number);
        } else {
            // 鳴っている音を前の音色のままにする印(持ち越し)は、音色変更だけが付ける。
            // いつでも呼べる 1 番を呼んで印を付けてから、覚えた値を全部書く。
            synth.programChange(track, 0);
            synth.setParam(trackParam(track, TrackParam::Program), r.tone.number);
            for (int i = 0; i < toneParamCount(track); ++i) {
                synth.setParam(toneParam(track, i), r.tone.values[at(i)]);
            }
        }
        superseding_ |= 1u << track;
    }
    return superseding_;
}

bool ToneLink::isSuperseded(ParamId id, double plain) const noexcept {
    if (superseding_ == 0 || plain == current_[tableIndex(id)].load(kAcquire)) return false;
    bool isBefore = false;
    for (int track = 0; track < kNumTracks; ++track) {
        if (!(superseding_ & (1u << track))) continue;
        const TrackTone& before = incomingRequests_[at(track)].before;
        forEachItem(track, [&](int i, ParamId each) { isBefore = isBefore || (each == id && item(before, i) == plain); });
    }
    return isBefore;
}

void ToneLink::arriveAtHead(int track, int number) noexcept {
    if (isPickWaiting_[at(track)] && number == incomingRequests_[at(track)].tone.number) superseding_ |= 1u << track;
}

void ToneLink::publish(int track, const Synth& synth) noexcept {
    Written& w = written_[at(track)];
    const std::uint32_t version = w.version.load(kRelaxed);
    w.version.store(version + 1, kRelaxed);
    w.serial.store(receivedRequest_[at(track)], kRelease);
    forEachItem(track, [&](int, ParamId id) { coreValues_[tableIndex(id)].store(synth.param(id), kRelease); });
    w.version.store(version + 2, kRelease);
}

void ToneLink::finish() noexcept {
    for (int track = 0; track < kNumTracks; ++track) {
        if (!isPickWaiting_[at(track)]) doneRequest_[at(track)].store(receivedRequest_[at(track)], kRelease);
    }
}

void ToneLink::arrived(ParamId id, double plain) noexcept {
    if (const int track = toneTrack_[tableIndex(id)];
        track >= 0 && id == trackParam(track, TrackParam::Program) &&
        static_cast<int>(plain) == incomingRequests_[at(track)].tone.number) {
        isPickWaiting_[at(track)] = false;
    }
    std::atomic<double>& edit = edits_[tableIndex(id)];
    double value = edit.load(kAcquire);
    // 比べた後に画面がまた編集していたら、消さない。
    if (value == plain) edit.compare_exchange_strong(value, kNoEdit);
}

void ToneLink::follow(ParamId id, double plain) noexcept {
    coreValues_[tableIndex(id)].store(plain, kRelease);
    arrived(id, plain);
}

}  // namespace rpf
