// 音色の一覧、登録、戻す、貼り付け(DESIGN §4.5、§6.7、§8.5)。
// 頼みごとの結果は、中核から返る前に自分のパラメータにも書く。
// 音声処理が止まっている間でも、画面と保存がすぐ合う。
// 編集として出さない変更は、保存していない変更があることだけをホストへ伝える(setDirty)。
#include <cstddef>

#include "plugin.h"

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace rpf {

namespace {

std::size_t at(int i) noexcept { return static_cast<std::size_t>(i); }

}  // namespace

TrackTone Plugin::trackTone(int track) {
    TrackTone tone;
    tone.number = toneNumber(track);
    for (int i = 0; i < toneParamCount(track); ++i) {
        tone.values[at(i)] = plainValue(toneParam(track, i));
    }
    return tone;
}

void Plugin::showTone(int track, const TrackTone& tone) {
    const auto show = [&](ParamId id, double plain) {
        setParamNormalized(static_cast<ParamID>(id), plainToNormalized(id, plain));
    };
    show(trackParam(track, TrackParam::Program), tone.number);
    for (int i = 0; i < toneParamCount(track); ++i) show(toneParam(track, i), tone.values[at(i)]);
}

void Plugin::takeTones() {
    for (int track = 0; track < kNumTracks; ++track) {
        TrackTone tone;
        if (!link_.takeWritten(track, tone)) continue;
        showTone(track, tone);
        isRestartDue_ = true;
    }
}

void Plugin::syncTones() {
    takeTones();
    if (componentHandler && isRestartDue_.exchange(false)) componentHandler->restartComponent(kParamValuesChanged);
}

// 一覧の音色。空きの番号と範囲外なら空。
std::optional<Tone> Plugin::listedTone(int number) const {
    if (number >= kFirstUserTone && number < kNumTones) return link_.userTones()[at(number - kFirstUserTone)];
    const Tone* const preset = presetTone(number);
    return preset ? std::optional(*preset) : std::nullopt;
}

std::string Plugin::voiceText(const TrackTone& tone) const {
    const std::optional<Tone> listed = listedTone(tone.number);
    const bool isEdited = listed && !hasSameTone(tone, calledTone(0, tone.number, *listed));
    return plainToText(trackParam(0, TrackParam::Program), tone.number) + (isEdited ? " *" : "");
}

void Plugin::pickTone(int track, int number) {
    const std::optional<Tone> tone = listedTone(number);
    if (!tone) return;
    syncTones();
    const TrackTone before = trackTone(track);
    beforePick_[at(track)] = before;
    const TrackTone called = calledTone(track, number, *tone);
    if (number == before.number) {
        // 値の変わらない編集は、ホストが捨てることがある。
        link_.call(track, called);
        showTone(track, called);
        setDirty(true);
        return;
    }
    link_.pick(track, called);
    showTone(track, called);
    const ParamId id = trackParam(track, TrackParam::Program);
    const auto tag = static_cast<ParamID>(id);
    beginEdit(tag);
    performEdit(tag, plainToNormalized(id, number));
    endEdit(tag);
}

const std::optional<TrackTone>& Plugin::toneBeforePick(int track) const {
    return beforePick_[at(track)];
}

void Plugin::restoreTone(int track) {
    std::optional<TrackTone>& before = beforePick_[at(track)];
    if (!before) return;
    link_.restore(track, *before);
    showTone(track, *before);
    before.reset();
    setDirty(true);
}

void Plugin::storeTone(int track, int index) {
    if (index < 0 || index >= kNumUserTones) return;
    syncTones();
    const Tone tone = effectiveTone(track, trackTone(track));
    const TrackTone called = calledTone(track, kFirstUserTone + index, tone);
    link_.store(index, tone, track, called);
    showTone(track, called);
    setDirty(true);
}

// ---- FM だけ

std::string Plugin::copyTone(int track) {
    syncTones();
    const TrackTone now = trackTone(track);
    return toneToText(now.number, effectiveTone(track, now));
}

bool Plugin::pasteTone(int track, std::string_view utf8) {
    Tone tone{};
    if (!textToTone(utf8, tone)) return false;
    syncTones();
    // 音色番号は変えない。書き換えはふつうの編集なので、ホストの取り消しと記録に乗る。
    const TrackTone pasted = calledTone(track, 0, tone);
    const auto tag = [&](int i) { return static_cast<ParamID>(toneParam(track, i)); };
    const int count = toneParamCount(track);
    startGroupEdit();
    for (int i = 0; i < count; ++i) beginEdit(tag(i));
    for (int i = 0; i < count; ++i) {
        const ParamValue value = plainToNormalized(toneParam(track, i), pasted.values[at(i)]);
        setParamNormalized(tag(i), value);
        performEdit(tag(i), value);
    }
    for (int i = 0; i < count; ++i) endEdit(tag(i));
    finishGroupEdit();
    return true;
}

}  // namespace rpf
