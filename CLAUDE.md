# Retro-PC-FM

作業の前に docs/CONCEPT.md を読む。

## 進め方
- docs の層は CONCEPT → REQUIREMENTS → DESIGN → 実装。修正は上流から(SDD / TDD)。
- 違和感やバグは、まずどの層の誤りかを特定してから直す。
- 参考: https://shurabap.hatenablog.jp/entry/2026/07/14/233506
- 前作: ~/projects/retro-pc-beeper(土台の流用元。前作で決めたことは docs/DECISIONS.md にある)
- 同時に作る兄弟: ~/projects/retro-pc-ssg(発音、ベンド、ビブラートの決まりをそろえる。当時のドライバーの調べもそちら)
