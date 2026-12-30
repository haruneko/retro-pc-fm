#pragma once

#include "plugin_state.h"
#include "pluginterfaces/base/ibstream.h"

namespace rpf {

// 状態の形式は DESIGN §6.4。オーディオスレッドからは呼ばない。
bool writeState(Steinberg::IBStream* stream, const PluginState& state);
// 無い ID は初期値に、無い音色は初期の音色にする。保存しないパラメータの値は、呼ぶ側で使わない。
// 読めなければ false を返し、state を変えない。
bool readState(Steinberg::IBStream* stream, PluginState& state);

}  // namespace rpf
