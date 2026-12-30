#pragma once

#include <array>

#include "held_notes.h"
#include "poly.h"
#include "register_port.h"
#include "settings.h"
#include "voice.h"

namespace rpf {

// 原典のドライバーに当たる所(DESIGN §1.1、§3、§4)。ノートと設定から、いつ・何をチップに書くかを決める。
//
// ホストの 1 サンプル: beginSample → チップを 1 回進めるたびに chipClocked。
// prepare のほかは、オーディオスレッドから呼べる。
class Driver {
public:
    // オーディオスレッド以外から呼ぶ。鳴っている途中では呼ばない。
    void prepare(double sampleRate) noexcept;
    // plain は clampPlain を通した値。Mode を変えると、鳴っている音を全部キーオフにする(DESIGN §3.8)。
    void setParam(ParamId id, double plain) noexcept;
    void setTempo(double bpm) noexcept;  // 0 以下や非数は無視
    // 再生中か。止まった時は、エコーを終わらせる(DESIGN §3.14 の 5)。
    void setPlaying(bool playing) noexcept;
    void stopEchoes() noexcept;  // エコー中の声を全部キーオフにする
    void clearNotes() noexcept;  // 押さえている音と未処理のノートを消す
    // 声を初期状態に戻す。レジスタの控えも消えるので、チップも作りたてに戻すこと。
    void endVoices() noexcept;
    // 音色変更で track の音色を書き換える直前に呼ぶ。鳴っている音は、今の音色のまま鳴り終わる(DESIGN §4.5)。
    void keepTone(int track) noexcept;
    // 以下の 3 つは、範囲外を無視する(value は丸める)。
    void setBend(int source, double value) noexcept;
    void noteOn(int channel, int pitch, double velocity) noexcept;
    void noteOff(int channel, int pitch) noexcept;

    bool isActive(int voice) const noexcept;  // 鍵が押されているか(待ちとエコーの間を含む)
    // 出力 0 が続いていれば、全部の声を終わらせてよいか(Voice::mayEnd)。
    bool mayEnd(bool wasHeard) const noexcept;
    // 声が全部終わっていても、次の beginSample で音が始まりうるか。未処理のノートがある時と、
    // 止められた音を押さえたままのトラックで Arp がオンになった時。
    bool hasWork() const noexcept;
    // Track モードで鳴らさなかったノートオンの通算。
    unsigned ignoredNoteCount() const noexcept { return ignoredNotes_; }

    // 届いたノートを解き、レジスタを書く(DESIGN §4.4 の 1〜4)。
    void beginSample(RegisterPort& port) noexcept;
    // チップが 1 回進んだ後に呼ぶ。待っていた鍵を押す(同 5)。
    void chipClocked(RegisterPort& port) noexcept;

private:
    HeldNotes* notesOf(int channel) noexcept;  // 鳴らさないチャンネルなら nullptr
    void resolvePoly() noexcept;

    Settings settings_;
    std::array<HeldNotes, kNumTracks> trackNotes_;
    HeldNotes polyNotes_;
    Poly poly_;
    std::array<Voice, kNumTracks> voices_{Voice{0}, Voice{1}, Voice{2}};
    unsigned ignoredNotes_ = 0;
};

}  // namespace rpf
