#pragma once

#include <vector>

#include "rpf/params.h"
#include "rpf/tones.h"

// 中核の代わり。接続部のテスト(rpf_plugin_unit_tests)は、rpf::Synth の実体をこれに差し替えて、
// 「どの順で何を呼んだか」を見る。音は作らない。値と音色変更だけは、中核と同じ約束で動く(DESIGN §4.5)。
namespace fake {

enum class Kind {
    Prepare, Reset, StopAll, SetParam, Program, UserTone, Playing, Tempo, NoteOn, NoteOff, Bend, Render
};

// 使わない欄は 0。
struct Call {
    Kind kind;
    int a = 0;       // ID の番号、トラック、自作の音色の番号、チャンネル、source、サンプル数
    int b = 0;       // 音色番号、音程
    double x = 0.0;  // 値、ベロシティ
};
bool operator==(const Call& l, const Call& r);

// 一番後に作られた Synth のもの。
std::vector<Call>& calls();
const rpf::Tone& userTone(int index);
double& param(rpf::ParamId id);
void setSilent(bool isSilent);
// あと count サンプル render したら、無音かどうかが入れ替わる。
void toggleSilentAfter(int count);
void setTrackActive(int track, bool isActive);
void setIgnoredNotes(unsigned count);

}  // namespace fake
