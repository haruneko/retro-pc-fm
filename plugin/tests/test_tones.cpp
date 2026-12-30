// 音色変更の返し方と、画面からの頼みごと(選ぶ、戻す、登録、貼り付け)。
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>

#include "fake_synth.h"
#include "host.h"
#include "rpf/synth.h"

using namespace host;
using fake::Call;
using fake::Kind;

namespace {

const ParamId kAlg = rpf::trackParam(0, TrackParam::Alg);
const ParamId kBrightness = rpf::trackParam(0, TrackParam::Brightness);
const ParamId kTl = rpf::opParam(0, 1, OpParam::Tl);  // 初期の音色ではキャリア、値は 2

// process の間に中核が受けた、値と音色の呼び出し。
std::vector<Call> run(Host& h) {
    fake::calls().clear();
    h.process(64);
    std::vector<Call> calls = fake::calls();
    calls.erase(std::remove_if(calls.begin(), calls.end(),
                               [](const Call& c) { return c.kind == Kind::Playing || c.kind == Kind::Render; }),
                calls.end());
    return calls;
}
bool isProgramReturned(const Host& h) {
    return std::any_of(h.output.points.begin(), h.output.points.end(),
                       [](const auto& p) { return p.id % 1000 == 50; });
}
// 操作側と中核の、そのトラックの値が全部同じか。操作側は正規化値で持つので、連続値には端数が出る。
bool isAgreed(Host& h, int track) {
    for (const rpf::ParamInfo& p : rpf::paramTable()) {
        if (static_cast<int>(tag(p.id) / 1000) != track + 1) continue;
        if (std::fabs(h.plain(p.id) - fake::param(p.id)) > 1e-9) return false;
    }
    return true;
}
std::string edit(const char* what, ParamId id) { return what + (" " + std::to_string(tag(id))); }

}  // namespace

TEST_CASE("音色変更: 書き換わった値を操作側へ写し、ホストに 1 回知らせる") {
    Host h;
    h.turn(kAlg, 7);
    h.turn(kBrightness, 5);
    h.process(64);
    h.param(0, program(0), 64);
    h.process(64);
    CHECK(h.plain(kAlg) == 7);  // 写すのは操作側のスレッド
    h.plugin->syncTones();
    CHECK(h.plain(program(0)) == 64);
    CHECK(h.plain(kAlg) == 4);
    CHECK(h.plain(kBrightness) == 0);
    CHECK(isAgreed(h, 0));
    CHECK(h.handler.log == std::vector<std::string>{"restart " + std::to_string(kParamValuesChanged)});
    h.plugin->syncTones();
    CHECK(h.handler.log.size() == 1);
}

TEST_CASE("音色変更: 空きの番号なら、番号を今の番号へ戻す") {
    Host h;
    h.turn(kAlg, 7);
    h.turn(program(0), 40);
    h.process(64);
    // 40 番は空きなので、番号も値も変わらない
    h.plugin->syncTones();
    CHECK(h.plain(program(0)) == 0);
    CHECK(h.plain(kAlg) == 7);
}

TEST_CASE("音色変更: 写す前に回したつまみと、読み込んだ状態が勝つ") {
    Host h;
    h.param(0, program(0), 64);
    h.process(64);
    SUBCASE("つまみ") {
        h.turn(kAlg, 6);
        h.process(64);
        h.plugin->syncTones();
        CHECK(h.plain(kAlg) == 6);
        CHECK(h.plain(program(0)) == 64);
    }
    SUBCASE("状態") {
        REQUIRE(load(*h.plugin, Bytes::header(1, 1).item(1100, 2)) == kResultOk);
        h.plugin->syncTones();
        CHECK(h.plain(kAlg) == 2);
        CHECK(h.plain(program(0)) == 0);
        h.process(64);
        h.plugin->syncTones();
        CHECK(h.plain(kAlg) == 2);
        CHECK(isAgreed(h, 0));
    }
    SUBCASE("届かないまま消えた編集と、同じ値の状態") {
        h.edit(kAlg, 6);
        REQUIRE(load(*h.plugin, Bytes::header(1, 1).item(1100, 6)) == kResultOk);
        h.process(64);
        CHECK(h.plain(kAlg) == 6);
        h.param(0, program(0), 65);
        h.process(64);
        h.plugin->syncTones();
        CHECK(h.plain(kAlg) == 4);
        CHECK(isAgreed(h, 0));
    }
}

TEST_CASE("音色変更: 画面を開かずに保存しても、結果が入る") {
    Host h;
    h.turn(kAlg, 7);
    h.param(0, program(0), 64);
    h.process(64);
    h.param(0, kAlg, 7);
    h.process(64);
    h.param(0, program(0), 65);
    h.process(64);
    const auto saved = save(*h.plugin);
    Host other;
    REQUIRE(load(*other.plugin, saved) == kResultOk);
    CHECK(other.plain(program(0)) == 65);
    CHECK(other.plain(kAlg) == 4);
}

TEST_CASE("音色変更: まだ process に届いていないつまみは、写しても保存しても残る") {
    Host h;
    const auto isKept = [&](int number) {
        const auto saved = save(*h.plugin);
        CHECK(h.plain(kAlg) == 6);
        CHECK(h.plain(program(0)) == number);
        h.param(0, kAlg, 6);
        h.process(64);
        h.plugin->syncTones();
        CHECK(isAgreed(h, 0));
        CHECK(h.plain(kAlg) == 6);
        REQUIRE(load(*h.plugin, saved) == kResultOk);
        CHECK(h.plain(kAlg) == 6);
    };
    SUBCASE("音色変更の後") {
        h.param(0, program(0), 64);
        h.process(64);
        h.edit(kAlg, 6);
        isKept(64);
    }
    SUBCASE("写した後にもう一度") {
        h.param(0, program(0), 64);
        h.process(64);
        h.edit(kAlg, 6);
        h.plugin->syncTones();
        h.param(0, program(0), 65);
        h.process(64);
        isKept(65);
    }
    SUBCASE("動かしてから、元の値へ戻した時も") {
        h.turn(kAlg, 6);
        h.process(64);
        h.edit(kAlg, 5);
        h.edit(kAlg, 6);
        h.param(0, program(0), 64);
        h.process(64);
        isKept(64);
    }
    SUBCASE("登録の後") {
        h.plugin->storeTone(0, 5);
        h.process(64);
        h.edit(kAlg, 6);
        isKept(69);
    }
    SUBCASE("前に届いたことのある値でも") {
        h.turn(kAlg, 6);
        h.process(64);
        h.param(0, program(0), 64);
        h.process(64);
        h.plugin->syncTones();
        h.param(0, program(0), 65);
        h.process(64);
        h.edit(kAlg, 6);
        isKept(65);
    }
}

