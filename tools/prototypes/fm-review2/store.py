# STORE / COPY / 貼り付けの数え方 / 音色変更の取り消し を文書の字面どおりに
import re,sys
EP="""; NM AG FB  Test Pluck
@  1  2  6  =tstplk?
;   AR DR SR RR SL  TL KS ML DT AMS
    31 13  3  8  4  30  1  3  3   0
    27  9  2  7  5  41  0  1 -2   0
    31 15  4  9  3  26  2  5  1   0
    29  8  5  8  2   0  1  1 -3   0"""
def paste(t):
    t=re.sub(r';[^\n]*','',t).replace('@',' ')
    toks=t.split()
    try: n=[int(x) for x in toks]
    except ValueError as e: return '読めない: '+str(e)
    return f'{len(n)} 個 '+('OK' if len(n) in (38,39,42,43) else '読めない')
print('PMD の書き方の自作の音色:',paste(EP)); print('  名前を消すと:',paste(EP.replace('=tstplk?','')))
print('  コンマ区切り(マニュアルが認める):',paste(re.sub(r'(?<=\d) +(?=[-\d])',',',EP.replace('=tstplk?',''))))
bank={0:(31,38),1:(20,30)}
class T:
    def __init__(s): s.tone=bank[0]; s.simple=0; s.slot=(0,)*4; s.prog=0
    def pc(s,n): s.tone=bank[n]; s.simple=0; s.slot=(0,)*4; s.prog=n
t=T(); t.slot=(0,200,0,0); print('\nTrack 3 で Slot Detune',t.slot,'→ STORE U01 →',end=' '); bank[64]=t.tone; t.pc(64); print('Slot Detune',t.slot)
t=T(); t.tone=(25,33); t.pc(1); t.pc(0); print('E.Piano を手で直して (25,33) → 一覧で 2 番 → 取り消し(Program が 0 に戻る)→ 42 個は',t.tone)
