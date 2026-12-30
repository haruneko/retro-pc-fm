# 直した後のノートの決まり(DESIGN 3.2, 3.3)の試作。同じ位置のノートを届く順を全部入れ替えて、結果が同じかを見る。
import itertools, sys
QCAP=16
class Voice:
    def __init__(s): s.pitch=None; s.n=0; s.pressed=0; s.released=0; s.keyon=False; s.vel=0
class Notes:
    """mode 'track': チャンネル 0..2 がそれぞれ 1 声。 'poly': 全チャンネルを 3 声に割り振る"""
    def __init__(s, mode):
        s.mode=mode; s.v=[Voice() for _ in range(3)]
        s.stolen=[[0]*128 for _ in range(3)]  # track: トラックごと。poly: [0] だけ使う
        s.late=[[0]*128 for _ in range(3)]
        s.q=[]; s.serial=0; s.log=[]
    def grp(s,ch): return ch if s.mode=='track' else 0
    def voices(s,ch): return [s.v[ch]] if s.mode=='track' else s.v
    def _release(s,g,ch,p):
        if s.stolen[g][p]>0: s.stolen[g][p]-=1; return True
        for v in s.voices(ch):
            if v.pitch==p and v.n>0:
                v.n-=1
                if v.n==0: s.serial+=1; v.released=s.serial
                return True
        return False
    def on(s,ch,p,vel=100):
        if s.mode=='track' and ch>2: return
        if len(s.q)==QCAP: s._apply_on(*s.q.pop(0))
        s.q.append((ch,p,vel))
    def off(s,ch,p):
        if s.mode=='track' and ch>2: return
        g=s.grp(ch)
        if not s._release(g,ch,p): s.late[g][p]+=1   # 前からの音が無い: この位置のオンの後に回す
    def _apply_on(s,ch,p,vel):
        g=s.grp(ch); s.serial+=1
        if s.mode=='track':
            v=s.v[ch]
            if v.pitch!=p and v.n>0: s.stolen[g][v.pitch]+=v.n; v.n=0
        else:
            c=[v for v in s.v if v.pitch==p]            # 1. 同じ音程の声(余韻中も含む)
            if c: v=c[0]
            else:
                free=[v for v in s.v if v.n==0]
                if free: v=min(free,key=lambda v:(v.released, s.v.index(v)))   # 2. 離されたのが一番古い声
                else:
                    v=min(s.v,key=lambda v:v.pressed)   # 3. 押されたのが一番古い声を止める
                    s.stolen[g][v.pitch]+=v.n; v.n=0
        v.pitch=p; v.n+=1; v.vel=vel; v.pressed=s.serial; v.keyon=True
    def flush(s):
        """次のサンプルを作る直前。結果(声ごとの 音程, 押されているか, キーオンするか)を返す"""
        for e in s.q: s._apply_on(*e)
        s.q=[]
        for g in range(3):
            for p in range(128):
                while s.late[g][p]>0:
                    s.late[g][p]-=1
                    s._release(g,g,p)        # 無ければ捨てる
        out=[]
        for v in s.v:
            ko = v.keyon and v.n>0       # 長さ 0 の音は鳴らさない
            v.keyon=False
            out.append((v.pitch, v.n>0, ko))
        return out
def run(mode, batches):
    n=Notes(mode); res=[]
    for b in batches:
        for (k,ch,p) in b:
            (n.on if k=='on' else n.off)(ch,p)
        res.append(n.flush())
    return res, n
def norm(res):  # poly は声の番号を問わず、鳴っている音の集合とキーオンで比べる
    return [tuple(sorted((p,ko) for (p,h,ko) in r if h)) for r in res]
def allperm(mode, pre, last, label, limit=None):
    seen={}
    for perm in itertools.permutations(last):
        res,_=run(mode, pre+[list(perm)])
        seen.setdefault(str(norm(res)[-1]),[]).append(perm)
    print(f"{label}: 順列 {sum(len(v) for v in seen.values())} 通り -> 結果 {len(seen)} 種類: {list(seen)[:3]}")
    return len(seen)==1
