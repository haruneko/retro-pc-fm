#include "doctest.h"

#include <algorithm>
#include <cstdlib>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "alloc_counter.h"
#include "rpf/tones.h"

using namespace rpf;

namespace {

constexpr int kNumPresets = 32;  // DESIGN §8.5

int at(const Tone& tone, int op, OpParam p) { return tone.v[toneIndex(op, p)]; }

bool same(const Tone& a, const Tone& b) {
    return std::equal(std::begin(a.v), std::end(a.v), std::begin(b.v)) &&
           std::equal(std::begin(a.slotDetune), std::end(a.slotDetune), std::begin(b.slotDetune));
}

// Tone::v の場所ごとの最大値
int maxOf(int index) {
    if (index < 2) return 7;
    constexpr int kMax[kNumOpParams] = {31, 31, 31, 15, 15, 127, 3, 15, 6, 8};
    return kMax[(index - 2) % kNumOpParams];
}

// 読めないことと、その時に何も変えないこと
bool isRejected(const std::string& text) {
    Tone tone = kInitialTone;
    tone.v[5] = 9;
    tone.slotDetune[1] = 77;
    const Tone before = tone;
    return !textToTone(text, tone) && same(tone, before);
}

Tone parsed(const std::string& text) {
    Tone tone{};
    REQUIRE(textToTone(text, tone));
    return tone;
}

// 数を、間の文字を変えて並べる
std::string join(const std::vector<int>& numbers, const std::string& separator) {
    std::string s;
    for (int n : numbers) s += (s.empty() ? "" : separator) + std::to_string(n);
    return s;
}

// ALG FB と 4 行。withAms なら 1 行 10 個
std::vector<int> body(bool withAms) {
    std::vector<int> n{4, 5};
    for (int op = 0; op < kNumOps; ++op) {
        for (int v : {31, 8, 0, 7, 2, 38 + op, 1, 14, -3 + op}) n.push_back(v);
        if (withAms) n.push_back(0);
    }
    return n;
}

}  // namespace

TEST_CASE("Tone: 並びは ALG、FB、オペレーター 1〜4 の順(DESIGN §4.5)") {
    CHECK(kToneAlg == 0);
    CHECK(kToneFb == 1);
    CHECK(toneIndex(0, OpParam::Ar) == 2);
    CHECK(toneIndex(0, OpParam::SsgEg) == 11);
    CHECK(toneIndex(1, OpParam::Ar) == 12);
    CHECK(toneIndex(3, OpParam::SsgEg) == kToneValues - 1);

    std::set<int> used{kToneAlg, kToneFb};
    for (int op = 0; op < kNumOps; ++op) {
        for (int p = 0; p < kNumOpParams; ++p) used.insert(toneIndex(op, static_cast<OpParam>(p)));
    }
    CHECK(used.size() == kToneValues);
}

TEST_CASE("Tone: 名前は、用意した音色、空き、自作の順") {
    CHECK(toneName(0) == "E.Piano");
    CHECK(toneName(15) == "Sine");
    CHECK(toneName(16) == "Trumpet");
    CHECK(toneName(31) == "Rain Drop");
    CHECK(toneName(32) == "---");
    CHECK(toneName(63) == "---");
    CHECK(toneName(64) == "U01");
    CHECK(toneName(73) == "U10");
    CHECK(toneName(127) == "U64");
    CHECK(toneName(-1) == "---");
    CHECK(toneName(128) == "---");
}

TEST_CASE("Tone: 用意した音色の 1 番は初期の音色。空きと自作の番号には無い") {
    REQUIRE(presetTone(0) != nullptr);
    CHECK(same(*presetTone(0), kInitialTone));
    for (int number : {-1, kNumPresets, 63, 64, 127, 128}) CHECK(presetTone(number) == nullptr);
    CHECK(presetTone(kNumPresets - 1) != nullptr);
    // 名前のある番号と、値のある番号は同じ
    for (int i = 0; i < kFirstUserTone; ++i) CHECK((presetTone(i) != nullptr) == (toneName(i) != "---"));
}

TEST_CASE("用意した音色: 値は範囲の中で、同じ値も同じ名前も無い。Slot Detune は 0") {
    std::set<std::vector<int>> tones;
    std::set<std::string> names;
    for (int number = 0; number < kNumPresets; ++number) {
        CAPTURE(number);
        const Tone* tone = presetTone(number);
        REQUIRE(tone != nullptr);
        for (int i = 0; i < kToneValues; ++i) {
            CAPTURE(i);
            CHECK(tone->v[i] <= maxOf(i));
        }
        for (std::int16_t d : tone->slotDetune) CHECK(d == 0);
        CHECK(tones.insert({std::begin(tone->v), std::end(tone->v)}).second);
        CHECK(names.insert(toneName(number)).second);
        CHECK(toneName(number).size() <= 11);  // 一覧の行と列の見出しに収まる長さ(Lead Square、Harpsichord)
    }
}

