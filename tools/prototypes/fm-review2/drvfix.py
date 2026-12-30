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
    def __init__(s,i): s.i=i; s.cur=None; s.gate=False; s.keyDown=False; s.offFresh=False; s.wait=False; s.pending=None; s.echo=False; s.low=False; s.t=0; s.cfg=i; s.carry=None; s.on=s.offs=0; s.snd=None; s.tone=None
class D:
    def __init__(s,fs=96000,echo=False,time=400,end='Time',mode='Track',arp=False,clearEchoAtPress=False,clearCurOnMode=True,frac=0):
        s.fs=fs;s.v=[V(i) for i in range(3)];s.h=[Held() for _ in range(4)];s.n=0;s.echoOn=[echo]*3;s.time=time;s.end=end;s.mode=mode;s.arp=[arp]*3
        s.playing=False;s.tone=[0,0,0];s.log=[];s.now=0;s.acc=frac*3*fs;s.ceap=clearEchoAtPress;s.ccm=clearCurOnMode
    def L(s,*a): s.log.append((s.now,)+a)
    def note(s,k,ch,p): s.h[3 if s.mode=='Poly' else ch].pend.append((k,p))
    def program(s,t,n):
        for v in s.v:
            if v.cfg==t and v.carry is None: v.carry=s.tone[t]
        s.tone[t]=n
    def keyoff(s,v):
        v.echo=False
        if v.wait: v.wait=False; s.L('待ちを破棄(押さない)',v.i,v.pending); return
        if v.keyDown: v.keyDown=False; v.offFresh=True; s.L('離す',v.i)
    def release(s,v):
        if s.echoOn[v.cfg] and not v.wait: v.echo=True; v.low=True; v.t=0; s.L('エコー',v.i,v.snd,'鍵は'+('下' if v.keyDown else '上'))
        else: s.keyoff(v)
    def setPlaying(s,b):
        if s.playing and not b:
            for v in s.v:
                if v.echo: s.keyoff(v)
        s.playing=b
    def setMode(s,m):
        s.mode=m
        for h in s.h: h.__init__()
        for v in s.v:
            v.gate=False; s.keyoff(v)
            if s.ccm: v.cur=None
    def press(s,v):
        v.wait=False; v.snd=v.pending; v.cfg=0 if s.mode=='Poly' else v.i; v.carry=None; v.low=False; v.echo=False; v.keyDown=True; v.tone=s.tone[v.cfg]; s.L('押す',v.i,v.snd,'音色',v.tone)
    def rekey(s,v,p):
        v.pending=p; v.gate=True
        if not s.ceap: v.echo=False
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
                if v.gate and h.cnt(v.cur)==0 and v.cur not in f: v.gate=False; s.n+=1; v.offs=s.n; s.release(v)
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
    def run(s,n):
        for _ in range(n): s.sample()
