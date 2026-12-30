#pragma once

#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "rpf/params.h"

// ホストの届け方しだいで変わる所を、ここだけに集める(DESIGN §10.4)。
// 今の値は VST3 の約束どおりの形。記録用プラグインの結果が違えば、その行だけ直す。
namespace rpf::host_policy {

// ノートは、チャンネルもベロシティも、イベントの値をそのまま中核へ渡す。
// オートメーションとベンドの点の間は補間しない(process_block.cpp が、届いた点をその位置で適用する)。

// 1 回の処理で受ける、パラメータの列の上限。
// パラメータの数 + チャンネルごとに同じ ID の列を分けて渡すホストの分(ベンド 13、音色変更 13) + 余裕。
inline constexpr int kMaxQueues = 256;
static_assert(kMaxQueues >= kParamCount + 48);

// MIDI のチャンネル 0〜15 のノートと音色変更が行くトラック。無ければ -1。
constexpr int trackOfChannel(int channel) noexcept {
    return channel >= 0 && channel < kNumTracks ? channel : -1;
}

// 音色変更をコントロールチェンジで受ける時の番号(DESIGN §6.2 の道 3)。
// 道 1 と 2 で届かないと分かった時だけ kCtrlGPC1(16)にする。-1 は「受けない」。
inline constexpr int kProgramController = -1;

// IMidiMapping の答え。割り当てが無ければ false を返し id を変えない。
constexpr bool midiControllerParam(int bus, int channel, int controller, ParamId& id) noexcept {
    if (bus != 0 || channel < 0 || channel > 15) return false;
    const int track = trackOfChannel(channel);
    if (controller == Steinberg::Vst::kPitchBend) {
        constexpr ParamId kBends[] = {ParamId::PitchBend1, ParamId::PitchBend2, ParamId::PitchBend3};
        id = track >= 0 ? kBends[track] : ParamId::PitchBendOthers;
        return true;
    }
    // kCtrlProgramChange で聞くのは約束の道ではない(道 2)。答えても害は無い。
    if (track >= 0 && (controller == Steinberg::Vst::kCtrlProgramChange ||
                       (kProgramController >= 0 && controller == kProgramController))) {
        id = trackParam(track, TrackParam::Program);
        return true;
    }
    return false;
}

// 届いた音色変更で音色を読み込むか。previous は、そのトラックに前に届いた番号(無ければ -1)。
// 同じ値を繰り返し送るホストなら、previous != number にする(DESIGN §4.5)。
constexpr bool shouldLoadProgram(int /*previous*/, int /*number*/) noexcept { return true; }

// ホストが再生中か。印が揺れるホストなら、いつも false にする(stopAll も呼ばれなくなる)。
inline bool isPlaying(const Steinberg::Vst::ProcessContext* context) noexcept {
    return context && (context->state & Steinberg::Vst::ProcessContext::kPlaying) != 0;
}

// 余韻は RR で決まり、一番長いと 3 分を超える。書き出しが終わらないホストなら、決め打ちの長さにする。
inline constexpr Steinberg::uint32 kTailSamples = Steinberg::Vst::kInfiniteTail;

}  // namespace rpf::host_policy
