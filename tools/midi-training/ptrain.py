import sys, os, glob, time, threading, queue, pickle; HERE=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,HERE)
import numpy as np, jax, jax.numpy as jnp, optax, pfeat, pnet
from scipy.signal import fftconvolve
A=os.environ.get('A2M','.')+'/'; HOP=441; SR=22050
class Pool:
    def __init__(s): s.f={}; s.scan()
    def scan(s):
        g=lambda p:sorted(glob.glob(A+p)); s.own=g('data/pitch/*_l.npy'); s.gt=g('data/real/gtr_*_l.npy'); s.mn=g('data/real/mn_*_l.npy'); s.sl=g('data/real/sl_*_l.npy'); s.vo=g('data/real/vo_*_l.npy'); s.dr=g('data/drums/*_l.npy')+g('data/real/eg_*_l.npy')
    def lab(s,p):
        """start, end, pitch, velocity, lead; and what may be learnt from it: velocities, a lead, how far its starts can be trusted"""
        if p not in s.f:
            l=np.load(p); b=os.path.basename(p)[:2]
            if b=='sl': l=l[l[:,4]>=0]; l=np.c_[l[:,:4],np.zeros(len(l))]; m=(1,0,1)
            elif b=='gt': l=np.c_[l[:,:4],np.zeros(len(l))]; m=(0,0,1)
            elif b=='mn': l=np.c_[l[:,:4],np.zeros(len(l))]; m=(0,0,.35)
            elif b=='vo': l=np.c_[l[:,:4],np.ones(len(l))]; m=(0,1,.6)
            else: m=(1,int(l[0,5]),1); l=l[:,:5]
            s.f[p]=(l.astype('f'),m)
        return s.f[p]
def seg(rng,p,n,sp,rate=1):
    x=np.load(p[:-6]+'.npy',mmap_mode='r'); m=int(n*sp)+2; m*=rate; o=int(rng.integers(0,max(1,len(x)-m))); y=np.array(x[o:o+m],'f')/32767; y=np.pad(y,(0,m-len(y)))
    if rate==2: y=np.convolve(y,[.02,-.06,-.02,.3,.52,.3,-.02,-.06,.02],'same')[::2]; o/=2
    return np.interp(np.arange(n)*sp,np.arange(len(y)),y).astype('f'),o
def add(rng,Y,D,p,n,k):
    T=n//HOP; sp=2**((k+rng.normal(0,.07))/12); x,o=seg(rng,p,n,sp,2 if os.path.basename(p)[:2]=='sl' else 1); L,m=D.lab(p); y,w=Y
    a=(L[:,0]*SR-o)/sp/HOP; b=(L[:,1]*SR-o)/sp/HOP; q=np.round(L[:,2]).astype(int)-21+k; ok=(b>0)&(a<T)&(q>=0)&(q<88)
    for s,e,f,v,ld in zip(a[ok],b[ok],q[ok],L[ok,3],L[ok,4]):
        i0,i1=max(0,int(round(s))),min(T,max(int(round(s))+1,int(round(e)))); y[i0:i1,f,1]=1
        if ld: y[i0:i1,f,4]=1
        for z,c in ((s,0),(e,2)):
            i=int(np.floor(z))
            for j in (i-1,i,i+1,i+2):
                h=1-abs(j-z)/2
                if 0<=j<T and h>0:
                    y[j,f,c]=max(y[j,f,c],h)
                    if c==0 and m[0]: y[j,f,3]=v/127; w[j,f,3]=1
    return x,m
def make(rng,D,n=256*HOP):
    T=n//HOP; r=rng.random(); y=np.zeros((T,88,5),'f'); w=np.zeros((T,88,5),'f'); w[...,:3]=1; g=rng.random()
    src=D.gt if r<.17 and D.gt else D.mn if r<.32 and D.mn else D.sl if r<.50 and D.sl else D.vo if r<.58 and D.vo else D.own; p=src[rng.integers(len(src))]
    k=int(rng.integers(-3,4)) if src is not D.sl and rng.random()<.6 else 0; x,m=add(rng,(y,w),D,p,n,k); lead=m[1]; on=m[2]
    if src is D.vo and rng.random()<.75:         # a singer over something played
        z=D.gt if rng.random()<.4 and D.gt else D.own; q=z[rng.integers(len(z))]; yl=y[...,4].copy(); b,mb=add(rng,(y,w),D,q,n,0); y[...,4]=yl; x=x/(np.sqrt((x**2).mean())+1e-4)+b/(np.sqrt((b**2).mean())+1e-4)*rng.uniform(.25,1.2)
    elif rng.random()<.13 and not lead:            # two at once
        q=D.own[rng.integers(len(D.own))]; b,mb=add(rng,(y,w),D,q,n,int(rng.integers(-2,3))); x=x/(np.sqrt((x**2).mean())+1e-4)+b/(np.sqrt((b**2).mean())+1e-4)*rng.uniform(.3,1.1); lead=0
    w[...,0]*=on; w[...,2]*=on*.7; w[...,4]=lead
    if src is not D.sl and D.dr and rng.random()<.3:
        b,_=seg(rng,D.dr[rng.integers(len(D.dr))],n,1.0,2); x=x/(np.sqrt((x**2).mean())+1e-4)+b/(np.sqrt((b**2).mean())+1e-4)*rng.uniform(.1,1.3)
    x=x/(np.abs(x).max()+1e-6)
    if g<.16: d=rng.uniform(1.5,8); x=np.tanh(x*d); x/=np.abs(x).max()+1e-6
    if g>.7:
        ln=int(SR*rng.uniform(.2,1.6)); ir=rng.standard_normal(ln)*np.exp(-6.9*np.arange(ln)/ln); ir/=np.sqrt((ir**2).sum()); x=x+rng.uniform(.04,.4)*fftconvolve(x,ir.astype('f'))[:n]
    if rng.random()<.3: x=x+rng.standard_normal(n).astype('f')*10**(rng.uniform(-75,-38)/20)
    return x/(np.abs(x).max()+1e-6)*10**(rng.uniform(-12,0)/20),y,w
