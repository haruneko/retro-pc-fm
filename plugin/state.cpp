#include "state.h"

#include <algorithm>
#include <cstddef>
#include <cstring>

#include "base/source/fstreamer.h"

using namespace Steinberg;

namespace rpf {

namespace {

constexpr char kMagic[4] = {'R', 'P', 'F', 'S'};
constexpr int32 kVersion = 1;
constexpr int kSavedItems = kToneItems + 1;  // 音色の値の後ろに「登録した」

struct Bank {
    UserTones tones = initialUserTones();
    StoredMarks isStored{};
};

bool writeBank(IBStreamer& s, const PluginState& state) {
    if (!s.writeInt32(kNumUserTones) || !s.writeInt32(kSavedItems)) return false;
    for (std::size_t n = 0; n < state.tones.size(); ++n) {
        for (int i = 0; i < kToneItems; ++i) {
            if (!s.writeInt16(toneItem(state.tones[n], i))) return false;
        }
        if (!s.writeInt16(state.isStored[n] ? 1 : 0)) return false;
    }
    return true;
}

// 途中で終わっていれば、全部を初期の音色にする。
Bank readBank(IBStreamer& s) {
    Bank bank;
    int32 count = 0;
    int32 items = 0;  // 後の版で項目が増えうるので、1 音色あたりの数も状態から読む
    if (!s.readInt32(count) || !s.readInt32(items) || items < 0) return bank;
    count = std::min<int32>(count, kNumUserTones);
    if (items == 0) return bank;
    for (int32 n = 0; n < count; ++n) {
        Tone& tone = bank.tones[static_cast<std::size_t>(n)];
        bool& isStored = bank.isStored[static_cast<std::size_t>(n)];
        for (int32 i = 0; i < items; ++i) {
            int16 value = 0;
            if (!s.readInt16(value)) return {};
            if (i < kToneItems) setToneItem(tone, i, value);
            else if (i == kToneItems) isStored = value != 0;
        }
        // 「登録した」が無い状態では、値から決める。
        if (items < kSavedItems) isStored = !isInitialTone(tone);
    }
    return bank;
}

}  // namespace

bool writeState(IBStream* stream, const PluginState& state) {
    if (!stream) return false;
    IBStreamer s(stream, kLittleEndian);
    int32 count = 0;
    for (const ParamInfo& p : paramTable()) count += p.isSaved ? 1 : 0;
    if (s.writeRaw(kMagic, sizeof kMagic) != static_cast<TSize>(sizeof kMagic)) return false;
    if (!s.writeInt32(kVersion) || !s.writeInt32(count)) return false;
    for (std::size_t i = 0; i < state.values.size(); ++i) {
        const ParamInfo& p = paramTable()[i];
        if (!p.isSaved) continue;
        if (!s.writeInt32u(static_cast<uint32>(p.id)) || !s.writeDouble(state.values[i])) return false;
    }
    return writeBank(s, state);
}

bool readState(IBStream* stream, PluginState& state) {
    if (!stream) return false;
    IBStreamer s(stream, kLittleEndian);
    char magic[4] = {};
    int32 version = 0;
    int32 count = 0;
    if (s.readRaw(magic, sizeof magic) != static_cast<TSize>(sizeof magic)) return false;
    if (std::memcmp(magic, kMagic, sizeof magic) != 0) return false;
    // 新しい版も同じ読み方で読む。
    if (!s.readInt32(version) || version < 1) return false;
    if (!s.readInt32(count) || count < 0) return false;

    PlainValues read{};
    for (std::size_t i = 0; i < read.size(); ++i) read[i] = paramTable()[i].defaultPlain;
    for (int32 n = 0; n < count; ++n) {
        uint32 id = 0;
        double plain = 0.0;
        if (!s.readInt32u(id) || !s.readDouble(plain)) return false;
        const ParamInfo* p = findParam(id);
        if (!p) continue;
        read[static_cast<std::size_t>(p - paramTable().data())] = clampPlain(p->id, plain);
    }
    state.values = read;
    const Bank bank = readBank(s);
    state.tones = bank.tones;
    state.isStored = bank.isStored;
    return true;
}

}  // namespace rpf
