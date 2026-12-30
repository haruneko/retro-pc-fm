#include "doctest.h"

#include "alloc_counter.h"
#include "chip.h"
#include "chip_rate.h"
#include "chip_time.h"
#include "resampler.h"
#include "spectrum.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "rpf/synth.h"

using rpf::ChipTime;
using rpf::kChipRate;
using rpf::Resampler;

namespace {

constexpr double kRates[] = {44100.0, 48000.0, 88200.0, 96000.0, 192000.0};

// チップの k 回めの値(時刻 k / kChipRate)を source(k) で与えて、ホストの音にする
struct Rig {
    ChipTime time;
    Resampler resampler;
    std::int64_t clocks = 0;

    explicit Rig(double rate) {
        time.prepare(rate);
        resampler.prepare(rate);
        resampler.reset();
    }
    template <class Source>
    double next(Source&& source) {
        for (int n = time.advance(); n > 0; --n) resampler.push(source(++clocks));
        return resampler.next(time.lead());
    }
};

struct Sine {
    double freq;
    double operator()(std::int64_t k) const {
        return std::sin(2.0 * spectrum::kPi * std::fmod(freq * static_cast<double>(k) / kChipRate, 1.0));
    }
};

// 鳴り始めを捨てて測る
std::vector<double> steady(double freq, double rate, std::size_t n) {
    Rig rig(rate);
    for (int i = 0; i < 1000; ++i) rig.next(Sine{freq});
    std::vector<double> x(n);
    for (double& v : x) v = rig.next(Sine{freq});
    return x;
}

}  // namespace

TEST_CASE("チップの時間: 1 秒で進む回数がチップのレートと一致し、何秒たってもずれない") {
    for (double rate : kRates) {
        ChipTime time;
        time.prepare(rate);
        CAPTURE(rate);
        std::int64_t clocks = 0;
        const int hostRate = static_cast<int>(rate);
        for (int second = 1; second <= 30; ++second) {
            for (int i = 0; i < hostRate; ++i) clocks += time.advance();
            REQUIRE(clocks == static_cast<std::int64_t>(second) * rpf::kChipClockHz / rpf::kClocksPerChipSample);
        }
        CHECK(time.lead() == 0.0);  // 3 の倍数の秒数で、端数が元に戻る
    }
}

TEST_CASE("チップの時間: 1 サンプルに進むのは 0〜2 回で、lead はチップの時刻との差") {
    for (double rate : kRates) {
        ChipTime time;
        time.prepare(rate);
        CAPTURE(rate);
        std::int64_t clocks = 0;
        for (int i = 1; i <= 100000; ++i) {
            const int n = time.advance();
            clocks += n;
            REQUIRE(n >= 0);
            REQUIRE(n <= 2);
            REQUIRE(time.lead() >= 0.0);
            REQUIRE(time.lead() < 1.0);
            REQUIRE(std::fabs(i * kChipRate / rate - static_cast<double>(clocks) - time.lead()) < 1e-6);
        }
    }
}

TEST_CASE("チップの時間: サンプルレートは近い整数に丸め、ありえない値は 8000 Hz で止める") {
    CHECK(rpf::kChipClockHz == 3'993'600);  // 音程と時間の元。公開後に変えると、全部の音程が変わる
    CHECK(ChipTime::hostRate(44099.6) == 44100);
    CHECK(ChipTime::hostRate(44100.4) == 44100);
    CHECK(ChipTime::hostRate(8000.0) == 8000);
    for (double rate : {0.0, -1.0, 1.0, 7999.0}) {
        CAPTURE(rate);
        REQUIRE(ChipTime::hostRate(rate) == 8000);  // 0 のままだと、下の advance が終わらない
        ChipTime time;
        time.prepare(rate);
        std::int64_t clocks = 0;
        for (int i = 0; i < 24000; ++i) clocks += time.advance();
        CHECK(clocks == 3 * rpf::kChipClockHz / rpf::kClocksPerChipSample);
    }
    ChipTime near, exact;
    near.prepare(44099.6);
    exact.prepare(44100.0);
    for (int i = 0; i < 1000; ++i) {
        REQUIRE(near.advance() == exact.advance());
        REQUIRE(near.lead() == exact.lead());
    }
}

TEST_CASE("チップの時間: reset すると、作りたてと同じ列になる") {
    ChipTime a, b;
    a.prepare(44100.0);
    b.prepare(44100.0);
    for (int i = 0; i < 1001; ++i) a.advance();
    CHECK(a.lead() > 0.0);
    a.reset();
    for (int i = 0; i < 1000; ++i) {
        REQUIRE(a.advance() == b.advance());
        REQUIRE(a.lead() == b.lead());
    }
}

