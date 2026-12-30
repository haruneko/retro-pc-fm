// 本物の中核とつないだ音。接続部を通した音を、中核を直接呼んだ音や、開き直した先の音と比べる。
#include <algorithm>
#include <cstddef>
#include <functional>

#include "host.h"

using namespace host;

namespace {

using Signal = std::vector<float>;

// 同じ出来事の、ホストからの渡し方と、中核の呼び方。
struct Step {
    int32 at;
    std::function<void(Host&, int32 offset)> send;
    std::function<void(rpf::Synth&)> call;
};
using Score = std::vector<Step>;

Step note(int32 at, bool isOn, int16 channel, int16 pitch, float velocity = 1.0f) {
    return {at,
            [=](Host& h, int32 offset) {
                if (isOn) h.on(offset, pitch, velocity, channel);
                else h.off(offset, pitch, channel);
            },
            [=](rpf::Synth& s) {
                if (isOn) s.noteOn(channel, pitch, velocity);
                else s.noteOff(channel, pitch);
            }};
}
Step knob(int32 at, ParamId id, double plain) {
    return {at, [=](Host& h, int32 offset) { h.param(offset, id, plain); },
            [=](rpf::Synth& s) { s.setParam(id, rpf::normalizedToPlain(id, norm(id, plain))); }};
}
Step bend(int32 at, ParamId id, int source, double normalized) {
    return {at, [=](Host& h, int32 offset) { h.param(offset, id, normalized); },
            [=](rpf::Synth& s) { s.setBend(source, normalized * 2.0 - 1.0); }};
}
Step tone(int32 at, int track, int number) {
    return {at, [=](Host& h, int32 offset) { h.param(offset, program(track), number); },
            [=](rpf::Synth& s) { s.programChange(track, number); }};
}

// 位置の順で、同じ位置の中は音色変更 → パラメータ → ノートの順に書いてある。
Score everything() {
    return {
        knob(0, rpf::trackParam(0, TrackParam::Vib), 1),
        knob(0, rpf::trackParam(0, TrackParam::VibDelay), 20),
        knob(0, rpf::trackParam(1, TrackParam::Echo), 1),
        knob(0, rpf::trackParam(2, TrackParam::Arp), 1),
        knob(0, rpf::trackParam(2, TrackParam::Alg), 2),
        note(0, true, 0, 60),
        note(100, true, 1, 48, 0.5f),
        note(1001, true, 2, 72),
        note(1001, true, 2, 76),
        bend(1500, ParamId::PitchBend1, 0, 0.9),
        knob(2047, rpf::trackParam(0, TrackParam::Brightness), 9),
        note(3000, false, 1, 48),
        note(4095, true, 3, 60),
        tone(4096, 2, 64),
        knob(4096, rpf::opParam(2, 0, OpParam::Tl), 40),
        note(4096, false, 2, 72),
        note(4096, false, 2, 76),
        note(4096, true, 2, 67),
        tone(6000, 0, 0),
        note(6500, false, 0, 60),
        note(6500, true, 0, 64),
        note(9001, false, 0, 64),
        note(9001, false, 2, 67),
    };
}

constexpr int32 kLength = 12288;

// 同じ位置では、ホストの列には逆の順で入れる。順は接続部が決める。
Signal playThroughHost(Score score, int32 block) {
    std::reverse(score.begin(), score.end());
    std::stable_sort(score.begin(), score.end(), [](const Step& a, const Step& b) { return a.at < b.at; });
    Host h;
    h.play(true);
    h.context.state |= ProcessContext::kTempoValid;
    h.context.tempo = 150.0;
    Signal out;
    for (int32 start = 0; start < kLength; start += block) {
        const int32 size = std::min(block, kLength - start);
        for (const Step& step : score) {
            if (step.at >= start && step.at < start + size) step.send(h, step.at - start);
        }
        const Signal part = h.process(size);
        out.insert(out.end(), part.begin(), part.end());
    }
    return out;
}

Signal playCore(const Score& score) {
    rpf::Synth synth;
    synth.prepare(kRate);
    synth.setTempo(150.0);
    synth.setPlaying(true);
    Signal out(static_cast<std::size_t>(kLength));
    int32 now = 0;
    for (const Step& step : score) {
        synth.render(out.data() + now, step.at - now);
        now = step.at;
        step.call(synth);
    }
    synth.render(out.data() + now, kLength - now);
    return out;
}

// 初めに違う位置。同じなら -1。(列をそのまま比べると、落ちた時に全部の値が出る)
std::ptrdiff_t firstDifference(const Signal& a, const Signal& b) {
    REQUIRE(a.size() == b.size());
    const auto at = std::mismatch(a.begin(), a.end(), b.begin()).first;
    return at == a.end() ? -1 : at - a.begin();
}

bool isZero(const Signal& x) {
    return std::all_of(x.begin(), x.end(), [](float v) { return v == 0.0f; });
}

// 3 トラックで 1 音ずつ鳴らし、離した後まで。
Signal playChord(Host& h) {
    for (int16 channel = 0; channel < 3; ++channel) {
        h.on(channel * 700, static_cast<int16>(55 + 4 * channel), 0.8f, channel);
    }
    Signal out = h.process(4096);
    for (int16 channel = 0; channel < 3; ++channel) {
        h.off(channel * 300, static_cast<int16>(55 + 4 * channel), channel);
    }
    const Signal rest = h.process(4096);
    out.insert(out.end(), rest.begin(), rest.end());
    return out;
}

}  // namespace