def show(t,d): print('\n##',t); [print('   ',x) for x in d.log]
if __name__=='__main__':
    d=D(44100,echo=True,time=17640,end='Next'); d.setPlaying(True); d.note(ON,0,60); d.run(1000); d.setPlaying(False); d.note(OFF,0,60); d.run(40000); show('1. 鳴らしたまま再生を止め、同じブロックでホストがオフを送る(Echo オン)。停止は h1000',d)
    lost=0
    for k in range(40):
        d=D(96000,echo=True,time=100,clearEchoAtPress=True,frac=k/40); d.note(ON,0,60); d.run(200); d.note(OFF,0,60); d.run(99); d.note(ON,0,64); d.run(50); lost+=not any(x[1]=='押す' and x[3]==64 for x in d.log)
    print('\n## 2. Echo Time の終わりと次の音が同じ 1 サンプル、96 kHz。echoing を「押す時」に下ろす読み方: 次の音が消えた',lost,'/ 40')
    lost=0
    for k in range(40):
        d=D(96000,echo=True,time=100,frac=k/40); d.note(ON,0,60); d.run(200); d.note(OFF,0,60); d.run(99); d.note(ON,0,64); d.run(50); lost+=not any(x[1]=='押す' and x[3]==64 for x in d.log)
    print('   「来た音を覚える時」に下ろす読み方:',lost,'/ 40')
    for fs in (44100,96000,192000):
        c=0
        for k in range(40):
            d=D(fs,frac=k/40); d.note(ON,0,60); d.run(200); d.note(ON,0,64); d.run(1); d.program(0,7); d.run(50); c+= [x for x in d.log if x[1]=='押す'][-1][5]==7
        print('## 3.',fs,'Hz: 音符の 1 サンプル後に音色変更。前に来た音符が新しい音色で鳴った',c,'/ 40')
    for fs in (44100,96000,192000):
        c=0
        for k in range(40):
            d=D(fs,echo=True,frac=k/40); d.note(ON,0,60); d.run(200); d.note(ON,0,64); d.run(1); d.note(OFF,0,64); d.note(OFF,0,60); d.run(1); c+=d.v[0].echo and not any(x[1]=='押す' and x[3]==64 for x in d.log)
        print('## 4.',fs,'Hz: 待ちの間に離され Echo オン。鍵が上がったままエコーに入った瞬間があった',c,'/ 40')
    d=D(44100,clearCurOnMode=False,echo=True); 
    for ch in (0,1): d.note(ON,ch,60)
    d.run(100); d.setMode('Poly'); d.run(100)
    for p in (60,64,67): d.note(ON,0,p)
    d.run(100); show('5. Track で ch1、ch2 が同じ C4 → Mode=Poly → C E G。current を消さず「押されている = current の数」と読む(3 和音)',d); print('    鳴っている音',sorted(v.snd for v in d.v if v.keyDown))
    d=D(44100,clearCurOnMode=True,echo=True)
    for ch in (0,1): d.note(ON,ch,60)
    d.run(100); d.setMode('Poly'); d.run(100)
    for p in (60,64,67): d.note(ON,0,p)
    d.run(100); print('    current を消す読み方:',sorted(v.snd for v in d.v if v.keyDown))
    d=D(44100,arp=True); d.note(ON,0,60); d.run(100); d.program(0,5); d.note(ON,0,64); d.run(100); show('6. Arp オンで C を押したまま、同じ位置に音色変更 5 と E のオン',d)
    d=D(44100,echo=True,mode='Poly',end='Next'); d.setPlaying(True); d.note(ON,0,60); d.note(ON,0,64); d.run(100); d.note(OFF,0,64); d.note(ON,0,65); d.run(100); show('7. Poly、Next Note、再生中。C を押したまま E→F(同じ位置)',d)
    # 届く順の入れ替え(エコー、Poly、Next Note、Arp を含む)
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
    print('\n## 8. 無作為',N,'例 × 12 通りの順: 割れた例',bad)
    # 鳴りっぱなし: 全部のオフを送った後、Time または停止で必ず鍵が上がるか
    bad=0
    for t in range(3000):
        d=D(random.choice([44100,96000,192000]),echo=random.random()<.7,time=random.choice([1,5,30]),end=random.choice(['Time','Next']),mode=random.choice(['Track','Poly']),arp=random.random()<.4); d.setPlaying(random.random()<.5); held=[]
        for _ in range(random.randint(3,25)):
            r=random.random()
            if r<.5: x=(random.randint(0,2),random.choice([60,62,64,65,67])); d.note(ON,*x); held.append(x)
            elif r<.85 and held: d.note(OFF,*held.pop(random.randrange(len(held))))
            elif r<.9: d.setMode(random.choice(['Track','Poly']))
            elif r<.95: d.program(random.randint(0,2),random.randint(1,9))
            d.run(random.randint(0,6))
        for x in held: d.note(OFF,*x)
        d.run(3); d.setPlaying(False); d.run(60); bad+=any(v.keyDown or v.wait for v in d.v)
    print('## 9. 無作為 3000 例: 全部離して停止した後に鍵が下がったまま',bad)