TEST_CASE("音色変更: 届いた後のつまみは、続けて 2 回変わっても、ホストの点が後から動かしていても、音色に負ける") {
    Host h;
    h.edit(kAlg, 7);
    h.param(0, kAlg, 7);
    h.process(64);
    SUBCASE("続けて 2 回") {
        h.param(0, program(0), 64);
        h.process(64);
    }
    SUBCASE("ホストが操作側へ知らせずに点だけを渡す") {
        h.param(0, kAlg, 5);
        h.process(64);
    }
    SUBCASE("ホストが操作側へ後から知らせる") {
        h.param(0, kAlg, 5);
        h.process(64);
        h.set(kAlg, 5);
    }
    h.param(0, program(0), 65);
    h.process(64);
    h.plugin->syncTones();
    CHECK(h.plain(kAlg) == 4);
    CHECK(isAgreed(h, 0));
}

TEST_CASE("音色変更: ホストがオートメーションの途中の値を操作側へ知らせていても、音色が勝つ") {
    // 画面用の値は、process の点とは別の時刻のものが来る
    Host h;
    const auto ramp = [&](double from, double to, double shown) {
        h.param(0, kTl, from);
        h.param(63, kTl, to);
        h.set(kTl, shown);
        h.process(64);
    };
    SUBCASE("点と点の間の値") { ramp(50, 70, 60); }
    SUBCASE("前のブロックの値") {
        ramp(50, 60, 50);
        ramp(60, 70, 55);
    }
    SUBCASE("音色変更の後に知らせてきた") {
        ramp(50, 70, 50);
        h.param(0, program(0), 65);
        h.process(64);
        h.set(kTl, 60);
    }
    SUBCASE("前に画面で編集していた") {
        h.edit(kTl, 65);
        h.param(0, kTl, 65);
        h.process(64);
        ramp(50, 70, 60);
    }
    SUBCASE("画面で編集した値を、ホストが別の値で上書きした") {
        h.edit(kTl, 65);
        ramp(50, 70, 60);
    }
    h.param(0, program(0), 64);
    h.process(64);
    const auto saved = save(*h.plugin);
    CHECK(isAgreed(h, 0));
    Host other;
    REQUIRE(load(*other.plugin, saved) == kResultOk);
    CHECK(other.plain(program(0)) == 64);
    CHECK(other.plain(kTl) == 2);
}

TEST_CASE("音色変更: 値の変わらない編集をホストが捨てても、音色が勝つ") {
    Host h;
    h.plugin->storeTone(0, 1);  // 65 番は ALG 4
    h.set(kAlg, 6);
    h.plugin->storeTone(0, 2);  // 66 番は ALG 6
    h.process(64);
    h.plugin->syncTones();
    SUBCASE("つまみ") {
        h.turn(kAlg, 7);
        h.process(64);
    }
    SUBCASE("読み込んだ値") {
        h.plugin->pickTone(0, 0);
        auto saved = save(*h.plugin);
        REQUIRE(load(*h.plugin, saved) == kResultOk);
        h.process(64);
    }
    SUBCASE("音色の値") {
        h.param(0, program(0), 66);
        h.process(64);
        h.plugin->syncTones();
    }
    h.edit(kAlg, h.plain(kAlg));
    const int number = h.plain(kAlg) == 4 ? 66 : 65;
    h.param(0, program(0), number);
    h.process(64);
    h.plugin->syncTones();
    CHECK(h.plain(kAlg) == (number == 66 ? 6 : 4));
    CHECK(isAgreed(h, 0));
}

TEST_CASE("音色変更: 音色を頼んだ直後の編集は、中核にまだ残る前の値と同じでも、写した値で消えない") {
    for (int alg : {5, 6}) {
        CAPTURE(alg);
        Host h;
        h.plugin->storeTone(0, 1);  // 66 番は ALG 4
        h.turn(kAlg, 6);
        h.process(64);
        h.plugin->syncTones();
        h.process(64);
        int number = 65;
        const auto editAndProcess = [&](bool hasProgram) {
            REQUIRE(h.plain(kAlg) == 4);
            REQUIRE(fake::param(kAlg) == 6);
            h.edit(kAlg, alg);
            if (hasProgram) h.param(0, program(0), number);
            h.process(64);
        };
        SUBCASE("今と同じ番号を選ぶ") {
            h.plugin->pickTone(0, 65);
            editAndProcess(false);
        }
        SUBCASE("音声処理が止まっている間に選ぶ") {
            h.plugin->setActive(false);
            h.plugin->pickTone(0, 65);
            h.edit(kAlg, alg);
            h.plugin->setActive(true);
            h.process(64);
        }
        SUBCASE("違う番号を選ぶ") {
            number = 0;
            h.plugin->pickTone(0, 0);
            editAndProcess(true);
        }
        SUBCASE("違う番号を選び、番号より先に別のブロックが来る") {
            number = 0;
            h.plugin->pickTone(0, 0);
            h.process(64);
            editAndProcess(true);
        }
        SUBCASE("状態を読み込む") {
            number = 0;
            REQUIRE(load(*h.plugin, Bytes::header(1, 1).item(1100, 4)) == kResultOk);
            editAndProcess(true);
        }
        h.plugin->syncTones();
        CHECK(h.plain(program(0)) == number);
        CHECK(h.plain(kAlg) == alg);
        h.param(0, kAlg, alg);
        h.process(64);
        h.plugin->syncTones();
        CHECK(h.plain(kAlg) == alg);
        CHECK(isAgreed(h, 0));
        // 届いた後は、次の音色変更に負ける
        h.param(0, program(0), 70);
        h.process(64);
        h.plugin->syncTones();
        CHECK(h.plain(kAlg) == 4);
        CHECK(isAgreed(h, 0));
    }
}

