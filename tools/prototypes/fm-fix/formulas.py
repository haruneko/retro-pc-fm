# ベロシティの段と Simple の式(整数だけ)の試作
SPEC=[0,3,6,8,11,14,16,19,22,24,27,30,32,35,38,40]  # DESIGN §4.2 で決めた 16 個。強い方から
def steps(v):  k=(127-v)//8; return (8*k+2)//3
def smooth(v): return (2*(127-v)+3)//6
tbl=[(8*k+2)//3 for k in range(16)]
print("16 Steps の表:",tbl)
print("決めた 16 個と", "一致" if tbl==SPEC else "不一致")
d=[smooth(v)-steps(v) for v in range(1,128)]
print("Smooth - 16 Steps の差: 最小",min(d),"最大",max(d),"同じ値のベロシティの数",d.count(0),"/127")
for v in (127,120,119,112,100,96,80,64,48,32,16,8,7,1): print(f" vel {v:3d}: 16 Steps 段 {(127-v)//8:2d} TL+{steps(v):2d} ({-steps(v)*0.7526:6.1f} dB)  Smooth TL+{smooth(v):2d}")
# float で渡されても整数に直せば同じ
import struct
bad=0
for v in range(1,128):
    f=struct.unpack('f',struct.pack('f',v/127))[0]
    for g in (f, struct.unpack('f',struct.pack('f',v*struct.unpack('f',struct.pack('f',1/127))[0]))[0]):
        if int(g*127+0.5)!=v: bad+=1
print("float の v/127 と v*(1/127) を round(x*127) で戻して元と違う数:",bad)
# Simple: つまみ k (-N..+N) で、音色の値 v を端 L へ寄せる。四捨五入(0 から遠い側へ)
def toward(v,L,k,N):
    d=(L-v)*k
    return v + ((2*d+N)//(2*N) if d>=0 else -((-2*d+N)//(2*N)))
AR_SLOW,RATE_LONG,RATE_SHORT,RR_LONG=6,4,24,4
def eff_ar(ar,k):
    if ar==0 or k==0: return ar
    if k>0: return ar if ar<=AR_SLOW else toward(ar,AR_SLOW,k,31)
    return toward(ar,31,-k,31)
def eff_rate(r,k):   # DR, SR
    if r==0 or k==0: return r
    if k>0: return r if r<=RATE_LONG else toward(r,RATE_LONG,k,31)
    return r if r>=RATE_SHORT else toward(r,RATE_SHORT,-k,31)
def eff_rr(r,k):
    if k==0: return r
    if k>0: return r if r<=RR_LONG else toward(r,RR_LONG,k,15)
    return toward(r,15,-k,15)
ok=True
for ar in range(32):
    seq=[eff_ar(ar,k) for k in range(-31,32)]
    ok&=all(seq[i]>=seq[i+1] for i in range(62)) and all(abs(seq[i]-seq[i+1])<=1 for i in range(62)) and seq[31]==ar
    if ar: ok&= min(seq)>=min(ar,AR_SLOW) and max(seq)==31
    else: ok&= set(seq)=={0}
for r in range(32):
    seq=[eff_rate(r,k) for k in range(-31,32)]
    ok&=all(seq[i]>=seq[i+1] for i in range(62)) and all(abs(seq[i]-seq[i+1])<=1 for i in range(62)) and seq[31]==r
    if r: ok&= min(seq)>=min(r,RATE_LONG) and max(seq)<=max(r,RATE_SHORT)
for r in range(16):
    seq=[eff_rr(r,k) for k in range(-15,16)]
    ok&=all(seq[i]>=seq[i+1] for i in range(30)) and all(abs(seq[i]-seq[i+1])<=1 for i in range(30)) and seq[15]==r and min(seq)>=min(r,RR_LONG) and max(seq)==15
print("Simple の式: 単調、1 段ずつ、0 で素通し、端を越えない:", "OK" if ok else "NG")
print(" 例 AR 31:",[eff_ar(31,k) for k in (-31,0,8,16,24,31)]," AR 14:",[eff_ar(14,k) for k in (-31,-16,0,16,31)]," RR 7:",[eff_rr(7,k) for k in (-15,-8,0,5,10,15)]," SR 0:",[eff_rate(0,k) for k in (-31,31)])