TEST_CASE("音: 接続部を通しても、中核を直接呼んだ音とビット単位で同じ。ブロックの長さによらない") {
    const Signal expected = playCore(everything());
    REQUIRE_FALSE(isZero(expected));
    for (int32 block : {1, 7, 64, 480, 4096}) {
        CAPTURE(block);
        CHECK(firstDifference(playThroughHost(everything(), block), expected) == -1);
    }
}

TEST_CASE("音: 全部のつまみを変えて保存し、開き直した先で同じ音が鳴る") {
    Host h;
    int step = 0;
    for (const rpf::ParamInfo& p : rpf::paramTable()) {
        if (p.isSaved) h.turn(p.id, rpf::normalizedToPlain(p.id, 0.3 + (++step % 4) * 0.2));
    }
    h.turn(ParamId::Mode, 0);
    for (int track = 0; track < 3; ++track) {
        h.turn(program(track), track == 0 ? 0 : 40);  // 40 番は空き。読み込まれるのは Track 1 だけ
        h.turn(rpf::trackParam(track, TrackParam::Volume), 127);
        for (int op = 0; op < 4; ++op) {
            h.turn(rpf::opParam(track, op, OpParam::Ar), 28);
            h.turn(rpf::opParam(track, op, OpParam::Tl), 10 + 3 * op + track);
        }
    }
    h.process(64);
    h.plugin->storeTone(1, 12);  // 登録も挟む
    h.process(64);
    const std::vector<char> saved = save(*h.plugin);
    const Signal expected = playChord(h);
    REQUIRE_FALSE(isZero(expected));

    Host reopened;
    CHECK(firstDifference(playChord(reopened), expected) != -1);
    reopened.activate(kRate);
    REQUIRE(load(*reopened.plugin, saved) == kResultOk);
    CHECK(firstDifference(playChord(reopened), expected) == -1);

    // 読み込んだ後に、持っている値を全部送ってくるホスト。音色変更が先なので、保存した値が残る
    Host resent;
    REQUIRE(load(*resent.plugin, saved) == kResultOk);
    for (const rpf::ParamInfo& p : rpf::paramTable()) {
        if (p.isSaved) resent.param(0, p.id, resent.plain(p.id));
    }
    CHECK(firstDifference(playChord(resent), expected) == -1);
}

TEST_CASE("音: 音色変更、選ぶ、戻す、登録は、鳴っている音を変えない。次の音から効く") {
    // 何もしない時と、鳴っている途中でした時の、続きの音と次の音。
    const auto play = [](const std::function<void(Host&)>& act) {
        Host h;
        h.turn(rpf::trackParam(1, TrackParam::Alg), 7);
        h.turn(rpf::trackParam(0, TrackParam::Brightness), 10);
        h.process(64);
        h.plugin->storeTone(1, 0);  // 65 番は、つなぎ方の違う音
        h.on(0, 60);
        h.process(1024);
        act(h);
        const Signal held = h.process(4096);
        h.off(0, 60);
        h.on(0, 64);
        return std::pair(held, h.process(4096));
    };
    const auto pick = [](Host& h, int number) {
        h.handler.edits.clear();
        h.plugin->pickTone(0, number);
        for (const auto& [id, value] : h.handler.edits) {
            int32 index = 0;
            h.changes.addParameterData(id, index)->addPoint(0, value, index);
        }
    };
    const auto [held, next] = play([](Host&) {});
    REQUIRE_FALSE(isZero(held));

    const auto called = play([](Host& h) { h.param(0, program(0), 64); });
    CHECK(called.first == held);
    CHECK(called.second != next);
    const auto picked = play([&](Host& h) { pick(h, 64); });
    CHECK(picked == called);
    const auto reloaded = play([&](Host& h) { pick(h, 0); });  // 今と同じ番号
    CHECK(reloaded.first == held);
    CHECK(reloaded.second != next);
    const auto restored = play([&](Host& h) {
        pick(h, 64);
        h.process(0);
        h.plugin->restoreTone(0);
    });
    CHECK(restored == std::pair(held, next));
    const auto stored = play([](Host& h) { h.plugin->storeTone(0, 3); });
    CHECK(stored == std::pair(held, next));
}