TEST_CASE("音色変更: 音色を頼んだ直後の、値の変わらない編集をホストが捨てても、次の音色が勝つ") {
    Host h;
    h.edit(kAlg, 7);
    h.plugin->storeTone(0, 1);  // 65 番は ALG 7
    h.plugin->pickTone(0, 0);
    h.param(0, program(0), 0);
    h.turn(kAlg, 6);
    h.process(64);
    h.plugin->syncTones();
    REQUIRE(fake::param(kAlg) == 6);
    SUBCASE("今と同じ番号") { h.plugin->pickTone(0, 0); }
    SUBCASE("違う番号") {
        h.plugin->pickTone(0, 70);
        h.param(0, program(0), 70);
    }
    REQUIRE(h.plain(kAlg) == 4);
    h.edit(kAlg, 4);
    h.process(64);
    h.plugin->syncTones();
    h.param(0, program(0), 65);
    h.process(64);
    h.plugin->syncTones();
    CHECK(h.plain(kAlg) == 7);
    CHECK(isAgreed(h, 0));
}

TEST_CASE("音色変更: 音声処理が止まった後にホストが変えた値は、写していなかった音色より後に効く") {
    Host h;
    h.turn(kAlg, 7);
    h.turn(kBrightness, 5);
    h.process(64);
    h.param(0, program(0), 64);
    h.process(64);
    h.plugin->setActive(false);
    CHECK(h.handler.log.empty());  // 止める呼び出しの中からは、ホストを呼び返さない
    h.set(kAlg, 6);
    h.plugin->syncTones();
    CHECK(h.plain(program(0)) == 64);
    CHECK(h.plain(kBrightness) == 0);
    CHECK(h.plain(kAlg) == 6);
    CHECK(h.handler.log == std::vector<std::string>{"restart " + std::to_string(kParamValuesChanged)});
    h.plugin->syncTones();
    CHECK(h.handler.log.size() == 1);
}

TEST_CASE("音色変更: 同じブロックの後の点で変わった値を、ホストにも操作側にも返す") {
    for (int offset : {0, 40}) {
        for (bool isSynced : {false, true}) {
            CAPTURE(offset);
            CAPTURE(isSynced);
            Host h;
            h.param(0, program(0), 64);
            h.param(offset, kAlg, 7);
            h.process(64);
            CHECK(h.output.points.size() == 46);
            if (isSynced) h.plugin->syncTones();
            for (const auto& point : h.output.points) h.plugin->setParamNormalized(point.id, point.value);
            h.plugin->syncTones();
            CHECK(fake::param(kAlg) == 7);
            CHECK(h.plain(kAlg) == 7);
            CHECK(isAgreed(h, 0));
        }
    }
}

TEST_CASE("音色変更: 写す前でも、登録、コピー、選ぶ、貼り付けは、変わった後の値から始める") {
    Host h;
    rpf::Tone tone = rpf::kInitialTone;
    tone.v[rpf::kToneAlg] = 6;
    h.edit(kAlg, 6);
    h.plugin->storeTone(0, 9);  // 74 番
    h.process(64);
    h.plugin->pickTone(0, 0);
    h.param(0, program(0), 0);
    h.process(64);
    h.plugin->syncTones();
    REQUIRE(h.plain(kAlg) == 4);
    h.param(0, program(0), 73);
    h.process(64);  // ここではまだ写していない
    SUBCASE("登録") {
        h.plugin->storeTone(0, 1);
        CHECK(h.plugin->userTones()[1].v[0] == 6);
    }
    SUBCASE("コピー") { CHECK(h.plugin->copyTone(0) == rpf::toneToText(73, tone)); }
    SUBCASE("選ぶ") {
        h.plugin->pickTone(0, 64);
        REQUIRE(h.plugin->toneBeforePick(0));
        CHECK(h.plugin->toneBeforePick(0)->number == 73);
        CHECK(h.plugin->toneBeforePick(0)->values[0] == 6);
    }
    SUBCASE("貼り付け") {
        REQUIRE(h.plugin->pasteTone(0, rpf::toneToText(0, rpf::kInitialTone)));
        CHECK(h.plain(program(0)) == 73);
        CHECK(h.plain(kAlg) == 4);
        h.plugin->syncTones();
        CHECK(h.plain(kAlg) == 4);
    }
}

TEST_CASE("選ぶ: Program を 1 回だけ編集し、値はすぐ画面に出る") {
    Host h;
    h.turn(kAlg, 7);
    h.process(64);
    h.plugin->pickTone(0, 64);
    const ParamId id = program(0);
    CHECK(h.handler.log == std::vector<std::string>{edit("begin", id), edit("perform", id), edit("end", id)});
    CHECK(h.handler.edits == std::vector<std::pair<ParamID, ParamValue>>{{tag(id), norm(id, 64)}});
    CHECK(h.plain(id) == 64);
    CHECK(h.plain(kAlg) == 4);
    CHECK(run(h).empty());  // 届けるのはホスト
    h.param(0, id, 64);
    CHECK(run(h) == std::vector<Call>{{Kind::Program, 0, 64}});
    h.plugin->syncTones();
    CHECK(isAgreed(h, 0));
}

