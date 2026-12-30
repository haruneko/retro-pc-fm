Retro-PC-FM @VERSION@

古い PC の FM 音源の音を、今の DAW で鳴らすための VSTi です。
FM の 3 音と、当時の音源ドライバーが音に付けていた工夫を入れました。


■ 動作環境

- 64bit の Windows
- VST3 に対応した 64bit の DAW

動作確認は ABILITY 6 だけです。確かめたのは、発音(チャンネル 1〜3)、
MIDI の音色変更、登録した音色が曲に保存されることの 3 つです。


■ 入れ方

1. DAW を終了する。
2. 中の Retro-PC-FM.vst3 を「フォルダーごと」次の場所へコピーする。
     C:\Program Files\Common Files\VST3\
   管理者の許可を求められたら「続行」を選ぶ。
3. DAW を起動する。一覧に出ないときは、DAW でプラグインを再検索する。

新しい版に入れ替えるときは、古い Retro-PC-FM.vst3 フォルダーを
削除してからコピーしてください。


■ 外し方

DAW を終了し、次のフォルダーを削除する。
  C:\Program Files\Common Files\VST3\Retro-PC-FM.vst3


■ MIDI チャンネル

- チャンネル 1、2、3: Track 1、2、3。それぞれ 1 音ずつ鳴ります。
- チャンネル 4〜16 は鳴りません。ドラムもありません。
- MODE を Poly にすると、MIDI トラック 1 本で 3 音までの和音を弾けます。


■ 音色

- 1〜32 は用意した音色、65〜128 は自分で登録する場所です。
- 画面の音色の名前を押すと、一覧が開きます。
- 曲の途中では、チャンネル 1〜3 の MIDI の音色変更で変えられます。
- 登録は、下の暗い画面の STORE から。COPY と PASTE で、音色を文字で出し入れできます。
- 空きの番号(33〜64)は使わないでください。後の版で音色が付くことがあります。


■ 操作

- ドラッグ、ホイール: 値を変える(Shift を押しながらだと細かく動く)
- ダブルクリック: 初期値に戻す
- 右クリック: 数値を入力する(Enter で確定、Esc で取り消し。欄の外を押しても確定)
  単位(ms、Hz、ct、st)は省略できます。全角のままでも入ります。
- 下の表で入力中に Tab: 確定して次の欄へ進む(Shift+Tab で前の欄へ)


■ 不具合について

このソフトウェアは As-Is で提供されるものです。不具合などがあったら言ってくれたら直すかもしれませんが、
Claude などの AI を買ってソースコードからお直しいただいた方が確実かと思われます。


■ ライセンス

本体は MIT ライセンスです(LICENSE.txt)。
使っているライブラリのライセンスは THIRD-PARTY-NOTICES.txt にあります。

ソースコード: https://github.com/haruneko/retro-pc-fm

VST は Steinberg Media Technologies GmbH の商標です。


------------------------------------------------------------
English
------------------------------------------------------------

A VST3 instrument that plays the three FM voices of the YM2203 sound
chip, with the tricks that sound drivers of the time added.

Requirements: 64-bit Windows and a 64-bit DAW that supports VST3.
Tested in ABILITY 6 only: playing notes (channels 1 to 3),
program changes, and saving a song with a stored voice.

Install:
1. Close your DAW.
2. Copy the whole Retro-PC-FM.vst3 folder to
     C:\Program Files\Common Files\VST3\
3. Start your DAW. If the plug-in is not listed, rescan your plug-ins.
To update, delete the old folder first. To uninstall, delete the folder.

MIDI channels:
- 1, 2, 3: Tracks 1, 2, 3, one note each.
- 4 to 16 are silent.
- In Poly mode, one MIDI track plays chords of up to three notes.

Voices:
- 1 to 32 are presets. 65 to 128 are for your own voices.
- MIDI program changes on channels 1 to 3 select them.
- Do not use the empty numbers 33 to 64. Later versions may add voices
  there.
- COPY and PASTE exchange a voice as text.

Faders:
- Drag or use the wheel to change a value (hold Shift for fine steps).
- Double-click to reset.
- Right-click to type a value. Enter or a click outside the box applies
  it, Esc cancels. The unit is optional, and full-width characters work
  too.

The software is provided as-is.

License: MIT (LICENSE.txt).
Third-party licenses: THIRD-PARTY-NOTICES.txt
Source code: https://github.com/haruneko/retro-pc-fm

VST is a trademark of Steinberg Media Technologies GmbH.
