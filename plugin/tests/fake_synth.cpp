#include "fake_synth.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "rpf/synth.h"

namespace rpf {

namespace {

struct State {
    std::vector<fake::Call> calls;
    std::array<double, kParamCount> values{};
    std::array<Tone, 64> tones;
    std::array<bool, 3> isActive{};
    bool isSilent = true;
    int untilToggle = 0;  // 0 なら入れ替えない
    unsigned ignored = 0;

    State() {
        calls.reserve(1 << 16);  // process の中の確保を数えるテストの邪魔をしない
        for (std::size_t i = 0; i < values.size(); ++i) values[i] = paramTable()[i].defaultPlain;
        tones.fill(kInitialTone);
    }
    void log(fake::Kind kind, int a = 0, int b = 0, double x = 0.0) {
        if (calls.size() < calls.capacity()) calls.push_back({kind, a, b, x});
    }
    double& at(ParamId id) {
        return values[static_cast<std::size_t>(findParam(id) - paramTable().data())];
    }
};

State* latest = nullptr;

}  // namespace

struct Synth::Impl : State {};

int Synth::latencySamples(double rate) { return static_cast<int>((3 * std::lround(rate) + 3999) / 4000); }

Synth::Synth() : impl_(std::make_unique<Impl>()) { latest = impl_.get(); }
Synth::~Synth() {
    if (latest == impl_.get()) latest = nullptr;
}

void Synth::prepare(double rate) { impl_->log(fake::Kind::Prepare, 0, 0, rate); }
void Synth::reset() { impl_->log(fake::Kind::Reset); }
void Synth::stopAll() { impl_->log(fake::Kind::StopAll); }
void Synth::setParam(ParamId id, double plain) {
    impl_->log(fake::Kind::SetParam, static_cast<int>(id), 0, plain);
    if (findParam(id)) impl_->at(id) = clampPlain(id, plain);
}
double Synth::param(ParamId id) const { return findParam(id) ? impl_->at(id) : 0.0; }
void Synth::programChange(int track, int number) {
    impl_->log(fake::Kind::Program, track, number);
    const Tone* tone = number >= kFirstUserTone
                           ? &impl_->tones[static_cast<std::size_t>(number - kFirstUserTone)]
                           : presetTone(number);
    if (!tone) return;
    impl_->at(trackParam(track, TrackParam::Program)) = number;
    impl_->at(trackParam(track, TrackParam::Alg)) = tone->v[kToneAlg];
    impl_->at(trackParam(track, TrackParam::Fb)) = tone->v[kToneFb];
    for (int op = 0; op < kNumOps; ++op) {
        for (int p = 0; p < kNumOpParams; ++p) {
            const auto which = static_cast<OpParam>(p);
            const int v = tone->v[toneIndex(op, which)];
            impl_->at(opParam(track, op, which)) = which == OpParam::Dt ? v - 3 : v;
        }
        if (track == 2) impl_->at(slotDetuneParam(op)) = tone->slotDetune[op];
    }
    for (TrackParam p : {TrackParam::Brightness, TrackParam::Attack, TrackParam::Decay, TrackParam::Release}) {
        impl_->at(trackParam(track, p)) = 0.0;
    }
}
void Synth::setUserTone(int index, const Tone& tone) {
    impl_->log(fake::Kind::UserTone, index);
    impl_->tones[static_cast<std::size_t>(index)] = tone;
}
void Synth::stopEchoes() {}
void Synth::setPlaying(bool playing) { impl_->log(fake::Kind::Playing, playing ? 1 : 0); }
void Synth::setTempo(double bpm) { impl_->log(fake::Kind::Tempo, 0, 0, bpm); }
void Synth::noteOn(int channel, int pitch, double velocity) {
    impl_->log(fake::Kind::NoteOn, channel, pitch, velocity);
}
void Synth::noteOff(int channel, int pitch) { impl_->log(fake::Kind::NoteOff, channel, pitch); }
void Synth::setBend(int source, double value) { impl_->log(fake::Kind::Bend, source, 0, value); }
void Synth::render(float* out, int n) {
    impl_->log(fake::Kind::Render, n);
    for (int i = 0; i < n; ++i) {
        out[i] = impl_->isSilent ? 0.0f : 0.5f;
        if (impl_->untilToggle > 0 && --impl_->untilToggle == 0) impl_->isSilent = !impl_->isSilent;
    }
}
bool Synth::isSilent() const { return impl_->isSilent; }
bool Synth::isTrackActive(int track) const { return impl_->isActive[static_cast<std::size_t>(track)]; }
unsigned Synth::ignoredNoteCount() const { return impl_->ignored; }

}  // namespace rpf

namespace fake {

bool operator==(const Call& l, const Call& r) {
    return l.kind == r.kind && l.a == r.a && l.b == r.b && l.x == r.x;
}
std::vector<Call>& calls() { return rpf::latest->calls; }
const rpf::Tone& userTone(int index) { return rpf::latest->tones[static_cast<std::size_t>(index)]; }
double& param(rpf::ParamId id) { return rpf::latest->at(id); }
void setSilent(bool isSilent) { rpf::latest->isSilent = isSilent; }
void toggleSilentAfter(int count) { rpf::latest->untilToggle = count; }
void setTrackActive(int track, bool isActive) {
    rpf::latest->isActive[static_cast<std::size_t>(track)] = isActive;
}
void setIgnoredNotes(unsigned count) { rpf::latest->ignored = count; }

}  // namespace fake
