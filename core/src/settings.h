#pragma once

#include <array>
#include <cstddef>

#include "rpf/params.h"
#include "rpf/tones.h"

namespace rpf {

// 声が毎サンプル読む、今の設定の値。パラメータの実値を、使う形で持つ。

// 音色の元(DESIGN §4.5)。鳴る音色は effectiveTone(tone, knobs)。
// tone.slotDetune は、Track 3 のほかはいつも 0(Poly の声 3 が Track 1 の設定で鳴る時に効かないように。DESIGN §2.6)。
struct ToneSource {
    Tone tone{};
    ToneKnobs knobs;
};
bool operator==(const ToneSource& a, const ToneSource& b) noexcept;
inline bool operator!=(const ToneSource& a, const ToneSource& b) noexcept { return !(a == b); }

struct TrackSettings {
    ToneSource source;
    int volume = 0;
    bool vibrato = false;
    double vibratoDelayMs = 0.0;
    double vibratoRateHz = 0.0;
    double vibratoCents = 0.0;
    bool detune = false;
    int detuneSteps = 0;  // F-Number の段
    bool arp = false;
    bool echo = false;
    double echoLevel = 0.0;
};

struct Settings {
    static constexpr int kNumSources = 4;  // ベンドの届け先(DESIGN §3.5)

    Settings();  // どれも初期値にする
    // plain は clampPlain を通した値。音の設定でない ID(Program、Pitch Bend)は無視する。
    void set(ParamId id, double plain) noexcept;

    const TrackSettings& track(int i) const noexcept { return tracks[static_cast<std::size_t>(i)]; }
    double bend(int source) const noexcept { return bends[static_cast<std::size_t>(source)]; }
    // 高速切り替えの、これから始まる区間の長さ(サンプル)。
    double arpInterval() const noexcept;
    // 時間が来てもエコーを終わらせないか。止める手段の無い音を作らないため、再生中だけ(DESIGN §3.14)。
    bool holdsEcho() const noexcept { return echoEnd == EchoEnd::NextNote && playing; }

    Mode mode = Mode::Track;
    ArpMode arpMode = ArpMode::Time;
    double arpMs = 0.0;
    double arpQuarters = 0.0;
    ArpOrder arpOrder = ArpOrder::LowFirst;
    double bendRange = 0.0;
    VolumeSteps volumeSteps = VolumeSteps::Sixteen;
    bool velocity = false;
    double echoMs = 0.0;
    EchoEnd echoEnd = EchoEnd::Time;
    std::array<TrackSettings, kNumTracks> tracks{};

    // パラメータでないもの。
    double sampleRate = 44100.0;
    double bpm = 120.0;
    bool playing = false;
    std::array<double, kNumSources> bends{};  // -1〜+1
};

}  // namespace rpf