TEST_CASE("Tone: ALG ごとのキャリア") {
    const std::set<int> kCarriers[8] = {{3}, {3}, {3}, {3}, {1, 3}, {1, 2, 3}, {1, 2, 3}, {0, 1, 2, 3}};
    for (int alg = 0; alg < 8; ++alg) {
        for (int op = 0; op < kNumOps; ++op) {
            CAPTURE(alg);
            CAPTURE(op);
            CHECK(isCarrier(alg, op) == (kCarriers[alg].count(op) == 1));
        }
    }
}

// 音色の値の全部 × つまみの全部の位置(DESIGN §4.2)
TEST_CASE("実効値: Attack、Decay、Release は、使える端へ寄せる") {
    struct Knob {
        int ToneKnobs::*knob;
        OpParam param;
        int range;      // つまみの幅
        int max;        // 音色の値の最大
        int longEnd;    // 右に回し切った値
        int shortEnd;   // 左に回し切った値
        bool keepZero;  // 0 を動かさないか
    };
    const Knob kKnobs[] = {
        {&ToneKnobs::attack, OpParam::Ar, 31, 31, 6, 31, true},
        {&ToneKnobs::decay, OpParam::Dr, 31, 31, 4, 24, true},
        {&ToneKnobs::decay, OpParam::Sr, 31, 31, 4, 24, true},
        {&ToneKnobs::release, OpParam::Rr, 15, 15, 4, 15, false},
    };
    for (const Knob& k : kKnobs) {
        for (int v = 0; v <= k.max; ++v) {
            CAPTURE(static_cast<int>(k.param));
            CAPTURE(v);
            Tone tone = kInitialTone;
            for (int op = 0; op < kNumOps; ++op) tone.v[toneIndex(op, k.param)] = static_cast<std::uint8_t>(v);
            const auto value = [&](int position, int op) {
                ToneKnobs knobs;
                knobs.*k.knob = position;
                return at(effectiveTone(tone, knobs), op, k.param);
            };
            const bool fixed = v == 0 && k.keepZero;
            CHECK(value(0, 3) == v);
            CHECK(value(k.range, 3) == (fixed ? 0 : std::min(v, k.longEnd)));
            CHECK(value(-k.range, 3) == (fixed ? 0 : std::max(v, k.shortEnd)));
            for (int position = -k.range; position < k.range; ++position) {
                const int step = value(position, 3) - value(position + 1, 3);
                CHECK((step == 0 || step == 1));
                CHECK(value(position, 1) == value(position, 3));  // 2 もキャリア(ALG 4)
                CHECK(value(position, 0) == v);                   // キャリアでない
                CHECK(value(position, 2) == v);
            }
        }
    }
}

TEST_CASE("実効値: 途中の値(DESIGN §4.2 の例)") {
    const auto ar = [](int attack) {
        ToneKnobs knobs;
        knobs.attack = attack;
        return at(effectiveTone(kInitialTone, knobs), 3, OpParam::Ar);
    };
    CHECK(ar(8) == 25);
    CHECK(ar(16) == 18);
    CHECK(ar(24) == 12);
    CHECK(ar(31) == 6);
    const auto rr = [](int release) {
        ToneKnobs knobs;
        knobs.release = release;
        return at(effectiveTone(kInitialTone, knobs), 3, OpParam::Rr);
    };
    CHECK(rr(5) == 6);
    CHECK(rr(10) == 5);
    CHECK(rr(15) == 4);
}

TEST_CASE("実効値: Brightness は、キャリアでないオペレーターの TL を下げ、0〜127 で止まる") {
    for (int alg = 0; alg < 8; ++alg) {
        for (int tl : {0, 20, 38, 100, 127}) {
            Tone tone = kInitialTone;
            tone.v[kToneAlg] = static_cast<std::uint8_t>(alg);
            for (int op = 0; op < kNumOps; ++op) tone.v[toneIndex(op, OpParam::Tl)] = static_cast<std::uint8_t>(tl);
            for (int brightness = -32; brightness <= 32; ++brightness) {
                CAPTURE(alg);
                CAPTURE(tl);
                CAPTURE(brightness);
                ToneKnobs knobs;
                knobs.brightness = brightness;
                const Tone e = effectiveTone(tone, knobs);
                for (int op = 0; op < kNumOps; ++op) {
                    CHECK(at(e, op, OpParam::Tl) ==
                          (isCarrier(alg, op) ? tl : std::clamp(tl - brightness, 0, 127)));
                }
            }
        }
    }
}

