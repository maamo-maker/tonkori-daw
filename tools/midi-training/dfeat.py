# the drum detector's ears: two spectra a frame (46 ms and 12 ms long), 100 frames a second, in 84 bands from 30 Hz to 17 kHz
import numpy as np
SR=44100; HOP=441; NB=84; N1=2048; N2=512
def bank(n):
    ed=np.geomspace(28,17500,NB+2); hz=np.arange(n//2+1)*SR/n; B=np.zeros((NB,n//2+1),'f'); bw=SR/n
    for b in range(NB):
        lo,c,hi=ed[b],ed[b+1],ed[b+2]; lo=min(lo,c-bw); hi=max(hi,c+bw); w=np.minimum((hz-lo)/(c-lo),(hi-hz)/(hi-c)).clip(0); B[b]=w/w.sum()
    return B
B1,B2=bank(N1),bank(N2); W1,W2=[np.hanning(n+1)[:-1].astype('f')*2/n for n in (N1,N2)]
def feat(x):
    """x: samples, or a batch; frame t is centred on sample t*HOP. -> (..., T, NB, 2)"""
    x=np.asarray(x,'f'); T=x.shape[-1]//HOP; p=np.pad(x,[(0,0)]*(x.ndim-1)+[(N1//2,N1//2)]); out=[]
    for n,w,B in ((N1,W1,B1),(N2,W2,B2)):
        o=N1//2-n//2; ix=o+np.arange(T)[:,None]*HOP+np.arange(n)[None]; m=np.abs(np.fft.rfft(p[...,ix]*w,axis=-1)).astype('f')@B.T; out.append(np.log10(m*300+1e-2)*.7)
    return np.stack(out,-1)
