// process: 列の順、位置、上限、再生の印、テンポ、無音。中核は偽物(fake_synth)。
#include <algorithm>
#include <limits>

#include "fake_synth.h"
#include "host.h"

using namespace host;
using fake::Call;
using fake::Kind;

namespace {

using Calls = std::vector<Call>;

const ParamId kVolume = rpf::trackParam(0, TrackParam::Volume);

// 1 ブロック動かし、中核が呼ばれた列を返す。毎ブロック呼ぶ setPlaying は除く。
Calls run(Host& h, int32 n = 64, bool hasOutput = true) {
    fake::calls().clear();
    h.process(n, hasOutput);
    Calls calls = fake::calls();
    calls.erase(std::remove_if(calls.begin(), calls.end(),
                               [](const Call& c) { return c.kind == Kind::Playing; }),
                calls.end());
    return calls;
}
Calls only(Calls calls, Kind kind) {
    calls.erase(std::remove_if(calls.begin(), calls.end(),
                               [&](const Call& c) { return c.kind != kind; }),
                calls.end());
    return calls;
}

Call render(int n) { return {Kind::Render, n}; }
Call set(ParamId id, double plain) {
    return {Kind::SetParam, static_cast<int>(id), 0, rpf::normalizedToPlain(id, norm(id, plain))};
}
Call call(int track, int number) { return {Kind::Program, track, number}; }
Call on(int channel, int pitch, double velocity = 1.0) { return {Kind::NoteOn, channel, pitch, velocity}; }
Call off(int channel, int pitch) { return {Kind::NoteOff, channel, pitch}; }

}  // namespace

TEST_CASE("process: 同じ位置では、音色変更 → パラメータ → ノートの順") {
    Host h;
    h.on(10, 60);
    h.param(10, kVolume, 100);
    h.param(10, ParamId::BendRange, 7);
    h.param(10, program(1), 64);
    CHECK(run(h) == Calls{render(10), call(1, 64), set(kVolume, 100), set(ParamId::BendRange, 7),
                          on(0, 60), render(54)});
}

TEST_CASE("process: それぞれの位置で適用し、点の間は補間しない") {
    Host h;
    h.param(0, kVolume, 10);
    h.on(20, 60);
    h.param(30, kVolume, 20);
    h.param(40, program(0), 64);
    h.off(50, 60);
    CHECK(run(h) == Calls{set(kVolume, 10), render(20), on(0, 60), render(10), set(kVolume, 20),
                          render(10), call(0, 64), render(10), off(0, 60), render(14)});
    CHECK(run(h) == Calls{render(64)});
}

TEST_CASE("process: ブロックの外の位置と、逆順の位置") {
    Host h;
    h.on(-5, 60);
    h.on(40, 64);
    h.off(20, 60);    // 40 で適用
    h.on(9999, 67);   // 最後に適用
    h.param(5000, kVolume, 1);
    CHECK(run(h) == Calls{on(0, 60), render(40), on(0, 64), off(0, 60), render(24), set(kVolume, 1),
                          on(0, 67)});
}

TEST_CASE("process: ブロックの外の位置どうしも、同じ位置として音色変更が先") {
    Host h;
    h.param(-5, kVolume, 1);
    h.param(0, program(0), 64);
    CHECK(run(h) == Calls{call(0, 64), set(kVolume, 1), render(64)});
    h.param(70, kVolume, 2);
    h.param(90, program(0), 65);
    CHECK(run(h) == Calls{render(64), call(0, 65), set(kVolume, 2)});
}

TEST_CASE("process: 逆順の点、同じ ID の列が 2 本、知らない ID、中身の無い列、非数") {
    Host h;
    RawChanges raw;
    raw.hasNull = true;
    raw.queues.emplace_back(999u, Points{{0, 1.0}});
    raw.add(kVolume, {{40, norm(kVolume, 4)}, {20, norm(kVolume, 2)}});
    raw.add(kVolume, {{10, norm(kVolume, 1)}, {50, norm(kVolume, 5)}});
    raw.add(ParamId::BendRange, {{60, std::numeric_limits<double>::quiet_NaN()}});
    raw.add(ParamId::EchoTime, {});
    h.changesOverride = &raw;
    CHECK(run(h) == Calls{render(10), set(kVolume, 1), render(30), set(kVolume, 4), set(kVolume, 2),
                          render(10), set(kVolume, 5), render(10), set(ParamId::BendRange, 2),
                          render(4)});
}

