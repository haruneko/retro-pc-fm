"""用意した音色の WAV を測って表にする。使い方: measure-voices.py 測定用の出力先(tools/voices-wav.sh が呼ぶ)

山       単音を強く弾いた時の最大(dBFS)。3 つの音の一番大きいもの
聞こえ   耳の感度の重み(ITU-R BS.1770 の K)を付けた、0.4 秒ごとの大きさの最大(LUFS)。中の音 1 つ
立上     山の 90% に届くまで(ms)。中の音
1 秒     押したまま 1 秒たった時の、山からの差(dB)。中の音
余韻     離してから、離した時より 60 dB 下がるまで(秒)。3 つの音の一番長いもの。山の -60 dB より小さければ 0
音程     基音(低、中、高の音)の、正しい高さからのずれ(セント)。基音が見つからなければ -
倍音     中の音の、鳴り始め 0.05〜0.25 秒の、1〜8 倍の大きさ(一番大きいものを 0 とした dB。0.5 は半分の高さ)
重心     中の音の、同じ所と 0.8 秒後の、周波数の重心(基音の何倍か)
"""
import glob, os, sys
import numpy as np
from scipy.io import wavfile
from scipy.signal import lfilter

RATE = 48000


def read(path):
    return wavfile.read(path)[1] / 32768.0


def db(v):
    return 20 * np.log10(max(v, 1e-6))


def loudness(x):  # BS.1770 の 48 kHz の係数
    y = lfilter([1.53512485958697, -2.69169618940638, 1.19839281085285], [1, -1.69065929318241, 0.73248077421585], x)
    y = lfilter([1, -2, 1], [1, -1.99004745483398, 0.99007225036621], y)
    n, hop = int(.4 * RATE), int(.05 * RATE)
    return max(-0.691 + 10 * np.log10(np.mean(y[i:i + n] ** 2) + 1e-12) for i in range(0, len(y) - n, hop))


def envelope(x):  # 5 ms ごとの山(20 ms の幅)
    hop, w = 240, 960
    return np.array([np.abs(x[i:i + w]).max() for i in range(0, len(x) - w, hop)])


def spectrum(x):
    n = 1 << 18
    a = np.abs(np.fft.rfft(x * np.hanning(len(x)), n)) * 4 / len(x)
    return a, RATE / n


def near(a, step, f, ratio):  # f の近くの一番大きい所
    lo, hi = int(f / ratio / step), int(f * ratio / step) + 2
    i = lo + int(np.argmax(a[lo:hi]))
    return i * step, a[i]


def centroid(x, f0):
    a, step = spectrum(x)
    f = np.arange(len(a)) * step
    use = f < 16000
    return (f[use] * a[use] ** 2).sum() / ((a[use] ** 2).sum() + 1e-20) / f0


probe = sys.argv[1]
print("名前             山  聞こえ   立上   1秒   余韻  音程(低 中 高)          重心      0.5   1   2   3   4   5   6   7   8")
loud = {}
for path in sorted(glob.glob(probe + "/*_1_*.wav")):
    name = os.path.basename(path).split("_1_")[0]
    peaks, tails, cents = [], [], []
    for p in sorted(glob.glob(f"{probe}/{name}_[012]_*.wav")):
        x = read(p)
        f0 = 440 * 2 ** ((int(p[:-4].split("_")[-1]) - 69) / 12)
        e = envelope(x)
        top = e.max()
        peaks.append(top)
        off = 2 * RATE // 240
        level = max(e[off - 4:off].max(), 1e-9)
        loud_after = np.nonzero(e[off:] > max(level * 1e-3, 2e-4))[0]
        tails.append(0 if level < top * 1e-3 or not len(loud_after) else (loud_after[-1] + 1) * .005)
        a, step = spectrum(x[int(.05 * RATE):int(1.05 * RATE)])
        f, size = near(a, step, f0, 1.03)
        cents.append(f"{1200 * np.log2(f / f0):+5.1f}" if size > a.max() * .03 else "    -")
        if p == path:
            attack = np.argmax(np.abs(x) >= .9 * np.abs(x[:2 * RATE]).max()) / 48
            fall = db(e[200:220].max()) - db(top)
            a, step = spectrum(x[int(.05 * RATE):int(.25 * RATE)])
            parts = [near(a, step, f0 * k, 1.02 if k > 1 else 1.05)[1] for k in (.5, 1, 2, 3, 4, 5, 6, 7, 8)]
            parts = [f"{max(db(v / max(a.max(), 1e-9)), -99):4.0f}" for v in parts]
            c = (centroid(x[int(.02 * RATE):int(.12 * RATE)], f0), centroid(x[int(.8 * RATE):int(1. * RATE)], f0))
    loud[name] = loudness(read(path)[:2 * RATE])
    print(f"{name:15s} {db(max(peaks)):5.1f} {loud[name]:6.1f} {attack:6.0f} {fall:6.1f} {max(tails):5.2f}  "
          f"{' '.join(cents)}   {c[0]:5.1f} {c[1]:5.1f}   {' '.join(parts)}")

print("\n繰り返す音色(SSG-EG)の速さ。低、中、高の音")
for path in sorted(glob.glob(probe + "/*_0_*.wav")):
    name = os.path.basename(path).split("_0_")[0]
    rates = []
    for p in sorted(glob.glob(f"{probe}/{name}_[012]_*.wav")):
        x = np.abs(read(p)[int(.2 * RATE):int(1.9 * RATE)])
        e = lfilter(np.ones(240) / 240, 1, x)[240::48]  # 1 ms ごと、5 ms の平均
        e = e - np.polyval(np.polyfit(np.arange(len(e)), e, 1), np.arange(len(e)))
        a = np.abs(np.fft.rfft(e * np.hanning(len(e)), 1 << 15)) * 4 / len(e)
        lo, hi = int(2 * 32.768), int(60 * 32.768)
        i = lo + int(np.argmax(a[lo:hi]))
        rates.append((i / 32.768, a[i] / (np.mean(x) + 1e-9)))
    if min(r[1] for r in rates) > .25:
        print(f"{name:15s} " + "  ".join(f"{r[0]:5.1f} 回/秒" for r in rates))
print()
v = np.array(list(loud.values()))
print(f"聞こえの大きさ: 真ん中 {np.median(v):.1f}、一番小さい {min(loud, key=loud.get)} {v.min():.1f}、"
      f"一番大きい {max(loud, key=loud.get)} {v.max():.1f}、差 {v.max() - v.min():.1f} LU")
