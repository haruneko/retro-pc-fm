#include "doctest.h"

#include <cstdint>
#include <set>

#include "rpf/params.h"

using namespace rpf;

namespace {

std::uint32_t raw(ParamId id) { return static_cast<std::uint32_t>(id); }

}  // namespace

// 公開後に変えると既存の曲が開けなくなる。表の全体の照合は test_params.cpp。
TEST_CASE("ParamId: 全体と MIDI の番号は DESIGN §6.1 のとおり") {
    CHECK(raw(ParamId::Mode) == 100);
    CHECK(raw(ParamId::ArpMode) == 110);
    CHECK(raw(ParamId::ArpTime) == 111);
    CHECK(raw(ParamId::ArpSync) == 112);
    CHECK(raw(ParamId::ArpOrder) == 113);
    CHECK(raw(ParamId::BendRange) == 120);
    CHECK(raw(ParamId::VolumeSteps) == 141);
    CHECK(raw(ParamId::Velocity) == 150);
    CHECK(raw(ParamId::EchoTime) == 170);
    CHECK(raw(ParamId::EchoEnd) == 171);
    CHECK(raw(ParamId::PitchBend1) == 200);
    CHECK(raw(ParamId::PitchBend2) == 201);
    CHECK(raw(ParamId::PitchBend3) == 202);
    CHECK(raw(ParamId::PitchBendOthers) == 203);
}

TEST_CASE("ParamId: トラックごとの番号は DESIGN §6.1 のとおり") {
    CHECK(raw(trackParam(0, TrackParam::Volume)) == 1001);
    CHECK(raw(trackParam(0, TrackParam::Brightness)) == 1002);
    CHECK(raw(trackParam(0, TrackParam::Attack)) == 1003);
    CHECK(raw(trackParam(0, TrackParam::Decay)) == 1004);
    CHECK(raw(trackParam(0, TrackParam::Release)) == 1005);
    CHECK(raw(trackParam(0, TrackParam::Vib)) == 1020);
    CHECK(raw(trackParam(0, TrackParam::VibDelay)) == 1021);
    CHECK(raw(trackParam(0, TrackParam::VibRate)) == 1022);
    CHECK(raw(trackParam(0, TrackParam::VibDepth)) == 1023);
    CHECK(raw(trackParam(0, TrackParam::DetuneSw)) == 1030);
    CHECK(raw(trackParam(0, TrackParam::Detune)) == 1031);
    CHECK(raw(trackParam(0, TrackParam::Arp)) == 1040);
    CHECK(raw(trackParam(1, TrackParam::Program)) == 2050);
    CHECK(raw(trackParam(1, TrackParam::Echo)) == 2060);
    CHECK(raw(trackParam(1, TrackParam::EchoLevel)) == 2061);
    CHECK(raw(trackParam(2, TrackParam::Alg)) == 3100);
    CHECK(raw(trackParam(2, TrackParam::Fb)) == 3101);
}

TEST_CASE("ParamId: オペレーターごとの番号は 200 + 20 × (o - 1) から") {
    CHECK(raw(opParam(0, 0, OpParam::Ar)) == 1200);
    CHECK(raw(opParam(0, 0, OpParam::Dr)) == 1201);
    CHECK(raw(opParam(0, 0, OpParam::Sr)) == 1202);
    CHECK(raw(opParam(0, 0, OpParam::Rr)) == 1203);
    CHECK(raw(opParam(0, 0, OpParam::Sl)) == 1204);
    CHECK(raw(opParam(0, 0, OpParam::Tl)) == 1205);
    CHECK(raw(opParam(0, 0, OpParam::Ks)) == 1206);
    CHECK(raw(opParam(0, 0, OpParam::Ml)) == 1207);
    CHECK(raw(opParam(0, 0, OpParam::Dt)) == 1208);
    CHECK(raw(opParam(0, 0, OpParam::SsgEg)) == 1209);
    CHECK(raw(opParam(0, 1, OpParam::Ar)) == 1220);
    CHECK(raw(opParam(1, 2, OpParam::Tl)) == 2245);
    CHECK(raw(opParam(2, 3, OpParam::SsgEg)) == 3269);
    CHECK(raw(slotDetuneParam(0)) == 3900);
    CHECK(raw(slotDetuneParam(3)) == 3903);
}

TEST_CASE("ParamId: トラックごとの番号が重ならない") {
    std::set<std::uint32_t> ids;
    for (int t = 0; t < kNumTracks; ++t) {
        for (TrackParam p : {TrackParam::Volume, TrackParam::Brightness, TrackParam::Attack, TrackParam::Decay,
                             TrackParam::Release, TrackParam::Vib, TrackParam::VibDelay, TrackParam::VibRate,
                             TrackParam::VibDepth, TrackParam::DetuneSw, TrackParam::Detune, TrackParam::Arp,
                             TrackParam::Program, TrackParam::Echo, TrackParam::EchoLevel, TrackParam::Alg,
                             TrackParam::Fb}) {
            ids.insert(raw(trackParam(t, p)));
        }
        for (int op = 0; op < kNumOps; ++op) {
            for (int p = 0; p < kNumOpParams; ++p) ids.insert(raw(opParam(t, op, static_cast<OpParam>(p))));
        }
    }
    for (int op = 0; op < kNumOps; ++op) ids.insert(raw(slotDetuneParam(op)));
    // 全体の 10 個と MIDI の 4 個を足して 189 個。
    CHECK(ids.size() + 10 + 4 == kParamCount);
}