TEST_CASE("選ぶ: 選んだ番号が届く前に MIDI の音色変更が済んでも、選んだ番号は消えない") {
    Host h;
    h.edit(kAlg, 6);
    h.plugin->storeTone(0, 5);
    h.process(64);
    h.plugin->pickTone(0, 64);
    h.param(0, program(0), 69);
    h.process(64);
    h.plugin->syncTones();
    CHECK(h.plain(program(0)) == 64);
    CHECK(h.plain(kAlg) == 6);
    h.param(0, program(0), 64);
    h.process(64);
    h.plugin->syncTones();
    CHECK(h.plain(program(0)) == 64);
    CHECK(h.plain(kAlg) == 4);
    CHECK(isAgreed(h, 0));
}

TEST_CASE("選ぶ: 選ぶ前の編集が、選んだ番号と同じブロックに遅れて届いても、選んだ音色が勝つ") {
    Host h;
    h.turn(kAlg, 6);
    h.process(64);
    double alg = 4, brightness = 0;
    int number = 70;
    bool isDelivered = false;  // 番号の点は、もう入れてある
    SUBCASE("動かしてすぐ選ぶ。途中の値の点が先にあってもよい") {
        h.param(0, kAlg, 5);
        h.turn(kAlg, 7);
        h.turn(kBrightness, 8);
        h.plugin->pickTone(0, 70);
    }
    SUBCASE("音声処理が止まっている間に選ぶ") {
        h.plugin->setActive(false);
        h.turn(kAlg, 7);
        h.plugin->pickTone(0, 70);
        h.plugin->setActive(true);
    }
    SUBCASE("続けて 2 つ選ぶ") {
        h.turn(kAlg, 7);
        h.plugin->pickTone(0, 69);
        h.param(0, program(0), 69);
        h.plugin->pickTone(0, 70);
    }
    SUBCASE("選んだ後に、選んだ番号より先に別のブロックが来る") {
        h.plugin->pickTone(0, 70);
        h.process(64);
        h.param(0, kAlg, 6);
    }
    SUBCASE("登録してから選ぶ") {
        h.turn(kBrightness, 8);
        h.plugin->storeTone(0, 3);
        h.plugin->pickTone(0, 70);
    }
    SUBCASE("動かし、選び、すぐ登録する") {
        h.turn(kAlg, 7);
        h.plugin->pickTone(0, 70);
        h.param(0, program(0), 70);
        h.plugin->storeTone(0, 7);
        number = 71;
        isDelivered = true;
    }
    SUBCASE("選び、動かして元へ戻し、また選ぶ") {
        h.turn(kAlg, 6);
        h.plugin->storeTone(0, 9);  // 74 番は ALG 6
        h.plugin->pickTone(0, 69);
        h.param(0, program(0), 69);
        h.edit(kAlg, 5);
        h.edit(kAlg, 4);
        h.param(0, kAlg, 4);
        h.plugin->pickTone(0, 73);
        number = 73;
        alg = 6;
    }
    SUBCASE("2 つ続けて選び、戻す") {
        h.edit(kBrightness, 8);
        h.param(0, kBrightness, 8);
        h.plugin->storeTone(0, 7);  // 72 番(number 71)は ALG 6
        h.plugin->pickTone(0, 70);
        h.plugin->pickTone(0, 71);
        h.param(0, program(0), 71);
        h.plugin->restoreTone(0);
        number = 70;
        isDelivered = true;
    }
    SUBCASE("選んだ後に動かした値は残る") {
        h.turn(kAlg, 7);
        h.plugin->pickTone(0, 70);
        h.turn(kAlg, 5);
        h.turn(kBrightness, 3);
        alg = 5;
        brightness = 3;
    }
    SUBCASE("選んだ後に、選ぶ前と同じ値へ動かした時も残る") {
        h.turn(kAlg, 7);
        h.plugin->pickTone(0, 70);
        h.turn(kAlg, 7);
        alg = 7;
    }
    SUBCASE("音色に入らない Volume は残る") {
        h.turn(rpf::trackParam(0, TrackParam::Volume), 9);
        h.plugin->pickTone(0, 70);
    }
    if (!isDelivered) h.param(0, program(0), number);
    h.process(64);
    h.plugin->syncTones();
    CHECK(h.plain(program(0)) == number);
    CHECK(h.plain(kAlg) == alg);
    CHECK(h.plain(kBrightness) == brightness);
    CHECK(isAgreed(h, 0));
    // 次のブロックからは、選ぶ前の値と同じ点も効く
    h.param(0, kAlg, 6);
    h.process(64);
    CHECK(fake::param(kAlg) == 6);
}

TEST_CASE("選ぶ: 曲の中の位置のある点は、選ぶ前の値と同じでも、選んだ番号の後に効く") {
    for (int offset : {0, 20}) {
        CAPTURE(offset);
        Host h;
        h.turn(kAlg, 7);
        h.process(64);
        h.plugin->pickTone(0, 70);
        h.param(offset, program(0), 70);
        h.param(20, kAlg, 7);
        h.process(64);
        CHECK(fake::param(kAlg) == 7);
    }
}

TEST_CASE("選ぶ: 選んだ後に状態を読み込むと、選ぶ前の値と同じ点も効く") {
    Host h;
    h.turn(kAlg, 7);
    h.process(64);
    h.plugin->pickTone(0, 70);
    REQUIRE(load(*h.plugin, Bytes::header(1, 1).item(1100, 2)) == kResultOk);
    h.param(0, program(0), 70);
    h.param(0, kAlg, 7);
    h.process(64);
    CHECK(fake::param(kAlg) == 7);
}

