#include "poly.h"

#include <algorithm>
#include <random>
#include <vector>

#include "alloc_counter.h"
#include "doctest.h"
#include "held_notes.h"
#include "note_orders.h"

using rpf::HeldNotes;
using rpf::Poly;
using Action = rpf::Poly::Action;

namespace {

constexpr int C = 60, D = 62, E = 64, F = 65, G = 67, A = 69, B = 71;

using Ints = std::vector<int>;

struct Player {
    HeldNotes notes;
    Poly poly;
    Poly::Actions actions{};

    void step(const Position& events) {
        send(notes, events);
        notes.resolve();
        actions = poly.assign(notes);
    }

    // 声の順。押されていない声は -1。
    Ints voices() const {
        Ints v;
        for (int i = 0; i < Poly::kNumVoices; ++i) v.push_back(poly.isPressed(i) ? poly.pitch(i) : -1);
        return v;
    }
    Ints sounding() const {
        Ints v;
        for (int p : voices()) if (p >= 0) v.push_back(p);
        std::sort(v.begin(), v.end());
        return v;
    }
};

const Poly::Actions kNothing{Action::None, Action::None, Action::None};

// どの順で届いても、最後の位置で鳴る音が sounding になる。
void check(const Timeline& timeline, const Ints& sounding) {
    std::vector<Ints> first;
    forEachOrder(timeline, [&](const Timeline& shuffled) {
        Player p;
        std::vector<Ints> steps;
        for (const Position& position : shuffled) {
            p.step(position);
            steps.push_back(p.voices());
        }
        CHECK(p.sounding() == sounding);
        if (first.empty()) first = steps;
        CHECK(steps == first);  // どの声で鳴るかも変わらない
    });
}

}  // namespace

TEST_CASE("Poly: 和音の場面(DESIGN §3.4 の表)が、届く順によらない") {
    SUBCASE("C E G の後、同じ位置で G を離して A") {
        check({{on(C), on(E), on(G)}, {off(G), on(A)}}, {C, E, A});
    }
    SUBCASE("C E G の後、同じ位置で全部離して F A C") {
        check({{on(C), on(E), on(G)}, {off(C), off(E), off(G), on(F), on(A), on(C)}}, {C, F, A});
    }
    SUBCASE("C を伸ばしたまま E G から F A") {
        check({{on(C), on(E), on(G)}, {off(E), off(G), on(F), on(A)}}, {C, F, A});
    }
    SUBCASE("3 音押さえて 4 音め") {
        check({{on(C)}, {on(E)}, {on(G)}, {on(B)}}, {E, G, B});
    }
    SUBCASE("同じ位置に 4 音") { check({{on(C), on(E), on(G), on(B)}}, {E, G, B}); }
    SUBCASE("長さ 0 の音符") { check({{on(C)}, {on(E), off(E)}}, {C}); }
    SUBCASE("余分なオフの後のオン") { check({{on(C)}, {off(C)}, {off(C)}, {on(C)}}, {C}); }
    SUBCASE("C・G は押したまま、E から F") {
        check({{on(C), on(E), on(G)}, {off(E), on(F)}}, {C, F, G});
    }
}

TEST_CASE("Poly: 何も起きない位置では何も返さない") {
    Player p;
    CHECK(p.poly.pitch(0) == -1);
    CHECK_FALSE(p.poly.isPressed(0));
    p.step({});
    CHECK(p.actions == kNothing);
    p.step({on(C)});
    p.step({});
    CHECK(p.actions == kNothing);
    p.step({on(E), off(E)});
    CHECK(p.actions == kNothing);
    CHECK(p.voices() == Ints{C, -1, -1});
}

TEST_CASE("Poly: 低い音から番号の小さい声へ割り振り、始まった声と離された声を返す") {
    Player p;
    p.step({on(G, 30, 2), on(C, 40, 1)});
    CHECK(p.voices() == Ints{C, G, -1});
    CHECK(p.actions == Poly::Actions{Action::Start, Action::Start, Action::None});
    CHECK(p.notes.velocity(p.poly.pitch(1)) == 30);
    CHECK(p.notes.source(p.poly.pitch(1)) == 2);

    p.step({off(C)});
    CHECK(p.actions == Poly::Actions{Action::Release, Action::None, Action::None});
    CHECK_FALSE(p.poly.isPressed(0));
    CHECK(p.poly.pitch(0) == C);  // 余韻の音程は残る
    p.step({});
    CHECK(p.actions == kNothing);
}