TEST_CASE("実効値: つまみが 0 なら素通し。ほかの値と Slot Detune は、いつも変わらない") {
    Tone tone = kInitialTone;
    tone.slotDetune[1] = 200;
    CHECK(same(effectiveTone(tone, {}), tone));

    const Tone e = effectiveTone(tone, {32, 31, 31, 15});
    CHECK(e.v[kToneAlg] == tone.v[kToneAlg]);
    CHECK(e.v[kToneFb] == tone.v[kToneFb]);
    for (int op = 0; op < kNumOps; ++op) {
        for (OpParam p : {OpParam::Sl, OpParam::Ks, OpParam::Ml, OpParam::Dt, OpParam::SsgEg}) {
            CHECK(at(e, op, p) == at(tone, op, p));
        }
    }
    CHECK(e.slotDetune[1] == 200);
}

TEST_CASE("実効値: Volume の分をキャリアの TL に足した値は、127 で止まる") {
    CHECK(tlAtVolume(10, 127) == 10);
    CHECK(tlAtVolume(10, 100) == 37);
    CHECK(tlAtVolume(0, 0) == 127);
    CHECK(tlAtVolume(100, 90) == 127);
}

TEST_CASE("音色の文字: 書き出しは DESIGN §6.7 の例のとおり") {
    CHECK(toneToText(0, kInitialTone) ==
          "; Retro-PC-FM tone\n"
          "; NM ALG FB\n"
          "@001 004 005\n"
          ";  AR  DR  SR  RR  SL  TL  KS  ML  DT AMS\n"
          "  031 008 000 007 002 038 001 001 000 000\n"
          "  031 007 002 007 002 002 001 001 000 000\n"
          "  031 014 000 007 004 045 001 014 000 000\n"
          "  031 009 003 007 003 010 001 001 000 000\n"
          ";SSG-EG off off off off\n");
}

TEST_CASE("音色の文字: 負の DT、SSG-EG の形、Slot Detune") {
    Tone tone = kInitialTone;
    tone.v[toneIndex(0, OpParam::Dt)] = 2;
    tone.v[toneIndex(1, OpParam::Dt)] = 6;
    tone.v[toneIndex(1, OpParam::SsgEg)] = 1;
    tone.v[toneIndex(3, OpParam::SsgEg)] = 8;
    tone.slotDetune[1] = 200;
    tone.slotDetune[2] = -3;
    const std::string text = toneToText(127, tone);
    CHECK(text.find("@128 004 005\n") != std::string::npos);
    CHECK(text.find("  031 008 000 007 002 038 001 001 -01 000\n") != std::string::npos);
    CHECK(text.find("  031 007 002 007 002 002 001 001 003 000\n") != std::string::npos);
    CHECK(text.find("\n;SSG-EG off 0 off 7\n;SLOT-DT 0 200 -3 0\n") != std::string::npos);
}

TEST_CASE("音色の文字: 書き出して読むと、同じ音色に戻る") {
    for (int i = 0; i < kNumTones; ++i) {
        if (const Tone* preset = presetTone(i)) CHECK(same(parsed(toneToText(i, *preset)), *preset));
    }
    std::mt19937 random(1);
    for (int i = 0; i < 1000; ++i) {
        Tone tone{};
        for (int j = 0; j < kToneValues; ++j) {
            tone.v[j] = static_cast<std::uint8_t>(random() % static_cast<unsigned>(maxOf(j) + 1));
        }
        if (i % 2 == 0) {
            for (std::int16_t& d : tone.slotDetune) d = static_cast<std::int16_t>(static_cast<int>(random() % 511) - 255);
        }
        const std::string text = toneToText(static_cast<int>(random() % 128), tone);
        CAPTURE(text);
        REQUIRE(same(parsed(text), tone));
    }
}

