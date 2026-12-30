#pragma once

#include <array>
#include <cstdint>

#include "pitch.h"
#include "register_port.h"
#include "rpf/tones.h"

namespace rpf {

// チップの 1 チャンネルぶんのレジスタ(DESIGN §4.3)。
// 値を番地とビットに直し、最後に書いた値と同じなら書かない。
// 書く順を毎回同じにするため、writeTone → writePitch → writeKey の順に呼ぶ。
class ChannelRegs {
public:
    explicit ChannelRegs(int channel) noexcept;  // 0〜2

    // 控えを全部「まだ書いていない」にする。チップを作りたての状態に戻した時に呼ぶ。
    void forget() noexcept;

    // 音色の 42 個。tone は実効値。attenuation(0 以上)はキャリアの TL にだけ足す。
    void writeTone(RegisterPort& port, const Tone& tone, int attenuation) noexcept;

    // slotDetune は FM3 Slot Detune 1〜4。チャンネル 2 だけが使い、ほかは見ない。
    void writePitch(RegisterPort& port, const ChipPitch& pitch, int detune,
                    const std::int16_t (&slotDetune)[kNumOps]) noexcept;

    // 鍵は控えを持たず、いつも書く。
    void writeKey(RegisterPort& port, bool down) noexcept;

private:
    static constexpr int kUnwritten = -1;

    void writeOp(RegisterPort& port, int kind, int op, int data) noexcept;
    void writeFnum(RegisterPort& port, int slot, int block, int fnum) noexcept;

    int channel_;
    int feedbackAlg_;
    std::array<std::array<int, kNumOps>, 7> op_;  // $30〜$90 の 7 種類
    int mode_;                                    // $27。チャンネル 2 だけ
    // F-Number と BLOCK の 14 ビットの組。0 がチャンネルのもの、1〜3 は $A8〜$AA のもの。
    // 上位は下位を書いた時に効くので、片方だけを省かない(DESIGN §2.1)。
    std::array<int, 4> fnum_;
};

}  // namespace rpf
