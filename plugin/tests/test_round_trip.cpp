// 本物の中核とつないだ往復(DESIGN §10.2)。
#include "host.h"

using namespace host;

TEST_CASE("往復: 音色変更で書き換わった値が、保存と、読み込んだ先に出る") {
    Host h;
    const ParamId alg = rpf::trackParam(0, TrackParam::Alg);
    const ParamId brightness = rpf::trackParam(0, TrackParam::Brightness);
    h.turn(alg, 7);
    h.turn(brightness, 5);
    h.process(64);
    h.param(0, program(0), 64);
    h.process(64);
    CHECK(h.output.points.size() == 46);
    Host other;
    REQUIRE(load(*other.plugin, save(*h.plugin)) == kResultOk);
    CHECK(other.plain(program(0)) == 64);
    CHECK(other.plain(alg) == 4);
    CHECK(other.plain(brightness) == 0);
}

TEST_CASE("往復: 登録した音色を、保存して開き直した先で、音色変更で呼べる") {
    Host h;
    const ParamId alg = rpf::trackParam(2, TrackParam::Alg);
    const ParamId slot2 = rpf::slotDetuneParam(1);
    h.turn(alg, 6);
    h.turn(slot2, 200);
    h.process(64);
    h.plugin->storeTone(2, 9);
    h.process(64);
    Host other;
    REQUIRE(load(*other.plugin, save(*h.plugin)) == kResultOk);
    other.param(0, program(2), 0);
    other.process(64);
    other.plugin->syncTones();
    CHECK(other.plain(alg) == 4);
    CHECK(other.plain(slot2) == 0);
    other.param(0, program(2), 73);
    other.process(64);
    other.plugin->syncTones();
    CHECK(other.plain(alg) == 6);
    CHECK(other.plain(slot2) == 200);
}

TEST_CASE("往復: 選んでから戻すと、中核の値も選ぶ前に戻る") {
    Host h;
    const ParamId alg = rpf::trackParam(1, TrackParam::Alg);
    h.turn(alg, 3);
    h.process(64);
    h.plugin->pickTone(1, 0);  // 今と同じ番号の読み込み直し
    h.process(64);
    h.plugin->syncTones();
    CHECK(h.plain(alg) == 4);
    h.plugin->restoreTone(1);
    h.process(64);
    h.plugin->syncTones();
    CHECK(h.plain(alg) == 3);
}

TEST_CASE("往復: 登録の前と後で、鳴る音が同じ") {
    const auto play = [](bool isStored) {
        Host h;
        h.turn(rpf::trackParam(0, TrackParam::Brightness), 12);
        h.turn(rpf::trackParam(0, TrackParam::Attack), -4);
        h.process(64);
        if (isStored) h.plugin->storeTone(0, 0);
        h.on(0, 60);
        return h.process(4096);
    };
    const auto before = play(false);
    CHECK(before == play(true));
    CHECK(before != std::vector<float>(4096, 0.0f));
}