// PMD の MML の書き方(注釈の行、`=` の音色名、桁そろえの空白、コンマ区切り)で書いた、自作の音色
TEST_CASE("音色の文字: PMD の書き方の音色が、名前つきでも、コンマ区切りでも読める") {
    const std::string spaces =
        "; NM AG FB  Test Pluck\n"
        "@  1  2  6  =tstplk?\n"
        ";   AR DR SR RR SL  TL KS ML DT AMS\n"
        "    31 13  3  8  4  30  1  3  3   0\n"
        "    27  9  2  7  5  41  0  1 -2   0\n"
        "    31 15  4  9  3  26  2  5  1   0\n"
        "    29  8  5  8  2   0  1  1 -3   0";
    const std::string commas =
        "@1,2,6,=tstplk?\r\n"
        "31,13,3,8,4,30,1,3,3,0\r\n"
        "27,9,2,7,5,41,0,1,-2,0\r\n"
        "31,15,4,9,3,26,2,5,1,0\r\n"
        "29,8,5,8,2,0,1,1,-3,0\r\n";
    const Tone expected{{2, 6,                                 //
                         31, 13, 3, 8, 4, 30, 1, 3, 6, 0,      //
                         27, 9, 2, 7, 5, 41, 0, 1, 1, 0,       //
                         31, 15, 4, 9, 3, 26, 2, 5, 4, 0,      //
                         29, 8, 5, 8, 2, 0, 1, 1, 0, 0},
                        {0, 0, 0, 0}};
    CHECK(same(parsed(spaces), expected));
    CHECK(same(parsed(commas), expected));
}

TEST_CASE("音色の文字: 38、39、42、43 個の形") {
    std::vector<int> plain = body(false), withAms = body(true);
    const Tone expected = parsed(join(plain, " "));
    CHECK(at(expected, 0, OpParam::Tl) == 38);
    CHECK(at(expected, 3, OpParam::Tl) == 41);
    CHECK(at(expected, 0, OpParam::Dt) == 0);
    CHECK(at(expected, 3, OpParam::Dt) == 3);
    CHECK(at(expected, 3, OpParam::Ml) == 14);

    CHECK(same(parsed(join(withAms, "\n")), expected));
    plain.insert(plain.begin(), 255);  // 番号は何でもよい
    CHECK(same(parsed("@" + join(plain, "\t")), expected));
    withAms.insert(withAms.begin(), 0);
    CHECK(same(parsed("@ " + join(withAms, " , ")), expected));

    // ほかの個数
    CHECK(isRejected(""));
    CHECK(isRejected("4 5"));
    for (int extra : {-1, 2, 3, 6}) {
        std::vector<int> n = body(false);
        n.resize(static_cast<std::size_t>(38 + extra), 0);
        CAPTURE(extra);
        CHECK(isRejected(join(n, " ")));
    }
}

TEST_CASE("音色の文字: 全角、音色名の後のタブ、行末の違い") {
    const Tone expected = parsed(join(body(false), " "));
    std::string wide = "\xEF\xBC\xA0\xE3\x80\x80";  // 全角の @ と空白
    wide += "7\xEF\xBC\x8C";                          // 全角のコンマ
    for (char c : join(body(false), " ")) {
        if (c >= '0' && c <= '9') {
            wide += "\xEF\xBC";
            wide += static_cast<char>(0x90 + (c - '0'));
        } else if (c == '-') {
            wide += "\xE2\x88\x92";  // U+2212
        } else {
            wide += c;
        }
    }
    CHECK(same(parsed(wide), expected));
    CHECK(same(parsed(wide + " \xEF\xBC\x9B 1 2 3"), expected));          // 全角の ;
    CHECK(same(parsed(wide + "\n\xEF\xBC\x9D\xE9\x9F\xB3 1"), expected));  // 全角の = と名前

    std::string text = "@ 1 4 5 =my tone 9\t";
    const std::vector<int> n = body(false);
    text += join({n.begin() + 2, n.end()}, "\r");  // = はタブまで
    CHECK(same(parsed(text), expected));
}

TEST_CASE("音色の文字: DT は符号の有無で読み方が変わり、範囲外は読まない") {
    const auto text = [](const std::string& dt) {
        std::string s = "4 5";
        for (int op = 0; op < kNumOps; ++op) s += "\n31 8 0 7 2 38 1 1 " + (op == 2 ? dt : std::string("0"));
        return s;
    };
    const struct {
        const char* text;
        int dt;
    } kCases[] = {{"-3", -3}, {"-01", -1}, {"-0", 0}, {"0", 0},  {"+0", 0}, {"+3", 3}, {"3", 3},
                  {"003", 3}, {"4", 0},    {"5", -1}, {"6", -2}, {"7", -3}};
    for (const auto& c : kCases) {
        CAPTURE(c.text);
        CHECK(at(parsed(text(c.text)), 2, OpParam::Dt) - 3 == c.dt);
    }
    for (const char* bad : {"8", "+4", "-4", "+7", "1.0", "x", "+", "-", "99999999999999999999"}) {
        CAPTURE(bad);
        CHECK(isRejected(text(bad)));
    }
}