TEST_CASE("保存する中身を編集なしで変えたら、保存していない変更があるとホストへ伝える") {
    Host h;
    h.turn(kAlg, 7);
    h.process(64);
    CHECK(h.handler.dirties == 0);
    SUBCASE("音声処理の間") {}
    SUBCASE("音声処理が止まっている間") { h.plugin->setActive(false); }
    h.plugin->storeTone(0, 1);
    CHECK(h.handler.dirties == 1);
    h.plugin->pickTone(0, 65);  // 今と同じ番号
    CHECK(h.handler.dirties == 2);
    h.plugin->restoreTone(0);
    CHECK(h.handler.dirties == 3);
    CHECK(h.handler.edits.empty());
    // 何も変えない時と、編集として伝わる時は伝えない
    h.plugin->storeTone(0, 64);
    h.plugin->restoreTone(0);
    h.plugin->pickTone(0, 20);
    h.plugin->pickTone(0, 70);
    CHECK(h.handler.dirties == 3);
}

TEST_CASE("選ぶ: 今と同じ番号なら、編集せずに読み込み直しを頼む") {
    Host h;
    h.turn(kAlg, 7);
    h.process(64);
    h.plugin->pickTone(0, 0);
    CHECK(h.handler.log.empty());
    CHECK(h.plain(kAlg) == 4);
    h.turn(rpf::trackParam(0, TrackParam::Volume), 9);
    h.param(0, program(1), 64);
    const auto calls = run(h);
    REQUIRE(calls.size() == 3);
    CHECK(calls[0] == Call{Kind::Program, 0, 0});  // process の頭で行う
    CHECK_FALSE(isProgramReturned(h));
    CHECK(h.output.points.size() == 92);  // 頼みごとの分と、音色変更の分
    h.plugin->syncTones();
    CHECK(isAgreed(h, 0));
    CHECK(run(h).empty());
}

TEST_CASE("選ぶ: 空きの番号と範囲外では、何も起きない") {
    Host h;
    h.turn(kAlg, 7);
    h.process(64);
    for (int number : {-1, 40, 63, 128}) h.plugin->pickTone(0, number);
    CHECK(h.handler.log.empty());
    CHECK(h.plain(kAlg) == 7);
    CHECK_FALSE(h.plugin->toneBeforePick(0));
    CHECK(run(h).empty());
}

TEST_CASE("戻す: 選ぶ直前の番号、42 個、Simple、Slot Detune が戻る") {
    Host h;
    int step = 0;
    std::vector<std::pair<ParamId, double>> before;
    for (const rpf::ParamInfo& p : rpf::paramTable()) {
        if (tag(p.id) / 1000 != 3 || p.stepCount == 0 || p.id == program(2)) continue;
        h.turn(p.id, rpf::normalizedToPlain(p.id, (++step % 5) / 4.0));
        before.emplace_back(p.id, h.plain(p.id));
    }
    h.set(program(2), 65);  // 番号だけの控え
    h.process(64);
    CHECK_FALSE(h.plugin->toneBeforePick(2));
    h.plugin->pickTone(2, 64);
    REQUIRE(h.plugin->toneBeforePick(2));
    CHECK(h.plugin->toneBeforePick(2)->number == 65);
    CHECK_FALSE(h.plugin->toneBeforePick(0));
    h.param(0, program(2), 64);
    h.process(64);
    h.plugin->syncTones();

    h.handler.log.clear();
    h.plugin->restoreTone(2);
    CHECK_FALSE(h.plugin->toneBeforePick(2));
    CHECK(h.plain(program(2)) == 65);
    // 鳴っている音を前の音色のままにするため、音色変更を 1 度通してから値を書く
    const auto calls = run(h);
    REQUIRE(calls.size() == 52);
    CHECK(calls[0] == Call{Kind::Program, 2, 0});
    CHECK(calls[1] == Call{Kind::SetParam, 3050, 0, 65});
    CHECK_FALSE(isProgramReturned(h));
    CHECK(h.output.points.size() == 50);
    h.plugin->syncTones();
    // ホストの持つ番号もここで直る
    CHECK(h.handler.log == std::vector<std::string>{"restart " + std::to_string(kParamValuesChanged)});
    for (const auto& [id, plain] : before) {
        CAPTURE(tag(id));
        CHECK(h.plain(id) == plain);
        CHECK(fake::param(id) == plain);
    }
    CHECK(fake::param(program(2)) == 65);
    h.plugin->restoreTone(2);  // 覚えたものが無ければ何もしない
    CHECK(run(h).empty());
}

TEST_CASE("戻す: MIDI の音色変更、登録、貼り付けでは覚えない。状態を読むと忘れる") {
    Host h;
    h.param(0, program(0), 64);
    h.process(64);
    h.plugin->syncTones();
    h.plugin->storeTone(0, 0);
    REQUIRE(h.plugin->pasteTone(0, h.plugin->copyTone(0)));
    CHECK_FALSE(h.plugin->toneBeforePick(0));
    h.plugin->pickTone(0, 0);
    CHECK(h.plugin->toneBeforePick(0));
    REQUIRE(load(*h.plugin, Bytes::header(1, 0)) == kResultOk);
    CHECK_FALSE(h.plugin->toneBeforePick(0));
}

TEST_CASE("音色の名前: 42 個が一覧の値と違えば * が付く。Simple と Slot Detune は数えない") {
    Host h;
    const auto text = [&](int track) { return h.plugin->voiceText(track); };
    CHECK(text(0) == "001 E.Piano");
    h.set(kBrightness, 5);
    h.set(rpf::trackParam(0, TrackParam::Volume), 5);
    h.set(rpf::slotDetuneParam(2), 5);
    CHECK(text(0) == "001 E.Piano");
    CHECK(text(2) == "001 E.Piano");
    for (ParamId id : {kAlg, rpf::opParam(0, 3, OpParam::SsgEg), rpf::opParam(0, 0, OpParam::Dt)}) {
        const double before = h.plain(id);
        h.set(id, before + 1);
        CHECK(text(0) == "001 E.Piano *");
        CHECK(text(1) == "001 E.Piano");
        h.set(id, before);
        CHECK(text(0) == "001 E.Piano");
    }
    // 自作の音色は、登録した値と比べる
    h.set(kAlg, 7);
    h.plugin->storeTone(0, 6);
    CHECK(text(0) == "071 U07");
    h.set(program(1), 70);
    CHECK(text(1) == "071 U07 *");
    // 空きの番号には、比べる値が無い
    h.set(program(1), 40);
    CHECK(text(1) == "041 ---");
}

