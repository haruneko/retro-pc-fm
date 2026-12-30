#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <vector>

#include "doctest.h"
#include "held_notes.h"
#include "stepper.h"

using rpf::HeldNotes;
using rpf::NoteGroup;
using rpf::Stepper;
using Order = rpf::ArpOrder;

namespace {

// 押した順、離した順がそのまま位置の順になるよう、1 つずつ解く。
struct Notes : HeldNotes {
    void press(int pitch) { noteOn(pitch, 100, 0); resolve(); }
    void release(int pitch) { noteOff(pitch); resolve(); }
};

struct Player {
    Notes notes;
    Stepper stepper;
    Order order = Order::LowFirst;
    double interval = 10.0;
    std::int64_t now = 0;
    std::vector<std::int64_t> switches;  // 切り替えたサンプル位置
    std::vector<int> pitches;            // 区間ごとの音

    explicit Player(std::initializer_list<int> on, Order o = Order::LowFirst, double len = 10.0)
        : order(o), interval(len) {
        for (int p : on) notes.press(p);
        notes.markStruck();
        stepper.start(notes, order, interval);
        pitches.push_back(stepper.pitch());
    }

    void run(std::int64_t samples) {
        for (std::int64_t i = 0; i < samples; ++i) {
            if (stepper.due()) {
                stepper.advance(notes, order, interval);
                switches.push_back(now);
                pitches.push_back(stepper.pitch());
            }
            stepper.tick();
            ++now;
        }
    }
};

using Pitches = std::vector<int>;
using Positions = std::vector<std::int64_t>;

}  // namespace

TEST_CASE("区間の長さ: 時間指定") {
    CHECK(rpf::intervalFromMs(20.0, 48000.0) == doctest::Approx(960.0).epsilon(1e-12));
    CHECK(rpf::intervalFromMs(1.0, 44100.0) == doctest::Approx(44.1).epsilon(1e-12));
    CHECK(rpf::intervalFromMs(200.0, 96000.0) == doctest::Approx(19200.0).epsilon(1e-12));
}

TEST_CASE("区間の長さ: テンポ同期") {
    // 120 BPM、48 kHz の四分音符は 24000 サンプル
    const double divisors[] = {8, 12, 16, 24, 32, 48, 64, 96};
    const double at120[] = {3000, 2000, 1500, 1000, 750, 500, 375, 250};
    for (int i = 0; i < 8; ++i) {
        const double ratio = 1.0 / divisors[i];
        CHECK(rpf::intervalFromTempo(ratio, 120.0, 48000.0) ==
              doctest::Approx(at120[i]).epsilon(1e-12));
        CHECK(rpf::intervalFromTempo(ratio, 60.0, 48000.0) ==
              doctest::Approx(at120[i] * 2.0).epsilon(1e-12));
        CHECK(rpf::intervalFromTempo(ratio, 180.0, 48000.0) ==
              doctest::Approx(at120[i] / 1.5).epsilon(1e-12));
    }
}

TEST_CASE("区間の長さ: 最小 1、非数でも 1") {
    CHECK(rpf::intervalFromMs(0.0, 48000.0) == 1.0);
    CHECK(rpf::intervalFromMs(-5.0, 48000.0) == 1.0);
    CHECK(rpf::intervalFromMs(std::nan(""), 48000.0) == 1.0);
    CHECK(rpf::intervalFromTempo(1.0 / 96.0, 1e9, 48000.0) == 1.0);
}

TEST_CASE("Stepper: 低い音から順に回り、一巡して先頭へ戻る") {
    Player p({67, 60, 64});
    p.run(41);
    CHECK(p.pitches == Pitches{60, 64, 67, 60, 64});
    CHECK(p.switches == Positions{10, 20, 30, 40});
}

TEST_CASE("Stepper: 押した順に回り、再打鍵で順番が動かない") {
    Player p({67, 60, 64}, Order::PressOrder);
    p.run(15);
    p.notes.press(67);
    p.run(36);
    CHECK(p.pitches == Pitches{67, 60, 64, 67, 60, 64});
}

TEST_CASE("Stepper: 1 音だけなら同じ音のまま時計だけ回り、増えた音は次の区切りで入る") {
    Player p({60});
    p.run(25);
    p.notes.press(72);
    p.run(16);
    CHECK(p.pitches == Pitches{60, 60, 60, 72, 60});
    CHECK(p.switches == Positions{10, 20, 30, 40});
}

