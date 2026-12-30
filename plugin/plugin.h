#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "process_block.h"
#include "public.sdk/source/vst/vstsinglecomponenteffect.h"
#include "rpf/synth.h"
#include "tone_link.h"

namespace rpf {

// VST3 の呼び出しを中核の呼び出しに変えるだけ。音の計算はしない(DESIGN §1.1)。
class Plugin : public Steinberg::Vst::SingleComponentEffect, public Steinberg::Vst::IMidiMapping {
public:
    Plugin();
    static Steinberg::FUnknown* create(void*);

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API setBusArrangements(
        Steinberg::Vst::SpeakerArrangement* inputs, Steinberg::int32 numIns,
        Steinberg::Vst::SpeakerArrangement* outputs, Steinberg::int32 numOuts) override;
    Steinberg::tresult PLUGIN_API setActive(Steinberg::TBool state) override;
    Steinberg::tresult PLUGIN_API setProcessing(Steinberg::TBool state) override;
    Steinberg::uint32 PLUGIN_API getLatencySamples() override;
    Steinberg::uint32 PLUGIN_API getTailSamples() override;
    Steinberg::tresult PLUGIN_API process(Steinberg::Vst::ProcessData& data) override;
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* state) override;
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* state) override;
    Steinberg::tresult PLUGIN_API setParamNormalized(Steinberg::Vst::ParamID tag,
                                                     Steinberg::Vst::ParamValue value) override;
    // 自分の画面での編集は、必ずここを通す(DESIGN §6.3)。先に setParamNormalized を呼ぶ。
    Steinberg::tresult performEdit(Steinberg::Vst::ParamID tag, Steinberg::Vst::ParamValue value) override;
    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString name) override;

    Steinberg::tresult PLUGIN_API getUnitByBus(Steinberg::Vst::MediaType type,
                                               Steinberg::Vst::BusDirection dir,
                                               Steinberg::int32 busIndex, Steinberg::int32 channel,
                                               Steinberg::Vst::UnitID& unitId) override;
    Steinberg::tresult PLUGIN_API getMidiControllerAssignment(
        Steinberg::int32 busIndex, Steinberg::int16 channel,
        Steinberg::Vst::CtrlNumber midiControllerNumber, Steinberg::Vst::ParamID& id) override;

    // ---- 画面からの頼みごと(中身は plugin_tones.cpp)。画面のスレッドから呼ぶ。track は 0〜2。
    // 音色変更で書き換わった値を、自分のパラメータへ写す。画面のタイマーと、画面を開く時に呼ぶ。
    void syncTones();
    // 一覧で音色を選ぶ。直前の値を覚える。今と同じ番号なら、一覧の値に読み込み直す。
    void pickTone(int track, int number);
    // pickTone の直前の値。無ければ空。restoreTone で戻すと消える。
    const std::optional<TrackTone>& toneBeforePick(int track) const;
    void restoreTone(int track);
    int toneNumber(int track) { return static_cast<int>(plainValue(trackParam(track, TrackParam::Program))); }
    // 番号と名前。一覧の値から直してあれば、後ろに * が付く(DESIGN §8.5)。
    std::string voiceText(const TrackTone& tone) const;
    std::string voiceText(int track) { return voiceText(trackTone(track)); }
    // 今鳴る音を自作の音色 index(0〜63)に登録し、そのトラックで呼ぶ。
    void storeTone(int track, int index);
    UserTones userTones() const { return link_.userTones(); }
    StoredMarks storedMarks() const { return link_.storedMarks(); }  // 一度でも登録したか
    // クリップボードに出し入れする文字(FM だけ)。貼り付けは、読めなければ false を返し何も変えない。
    std::string copyTone(int track);
    bool pasteTone(int track, std::string_view utf8);

    // 画面の明かりと印(DESIGN §8.6)。最後に終わった process の時の値。
    bool isTrackActive(int track) const noexcept;
    unsigned ignoredNoteCount() const noexcept;

    // 画面の詳細で見るトラック(0〜2。FM だけ)。画面を閉じても覚えているが、保存はしない(DESIGN §8.4)。
    int shownTrack() const noexcept { return shownTrack_; }
    void showTrack(int track) noexcept { shownTrack_ = track; }

    OBJ_METHODS(Plugin, SingleComponentEffect)
    DEFINE_INTERFACES
        DEF_INTERFACE(IMidiMapping)
    END_DEFINE_INTERFACES(SingleComponentEffect)
    REFCOUNT_METHODS(SingleComponentEffect)

private:
    double plainValue(ParamId id);
    std::optional<Tone> listedTone(int number) const;
    TrackTone trackTone(int track);
    void showTone(int track, const TrackTone& tone);
    void clearLights() noexcept;
    void takeTones();  // syncTones のうち、写す所だけ。ホストは呼び返さない

    Synth synth_;
    ToneLink link_;
    BlockProcessor processor_{synth_, link_};
    std::optional<Steinberg::uint32> reportedLatency_;
    std::array<std::optional<TrackTone>, kNumTracks> beforePick_;
    std::atomic<bool> isRestartDue_{false};  // 写した値を、ホストへまだ知らせていない
    std::array<std::atomic<bool>, kNumTracks> isTrackActive_{};
    std::atomic<unsigned> ignoredNoteCount_{0};
    int shownTrack_ = 0;
};

}  // namespace rpf