TEST_CASE("音色の名前: 戻す先の名前は、選ぶ直前のもの") {
    Host h;
    h.set(kAlg, 7);
    h.plugin->pickTone(0, 64);
    REQUIRE(h.plugin->toneBeforePick(0));
    CHECK(h.plugin->voiceText(*h.plugin->toneBeforePick(0)) == "001 E.Piano *");
    CHECK(h.plugin->voiceText(0) == "065 U01");
}

TEST_CASE("自作の音色: 初めの値のままかどうか") {
    Host h;
    CHECK(rpf::isInitialTone(h.plugin->userTones()[3]));
    h.set(rpf::slotDetuneParam(1), 1);
    h.plugin->storeTone(2, 3);
    CHECK_FALSE(rpf::isInitialTone(h.plugin->userTones()[3]));
    h.set(kTl, 3);
    h.plugin->storeTone(0, 4);
    CHECK_FALSE(rpf::isInitialTone(h.plugin->userTones()[4]));
    CHECK(rpf::isInitialTone(h.plugin->userTones()[5]));
}

TEST_CASE("登録: 今鳴る音を置いて、続けて呼ぶ。編集は出さない") {
    Host h;
    h.turn(kTl, 20);
    h.turn(kBrightness, -8);
    h.turn(rpf::trackParam(0, TrackParam::Release), 4);
    h.process(64);
    rpf::Tone now = rpf::kInitialTone;
    now.v[rpf::toneIndex(1, OpParam::Tl)] = 20;
    const rpf::Tone expected = rpf::effectiveTone(now, {-8, 0, 0, 4});
    REQUIRE(std::memcmp(&expected, &now, sizeof now) != 0);

    h.plugin->storeTone(0, 63);
    CHECK(h.handler.log.empty());
    CHECK(run(h) == std::vector<Call>{{Kind::UserTone, 63}, {Kind::Program, 0, 127}});
    CHECK(std::memcmp(&fake::userTone(63), &expected, sizeof expected) == 0);
    CHECK_FALSE(isProgramReturned(h));
    CHECK(h.output.points.size() == 46);
    h.plugin->syncTones();
    CHECK(h.plain(program(0)) == 127);
    CHECK(h.plain(kBrightness) == 0);
    CHECK(h.plain(kTl) == expected.v[rpf::toneIndex(1, OpParam::Tl)]);
    CHECK(isAgreed(h, 0));

    // 今と同じ番号への登録でも、Simple が 0 に戻る
    h.turn(kBrightness, 6);
    h.process(64);
    h.plugin->storeTone(0, 63);
    CHECK(h.plain(kBrightness) == 0);
    h.process(64);
    CHECK(fake::param(kBrightness) == 0);
    CHECK(isAgreed(h, 0));
}

TEST_CASE("登録: 登録したことを、値とは別に覚える") {
    Host h;
    const auto marked = [&] {
        std::vector<int> numbers;
        const auto marks = h.plugin->storedMarks();
        for (int n = 0; n < 64; ++n)
            if (marks[static_cast<std::size_t>(n)]) numbers.push_back(n);
        return numbers;
    };
    CHECK(marked().empty());
    h.plugin->storeTone(1, 3);  // 初めの音色と同じ値のまま
    h.plugin->storeTone(0, 63);
    h.plugin->storeTone(0, 64);
    CHECK(rpf::isInitialTone(h.plugin->userTones()[3]));
    CHECK(marked() == std::vector<int>{3, 63});
    h.process(64);
    h.param(0, program(0), 70);  // 呼ぶだけでは付かない
    h.process(64);
    h.plugin->syncTones();
    CHECK(marked() == std::vector<int>{3, 63});
    REQUIRE(load(*h.plugin, save(*h.plugin)) == kResultOk);
    CHECK(marked() == std::vector<int>{3, 63});
    REQUIRE(load(*h.plugin, Bytes::header(1, 0)) == kResultOk);
    CHECK(marked().empty());
}

TEST_CASE("登録: Slot Detune は Track 3 からだけ入り、Track 3 でだけ使う") {
    Host h;
    const ParamId slot2 = rpf::slotDetuneParam(1);
    h.turn(slot2, 200);
    h.process(64);
    h.plugin->storeTone(2, 5);
    h.process(64);
    CHECK(h.plain(slot2) == 200);
    CHECK(fake::param(slot2) == 200);
    CHECK(h.plugin->userTones()[5].slotDetune[1] == 200);
    h.plugin->storeTone(1, 6);
    CHECK(h.plugin->userTones()[6].slotDetune[1] == 0);
    h.param(0, program(0), 69);  // Track 1 で呼んでも、Track 3 の値は動かない
    h.turn(slot2, 7);
    h.process(64);
    h.plugin->syncTones();
    CHECK(h.plain(slot2) == 7);
    h.plugin->pickTone(2, 0);  // 用意した音色は 0
    CHECK(h.plain(slot2) == 0);
    h.plugin->pickTone(2, 69);
    CHECK(h.plain(slot2) == 200);
}

TEST_CASE("登録: 音声処理が止まっていても、すぐ保存に入る。範囲外の番号は無視") {
    Host h;
    h.edit(kAlg, 6);
    h.plugin->storeTone(0, 2);
    h.plugin->storeTone(0, -1);
    h.plugin->storeTone(0, 64);
    Host other;
    REQUIRE(load(*other.plugin, save(*h.plugin)) == kResultOk);
    CHECK(other.plugin->userTones()[2].v[0] == 6);
    CHECK(other.plain(program(0)) == 66);
    other.process(64);
    CHECK(fake::userTone(2).v[0] == 6);
    CHECK(fake::param(kAlg) == 6);
}

