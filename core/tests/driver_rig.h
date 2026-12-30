#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include "chip.h"
#include "chip_time.h"
#include "driver.h"
#include "register_log.h"

// Driver と Chip をつなぎ、レジスタの列と音の両方を見る小道具(DESIGN §10.3 の段階 5)。
class DriverRig {
public:
    using Writes = std::vector<RegisterWrite>;

    rpf::Driver driver;
    RegisterLog log;
    std::vector<int> sound;  // チップの値。チップの 1 サンプルに 1 つ

    explicit DriverRig(double sampleRate = 44100.0) : port_{log, chip_} {
        driver.prepare(sampleRate);
        time_.prepare(sampleRate);
    }

    // ホストのサンプルを count 個ぶん進める(DESIGN §4.4)。
    void run(int count = 1) {
        for (int i = 0; i < count; ++i) {
            driver.beginSample(port_);
            for (int n = time_.advance(); n > 0; --n) {
                sound.push_back(chip_.clock());
                ++log.chip;
                driver.chipClocked(port_);
            }
            ++log.host;
        }
    }

    void set(rpf::ParamId id, double plain) { driver.setParam(id, plain); }
    void set(int track, rpf::TrackParam p, double plain) { set(rpf::trackParam(track, p), plain); }
    // 音色の 42 個を書く。FM3 Slot Detune は Track 3 だけ。
    void setTone(int track, const rpf::Tone& tone) {
        set(track, rpf::TrackParam::Alg, tone.v[rpf::kToneAlg]);
        set(track, rpf::TrackParam::Fb, tone.v[rpf::kToneFb]);
        for (int op = 0; op < rpf::kNumOps; ++op) {
            for (int i = 0; i < rpf::kNumOpParams; ++i) {
                const auto p = static_cast<rpf::OpParam>(i);
                set(rpf::opParam(track, op, p), tone.v[rpf::toneIndex(op, p)] - (p == rpf::OpParam::Dt ? 3 : 0));
            }
            if (track == 2) set(rpf::slotDetuneParam(op), tone.slotDetune[op]);
        }
    }
    void on(int pitch, int channel = 0, int velocity = 127) { driver.noteOn(channel, pitch, velocity / 127.0); }
    void off(int pitch, int channel = 0) { driver.noteOff(channel, pitch); }

    // 今までに書かれた列を取り出す。
    Writes take() {
        note();
        noted_ = 0;
        return log.take();
    }
    // レジスタの中身。書かれていなければ -1。
    int reg(int address) {
        note();
        return registers_[static_cast<std::size_t>(address)];
    }
    // 最後に書いたのが「押す」か。
    bool isKeyDown(int channel) {
        note();
        return keyDown_[static_cast<std::size_t>(channel)];
    }
    // チャンネルの F-Number と BLOCK の組。
    int pitchPair(int channel) { return reg(0xA4 + channel) << 8 | reg(0xA0 + channel); }

    int peakSince(std::size_t start) const {
        int peak = 0;
        for (std::size_t i = start; i < sound.size(); ++i) peak = std::max(peak, std::abs(sound[i]));
        return peak;
    }

private:
    // まだ見ていない書き込みを控えに写す。
    void note() {
        for (; noted_ < log.writes.size(); ++noted_) {
            const RegisterWrite& w = log.writes[noted_];
            registers_[static_cast<std::size_t>(w.address)] = w.data;
            if (w.address == 0x28) keyDown_[static_cast<std::size_t>(w.data & 3)] = w.data >= 0xF0;
        }
    }

    // 記録しながら、本物にも書く。
    struct Tee final : rpf::RegisterPort {
        RegisterLog& log;
        rpf::Chip& chip;
        Tee(RegisterLog& l, rpf::Chip& c) : log(l), chip(c) {}
        void write(std::uint8_t address, std::uint8_t data) noexcept override {
            log.write(address, data);
            chip.write(address, data);
        }
    };

    rpf::Chip chip_;
    rpf::ChipTime time_;
    Tee port_;
    std::size_t noted_ = 0;
    std::vector<int> registers_ = std::vector<int>(256, -1);
    std::array<bool, 4> keyDown_{};
};

// 書き込みの列の中の、鍵($28)の出来事。
struct KeyEvent {
    int channel;
    bool down;
    long host;
    long chip;
};
inline std::vector<KeyEvent> keysOf(const DriverRig::Writes& writes, int channel = -1) {
    std::vector<KeyEvent> keys;
    for (const RegisterWrite& w : writes) {
        if (w.address != 0x28 || (channel >= 0 && (w.data & 3) != channel)) continue;
        keys.push_back({w.data & 3, w.data >= 0xF0, w.host, w.chip});
    }
    return keys;
}

// $28 以外で、そのチャンネルに属する番地か。$27 と $A8〜$AE はチャンネル 2 のもの。
inline bool belongsTo(int address, int channel) {
    if (address == 0x27 || (address >= 0xA8 && address <= 0xAE)) return channel == 2;
    return address != 0x28 && (address & 3) == channel;
}

// 音程の F-Number と BLOCK の組。
inline int pairOf(double pitch, int steps = 0) {
    const rpf::ChipPitch p = rpf::toChipPitch(pitch);
    return p.block << 11 | rpf::shiftedFnum(p, steps);
}
