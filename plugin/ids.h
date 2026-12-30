#pragma once
#include "pluginterfaces/base/funknown.h"

namespace rpf {

// 公開後は変えない。変えると既存の曲が開けなくなる(REQUIREMENTS「配布」)。
static const Steinberg::FUID kPluginUid(0x6929C33C, 0x17E04A55, 0xBF4EB678, 0x80679B31);

}  // namespace rpf
