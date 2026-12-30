#include "plugin.h"

#include <cstddef>
#include <stdexcept>
#include <string>

#include "gui/editor.h"
#include "host_policy.h"
#include "pluginterfaces/base/ustring.h"
#include "public.sdk/source/vst/utility/stringconvert.h"
#include "state.h"

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace rpf {

namespace {

constexpr ProgramListID kToneListId = 1;

// ユニットは、ルートと Track 1〜3。
constexpr UnitID trackUnit(int track) noexcept { return kRootUnitId + 1 + track; }

UnitID unitOf(ParamId id) noexcept {
    const auto thousands = static_cast<std::uint32_t>(id) / 1000;
    return thousands == 0 ? kRootUnitId : trackUnit(static_cast<int>(thousands) - 1);
}

bool isProgram(ParamId id) noexcept {
    return static_cast<std::uint32_t>(id) % 1000 == static_cast<std::uint32_t>(TrackParam::Program);
}

// 変換と表示を中核の表に任せる。
class CoreParameter : public Parameter {
public:
    explicit CoreParameter(const ParamInfo& p) : id_(p.id) {
        info.id = static_cast<ParamID>(p.id);
        StringConvert::convert(p.name, info.title);
        // 単位は表示の文字列に含める。units にも入れると二重に出すホストがありうる。
        info.stepCount = p.stepCount;
        info.defaultNormalizedValue = valueNormalized = plainToNormalized(p.id, p.defaultPlain);
        info.unitId = unitOf(p.id);
        info.flags = ParameterInfo::kCanAutomate | (p.isList ? ParameterInfo::kIsList : 0) |
                     (isProgram(p.id) ? ParameterInfo::kIsProgramChange : 0);
    }

    void toString(ParamValue normalized, String128 string) const override {
        StringConvert::convert(plainToText(id_, toPlain(normalized)), string);
    }
    bool fromString(const TChar* string, ParamValue& normalized) const override {
        std::string text;
        try {
            text = StringConvert::convert(string);
        } catch (const std::range_error&) {
            return false;  // UTF-8 にできない文字。例外をホストへ漏らさない
        }
        double plain = 0.0;
        if (!textToPlain(id_, text, plain)) return false;
        normalized = toNormalized(plain);
        return true;
    }
    ParamValue toPlain(ParamValue normalized) const override {
        return normalizedToPlain(id_, normalized);
    }
    ParamValue toNormalized(ParamValue plain) const override { return plainToNormalized(id_, plain); }

private:
    ParamId id_;
};

}  // namespace

Plugin::Plugin() { processContextRequirements.needTempo().needTransportState(); }

FUnknown* Plugin::create(void*) { return static_cast<IAudioProcessor*>(new Plugin); }

tresult PLUGIN_API Plugin::initialize(FUnknown* context) {
    const tresult result = SingleComponentEffect::initialize(context);
    if (result != kResultOk) return result;
    addEventInput(STR16("MIDI In"), 16);
    addAudioOutput(STR16("Mono Out"), SpeakerArr::kMono);

    // 音色の一覧は 1 つで、3 つのトラックのユニットが同じ一覧を指す(DESIGN §6.2)。
    addUnit(new Unit(STR16("Root"), kRootUnitId, kNoParentUnitId, kNoProgramListId));
    for (int track = 0; track < kNumTracks; ++track) {
        String128 name{};
        StringConvert::convert("Track " + std::to_string(track + 1), name);
        addUnit(new Unit(name, trackUnit(track), kRootUnitId, kToneListId));
    }
    auto* tones = new ProgramList(STR16("Tones"), kToneListId, kRootUnitId);
    for (int number = 0; number < kNumTones; ++number) {
        String128 name{};
        StringConvert::convert(toneName(number), name);
        tones->addProgram(name);
    }
    addProgramList(tones);

    for (const ParamInfo& p : paramTable()) parameters.addParameter(new CoreParameter(p));
    return kResultOk;
}

tresult PLUGIN_API Plugin::setBusArrangements(SpeakerArrangement*, int32 numIns,
                                              SpeakerArrangement* outputs, int32 numOuts) {
    return numIns == 0 && numOuts == 1 && outputs[0] == SpeakerArr::kMono ? kResultTrue
                                                                          : kResultFalse;
}

tresult PLUGIN_API Plugin::setActive(TBool state) {
    if (state) {
        synth_.prepare(processSetup.sampleRate);
        synth_.reset();
        processor_.reset();
        const auto latency = static_cast<uint32>(Synth::latencySamples(processSetup.sampleRate));
        if (reportedLatency_ && *reportedLatency_ != latency) {
            reportedLatency_ = latency;  // 先に覚える。ホストはこの呼び出しの中で聞き直すことがある
            if (componentHandler) componentHandler->restartComponent(kLatencyChanged);
        }
    }
    clearLights();
    // 止まった後にホストが変えた値を、古い音色変更で消さないよう、ここで写しておく。
    if (!state) takeTones();
    return SingleComponentEffect::setActive(state);
}

// オーディオスレッドからも呼ばれうる。
tresult PLUGIN_API Plugin::setProcessing(TBool state) {
    if (!state) clearLights();
    return SingleComponentEffect::setProcessing(state);
}

// 止まっている間は process が来ないので、点いた明かりを残さない。
void Plugin::clearLights() noexcept {
    for (std::atomic<bool>& isActive : isTrackActive_) isActive.store(false, std::memory_order_relaxed);
}

uint32 PLUGIN_API Plugin::getLatencySamples() {
    reportedLatency_ = static_cast<uint32>(Synth::latencySamples(processSetup.sampleRate));
    return *reportedLatency_;
}

uint32 PLUGIN_API Plugin::getTailSamples() { return host_policy::kTailSamples; }

tresult PLUGIN_API Plugin::process(ProcessData& data) {
    processor_.process(data);
    for (int track = 0; track < kNumTracks; ++track) {
        isTrackActive_[static_cast<std::size_t>(track)].store(synth_.isTrackActive(track),
                                                              std::memory_order_relaxed);
    }
    ignoredNoteCount_.store(synth_.ignoredNoteCount(), std::memory_order_relaxed);
    return kResultOk;
}

bool Plugin::isTrackActive(int track) const noexcept {
    return isTrackActive_[static_cast<std::size_t>(track)].load(std::memory_order_relaxed);
}

unsigned Plugin::ignoredNoteCount() const noexcept {
    return ignoredNoteCount_.load(std::memory_order_relaxed);
}

double Plugin::plainValue(ParamId id) {
    return normalizedToPlain(id, getParamNormalized(static_cast<ParamID>(id)));
}

tresult PLUGIN_API Plugin::setParamNormalized(ParamID tag, ParamValue value) {
    const tresult result = SingleComponentEffect::setParamNormalized(tag, value);
    if (const ParamInfo* p = findParam(tag)) link_.changed(p->id, plainValue(p->id));
    return result;
}

tresult Plugin::performEdit(ParamID tag, ParamValue value) {
    // ホストは、この呼び出しの中で process へ渡すことがある。先に印を付ける。
    if (const ParamInfo* p = findParam(tag)) link_.edited(p->id, normalizedToPlain(p->id, value));
    return SingleComponentEffect::performEdit(tag, value);
}

tresult PLUGIN_API Plugin::setState(IBStream* stream) {
    PluginState state{};
    if (!readState(stream, state)) return kResultFalse;
    link_.load(state);
    beforePick_.fill(std::nullopt);
    for (std::size_t i = 0; i < state.values.size(); ++i) {
        const ParamInfo& p = paramTable()[i];
        if (!p.isSaved) continue;
        setParamNormalized(static_cast<ParamID>(p.id), plainToNormalized(p.id, state.values[i]));
    }
    return kResultOk;
}

tresult PLUGIN_API Plugin::getState(IBStream* stream) {
    syncTones();  // 画面を開いていない間に届いた音色変更も、保存に入れる
    PluginState state{};
    for (std::size_t i = 0; i < state.values.size(); ++i) {
        state.values[i] = plainValue(paramTable()[i].id);
    }
    link_.save(state);
    return writeState(stream, state) ? kResultOk : kResultFalse;
}

IPlugView* PLUGIN_API Plugin::createView(FIDString name) {
    if (!FIDStringsEqual(name, ViewType::kEditor)) return nullptr;
    syncTones();  // 画面を閉じていた間に届いた音色変更も、開いた時から見せる
    return gui::createEditor(*this);
}

tresult PLUGIN_API Plugin::getUnitByBus(MediaType type, BusDirection dir, int32 busIndex,
                                        int32 channel, UnitID& unitId) {
    const int track = host_policy::trackOfChannel(channel);
    if (type != kEvent || dir != kInput || busIndex != 0 || track < 0) return kResultFalse;
    unitId = trackUnit(track);
    return kResultTrue;
}

tresult PLUGIN_API Plugin::getMidiControllerAssignment(int32 busIndex, int16 channel,
                                                       CtrlNumber midiControllerNumber,
                                                       ParamID& id) {
    ParamId assigned{};
    if (!host_policy::midiControllerParam(busIndex, channel, midiControllerNumber, assigned)) {
        return kResultFalse;
    }
    id = static_cast<ParamID>(assigned);
    return kResultTrue;
}

}  // namespace rpf
