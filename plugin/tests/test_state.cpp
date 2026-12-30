// 状態の保存と読み込み(DESIGN §6.4)。
#include <atomic>
#include <limits>
#include <thread>

#include "fake_synth.h"
#include "host.h"

using namespace host;

namespace {

// 自作の音色 64 個ぶんの、書き出される形。
Bytes& initialTones(Bytes& b, int count, int items) {
    const rpf::Tone& tone = rpf::kInitialTone;
    b.i32(count).i32(items);
    for (int n = 0; n < count; ++n) {
        for (int i = 0; i < items; ++i) b.i16(i < 42 ? tone.v[i] : 0);
    }
    return b;
}
// 1 音色だけ(中身は 1, 2, 3, …)の状態。
Bytes oneTone(int version, int count, int items) {
    Bytes b = Bytes::header(version, 0);
    b.i32(count).i32(items);
    for (int n = 0; n < count; ++n) {
        for (int i = 0; i < items; ++i) b.i16(n == 0 ? 1 : 0);
    }
    return b;
}
bool isInitial(const rpf::Tone& t) { return std::memcmp(&t, &rpf::kInitialTone, sizeof t) == 0; }
bool isSame(const rpf::Tone& l, const rpf::Tone& r) { return std::memcmp(&l, &r, sizeof l) == 0; }

}  // namespace

TEST_CASE("状態: 書き出しの形式") {
    Host h;
    Bytes expected = Bytes::header(1, 185);
    for (const rpf::ParamInfo& p : rpf::paramTable()) {
        if (tag(p.id) / 100 == 2) {
            h.set(p.id, 1.0);  // 演奏情報は保存しない
            continue;
        }
        h.set(p.id, p.maxPlain);
        expected.item(tag(p.id), p.maxPlain);
    }
    CHECK(save(*h.plugin) == initialTones(expected, 64, 47).data);
}

TEST_CASE("状態: process を 1 回も呼ばずに変えた値も保存され、別のものに読み込むと一致する") {
    Host a, b;
    int step = 0;
    for (const rpf::ParamInfo& p : rpf::paramTable()) {
        if (p.isSaved) a.plugin->setParamNormalized(tag(p.id), (++step % 7) / 6.0);
    }
    rpf::Tone tone = rpf::kInitialTone;
    tone.v[5] = 9;
    const auto saved = save(*a.plugin);
    REQUIRE(load(*b.plugin, saved) == kResultOk);
    for (const rpf::ParamInfo& p : rpf::paramTable()) {
        CAPTURE(p.name);
        CHECK(b.plain(p.id) == doctest::Approx(a.plain(p.id)).epsilon(1e-12));
    }
    b.process(64);  // 中核にも全部届く。b が後に作られたので、偽物は b のもの
    for (const rpf::ParamInfo& p : rpf::paramTable()) {
        CAPTURE(p.name);
        CHECK(fake::param(p.id) == doctest::Approx(a.plain(p.id)).epsilon(1e-12));
    }
}

TEST_CASE("状態: 読み込みでは音色を呼ばない。保存した 42 個がそのまま戻る") {
    Host h;
    const ParamId ar = rpf::opParam(1, 0, OpParam::Ar);
    REQUIRE(load(*h.plugin, Bytes::header(1, 2).item(2050, 64).item(2200, 3)) == kResultOk);
    h.process(64);
    for (const fake::Call& c : fake::calls()) CHECK(c.kind != fake::Kind::Program);
    CHECK(fake::param(program(1)) == 64);
    CHECK(fake::param(ar) == 3);
    CHECK(h.plain(ar) == 3);
}

TEST_CASE("状態: 知らない ID は飛ばし、無い ID は初期値、範囲外は丸める。演奏情報は読まない") {
    Host h;
    h.set(ParamId::EchoEnd, 1);
    h.plugin->setParamNormalized(200, 0.75);
    h.set(ParamId::VolumeSteps, 1);
    h.set(rpf::trackParam(2, TrackParam::Detune), 9);
    REQUIRE(load(*h.plugin, Bytes::header(1, 5)
                                .item(12345, 3.0)
                                .item(111, 1e9)
                                .item(1002, -99.0)
                                .item(120, std::numeric_limits<double>::quiet_NaN())
                                .item(200, 0.0)) == kResultOk);
    CHECK(h.plain(ParamId::ArpTime) == doctest::Approx(200.0));
    CHECK(h.plain(rpf::trackParam(0, TrackParam::Brightness)) == -32);
    CHECK(h.plain(ParamId::BendRange) == 2);
    CHECK(h.plain(ParamId::EchoEnd) == 0);
    CHECK(h.plain(ParamId::VolumeSteps) == 0);
    CHECK(h.plain(rpf::trackParam(2, TrackParam::Detune)) == 2);
    CHECK(h.plugin->getParamNormalized(200) == 0.75);
    h.process(64);
    int count = 0;
    for (const fake::Call& c : fake::calls()) {
        CHECK(c.kind != fake::Kind::Bend);
        if (c.kind != fake::Kind::SetParam) continue;
        ++count;
        CHECK(c.a / 100 != 2);
        CHECK(c.x == rpf::clampPlain(static_cast<ParamId>(c.a), c.x));  // 丸めてから渡す
    }
    CHECK(count == 185);
}