TEST_CASE("レート変換: 1 k〜20 kHz の通過が ±0.1 dB(100 Hz も)") {
    for (double rate : kRates) {
        double worst = 0.0, worstFreq = 0.0;
        for (double f = 0.0; f <= 20000.0; f += 1000.0) {
            const double freq = f == 0.0 ? 100.0 : f;
            const double db = spectrum::toDb(spectrum::amplitudeAt(steady(freq, rate, 1u << 13), freq, rate));
            CAPTURE(rate);
            CAPTURE(freq);
            CHECK(std::fabs(db) <= 0.1);
            if (std::fabs(db) > std::fabs(worst)) worst = db, worstFreq = freq;
        }
        MESSAGE("rate " << rate << " 通過のずれの最大 " << worst << " dB @ " << worstFreq << " Hz");
    }
}

TEST_CASE("レート変換: 遮断は min(ホスト, チップ) / 2 で、減り方は β = 8 の窓のもの(DESIGN §5.2)") {
    // 遮断から離れた所の減り方。核の長さが時間で決まっているので、どのサンプルレートでも同じ。
    // 値は、窓の変換の積分 0.5 - ∫ w(t) sin(2πdt) / (πt) dt を、別のプログラムで計算したもの
    constexpr double kInside[][2] = {{200.0, -4.032}, {1000.0, -0.378}};
    constexpr double kOutside[][2] = {{200.0, -8.604}, {1000.0, -27.416}};
    for (double rate : kRates) {
        CAPTURE(rate);
        const double cutoff = std::min(rate, kChipRate) / 2.0;
        for (const auto& [away, db] : kInside) {
            CAPTURE(away);
            const double freq = cutoff - away;
            CHECK(std::fabs(spectrum::toDb(spectrum::amplitudeAt(steady(freq, rate, 1u << 14), freq, rate)) - db) <=
                  0.02);
        }
        for (const auto& [away, db] : kOutside) {
            CAPTURE(away);
            // 外側の成分は、低いレートでは入力が折り返して、高いレートでは鏡像として、cutoff ± away に出る
            const bool folds = rate < kChipRate;
            const std::vector<double> x = steady(folds ? cutoff + away : cutoff - away, rate, 1u << 14);
            const double got = spectrum::amplitudeAt(x, folds ? cutoff - away : cutoff + away, rate);
            CHECK(std::fabs(spectrum::toDb(got) - db) <= 0.05);
        }
    }
}

TEST_CASE("レート変換: 20 kHz 以下に足す成分は -80 dB 以下(折り返し、表の粗さ)") {
    // 44.1 kHz では 24.1 kHz より上が 20 kHz 以下に折り返す。24.1 kHz より下は、折り返し先が 20 kHz より上。
    for (double rate : kRates) {
        double worst = 0.0, worstFreq = 0.0;
        for (double f = 250.0; f < kChipRate / 2.0; f += f < 24000.0 ? 2730.0 : 90.0) {
            const double got = spectrum::worstBesides(steady(f, rate, 1u << 13), f, rate);
            CAPTURE(rate);
            CAPTURE(f);
            CHECK(spectrum::toDb(got) <= -80.0);
            if (got > worst) worst = got, worstFreq = f;
        }
        MESSAGE("rate " << rate << " 足す成分の最悪 " << spectrum::toDb(worst) << " dB @ " << worstFreq << " Hz");
    }
}

TEST_CASE("レート変換: 88.2 kHz 以上で、鏡像(35.5 kHz 以上)は -80 dB 以下") {
    for (double rate : {88200.0, 96000.0, 192000.0}) {
        double worst = 0.0, worstFreq = 0.0;
        for (double f = 1000.0; f <= 20000.0; f += 1000.0) {
            const double got = spectrum::worstBesides(steady(f, rate, 1u << 13), f, rate, rate / 2.0);
            CAPTURE(rate);
            CAPTURE(f);
            CHECK(spectrum::toDb(got) <= -80.0);
            if (got > worst) worst = got, worstFreq = f;
        }
        MESSAGE("rate " << rate << " 鏡像の最悪 " << spectrum::toDb(worst) << " dB @ " << worstFreq << " Hz");
    }
}

