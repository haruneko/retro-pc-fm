# 第四版の決まり: 貼り付けの読み方(DESIGN §6.7)、STORE と Slot Detune(§4.5)、空きの番号、画面の「戻す」
import re
EP="""; NM AG FB  Test Pluck
@  1  2  6  =tstplk?
;   AR DR SR RR SL  TL KS ML DT AMS
    31 13  3  8  4  30  1  3  3   0
    27  9  2  7  5  41  0  1 -2   0
    31 15  4  9  3  26  2  5  1   0
    29  8  5  8  2   0  1  1 -3   0"""
def paste(t):
    slot=None
    m=re.search(r'^\s*;SLOT-DT((?:\s+[-+]?\d+){4})\s*$',t,flags=re.M)
    if m: slot=tuple(int(x) for x in m.group(1).split())
    t=re.sub(r';[^\n]*','',t)            # ; から行末
    t=re.sub(r'=[^\n\t]*','',t)          # = から行末かタブまで(音色名)
    t=t.replace('@',' ').replace(',',' ')
    try: n=[int(x) for x in t.split()]
    except ValueError as e: return ('読めない',str(e))
    if len(n) not in (38,39,42,43): return ('読めない',len(n))
    return (len(n),'個 OK','SLOT-DT',slot)
ok=True
r=paste(EP); print('PMD の書き方の自作の音色(名前つき):',r); ok&=r[0]==43
r=paste(re.sub(r'(?<=\d) +(?=[-\d])',',',EP)); print('コンマ区切り:',r); ok&=r[0]==43
r=paste(EP+"\n;SLOT-DT 0 200 0 -3\n"); print('SLOT-DT の行つき:',r); ok&=r[3]==(0,200,0,-3)
r=paste("@ 0 4 5 x"); print('数でない文字:',r); ok&=r[0]=='読めない'
# 音色の一覧。自作は 42 個 + Slot Detune 4 個。用意した音色の Slot Detune は 0。空きは None
bank={0:((31,38),(0,0,0,0)),1:((20,30),(0,0,0,0))}
class T:
    def __init__(s,track): s.track=track; s.tone,_=bank[0]; s.simple=0; s.slot=(0,)*4; s.prog=0; s.before=None
    def pc(s,n):
        if n not in bank: return           # 空き: 番号も音も変えない
        tone,slot=bank[n]; s.tone=tone; s.simple=0; s.slot=slot if s.track==3 else (0,)*4; s.prog=n
    def store(s,n): bank[n]=(s.tone,s.slot if s.track==3 else (0,)*4); s.pc(n)   # 置く → 呼ぶ(番号が同じでも)
    def pick(s,n): s.before=(s.tone,s.simple,s.slot,s.prog); s.pc(n)              # 画面の一覧で選ぶ: 直前の値を覚える
    def back(s):
        if s.before: s.tone,s.simple,s.slot,s.prog=s.before; s.before=None
t=T(3); t.slot=(0,200,0,0); t.store(64); print('\nTrack 3 で Slot Detune (0,200,0,0) → STORE U01 →',t.slot); ok&=t.slot==(0,200,0,0)
t1=T(1); t1.pc(64); print('Track 1 で U01 を呼ぶ → Slot Detune',t1.slot,'(Track 1、2 では無視)'); ok&=t1.slot==(0,)*4
t=T(3); t.pc(64); t.pc(1); print('Track 3 で U01 → 用意した 2 番:',t.slot); ok&=t.slot==(0,)*4
t=T(1); t.pc(64); t.simple=8; t.store(64); print('U01 を呼び、Simple +8 にして U01 へ上書き → Simple',t.simple,'番号',t.prog); ok&=t.simple==0
t=T(1); t.pc(33); print('空きの 34 番を呼ぶ → 番号',t.prog,'音',t.tone); ok&=t.prog==0
t=T(1); t.tone=(25,33); t.simple=3; t.pick(1); a=t.tone; t.back(); print('手で直した (25,33) → 一覧で 2 番',a,'→ 戻す →',t.tone,'Simple',t.simple,'番号',t.prog); ok&=t.tone==(25,33) and t.simple==3
print('全部 OK' if ok else 'NG あり')
