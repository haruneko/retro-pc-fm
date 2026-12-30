#include "held_notes.h"

#include <algorithm>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "alloc_counter.h"
#include "doctest.h"
#include "note_orders.h"

using rpf::HeldNotes;
using rpf::NoteGroup;

namespace {

// 外から見える状態の全部。
struct Snapshot {
    std::vector<int> held, fresh;
    std::vector<std::uint64_t> seqs;
    std::vector<int> velocities, sources;
    int highestNew, maxVelocity;
    bool empty, allFresh;

    bool operator==(const Snapshot& o) const {
        return held == o.held && fresh == o.fresh && seqs == o.seqs && velocities == o.velocities &&
               sources == o.sources && highestNew == o.highestNew && maxVelocity == o.maxVelocity &&
               empty == o.empty && allFresh == o.allFresh;
    }
};

Snapshot snapshot(const HeldNotes& n) {
    Snapshot s{};
    for (int p = 0; p < HeldNotes::kNumPitches; ++p) {
        if (n.isNew(p)) s.fresh.push_back(p);
        if (!n.contains(p)) continue;
        s.held.push_back(p);
        s.seqs.push_back(n.seq(p));
        s.velocities.push_back(n.velocity(p));
        s.sources.push_back(n.source(p));
    }
    s.highestNew = n.highestNew();
    s.maxVelocity = n.maxVelocity();
    s.empty = n.empty();
    s.allFresh = n.isAllFresh();
    return s;
}

std::vector<int> heldPitches(const HeldNotes& n) { return snapshot(n).held; }

void at(HeldNotes& n, const Position& events) {
    send(n, events);
    n.resolve();
}

// §3.3 の 1 トラック 1 音。位置ごとに鳴っている音程(無音は -1)と、鳴らし直したベロシティ。
struct Mono {
    HeldNotes notes;
    int current = -1;
    std::vector<int> sounding;
    std::vector<int> strikes;

    void step(const Position& events) {
        at(notes, events);
        if (notes.highestNew() >= 0) {
            current = notes.highestNew();
            strikes.push_back(notes.velocity(current));
            notes.markStruck();
        }
        sounding.push_back(notes.contains(current) ? current : -1);
    }
};

// §3.7 の高速切り替え。位置ごとの和音と、鳴らし直した位置とベロシティ。
struct Chord {
    HeldNotes notes;
    std::vector<std::vector<int>> chords;
    std::vector<int> strikes;  // 位置ごと。鳴らし直しが無ければ 0

    void step(const Position& events) {
        at(notes, events);
        const bool strike = notes.isAllFresh();
        strikes.push_back(strike ? notes.maxVelocity() : 0);
        if (strike) notes.markStruck();
        chords.push_back(heldPitches(notes));
    }
};

using Ints = std::vector<int>;

void checkMono(const Timeline& timeline, const Ints& sounding, std::size_t strikes) {
    forEachOrder(timeline, [&](const Timeline& shuffled) {
        Mono m;
        for (const Position& p : shuffled) m.step(p);
        CHECK(m.sounding == sounding);
        CHECK(m.strikes.size() == strikes);
    });
}

// 押した 1 回ずつを列で覚える素朴な写し。数で持つ実装と突き合わせる。
struct NaiveNotes {
    struct Press { int pitch; bool old; };
    std::vector<Press> presses;  // 古い順
    struct Info { std::uint64_t seq = 0, lastSeq = 0; int velocity = 0, source = 0; };
    std::vector<Info> info = std::vector<Info>(128);
    std::uint64_t nextSeq = 1;

    int count(int pitch) const {
        return static_cast<int>(std::count_if(presses.begin(), presses.end(),
                                              [&](const Press& p) { return p.pitch == pitch; }));
    }

