// パラメータ、ユニットと音色の一覧、MIDI の割り当て、遅れと余韻の報告。
#include "host.h"
#include "host_policy.h"

using namespace host;

namespace {

std::string display(rpf::Plugin& p, ParamId id, double plain) {
    String128 text{};
    REQUIRE(p.getParamStringByValue(tag(id), norm(id, plain), text) == kResultTrue);
    return StringConvert::convert(text);
}

int assigned(rpf::Plugin& p, int32 bus, int16 channel, CtrlNumber controller) {
    ParamID id = 0;
    const tresult result = p.getMidiControllerAssignment(bus, channel, controller, id);
    if (result != kResultTrue) CHECK(id == 0);
    return result == kResultTrue ? static_cast<int>(id) : -1;
}

int unitOfChannel(rpf::Plugin& p, int32 channel, int32 bus = 0, MediaType type = kEvent,
                  BusDirection dir = kInput) {
    UnitID unit = -5;
    return p.getUnitByBus(type, dir, bus, channel, unit) == kResultTrue ? unit : -1;
}

}  // namespace

TEST_CASE("登録: パラメータは中核の表のとおり") {
    Host h;
    REQUIRE(h.plugin->getParameterCount() == rpf::kParamCount);
    int programs = 0;
    for (int32 i = 0; i < rpf::kParamCount; ++i) {
        const rpf::ParamInfo& p = rpf::paramTable()[static_cast<std::size_t>(i)];
        CAPTURE(p.name);
        ParameterInfo info{};
        REQUIRE(h.plugin->getParameterInfo(i, info) == kResultTrue);
        CHECK(info.id == tag(p.id));
        CHECK(StringConvert::convert(info.title) == p.name);
        CHECK(info.stepCount == p.stepCount);
        CHECK(info.defaultNormalizedValue == norm(p.id, p.defaultPlain));
        CHECK(info.unitId == static_cast<UnitID>(tag(p.id) / 1000));  // 0 がルート、1〜3 が Track
        const bool isProgram = info.id == 1050 || info.id == 2050 || info.id == 3050;
        programs += isProgram ? 1 : 0;
        CHECK(info.flags == (ParameterInfo::kCanAutomate | (p.isList ? ParameterInfo::kIsList : 0) |
                             (isProgram ? ParameterInfo::kIsProgramChange : 0)));
        CHECK(h.plugin->getParamNormalized(info.id) == info.defaultNormalizedValue);
        for (double n : {0.0, 0.3, 1.0}) {
            const double plain = rpf::normalizedToPlain(p.id, n);
            CHECK(h.plugin->normalizedParamToPlain(info.id, n) == plain);
            CHECK(h.plugin->plainParamToNormalized(info.id, plain) == norm(p.id, plain));
        }
    }
    CHECK(programs == 3);
}

TEST_CASE("登録: 値の表示と入力は中核の読み書き") {
    Host h;
    rpf::Plugin& p = *h.plugin;
    CHECK(display(p, ParamId::ArpTime, 20) == "20.0 ms");
    CHECK(display(p, ParamId::BendRange, 2) == "\xC2\xB1" "2 st");
    CHECK(display(p, program(1), 0) == "001 E.Piano");
    CHECK(display(p, program(1), 64) == "065 U01");

    const struct { ParamId id; std::u16string text; double plain; } readable[] = {
        {ParamId::ArpTime, u"２０ｍｓ", 20},
        {ParamId::BendRange, u"\u00B1" u"12 st", 12},
        {ParamId::BendRange, u"99", 24},
        {rpf::trackParam(2, TrackParam::Brightness), u"-5", -5},
        {rpf::opParam(0, 1, OpParam::Dt), u"-1", -1},
    };
    for (const auto& c : readable) {
        CAPTURE(tag(c.id));
        const ParamValue before = p.getParamNormalized(tag(c.id));
        std::u16string typed = c.text;
        ParamValue v = -1.0;
        CHECK(p.getParamValueByString(tag(c.id), typed.data(), v) == kResultTrue);
        CHECK(v == norm(c.id, c.plain));
        CHECK(p.getParamNormalized(tag(c.id)) == before);  // 読むだけ
    }
    std::u16string unreadable = u"abc";
    ParamValue v = 0.25;
    CHECK(p.getParamValueByString(tag(ParamId::ArpTime), unreadable.data(), v) != kResultTrue);
    CHECK(v == 0.25);
}

TEST_CASE("登録: 対になっていないサロゲートが来ても、例外を漏らさず値を変えない") {
    Host h;
    const std::u16string broken[] = {{char16_t(0xD800)},
                                     {char16_t(0xDC00), u'1'},
                                     {u'1', char16_t(0xD800)},
                                     {char16_t(0xD800), u'1'},
                                     {u'1', char16_t(0xDC00), u'2'}};
    for (const rpf::ParamInfo& info : rpf::paramTable()) {
        for (std::u16string typed : broken) {
            CAPTURE(info.name);
            ParamValue v = 0.25;
            tresult result = kResultTrue;
            CHECK_NOTHROW(result = h.plugin->getParamValueByString(tag(info.id), typed.data(), v));
            CHECK(result != kResultTrue);
            CHECK(v == 0.25);
        }
    }
}