TEST_CASE("音色の文字: 1 つでも範囲外なら、丸めずに何も変えない") {
    const std::vector<int> good = body(true);
    int position = 2;
    constexpr int kMax[] = {31, 31, 31, 15, 15, 127, 3, 15};
    for (int op = 0; op < kNumOps; ++op, position += 2) {
        for (int max : kMax) {
            CAPTURE(position);
            std::vector<int> n = good;
            n[static_cast<std::size_t>(position)] = max;
            Tone tone{};
            CHECK(textToTone(join(n, " "), tone));
            n[static_cast<std::size_t>(position)] = max + 1;
            CHECK(isRejected(join(n, " ")));
            n[static_cast<std::size_t>(position)] = -1;
            CHECK(isRejected(join(n, " ")));
            ++position;
        }
    }
    for (std::size_t i : {0u, 1u}) {
        std::vector<int> n = good;
        n[i] = 8;
        CHECK(isRejected(join(n, " ")));
    }
    // 捨てる番号と AMS は、範囲を見ない
    std::vector<int> n = good;
    n[11] = 9;
    n.insert(n.begin(), 999);
    CHECK_FALSE(isRejected(join(n, " ")));
}

TEST_CASE("音色の文字: ;SSG-EG と ;SLOT-DT の行") {
    const std::string tone = join(body(false), " ") + "\n";
    const Tone plain = parsed(tone);
    for (int op = 0; op < kNumOps; ++op) {
        CHECK(at(plain, op, OpParam::SsgEg) == 0);
        CHECK(plain.slotDetune[op] == 0);
    }
    // 行の場所、大文字と小文字、コンマは問わない
    const Tone t = parsed("  ;ssg-eg OFF,0, 7 Off\r\n" + tone + ";SLOT-DT\t-255 +255 0 -3");
    CHECK(at(t, 0, OpParam::SsgEg) == 0);
    CHECK(at(t, 1, OpParam::SsgEg) == 1);
    CHECK(at(t, 2, OpParam::SsgEg) == 8);
    CHECK(at(t, 3, OpParam::SsgEg) == 0);
    CHECK(t.slotDetune[0] == -255);
    CHECK(t.slotDetune[1] == 255);
    CHECK(t.slotDetune[2] == 0);
    CHECK(t.slotDetune[3] == -3);

    // 似ているだけの行は、ただのコメント
    CHECK(same(parsed(tone + "; SSG-EG 1 2 3 4\n;SSG-EGX 1\n;SLOT-DTX\n"), plain));

    // 続く 4 つが読めなければ、何も変えない
    for (const char* bad : {";SSG-EG", ";SSG-EG 0 0 0", ";SSG-EG 0 0 0 0 0", ";SSG-EG 0 0 0 8", ";SSG-EG on 0 0 0",
                            ";SSG-EG -1 0 0 0", ";SLOT-DT", ";SLOT-DT 0 0 0", ";SLOT-DT 0 0 0 256",
                            ";SLOT-DT -256 0 0 0", ";SLOT-DT 0 0 0 off"}) {
        CAPTURE(bad);
        CHECK(isRejected(tone + bad));
    }
}

TEST_CASE("音色の文字: 数でない文字や壊れた文字では、何も変えない") {
    const std::string tone = join(body(false), " ");
    CHECK(isRejected(tone + " x"));
    CHECK(isRejected("x " + tone));
    CHECK(isRejected("\xE9\x9F\xB3 " + tone));
    CHECK(isRejected(tone + "\xFF"));
    CHECK(isRejected(tone + "\xE3\x80"));
    CHECK(isRejected("hello"));
    std::mt19937 random(2);
    for (int i = 0; i < 2000; ++i) {
        std::string text = toneToText(0, kInitialTone);
        for (int j = 0; j < 3; ++j) text[random() % text.size()] = static_cast<char>(random() % 256);
        Tone out = kInitialTone;
        textToTone(text, out);
        for (int j = 0; j < kToneValues; ++j) REQUIRE(out.v[j] <= maxOf(j));
        for (std::int16_t d : out.slotDetune) REQUIRE(std::abs(d) <= 255);
    }
}

TEST_CASE("実効値の計算は、メモリを確保しない") {
    const long before = allocationCount();
    const Tone e = effectiveTone(*presetTone(0), {5, 5, 5, 5});
    CHECK(allocationCount() == before);
    CHECK(e.v[kToneAlg] == 4);
}