TEST_CASE("process: ホストが全部のパラメータを一度に渡すと、189 個が 1 回ずつ届き、音色変更が先") {
    Host h;
    RawChanges raw;
    for (const rpf::ParamInfo& p : rpf::paramTable()) raw.add(p.id, {{0, 1.0}});
    h.changesOverride = &raw;
    const Calls calls = run(h);
    REQUIRE(calls.size() == static_cast<std::size_t>(rpf::kParamCount) + 1);
    CHECK(Calls(calls.begin(), calls.begin() + 3) == Calls{call(0, 127), call(1, 127), call(2, 127)});
    auto next = calls.begin() + 3;
    for (const rpf::ParamInfo& p : rpf::paramTable()) {
        CAPTURE(p.name);
        if (p.id == program(0) || p.id == program(1) || p.id == program(2)) continue;
        if (!p.isSaved) CHECK(*next == Call{Kind::Bend, static_cast<int>(p.id) - 200, 0, 1.0});
        else CHECK(*next == Call{Kind::SetParam, static_cast<int>(p.id), 0, p.maxPlain});
        ++next;
    }
}

TEST_CASE("process: 上限の 256 本からあふれた列も、最後の値をブロックの頭で適用する") {
    Host h;
    RawChanges raw;
    for (int i = 0; i < 256; ++i) raw.add(ParamId::PitchBendOthers, {{5, 0.5}});
    raw.add(kVolume, {{0, norm(kVolume, 1)}, {30, norm(kVolume, 2)}});
    raw.add(ParamId::BendRange, {{60, norm(ParamId::BendRange, 9)}});
    raw.add(program(2), {{0, norm(program(2), 64)}, {5, norm(program(2), 65)}});
    h.changesOverride = &raw;
    h.on(0, 60);
    const Calls calls = run(h);
    // 音色変更は、後ろの列でもあふれない。その分、ベンドの最後の 1 本があふれる
    const Calls head{call(2, 64), {Kind::Bend, 3, 0, 0.0}, set(kVolume, 2), set(ParamId::BendRange, 9),
                     on(0, 60), render(5), call(2, 65)};
    REQUIRE(calls.size() == head.size() + 255 + 1);
    CHECK(Calls(calls.begin(), calls.begin() + static_cast<std::ptrdiff_t>(head.size())) == head);
}

TEST_CASE("process: ノートのチャンネルとベロシティをそのまま渡す。ベロシティ 0 はオフ") {
    Host h;
    h.on(0, 60, 0.25f, 0);
    h.on(0, 61, 0.5f, 2);
    h.on(0, 62, 1.0f, 15);
    h.on(0, 60, 0.0f, 1);
    h.off(0, 61, 2);
    Event other{};
    other.type = Event::kPolyPressureEvent;
    h.events.addEvent(other);
    CHECK(run(h) == Calls{on(0, 60, 0.25), on(2, 61, 0.5), on(15, 62), off(1, 60), off(2, 61), render(64)});
}

TEST_CASE("process: ベンドの 4 つは setBend へ") {
    Host h;
    h.param(0, ParamId::PitchBend1, 1.0);
    h.param(0, ParamId::PitchBend2, 0.0);
    h.param(0, ParamId::PitchBend3, 0.75);
    h.param(0, ParamId::PitchBendOthers, 0.5);
    CHECK(run(h) == Calls{{Kind::Bend, 0, 0, 1.0}, {Kind::Bend, 1, 0, -1.0}, {Kind::Bend, 2, 0, 0.5},
                          {Kind::Bend, 3, 0, 0.0}, render(64)});
}

TEST_CASE("process: 音色変更は、同じ番号でも届くたびに呼ぶ") {
    Host h;
    for (int i = 0; i < 2; ++i) {
        h.param(0, program(0), 64);
        CHECK(run(h) == Calls{call(0, 64), render(64)});
    }
}

TEST_CASE("process: 書き換わった値を、同じ位置の点として返す。Program は出さない") {
    for (int track = 0; track < 3; ++track) {
        CAPTURE(track);
        Host h;
        const ParamId brightness = rpf::trackParam(track, TrackParam::Brightness);
        h.param(0, brightness, 8);
        h.param(33, program(track), 64);
        h.process(64);
        CHECK(h.output.points.size() == (track == 2 ? 50u : 46u));
        std::vector<ParamID> ids;
        for (const auto& point : h.output.points) {
            CHECK(point.offset == 33);
            CHECK(point.id / 1000 == static_cast<ParamID>(track + 1));
            CHECK(point.id % 1000 != 50);
            CHECK(point.value == norm(static_cast<ParamId>(point.id), fake::param(static_cast<ParamId>(point.id))));
            ids.push_back(point.id);
        }
        std::sort(ids.begin(), ids.end());
        CHECK(std::unique(ids.begin(), ids.end()) == ids.end());
        CHECK(std::count(ids.begin(), ids.end(), tag(brightness)) == 1);
    }
}

