#include "doctest.h"

#include <cmath>

#include "alloc_counter.h"
#include "attenuation.h"

using namespace rpf;

namespace {

// 16 Steps で TL に足す数(DESIGN §4.2)。強い方から
constexpr int kSixteenSteps[16] = {0, 3, 6, 8, 11, 14, 16, 19, 22, 24, 27, 30, 32, 35, 38, 40};

}  // namespace

TEST_CASE("attenuation: 0〜1 の float で届いたベロシティが、元の 1〜127 に戻る") {
    for (int v = 1; v <= 127; ++v) {
        CAPTURE(v);
        CHECK(velocityToInt(static_cast<float>(v) / 127.0f) == v);
        CHECK(velocityToInt(static_cast<float>(v) * (1.0f / 127.0f)) == v);
    }
    CHECK(velocityToInt(0.0) == 1);
    CHECK(velocityToInt(0.001) == 1);
    CHECK(velocityToInt(1.0) == 127);
    // 間の値は四捨五入。ちょうど半分は上
    CHECK(velocityToInt(0.1) == 13);
    CHECK(velocityToInt(0.25) == 32);
    CHECK(velocityToInt(0.5) == 64);
    for (int v = 1; v < 127; ++v) {
        CAPTURE(v);
        CHECK(velocityToInt((v + 0.49) / 127.0) == v);
        CHECK(velocityToInt((v + 0.51) / 127.0) == v + 1);
    }
}

TEST_CASE("attenuation: 16 Steps は 8 ごとに 1 段で、決めた 16 個の数を足す") {
    for (int v = 1; v <= 127; ++v) {
        CAPTURE(v);
        const int step = (127 - v) / 8;
        CHECK(velocityAttenuation(v, VolumeSteps::Sixteen) == kSixteenSteps[step]);
    }
    CHECK(velocityAttenuation(120, VolumeSteps::Sixteen) == 0);
    CHECK(velocityAttenuation(119, VolumeSteps::Sixteen) == 3);
    CHECK(velocityAttenuation(64, VolumeSteps::Sixteen) == 19);
    CHECK(velocityAttenuation(1, VolumeSteps::Sixteen) == 40);
}

TEST_CASE("attenuation: Smooth は同じ傾きを TL の 1 段ずつ") {
    // DESIGN §4.2 の表
    constexpr int kTable[][2] = {{127, 0}, {125, 1},  {120, 2}, {119, 3}, {112, 5}, {100, 9}, {96, 10}, {80, 16},
                                 {64, 21}, {48, 26}, {32, 32}, {16, 37}, {7, 40}, {1, 42}};
    for (const auto& row : kTable) {
        CAPTURE(row[0]);
        CHECK(velocityAttenuation(row[0], VolumeSteps::Smooth) == row[1]);
    }
    int same = 0;
    for (int v = 1; v <= 127; ++v) {
        CAPTURE(v);
        const int smooth = velocityAttenuation(v, VolumeSteps::Smooth);
        CHECK(smooth == static_cast<int>(std::floor((127 - v) / 3.0 + 0.5)));  // 傾き 1/3 の四捨五入
        const int difference = smooth - velocityAttenuation(v, VolumeSteps::Sixteen);
        CHECK(difference >= -1);
        CHECK(difference <= 2);
        if (difference == 0) ++same;
        if (v > 1) {
            const int step = velocityAttenuation(v - 1, VolumeSteps::Smooth) - smooth;
            CHECK((step == 0 || step == 1));
        }
    }
    CHECK(same == 42);
}

TEST_CASE("attenuation: Volume は 1 刻みで効く") {
    for (int volume = 0; volume <= 127; ++volume) CHECK(volumeAttenuation(volume) == 127 - volume);
}

TEST_CASE("attenuation: エコーは、整数の所がベロシティの 16 段と同じ") {
    CHECK(echoAttenuation(0.0) == 0);
    for (int x = 0; x <= 15; ++x) {
        CAPTURE(x);
        CHECK(echoAttenuation(-x) == velocityAttenuation(127 - 8 * x, VolumeSteps::Sixteen));
        // 正規化値で保存して戻した値でも。ホストが float で持つ場合を含む
        const double n = plainToNormalized(trackParam(0, TrackParam::EchoLevel), -x);
        CHECK(echoAttenuation(normalizedToPlain(trackParam(0, TrackParam::EchoLevel), n)) == echoAttenuation(-x));
        const float narrow = static_cast<float>(n);
        CHECK(echoAttenuation(normalizedToPlain(trackParam(0, TrackParam::EchoLevel), narrow)) ==
              echoAttenuation(-x));
    }
}

TEST_CASE("attenuation: エコーの間の値は、TL の刻みに丸まり、飛ばない") {
    int last = 0;
    for (int i = 0; i <= 15000; ++i) {
        const int a = echoAttenuation(-i / 1000.0);
        REQUIRE(a >= last);
        REQUIRE(a <= last + 1);
        REQUIRE(a == (8 * i + 2000) / 3000);  // §3.14 の式を整数で。誤差の備えが結果を変えていない
        last = a;
    }
    CHECK(last == 40);
    CHECK(echoAttenuation(-0.1) == 0);
    CHECK(echoAttenuation(-0.2) == 1);
    CHECK(echoAttenuation(-3.5) == 10);
}