TEST_CASE("音: 選んだ音色で弾いた後に戻しても、その音は変わらない") {
    const auto play = [](bool isRestored) {
        Host h;
        h.turn(rpf::trackParam(0, TrackParam::Alg), 7);  // 1 番を直した音
        h.process(64);
        h.plugin->pickTone(0, 0);
        h.on(10, 60);
        h.process(1024);
        if (isRestored) h.plugin->restoreTone(0);
        const Signal held = h.process(4096);
        h.off(0, 60);
        h.on(0, 64);
        return std::pair(held, h.process(4096));
    };
    const auto kept = play(false);
    const auto restored = play(true);
    CHECK(firstDifference(restored.first, kept.first) == -1);
    CHECK(firstDifference(restored.second, kept.second) != -1);
}

TEST_CASE("音: 空きの番号では、番号も音も変わらない") {
    Host h;
    h.param(0, program(0), 40);
    h.set(program(0), 40);
    const Signal out = playChord(h);
    h.plugin->syncTones();
    CHECK(h.plain(program(0)) == 0);
    Host untouched;
    CHECK(firstDifference(out, playChord(untouched)) == -1);
}

TEST_CASE("音: 再生の開始で、押したままの音も余韻も消え、毎回同じに鳴る") {
    Host h;
    h.play(true);
    h.on(0, 60);
    const Signal first = h.process(4096);
    h.play(false);
    h.on(0, 67, 1.0f, 1);
    CHECK_FALSE(isZero(h.process(4096)));
    h.play(true);
    h.on(0, 60);
    const Signal again = h.process(4096);
    // 出ていた音の残りは、48 kHz で長くても 73 サンプル(DESIGN §7)
    CHECK(std::equal(first.begin() + 73, first.end(), again.begin() + 73));
    CHECK_FALSE(h.plugin->isTrackActive(1));
}

TEST_CASE("音: 再生中の Next Note のエコーは続き、止めると終わる") {
    Host h;
    h.turn(ParamId::EchoEnd, 1);
    h.turn(rpf::trackParam(0, TrackParam::Echo), 1);
    h.play(true);
    h.on(0, 60);
    h.off(2000, 60);
    for (int i = 0; i < 8; ++i) h.process(4096);  // 683 ms。Echo Time は 400 ms
    CHECK(h.plugin->isTrackActive(0));
    h.play(false);
    h.process(64);
    CHECK_FALSE(h.plugin->isTrackActive(0));
}

TEST_CASE("音: 明かり、チャンネル 4〜16 の印、無音の印") {
    Host h;
    h.on(0, 60, 1.0f, 3);
    CHECK(isZero(h.process(256)));
    CHECK(h.silenceFlags == 1);
    CHECK(h.plugin->ignoredNoteCount() == 1);

    h.on(100, 60, 1.0f, 1);
    CHECK_FALSE(isZero(h.process(4096)));
    CHECK(h.silenceFlags == 0);
    CHECK_FALSE(h.plugin->isTrackActive(0));
    CHECK(h.plugin->isTrackActive(1));

    h.off(0, 60, 1);
    CHECK_FALSE(isZero(h.process(256)));
    CHECK_FALSE(h.plugin->isTrackActive(1));
    int blocks = 0;
    for (; h.silenceFlags == 0 && blocks < 200; ++blocks) h.process(4096);
    CHECK(blocks < 200);
    CHECK(isZero(h.process(4096)));
    CHECK(h.silenceFlags == 1);
}
