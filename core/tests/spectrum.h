#pragma once

// 測定の小道具。テスト専用。

#include <cmath>
#include <complex>
#include <cstddef>
#include <vector>

namespace spectrum {

constexpr double kPi = 3.14159265358979323846;

inline double toDb(double ratio) { return 20.0 * std::log10(ratio + 1e-30); }

inline double midiToHz(double note) { return 440.0 * std::pow(2.0, (note - 69.0) / 12.0); }

inline double besselI0(double x) {
    double sum = 1.0, term = 1.0;
    for (int k = 1; k < 200; ++k) {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
        if (term < sum * 1e-17) break;
    }
    return sum;
}

// 漏れが -150 dB を下回る窓。山の幅は片側 kLobeBins に収まる。
constexpr double kWindowBeta = 20.0;
constexpr double kLobeBins = 12.0;

inline const std::vector<double>& window(std::size_t n) {
    static std::vector<double> w;  // 計算が重いので、同じ長さが続く間は使い回す
    if (w.size() == n) return w;
    w.resize(n);
    const double top = besselI0(kWindowBeta);
    for (std::size_t i = 0; i < n; ++i) {
        const double r = 2.0 * static_cast<double>(i) / static_cast<double>(n - 1) - 1.0;
        w[i] = besselI0(kWindowBeta * std::sqrt(std::fmax(0.0, 1.0 - r * r))) / top;
    }
    return w;
}

// 単一周波数の振幅(正弦波の山の高さ)。freq = 0 なら直流の大きさ。
inline double amplitudeAt(const std::vector<double>& x, double freq, double sampleRate) {
    const std::vector<double>& w = window(x.size());
    double re = 0.0, im = 0.0, sum = 0.0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        const double a = 2.0 * kPi * freq / sampleRate * static_cast<double>(i);
        re += x[i] * w[i] * std::cos(a);
        im -= x[i] * w[i] * std::sin(a);
        sum += w[i];
    }
    return (freq == 0.0 ? 1.0 : 2.0) * std::hypot(re, im) / sum;
}

// 全域の振幅。長さは 2 の冪。戻り値の [i] は i * sampleRate / 長さ の成分。
inline std::vector<double> amplitudes(const std::vector<double>& x) {
    const std::size_t n = x.size();
    const std::vector<double>& w = window(n);
    std::vector<std::complex<double>> a(n);
    double sum = 0.0;
    for (std::size_t i = 0, r = 0; i < n; ++i) {
        a[r] = x[i] * w[i];
        sum += w[i];
        std::size_t bit = n >> 1;
        for (; r & bit; bit >>= 1) r ^= bit;
        r ^= bit;
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const std::size_t half = len / 2;
        for (std::size_t k = 0; k < half; ++k) {
            const auto tw = std::polar(1.0, -2.0 * kPi * static_cast<double>(k) / static_cast<double>(len));
            for (std::size_t i = k; i < n; i += len) {
                const auto u = a[i], v = a[i + half] * tw;
                a[i] = u + v;
                a[i + half] = u - v;
            }
        }
    }
    std::vector<double> out(n / 2 + 1);
    for (std::size_t i = 0; i < out.size(); ++i) out[i] = 2.0 * std::abs(a[i]) / sum;
    return out;
}

// limitHz 以下で、freq の成分を除いた最大の振幅。freq が範囲の外なら、範囲の全部を見る。
inline double worstBesides(const std::vector<double>& x, double freq, double sampleRate, double limitHz = 20000.0) {
    const std::vector<double> a = amplitudes(x);
    const double binHz = sampleRate / static_cast<double>(x.size());
    double worst = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        const double f = static_cast<double>(i) * binHz;
        if (f > limitHz || std::fabs(f - freq) <= kLobeBins * binHz) continue;
        worst = std::fmax(worst, a[i]);
    }
    return worst;
}

}  // namespace spectrum
