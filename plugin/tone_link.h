#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>

#include "plugin_state.h"

namespace rpf {

class Synth;

// 操作側(画面、保存と読み込み)とオーディオスレッドの間で、状態と音色を受け渡す(DESIGN §4.5、§6.3、§6.4)。
// 行き: 読み込んだ状態、自作の音色、トラックへの頼みごと。帰り: 音色変更で書き換わった値。
// どちらも版の番号つきの入れ物で、オーディオスレッドは待たない。書きかけに当たれば次の process に回す。
// 頼みごとはどれもトラックの音色を丸ごと書き換えるので、まだ行われていない古いものは捨ててよい。
// 違う番号を選んだ時の番号だけは、ホストの列を通って届く。それまでは、選ぶ前の編集を見分けるために待つ。
//
// 自分の画面での編集はホストの列を通って process に届くので、頼みごとや音色変更と前後する。そこで、
// 届く前の編集は写した値で消さず、頼む前の編集は、後から届いても頼みごとの結果を消さない。
// ホストが操作側へ知らせる値は、編集とみなさない。オートメーションの途中の値が、process の点と別の時刻で来る。
class ToneLink {
public:
    ToneLink();

    // ---- 操作側。どのスレッドから呼んでもよいが、オーディオスレッドからは呼ばない。
    void load(const PluginState& state);  // 前の頼みごとは取り消す
    // 以下の 4 つは、結果の値を操作側に書く前に呼ぶ。result は、頼みごとの後の値。
    void call(int track, const TrackTone& result);  // result.number の音色を読み込む
    void store(int index, const Tone& tone, int track, const TrackTone& result);  // 自作の音色 index に置き、続けて track で呼ぶ
    void restore(int track, const TrackTone& result);  // 覚えた値をそのまま戻す
    void pick(int track, const TrackTone& result);  // result.number を、この後ホストへ編集として渡す
    // 操作側の値が変わるたびに呼ぶ(編集でも、写した値でも、ホストが知らせた値でも)。
    void changed(ParamId id, double plain) noexcept;
    // 自分の画面で編集し、ホストへ渡すたびに呼ぶ。同じ値が process に届くまで、写した値で消さない。
    void edited(ParamId id, double plain) noexcept;
    UserTones userTones() const;
    StoredMarks storedMarks() const;
    void save(PluginState& state) const;  // 自作の音色と「登録した」だけを書く
    // 音色変更で書き換わった後、まだ受け取っていなければ、中核の今の値を渡す。
    // 画面で編集して、まだ process に届いていない値は、操作側の値のまま渡す。
    bool takeWritten(int track, TrackTone& tone);

    // ---- オーディオスレッド。
    // process の頭で呼び、届いたものを中核に適用する。頼みごとを行ったトラックのビットを立てて返す。
    unsigned receive(Synth& synth) noexcept;
    // 音色が書き換わったトラックの値を中核から読み、操作側へ返す。
    void publish(int track, const Synth& synth) noexcept;
    // 頼みごとを受けた process の間だけ使う。頼む前の編集が、ホストの列に残って遅れて届いた点か。
    // ブロックの頭の点に使う。頼みごとの結果を消さないよう、適用しない。
    bool isSuperseded(ParamId id, double plain) const noexcept;
    // 音色変更の列の最後の点が、ブロックの頭にある時に、ほかの点を適用する前に呼ぶ。
    // 選んだ番号なら、この process の間、選ぶ前の編集も isSuperseded で捨てる。
    void arriveAtHead(int track, int number) noexcept;
    // ホストの点が届くたびに呼ぶ。
    void arrived(ParamId id, double plain) noexcept;
    // 点で中核の値が変わるたびに呼ぶ。返す値を、音色変更の後のつまみの動きに合わせておく。
    void follow(ParamId id, double plain) noexcept;
    // process の最後に呼ぶ。中核の値が、頼みごとの後のものになったと操作側へ伝える。
    void finish() noexcept;

private:
    enum class Kind : int { None, Call, Restore, Pick };
    struct Request {
        std::uint32_t serial = 0;
        Kind kind = Kind::None;
        TrackTone tone{};
        TrackTone before{};  // 頼む前の編集の値
    };
    struct SharedRequest {
        std::atomic<std::uint32_t> serial{0};
        std::atomic<int> kind{0};
        std::array<std::atomic<double>, kMaxToneParams + 1> tone{};  // 値の後ろに番号
        std::array<std::atomic<double>, kMaxToneParams + 1> before{};
    };
    struct Written {
        std::atomic<std::uint32_t> version{0};  // 奇数は書きかけ
        std::atomic<std::uint32_t> serial{0};   // 書いた時に行い終えていた頼みごと
    };
    static_assert(std::atomic<double>::is_always_lock_free);