TEST_CASE("状態: 自作の音色 64 個が戻り、中核にも届く") {
    Bytes b = Bytes::header(1, 0);
    b.i32(64).i32(47);
    for (int n = 0; n < 64; ++n) {
        for (int i = 0; i < 46; ++i) b.i16(i < 42 ? (n + i) % 4 : n * 4 - 128 + i - 42);
        b.i16(n % 3 == 0 ? 1 : 0);
    }
    Host h;
    REQUIRE(load(*h.plugin, b) == kResultOk);
    h.process(64);
    const rpf::UserTones tones = h.plugin->userTones();
    for (int n = 0; n < 64; ++n) {
        CAPTURE(n);
        const rpf::Tone& t = tones[static_cast<std::size_t>(n)];
        for (int i = 0; i < 42; ++i) CHECK(t.v[i] == (n + i) % 4);
        for (int i = 0; i < 4; ++i) CHECK(t.slotDetune[i] == n * 4 - 128 + i);
        CHECK(isSame(fake::userTone(n), t));
        CHECK(h.plugin->storedMarks()[static_cast<std::size_t>(n)] == (n % 3 == 0));
    }
    const auto saved = save(*h.plugin);
    REQUIRE(saved.size() > 64 * 47 * 2);
    const std::vector<char> tail(saved.end() - 64 * 47 * 2, saved.end());
    CHECK(tail == std::vector<char>(b.data.end() - 64 * 47 * 2, b.data.end()));
}

TEST_CASE("状態: 音色の数と項目数が違っても読む") {
    Host h;
    SUBCASE("項目が多い: 余りを読み飛ばし、次の音色がずれない") {
        Bytes b = Bytes::header(1, 0);
        b.i32(2).i32(48);
        for (int n = 0; n < 2; ++n) {
            for (int i = 0; i < 48; ++i) b.i16(i < 46 ? n + 1 : 99);
        }
        REQUIRE(load(*h.plugin, b) == kResultOk);
        const auto tones = h.plugin->userTones();
        for (int n = 0; n < 2; ++n) {
            CHECK(tones[static_cast<std::size_t>(n)].v[0] == n + 1);
            CHECK(tones[static_cast<std::size_t>(n)].slotDetune[3] == n + 1);
        }
        CHECK(isInitial(tones[2]));  // 数が足りない分
    }
    SUBCASE("項目が少ない: 足りない項目は初期値") {
        REQUIRE(load(*h.plugin, oneTone(1, 1, 42)) == kResultOk);
        const rpf::Tone tone = h.plugin->userTones()[0];
        CHECK(tone.v[41] == 1);
        for (int d : tone.slotDetune) CHECK(d == 0);
    }
    SUBCASE("音色が多い: 余りを読み飛ばす") {
        REQUIRE(load(*h.plugin, oneTone(1, 70, 46)) == kResultOk);
        CHECK(h.plugin->userTones()[0].v[0] == 1);
        CHECK(h.plugin->userTones()[63].v[0] == 0);
    }
    SUBCASE("大きい版と、知らない末尾") {
        REQUIRE(load(*h.plugin, oneTone(9, 64, 46).text("extra")) == kResultOk);
        CHECK(h.plugin->userTones()[0].v[0] == 1);
    }
}

TEST_CASE("状態: 「登録した」の項目が無ければ、初めの音色と違う値のものを登録済みとみなす") {
    for (int items : {42, 46, 47, 48}) {
        CAPTURE(items);
        Host h;
        Bytes b = Bytes::header(1, 0);
        b.i32(3).i32(items);
        for (int n = 0; n < 3; ++n) {
            for (int i = 0; i < items; ++i) {
                const int initial = i < 42 ? rpf::kInitialTone.v[i] : 0;
                b.i16(i == 46 ? (n == 0 ? 1 : 0) : n == 1 && i == 0 ? 7 : n == 2 && i == 45 ? 5 : initial);
            }
        }
        REQUIRE(load(*h.plugin, b) == kResultOk);
        const auto marks = h.plugin->storedMarks();
        CHECK(marks[0] == (items > 46));
        CHECK(marks[1] == (items <= 46));
        CHECK(marks[2] == (items == 46));  // Slot Detune だけが違う
        CHECK_FALSE(marks[3]);             // 状態に無い番号
    }
}