TEST_CASE("レート変換: 遅れは latencySamples ちょうど(波形が、その分ずれた元の波と重なる)") {
    for (double rate : kRates) {
        const int latency = Resampler::latencySamples(rate);
        CAPTURE(rate);
        CHECK(latency == rpf::Synth::latencySamples(rate));
        CHECK(latency == static_cast<int>(std::ceil(0.00075 * rate - 1e-9)));
        for (double f : {441.0, 5000.0, 15000.0}) {
            Rig rig(rate);
            double worst = 0.0;
            for (int i = 0; i < 20000; ++i) {
                const double got = rig.next(Sine{f});
                // i 番めのサンプルの頭の時刻が i / rate。レジスタに書くのも、この時刻(DESIGN §4.4)
                const double want = std::sin(2.0 * spectrum::kPi * f * (i - latency) / rate);
                if (i > 500) worst = std::max(worst, std::fabs(got - want));
            }
            CAPTURE(f);
            CHECK(worst < 2e-3);  // 15 kHz で 1 サンプルの 1/1000 のずれに当たる
        }
    }
}

TEST_CASE("レート変換: 入力が 0 になってから、約 1.5 ms で厳密に 0(DESIGN §7)") {
    // 遅れ + 0.75 ms。最後の値がちょうどサンプルの境に来た時が一番長い。
    // 数は、0 でない最後のサンプルの番号(0 から)。個数では 1 つ多い 68 / 73 / 145 で、その後が厳密に 0。
    // DESIGN §7、§10.2 の 66 / 71 / 143 は、遅れの数え方の 1 サンプルと、止める位置による差が入っていない
    constexpr int kTails[][2] = {{44100, 67}, {48000, 72}, {96000, 144}};
    for (const auto& t : kTails) {
        for (bool restart : {false, true}) {  // stopAll のように、時間の端数だけを消す時も
            int longest = 0;
            for (int length = 1000; length < 1060; ++length) {
                Rig rig(t[0]);
                for (int i = 0; i < length; ++i) rig.next([](std::int64_t) { return 0.3; });
                if (restart) rig.time.reset();
                int last = 0;
                for (int i = 0; i < 400; ++i)
                    if (rig.next([](std::int64_t) { return 0.0; }) != 0.0) last = i;
                longest = std::max(longest, last);
            }
            CAPTURE(t[0]);
            CAPTURE(restart);
            CHECK(longest == t[1]);
        }
    }
}

TEST_CASE("レート変換: 余韻の後と reset の後は、初回とビット単位で同じ") {
    for (double rate : kRates) {
        Rig rig(rate);
        const auto play = [&rig] {
            rig.time.reset();
            rig.clocks = 0;
            std::vector<double> x;
            for (int i = 0; i < 2000; ++i) x.push_back(rig.next(Sine{1234.0}));
            return x;
        };
        const std::vector<double> first = play();
        for (int i = 0; i < 517; ++i) rig.next([](std::int64_t) { return 0.0; });
        CAPTURE(rate);
        CHECK(play() == first);
        rig.resampler.reset();
        rig.time.reset();
        CHECK(rig.resampler.next(0.0) == 0.0);
        CHECK(play() == first);
    }
}

TEST_CASE("チップとレート変換: どう区切って作っても同じ音で、確保しない") {
    const auto render = [](int block) {
        rpf::Chip chip;
        Rig rig(44100.0);
        constexpr std::uint8_t kSetup[][2] = {{0xB0, 0x07}, {0x30, 0x01}, {0x40, 0x00}, {0x50, 0x1F}, {0x80, 0x0F},
                                              {0x44, 0x7F}, {0x48, 0x7F}, {0x4C, 0x7F}, {0xA4, 0x24}, {0xA0, 0x10}};
        for (const auto& w : kSetup) chip.write(w[0], w[1]);
        std::vector<float> out(20000);
        const int total = static_cast<int>(out.size());
        const long before = allocationCount();
        for (int start = 0; start < total; start += block) {
            for (int i = start; i < std::min(start + block, total); ++i) {
                if (i == 1000) chip.write(0x28, 0xF0);
                if (i == 15000) chip.write(0x28, 0x00);
                out[static_cast<std::size_t>(i)] = static_cast<float>(
                    rig.next([&chip](std::int64_t) { return chip.clock() / rpf::Chip::kFullScale; }));
            }
        }
        CHECK(allocationCount() == before);
        return out;
    };
    const std::vector<float> whole = render(20000);
    CHECK(*std::max_element(whole.begin(), whole.end()) == doctest::Approx(8176.0 / 32768.0).epsilon(1e-3));
    for (int block : {1, 7, 64, 512, 4096}) CHECK(render(block) == whole);
}