TEST_CASE("頼みごと: 1 回の process の前に続けて頼むと、音色は全部届き、呼ぶのは最後の 1 つ") {
    Host h;
    h.edit(kAlg, 1);
    h.plugin->storeTone(0, 0);
    h.edit(kAlg, 2);
    h.plugin->storeTone(0, 1);
    h.plugin->storeTone(1, 2);
    CHECK(run(h) == std::vector<Call>{{Kind::UserTone, 0}, {Kind::UserTone, 1},
                                      {Kind::Program, 0, 65}, {Kind::Program, 1, 66}});
    CHECK(fake::userTone(0).v[0] == 1);
    CHECK(fake::userTone(1).v[0] == 2);
}

TEST_CASE("頼みごと: 頼む前の編集がホストから遅れて届いても、頼みごとが勝つ") {
    Host h;
    // 操作側と中核がそろい、番号と Alg、Brightness がこの値になる。
    const auto ends = [&](int number, int alg, int brightness) {
        h.process(64);
        h.plugin->syncTones();
        CHECK(isAgreed(h, 0));
        CHECK(fake::param(program(0)) == number);
        CHECK(fake::param(kAlg) == alg);
        CHECK(fake::param(kBrightness) == brightness);
        h.process(64);
        h.plugin->syncTones();
        CHECK(fake::param(program(0)) == number);
        CHECK(isAgreed(h, 0));
    };
    h.turn(kAlg, 7);
    h.process(64);
    SUBCASE("選んですぐ戻す") {
        h.plugin->pickTone(0, 64);
        h.plugin->restoreTone(0);
        h.param(0, program(0), 64);
        ends(0, 7, 0);
    }
    SUBCASE("選んですぐ登録する") {
        h.plugin->pickTone(0, 64);
        h.plugin->storeTone(0, 5);
        h.param(0, program(0), 64);
        ends(69, 4, 0);
    }
    SUBCASE("選んで、続けて 2 回登録する") {
        h.plugin->pickTone(0, 64);
        h.plugin->storeTone(0, 5);
        h.plugin->storeTone(0, 6);
        h.param(0, program(0), 64);
        ends(70, 4, 0);
    }
    SUBCASE("登録し、選び、また登録する") {
        h.plugin->storeTone(0, 5);
        h.plugin->pickTone(0, 64);
        h.plugin->storeTone(0, 6);
        h.param(0, program(0), 64);
        ends(70, 4, 0);
    }
    SUBCASE("つまみを動かしてすぐ登録する。途中の値の点が先にあってもよい") {
        h.param(0, kBrightness, 3);
        h.turn(kBrightness, 8);
        h.plugin->storeTone(0, 5);
        ends(69, 7, 0);
    }
    SUBCASE("手で直してすぐ、同じ番号を読み込み直す") {
        h.turn(kAlg, 6);
        h.plugin->pickTone(0, 0);
        ends(0, 4, 0);
    }
}

TEST_CASE("頼みごと: 頼んだ後の編集と、曲の中の点は、頼みごとより後に効く") {
    Host h;
    h.turn(kBrightness, 8);
    h.process(64);
    int number = 69;
    SUBCASE("頼んだ後に動かしたつまみ") {
        h.plugin->storeTone(0, 5);
        h.turn(kBrightness, 3);
    }
    SUBCASE("動かし、頼み、同じ値へまた動かす") {
        h.turn(kBrightness, 3);
        h.plugin->storeTone(0, 5);
        h.turn(kBrightness, 3);
    }
    SUBCASE("頼んだ後に選んだ音色") {
        h.plugin->pickTone(0, 64);
        h.plugin->storeTone(0, 5);
        h.plugin->pickTone(0, 64);
        h.param(0, program(0), 64);
        h.turn(kBrightness, 3);
        number = 64;
    }
    SUBCASE("曲の頭の音色変更と、位置のある点") {
        h.plugin->storeTone(0, 5);
        h.param(0, program(0), 70);
        h.param(20, kBrightness, 3);
        number = 70;
    }
    SUBCASE("曲の頭の音色変更が、もう済んだ頼みごとの前の値と同じでも") {
        h.plugin->pickTone(0, 64);
        h.plugin->storeTone(0, 5);
        h.process(64);
        h.plugin->syncTones();
        h.plugin->storeTone(0, 6);
        h.param(0, program(0), 64);
        h.param(20, kBrightness, 3);
        number = 64;
    }
    SUBCASE("位置のある点は、頼む前の値と同じでも") {
        h.turn(kBrightness, 3);
        h.plugin->storeTone(0, 5);
        h.param(20, kBrightness, 3);
    }
    SUBCASE("次のブロックからは、頼む前の値と同じでも") {
        h.turn(kBrightness, 3);
        h.plugin->storeTone(0, 5);
        h.process(64);
        h.param(0, kBrightness, 3);
    }
    h.process(64);
    h.plugin->syncTones();
    CHECK(fake::param(program(0)) == number);
    CHECK(fake::param(kBrightness) == 3);
}

TEST_CASE("頼みごと: 状態を読み込むと、まだ行われていないものは取り消す") {
    Host h;
    h.plugin->storeTone(0, 0);
    REQUIRE(load(*h.plugin, Bytes::header(1, 1).item(1100, 2)) == kResultOk);
    for (const Call& c : run(h)) CHECK(c.kind != Kind::Program);
    CHECK(fake::param(kAlg) == 2);
}

