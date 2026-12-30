# FM の試作: ノートの解き方。決まりは SSG の DESIGN §3.2〜§3.4(2026-12-30 10:49 の版)と同じで、定義は SSG の試作から写した。
# 試作: §3 の「同じ位置のノートをまとめて解く」決まり。届く順を全部入れ替えて、結果が同じかを見る
import itertools
class Held:                      # 1 つの受け口(Track モードはチャンネルごと、Poly は全体)
    def __init__(s): s.old={}; s.new={}; s.seq={}; s.vel={}; s.n=0; s.pend=[]
    def count(s,p): return s.old.get(p,0)+s.new.get(p,0)
    def total(s): return sum(s.old.values())+sum(s.new.values())
    def resolve(s):
        """戻り値: この位置で新しく押された音程 {pitch: velocity}(長さ 0 の音符を除く)"""
        ons={}; offs={}
        for kind,p,v in s.pend:
            if kind=='on': c,mv=ons.get(p,(0,0)); ons[p]=(c+1,max(mv,v))
            else: offs[p]=offs.get(p,0)+1
        s.pend=[]
        for p,k in offs.items():           # 1. オフは前から押されている分を先に消す(古い方から)
            while k and s.old.get(p,0): s.old[p]-=1; k-=1
            while k and s.new.get(p,0): s.new[p]-=1; k-=1
            offs[p]=k
        fresh={}
        for p in sorted(ons):               # 2. 残ったオフは同じ位置のオンと打ち消す(長さ 0 の音符)
            c,v=ons[p]; c-=min(c,offs.get(p,0))
            if c>0:
                if s.count(p)==0 or s.old.get(p,0)==0: s.n+=1; s.seq[p]=s.n
                s.new[p]=s.new.get(p,0)+c; s.vel[p]=v; fresh[p]=v
        return fresh
    def mark_keyon(s):
        for p,c in list(s.new.items()): s.old[p]=s.old.get(p,0)+c
        s.new={}
class Mono:
    def __init__(s): s.h=Held(); s.cur=None; s.log=[]
    def step(s):
        fresh=s.h.resolve()
        if fresh: s.cur=max(fresh); s.log.append(('keyon',s.cur,fresh[s.cur]))
        return s.cur if (s.cur is not None and s.h.count(s.cur)>0) else None
class Poly:
    def __init__(s): s.h=Held(); s.v=[None]*3; s.gate=[False]*3; s.onseq=[0]*3; s.offseq=[0]*3; s.n=0
    def step(s):
        was=[s.gate[i] for i in range(3)]
        fresh=s.h.resolve()
        for i in range(3):                  # 離された声を先に空ける
            if s.gate[i] and s.h.count(s.v[i])==0 and s.v[i] not in fresh: s.gate[i]=False; s.n+=1; s.offseq[i]=s.n
        for p in sorted(fresh):             # 新しい音を低い方から割り振る
            i=next((i for i in range(3) if s.v[i]==p and (s.gate[i] or was[i] or True) and s.v[i]==p),None)
            if i is None:
                free=[i for i in range(3) if not s.gate[i]]
                i=min(free,key=lambda i:(s.offseq[i],i)) if free else min(range(3),key=lambda i:s.onseq[i])
            s.v[i]=p; s.gate[i]=True; s.n+=1; s.onseq[i]=s.n
        return sorted(s.v[i] for i in range(3) if s.gate[i])
def run(cls,timeline):
    """timeline: [(time,[events])]。同じ時刻の中の並びを全部試す"""
    results=set()
    slots=[ev for _,ev in timeline]
    for perm in itertools.product(*[list(itertools.permutations(e)) for e in slots]):
        m=cls(); out=[]
        for evs in perm:
            m.h.pend=list(evs); out.append(m.step() if cls is Mono else tuple(m.step()))
        results.add(tuple(out))
    return results

# ---- ここから FM のレビューで挙がった場面 ----
import random
C,D,E,F,G,A,B=60,62,64,65,67,69,71
on=lambda p,v=100:('on',p,v); off=lambda p:('off',p,0)
tests={
 'Poly: C・G は押したまま E->F (レビュー 2-2)':(Poly,[(0,[on(C)]),(1,[on(E)]),(2,[on(G)]),(3,[on(F),off(E)])]),
 'Poly: C は押したまま EG->FA (レビュー 2-2)':(Poly,[(0,[on(C)]),(1,[on(E)]),(2,[on(G)]),(3,[on(F),on(A),off(E),off(G)])]),
 'Poly: CEG->CFA、C も打ち直し (レビュー 2-2)':(Poly,[(0,[on(C)]),(1,[on(E)]),(2,[on(G)]),(3,[on(C),on(F),on(A),off(C),off(E),off(G)])]),
 'Track: A(0-4) B(1-2) A(4-) (レビュー 2-3)':(Mono,[(0,[on(A)]),(1,[on(B)]),(2,[off(B)]),(4,[on(A),off(A)]),(5,[])]),
 'Track: A を押したまま B、A。古い A のオフが後から来る':(Mono,[(0,[on(A)]),(1,[on(B)]),(2,[on(A)]),(3,[off(A)]),(4,[off(B)]),(5,[off(A)])]),
 'Track: 長さ 0 の音':(Mono,[(0,[on(A),off(A)]),(1,[])]),
 'Poly: 止められた C を押し直し、C のオフが 2 回':(Poly,[(0,[on(C)]),(1,[on(D)]),(2,[on(E)]),(3,[on(F)]),(4,[on(C)]),(5,[off(C)]),(6,[off(C)])]),
}
ok=True
for name,(cls,tl) in tests.items():
    r=run(cls,tl); ok&=(len(r)==1); print(('OK  ' if len(r)==1 else 'NG  ')+name, list(r)[0] if len(r)==1 else r)
# 無作為: 最後の位置に 2〜6 個のノートを置き、全部の順列で結果が 1 通りか
random.seed(2); bad=0; tot=0
for cls in (Mono,Poly):
    for t in range(1500):
        tl=[(i,[random.choice([on,on,off])(random.choice([C,D,E,F,G]))]) for i in range(random.randint(0,5))]
        tl.append((9,[random.choice([on,off])(random.choice([C,D,E,F,G])) for _ in range(random.randint(2,6))]))
        # 手前は 1 個ずつなので、入れ替わるのは最後の位置だけ
        r=run(cls,tl); tot+=1; bad+=(len(r)!=1)
print(f"無作為 {tot} 例(最後の位置の中を全順列): 結果が割れた例 {bad}"); ok&=(bad==0)
print("全部 OK" if ok else "NG あり")
