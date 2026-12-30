#include "process_block.h"

#include <algorithm>
#include <cstddef>

#include "host_policy.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "rpf/synth.h"
#include "tone_link.h"

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace rpf {

namespace {

// Program の ID ならそのトラック、ほかは -1。
int programTrack(ParamId id) noexcept {
    for (int track = 0; track < kNumTracks; ++track) {
        if (id == trackParam(track, TrackParam::Program)) return track;
    }
    return -1;
}

// ベンドの ID なら Synth::setBend の source、ほかは -1。
int bendSource(ParamId id) noexcept {
    const auto first = static_cast<std::uint32_t>(ParamId::PitchBend1);
    const auto number = static_cast<std::uint32_t>(id);
    return number >= first && number <= static_cast<std::uint32_t>(ParamId::PitchBendOthers)
               ? static_cast<int>(number - first)
               : -1;
}

// 1 つのパラメータの、まだ適用していない先頭の点。
struct Queue {
    IParamValueQueue* source = nullptr;
    ParamId id{};
    bool isProgram = false;
    int32 next = 0;
    int32 count = 0;
    int32 offset = 0;
    ParamValue value = 0.0;

    // 次の読める点へ進む。無ければ false。
    bool advance() noexcept {
        while (next < count) {
            if (source->getPoint(next++, offset, value) == kResultTrue) return true;
        }
        return false;
    }
};

class ParamPoints {
public:
    ParamPoints(IParameterChanges* changes, ToneLink& link) noexcept
        : link_(link), changes_(changes), total_(changes ? changes->getParameterCount() : 0) {
        // 音色変更を先に集める。同じ位置ではほかより先に適用するので、あふれさせない。
        collect(true);
        for (std::size_t i = 0; i < size_; ++i) {
            double number = 0.0;
            if (lastAtHead(queues_[i], number)) link_.arriveAtHead(programTrack(queues_[i].id), static_cast<int>(number));
        }
        collect(false);
    }

    // 最も早く適用する点を持つ列。過去の位置は now、終わり以降の位置は end とみなす。
    // 同じ位置なら、Program が先で、その中は先に渡された列(集めた順)。
    Queue* earliest(int32 now, int32 end) noexcept {
        const auto position = [&](const Queue& q) { return std::clamp(q.offset, now, end); };
        Queue* best = nullptr;
        for (std::size_t i = 0; i < size_; ++i) {
            Queue& q = queues_[i];
            if (!best || position(q) < position(*best)) best = &q;
        }
        return best;
    }

    void pop(Queue* q) noexcept {
        if (q->advance()) return;
        std::move(q + 1, queues_.data() + size_, q);  // 列の順を保つ
        --size_;
    }

    // 上限からあふれた列の、最後の値を渡す。
    template <class Apply>
    void forEachOverflow(Apply&& apply) noexcept {
        if (!hasOverflow_) return;
        hasOverflow_ = false;
        for (int32 i = overflowFrom_; i < total_; ++i) {
            Queue q;
            if (!open(i, q) || q.isProgram) continue;
            for (int32 last = q.count - 1; last >= 0; --last) {
                if (q.source->getPoint(last, q.offset, q.value) != kResultTrue) continue;
                apply(q.id, q.value);
                break;
            }
        }
    }

private:
    bool open(int32 index, Queue& q) const noexcept {
        IParamValueQueue* source = changes_->getParameterData(index);
        if (!source) return false;
        const ParamInfo* info = findParam(source->getParameterId());
        if (!info) return false;
        q = Queue{};
        q.source = source;
        q.id = info->id;
        q.isProgram = programTrack(info->id) >= 0;
        q.count = source->getPointCount();
        return !isSuperseded(q);
    }

    // 頼みごとより前の編集の残りか。途中の値だけが効かないよう、列の最後の点で見る。
    bool isSuperseded(const Queue& q) const noexcept {
        double plain = 0.0;
        return lastAtHead(q, plain) && link_.isSuperseded(q.id, plain);
    }

    // 列の最後の点が、ブロックの頭にあるか。あれば、その値も渡す。
    static bool lastAtHead(const Queue& q, double& plain) noexcept {
        int32 offset = 0;
        ParamValue value = 0.0;
        if (q.count <= 0 || q.source->getPoint(q.count - 1, offset, value) != kResultTrue || offset > 0) return false;
        plain = normalizedToPlain(q.id, value);
        return true;
    }

    void collect(bool isProgram) noexcept {
        for (int32 i = 0; i < total_; ++i) {
            Queue q;
            if (!open(i, q) || q.isProgram != isProgram) continue;
            if (size_ == queues_.size()) {
                overflowFrom_ = i;
                hasOverflow_ = true;
                return;
            }
            if (q.advance()) queues_[size_++] = q;
        }
    }

    ToneLink& link_;
    IParameterChanges* changes_;
    int32 total_;
    std::array<Queue, host_policy::kMaxQueues> queues_;
    std::size_t size_ = 0;
    int32 overflowFrom_ = 0;
    bool hasOverflow_ = false;
};

class NoteEvents {
public:
    explicit NoteEvents(IEventList* events) noexcept
        : source_(events), count_(events ? events->getEventCount() : 0) {
        pop();
    }

    const Event* head() const noexcept { return hasHead_ ? &event_ : nullptr; }

    void pop() noexcept {
        hasHead_ = false;
        while (!hasHead_ && next_ < count_) {
            hasHead_ = source_->getEvent(next_++, event_) == kResultTrue &&
                       (event_.type == Event::kNoteOnEvent || event_.type == Event::kNoteOffEvent);
        }
    }

private:
    IEventList* source_;
    int32 count_;
    int32 next_ = 0;
    Event event_{};
    bool hasHead_ = false;
};

void applyNote(Synth& synth, const Event& e) noexcept {
    if (e.type == Event::kNoteOffEvent) synth.noteOff(e.noteOff.channel, e.noteOff.pitch);
    else if (e.noteOn.velocity <= 0.0f) synth.noteOff(e.noteOn.channel, e.noteOn.pitch);
    else synth.noteOn(e.noteOn.channel, e.noteOn.pitch, e.noteOn.velocity);
}

float* monoOutput(const ProcessData& data) noexcept {
    if (data.numSamples <= 0 || data.numOutputs < 1 || !data.outputs) return nullptr;
    const AudioBusBuffers& bus = data.outputs[0];
    return bus.numChannels >= 1 && bus.channelBuffers32 ? bus.channelBuffers32[0] : nullptr;
}

}  // namespace

void BlockProcessor::reset() noexcept {
    isPlaying_ = false;
    lastProgram_.fill(-1);
}

void BlockProcessor::followTransport(const ProcessData& data) noexcept {
    const ProcessContext* context = data.processContext;
    if (context && (context->state & ProcessContext::kTempoValid)) synth_.setTempo(context->tempo);
    // 0 サンプルの呼び出しは、値を渡すだけのもの。再生の印が無くても、止まったことにしない。
    if (data.numSamples <= 0) return;
    const bool isPlaying = host_policy::isPlaying(context);
    if (isPlaying && !isPlaying_) synth_.stopAll();
    isPlaying_ = isPlaying;
    synth_.setPlaying(isPlaying);
}

void BlockProcessor::sendTone(int track, int32 offset, IParameterChanges& output) noexcept {
    // Program は出さない。出力を入力へ返すホストだと、音色変更が毎ブロック繰り返される。
    for (int i = 0; i < toneParamCount(track); ++i) {
        const ParamId id = toneParam(track, i);
        int32 index = 0;
        IParamValueQueue* queue = output.addParameterData(static_cast<ParamID>(id), index);
        if (queue) queue->addPoint(offset, plainToNormalized(id, synth_.param(id)), index);
    }
}

void BlockProcessor::returnTones(const ProcessData& data) noexcept {
    const int32 last = std::max<int32>(data.numSamples - 1, 0);
    for (int track = 0; track < kNumTracks; ++track) {
        const Returning& r = returning_[static_cast<std::size_t>(track)];
        if (r.isPublished) link_.publish(track, synth_);
        if (r.offset >= 0 && data.outputParameterChanges) {
            sendTone(track, std::min(r.offset, last), *data.outputParameterChanges);
        }
    }
}

void BlockProcessor::applyPoint(ParamId id, double normalized, int32 offset) noexcept {
    const double plain = normalizedToPlain(id, normalized);
    if (const int source = bendSource(id); source >= 0) {
        synth_.setBend(source, pitchBendToBipolar(plain));
    } else if (const int track = programTrack(id); track >= 0) {
        const int number = static_cast<int>(plain);
        int& previous = lastProgram_[static_cast<std::size_t>(track)];
        if (host_policy::shouldLoadProgram(previous, number)) {
            synth_.programChange(track, number);
            // 空きの番号なら中核は何も変えない。その時も操作側へ渡して、番号を今の番号へ戻す。
            Returning& r = returning_[static_cast<std::size_t>(track)];
            r.isPublished = true;
            if (static_cast<int>(synth_.param(id)) == number) r.offset = offset;
        }
        previous = number;
        link_.arrived(id, plain);
    } else {
        synth_.setParam(id, plain);
        link_.follow(id, plain);
    }
}

void BlockProcessor::process(ProcessData& data) noexcept {
    const int32 end = std::max<int32>(data.numSamples, 0);

    followTransport(data);
    const unsigned requested = link_.receive(synth_);
    for (std::size_t track = 0; track < returning_.size(); ++track) {
        const bool isRequested = (requested & (1u << track)) != 0;
        returning_[track] = {isRequested, isRequested ? 0 : -1};
    }

    float* const out = monoOutput(data);
    int32 now = 0;
    bool isAllSilent = true;
    const auto renderTo = [&](int32 offset) {
        const int32 to = std::min(offset, end);
        if (to <= now) return;
        if (out) {
            // 書いた後に調べると、途中で鳴り終わったブロックまで無音と報告してしまう。
            isAllSilent = synth_.isSilent() && isAllSilent;
            synth_.render(out + now, to - now);
        }
        now = to;
    };

    ParamPoints points(data.inputParameterChanges, link_);
    NoteEvents notes(data.inputEvents);
    for (;;) {
        Queue* const q = points.earliest(now, end);
        const Event* const e = notes.head();
        // どちらも終わり以降なら同じ位置として扱い、パラメータを先にする。
        const auto position = [&](int32 offset) { return std::clamp(offset, now, end); };
        // あふれた列は、ブロックの頭の値として、頭の音色変更のすぐ後に適用する。
        if (!(q && q->isProgram && position(q->offset) == 0)) {
            points.forEachOverflow([&](ParamId id, double value) { applyPoint(id, value, 0); });
        }
        if (!q && !e) break;
        if (q && (!e || position(q->offset) <= position(e->sampleOffset))) {
            renderTo(q->offset);
            applyPoint(q->id, q->value, now);
            points.pop(q);
        } else {
            renderTo(e->sampleOffset);
            applyNote(synth_, *e);
            notes.pop();
        }
    }
    renderTo(end);
    returnTones(data);
    link_.finish();

    if (out) data.outputs[0].silenceFlags = isAllSilent ? 1 : 0;
}

}  // namespace rpf
