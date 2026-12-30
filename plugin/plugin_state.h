#pragma once

#include <array>

#include "tone_params.h"

namespace rpf {

// paramTable() の並びの実値。
using PlainValues = std::array<double, kParamCount>;
// 自作の音色 U01〜U64。
using UserTones = std::array<Tone, kNumUserTones>;
// 自作の音色ごとの「登録した」。初めの音色と同じ値のまま登録することもあるので、値とは別に覚える。
using StoredMarks = std::array<bool, kNumUserTones>;

// プラグインの状態の中身。
struct PluginState {
    PlainValues values;
    UserTones tones;
    StoredMarks isStored;
};

inline UserTones initialUserTones() noexcept {
    UserTones tones;
    tones.fill(kInitialTone);
    return tones;
}

}  // namespace rpf
