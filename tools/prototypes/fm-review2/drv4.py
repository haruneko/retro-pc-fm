# 第四版(2 回目のレビューの後)の決まり。drvfix.py を元に、DESIGN §3.14 の 1、6、8 と §4.1 を直したもの。
# 第三版の決まり(§3.2-3.4, 3.8, 3.14, 4.1, 4.4, 4.5)を字のとおり動かす小さな模型。音は出さず、鍵と音色とエコーの出来事を記録する
import random, itertools
ON,OFF='on','off'
class Held:
    def __init__(s): s.old={}; s.new={}; s.pend=[]
    def cnt(s,p): return s.old.get(p,0)+s.new.get(p,0)
    def keys(s): return {p for p in set(s.old)|set(s.new) if s.cnt(p)>0}
    def resolve(s):
        ons={};offs={}
        for k,p in s.pend: d=ons if k==ON else offs; d[p]=d.get(p,0)+1
        s.pend=[]
        for p in offs:
            k=offs[p]
            a=min(k,s.old.get(p,0)); s.old[p]=s.old.get(p,0)-a;k-=a
            a=min(k,s.new.get(p,0)); s.new[p]=s.new.get(p,0)-a;k-=a
            offs[p]=k
        f=set()
        for p in sorted(ons):
            c=ons[p]-min(ons[p],offs.get(p,0))
            if c>0: s.new[p]=s.new.get(p,0)+c; f.add(p)
        return f
    def mark(s):
        for p,c in s.new.items(): s.old[p]=s.old.get(p,0)+c
        s.new={}
class V:
    def __init__(s,i): s.i=i; s.cur=None; s.gate=False; s.keyDown=False; s.offFresh=False; s.wait=False; s.pending=None; s.echo=False; s.low=False; s.t=0; s.cfg=i; s.carry=None; s.on=s.offs=0; s.snd=None; s.tone=None; s.noEcho=False; s.slot=None
class D:
    def __init__(s,fs=96000,echo=False,time=400,end='Time',mode='Track',arp=False,clearEchoAtPress=False,clearCurOnMode=True,frac=0):
        s.fs=fs;s.v=[V(i) for i in range(3)];s.h=[Held() for _ in range(4)];s.n=0;s.echoOn=[echo]*3;s.time=time;s.end=end;s.mode=mode;s.arp=[arp]*3
        s.playing=False;s.tone=[0,0,0];s.slotdt=[0,0,0];s.log=[];s.now=0;s.acc=frac*3*fs;s.ceap=clearEchoAtPress;s.ccm=clearCurOnMode
    def L(s,*a): s.log.append((s.now,)+a)
    def note(s,k,ch,p): s.h[3 if s.mode=='Poly' else ch].pend.append((k,p))
    def program(s,t,n):
        for v in s.v:
            if v.cfg==t and v.carry is None: v.carry=(s.tone[t],s.slotdt[t])
        s.tone[t]=n; s.slotdt[t]=0
    def keyoff(s,v):
        v.echo=False
        if v.wait: v.wait=False; s.L('待ちを破棄(押さない)',v.i,v.pending); return
        if v.keyDown: v.keyDown=False; v.offFresh=True; s.L('離す',v.i)
    def release(s,v,plain=False):
        if s.echoOn[v.cfg] and not v.wait and not plain and not v.noEcho: v.echo=True; v.low=True; v.t=0; s.L('エコー',v.i,v.snd,'鍵は'+('下' if v.keyDown else '上'))
        else: s.keyoff(v)
    def setPlaying(s,b):
        if s.playing and not b:
            for v in s.v:
                if v.echo: s.keyoff(v)
                if v.gate: v.noEcho=True   # その時に押されていた声は、後のオフでエコーにしない([兄弟] §3.12 の 5 と同じ)
        s.playing=b
    def setMode(s,m):
        s.mode=m
        for h in s.h: h.__init__()
        for v in s.v:
            v.gate=False; s.keyoff(v)
            if s.ccm: v.cur=None
    def press(s,v):
        v.wait=False; v.snd=v.pending; v.low=False; v.keyDown=True; v.tone,v.slot=(v.carry if v.carry is not None else (s.tone[v.cfg],s.slotdt[v.cfg])); s.L('押す',v.i,v.snd,'音色',v.tone)
    def rekey(s,v,p):
        v.pending=p; v.gate=True; v.echo=False; v.cfg=0 if s.mode=='Poly' else v.i; v.carry=None; v.noEcho=False
        if v.keyDown: v.keyDown=False; v.offFresh=True; s.L('離す',v.i)
        v.wait=True
    def sample(s):
        # 1
        if s.mode=='Track':
            for i in range(3):
                h=s.h[i];v=s.v[i]
                if not h.pend: continue
                f=h.resolve()
                if s.arp[i]:
                    if f and not any(h.old.values()): h.mark(); v.cur=min(h.keys()); s.rekey(v,v.cur)
                    elif v.gate and not h.keys(): v.gate=False; s.release(v)
                    elif f: s.L('Arp に足す(鳴らし直さない)',i,tuple(sorted(f)),'鳴る音色',v.tone,'今の音色',s.tone[i])
                else:
                    if f: v.cur=max(f); h.mark(); s.rekey(v,v.cur)
                    elif v.gate and h.cnt(v.cur)==0: v.gate=False; s.release(v)
        elif s.h[3].pend:
            h=s.h[3]; f=h.resolve(); rek=set()
            pressed=lambda v: (v.gate if s.ccm else (v.cur is not None and h.cnt(v.cur)>0))
            for v in s.v:
                if v.gate and h.cnt(v.cur)==0 and v.cur not in f: v.gate=False; s.n+=1; v.offs=s.n; s.release(v,plain=bool(f) and s.end=='Next' and s.playing)
            for p in sorted(f):
                c=[v for v in s.v if v.cur==p]
                if c: v=c[0]
                else:
                    free=[v for v in s.v if not pressed(v)]
                    v=min(free,key=lambda v:(v.offs,v.i)) if free else min(s.v,key=lambda v:v.on)
                v.cur=p; s.n+=1; v.on=s.n; s.rekey(v,p); rek.add(v.i)
            if f: h.mark()
            if rek and s.end=='Next' and s.playing:
                for v in s.v:
                    if v.echo and v.i not in rek: s.keyoff(v)
        # 2
        for v in s.v:
            if v.echo:
                v.t+=1
                if v.t>=s.time and not(s.end=='Next' and s.playing): s.keyoff(v)
        # 3
        for v in s.v:
            if v.wait and not v.offFresh: s.press(v)
        # 5
        s.acc+=166400
        while s.acc>=3*s.fs:
            s.acc-=3*s.fs
            for v in s.v:
                v.offFresh=False
                if v.wait: s.press(v)
        s.now+=1
    def ch3mode(s):
        v=s.v[2]; sd=v.slot if v.slot is not None else 0
        return 0x40 if (v.cfg==2 and sd!=0) else 0
    def run(s,n):
        for _ in range(n): s.sample()
