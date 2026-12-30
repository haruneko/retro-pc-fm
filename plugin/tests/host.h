#pragma once

#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "alloc_counter.h"
#include "doctest.h"
#include "plugin.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/eventlist.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/vst/utility/stringconvert.h"

// 接続部のテストで使う、最小のホスト。
namespace host {

using namespace Steinberg;
using namespace Steinberg::Vst;
using rpf::OpParam;
using rpf::ParamId;
using rpf::TrackParam;

inline constexpr double kRate = 48000.0;

inline ParamID tag(ParamId id) { return static_cast<ParamID>(id); }
inline double norm(ParamId id, double plain) { return rpf::plainToNormalized(id, plain); }
inline ParamId program(int track) { return rpf::trackParam(track, TrackParam::Program); }

using Points = std::vector<std::pair<int32, ParamValue>>;

// SDK の ParameterChanges は点を並べ替え、同じ ID をまとめる。そうしないホストの代わり。
struct RawQueue : IParamValueQueue {
    ParamID id;
    Points points;
    RawQueue(ParamID i, Points p) : id(i), points(std::move(p)) {}
    virtual ~RawQueue() = default;
    ParamID PLUGIN_API getParameterId() override { return id; }
    int32 PLUGIN_API getPointCount() override { return static_cast<int32>(points.size()); }
    tresult PLUGIN_API getPoint(int32 i, int32& offset, ParamValue& value) override {
        if (i < 0 || i >= getPointCount()) return kResultFalse;
        offset = points[static_cast<std::size_t>(i)].first;
        value = points[static_cast<std::size_t>(i)].second;
        return kResultTrue;
    }
    tresult PLUGIN_API addPoint(int32, ParamValue, int32&) override { return kResultFalse; }
    tresult PLUGIN_API queryInterface(const TUID, void**) override { return kNoInterface; }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
};

struct RawChanges : IParameterChanges {
    std::vector<RawQueue> queues;
    bool hasNull = false;  // 最後に中身の無い列を 1 本足す
    virtual ~RawChanges() = default;
    void add(ParamId id, Points points) { queues.emplace_back(tag(id), std::move(points)); }
    int32 PLUGIN_API getParameterCount() override {
        return static_cast<int32>(queues.size()) + (hasNull ? 1 : 0);
    }
    IParamValueQueue* PLUGIN_API getParameterData(int32 i) override {
        return i < static_cast<int32>(queues.size()) ? &queues[static_cast<std::size_t>(i)] : nullptr;
    }
    IParamValueQueue* PLUGIN_API addParameterData(const ParamID&, int32&) override { return nullptr; }
    tresult PLUGIN_API queryInterface(const TUID, void**) override { return kNoInterface; }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
};

// プラグインが出した点を、確保せずに受け取る。
struct OutputChanges : IParameterChanges {
    struct Point {
        ParamID id;
        int32 offset;
        ParamValue value;
    };
    struct Queue : IParamValueQueue {
        OutputChanges* owner = nullptr;
        ParamID id = 0;
        virtual ~Queue() = default;
        ParamID PLUGIN_API getParameterId() override { return id; }
        int32 PLUGIN_API getPointCount() override { return 0; }
        tresult PLUGIN_API getPoint(int32, int32&, ParamValue&) override { return kResultFalse; }
        tresult PLUGIN_API addPoint(int32 offset, ParamValue value, int32&) override {
            owner->points.push_back({id, offset, value});
            return kResultTrue;
        }
        tresult PLUGIN_API queryInterface(const TUID, void**) override { return kNoInterface; }
        uint32 PLUGIN_API addRef() override { return 1; }
        uint32 PLUGIN_API release() override { return 1; }
    };
    std::vector<Point> points;
    Queue queue;
    OutputChanges() {
        points.reserve(4096);
        queue.owner = this;
    }
    virtual ~OutputChanges() = default;
    int32 PLUGIN_API getParameterCount() override { return 0; }
    IParamValueQueue* PLUGIN_API getParameterData(int32) override { return nullptr; }
    IParamValueQueue* PLUGIN_API addParameterData(const ParamID& id, int32&) override {
        queue.id = id;
        return &queue;
    }
    tresult PLUGIN_API queryInterface(const TUID, void**) override { return kNoInterface; }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
};

// プラグインからの編集と知らせを、文字の列で覚える。
struct Handler : IComponentHandler, IComponentHandler2 {
    std::vector<std::string> log;
    std::vector<std::pair<ParamID, ParamValue>> edits;
    int32 restarts = 0;  // restartComponent の印を重ねたもの
    int dirties = 0;     // 「保存していない変更がある」と知らされた回数
    std::function<void()> onRestart;
    virtual ~Handler() = default;
    tresult PLUGIN_API beginEdit(ParamID id) override { return add("begin " + std::to_string(id)); }
    tresult PLUGIN_API performEdit(ParamID id, ParamValue value) override {
        edits.emplace_back(id, value);
        return add("perform " + std::to_string(id));
    }
    tresult PLUGIN_API endEdit(ParamID id) override { return add("end " + std::to_string(id)); }
    tresult PLUGIN_API restartComponent(int32 flags) override {
        restarts |= flags;
        add("restart " + std::to_string(flags));
        if (onRestart) onRestart();
        return kResultOk;
    }
    tresult PLUGIN_API setDirty(TBool state) override {
        if (state) ++dirties;
        return kResultOk;
    }
    tresult PLUGIN_API requestOpenEditor(FIDString) override { return kResultOk; }
    tresult PLUGIN_API startGroupEdit() override { return add("group"); }
    tresult PLUGIN_API finishGroupEdit() override { return add("ungroup"); }
    tresult PLUGIN_API queryInterface(const TUID iid, void** obj) override {
        QUERY_INTERFACE(iid, obj, FUnknown::iid, IComponentHandler)
        QUERY_INTERFACE(iid, obj, IComponentHandler::iid, IComponentHandler)
        QUERY_INTERFACE(iid, obj, IComponentHandler2::iid, IComponentHandler2)
        *obj = nullptr;
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }

private:
    tresult add(std::string line) {
        log.push_back(std::move(line));
        return kResultOk;
    }
};

inline Event noteEvent(int32 offset, bool isOn, int16 channel, int16 pitch, float velocity) {
    Event e{};
    e.sampleOffset = offset;
    if (isOn) {
        e.type = Event::kNoteOnEvent;
        e.noteOn.channel = channel;
        e.noteOn.pitch = pitch;
        e.noteOn.velocity = velocity;
        e.noteOn.noteId = -1;
    } else {
        e.type = Event::kNoteOffEvent;
        e.noteOff.channel = channel;
        e.noteOff.pitch = pitch;
        e.noteOff.velocity = velocity;
        e.noteOff.noteId = -1;
    }
    return e;
}

// 1 ブロックずつ呼ぶ。process の中の確保は 0 回であることも確かめる。
struct Host {
    Handler handler;
    IPtr<rpf::Plugin> plugin = owned(new rpf::Plugin);
    EventList events{256};
    ParameterChanges changes{256};
    OutputChanges output;
    ProcessContext context{};
    bool hasContext = false;
    IParameterChanges* changesOverride = nullptr;
    uint64 silenceFlags = 0;