    void beginSend() noexcept;
    void endSend() noexcept;
    void sendTone(int index) noexcept;
    void sendRequest(int track, Kind kind, const TrackTone& result) noexcept;
    void request(int track, Kind kind, const TrackTone& result) noexcept;
    bool isWaiting(int track) const noexcept;  // 中核の値が、最後の頼みごとより前のもの
    void markShown(int track, const TrackTone& tone) noexcept;
    void dropEdits(int track) noexcept;
    bool copyIncoming() noexcept;

    // 操作側だけが触る。
    mutable std::mutex mutex_;  // 操作側どうし(画面と、別スレッドの読み込み)の間だけ
    UserTones userTones_ = initialUserTones();
    StoredMarks isStored_{};
    std::uint32_t loadSerial_ = 0;
    std::array<std::uint32_t, kNumTracks> requestSerial_{};
    std::array<std::uint32_t, kNumTracks> seen_{};
    std::array<TrackTone, kNumTracks> before_{};
    // 操作側に最後に書いた、編集でない値。今の値がこれと違えば、その後に変わっている。
    PlainValues shown_{};  // 音色のものだけ使う

    std::array<int, kParamCount> toneTrack_{};  // 音色変更で書き換わるなら、そのトラック。ほかは -1

    // 操作側の今の値。オーディオスレッドも読む。
    std::array<std::atomic<double>, kParamCount> current_{};
    // 画面で編集して、まだ process に届いていない値。無ければ、どのパラメータの範囲にも無い値。届いたらオーディオスレッドが消す。
    std::array<std::atomic<double>, kParamCount> edits_{};

    // 行き。
    std::atomic<std::uint32_t> version_{0};  // 奇数は書きかけ
    std::atomic<std::uint32_t> sentLoad_{0};
    std::array<std::atomic<double>, kParamCount> sentValues_{};
    std::array<std::array<std::atomic<std::int16_t>, kToneItems>, kNumUserTones> sentTones_{};
    std::array<SharedRequest, kNumTracks> sentRequests_{};

    // 帰り。値は paramTable() の並び。
    std::array<Written, kNumTracks> written_{};
    std::array<std::atomic<double>, kParamCount> coreValues_{};
    std::array<std::atomic<std::uint32_t>, kNumTracks> doneRequest_{};  // 中核の値に入った、最後の頼みごと

    // オーディオスレッドだけが触る。
    std::uint32_t receivedVersion_ = 0;
    std::uint32_t receivedLoad_ = 0;
    std::array<std::uint32_t, kNumTracks> receivedRequest_{};
    UserTones coreTones_ = initialUserTones();
    // 行きの入れ物の写し。最後まで読めたと分かってから使う。
    std::uint32_t incomingLoad_ = 0;
    PlainValues incomingValues_{};
    UserTones incomingTones_ = initialUserTones();
    std::array<Request, kNumTracks> incomingRequests_{};
    std::array<bool, kNumTracks> isPickWaiting_{};  // 選んだ番号が、まだ届いていない
    unsigned superseding_ = 0;  // この process で頼みごとを行ったか、選んだ番号が届いたトラックのビット
};

}  // namespace rpf
