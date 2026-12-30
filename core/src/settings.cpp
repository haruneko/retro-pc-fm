#include "settings.h"

#include <algorithm>
#include <cmath>

#include "stepper.h"

namespace rpf {

namespace {

constexpr std::uint32_t kFirstOpParam = 200;
constexpr std::uint32_t kOpStride = 20;
constexpr std::uint32_t kFirstSlotDetune = 900;

bool sameKnobs(const ToneKnobs& a, const ToneKnobs& b) noexcept {
    return a.brightness == b.brightness && a.attack == b.attack && a.decay == b.decay && a.release == b.release;
}

// number は ID の下 3 桁。
void setTrack(TrackSettings& t, std::uint32_t number, double plain) noexcept {
    const bool isOn = plain >= 0.5;
    const int value = static_cast<int>(std::lround(plain));
    Tone& tone = t.source.tone;

    if (number >= kFirstSlotDetune) {
        tone.slotDetune[number - kFirstSlotDetune] = static_cast<std::int16_t>(value);
        return;
    }
    if (number >= kFirstOpParam) {
        const int op = static_cast<int>((number - kFirstOpParam) / kOpStride);
        const OpParam p = static_cast<OpParam>((number - kFirstOpParam) % kOpStride);
        // DT は -3〜+3 を 0〜6 で持つ
        tone.v[toneIndex(op, p)] = static_cast<std::uint8_t>(p == OpParam::Dt ? value + 3 : value);
        return;
    }
    switch (static_cast<TrackParam>(number)) {
        case TrackParam::Volume: t.volume = value; break;
        case TrackParam::Brightness: t.source.knobs.brightness = value; break;
        case TrackParam::Attack: t.source.knobs.attack = value; break;
        case TrackParam::Decay: t.source.knobs.decay = value; break;
        case TrackParam::Release: t.source.knobs.release = value; break;
        case TrackParam::Vib: t.vibrato = isOn; break;
        case TrackParam::VibDelay: t.vibratoDelayMs = plain; break;
        case TrackParam::VibRate: t.vibratoRateHz = plain; break;
        case TrackParam::VibDepth: t.vibratoCents = plain; break;
        case TrackParam::DetuneSw: t.detune = isOn; break;
        case TrackParam::Detune: t.detuneSteps = value; break;
        case TrackParam::Arp: t.arp = isOn; break;
        case TrackParam::Program: break;
        case TrackParam::Echo: t.echo = isOn; break;
        case TrackParam::EchoLevel: t.echoLevel = plain; break;
        case TrackParam::Alg: tone.v[kToneAlg] = static_cast<std::uint8_t>(value); break;
        case TrackParam::Fb: tone.v[kToneFb] = static_cast<std::uint8_t>(value); break;
    }
}

}  // namespace

bool operator==(const ToneSource& a, const ToneSource& b) noexcept {
    return std::equal(a.tone.v, a.tone.v + kToneValues, b.tone.v) &&
           std::equal(a.tone.slotDetune, a.tone.slotDetune + kNumOps, b.tone.slotDetune) &&
           sameKnobs(a.knobs, b.knobs);
}

Settings::Settings() {
    for (const ParamInfo& p : paramTable()) set(p.id, p.defaultPlain);
}

void Settings::set(ParamId id, double plain) noexcept {
    const std::uint32_t raw = static_cast<std::uint32_t>(id);
    if (raw >= 1000) {
        setTrack(tracks[raw / 1000 - 1], raw % 1000, plain);
        return;
    }
    const int choice = static_cast<int>(plain);
    switch (id) {
        case ParamId::Mode: mode = static_cast<Mode>(choice); break;
        case ParamId::ArpMode: arpMode = static_cast<ArpMode>(choice); break;
        case ParamId::ArpTime: arpMs = plain; break;
        case ParamId::ArpSync: arpQuarters = arpSyncQuarters(choice); break;
        case ParamId::ArpOrder: arpOrder = static_cast<ArpOrder>(choice); break;
        case ParamId::BendRange: bendRange = plain; break;
        case ParamId::VolumeSteps: volumeSteps = static_cast<VolumeSteps>(choice); break;
        case ParamId::Velocity: velocity = plain >= 0.5; break;
        case ParamId::EchoTime: echoMs = plain; break;
        case ParamId::EchoEnd: echoEnd = static_cast<EchoEnd>(choice); break;
        case ParamId::PitchBend1:
        case ParamId::PitchBend2:
        case ParamId::PitchBend3:
        case ParamId::PitchBendOthers: break;
    }
}

double Settings::arpInterval() const noexcept {
    return arpMode == ArpMode::Sync ? intervalFromTempo(arpQuarters, bpm, sampleRate)
                                    : intervalFromMs(arpMs, sampleRate);
}

}  // namespace rpf
