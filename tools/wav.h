#pragma once

// 音を書き出す道具(listen-wav)が使う WAV の書き方。48 kHz、16 bit、モノラル。

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

constexpr int kWavRate = 48000;

using Samples = std::vector<std::int16_t>;

inline std::int16_t toSample(float v) {
    return static_cast<std::int16_t>(std::lround(std::clamp(v, -1.0f, 1.0f) * 32767.0f));
}

inline bool writeWav(const std::string& path, const Samples& samples) {
    std::ofstream f(path, std::ios::binary);
    const auto put = [&f](std::uint32_t value, int bytes) {
        for (int i = 0; i < bytes; ++i) f.put(static_cast<char>(value >> (8 * i) & 0xFF));
    };
    const auto bytes = static_cast<std::uint32_t>(samples.size() * 2);
    f << "RIFF";
    put(36 + bytes, 4);
    f << "WAVEfmt ";
    put(16, 4);
    put(1, 2);  // PCM
    put(1, 2);  // モノラル
    put(kWavRate, 4);
    put(kWavRate * 2, 4);
    put(2, 2);
    put(16, 2);
    f << "data";
    put(bytes, 4);
    for (std::int16_t s : samples) put(static_cast<std::uint16_t>(s), 2);
    f.close();
    return !f.fail();
}
