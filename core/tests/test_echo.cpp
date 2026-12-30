#include "echo.h"

#include <cmath>
#include <initializer_list>

#include "doctest.h"

using namespace rpf;

// 声とつないだ時の動きは test_effects.cpp。

TEST_CASE("Echo: Echo Time ちょうどのサンプル数で終わる") {
    for (double rate : {44100.0, 48000.0, 192000.0}) {
        for (double ms : {50.0, 123.4567, 400.0, 2000.0}) {
            CAPTURE(rate);
            CAPTURE(ms);
            EchoState echo;
            REQUIRE(echo.tryEnter(ms, rate));
            CHECK(echo.isEchoing());
            CHECK(echo.isLowered());
            long long n = 0;
            while (!echo.advance(false)) ++n;
            CHECK(n == std::llround(ms * rate / 1000.0));
            CHECK_FALSE(echo.isEchoing());
            CHECK(echo.isLowered());
            CHECK_FALSE(echo.advance(false));  // 終わりを伝えるのは 1 回だけ
        }
    }
}

TEST_CASE("Echo: 終わらせない間も数え、過ぎた後に終わらせるようにすると、その場で終わる") {
    EchoState echo;
    REQUIRE(echo.tryEnter(1.0, 48000.0));
    for (int i = 0; i < 1000; ++i) REQUIRE_FALSE(echo.advance(true));
    CHECK(echo.isEchoing());
    CHECK(echo.advance(false));
}

TEST_CASE("Echo: 停止の時に押されていた音は、エコーにならない。印は次の音で消える") {
    EchoState echo;
    CHECK_FALSE(echo.endForStop(true));
    CHECK_FALSE(echo.tryEnter(50.0, 48000.0));
    CHECK_FALSE(echo.isEchoing());
    CHECK_FALSE(echo.isLowered());
    echo.endForNextNote();
    REQUIRE(echo.tryEnter(50.0, 48000.0));
    CHECK(echo.endForStop(false));
    CHECK_FALSE(echo.isEchoing());
    CHECK(echo.isLowered());
}

TEST_CASE("Echo: エコーでない声は、止めても何も起きない") {
    EchoState echo;
    CHECK_FALSE(echo.endNow());
    CHECK_FALSE(echo.endForStop(false));
    CHECK_FALSE(echo.advance(false));
    // 押されていなかった声には印が付かない
    CHECK(echo.tryEnter(400.0, 48000.0));
    CHECK(echo.endNow());
    CHECK_FALSE(echo.endNow());
    CHECK(echo.isLowered());
}

TEST_CASE("Echo: 次の音が来た時に終わり、鍵を押す時に音量が戻る") {
    EchoState echo;
    REQUIRE(echo.tryEnter(1.0, 48000.0));
    echo.endForNextNote();
    CHECK_FALSE(echo.isEchoing());
    CHECK(echo.isLowered());
    for (int i = 0; i < 100; ++i) REQUIRE_FALSE(echo.advance(false));
    echo.restoreLevel();
    CHECK_FALSE(echo.isLowered());
}

TEST_CASE("Echo: reset で全部消える") {
    EchoState echo;
    echo.endForStop(true);
    echo.reset();
    REQUIRE(echo.tryEnter(400.0, 48000.0));
    echo.reset();
    CHECK_FALSE(echo.isEchoing());
    CHECK_FALSE(echo.isLowered());
    CHECK_FALSE(echo.advance(false));
}

TEST_CASE("Echo: 時間を過ぎても続いているエコーが分かる") {
    EchoState echo;
    CHECK_FALSE(echo.isOverdue());
    REQUIRE(echo.tryEnter(1.0, 48000.0));
    for (int i = 0; i < 48; ++i) {
        CHECK_FALSE(echo.isOverdue());
        REQUIRE_FALSE(echo.advance(true));
    }
    CHECK(echo.isOverdue());
    CHECK_FALSE(echo.advance(true));
    CHECK(echo.isOverdue());
    CHECK(echo.endNow());
    CHECK_FALSE(echo.isOverdue());
}
