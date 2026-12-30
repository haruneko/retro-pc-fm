#include "settings.h"

#include <algorithm>

#include "doctest.h"

using namespace rpf;

namespace {

bool sameTone(const Tone& a, const Tone& b) {
    return std::equal(a.v, a.v + kToneValues, b.v) && std::equal(a.slotDetune, a.slotDetune + kNumOps, b.slotDetune);
}

}  // namespace

TEST_CASE("Settings: 初めはパラメータの初期値") {
    const Settings s;
    CHECK(s.mode == Mode::Track);
    CHECK(s.arpMode == ArpMode::Sync);
    CHECK(s.arpMs == doctest::Approx(20.0));
    CHECK(s.arpQuarters == doctest::Approx(1.0 / 24.0));
    CHECK(s.arpOrder == ArpOrder::LowFirst);
    CHECK(s.echoMs == doctest::Approx(400.0));
    CHECK(s.echoEnd == EchoEnd::Time);
    CHECK_FALSE(s.playing);
    CHECK(s.bpm == 120.0);
    CHECK(s.bendRange == 2.0);
    CHECK(s.volumeSteps == VolumeSteps::Sixteen);
    CHECK(s.velocity);
    for (int i = 0; i < kNumTracks; ++i) {
        const TrackSettings& t = s.track(i);
        CHECK(sameTone(t.source.tone, kInitialTone));
        CHECK(t.source.knobs.brightness == 0);
        CHECK(t.source.knobs.attack == 0);
        CHECK(t.source.knobs.decay == 0);
        CHECK(t.source.knobs.release == 0);
        CHECK(t.volume == 127);
        CHECK_FALSE(t.detune);
        CHECK(t.detuneSteps == 2);
        CHECK_FALSE(t.vibrato);
        CHECK(t.vibratoDelayMs == doctest::Approx(300.0));
        CHECK(t.vibratoRateHz == doctest::Approx(6.0));
        CHECK(t.vibratoCents == doctest::Approx(20.0));
        CHECK_FALSE(t.arp);
        CHECK_FALSE(t.echo);
        CHECK(t.echoLevel == -4.0);
    }
    for (int i = 0; i < Settings::kNumSources; ++i) CHECK(s.bend(i) == 0.0);
}

TEST_CASE("Settings: 音色の 42 個は、そのトラックの、そのつまみだけに入る") {
    for (int track = 0; track < kNumTracks; ++track) {
        const auto setAndExpect = [&](ParamId id, int index) {
            const ParamInfo& info = *findParam(id);
            for (double plain : {info.minPlain, info.maxPlain}) {
                Settings s;
                s.set(id, plain);
                Tone expected = kInitialTone;
                expected.v[index] = static_cast<std::uint8_t>(plain - info.minPlain);  // 負があるのは DT だけ
                CAPTURE(info.name);
                CHECK(sameTone(s.track(track).source.tone, expected));
                CHECK(sameTone(s.track((track + 1) % kNumTracks).source.tone, kInitialTone));
            }
        };
        setAndExpect(trackParam(track, TrackParam::Alg), kToneAlg);
        setAndExpect(trackParam(track, TrackParam::Fb), kToneFb);
        for (int op = 0; op < kNumOps; ++op) {
            for (int i = 0; i < kNumOpParams; ++i) {
                const OpParam p = static_cast<OpParam>(i);
                setAndExpect(opParam(track, op, p), toneIndex(op, p));
            }
        }
    }
}

TEST_CASE("Settings: FM3 Slot Detune は Track 3 に入る") {
    Settings s;
    for (int op = 0; op < kNumOps; ++op) s.set(slotDetuneParam(op), op == 1 ? -255 : 10 + op);
    CHECK(s.track(2).source.tone.slotDetune[0] == 10);
    CHECK(s.track(2).source.tone.slotDetune[1] == -255);
    CHECK(s.track(2).source.tone.slotDetune[2] == 12);
    CHECK(s.track(2).source.tone.slotDetune[3] == 13);
    CHECK(sameTone(s.track(0).source.tone, kInitialTone));
    CHECK(sameTone(s.track(1).source.tone, kInitialTone));
}

