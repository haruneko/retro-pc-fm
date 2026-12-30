#pragma once

#include "plugin.h"

namespace rpf::gui {

// 画面を作る。uidesc が読めなければ nullptr(ホストの代わりの一覧に任せる)。
Steinberg::IPlugView* createEditor(Plugin& plugin);

}  // namespace rpf::gui