TEST_CASE("Stepper: 128 音すべてで一巡する") {
    for (Order order : {Order::LowFirst, Order::PressOrder}) {
        Player p({}, order, 1.0);
        for (int i = 127; i >= 0; --i) p.notes.press(i);
        p.stepper.start(p.notes, order, 1.0);
        p.pitches = {p.stepper.pitch()};
        p.run(129);
        REQUIRE(p.pitches.size() == 129);
        for (int i = 0; i < 129; ++i) {
            const int n = i % 128;
            CHECK(p.pitches[static_cast<std::size_t>(i)] ==
                  (order == Order::LowFirst ? n : 127 - n));
        }
    }
}

TEST_CASE("Stepper: 和音が途中で変わっても今の区間は守り、続きの位置から新しい並びを回る") {
    SUBCASE("今の音より低い音と高い音を足す") {
        Player p({60, 67});
        p.run(5);
        p.notes.press(55);
        p.notes.press(64);
        CHECK(p.stepper.pitch() == 60);
        p.run(46);
        CHECK(p.pitches == Pitches{60, 64, 67, 55, 60, 64});
        CHECK(p.switches == Positions{10, 20, 30, 40, 50});
    }
    SUBCASE("鳴っている音を離しても区間の終わりまで鳴り、離した音の次へ進む") {
        Player p({60, 64, 67});
        p.run(15);
        p.notes.release(64);
        p.run(4);
        CHECK(p.stepper.pitch() == 64);
        p.run(12);
        CHECK(p.pitches == Pitches{60, 64, 67, 60});
        CHECK(p.switches == Positions{10, 20, 30});
    }
    SUBCASE("押した順で、鳴っている音を離す") {
        Player p({67, 60, 64}, Order::PressOrder);
        p.run(15);
        p.notes.release(60);
        p.run(16);
        CHECK(p.pitches == Pitches{67, 60, 64, 67});
    }
    SUBCASE("押した順で、鳴っている音を離して押し直すと最後尾へ回る") {
        Player p({67, 60, 64}, Order::PressOrder);
        p.run(5);
        p.notes.release(67);
        p.notes.press(67);
        p.run(36);
        CHECK(p.pitches == Pitches{67, 60, 64, 67, 60});
    }
    SUBCASE("最後の音を離すと先頭へ戻る") {
        Player p({60, 64, 67});
        p.run(25);
        p.notes.release(67);
        p.run(6);
        CHECK(p.pitches == Pitches{60, 64, 67, 60});
    }
}

TEST_CASE("Stepper: 順番の設定は次の切り替えから、今の音の続きで効く") {
    Player p({67, 60, 64});
    p.run(15);  // 64 が鳴っている。押した順では最後
    p.order = Order::PressOrder;
    CHECK(p.stepper.pitch() == 64);
    p.run(26);
    CHECK(p.pitches == Pitches{60, 64, 67, 60, 64});

    Player q({67, 60, 64}, Order::PressOrder);
    q.run(5);  // 67 が鳴っている。低い音からでは最後
    q.order = Order::LowFirst;
    q.run(26);
    CHECK(q.pitches == Pitches{67, 60, 64, 67});
}

TEST_CASE("Stepper: 長さの変更は次の区間から効く") {
    Player p({60, 64});
    p.run(5);
    p.interval = 3.0;
    p.run(9);
    p.interval = 20.0;
    p.run(23);
    CHECK(p.switches == Positions{10, 13, 16, 36});
}

TEST_CASE("Stepper: start で先頭と時計 0 に戻る") {
    Player p({60, 64});
    p.run(17);
    CHECK(p.stepper.pitch() == 64);
    p.stepper.start(p.notes, p.order, p.interval);
    CHECK(p.stepper.pitch() == 60);
    p.switches.clear();
    p.run(11);
    CHECK(p.switches == Positions{27});
}

TEST_CASE("Stepper: 集合が空なら音は変わらない") {
    Player p({60});
    p.notes.release(60);
    p.run(25);
    CHECK(p.pitches == Pitches{60, 60, 60});
}