    explicit Host(double rate = kRate) {
        REQUIRE(plugin->initialize(nullptr) == kResultOk);
        plugin->setComponentHandler(&handler);
        activate(rate);
    }
    ~Host() {
        plugin->setActive(false);
        plugin->setComponentHandler(nullptr);
        plugin->terminate();
    }

    void activate(double rate) {
        ProcessSetup setup{kRealtime, kSample32, 4096, rate};
        REQUIRE(plugin->setupProcessing(setup) == kResultOk);
        REQUIRE(plugin->setActive(true) == kResultOk);
    }
    void on(int32 offset, int16 pitch, float velocity = 1.0f, int16 channel = 0) {
        Event e = noteEvent(offset, true, channel, pitch, velocity);
        events.addEvent(e);
    }
    void off(int32 offset, int16 pitch, int16 channel = 0) {
        Event e = noteEvent(offset, false, channel, pitch, 0.0f);
        events.addEvent(e);
    }
    void param(int32 offset, ParamId id, double plain) {
        int32 index = 0;
        changes.addParameterData(tag(id), index)->addPoint(offset, norm(id, plain), index);
    }
    void play(bool isPlaying) {
        hasContext = true;
        context.state = isPlaying ? ProcessContext::kPlaying : 0;
    }

    std::vector<float> process(int32 n, bool hasOutput = true) {
        std::vector<float> out(static_cast<std::size_t>(n), 99.0f);
        float* channels[] = {out.data()};
        AudioBusBuffers bus;
        bus.numChannels = 1;
        bus.silenceFlags = 0;
        bus.channelBuffers32 = channels;
        ProcessData data;
        data.numSamples = n;
        data.numOutputs = hasOutput ? 1 : 0;
        data.outputs = hasOutput ? &bus : nullptr;
        data.inputEvents = &events;
        data.inputParameterChanges = changesOverride ? changesOverride : &changes;
        data.outputParameterChanges = &output;
        data.processContext = hasContext ? &context : nullptr;
        output.points.clear();
        const long before = allocationCount();
        const tresult result = plugin->process(data);
        CHECK(allocationCount() == before);
        CHECK(result == kResultOk);
        silenceFlags = bus.silenceFlags;
        events.clear();
        changes.clearQueue();
        return out;
    }

