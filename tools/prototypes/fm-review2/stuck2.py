import random
from drvfix import *
random.seed(5); best=None; n=0
def play(cfg,pl,ev):
    d=D(**cfg); d.setPlaying(pl)
    for e in ev:
        if e[0] in(ON,OFF): d.note(e[0],*e[1])
        elif e[0]=='mode': d.setMode(e[1])
        elif e[0]=='run': d.run(e[1])
    d.run(3); d.setPlaying(False); d.run(80); return d
for t in range(20000):
    cfg=dict(fs=random.choice([44100,96000]),echo=random.random()<.7,time=random.choice([1,5,30]),end=random.choice(['Time','Next']),mode=random.choice(['Track','Poly']),arp=random.random()<.4)
    ev=[];held=[]
    for _ in range(random.randint(2,9)):
        r=random.random()
        if r<.5: x=(random.randint(0,2),random.choice([60,62,64,65,67])); ev.append((ON,x)); held.append(x)
        elif r<.85 and held: ev.append((OFF,held.pop(random.randrange(len(held)))))
        elif r<.9: ev.append(('mode',random.choice(['Track','Poly'])))
        ev.append(('run',random.randint(0,6)))
    ev+=[(OFF,x) for x in held]; pl=random.random()<.5
    d=play(cfg,pl,ev)
    if any(v.keyDown or v.wait for v in d.v):
        n+=1
        if best is None or len(ev)<len(best[2]): best=(cfg,pl,ev,d)
print(n); print(best[:3]); show('',best[3])