TEST_CASE("Poly: 離した声を同じ位置で使い直す時は、始まりだけを返す") {
    forEachOrder({{on(C), on(E), on(G)}, {off(E), on(F)}}, [](const Timeline& t) {
        Player p;
        for (const Position& position : t) p.step(position);
        CHECK(p.actions == Poly::Actions{Action::None, Action::Start, Action::None});
    });
    // 空いた声があっても、使われなかった声は離されたまま返す
    forEachOrder({{on(C), on(E)}, {off(C), off(E), on(F)}}, [](const Timeline& t) {
        Player p;
        for (const Position& position : t) p.step(position);
        CHECK(p.actions == Poly::Actions{Action::Release, Action::Release, Action::Start});
        CHECK(p.voices() == Ints{-1, -1, F});
    });
}

TEST_CASE("Poly: 同じ音程は同じ声で鳴らし直す") {
    SUBCASE("押したまま、もう 1 回") {
        Player p;
        p.step({on(C), on(E)});
        p.step({on(C)});
        CHECK(p.voices() == Ints{C, E, -1});
        CHECK(p.actions == Poly::Actions{Action::Start, Action::None, Action::None});
        p.step({off(C)});
        CHECK(p.actions == kNothing);
        p.step({off(C)});
        CHECK(p.actions == Poly::Actions{Action::Release, Action::None, Action::None});
    }
    SUBCASE("オフとオンが同じ位置") {
        forEachOrder({{on(C), on(E)}, {off(E), on(E)}}, [](const Timeline& t) {
            Player p;
            for (const Position& position : t) p.step(position);
            CHECK(p.voices() == Ints{C, E, -1});
            CHECK(p.actions == Poly::Actions{Action::None, Action::Start, Action::None});
        });
    }
    SUBCASE("離した後の余韻の声。使っていない声より先に選ぶ") {
        Player p;
        p.step({on(C)});
        p.step({off(C)});
        p.step({on(C)});
        CHECK(p.voices() == Ints{C, -1, -1});
    }
    SUBCASE("鳴らし直した音は新しい音として数える") {
        Player p;
        p.step({on(C)});
        p.step({on(E)});
        p.step({on(G)});
        p.step({on(C)});
        p.step({on(B)});
        CHECK(p.voices() == Ints{C, B, G});
    }
}

TEST_CASE("Poly: 空いている声は、使っていない声、離したのが古い声の順に選ぶ") {
    Player p;
    p.step({on(C)});
    p.step({off(C)});
    p.step({on(D)});
    CHECK(p.voices() == Ints{-1, D, -1});
    p.step({on(E)});
    CHECK(p.voices() == Ints{-1, D, E});
    p.step({off(E)});
    p.step({off(D)});
    // 離した順は C、E、D
    p.step({on(F)});
    CHECK(p.voices() == Ints{F, -1, -1});
    p.step({on(G)});
    CHECK(p.voices() == Ints{F, -1, G});
    p.step({on(A)});
    CHECK(p.voices() == Ints{F, A, G});
}

TEST_CASE("Poly: 止められた音には戻らず、押し直した音は前のオフで切れない") {
    Player p;
    p.step({on(C)});
    p.step({on(E)});
    p.step({on(G)});
    p.step({on(B)});  // C が止まる
    CHECK(p.voices() == Ints{B, E, G});
    p.step({off(B)});
    CHECK(p.sounding() == Ints{E, G});
    p.step({on(C)});
    CHECK(p.sounding() == Ints{C, E, G});
    p.step({off(C)});  // 最初の C のオフ
    CHECK(p.sounding() == Ints{C, E, G});
    p.step({off(C)});
    CHECK(p.sounding() == Ints{E, G});
}

