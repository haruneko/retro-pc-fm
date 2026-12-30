#include "vibrato.h"

#include "doctest.h"

#include <cmath>

using namespace rpf;

namespace {

constexpr double kRate = 48000.0;

double skip(Vibrato& vib, int samples, double rate, double depth) {
    double v = 0.0;
    for (int i = 0; i < samples; ++i) v = vib.advance(rate, depth, kRate);
    return v;
}

}  // namespace

TEST_CASE("Vibrato: 遅れの間は 0 で、その後は 0 から三角波") {
    Vibrato vib;
    vib.keyOn(100.0, kRate);
    for (int i = 0; i < 4800; ++i) REQUIRE(vib.advance(5.0, 20.0, kRate) == 0.0);
    // 5 Hz は 1 周 9600 サンプル。1/4 で +深さ、3/4 で -深さ
    for (int cycle = 0; cycle < 3; ++cycle) {
        for (int i = 0; i < 9600; ++i) {
            const double x = i / 9600.0;
            const double expected = x < 0.25 ? 80.0 * x : x < 0.75 ? 40.0 - 80.0 * x : 80.0 * x - 80.0;
            REQUIRE(std::fabs(vib.advance(5.0, 20.0, kRate) - expected) < 1e-8);
        }
    }
}

TEST_CASE("Vibrato: 遅れはサンプル数に四捨五入する") {
    // 0.03 ms = 1.44 → 1、0.04 ms = 1.92 → 2。0 でない最初の値は、遅れの次の次
    Vibrato vib;
    vib.keyOn(0.03, kRate);
    CHECK(skip(vib, 2, 5.0, 20.0) == 0.0);
    CHECK(vib.advance(5.0, 20.0, kRate) > 0.0);
    vib.keyOn(0.04, kRate);
    CHECK(skip(vib, 3, 5.0, 20.0) == 0.0);
    CHECK(vib.advance(5.0, 20.0, kRate) > 0.0);
    vib.keyOn(0.0, kRate);
    CHECK(vib.advance(5.0, 20.0, kRate) == 0.0);
    CHECK(vib.advance(5.0, 20.0, kRate) > 0.0);
}

TEST_CASE("Vibrato: 鳴らし直しで遅れと位相を数え直す") {
    Vibrato vib;
    vib.keyOn(10.0, kRate);
    skip(vib, 480 + 2400, 5.0, 20.0);
    vib.keyOn(10.0, kRate);
    CHECK(skip(vib, 481, 5.0, 20.0) == 0.0);
    CHECK(skip(vib, 2400, 5.0, 20.0) == doctest::Approx(20.0));
}

TEST_CASE("Vibrato: 速さと深さを変えても位相は続く") {
    Vibrato vib;
    vib.keyOn(0.0, kRate);
    CHECK(skip(vib, 1201, 5.0, 20.0) == doctest::Approx(10.0));  // 1/8 周
    // 深さだけ変えると、同じ位相の次のサンプルが新しい深さになる
    CHECK(vib.advance(5.0, 40.0, kRate) == doctest::Approx(20.0 + 160.0 / 9600.0));
    // 深さ 0 の間も進む(1/4 周まで)
    CHECK(skip(vib, 1198, 5.0, 0.0) == 0.0);
    CHECK(vib.advance(5.0, 20.0, kRate) == doctest::Approx(20.0));
    // 速さを倍にすると、残りの 1/4 周が 1200 サンプル
    CHECK(std::fabs(skip(vib, 1199, 10.0, 20.0)) < 0.05);
}