C,E,F,G,A=60,64,65,67,69
ok=True
# Poly (レビュー 2 の 3 つの進行)
ok&=allperm('poly',[[('on',0,C)],[('on',0,E)],[('on',0,G)]],[('on',0,F),('off',0,E)],"Poly C G 保持, E->F")
ok&=allperm('poly',[[('on',0,C)],[('on',0,E)],[('on',0,G)]],[('on',0,F),('on',0,A),('off',0,E),('off',0,G)],"Poly C 保持, EG->FA")
ok&=allperm('poly',[[('on',0,C)],[('on',0,E)],[('on',0,G)]],[('on',0,C),('on',0,F),('on',0,A),('off',0,C),('off',0,E),('off',0,G)],"Poly CEG->CFA(C 打ち直し)")
# Track (レビュー 3): A(0-4) B(1-2) A(4-)
ok&=allperm('track',[[('on',0,A)],[('on',0,62)],[('off',0,62)]],[('on',0,A),('off',0,A)],"Track A,B,A(古い A のオフと同じ位置)")
# 同じ音程の連打、違う音程への移り
ok&=allperm('track',[[('on',0,A)]],[('on',0,A),('off',0,A)],"Track 同音連打")
ok&=allperm('track',[[('on',0,A)]],[('on',0,62),('off',0,A)],"Track A->D")
ok&=allperm('track',[],[('on',0,A),('off',0,A)],"Track 長さ 0 の音(鳴らない)")
ok&=allperm('track',[[('on',0,C)]],[('on',0,A),('off',0,A)],"Track C 保持中に長さ 0 の A(C は止まり何も押されていない)")
# 位置が違う場合: 古い A のオフが後から来ても新しい A が切れない
res,_=run('track',[[('on',0,A)],[('on',0,62)],[('on',0,A)],[('off',0,A)],[('off',0,62)],[('off',0,A)]])
print("Track A 長押し, B, A, その後 古い A オフ, B オフ, A オフ:",[r[0] for r in res]); ok&=(res[3][0][1] and res[4][0][1] and not res[5][0][1])
# Poly: 止められた音のオフが新しい音を消さない
res,_=run('poly',[[('on',0,60)],[('on',0,62)],[('on',0,64)],[('on',0,65)],[('on',0,60)],[('off',0,60)],[('off',0,60)]])
print("Poly 4 音めで C を止め, C を押し直し, C オフ 2 回:",norm(res)[4:]); ok&=((60,False) in norm(res)[5]) and all(p!=60 for p,_ in norm(res)[6])
# 無作為: 1 つの位置に 6 個までのノートを置き、全順列で一致するか(Track と Poly)
import random
random.seed(1); bad=0; tot=0
for mode in ('track','poly'):
    for t in range(1500):
        pre=[]
        for _ in range(random.randint(0,5)):
            pre.append([(random.choice(['on','on','off']),0,random.choice([60,62,64,65,67]))])
        last=[(random.choice(['on','off']),0,random.choice([60,62,64,65,67])) for _ in range(random.randint(2,6))]
        seen=set()
        for perm in set(itertools.permutations(last)):
            # オン同士の順は「最後のものが鳴る」決まりなので保つ: オンの相対順が元と同じ順列だけ比べる
            ons=[e for e in perm if e[0]=='on']
            if ons!=[e for e in last if e[0]=='on']: continue
            res,n=run(mode,pre+[list(perm)])
            st=(str(norm(res)[-1]), str(n.stolen), str(sorted((v.pitch,v.n) for v in n.v if v.n)))
            seen.add(st)
        tot+=1; bad+= (len(seen)!=1)
print(f"無作為 {tot} 例(オン同士の順は保ち、オフの位置を全部入れ替え): 結果が割れた例 {bad}")
ok&=(bad==0)
print("OK" if ok else "NG"); sys.exit(0 if ok else 1)
