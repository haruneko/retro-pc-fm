#include "driver.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "attenuation.h"
#include "chip_time.h"

namespace rpf {

namespace {

constexpr int kNumChannels = 16;

}  // namespace

void Driver::prepare(double sampleRate) noexcept {
    // チップの時間と同じ丸めにする
    settings_.sampleRate = static_cast<double>(ChipTime::hostRate(sampleRate));
}

void Driver::setParam(ParamId id, double plain) noexcept {
    const Mode before = settings_.mode;
    settings_.set(id, plain);
    if (settings_.mode == before) return;
    // 受け口の持ち方が違うので、押さえている音は引き継がない。
    clearNotes();
    for (Voice& voice : voices_) voice.release();
}

void Driver::clearNotes() noexcept {
    for (HeldNotes& notes : trackNotes_) notes.clear();
    polyNotes_.clear();
    poly_.clear();
}

void Driver::endVoices() noexcept {
    poly_.clear();
    voices_ = {Voice{0}, Voice{1}, Voice{2}};
}

void Driver::setTempo(double bpm) noexcept {
    if (std::isfinite(bpm) && bpm > 0.0) settings_.bpm = bpm;
}

void Driver::setPlaying(bool playing) noexcept {
    if (settings_.playing && !playing) {
        for (Voice& voice : voices_) voice.stopPlaying();
    }
    settings_.playing = playing;
}

void Driver::stopEchoes() noexcept {
    for (Voice& voice : voices_) voice.endEcho();
}

void Driver::keepTone(int track) noexcept {
    for (Voice& voice : voices_) voice.keepTone(track, settings_);
}

void Driver::setBend(int source, double value) noexcept {
    if (source < 0 || source >= Settings::kNumSources || !std::isfinite(value)) return;
    settings_.bends[static_cast<std::size_t>(source)] = std::clamp(value, -1.0, 1.0);
}

void Driver::noteOn(int channel, int pitch, double velocity) noexcept {
    if (channel < 0 || channel >= kNumChannels || pitch < 0 || pitch >= HeldNotes::kNumPitches) return;
    if (!(velocity >= 0.0 && velocity <= 1.0)) return;
    if (HeldNotes* notes = notesOf(channel)) {
        notes->noteOn(pitch, velocityToInt(velocity), std::min(channel, Settings::kNumSources - 1));
    } else {
        ++ignoredNotes_;
    }
}

void Driver::noteOff(int channel, int pitch) noexcept {
    if (HeldNotes* notes = notesOf(channel)) notes->noteOff(pitch);
}

bool Driver::isActive(int voice) const noexcept { return voices_[static_cast<std::size_t>(voice)].isActive(); }

bool Driver::mayEnd(bool wasHeard) const noexcept {
    return std::all_of(voices_.begin(), voices_.end(), [&](const Voice& v) { return v.mayEnd(wasHeard); });
}

bool Driver::hasWork() const noexcept {
    if (settings_.mode == Mode::Poly) return polyNotes_.hasPending();
    for (int i = 0; i < kNumTracks; ++i) {
        const HeldNotes& notes = trackNotes_[static_cast<std::size_t>(i)];
        if (notes.hasPending() || (settings_.track(i).arp && !notes.empty())) return true;
    }
    return false;
}

void Driver::beginSample(RegisterPort& port) noexcept {
    if (settings_.mode == Mode::Poly) {
        resolvePoly();
    } else {
        for (int i = 0; i < kNumTracks; ++i) {
            const std::size_t n = static_cast<std::size_t>(i);
            voices_[n].follow(trackNotes_[n], i, settings_);
        }
    }
    for (Voice& voice : voices_) voice.advance(settings_);
    for (Voice& voice : voices_) voice.updateKey(port, settings_);
    for (Voice& voice : voices_) voice.updateRegisters(port, settings_);
}

void Driver::chipClocked(RegisterPort& port) noexcept {
    for (Voice& voice : voices_) voice.chipClocked(port, settings_);
}

HeldNotes* Driver::notesOf(int channel) noexcept {
    if (channel < 0 || channel >= kNumChannels) return nullptr;
    if (settings_.mode == Mode::Poly) return &polyNotes_;
    return channel < kNumTracks ? &trackNotes_[static_cast<std::size_t>(channel)] : nullptr;
}

void Driver::resolvePoly() noexcept {
    if (!polyNotes_.resolve()) return;
    const Poly::Actions actions = poly_.assign(polyNotes_);
    // Next Note では、どの声に入っても「次の音」。残りのエコーは終わり、
    // 同じ位置で離された声も、余韻の音量が下がらないようエコーに入れない(DESIGN §3.14 の 8)。
    const bool endsEchoes = settings_.holdsEcho() &&
                            std::find(actions.begin(), actions.end(), Poly::Action::Start) != actions.end();
    for (int i = 0; i < Poly::kNumVoices; ++i) {
        const std::size_t n = static_cast<std::size_t>(i);
        const int pitch = poly_.pitch(i);
        switch (actions[n]) {
            case Poly::Action::None:
                if (endsEchoes) voices_[n].endEcho();
                break;
            case Poly::Action::Release: voices_[n].keyOff(settings_, !endsEchoes); break;
            case Poly::Action::Start:
                voices_[n].strike(pitch, polyNotes_.velocity(pitch), polyNotes_.source(pitch), 0, settings_);
                break;
        }
    }
}

}  // namespace rpf
