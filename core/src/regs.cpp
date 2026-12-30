#include "regs.h"

#include <algorithm>

namespace rpf {

namespace {

// オペレーター 1〜4 の番地の差。2 と 3 が入れ替わる(DESIGN §2.1)。
constexpr int kOpOffset[kNumOps] = {0, 8, 4, 12};

// F-Number の下位の番地。上位は 4 つ上。0 がチャンネルのもの、1〜3 がチャンネル 3 のオペレーター別。
constexpr int kFnumAddress[] = {0xA0, 0xA8, 0xA9, 0xAA};
// チャンネル 3 のオペレーター 1〜4 が使う、上の表の場所。4 はチャンネルのものを使う。
constexpr int kOpFnumSlot[kNumOps] = {2, 3, 1, 0};

// Tone の 0〜6(-3〜+3)→ レジスタの 0〜7。負は 4 + 大きさ。
constexpr int dtBits(int value) noexcept { return value >= 3 ? value - 3 : 7 - value; }

// Tone の 0(オフ)、1〜8(形 0〜7)→ 有効のビット + 形。
constexpr int ssgEgBits(int value) noexcept { return value == 0 ? 0 : 8 | (value - 1); }

void write(RegisterPort& port, int address, int data) noexcept {
    port.write(static_cast<std::uint8_t>(address), static_cast<std::uint8_t>(data));
}

void writeIfChanged(RegisterPort& port, int& last, int address, int data) noexcept {
    if (last == data) return;
    last = data;
    write(port, address, data);
}

}  // namespace

ChannelRegs::ChannelRegs(int channel) noexcept : channel_(channel) { forget(); }

void ChannelRegs::forget() noexcept {
    feedbackAlg_ = kUnwritten;
    for (auto& kind : op_) kind.fill(kUnwritten);
    mode_ = kUnwritten;
    fnum_.fill(kUnwritten);
}

void ChannelRegs::writeTone(RegisterPort& port, const Tone& tone, int attenuation) noexcept {
    const int alg = tone.v[kToneAlg];
    writeIfChanged(port, feedbackAlg_, 0xB0 + channel_, tone.v[kToneFb] << 3 | alg);
    for (int op = 0; op < kNumOps; ++op) {
        const auto value = [&](OpParam p) -> int { return tone.v[toneIndex(op, p)]; };
        const int added = isCarrier(alg, op) ? attenuation : 0;
        writeOp(port, 0, op, dtBits(value(OpParam::Dt)) << 4 | value(OpParam::Ml));
        writeOp(port, 1, op, std::min(value(OpParam::Tl) + added, 127));
        writeOp(port, 2, op, value(OpParam::Ks) << 6 | value(OpParam::Ar));
        writeOp(port, 3, op, value(OpParam::Dr));
        writeOp(port, 4, op, value(OpParam::Sr));
        writeOp(port, 5, op, value(OpParam::Sl) << 4 | value(OpParam::Rr));
        writeOp(port, 6, op, ssgEgBits(value(OpParam::SsgEg)));
    }
}

void ChannelRegs::writePitch(RegisterPort& port, const ChipPitch& pitch, int detune,
                             const std::int16_t (&slotDetune)[kNumOps]) noexcept {
    if (channel_ == 2) {
        const bool isSplit = std::any_of(slotDetune, slotDetune + kNumOps, [](int d) { return d != 0; });
        writeIfChanged(port, mode_, 0x27, isSplit ? 0x40 : 0x00);
        if (isSplit) {
            for (int op = 0; op < kNumOps; ++op) {
                writeFnum(port, kOpFnumSlot[op], pitch.block, shiftedFnum(pitch, detune + slotDetune[op]));
            }
            return;
        }
    }
    writeFnum(port, 0, pitch.block, shiftedFnum(pitch, detune));
}

void ChannelRegs::writeKey(RegisterPort& port, bool down) noexcept {
    write(port, 0x28, (down ? 0xF0 : 0x00) | channel_);
}

void ChannelRegs::writeOp(RegisterPort& port, int kind, int op, int data) noexcept {
    int& last = op_[static_cast<std::size_t>(kind)][static_cast<std::size_t>(op)];
    writeIfChanged(port, last, 0x30 + 0x10 * kind + kOpOffset[op] + channel_, data);
}

void ChannelRegs::writeFnum(RegisterPort& port, int slot, int block, int fnum) noexcept {
    int& last = fnum_[static_cast<std::size_t>(slot)];
    const int pair = block << 11 | fnum;
    if (last == pair) return;
    last = pair;
    const int address = kFnumAddress[slot] + (slot == 0 ? channel_ : 0);
    write(port, address + 4, pair >> 8);
    write(port, address, pair & 0xFF);
}

}  // namespace rpf