    Snapshot step(const Position& events) {
        Snapshot s{};
        s.highestNew = -1;
        for (int pitch = 0; pitch < 128; ++pitch) {
            int ons = 0, offs = 0, velocity = 0, source = 99;
            for (const NoteEvent& e : events) {
                if (e.pitch != pitch) continue;
                if (!e.isOn) { ++offs; continue; }
                ++ons;
                velocity = std::max(velocity, e.velocity);
                source = std::min(source, e.source);
            }
            for (; offs > 0; --offs) {
                const auto oldest = std::find_if(presses.begin(), presses.end(),
                                                 [&](const Press& p) { return p.pitch == pitch; });
                if (oldest == presses.end()) break;
                presses.erase(oldest);
            }
            if (ons <= offs) continue;
            Info& i = info[static_cast<std::size_t>(pitch)];
            i.lastSeq = nextSeq++;
            if (count(pitch) == 0) i.seq = i.lastSeq;
            for (int n = ons - offs; n > 0; --n) presses.push_back({pitch, false});
            i.velocity = velocity;
            i.source = source;
            s.fresh.push_back(pitch);
            s.highestNew = pitch;
        }
        for (int pitch = 0; pitch < 128; ++pitch) {
            if (count(pitch) == 0) continue;
            const Info& i = info[static_cast<std::size_t>(pitch)];
            s.held.push_back(pitch);
            s.seqs.push_back(i.seq);
            s.velocities.push_back(i.velocity);
            s.sources.push_back(i.source);
            s.maxVelocity = std::max(s.maxVelocity, i.velocity);
        }
        s.empty = presses.empty();
        s.allFresh = !presses.empty() && std::none_of(presses.begin(), presses.end(),
                                                      [](const Press& p) { return p.old; });
        return s;
    }
    void markStruck() {
        for (Press& p : presses) p.old = true;
    }
    void orderByLastPress() {
        for (const Press& p : presses) {
            Info& i = info[static_cast<std::size_t>(p.pitch)];
            i.seq = i.lastSeq;
        }
    }
};

}  // namespace

TEST_CASE("HeldNotes: 押すと入り、離すと消える。解くまでは変わらない") {
    HeldNotes n;
    CHECK(n.empty());
    CHECK_FALSE(n.hasPending());
    n.noteOn(60, 100, 2);
    CHECK(n.hasPending());
    CHECK(n.empty());
    CHECK(n.resolve());
    CHECK_FALSE(n.hasPending());
    CHECK(n.contains(60));
    CHECK_FALSE(n.contains(61));
    CHECK(n.velocity(60) == 100);
    CHECK(n.source(60) == 2);
    n.noteOff(60);
    CHECK(n.contains(60));
    CHECK(n.resolve());
    CHECK(n.empty());
}

TEST_CASE("HeldNotes: 新しく押された音程は、その位置の間だけ") {
    HeldNotes n;
    CHECK(n.highestNew() == -1);
    at(n, {on(60), on(64)});
    CHECK(n.isNew(60));
    CHECK(n.isNew(64));
    CHECK(n.highestNew() == 64);
    n.markStruck();
    CHECK(n.highestNew() == 64);  // 鳴らし直した後もベロシティを引ける
    CHECK_FALSE(n.resolve());     // 何も届いていない位置
    CHECK(n.highestNew() == -1);
    CHECK_FALSE(n.isNew(64));
    CHECK(n.contains(64));
}

TEST_CASE("HeldNotes: 同じ音程の重なりは数で持ち、全部離されたら消える") {
    HeldNotes n;
    at(n, {on(60)});
    at(n, {on(60)});
    at(n, {off(60)});
    CHECK(n.contains(60));
    at(n, {off(60)});
    CHECK(n.empty());

    // 同じ位置に重なっても数える
    at(n, {on(60), on(60), on(60)});
    at(n, {off(60), off(60)});
    CHECK(n.contains(60));
    at(n, {off(60)});
    CHECK(n.empty());
}

TEST_CASE("HeldNotes: 押されていない音のオフは捨て、後の数を狂わせない") {
    HeldNotes n;
    at(n, {off(60), off(60)});
    CHECK(n.empty());
    at(n, {on(60)});
    CHECK(n.contains(60));
    at(n, {off(60), off(60), off(60)});
    CHECK(n.empty());
    at(n, {on(60)});
    CHECK(n.contains(60));
}

