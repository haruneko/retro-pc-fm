#pragma once

#include <cstdint>

#include "echo.h"
#include "held_notes.h"
#include "pitch.h"
#include "register_port.h"
#include "regs.h"
#include "settings.h"
#include "stepper.h"
#include "vibrato.h"

namespace rpf {

// 声 1 つ = チップの 1 チャンネル(DESIGN §3.3、§3.7、§3.14、§4.1)。
//
// ホストの 1 サンプルの順番(DESIGN §4.4): follow(Track モード)か strike / keyOff(Poly)
// → advance → updateKey → updateRegisters → チップが 1 回進むたびに chipClocked。
class Voice {
public:
    explicit Voice(int channel) noexcept : regs_(channel) {}

    // Track モードの 1 位置ぶん。受け口を解き、1 トラック 1 音か高速切り替えの決まりで鳴らす。
    // 未処理のノートが無くても、毎サンプル呼ぶ(高速切り替えの時計を見るため)。
    void follow(HeldNotes& notes, int track, const Settings& s) noexcept;

    // 鳴らし直し。鍵を押すのは、離すと書いた後にチップが 1 回進んでから。
    // source はベンドの届け先、track は設定を読むトラック。
    void strike(int pitch, int velocity, int source, int track, const Settings& s) noexcept;
    // 押されている音が無くなった。Echo がオンで mayEcho なら、キーオフの代わりにエコーに入る。
    void keyOff(const Settings& s, bool mayEcho) noexcept;
    // 押されていてもエコー中でも、キーオフにする。鳴らし直しの待ちの最中なら、押さずに終わる。
    void release() noexcept;
    void endEcho() noexcept;      // エコー中ならキーオフにする
    void stopPlaying() noexcept;  // 再生が止まった(DESIGN §3.14 の 5)
    // track の音色が変わる直前に呼ぶ。track の設定で鳴っている音に、今の音色の写しを持たせる(DESIGN §4.5)。
    void keepTone(int track, const Settings& s) noexcept;

    void advance(const Settings& s) noexcept;  // ビブラートとエコーの時間を 1 サンプル進める
    void updateKey(RegisterPort& port, const Settings& s) noexcept;
    void updateRegisters(RegisterPort& port, const Settings& s) noexcept;
    void chipClocked(RegisterPort& port, const Settings& s) noexcept;

    // 鍵が押されているか。鳴らし直しの待ちと、エコーの間を含む。
    bool isActive() const noexcept { return waiting_ || keyDown_; }
    // 出力 0 が続いていれば、終わらせてよい声か。wasHeard は、最後に鍵を押した後に音が出たか。
    // 時間を過ぎても続いているエコーは、立ち上がった後なら終わらせる(DESIGN §3.14 の 5b)。
    // wasHeard だけでは、ほかの声の余韻が聞こえた時に、まだ音の出ていない声まで終わらせてしまう。
    bool mayEnd(bool wasHeard) const noexcept {
        return !isActive() || (wasHeard && riseLeft_ == 0 && echo_.isOverdue());
    }

private:
    // 「来た音」と「鳴っている音」は別々に持つ。待ちの間に離された時、鳴っている音が何も変わらないように。
    struct Note {
        int pitch = -1;  // 無ければ -1
        int velocity = 0;
        int bendSource = 0;
        int track = 0;  // 設定を読むトラック(cfgTrack。DESIGN §3.1)
        Vibrato vibrato;
        double cents = 0.0;  // このサンプルのビブラートの値
        // 音色変更の前に鳴らした音は、トラックでなく写しから音色を読む(DESIGN §4.5)。
        bool keepsTone = false;
        ToneSource kept;

        const ToneSource& source(const TrackSettings& t) const noexcept { return keepsTone ? kept : t.source; }
    };

    Note& current() noexcept { return waiting_ ? next_ : note_; }
    void startStepping(const HeldNotes& notes, const Settings& s) noexcept;
    void press(RegisterPort& port, const Settings& s) noexcept;
    void writeTone(RegisterPort& port, const Settings& s) noexcept;
    void writePitch(RegisterPort& port, const Settings& s) noexcept;

    Note note_;  // 鳴っている音。離した後も残る
    Note next_;  // 来た音。waiting_ の間だけ意味を持つ
    bool pressed_ = false;

    bool waiting_ = false;   // 鳴らし直しの待ちの最中か
    bool keyUpDue_ = false;  // 次の updateKey で鍵を離すか
    bool keyDown_ = false;   // 最後に書いたのが「押す」か
    bool offFresh_ = false;  // 「離す」と書いた後、チップがまだ進んでいないか

    EchoState echo_;

    bool stepping_ = false;  // 高速切り替えで音程を決めているか
    Stepper stepper_;
    NoteGroup group_;        // エコーの間に回す、離す直前の和音

    ChannelRegs regs_;
    // 最後にレジスタを作った時の元。変わった時だけ作り直す。
    ToneSource toneSource_;
    int attenuation_ = -1;
    double pitch_ = -1000.0;
    ChipPitch chipPitch_{};

    // 音色の立ち上がりにかかる、チップの回数の上限と、その残り。
    int riseClocks_ = 0;
    int riseLeft_ = 0;
};

}  // namespace rpf
