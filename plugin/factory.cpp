#include "ids.h"
#include "plugin.h"
#include "public.sdk/source/main/pluginfactory.h"

using namespace Steinberg;
using namespace Steinberg::Vst;

BEGIN_FACTORY_DEF("Hal@shurabaP", "https://github.com/haruneko/retro-pc-fm", "")
DEF_CLASS2(INLINE_UID_FROM_FUID(rpf::kPluginUid), PClassInfo::kManyInstances, kVstAudioEffectClass,
           "Retro-PC-FM", 0, PlugType::kInstrumentSynth, RPF_VERSION, kVstVersionString,
           rpf::Plugin::create)
END_FACTORY