TEST_CASE("HeldNotes: 範囲外の音程は無視し、128 音すべて入る") {
    HeldNotes n;
    for (int p : {-1, 128, -2147483647, 2147483647}) {
        n.noteOn(p, 100, 0);
        n.noteOff(p);
        CHECK_FALSE(n.contains(p));
        CHECK_FALSE(n.isNew(p));
        CHECK(n.seq(p) == 0);
        CHECK(n.velocity(p) == 0);
        CHECK(n.source(p) == 0);
    }
    CHECK_FALSE(n.hasPending());
    for (int p = 0; p < 128; ++p) n.noteOn(p, 1 + p % 127, 0);
    n.resolve();
    CHECK(heldPitches(n).size() == 128);
    CHECK(n.highestNew() == 127);
    for (int p = 0; p < 128; ++p) n.noteOff(p);
    n.resolve();
    CHECK(n.empty());
}

TEST_CASE("HeldNotes: 長さ 0 の音符は無かったものとして扱う") {
    forEachOrder({{on(60)}, {on(64, 90), off(64)}}, [](const Timeline& t) {
        HeldNotes n;
        for (const Position& p : t) at(n, p);
        CHECK(heldPitches(n) == Ints{60});
        CHECK(n.highestNew() == -1);
    });
    // 2 回押して 1 回だけ離した時は、1 つ残る。ベロシティは一番大きい値
    forEachOrder({{on(64, 90), on(64, 40), off(64)}}, [](const Timeline& t) {
        HeldNotes n;
        at(n, t[0]);
        CHECK(n.velocity(64) == 90);
        at(n, {off(64)});
        CHECK(n.empty());
    });
    // 余ったオフは、後の位置のオンを消さない
    HeldNotes n;
    at(n, {on(60), off(60), off(60)});
    at(n, {on(60)});
    CHECK(n.contains(60));
}

TEST_CASE("HeldNotes: オフは、同じ位置のオンより先に、前から押されている分へ当てる") {
    forEachOrder({{on(60, 50, 1)}, {off(60), on(60, 80, 3)}}, [](const Timeline& t) {
        HeldNotes n;
        at(n, t[0]);
        const std::uint64_t before = n.seq(60);
        n.markStruck();
        at(n, t[1]);
        CHECK(n.isNew(60));
        CHECK(n.isAllFresh());
        CHECK(n.seq(60) > before);
        CHECK(n.velocity(60) == 80);
        CHECK(n.source(60) == 3);
        at(n, {off(60)});
        CHECK(n.empty());
    });
}

TEST_CASE("HeldNotes: 同じ位置に同じ音程が重なったら、ベロシティは最大、source は最小") {
    forEachOrder({{on(60, 30, 2), on(60, 110, 3), on(60, 70, 1)}}, [](const Timeline& t) {
        HeldNotes n;
        at(n, t[0]);
        CHECK(n.velocity(60) == 110);
        CHECK(n.source(60) == 1);
        // 前の位置の値は混ざらない
        at(n, {on(60, 20, 3)});
        CHECK(n.velocity(60) == 20);
        CHECK(n.source(60) == 3);
    });
}

TEST_CASE("HeldNotes: 押した番号は、同じ位置なら低い順、続いている音の打ち直しでは動かない") {
    forEachOrder({{on(67), on(60), on(64)}}, [](const Timeline& t) {
        HeldNotes n;
        at(n, t[0]);
        CHECK(n.seq(60) < n.seq(64));
        CHECK(n.seq(64) < n.seq(67));
        n.markStruck();

        const std::uint64_t before = n.seq(60);
        at(n, {on(60)});
        CHECK(n.seq(60) == before);
        at(n, {off(60)});
        CHECK(n.seq(60) == before);
        // 全部離してから押すと後ろになる
        at(n, {off(60)});
        at(n, {on(60)});
        CHECK(n.seq(60) > n.seq(67));
    });
}

TEST_CASE("HeldNotes: 重ね打ちでは、鳴らし直しの前でも、先の方を離しても、押した番号は動かない") {
    forEachOrder({{on(60), on(64), on(67)}, {on(60)}, {off(60)}}, [](const Timeline& t) {
        for (bool struck : {false, true}) {
            HeldNotes n;
            at(n, t[0]);
            if (struck) n.markStruck();
            const std::uint64_t before = n.seq(60);
            at(n, t[1]);
            CHECK(n.seq(60) == before);
            at(n, t[2]);
            CHECK(n.seq(60) == before);
        }
    });
}