TEST_CASE("状態: 音色の項目の範囲外は丸める") {
    Host h;
    Bytes b = Bytes::header(1, 0);
    b.i32(2).i32(46);
    for (int i = 0; i < 46; ++i) b.i16(32767);
    for (int i = 0; i < 46; ++i) b.i16(-32768);
    REQUIRE(load(*h.plugin, b) == kResultOk);
    const auto tones = h.plugin->userTones();
    const int max[] = {31, 31, 31, 15, 15, 127, 3, 15, 6, 8};  // DT は 0〜6、SSG-EG は 0〜8 で持つ
    CHECK(tones[0].v[0] == 7);
    CHECK(tones[0].v[1] == 7);
    for (int i = 0; i < 40; ++i) CHECK(tones[0].v[2 + i] == max[i % 10]);
    for (int d : tones[0].slotDetune) CHECK(d == 255);
    for (int v : tones[1].v) CHECK(v == 0);
    for (int d : tones[1].slotDetune) CHECK(d == -255);
}

TEST_CASE("状態: 音色の部分が無いか途中で終わっていれば、全部を初期の音色にする") {
    Bytes full = oneTone(1, 64, 46);
    Bytes zeroItems = Bytes::header(1, 0);
    zeroItems.i32(2000000000).i32(0);
    Bytes negative = Bytes::header(1, 0);
    negative.i32(-1).i32(-1);
    std::vector<std::vector<char>> cases = {Bytes::header(1, 0).data, zeroItems.data, negative.data};
    for (std::size_t cut : {std::size_t{1}, std::size_t{100}, std::size_t{64 * 46 * 2 + 3}}) {
        cases.emplace_back(full.data.begin(), full.data.end() - static_cast<std::ptrdiff_t>(cut));
    }
    for (const auto& bytes : cases) {
        CAPTURE(bytes.size());
        Host h;
        REQUIRE(load(*h.plugin, oneTone(1, 64, 46)) == kResultOk);
        REQUIRE(load(*h.plugin, bytes) == kResultOk);
        for (const rpf::Tone& t : h.plugin->userTones()) CHECK(isInitial(t));
        for (bool isStored : h.plugin->storedMarks()) CHECK_FALSE(isStored);
        h.process(64);
        CHECK(isInitial(fake::userTone(0)));
    }
}

TEST_CASE("状態: 壊れていれば失敗を返し、何も変えない") {
    Host h;
    rpf::Plugin& p = *h.plugin;
    h.set(ParamId::EchoEnd, 1);
    const auto before = save(p);
    h.process(64);
    fake::calls().clear();
    Bytes truncated = Bytes::header(1, 2).item(171, 0.0).item(120, 1.0);
    truncated.data.pop_back();
    const std::vector<char> broken[] = {
        {},
        Bytes().text("RPF").data,
        Bytes().text("RPBS").i32(1).i32(1).item(171, 0.0).data,
        Bytes().text("RPFS").i32(1).data,
        Bytes::header(0, 1).item(171, 0.0).data,
        Bytes::header(1, -1).item(171, 0.0).data,
        Bytes::header(1, 2000000000).item(171, 0.0).data,
        truncated.data,
    };
    for (const auto& bytes : broken) {
        CAPTURE(bytes.size());
        CHECK(load(p, bytes) != kResultOk);
        CHECK(save(p) == before);
    }
    CHECK(p.setState(nullptr) != kResultOk);
    CHECK(p.getState(nullptr) != kResultOk);
    h.process(64);
    CHECK(fake::calls() == std::vector<fake::Call>{{fake::Kind::Playing, 0}, {fake::Kind::Render, 64}});
}

TEST_CASE("状態: 同じブロックのパラメータ変更は、読み込んだ値より後に効く") {
    Host h;
    REQUIRE(load(*h.plugin, Bytes::header(1, 1).item(120, 5.0)) == kResultOk);
    h.param(0, ParamId::BendRange, 9);
    h.process(64);
    CHECK(fake::param(ParamId::BendRange) == 9);
}

TEST_CASE("状態: 鳴らしながら別スレッドで読み込んでも、混ざらず、最後の値に落ち着く") {
    Host h;
    // 1 つの状態の中では、値も音色も全部同じ数
    const auto state = [](int v) {
        Bytes b = Bytes::header(1, 2).item(1001, v).item(3903, v);
        b.i32(64).i32(46);
        for (int i = 0; i < 64 * 46; ++i) b.i16(v);
        return b;
    };
    const Bytes a = state(1), b = state(2);
    REQUIRE(load(*h.plugin, a) == kResultOk);
    std::atomic<bool> done{false};
    bool ok = true;
    std::thread loader([&] {
        for (int i = 0; i < 1000; ++i) {
            ok = load(*h.plugin, a) == kResultOk && ok;
            ok = load(*h.plugin, b) == kResultOk && ok;
        }
        done = true;
    });
    bool isMixed = false;
    const auto check = [&] {
        fake::calls().clear();
        h.process(16);
        const int v = fake::userTone(0).v[0];
        isMixed = isMixed || fake::param(static_cast<ParamId>(1001)) != v ||
                  fake::param(static_cast<ParamId>(3903)) != v || fake::userTone(63).slotDetune[3] != v;
    };
    while (!done) check();
    loader.join();
    check();
    CHECK(ok);
    CHECK_FALSE(isMixed);
    CHECK(fake::userTone(63).slotDetune[3] == 2);
}
