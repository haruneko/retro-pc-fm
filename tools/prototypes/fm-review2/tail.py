# stopAll の後、レート変換に前の音が残る長さ(前後 0.75 ms の核、遅れ ceil(0.75ms))
import numpy as np, sys
sys.argv=['x']
fc=3993600/72; W=0.00075
def kern(t,fs):
    fcut=min(fs/2,fc/2); a=abs(t)<=W
    return np.where(a,(2*fcut/fc)*np.sinc(2*fcut*t)*np.i0(8*np.sqrt(np.clip(1-(t/W)**2,0,1)))/np.i0(8),0)
for fs in (44100,48000,96000):
    D=(3*fs+3999)//4000; N=4000; T=N//2
    k=np.arange(int(N/fs*fc)); t=(k+1)/fc
    x=np.where(t<=T/fs,0.3*np.sin(2*np.pi*440*t+1),0)     # T で切れる音
    y=np.array([np.sum(x*kern(m/fs-D/fs-t,fs)) for m in range(N)])
    nz=np.nonzero(np.abs(y)>0)[0]; big=np.nonzero(np.abs(y)>1e-3)[0]
    print(fs,"遅れ",D,"0.75ms =",round(W*fs,1),"サンプル。切った後 0 でない最後:",nz[-1]-T,"サンプル(%.2f ms)"%((nz[-1]-T)/fs*1000),"-60 dBFS を超える最後:",big[-1]-T, "0.75 ms の後の最大 %.4f"%np.abs(y[T+int(np.ceil(W*fs)):]).max())
