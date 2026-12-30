#pragma once

#include <array>
#include <cstdint>

#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "rpf/params.h"

namespace rpf {

class Synth;
class ToneLink;

// 1 ブロックの変更をサンプル位置の順に中核へ渡しながら render する(DESIGN §6.3)。
// オーディオスレッドで呼ぶ。確保・ロック・例外なし。
class BlockProcessor {
public:
    BlockProcessor(Synth& synth, ToneLink& link) noexcept : synth_(synth), link_(link) {}

    void process(Steinberg::Vst::ProcessData& data) noexcept;
    // 処理が止まっていた後の初めのブロックを、再生の開始として扱う。
    void reset() noexcept;

private:
    void followTransport(const Steinberg::Vst::ProcessData& data) noexcept;
    void applyPoint(ParamId id, double normalized, std::int32_t offset) noexcept;
    void sendTone(int track, std::int32_t offset, Steinberg::Vst::IParameterChanges& output) noexcept;
    // 音色変更で書き換わった値を、操作側とホストへ返す。後の点で変わった分も入るよう、ブロックの終わりに呼ぶ。
    void returnTones(const Steinberg::Vst::ProcessData& data) noexcept;

    Synth& synth_;
    ToneLink& link_;
    // このブロックの音色変更。
    struct Returning {
        bool isPublished = false;  // 操作側へ返す
        std::int32_t offset = -1;  // ホストへ出す点の位置。負なら出さない
    };
    std::array<Returning, kNumTracks> returning_{};
    std::array<int, kNumTracks> lastProgram_{-1, -1, -1};
    bool isPlaying_ = false;
};

}  // namespace rpf
