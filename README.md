# Retro-PC-FM

[English](#english)

古い PC の FM 音源の音を、今の DAW で鳴らすための VSTi です。
YM2203 の FM 3 音に、当時の音源ドライバーが音に付けていた工夫(遅れビブラート、デチューン、疑似エコー、高速切り替え)を入れました。
基本は原典に忠実、でも簡単に使える、を目標にしています。音色のつまみは原典どおりに出し、上の段のフェーダーだけでも使えます。

SSG は別の 1 本、[Retro-PC-SSG](https://github.com/haruneko/retro-pc-ssg) です。もっと前の時代の音は [Retro-PC-Beeper](https://github.com/haruneko/retro-pc-beeper) にあります。

![Retro-PC-FM の画面](docs/images/screen.png)

このソフトウェアは As-Is で提供されるものです。不具合などがあったら言ってくれたら直すかもしれませんが、
Claude などの AI を買ってソースコードからお直しいただいた方が確実かと思われます。

AI に直してもらうときは、先に [docs/CONCEPT.md](docs/CONCEPT.md) と [docs/REQUIREMENTS.md](docs/REQUIREMENTS.md) を読ませてください。話が早いです。

## English

Retro-PC-FM is a free, open source (MIT) VST3 instrument for 64-bit Windows. It plays the three FM voices of the YM2203 sound chip, together with the tricks that sound drivers of the time added to them. The chip is calculated by [ymfm](https://github.com/aaronsgiles/ymfm).

- **Install:** download the zip from [Releases](https://github.com/haruneko/retro-pc-fm/releases) and extract it, close your DAW, and copy the whole `Retro-PC-FM.vst3` folder to `C:\Program Files\Common Files\VST3\`.
- **MIDI channels:** channels 1, 2 and 3 play Tracks 1, 2 and 3, one note each. In `Poly` mode, one MIDI track plays chords of up to three notes with the sound of Track 1.
- **Per track:** voice, volume, brightness, attack, decay, release, delayed vibrato, detune, echo and arpeggio (fast switching between held notes). The dark panel below shows the voice as a table of numbers for the four operators.
- **Voices:** 32 preset voices (1 to 32) and 64 places for your own (65 to 128). MIDI program changes on channels 1 to 3 select them. Please do not use the empty numbers 33 to 64: later versions may add voices there.
- **COPY / PASTE:** voices are copied as text in the order of a PMD voice definition, and can be pasted back.
- **Faders and numbers:** drag or use the mouse wheel to change a value (hold Shift for fine adjustment), double-click to reset, right-click to type a value.
- **Tested in:** ABILITY 6 only. What was checked there: playing notes on channels 1 to 3, program changes, and saving a song with a stored voice. Nothing else has been tried in a DAW yet.

The software is provided as-is.

## 動作環境

- 64bit の Windows
- VST3 に対応した 64bit の DAW

動作確認は ABILITY 6 だけです。確かめたのは次の 3 つで、ほか(ピッチベンド、オートメーション、書き出しなど)は、まだ DAW では確かめていません。

- 発音(チャンネル 1〜3)
- MIDI の音色変更
- 登録した音色が、曲を保存して開き直しても残ること

## 入れ方

1. [Releases](https://github.com/haruneko/retro-pc-fm/releases) から `Retro-PC-FM-<版>-win64.zip` を取って展開します。
2. DAW を終了し、中の `Retro-PC-FM.vst3` を**フォルダーごと** `C:\Program Files\Common Files\VST3\` へコピーします。
3. DAW を起動します。一覧に出ないときは、DAW でプラグインを再検索してください。

外すときは、コピーしたフォルダーを削除します。

## MIDI チャンネル

Retro-PC-FM を 1 つ立ち上げ、複数の MIDI トラックから、チャンネルを分けて送ります。

| チャンネル | 鳴るもの |
|---|---|
| 1、2、3 | Track 1、Track 2、Track 3。それぞれ 1 音ずつ。次の音が来たら前の音は止まる |
| 4〜16 | 鳴らない。ノートが届くと、右上の `CH 4-16` の明かりが点く |

ドラムはありません(チャンネル 10 も鳴りません)。

右上の `MODE` を `Poly` にすると、チャンネルを分けずに、MIDI トラック 1 本で和音を弾けます。音は Track 1 の設定で 3 音まで。4 音めが来たら一番古い音が止まります。`Poly` の間、ARP は働きません。

音の強さ(ベロシティ)は音量になります。127 で `Volume` のまま、8 下がるごとに 1 段(約 2 dB)小さくなります。`VELOCITY` でオフにできます。

出力はモノラルです。3 トラックの音量を上げすぎると、チップと同じように頭打ちになって歪みます。

## 音色を変える

- **画面から:** トラックの音色の名前(`001 E.Piano` など)を押すと、一覧が開きます。
- **曲の途中で:** MIDI の音色変更(プログラムチェンジ)を、チャンネル 1〜3 に書きます。番号は画面と同じ 1〜128 です。0 から数える DAW では 1 小さい番号になります。新しい音色になるのは、次に鳴らす音からです。
- **登録する:** 下の暗い画面の `STORE` から、65〜128(`U01`〜`U64`)に、今の音を登録できます。登録した音色は曲と一緒に保存されます。
- **戻す:** 一覧で音色を選ぶと、手で直した値は消えます。一覧の一番下の `Back: …` を押すと、選ぶ直前に戻ります。DAW の取り消しでは、直した値は戻りません。

音色を呼ぶと、Brightness、Attack、Decay、Release は 0(音色のまま)に戻ります。Volume、VIB、DETUNE、ECHO、ARP は変わりません。

**空きの番号(33〜64)は使わないでください。** 今は呼んでも何も起きませんが、後の版で音色が付くことがあります。

## 音色を作る

トラックの名前(`TRACK 1` など)を押すと、下の暗い画面に、そのトラックの音色が数の表で出ます。1 行がオペレーター 1 つです。オレンジ色の `OP` は、音が直接聞こえるオペレーター(キャリア)です。

Volume、Brightness、Attack、Decay、Release は、表の値を書き換えません。実際に鳴る値が表の値と違うときは、右に小さく出ます。

### COPY / PASTE

- `COPY` は、今の音色(Brightness、Attack、Decay、Release を掛けた後の値)を文字にして、クリップボードに入れます。並びは、当時のドライバー PMD の音色定義と同じです。
- `PASTE` は、その形の文字を読んで、見ているトラックの音色にします。読めないときは何も変わりません。MUCOM88 の並びは読めません。
- SSG-EG は PMD の音色定義に無いので、コメントの行(`;SSG-EG`)で付きます。

```
; NM ALG FB
@001 004 005
;  AR  DR  SR  RR  SL  TL  KS  ML  DT AMS
  031 008 000 007 002 038 001 001 000 000
  031 007 002 007 002 002 001 001 000 000
  031 014 000 007 004 045 001 014 000 000
  031 009 003 007 003 010 001 001 000 000
```

## 操作

| 操作 | 動き |
|---|---|
| ドラッグ、ホイール | 値を変える。Shift を押しながらだと細かく動く |
| ダブルクリック | 初期値に戻す |
| 右クリック | 数値を入力する。Enter で確定、Esc で取り消し。欄の外を押しても確定 |
| Tab(下の表で入力中) | 確定して次の欄へ進む。Shift+Tab で前の欄へ |

入力する数値の単位(`ms`、`Hz`、`ct`、`st`)は省略できます。全角のままでも入ります。

## ビルド

### 音の中核とテスト(Linux / WSL)

C++17 のコンパイラと CMake 3.25 以上が必要です。VST3 SDK は要りません。

```sh
cmake -S . -B build -DRPF_SANITIZE=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

### プラグイン(WSL から)

Windows 側に Visual Studio 2022(C++ によるデスクトップ開発)が必要です。

```sh
tools/build-win.sh
```

SDK の取得、ビルド、テスト、validator までを行い、最後にプラグインの場所を表示します。
配布用の zip は `packaging/make-zip.sh <Retro-PC-FM.vst3 フォルダー> <出力先>` で作ります。

### 公開の手順

`CMakeLists.txt` の版を上げてコミットし、同じ版のタグ(例: 版が `0.1.0` なら `v0.1.0`)を push すると、GitHub Actions が zip を作って Releases に載せます。

## ライセンス

[MIT](LICENSE)。FM の計算には Aaron Giles さんの [ymfm](https://github.com/aaronsgiles/ymfm)(BSD 3-Clause)を使っています。ymfm と、ほかのライブラリのライセンスは [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt) にあります。

VST は Steinberg Media Technologies GmbH の商標です。
