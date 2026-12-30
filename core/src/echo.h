#pragma once

namespace rpf {

// 声 1 つぶんの疑似エコーの状態(DESIGN §3.14)。Retro-PC-SSG と同じ決まりなので、音源の事情を持たない。
// 持つのは「エコー中か」「音量を下げているか」「いつ終わるか」だけで、次の 2 つは声が音源ごとに行う:
// - 下げ方: isLowered() の間、音量を下げる。
// - 終わりの実行: endNow と advance が true を返したら、その場で鍵を離す。
//
// 1 サンプルの順番は、サンプルの頭で endForNextNote / tryEnter / endNow、その後に advance。
class EchoState {
public:
    // 演奏状態を消す。
    void reset() noexcept;

    // 次の音が来た。エコーは終わり、「エコーにしない」の印も消える。
    void endForNextNote() noexcept;
    // 音量を元に戻す。次の音の鍵を押す時に呼ぶ(それまでは余韻の間も下げたまま)。
    void restoreLevel() noexcept { lowered_ = false; }

    // 押されていた声のキーオフの時に、Echo がオンなら呼ぶ。
    // true ならエコーに入った(鍵を離さない)。false ならふつうにキーオフする。
    bool tryEnter(double echoTimeMs, double sampleRate) noexcept;

    // 待たずに終わらせる(スイッチのオフ、Mode の変更など)。true なら鍵を離す。
    bool endNow() noexcept;
    // 再生が止まった。押されていた声には、次の音までエコーにしない印を付ける。true なら鍵を離す。
    bool endForStop(bool pressed) noexcept;

    // 1 サンプル進める。hold は時間が来ても終わらせないか(Next Note で再生中)。
    // true なら時間が来たので鍵を離す。
    bool advance(bool hold) noexcept;

    bool isEchoing() const noexcept { return echoing_; }
    bool isLowered() const noexcept { return lowered_; }
    // エコー中で、入った時の Echo Time をもう過ぎているか(hold で続いている時だけ真になる)。
    bool isOverdue() const noexcept { return echoing_ && elapsed_ >= length_; }

private:
    bool echoing_ = false;
    bool lowered_ = false;
    bool noEcho_ = false;
    long long elapsed_ = 0;  // エコーに入ってからのサンプル数
    long long length_ = 0;   // 入った時の Echo Time
};

}  // namespace rpf
