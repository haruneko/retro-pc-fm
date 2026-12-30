#!/usr/bin/env bash
# プラグインの画面と ui/mock.html を同じ状態で撮り、上下に並べた PNG を作る。先に tools/build-win.sh を通しておく。
# 並べた物の一番下は、違う所ほど明るい絵。文字は描く仕組みが違うので、細い縁の差は残る。
# 使い方: tools/compare-gui.sh 出力フォルダー    headless の Chromium と Pillow が要る。場所は CHROME で変えられる
set -euo pipefail
[ $# -eq 1 ] || { sed -n 2,4p "$0"; exit 1; }
mkdir -p "$1"
out=$(cd "$1" && pwd)
cd "$(dirname "$0")/.."
chrome=${CHROME:-$(ls -d "$HOME"/.cache/ms-playwright/chromium_headless_shell-*/*/chrome-headless-shell | tail -1)}
if [ -z "${RPF_WIN_WORK:-}" ]; then
  profile=$(cd /mnt/c && cmd.exe /c 'echo %USERPROFILE%' 2>/dev/null | tr -d '\r')
  RPF_WIN_WORK=$(wslpath -u "$profile")/rpf-work
fi
tests=$(find "$RPF_WIN_WORK/build" -path '*/Release/rpf_plugin_tests.exe' -print -quit)

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export RPF_GUI_SHOTS=$out WSLENV="${WSLENV:-}:RPF_GUI_SHOTS/p"
"$tests" '-tc=PNG:*' > "$work/tests.log" || { cat "$work/tests.log"; exit 1; }

cat > "$work/fonts.conf" <<X
<?xml version="1.0"?><!DOCTYPE fontconfig SYSTEM "fonts.dtd">
<fontconfig><dir>/mnt/c/Windows/Fonts</dir><cachedir>${XDG_CACHE_HOME:-$HOME/.cache}/rpf-fontconfig</cachedir></fontconfig>
X
size=$(sed -n 's/^inline constexpr double k\(Width\|Height\) = \([0-9]*\).*/\2/p' plugin/gui/layout_generated.h | paste -sd,)
[ -n "$size" ]
for state in "$out"/*.json; do
  name=$(basename "$state" .json)
  # 余白を消し、プラグインと同じ状態にしてから撮る
  sed 's/padding: 32px 16px;/padding: 0;/' ui/mock.html > "$work/mock.html"
  cat >> "$work/mock.html" <<X
<script>{
  const s = $(cat "$state");
  RPF.set(s.values); RPF.select(s.track); RPF.lamps(s.lamps);
  const send = (type, [clientX, clientY]) =>
    document.getElementById('view').dispatchEvent(new PointerEvent(type, { clientX, clientY, bubbles: true }));
  for (const at of s.clicks) { send('pointerdown', at); send('pointerup', at); }
  send('pointermove', s.pointer);
  for (let n = 0; n < s.rights; n++) document.dispatchEvent(new KeyboardEvent('keydown', { key: 'ArrowRight' }));
}</script>
X
  for percent in 100 125 150; do
    FONTCONFIG_FILE="$work/fonts.conf" "$chrome" --no-sandbox --user-data-dir="$work/profile" --hide-scrollbars \
      --force-device-scale-factor="$(python3 -c "print($percent / 100)")" --window-size="$size" \
      --virtual-time-budget=2000 --screenshot="$out/$name-$percent-mock.png" "file://$work/mock.html" 2> /dev/null
    python3 - "$out/$name-$percent" <<'X'
import sys
from PIL import Image, ImageChops
base = sys.argv[1]
plugin, mock = (Image.open(f"{base}-{kind}.png").convert("RGB") for kind in ("plugin", "mock"))
if plugin.size != mock.size:
    sys.exit(f"大きさが違う: {plugin.size} と {mock.size}")
both = Image.new("RGB", (plugin.width, plugin.height * 3))
for n, picture in enumerate((plugin, mock, ImageChops.difference(plugin, mock))):
    both.paste(picture, (0, plugin.height * n))
both.save(f"{base}.png")
X
  done
done
echo "並べた物: $(wslpath -w "$out")"
