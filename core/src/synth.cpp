#include "rpf/synth.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

#include "chip.h"
#include "chip_time.h"
#include "driver.h"
#include "register_port.h"
#include "resampler.h"

namespace rpf {

namespace {

// チップの出力 0 がこれだけ続いたら無音とみなす(約 148 ms。DESIGN §7)。
constexpr int kSilentClocks = 8192;
static_assert(kSilentClocks >= Resampler::kMemory);

constexpr int kNumUserTones = kNumTones - kFirstUserTone;

std::size_t indexOf(const ParamInfo* p) noexcept { return static_cast<std::size_t>(p - paramTable().data()); }

constexpr bool isTrack(int track) noexcept { return track >= 0 && track < kNumTracks; }

}  // namespace

// Driver が書く先でもある。最初に書かれた時に、止めていたチップを動かし始める。
struct Synth::Impl final : RegisterPort {
    // 設定と、最後に届いた値。reset では消さない。
    std::array<double, kParamCount> values{};  // paramTable() の並び
    std::array<Tone, kNumUserTones> userTones;

    Driver driver;
    Chip chip;
    ChipTime time;
    Resampler resampler;

    // 止まっている間、チップは作りたての状態のまま進めない。だから、次の音はいつも同じ波形になる。
    bool isResting = true;           // 時間の端数は、動き始める時に 0 にする
    int zeroClocks = kSilentClocks;  // 出力 0 が続いている回数(kSilentClocks で止める)。鍵を押すと数え直す
    bool wasHeard = false;           // 最後に鍵を押した後に、0 でない出力があったか

    Impl() {
        for (std::size_t i = 0; i < values.size(); ++i) values[i] = paramTable()[i].defaultPlain;
        userTones.fill(kInitialTone);
    }

    void set(const ParamInfo& p, double plain) noexcept {
        const double v = clampPlain(p.id, plain);
        values[indexOf(&p)] = v;
        driver.setParam(p.id, v);
    }
    void set(ParamId id, double plain) noexcept { set(*findParam(id), plain); }

    void programChange(int track, int number) noexcept;
    void write(std::uint8_t address, std::uint8_t data) noexcept override;
    void rest() noexcept;
    void stopAll() noexcept;
    void reset() noexcept;
    int clockChip() noexcept;
    double nextSample() noexcept;
    bool isSilent() const noexcept {
        return isResting && zeroClocks >= Resampler::kMemory && !driver.hasWork();
    }
};

void Synth::Impl::programChange(int track, int number) noexcept {
    const bool isUser = number >= kFirstUserTone && number < kNumTones;
    const Tone* tone = isUser ? &userTones[static_cast<std::size_t>(number - kFirstUserTone)] : presetTone(number);
    if (!tone) return;  // 空きの番号は、番号も変えない(DESIGN §4.5)

    driver.keepTone(track);
    set(trackParam(track, TrackParam::Alg), tone->v[kToneAlg]);
    set(trackParam(track, TrackParam::Fb), tone->v[kToneFb]);
    for (int op = 0; op < kNumOps; ++op) {
        for (int i = 0; i < kNumOpParams; ++i) {
            const OpParam p = static_cast<OpParam>(i);
            const int value = tone->v[toneIndex(op, p)];
            set(opParam(track, op, p), p == OpParam::Dt ? value - 3 : value);
        }
        if (track == 2) set(slotDetuneParam(op), tone->slotDetune[op]);
    }
    for (TrackParam p : {TrackParam::Brightness, TrackParam::Attack, TrackParam::Decay, TrackParam::Release}) {
        set(trackParam(track, p), 0.0);
    }
    set(trackParam(track, TrackParam::Program), number);
}

void Synth::Impl::write(std::uint8_t address, std::uint8_t data) noexcept {
    if (isResting) {
        isResting = false;
        // stopAll の前の音がまだ出ていれば、端数を捨てる分だけ先へ送る。遅らせると、残りが長くなる。
        if (time.lead() > 0.0) resampler.push(0.0);
        time.reset();
    }
    if (address == 0x28 && data >= 0xF0) {
        zeroClocks = 0;
        wasHeard = false;
    }
    chip.write(address, data);
}

void Synth::Impl::rest() noexcept {
    driver.endVoices();
    chip.restoreFresh();
    isResting = true;
}

void Synth::Impl::stopAll() noexcept {
    driver.clearNotes();
    rest();
}

void Synth::Impl::reset() noexcept {
    stopAll();
    resampler.reset();
    zeroClocks = kSilentClocks;
}

int Synth::Impl::clockChip() noexcept {
    const int value = isResting ? 0 : chip.clock();
    if (value != 0) {
        zeroClocks = 0;
        wasHeard = true;
    } else if (zeroClocks < kSilentClocks) {
        ++zeroClocks;
    }
    return value;
}

// DESIGN §4.4 の順番。
double Synth::Impl::nextSample() noexcept {
    driver.beginSample(*this);
    for (int n = time.advance(); n > 0; --n) {
        resampler.push(clockChip() / Chip::kFullScale);
        driver.chipClocked(*this);
    }
    const double out = resampler.next(time.lead());
    if (!isResting && zeroClocks >= kSilentClocks && driver.mayEnd(wasHeard)) rest();
    return out;
}

int Synth::latencySamples(double sampleRate) { return Resampler::latencySamples(sampleRate); }

Synth::Synth() : impl_(std::make_unique<Impl>()) {}
Synth::~Synth() = default;

void Synth::prepare(double sampleRate) {
    impl_->driver.prepare(sampleRate);
    impl_->time.prepare(sampleRate);
    impl_->resampler.prepare(sampleRate);
    impl_->reset();
}

void Synth::reset() { impl_->reset(); }
void Synth::stopAll() { impl_->stopAll(); }

void Synth::setParam(ParamId id, double plain) {
    if (const ParamInfo* p = findParam(id)) impl_->set(*p, plain);
}

double Synth::param(ParamId id) const {
    const ParamInfo* p = findParam(id);
    return p ? impl_->values[indexOf(p)] : 0.0;
}

void Synth::programChange(int track, int number) {
    if (isTrack(track)) impl_->programChange(track, number);
}

void Synth::setUserTone(int index, const Tone& tone) {
    // 範囲には、呼んだ時に丸める(Impl::set)。
    if (index >= 0 && index < kNumUserTones) impl_->userTones[static_cast<std::size_t>(index)] = tone;
}

void Synth::stopEchoes() { impl_->driver.stopEchoes(); }
void Synth::setPlaying(bool playing) { impl_->driver.setPlaying(playing); }
void Synth::setTempo(double bpm) { impl_->driver.setTempo(bpm); }
void Synth::noteOn(int channel, int pitch, double velocity) { impl_->driver.noteOn(channel, pitch, velocity); }
void Synth::noteOff(int channel, int pitch) { impl_->driver.noteOff(channel, pitch); }
void Synth::setBend(int source, double value) { impl_->driver.setBend(source, value); }

void Synth::render(float* out, int numSamples) {
    for (int i = 0; i < numSamples; ++i) {
        if (impl_->isSilent()) {
            std::fill(out + i, out + numSamples, 0.0f);
            return;
        }
        out[i] = static_cast<float>(impl_->nextSample());
    }
}

bool Synth::isSilent() const { return impl_->isSilent(); }
bool Synth::isTrackActive(int track) const { return isTrack(track) && impl_->driver.isActive(track); }
unsigned Synth::ignoredNoteCount() const { return impl_->driver.ignoredNoteCount(); }

}  // namespace rpf