def tilt(rng,S):
    B=S.shape[0]; z=np.linspace(-1,1,S.shape[2],dtype='f'); c=rng.normal(0,[.18,.12,.08,.06],(B,4)); g=c[:,:1]*z+c[:,1:2]*np.cos(np.pi*z)+c[:,2:3]*np.sin(2*np.pi*z)+c[:,3:]*np.cos(5*np.pi*z+3*c[:,:1]); return S+g[:,None,:,None].astype('f')
def loader(q,seed,BS):
    rng=np.random.default_rng(seed); D=Pool(); k=0
    while True:
        k+=1
        try: b=[make(rng,D) for _ in range(BS)]
        except Exception as e: print('loader',repr(e)[:200],flush=True); D.scan(); continue
        x,y,w=[np.stack(z) for z in zip(*b)]; q.put((pfeat.stack(tilt(rng,pfeat.spec(x))),y,w))
_J={}
def infer(P,S,x,chunk=1024,pad=96,s=None):
    F=pfeat.stack(pfeat.spec(x)); T=len(F); out=[]; f=_J.setdefault('f',jax.jit(lambda P,S,F:pnet.fwd(P,S,F)[0]))
    for a in range(0,T,chunk-2*pad):
        lo=a-pad; w=np.full((chunk,264,12),pfeat.FLOOR,'f'); s=max(0,lo); e=min(T,lo+chunk); w[s-lo:e-lo]=F[s:e]; o=np.asarray(f(P,S,w[None]))[0]; out.append(o[pad:chunk-pad])
        if a+chunk-2*pad>=T: break
    o=np.concatenate(out)[:T]; o=np.array(o); o[...,[0,1,2,4]]=1/(1+np.exp(-o[...,[0,1,2,4]])); return o
if __name__=='__main__':
    tag=sys.argv[1]; STEPS=int(sys.argv[2]); LIM=float(sys.argv[3])*3600 if len(sys.argv)>3 else 1e9; C=int(os.environ.get('NC',40)); H=int(os.environ.get('NH',32)); BS=8; NL=int(os.environ.get('NL',1)); q=queue.Queue(6)
    for i in range(NL): threading.Thread(target=loader,args=(q,11+i,BS),daemon=True).start()
    P,S=pnet.init(c=C,h=H); st=0; ck=A+'ck/%s.pkl'%tag; os.makedirs(A+'ck',exist_ok=True)
    def mk(n):
        sch=optax.warmup_cosine_decay_schedule(2e-4,3e-3,min(300,n//4+1),n,3e-5); return optax.chain(optax.clip_by_global_norm(1.0),optax.adamw(sch,weight_decay=1e-4))
    opt=mk(max(STEPS,1000)); O=opt.init(P)
    if os.path.exists(ck): P,S,O,st=pickle.load(open(ck,'rb')); print('from',st)
    PW=jnp.array([4.,1.6,2.5,0,2.])
    def loss(P,S,F,y,w,k):
        o,N=pnet.fwd(P,S,F,True,k); l=w*(PW*y*jax.nn.softplus(-o)+(1-y)*jax.nn.softplus(o)); l=l[...,jnp.array([0,1,2,4])]*jnp.array([1.,.6,.4,.35]); b=l.sum((2,3)).mean(); return b+4*(w[...,3]*(o[...,3]-y[...,3])**2).sum()/(w[...,3].sum()+1),(N,l.sum(2).mean((0,1)))
    @jax.jit
    def step(P,S,O,F,y,w,k):
        (l,(N,b)),g=jax.value_and_grad(loss,has_aux=True)(P,S,F,y,w,k); u,O=opt.update(g,O,P); return optax.apply_updates(P,u),N,O,b
    if STEPS==0:                                  # as many as the time allows: twenty steps are timed first
        q0=q.get(); step(P,S,O,*q0,jax.random.PRNGKey(0)); z=time.time()
        for i in range(20): jax.block_until_ready(step(P,S,O,*q.get(),jax.random.PRNGKey(i)))
        STEPS=int(.96*LIM/((time.time()-z)/20)); print('steps',STEPS,(time.time()-z)/20,'s each',flush=True); opt=mk(STEPS); O=opt.init(P); step.clear_cache()
    def keep(n):
        np.savez(A+'ck/%s.tmp.npz'%tag,step=st,**{'/'.join(str(getattr(k,'key',k)) for k in p):np.asarray(v,'f') for p,v in jax.tree_util.tree_flatten_with_path({'P':P,'S':S})[0]}); os.replace(A+'ck/%s.tmp.npz'%tag,A+'ck/%s.now.npz'%tag)
    t=time.time(); r=[]; key=jax.random.PRNGKey(st)
    while st<STEPS and time.time()-t<LIM:
        key,k=jax.random.split(key); P,S,O,l=step(P,S,O,*q.get(),k); st+=1; r.append(np.asarray(l))
        if st%50==0: print(st,'start %.3f sounding %.3f end %.3f lead %.3f'%tuple(np.mean(r[-50:],0)),round(time.time()-t),'s',flush=True)
        if st%200==0 or st==STEPS: pickle.dump(jax.device_get((P,S,O,st)),open(ck+'.tmp','wb')); os.replace(ck+'.tmp',ck); keep(st)
    pickle.dump(jax.device_get((P,S,O,st)),open(ck,'wb'))

    keep(st)
