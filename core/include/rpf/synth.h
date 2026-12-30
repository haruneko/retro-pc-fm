#pragma once

#include <memory>

#include "rpf/params.h"
#include "rpf/tones.h"

namespace rpf {

// 音と鳴らし方の中核。VST3 も Windows も知らない(DESIGN §1.3)。
class Synth {
public:
    static constexpr int kNumTracks = rpf::kNumTracks;
    static int latencySamples(double sampleRate);  // DESIGN §5.3

    Synth();
    ~Synth();
    Synth(const Synth&) = delete;
    Synth& operator=(const Synth&) = delete;

    // オーディオスレッド以外から呼ぶ。
    void prepare(double sampleRate);
    // 演奏状態を初期化する。設定値・音色番号・自作の音色・ベンド値・テンポは残す。
    void reset();
    // 演奏状態を消す(DESIGN §7)。オーディオスレッドから呼べる。
    void stopAll();

    // 以下はオーディオスレッドから呼ぶ。次に render するサンプルから効く。
    void setParam(ParamId id, double plain);        // 範囲外は丸める。未知の ID は無視。Program は番号を書くだけ
    double param(ParamId id) const;                 // 今の値(音色変更で書き換わった値を接続部が読む)
    void programChange(int track, int number);      // 音色変更(DESIGN §4.5)。track 0〜2、number 0〜127
    void setUserTone(int index, const Tone& tone);  // 自作の音色を一覧に置く。index 0〜63(U01〜U64)
    void stopEchoes();                              // エコー中の声を全部キーオフにする(DESIGN §3.14)
    void setPlaying(bool playing);                  // ホストが再生中か(初期値 false)。下りた時に stopEchoes と同じことをする
    void setTempo(double bpm);                      // 0 以下や非数は無視(初期値 120)
    // channel 0〜15、pitch 0〜127、velocity 0〜1。範囲外は無視
    void noteOn(int channel, int pitch, double velocity);
    void noteOff(int channel, int pitch);
    void setBend(int source, double value);  // source 0〜3(DESIGN §3.5)、value -1〜+1

    void render(float* out, int numSamples);  // モノラル。out を必ず全部書く
    // 以後の出力が、入力なしでは 0 だけになる状態か。
    bool isSilent() const;
    bool isTrackActive(int track) const;  // 画面の明かり用(DESIGN §8.6)。音には関係しない
    unsigned ignoredNoteCount() const;    // Track モードで鳴らさなかったノートオンの通算(画面の印用)

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace rpf