TEST_CASE("ToneSource: どの値が 1 つ違っても、違うと分かる") {
    const ToneSource base{kInitialTone, {}};
    CHECK(base == ToneSource{kInitialTone, {}});
    const auto differs = [&](auto change) {
        ToneSource other = base;
        change(other);
        return base != other && other != base;
    };
    for (int i = 0; i < kToneValues; ++i) CHECK(differs([&](ToneSource& t) { ++t.tone.v[i]; }));
    for (int i = 0; i < kNumOps; ++i) CHECK(differs([&](ToneSource& t) { ++t.tone.slotDetune[i]; }));
    CHECK(differs([](ToneSource& t) { t.knobs.brightness = 1; }));
    CHECK(differs([](ToneSource& t) { t.knobs.attack = 1; }));
    CHECK(differs([](ToneSource& t) { t.knobs.decay = 1; }));
    CHECK(differs([](ToneSource& t) { t.knobs.release = 1; }));
}

TEST_CASE("Settings: トラックの値は、そのトラックの、その項目だけに入る") {
    for (int track = 0; track < kNumTracks; ++track) {
        Settings s;
        const auto set = [&](TrackParam p, double v) { s.set(trackParam(track, p), v); };
        set(TrackParam::Volume, 1);
        set(TrackParam::Brightness, -2);
        set(TrackParam::Attack, 3);
        set(TrackParam::Decay, -4);
        set(TrackParam::Release, 5);
        set(TrackParam::DetuneSw, 1);
        set(TrackParam::Detune, -10);
        set(TrackParam::Vib, 1);
        set(TrackParam::VibDelay, 6);
        set(TrackParam::VibRate, 7);
        set(TrackParam::VibDepth, 8);
        set(TrackParam::Arp, 1);
        set(TrackParam::Echo, 1);
        set(TrackParam::EchoLevel, -9.5);
        set(TrackParam::Program, 7);  // 番号は音を変えない
        const TrackSettings& t = s.track(track);
        CHECK(sameTone(t.source.tone, kInitialTone));
        CHECK(t.volume == 1);
        CHECK(t.source.knobs.brightness == -2);
        CHECK(t.source.knobs.attack == 3);
        CHECK(t.source.knobs.decay == -4);
        CHECK(t.source.knobs.release == 5);
        CHECK(t.detune);
        CHECK(t.detuneSteps == -10);
        CHECK(t.vibrato);
        CHECK(t.vibratoDelayMs == 6);
        CHECK(t.vibratoRateHz == 7);
        CHECK(t.vibratoCents == 8);
        CHECK(t.arp);
        CHECK(t.echo);
        CHECK(t.echoLevel == -9.5);
        const TrackSettings& other = s.track((track + 1) % kNumTracks);
        CHECK(other.volume == 127);
        CHECK(other.source.knobs.release == 0);
        CHECK_FALSE(other.detune);
        CHECK_FALSE(other.arp);
        CHECK_FALSE(other.echo);
    }
}

TEST_CASE("Settings: 全体の値") {
    Settings s;
    s.set(ParamId::Mode, 1);
    s.set(ParamId::ArpMode, 0);
    s.set(ParamId::ArpTime, 30);
    s.set(ParamId::ArpSync, 0);
    s.set(ParamId::ArpOrder, 1);
    s.set(ParamId::EchoTime, 100);
    s.set(ParamId::EchoEnd, 1);
    s.set(ParamId::BendRange, 12);
    s.set(ParamId::VolumeSteps, 1);
    s.set(ParamId::Velocity, 0);
    CHECK(s.mode == Mode::Poly);
    CHECK(s.bendRange == 12);
    CHECK(s.volumeSteps == VolumeSteps::Smooth);
    CHECK_FALSE(s.velocity);
    CHECK(s.arpMode == ArpMode::Time);
    CHECK(s.arpMs == 30);
    CHECK(s.arpQuarters == 1);
    CHECK(s.arpOrder == ArpOrder::PressOrder);
    CHECK(s.echoMs == 100);
    CHECK(s.echoEnd == EchoEnd::NextNote);
    CHECK_FALSE(s.holdsEcho());
    s.playing = true;
    CHECK(s.holdsEcho());
    s.set(ParamId::EchoEnd, 0);
    CHECK_FALSE(s.holdsEcho());
}

TEST_CASE("Settings: 高速切り替えの長さは、方式で選ぶ") {
    Settings s;
    s.sampleRate = 48000.0;
    CHECK(s.arpInterval() == doctest::Approx(1000.0));  // 120 BPM の 1/64T
    s.bpm = 240.0;
    CHECK(s.arpInterval() == doctest::Approx(500.0));
    s.set(ParamId::ArpMode, 0);
    CHECK(s.arpInterval() == doctest::Approx(960.0));
}