TEST_CASE("ユニット: ルートと 3 つのトラック。3 つとも同じ音色の一覧を指す") {
    Host h;
    rpf::Plugin& p = *h.plugin;
    const FUnknownPtr<IUnitInfo> asUnitInfo(static_cast<IAudioProcessor*>(&p));
    const FUnknownPtr<IMidiMapping> asMidiMapping(static_cast<IAudioProcessor*>(&p));
    const bool hasUnitInfo = asUnitInfo, hasMidiMapping = asMidiMapping;
    CHECK(hasUnitInfo);
    CHECK(hasMidiMapping);

    REQUIRE(p.getProgramListCount() == 1);
    ProgramListInfo list{};
    REQUIRE(p.getProgramListInfo(0, list) == kResultTrue);
    CHECK(list.programCount == 128);

    REQUIRE(p.getUnitCount() == 4);
    const char* const names[] = {"Root", "Track 1", "Track 2", "Track 3"};
    for (int32 i = 0; i < 4; ++i) {
        UnitInfo unit{};
        REQUIRE(p.getUnitInfo(i, unit) == kResultTrue);
        CHECK(unit.id == i);
        CHECK(unit.parentUnitId == (i == 0 ? kNoParentUnitId : kRootUnitId));
        CHECK(StringConvert::convert(unit.name) == names[i]);
        CHECK(unit.programListId == (i == 0 ? kNoProgramListId : list.id));
    }
    for (int32 number = 0; number < 128; ++number) {
        String128 name{};
        REQUIRE(p.getProgramName(list.id, number, name) == kResultTrue);
        CHECK(StringConvert::convert(name) == rpf::toneName(number));
    }
}

TEST_CASE("getUnitByBus: チャンネル 1〜3 だけに、そのトラックを答える") {
    Host h;
    rpf::Plugin& p = *h.plugin;
    for (int32 channel = 0; channel < 3; ++channel) CHECK(unitOfChannel(p, channel) == channel + 1);
    for (int32 channel : {-1, 3, 15, 16}) CHECK(unitOfChannel(p, channel) == -1);
    CHECK(unitOfChannel(p, 0, 1) == -1);
    CHECK(unitOfChannel(p, 0, 0, kAudio) == -1);
    CHECK(unitOfChannel(p, 0, 0, kEvent, kOutput) == -1);
}

TEST_CASE("MIDI の割り当て: ベンドと音色変更") {
    Host h;
    rpf::Plugin& p = *h.plugin;
    for (int16 channel = 0; channel < 16; ++channel) {
        CAPTURE(channel);
        CHECK(assigned(p, 0, channel, kPitchBend) == (channel < 3 ? 200 + channel : 203));
        CHECK(assigned(p, 0, channel, kCtrlProgramChange) ==
              (channel < 3 ? 1050 + 1000 * channel : -1));
    }
    // サステイン、バンクセレクト、汎用 1(道 3 は入れていない)、アフタータッチには答えない
    for (CtrlNumber c : {0, 1, 16, 32, 64, 123, 128}) CHECK(assigned(p, 0, 0, c) == -1);
    CHECK(assigned(p, 1, 0, kPitchBend) == -1);
    CHECK(assigned(p, 0, -1, kPitchBend) == -1);
    CHECK(assigned(p, 0, 16, kPitchBend) == -1);
}

TEST_CASE("遅れ、余韻、ホストに求めるもの") {
    Host h;
    CHECK(h.plugin->getLatencySamples() == 36);
    CHECK(h.plugin->getTailSamples() == kInfiniteTail);
    CHECK(h.plugin->getProcessContextRequirements() ==
          (IProcessContextRequirements::kNeedTempo | IProcessContextRequirements::kNeedTransportState));
}

TEST_CASE("遅れ: 前に報告した値と変わった時だけ、ホストに知らせる") {
    Host h;
    h.plugin->getLatencySamples();
    h.plugin->setActive(false);
    h.activate(kRate);
    CHECK(h.handler.restarts == 0);
    h.plugin->setActive(false);
    h.activate(96000.0);
    CHECK(h.handler.restarts == int32{kLatencyChanged});
    CHECK(h.plugin->getLatencySamples() == 72);
    h.handler.restarts = 0;
    h.plugin->setActive(false);
    h.activate(96000.0);
    CHECK(h.handler.restarts == 0);
}

TEST_CASE("遅れ: 知らせの中でホストが動かし直しても、知らせるのは 1 回") {
    Host h;
    h.plugin->getLatencySamples();
    h.handler.onRestart = [&] {
        if (h.handler.log.size() > 3) return;  // 終わらなくなるのを防ぐ
        h.plugin->setActive(false);
        h.plugin->setActive(true);
    };
    h.plugin->setActive(false);
    h.activate(96000.0);
    CHECK(h.handler.log.size() == 1);
}