TEST_CASE("HeldNotes: 押した番号を、一番新しく押した時のものに替えられる") {
    HeldNotes n;
    at(n, {on(60), on(64), on(67)});
    n.markStruck();
    at(n, {on(65)});
    at(n, {on(69)});
    at(n, {on(60)});
    CHECK(n.seq(60) < n.seq(65));
    at(n, {off(60), off(64), off(67)});
    CHECK(n.seq(60) < n.seq(65));  // 離しただけでは動かない
    n.orderByLastPress();
    CHECK(n.seq(65) < n.seq(69));
    CHECK(n.seq(69) < n.seq(60));
    n.markStruck();
    CHECK(n.seq(69) < n.seq(60));
}

TEST_CASE("HeldNotes: 前に鳴らし直した時からの音が無くなり、新しい音だけになったかの判定") {
    HeldNotes n;
    CHECK_FALSE(n.isAllFresh());  // 空
    at(n, {on(60), on(64)});
    CHECK(n.isAllFresh());
    n.markStruck();
    CHECK_FALSE(n.isAllFresh());

    SUBCASE("足しただけでは偽。前の音が全部離れた所で真") {
        at(n, {on(62)});
        CHECK_FALSE(n.isAllFresh());
        at(n, {off(60)});
        CHECK_FALSE(n.isAllFresh());
        at(n, {off(64)});
        CHECK(n.isAllFresh());
    }
    SUBCASE("全部離しただけでは偽") {
        at(n, {off(60), off(64)});
        CHECK_FALSE(n.isAllFresh());
    }
    SUBCASE("同じ音程を 1 回重ねて、古い方を離す") {
        at(n, {on(60), off(64)});
        CHECK_FALSE(n.isAllFresh());
        at(n, {off(60)});
        CHECK(n.isAllFresh());
    }
}

TEST_CASE("HeldNotes: 空になった位置で、空になる直前の集まりを写せる") {
    HeldNotes n;
    at(n, {on(67)});
    at(n, {on(60)});
    at(n, {on(64)});
    at(n, {off(64)});
    const std::uint64_t seq60 = n.seq(60), seq67 = n.seq(67);
    // 長さ 0 の音符が混ざっても、写しには入らない
    at(n, {off(60), on(72), off(67), off(72)});
    CHECK(n.empty());
    const NoteGroup g = n.groupBeforeResolve();
    for (int p = 0; p < 128; ++p) CHECK(g.contains(p) == (p == 60 || p == 67));
    CHECK(g.seq(60) == seq60);
    CHECK(g.seq(67) == seq67);
    CHECK_FALSE(g.contains(-1));
    CHECK_FALSE(g.contains(128));
    CHECK(g.seq(-1) == 0);

    // 写しは、後のノートで変わらない
    at(n, {on(60), on(61)});
    CHECK(g.seq(60) == seq60);
    CHECK_FALSE(g.contains(61));
}

TEST_CASE("HeldNotes: clear は押さえている音と未処理を消す") {
    HeldNotes n;
    at(n, {on(60), on(64)});
    n.markStruck();
    send(n, {on(67), off(60)});
    n.clear();
    CHECK(n.empty());
    CHECK_FALSE(n.hasPending());
    CHECK_FALSE(n.resolve());
    CHECK(n.empty());
    CHECK(n.highestNew() == -1);
    at(n, {off(64)});  // 消した音のオフが後から届いても何も起きない
    CHECK(n.empty());
    at(n, {on(60)});
    CHECK(n.isAllFresh());
}

