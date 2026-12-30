#include "tone_params.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace rpf {

namespace {

constexpr TrackParam kKnobs[] = {TrackParam::Brightness, TrackParam::Attack, TrackParam::Decay,
                                 TrackParam::Release};
constexpr int kFirstKnob = kToneValues;
constexpr int kFirstSlotDetune = kToneValues + 4;

// 音色の項目ごとの、パラメータの範囲。まとめて受け渡す時に何度も引くので、表にしておく。
struct Range {
    int min;
    int max;
};
const std::array<Range, kToneItems> kRanges = [] {
    std::array<Range, kToneItems> ranges{};
    for (int i = 0; i < kToneItems; ++i) {
        const ParamInfo& p =
            *findParam(i < kToneValues ? toneParam(0, i) : slotDetuneParam(i - kToneValues));
        ranges[static_cast<std::size_t>(i)] = {static_cast<int>(p.minPlain),
                                               static_cast<int>(p.maxPlain)};
    }
    return ranges;
}();

const Range& rangeOf(int item) noexcept { return kRanges[static_cast<std::size_t>(item)]; }

}  // namespace

ParamId toneParam(int track, int i) noexcept {
    if (i == kToneAlg) return trackParam(track, TrackParam::Alg);
    if (i == kToneFb) return trackParam(track, TrackParam::Fb);
    if (i < kToneValues) {
        const int at = i - toneIndex(0, OpParam::Ar);
        return opParam(track, at / kNumOpParams, static_cast<OpParam>(at % kNumOpParams));
    }
    if (i < kFirstSlotDetune) return trackParam(track, kKnobs[i - kFirstKnob]);
    return slotDetuneParam(i - kFirstSlotDetune);
}

TrackTone calledTone(int track, int number, const Tone& tone) noexcept {
    TrackTone called;
    called.number = number;
    for (int i = 0; i < kToneValues; ++i) {
        called.values[static_cast<std::size_t>(i)] = tone.v[i] + rangeOf(i).min;
    }
    for (int i = kFirstSlotDetune; i < toneParamCount(track); ++i) {
        called.values[static_cast<std::size_t>(i)] = tone.slotDetune[i - kFirstSlotDetune];
    }
    return called;
}

bool hasSameTone(const TrackTone& a, const TrackTone& b) noexcept {
    return std::equal(a.values.begin(), a.values.begin() + kToneValues, b.values.begin());
}

bool isInitialTone(const Tone& tone) noexcept {
    for (int i = 0; i < kToneItems; ++i) {
        if (toneItem(tone, i) != toneItem(kInitialTone, i)) return false;
    }
    return true;
}

Tone effectiveTone(int track, const TrackTone& now) noexcept {
    const auto value = [&](int i) {
        return static_cast<int>(std::lround(now.values[static_cast<std::size_t>(i)]));
    };
    Tone tone{};
    for (int i = 0; i < kToneValues; ++i) {
        setToneItem(tone, i, value(i) - rangeOf(i).min);
    }
    for (int i = kFirstSlotDetune; i < toneParamCount(track); ++i) {
        setToneItem(tone, kToneValues + i - kFirstSlotDetune, value(i));
    }
    return effectiveTone(tone, ToneKnobs{value(kFirstKnob), value(kFirstKnob + 1),
                                         value(kFirstKnob + 2), value(kFirstKnob + 3)});
}

std::int16_t toneItem(const Tone& tone, int i) noexcept {
    return i < kToneValues ? static_cast<std::int16_t>(tone.v[i]) : tone.slotDetune[i - kToneValues];
}

void setToneItem(Tone& tone, int i, int value) noexcept {
    const Range& r = rangeOf(i);
    if (i < kToneValues) {
        // Tone::v は最小値を 0 として持つ(DT の -3〜+3 が 0〜6)。
        tone.v[i] = static_cast<std::uint8_t>(std::clamp(value, 0, r.max - r.min));
    } else {
        tone.slotDetune[i - kToneValues] = static_cast<std::int16_t>(std::clamp(value, r.min, r.max));
    }
}

}  // namespace rpf