TEST_CASE("process: 空きの番号と、終わりより後ろの音色変更") {
    Host h;
    h.param(0, program(0), 40);
    CHECK(run(h) == Calls{call(0, 40), render(64)});
    CHECK(h.output.points.empty());
    h.param(500, program(0), 64);
    h.process(64);
    REQUIRE_FALSE(h.output.points.empty());
    CHECK(h.output.points[0].offset == 63);  // ブロックの中の位置で出す
}

TEST_CASE("process: 再生の開始で 1 回だけ、イベントより前に stopAll") {
    Host h;
    const auto isPlaying = [] { return only(fake::calls(), Kind::Playing); };
    h.play(false);
    CHECK(run(h) == Calls{render(64)});
    CHECK(isPlaying() == Calls{{Kind::Playing, 0}});
    h.play(true);
    h.param(0, program(0), 64);
    h.on(0, 60);
    CHECK(run(h) == Calls{{Kind::StopAll}, call(0, 64), on(0, 60), render(64)});
    CHECK(isPlaying() == Calls{{Kind::Playing, 1}});
    CHECK(run(h) == Calls{render(64)});
    CHECK(isPlaying() == Calls{{Kind::Playing, 1}});  // 毎ブロック伝える
    // 値を渡すだけの 0 サンプルの呼び出しは、停止ではない
    h.hasContext = false;
    CHECK(run(h, 0) == Calls{});
    CHECK(isPlaying() == Calls{});
    h.play(true);
    CHECK(run(h) == Calls{render(64)});
    // 印を渡さなければ、止まっている
    h.hasContext = false;
    CHECK(run(h) == Calls{render(64)});
    CHECK(isPlaying() == Calls{{Kind::Playing, 0}});
    h.play(true);
    CHECK(run(h) == Calls{{Kind::StopAll}, render(64)});
}

TEST_CASE("process: テンポは、有効な時だけ渡す") {
    Host h;
    h.play(false);
    h.context.tempo = 90.0;
    CHECK(run(h) == Calls{render(64)});
    h.context.state |= ProcessContext::kTempoValid;
    CHECK(run(h) == Calls{{Kind::Tempo, 0, 0, 90.0}, render(64)});
}

TEST_CASE("process: 出力が無い呼び出しと 0 サンプルでも、変更は位置の順に効く") {
    Host h;
    h.on(0, 60);
    h.param(0, kVolume, 3);
    CHECK(run(h, 0) == Calls{set(kVolume, 3), on(0, 60)});
    h.on(0, 60);
    h.off(50, 60);
    h.param(20, kVolume, 4);
    CHECK(run(h, 64, false) == Calls{on(0, 60), set(kVolume, 4), off(0, 60)});
}

TEST_CASE("process: 無音の印は、ブロック全体が 0 の時だけ立てる") {
    Host h;
    h.process(64);
    CHECK(h.silenceFlags == 1);
    fake::setSilent(false);
    const auto out = h.process(64);
    CHECK(h.silenceFlags == 0);
    CHECK(std::all_of(out.begin(), out.end(), [](float v) { return v == 0.5f; }));
    fake::toggleSilentAfter(40);  // 途中で鳴り終わる
    SUBCASE("1 区間") {}
    SUBCASE("鳴り終わった後に、もう 1 区間") { h.on(50, 60); }
    h.process(64);
    CHECK(h.silenceFlags == 0);
    h.process(64);
    CHECK(h.silenceFlags == 1);
    fake::setSilent(true);
    h.on(20, 60);  // 途中で鳴り始める
    fake::toggleSilentAfter(20);
    h.process(64);
    CHECK(h.silenceFlags == 0);
}

TEST_CASE("process: 明かりと印の値を写す") {
    Host h;
    h.process(64);
    CHECK_FALSE(h.plugin->isTrackActive(1));
    fake::setTrackActive(1, true);
    fake::setIgnoredNotes(7);
    h.process(64);
    CHECK_FALSE(h.plugin->isTrackActive(0));
    CHECK(h.plugin->isTrackActive(1));
    CHECK_FALSE(h.plugin->isTrackActive(2));
    CHECK(h.plugin->ignoredNoteCount() == 7);
    h.plugin->setActive(false);  // 止まっている間、点いたままにしない
    CHECK_FALSE(h.plugin->isTrackActive(1));
}

TEST_CASE("setActive: prepare と reset を呼び、次の再生の印は開始として扱う") {
    Host h;
    h.play(true);
    h.process(64);
    h.plugin->setActive(false);
    fake::calls().clear();
    h.activate(44100.0);
    CHECK(fake::calls() == Calls{{Kind::Prepare, 0, 0, 44100.0}, {Kind::Reset}});
    CHECK(run(h) == Calls{{Kind::StopAll}, render(64)});
}