    // 操作側が持つ値。
    double plain(ParamId id) {
        return rpf::normalizedToPlain(id, plugin->getParamNormalized(tag(id)));
    }
    void set(ParamId id, double value) { plugin->setParamNormalized(tag(id), norm(id, value)); }
    // 自分の画面での編集。process には、ホストが後で届ける。
    void edit(ParamId id, double value) {
        set(id, value);
        plugin->performEdit(tag(id), norm(id, value));
    }
    // ホストを通したつまみの操作。操作側と process の両方に届く。
    void turn(ParamId id, double value) {
        set(id, value);
        param(0, id, value);
    }
};

// 状態のバイト列。ホストの CPU に関係なくリトルエンディアンで組む。
struct Bytes {
    std::vector<char> data;
    Bytes& text(const char* s) {
        data.insert(data.end(), s, s + std::strlen(s));
        return *this;
    }
    Bytes& bits(std::uint64_t v, int size) {
        for (int i = 0; i < size; ++i) data.push_back(static_cast<char>((v >> (8 * i)) & 0xff));
        return *this;
    }
    Bytes& i16(int v) { return bits(static_cast<std::uint16_t>(v), 2); }
    Bytes& i32(int v) { return bits(static_cast<std::uint32_t>(v), 4); }
    Bytes& item(std::uint32_t id, double v) {
        std::uint64_t u = 0;
        std::memcpy(&u, &v, sizeof u);
        return bits(id, 4).bits(u, 8);
    }
    static Bytes header(int version, int count) { return Bytes().text("RPFS").i32(version).i32(count); }
};

inline tresult load(rpf::Plugin& plugin, std::vector<char> bytes) {
    MemoryStream stream(bytes.data(), static_cast<TSize>(bytes.size()));
    return plugin.setState(&stream);
}
inline tresult load(rpf::Plugin& plugin, const Bytes& b) { return load(plugin, b.data); }

inline std::vector<char> save(rpf::Plugin& plugin) {
    MemoryStream stream;
    REQUIRE(plugin.getState(&stream) == kResultOk);
    return {stream.getData(), stream.getData() + stream.getSize()};
}

}  // namespace host