TEST_CASE("Stepper: 切り替え位置が期待サンプルと一致する(1 / 20 / 200 ms)") {
    struct Case { double ms, rate; std::int64_t samples; };
    for (const Case& c : {Case{1, 48000, 48}, Case{20, 48000, 960}, Case{200, 48000, 9600},
                          Case{20, 44100, 882}, Case{200, 44100, 8820}, Case{1, 96000, 96}}) {
        Player p({60, 64}, Order::LowFirst, rpf::intervalFromMs(c.ms, c.rate));
        p.run(c.samples * 5 + 1);
        CHECK(p.switches == Positions{c.samples, c.samples * 2, c.samples * 3, c.samples * 4,
                                      c.samples * 5});
    }
    Player p({60, 64}, Order::LowFirst, rpf::intervalFromMs(1.0, 44100.0));
    p.run(222);
    CHECK(p.switches == Positions{45, 89, 133, 177, 221});
}

TEST_CASE("Stepper: 端数のある長さで 1 万区間後もずれが 1 サンプル以内") {
    for (double interval : {44.1, 1.0 + 1.0 / 3.0, rpf::intervalFromTempo(1.0 / 96, 133.7, 44100.0)}) {
        Player p({60, 64}, Order::LowFirst, interval);
        p.run(static_cast<std::int64_t>(interval * 10000.0) + 2);
        REQUIRE(p.switches.size() >= 10000);
        double worst = 0.0;
        for (std::size_t i = 0; i < 10000; ++i) {
            const double ideal = interval * static_cast<double>(i + 1);
            worst = std::fmax(worst, std::fabs(static_cast<double>(p.switches[i]) - ideal));
        }
        CHECK(worst <= 1.0);
    }
}

TEST_CASE("Stepper: 区切りがちょうどサンプル上に来る時、丸め誤差で 1 サンプル遅れない(44.1 サンプル、10 万区間)") {
    Notes notes;
    notes.press(60);
    Stepper s;
    s.start(notes, Order::LowFirst, 44.1);
    int wrong = 0;
    std::int64_t k = 0;
    for (std::int64_t n = 1; n <= 100000; ++n) {
        while (!s.due()) {
            s.tick();
            ++k;
        }
        if (k != (n * 441 + 9) / 10) ++wrong;  // 44.1 × n の切り上げ
        s.advance(notes, Order::LowFirst, 44.1);
    }
    CHECK(wrong == 0);
}

TEST_CASE("Stepper: 同じ位置に届いた和音は、どちらの順番でも低い音から回る") {
    for (Order order : {Order::LowFirst, Order::PressOrder}) {
        Player p({}, order);
        for (int pitch : {67, 60, 64}) p.notes.noteOn(pitch, 100, 0);
        p.notes.resolve();
        p.stepper.start(p.notes, order, p.interval);
        p.pitches = {p.stepper.pitch()};
        p.run(31);
        CHECK(p.pitches == Pitches{60, 64, 67, 60});
    }
}

TEST_CASE("Stepper: 離す直前の集まりの写しに替えても、同じ時計と同じ並びで回り続ける") {
    for (Order order : {Order::LowFirst, Order::PressOrder}) {
        Player held({67, 60, 64}, order);
        held.run(61);

        Player p({67, 60, 64}, order);
        p.run(15);
        for (int pitch : {60, 64, 67}) p.notes.noteOff(pitch);
        p.notes.resolve();
        REQUIRE(p.notes.empty());
        const NoteGroup group = p.notes.groupBeforeResolve();
        for (; p.now < 61; ++p.now) {
            if (p.stepper.due()) {
                p.stepper.advance(group, order, p.interval);
                p.switches.push_back(p.now);
                p.pitches.push_back(p.stepper.pitch());
            }
            p.stepper.tick();
        }
        CHECK(p.pitches == held.pitches);
        CHECK(p.switches == held.switches);
    }
}

TEST_CASE("Stepper: 「入っているか」と「押した番号」があれば、どの型の集まりでも回せる") {
    struct Pair {
        bool contains(int pitch) const { return pitch == 0 || pitch == 127; }
        std::uint64_t seq(int pitch) const { return pitch == 0 ? 9 : 4; }
    };
    Stepper s;
    s.start(Pair{}, Order::PressOrder, 1.0);
    CHECK(s.pitch() == 127);
    s.advance(Pair{}, Order::PressOrder, 1.0);
    CHECK(s.pitch() == 0);
    s.advance(Pair{}, Order::PressOrder, 1.0);
    CHECK(s.pitch() == 127);
    s.start(Pair{}, Order::LowFirst, 1.0);
    CHECK(s.pitch() == 0);
}
