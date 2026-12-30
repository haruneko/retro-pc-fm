ymfm(Aaron Giles)の写し。YM2203 の FM の計算に使う(DESIGN §2.2、§9.2)。

取得元    https://github.com/aaronsgiles/ymfm
コミット  24193e27c9991717f5bac39ee93c38371d56491e(2026-12-30 に取得)
ライセンス BSD 3 条項(LICENSE)

- 元の src/ から、ym2203 のビルドに要るファイルだけを入れた。中身は変えていない。
- ym2203 は ymfm_opn の中にあり、同じファイルの ym2608 などが ymfm_ssg と ymfm_adpcm を使うので、その 2 つも要る。
  ymfm_misc は要らない(無しでリンクできることを確かめた)。
- 版を上げる時は、全部のファイルを同じコミットのものに替え、このファイルも直す。
- 自前のコードの警告設定(/W4 /WX、-Wall -Wextra -Werror)は当てない。ビルドの既定では警告 0。
  参考: MSVC の /W4 では C4244 が 95、C4100 が 35、C4127 が 20、C4389 が 1(同じ行の繰り返しを含む)。
  g++ 13 の -Wall -Wextra では unused-parameter が 42、sign-compare が 1。
