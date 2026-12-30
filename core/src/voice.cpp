#include "voice.h"

#include <algorithm>
#include <limits>

#include "attenuation.h"

namespace rpf {

namespace {

// 鍵を押してから、キャリアが全部立ち上がり終わるまでのチップの回数の上限(DESIGN §2.1)。
int clocksToRise(const Tone& tone) noexcept {
    int clocks = 0;
    for (int op = 0; op < kNumOps; ++op) {
        if (!isCarrier(tone.v[kToneAlg], op)) continue;
        // SSG-EG は、立ち上がった後で大きくなる形がある。いつ終わるかは決めない。
        if (tone.v[toneIndex(op, OpParam::SsgEg)] != 0) return std::numeric_limits<int>::max();
        const int ar = tone.v[toneIndex(op, OpParam::Ar)];
        if (ar == 0) continue;  // 立ち上がらない
        // エンベロープはチップ 3 回に 1 度数え、2^(11 - AR / 2) 度ごとに平均で半分以上の回、減衰を 1/16 詰める。
        // 1023 から 0 まで 73 回。数え始めの半端を足して 160。KS で速くなる分は見ない。
        clocks = std::max(clocks, 3 * 160 << std::max(11 - ar / 2, 0));
    }
    return clocks;
}

}  // namespace

void Voice::follow(HeldNotes& notes, int track, const Settings& s) noexcept {
    const bool arp = s.track(track).arp;

    // スイッチは、同じ位置のノートより先に効く。だから受け口を解く前に見る。
    if (stepping_ && !arp) {
        stepping_ = false;
        if (pressed_ && !notes.contains(current().pitch)) release();
    } else if (!stepping_ && arp && pressed_) {
        startStepping(notes, s);
        current().pitch = stepper_.pitch();
        notes.markStruck();  // 後から足した音だけが残っていても、それを理由に鳴らし直さない
    }

    notes.resolve();
    if (arp) {
        if (notes.isAllFresh() || (!pressed_ && !notes.empty())) {
            if (notes.isAllFresh()) notes.orderByLastPress();
            startStepping(notes, s);
            strike(stepper_.pitch(), notes.maxVelocity(), track, track, s);
            notes.markStruck();
        } else if (pressed_ && notes.empty()) {
            group_ = notes.groupBeforeResolve();
            keyOff(s, true);
        }
    } else if (const int pitch = notes.highestNew(); pitch >= 0) {
        strike(pitch, notes.velocity(pitch), notes.source(pitch), track, s);
        notes.markStruck();
    } else if (pressed_ && !notes.contains(current().pitch)) {
        keyOff(s, true);
    }

    if (stepping_ && stepper_.due()) {
        if (echo_.isEchoing()) stepper_.advance(group_, s.arpOrder, s.arpInterval());
        else stepper_.advance(notes, s.arpOrder, s.arpInterval());
        current().pitch = stepper_.pitch();
    }
}

void Voice::startStepping(const HeldNotes& notes, const Settings& s) noexcept {
    stepping_ = true;
    stepper_.start(notes, s.arpOrder, s.arpInterval());
}

void Voice::strike(int pitch, int velocity, int source, int track, const Settings& s) noexcept {
    next_ = {};
    next_.pitch = pitch;
    next_.velocity = velocity;
    next_.bendSource = source;
    next_.track = track;
    next_.vibrato.keyOn(s.track(track).vibratoDelayMs, s.sampleRate);
    waiting_ = true;
    keyUpDue_ = true;
    pressed_ = true;
    // 下げた音量を戻すのは鍵を押す時。ここで戻すと、待ちを捨てた時に前の音の余韻が跳ね上がる。
    echo_.endForNextNote();
}

void Voice::keyOff(const Settings& s, bool mayEcho) noexcept {
    // 待ちの間は鍵が上がっているので、エコーにしない(DESIGN §3.14 の 6)。
    if (mayEcho && !waiting_ && s.track(note_.track).echo && echo_.tryEnter(s.echoMs, s.sampleRate)) {
        pressed_ = false;
    } else {
        release();
    }
}

void Voice::release() noexcept {
    pressed_ = false;
    waiting_ = false;
    keyUpDue_ = true;
    stepping_ = false;  // 余韻は、最後の音程のまま
    echo_.endNow();
}

void Voice::endEcho() noexcept {
    if (echo_.isEchoing()) release();
}

void Voice::stopPlaying() noexcept {
    if (echo_.endForStop(pressed_)) release();
}

void Voice::keepTone(int track, const Settings& s) noexcept {
    // 待ちの間は両方に持たせる。待ちを捨てたら、前の音の余韻が続くため。
    for (Note* note : {&note_, &next_}) {
        if (note->track != track || note->keepsTone) continue;
        note->keepsTone = true;
        note->kept = s.track(track).source;
    }
}

void Voice::advance(const Settings& s) noexcept {
    // 待ちの間も、前の音の時計は止めない(待ちを捨てたら、その音の余韻が続くため)。
    for (Note* note : {&note_, &next_}) {
        const TrackSettings& t = s.track(note->track);
        note->cents = note->vibrato.advance(t.vibratoRateHz, t.vibratoCents, s.sampleRate);
    }
    if (!s.track(note_.track).echo) endEcho();
    if (echo_.advance(s.holdsEcho())) release();
    if (stepping_) stepper_.tick();
}

void Voice::updateKey(RegisterPort& port, const Settings& s) noexcept {
    if (keyUpDue_ && keyDown_) {
        regs_.writeKey(port, false);
        keyDown_ = false;
        offFresh_ = true;
    }
    keyUpDue_ = false;
    if (waiting_ && !offFresh_) press(port, s);
}

void Voice::updateRegisters(RegisterPort& port, const Settings& s) noexcept {
    // 待ちの間に書くと、新しい音の値が前の音の余韻に掛かる(DESIGN §4.1)。
    if (waiting_ || note_.pitch < 0) return;
    writeTone(port, s);
    writePitch(port, s);
}

void Voice::chipClocked(RegisterPort& port, const Settings& s) noexcept {
    offFresh_ = false;
    if (riseLeft_ > 0) --riseLeft_;
    if (waiting_) press(port, s);
}

void Voice::press(RegisterPort& port, const Settings& s) noexcept {
    waiting_ = false;
    note_ = next_;
    echo_.restoreLevel();
    updateRegisters(port, s);
    regs_.writeKey(port, true);
    keyDown_ = true;
    riseLeft_ = riseClocks_;
}

void Voice::writeTone(RegisterPort& port, const Settings& s) noexcept {
    const TrackSettings& t = s.track(note_.track);
    const int attenuation = volumeAttenuation(t.volume) +
                            velocityAttenuation(s.velocity ? note_.velocity : 127, s.volumeSteps) +
                            (echo_.isLowered() ? echoAttenuation(t.echoLevel) : 0);
    const ToneSource& source = note_.source(t);
    if (attenuation == attenuation_ && source == toneSource_) return;
    attenuation_ = attenuation;
    toneSource_ = source;
    const Tone tone = effectiveTone(source.tone, source.knobs);
    regs_.writeTone(port, tone, attenuation);
    const int rise = clocksToRise(tone);
    // 途中で AR が変わったら、そこから数え直す。
    if (rise != riseClocks_) riseClocks_ = riseLeft_ = rise;
}

void Voice::writePitch(RegisterPort& port, const Settings& s) noexcept {
    const TrackSettings& t = s.track(note_.track);
    const double pitch = note_.pitch + s.bend(note_.bendSource) * s.bendRange +
                         (t.vibrato ? note_.cents / 100.0 : 0.0);
    if (pitch != pitch_) {
        pitch_ = pitch;
        chipPitch_ = toChipPitch(pitch);
    }
    regs_.writePitch(port, chipPitch_, t.detune ? t.detuneSteps : 0, note_.source(t).tone.slotDetune);
}

}  // namespace rpf
