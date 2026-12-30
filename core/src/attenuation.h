#pragma once

#include "rpf/params.h"

namespace rpf {

// キャリアの TL に足す数(DESIGN §4.2、§3.14)。1 が約 0.75 dB。式は公開後に変えない。

// 届いた 0〜1 のベロシティ → 1〜127。段の境目が揺れないよう、後の計算は整数だけで行う。
int velocityToInt(double velocity) noexcept;

// ベロシティの分。velocity は 1〜127。
int velocityAttenuation(int velocity, VolumeSteps steps) noexcept;

// Volume の分。volume は 0〜127。
int volumeAttenuation(int volume) noexcept;

// エコーで下げている間の分。level は Echo Level の実値(-15〜0)。
int echoAttenuation(double level) noexcept;

}  // namespace rpf
