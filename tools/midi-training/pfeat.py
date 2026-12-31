# the note detector's ears: 50 frames a second at 22.05 kHz, three bands a semitone from A0 up, in two views:
# one sharp in pitch (long windows low down), one sharp in time (windows a quarter as long)
import numpy as np
SR=22050; HOP=441; LO=21-1/3; NB=311; HARM=(0.5,1,2,3,4,5,6,7,8); HT=(1,2,3); NF=264
HZ=440*2**((LO+np.arange(NB)/3-69)/12)
SIZES=(8192,4096,2048,1024,512)
A=np.digitize(HZ,[190,420,900]); B=np.minimum(A+2,4)          # which spectrum each band is read from
def bank(n,sel):
    M=np.zeros((NB,n//2+1),'f'); bw=SR/n; hz=np.arange(n//2+1)*bw
    for b in np.where(sel)[0]:
        c=HZ[b]; h=max(bw,c*(2**(1/36)-1)); w=(1-np.abs(hz-c)/h).clip(0); M[b]=w/w.sum()
    return M
BA=[bank(n,A==i) if (A==i).any() else None for i,n in enumerate(SIZES)]; BB=[bank(n,B==i) if (B==i).any() else None for i,n in enumerate(SIZES)]
WN=[np.hanning(n+1)[:-1].astype('f')*2/n for n in SIZES]
def spec(x):
    x=np.asarray(x,'f'); T=x.shape[-1]//HOP; P=SIZES[0]//2; p=np.pad(x,[(0,0)]*(x.ndim-1)+[(P,P)]); a=0; b=0
    for i,n in enumerate(SIZES):
        if BA[i] is None and BB[i] is None: continue
        ix=P-n//2+np.arange(T)[:,None]*HOP+np.arange(n)[None]; m=np.abs(np.fft.rfft(p[...,ix]*WN[i],axis=-1)).astype('f')
        if BA[i] is not None: a=a+m@BA[i].T
        if BB[i] is not None: b=b+m@BB[i].T
    return np.stack([np.log10(a*1000+3e-2)*.6,np.log10(b*1000+3e-2)*.6],-1)     # ..., T, NB, 2
SH=[int(round(36*np.log2(h))) for h in HARM]; ST=[int(round(36*np.log2(h))) for h in HT]; FLOOR=np.float32(np.log10(3e-2)*.6)
def stack(S):
    """a band and its harmonics side by side: ..., T, 264, 12"""
    out=np.full(S.shape[:-2]+(NF,len(SH)+len(ST)),FLOOR,'f')
    for v,(shs,o) in enumerate(((SH,0),(ST,len(SH)))):
        for k,s in enumerate(shs):
            a=max(0,-s); b=min(NF,NB-s); out[...,a:b,o+k]=S[...,a+s:b+s,v]
    return out