def show(t,d): print('\n##',t); [print('   ',x) for x in d.log]
if __name__=='__main__':
    ok=True
    d=D(44100,echo=True,time=17640,end='Next'); d.setPlaying(True); d.note(ON,0,60); d.run(1000); d.setPlaying(False); d.note(OFF,0,60); d.run(40000); show('1. 指摘 6: 鳴らしたまま再生を止め、同じブロックでオフ(Echo オン)',d); ok&=not any(x[1]=='エコー' for x in d.log)
    d=D(44100,echo=True,time=17640,end='Time'); d.note(ON,0,60); d.run(1000); d.note(OFF,0,60); d.run(20000); ok&=any(x[1]=='エコー' for x in d.log) and not d.v[0].keyDown; print('\n## 1b. 再生していない時に弾いた音はエコーに入り、Echo Time で離れる:',[x[:2] for x in d.log])
    d=D(44100,echo=True,time=17640,end='Time'); d.setPlaying(True); d.note(ON,0,60); d.run(1000); d.note(OFF,0,60); d.run(100); d.setPlaying(False); d.run(10); print('## 1c. 再生中に離してエコー → 停止で離れる:',[x[:2] for x in d.log]); ok&=d.log[-1][1]=='離す'
    for fs in (44100,96000,192000):
        lost=c=e=0
        for k in range(40):
            d=D(fs,echo=True,time=100,frac=k/40); d.note(ON,0,60); d.run(200); d.note(OFF,0,60); d.run(99); d.note(ON,0,64); d.run(50); lost+=not any(x[1]=='押す' and x[3]==64 for x in d.log)
            d=D(fs,frac=k/40); d.note(ON,0,60); d.run(200); d.note(ON,0,64); d.run(1); d.program(0,7); d.run(50); c+= [x for x in d.log if x[1]=='押す'][-1][5]==7
            d=D(fs,echo=True,frac=k/40); d.note(ON,0,60); d.run(200); d.note(ON,0,64); d.run(1); d.note(OFF,0,64); d.note(OFF,0,60); d.run(600); e+=any(v.keyDown or v.wait or v.echo for v in d.v)
        print('##',fs,'Hz: Echo Time の終わりと次の音が同じサンプルで次の音が消えた',lost,'/ 40。音符の 1 サンプル後の音色変更で、先の音符が新しい音色で鳴った',c,'/ 40。待ちの間に離して残った',e,'/ 40'); ok&=(lost==0 and c==0 and e==0)
    d=D(44100,echo=True,mode='Poly',end='Next'); d.setPlaying(True); d.note(ON,0,60); d.note(ON,0,64); d.run(100); d.note(OFF,0,64); d.note(ON,0,65); d.run(100); show('7. Poly、Next Note、再生中。C を押したまま E→F(同じ位置)',d); ok&=not any(x[1]=='エコー' for x in d.log)
    d=D(44100,echo=True,mode='Poly',end='Next'); d.setPlaying(True); d.note(ON,0,60); d.note(ON,0,64); d.run(100); d.note(OFF,0,64); d.note(OFF,0,60); d.run(100); d.note(ON,0,67); d.run(100); show('7b. 同じ設定。C E を離す(エコー)→ 後で G: 使われなかったエコーの声も離れる',d); ok&=sum(v.keyDown for v in d.v)==1
    d=D(44100); d.slotdt[2]=200; d.note(ON,2,60); d.run(50); m0=d.ch3mode(); d.note(OFF,2,60); d.run(5); d.setMode('Poly'); m1=d.ch3mode(); d.note(ON,0,60); d.note(ON,0,62); d.note(ON,0,64); d.run(5); m2=d.ch3mode(); print('\n## 指摘 7: Track 3 に Slot Detune。$27 = 鳴っている間',hex(m0),'→ Mode を Poly にした後の余韻',hex(m1),'→ Poly で声 3 が鳴らし直した後',hex(m2)); ok&=(m0,m1,m2)==(0x40,0x40,0)
    d=D(44100); d.slotdt[2]=200; d.note(ON,2,60); d.run(50); d.program(2,5); m1=d.ch3mode(); d.note(ON,2,62); d.run(5); m2=d.ch3mode(); print('## 音色変更(Slot Detune が 0 に戻る)の後も、鳴っている音は',hex(m1),'、次の音で',hex(m2)); ok&=(m1,m2)==(0x40,0)
    random.seed(1); bad=0;N=0
    for t in range(1500):
        cfg=dict(fs=random.choice([44100,96000]),echo=random.random()<.7,time=random.choice([1,5,30]),end=random.choice(['Time','Next']),mode=random.choice(['Track','Poly']),arp=random.random()<.4)
        pl=random.random()<.5; seq=[[(random.choice([ON,ON,OFF]),random.randint(0,1),random.choice([60,62,64,65])) for _ in range(random.randint(1,4))] for _ in range(4)]
        gaps=[random.randint(1,40) for _ in seq]; res=set()
        for r in range(12):
            d=D(**cfg); d.setPlaying(pl)
            for e,g in zip(seq,gaps):
                e=e[:]; random.shuffle(e)
                for x in e: d.note(*x)
                d.run(g)
            res.add(tuple(d.log))
        N+=1; bad+=len(res)>1
    print('\n## 届く順: 無作為',N,'例 × 12 通りの順で割れた例',bad); ok&=bad==0
    bad=0; bad2=0
    for t in range(20000):
        d=D(random.choice([44100,96000,192000]),echo=random.random()<.7,time=random.choice([1,5,30]),end=random.choice(['Time','Next']),mode=random.choice(['Track','Poly']),arp=random.random()<.4); d.setPlaying(random.random()<.5); held=[]
        for _ in range(random.randint(3,25)):
            r=random.random()
            if r<.5: x=(random.randint(0,2),random.choice([60,62,64,65,67])); d.note(ON,*x); held.append(x)
            elif r<.85 and held: d.note(OFF,*held.pop(random.randrange(len(held))))
            elif r<.9: d.setMode(random.choice(['Track','Poly']))
            elif r<.95: d.program(random.randint(0,2),random.randint(1,9))
            elif r<.97: d.setPlaying(not d.playing)
            d.run(random.randint(0,6))
        stopFirst=random.random()<.5
        if stopFirst: d.setPlaying(False)
        for x in held: d.note(OFF,*x)
        d.run(3); d.setPlaying(False); d.run(60); bad+=any(v.keyDown or v.wait for v in d.v)
    print('## 鳴りっぱなし: 無作為 20000 例(停止が先のものと後のもの、途中の再生の切り替えを含む)。全部離して停止した後に鍵が下がったまま',bad); ok&=bad==0
    print('全部 OK' if ok else 'NG あり')