TEST_CASE("貼り付け: 1 つの組の編集として、42 個と Simple を書く。番号は変えない") {
    for (int track : {0, 2}) {
        CAPTURE(track);
        Host h;
        const std::size_t count = track == 2 ? 50 : 46;
        const ParamId alg = rpf::trackParam(track, TrackParam::Alg);
        const ParamId decay = rpf::trackParam(track, TrackParam::Decay);
        const ParamId slot4 = rpf::slotDetuneParam(3);
        h.set(program(track), 64);
        h.set(decay, 3);
        h.set(slot4, 11);
        rpf::Tone tone = rpf::kInitialTone;
        tone.v[rpf::kToneAlg] = 7;
        tone.v[rpf::toneIndex(3, OpParam::Dt)] = 1;  // -2
        tone.slotDetune[3] = -40;
        REQUIRE(h.plugin->pasteTone(track, rpf::toneToText(9, tone)));

        const auto& log = h.handler.log;
        REQUIRE(log.size() == 2 + 3 * count);
        CHECK(log.front() == "group");
        CHECK(log.back() == "ungroup");
        for (std::size_t i = 0; i < 3 * count; ++i) {
            CHECK(log[1 + i].rfind(i < count ? "begin" : i < 2 * count ? "perform" : "end", 0) == 0);
        }
        CHECK(h.plain(program(track)) == 64);
        CHECK(h.plain(alg) == 7);
        CHECK(h.plain(rpf::opParam(track, 3, OpParam::Dt)) == -2);
        CHECK(h.plain(decay) == 0);
        CHECK(h.plain(slot4) == (track == 2 ? -40 : 11));
        for (const auto& [id, value] : h.handler.edits) CHECK(value == h.plugin->getParamNormalized(id));
    }
}

TEST_CASE("貼り付け: 読めなければ false で、何も変えない") {
    Host h;
    h.set(kAlg, 7);
    const auto before = save(*h.plugin);
    CHECK_FALSE(h.plugin->pasteTone(0, "hello"));
    CHECK_FALSE(h.plugin->pasteTone(0, ""));
    CHECK(h.handler.log.empty());
    CHECK(save(*h.plugin) == before);
}

TEST_CASE("コピー: 今鳴る音を、番号つきの文字にする") {
    Host h;
    h.set(program(2), 65);
    h.set(rpf::trackParam(2, TrackParam::Brightness), 10);
    h.set(rpf::slotDetuneParam(0), -3);
    rpf::Tone expected = rpf::effectiveTone(rpf::kInitialTone, {10, 0, 0, 0});
    expected.slotDetune[0] = -3;
    CHECK(h.plugin->copyTone(2) == rpf::toneToText(65, expected));
    expected.slotDetune[0] = 0;
    CHECK(h.plugin->copyTone(0) == rpf::toneToText(0, rpf::kInitialTone));  // Slot Detune は Track 3 だけ
}

TEST_CASE("頼みごと: 鳴らしながら別スレッドから登録しても、最後に両方の値が合う") {
    Host h;
    std::atomic<bool> done{false};
    std::thread screen([&] {
        for (int i = 0; i < 2000; ++i) {
            h.edit(kAlg, i % 8);
            h.plugin->storeTone(0, i % 64);
            h.plugin->syncTones();
        }
        done = true;
    });
    int block = 0;
    while (!done) {
        if (++block % 3 == 0) h.param(0, program(1), 64 + block % 64);
        h.process(16);
    }
    screen.join();
    h.process(16);
    h.plugin->syncTones();
    CHECK(h.plain(program(0)) == 64 + 1999 % 64);
    CHECK(h.plain(kAlg) == 1999 % 8);
    CHECK(isAgreed(h, 0));
    CHECK(isAgreed(h, 1));
    for (int n = 0; n < 64; ++n) {
        const rpf::Tone tone = h.plugin->userTones()[static_cast<std::size_t>(n)];
        CHECK(std::memcmp(&fake::userTone(n), &tone, sizeof tone) == 0);
    }
}

TEST_CASE("受け渡し: 書きかけや読みかけの値を、どちらの側も混ぜて使わない") {
    rpf::ToneLink link;
    const auto toneOf = [](int v) {
        rpf::TrackTone t;
        t.number = v;
        t.values.fill(v);
        return t;
    };
    constexpr int kTimes = 20000;
    // たいていは読む途中で次が始まり、たまに読み終われる長さ
    const auto pause = [](int i) {
        const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds(i % 100 == 0 ? 1000 : i % 40);
        while (std::chrono::steady_clock::now() < until) {}
    };
    std::atomic<bool> done{false};
    SUBCASE("行き") {
        std::thread sender([&] {
            rpf::PluginState state{{}, rpf::initialUserTones()};
            for (int i = 0; i < kTimes; ++i) {
                state.values.fill(i % 2);
                link.load(state);
                pause(i);
            }
            done = true;
        });
        rpf::Synth synth;
        int mixed = 0, taken = 0;
        while (!done) {
            fake::calls().clear();
            link.receive(synth);
            const auto& calls = fake::calls();  // 音色は初めと同じなので、値だけが来る
            taken += calls.empty() ? 0 : 1;
            for (const Call& c : calls) mixed += c.x != calls.front().x;
        }
        sender.join();
        CHECK(taken > 10);
        CHECK(mixed == 0);
    }
    SUBCASE("帰り") {
        rpf::Synth synth;
        std::thread audio([&] {
            for (int i = 0; i < kTimes; ++i) {
                const rpf::TrackTone t = toneOf(1 + i % 2);
                fake::param(program(0)) = t.number;
                for (int n = 0; n < rpf::toneParamCount(0); ++n) {
                    fake::param(rpf::toneParam(0, n)) = t.values[static_cast<std::size_t>(n)];
                }
                link.publish(0, synth);
                pause(i);
            }
            done = true;
        });
        int mixed = 0, taken = 0;
        while (!done) {
            rpf::TrackTone t;
            if (!link.takeWritten(0, t)) continue;
            ++taken;
            const auto end = t.values.begin() + rpf::toneParamCount(0);
            mixed += !std::all_of(t.values.begin(), end, [&](double v) { return v == t.number; });
            for (int n = -1; n < rpf::toneParamCount(0); ++n) {
                link.changed(n < 0 ? program(0) : rpf::toneParam(0, n), t.number);
            }
        }
        audio.join();
        CHECK(taken > 10);
        CHECK(mixed == 0);
    }
}