TEST_CASE("1 トラック 1 音の場面(DESIGN §3.3 の表)が、届く順によらない") {
    const int A = 69, B = 71, C = 60, D = 62, E = 64;
    SUBCASE("C のオフと D のオンが同じ位置") {
        checkMono({{on(C)}, {off(C), on(D)}}, {C, D}, 2);
    }
    SUBCASE("同じ音程の連打は鳴らし直しが 1 回") {
        checkMono({{on(C)}, {off(C), on(C)}, {off(C)}}, {C, C, -1}, 2);
    }
    SUBCASE("A [0, 5]、B [2, 3]、A [4, 8]") {
        checkMono({{on(A)}, {on(B)}, {off(B)}, {on(A)}, {off(A)}, {}, {off(A)}},
                  {A, B, -1, A, A, A, -1}, 3);
    }
    SUBCASE("A を伸ばし、B を弾いて離し、A の終わりと同じ位置で A を打ち直す") {
        checkMono({{on(A)}, {on(B)}, {off(B)}, {off(A), on(A)}, {}, {off(A)}},
                  {A, B, -1, A, A, -1}, 3);
    }
    SUBCASE("C を鳴らしている間に、長さ 0 の D") {
        checkMono({{on(C)}, {on(D), off(D)}, {off(C)}}, {C, C, -1}, 1);
    }
    SUBCASE("同じ位置に C と E") {
        checkMono({{on(C), on(E)}, {off(E)}, {off(C)}}, {E, -1, -1}, 1);
    }
    SUBCASE("C、D と押して D を離しても C に戻らない") {
        checkMono({{on(C)}, {on(D)}, {off(D)}, {off(C)}}, {C, D, -1, -1}, 2);
    }
}

TEST_CASE("高速切り替えの鳴らし直しの条件(DESIGN §3.7 の (1))が、届く順によらない") {
    const int C = 60, E = 64, F = 65, G = 67, A = 69;
    const auto check = [](const Timeline& timeline, const std::vector<Ints>& chords,
                          const Ints& strikes) {
        forEachOrder(timeline, [&](const Timeline& shuffled) {
            Chord c;
            for (const Position& p : shuffled) c.step(p);
            CHECK(c.chords == chords);
            CHECK(c.strikes == strikes);
        });
    };
    SUBCASE("和音が少し重なってから、前の和音が離される") {
        check({{on(C), on(E), on(G)}, {on(F, 80), on(A, 60), on(C, 70)}, {off(C), off(E), off(G)},
               {off(F), off(A), off(C)}},
              {{C, E, G}, {C, E, F, G, A}, {C, F, A}, {}}, {100, 0, 80, 0});
    }
    SUBCASE("隙間なく次の和音へ移る") {
        check({{on(C), on(E), on(G)},
               {off(C), off(E), off(G), on(F, 80), on(A, 60), on(C, 70)}},
              {{C, E, G}, {C, F, A}}, {100, 80});
    }
    SUBCASE("音を足すだけでは鳴らし直さない") {
        check({{on(C)}, {on(E, 50)}, {off(C)}}, {{C}, {C, E}, {E}}, {100, 0, 50});
    }
    SUBCASE("長さ 0 の音符では鳴らし直さない") {
        check({{on(C)}, {on(E), off(E)}}, {{C}, {C}}, {100, 0});
    }
}

TEST_CASE("HeldNotes: 乱数の場面で、素朴な写しと一致し、届く順を変えても同じ") {
    std::mt19937 rng(20261230);
    int differences = 0;
    for (int scene = 0; scene < 200; ++scene) {
        const Timeline timeline = randomTimeline(rng, 40, 8, 5);
        NaiveNotes naive;
        HeldNotes held[4];
        for (const Position& position : timeline) {
            const Snapshot expected = naive.step(position);
            const bool strike = rng() % 2 == 0;  // 鳴らし直しは、鳴らし方しだいでどの位置でも起きる
            const bool reorder = strike && rng() % 2 == 0;
            if (reorder) naive.orderByLastPress();
            if (strike) naive.markStruck();
            for (HeldNotes& n : held) {
                Position shuffled = position;
                std::shuffle(shuffled.begin(), shuffled.end(), rng);
                at(n, shuffled);
                if (!(snapshot(n) == expected)) ++differences;
                if (reorder) n.orderByLastPress();
                if (strike) n.markStruck();
            }
        }
    }
    CHECK(differences == 0);
}

TEST_CASE("HeldNotes: メモリを確保しない") {
    HeldNotes n;
    NoteGroup g;
    const long before = allocationCount();
    for (int p = 0; p < 128; ++p) n.noteOn(p, 100, 0);
    n.resolve();
    n.orderByLastPress();
    n.markStruck();
    for (int p = 0; p < 128; ++p) n.noteOff(p);
    n.resolve();
    g = n.groupBeforeResolve();
    n.clear();
    CHECK(allocationCount() == before);
    CHECK(g.contains(127));
}