TEST_CASE("Poly: 同じ位置に空きより多く来たら、低い順に割り振り、あふれた分だけ古い音を止める") {
    forEachOrder({{on(C)}, {on(E)}, {on(G), on(A), on(B)}}, [](const Timeline& t) {
        Player p;
        for (const Position& position : t) p.step(position);
        CHECK(p.voices() == Ints{A, B, G});
        CHECK(p.actions == Poly::Actions{Action::Start, Action::Start, Action::Start});
    });
}

TEST_CASE("Poly: clear で、どの声も使っていない状態に戻る") {
    Player p;
    p.step({on(C), on(E), on(G)});
    p.step({off(C), off(G)});
    p.notes.clear();
    p.poly.clear();
    for (int i = 0; i < Poly::kNumVoices; ++i) {
        CHECK(p.poly.pitch(i) == -1);
        CHECK_FALSE(p.poly.isPressed(i));
    }
    p.step({});
    CHECK(p.actions == kNothing);
    p.step({on(G)});  // 前に G を鳴らした声 3 ではなく、声 1
    CHECK(p.voices() == Ints{G, -1, -1});
}

TEST_CASE("Poly: 割り振りの後は、鳴らし直した音として受け口に印が付く") {
    Player p;
    p.step({on(C)});
    CHECK_FALSE(p.notes.isAllFresh());
}

TEST_CASE("Poly: 乱数の場面で、届く順を変えても同じ声で鳴り、決まりを守る") {
    std::mt19937 rng(34);
    int differences = 0, broken = 0;
    for (int scene = 0; scene < 200; ++scene) {
        const Timeline timeline = randomTimeline(rng, 40, 8, 7);
        Player players[4];
        for (const Position& position : timeline) {
            const Player before = players[0];
            for (Player& p : players) {
                Position shuffled = position;
                std::shuffle(shuffled.begin(), shuffled.end(), rng);
                p.step(shuffled);
                if (p.voices() != players[0].voices() || p.actions != players[0].actions) ++differences;
            }

            const Player& p = players[0];
            int newNotes = 0, starts = 0, pressed = 0;
            for (int pitch = 0; pitch < HeldNotes::kNumPitches; ++pitch) newNotes += p.notes.isNew(pitch);
            for (int i = 0; i < Poly::kNumVoices; ++i) {
                const Action action = p.actions[static_cast<std::size_t>(i)];
                const bool started = action == Action::Start;
                starts += started;
                pressed += p.poly.isPressed(i);
                // 押されている声 = その音が押さえられている声。始まるのは新しい音だけ
                if (p.poly.isPressed(i) && !p.notes.contains(p.poly.pitch(i))) ++broken;
                if (started && !(p.poly.isPressed(i) && p.notes.isNew(p.poly.pitch(i)))) ++broken;
                if (!started && p.poly.pitch(i) != before.poly.pitch(i)) ++broken;
                if ((action == Action::Release) !=
                    (!started && before.poly.isPressed(i) && !p.poly.isPressed(i))) ++broken;
                for (int j = 0; j < i; ++j) {
                    if (p.poly.pitch(i) >= 0 && p.poly.pitch(i) == p.poly.pitch(j)) ++broken;
                }
            }
            // 新しい音は、声の数まで必ず鳴る
            if (starts != std::min(newNotes, Poly::kNumVoices)) ++broken;
            // 空いている声があるのに、押されている音を止めない
            int stolen = 0;
            for (int i = 0; i < Poly::kNumVoices; ++i) {
                const int old = before.poly.pitch(i);
                if (before.poly.isPressed(i) && p.notes.contains(old) && p.poly.pitch(i) != old) ++stolen;
            }
            if (stolen > 0 && pressed < Poly::kNumVoices) ++broken;
        }
    }
    CHECK(differences == 0);
    CHECK(broken == 0);
}

TEST_CASE("Poly: メモリを確保しない") {
    HeldNotes notes;
    Poly poly;
    const long before = allocationCount();
    for (int p = 0; p < 128; ++p) notes.noteOn(p, 100, 0);
    notes.resolve();
    poly.assign(notes);
    for (int p = 0; p < 128; ++p) notes.noteOff(p);
    notes.resolve();
    poly.assign(notes);
    CHECK(allocationCount() == before);
}
