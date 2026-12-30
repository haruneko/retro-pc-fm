#include <algorithm>
#include <string>
#include <vector>

#include "doctest.h"
#include "ids.h"
#include "plugin.h"
#include "public.sdk/source/vst/hosting/module.h"

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

struct Host {
    IPtr<rpf::Plugin> plugin = owned(new rpf::Plugin);

    Host() {
        REQUIRE(plugin->initialize(nullptr) == kResultOk);
        ProcessSetup setup{kRealtime, kSample32, 4096, 48000.0};
        REQUIRE(plugin->setupProcessing(setup) == kResultOk);
        REQUIRE(plugin->setActive(true) == kResultOk);
    }
    ~Host() {
        plugin->setActive(false);
        plugin->terminate();
    }
};

}  // namespace

TEST_CASE("プラグイン ID は変えない") {
    CHECK(rpf::kPluginUid == FUID(0x6929C33C, 0x17E04A55, 0xBF4EB678, 0x80679B31));
}

TEST_CASE("バンドル: 読み込むと、名前、分類、ID が設計どおり") {
    std::string error;
    const auto module = VST3::Hosting::Module::create(RPF_BUNDLE, error);
    const bool isLoaded = module != nullptr;
    REQUIRE_MESSAGE(isLoaded, error);
    const auto classes = module->getFactory().classInfos();
    REQUIRE(classes.size() == 1);
    CHECK(classes[0].name() == "Retro-PC-FM");
    CHECK(classes[0].vendor() == "Hal@shurabaP");
    CHECK(classes[0].subCategoriesString() == "Instrument|Synth");
    CHECK(FUID::fromTUID(classes[0].ID().data()) == rpf::kPluginUid);
}

TEST_CASE("バス: モノラル 1 本だけ、イベント入力は 16 チャンネル") {
    Host host;
    CHECK(host.plugin->getBusCount(kAudio, kInput) == 0);
    CHECK(host.plugin->getBusCount(kAudio, kOutput) == 1);
    BusInfo info{};
    REQUIRE(host.plugin->getBusInfo(kEvent, kInput, 0, info) == kResultOk);
    CHECK(info.channelCount == 16);
    SpeakerArrangement mono = SpeakerArr::kMono;
    SpeakerArrangement stereo = SpeakerArr::kStereo;
    CHECK(host.plugin->setBusArrangements(nullptr, 0, &mono, 1) == kResultTrue);
    CHECK(host.plugin->setBusArrangements(nullptr, 0, &stereo, 1) == kResultFalse);
}

TEST_CASE("process: 何も届かなければ無音を書き、無音の印を立てる") {
    Host host;
    std::vector<float> out(256, 99.0f);
    float* channels[] = {out.data()};
    AudioBusBuffers bus;
    bus.numChannels = 1;
    bus.silenceFlags = 0;
    bus.channelBuffers32 = channels;
    ProcessData data;
    data.numSamples = static_cast<int32>(out.size());
    data.numOutputs = 1;
    data.outputs = &bus;
    CHECK(host.plugin->process(data) == kResultOk);
    CHECK(std::all_of(out.begin(), out.end(), [](float v) { return v == 0.0f; }));
    CHECK(bus.silenceFlags == 1);
}
