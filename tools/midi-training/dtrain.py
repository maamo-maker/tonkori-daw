import os; A2M=os.environ.get('A2M','.')
import sys, os, glob, time, threading, queue, pickle, json; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import numpy as np, jax, jax.numpy as jnp, optax, dfeat, dnet
from scipy.signal import fftconvolve
A=A2M+'/'; CL=['kick','snare','stick','clap','chh','ohh','phh','tomL','tomM','tomH','crash','ride']
GMD={36:0,35:0,38:1,40:1,37:2,48:9,50:9,45:8,47:8,43:7,58:7,41:7,46:5,26:5,42:4,22:4,44:6,49:10,55:10,57:10,52:10,51:11,59:11,53:11}
GMS=dict(GMD); GMS.update({39:3,58:None,47:8,48:9,43:7,41:7}); GMS={k:v for k,v in GMS.items() if v is not None}
class Pool:
    def __init__(s): s.f={}; s.scan()
    def scan(s):
        s.own=sorted(glob.glob(A+'data/drums/*_l.npy')); s.sl=sorted(glob.glob(A+'data/real/sl_*_l.npy')); s.eg=sorted(glob.glob(A+'data/real/eg_*_l.npy')); s.bg=sorted(glob.glob(A+'data/real/gtr_*_l.npy'))+sorted(glob.glob(A+'data/real/mn_*_l.npy'))
    def lab(s,p):
        if p not in s.f:
            l=np.load(p); b=os.path.basename(p)
            if b[:2]=='sl': l=np.array([(q[0],GMS[int(q[2])],q[3]) for q in l if q[4]<0 and int(q[2]) in GMS],'f').reshape(-1,3)
            elif b[:2]=='eg': l=np.array([(q[0],GMD[int(q[2])],q[3]) for q in l if int(q[2]) in GMD],'f').reshape(-1,3)
            s.f[p]=l
        return s.f[p]
def seg(rng,p,n,sp=1.0):
    x=np.load(p[:-6]+'.npy',mmap_mode='r'); m=int(n*sp)+2; o=int(rng.integers(0,max(1,len(x)-m))); y=np.array(x[o:o+m],'f')/32767; y=np.pad(y,(0,m-len(y)))
    if sp!=1: y=np.interp(np.arange(n)*sp,np.arange(m),y).astype('f')
    return y[:n],o
def make(rng,D,n=512*441):
    r=rng.random(); T=n//441; sp=float(np.exp(rng.normal(0,.09))) if rng.random()<.5 else 1.0
    src=D.sl if (r<.22 and D.sl) else D.eg if (r<.42 and D.eg) else D.own
    p=src[rng.integers(len(src))]; x,o=seg(rng,p,n,sp); L=D.lab(p); t=(L[:,0]*44100-o)/sp/441; k=(t>-2)&(t<T+2); L=L[k]; t=t[k]
    if src is not D.sl:
        u=rng.random()
        if u<.25: x=np.tanh(x*rng.uniform(1.5,6)); x/=np.abs(x).max()+1e-6
        if u>.72:
            ln=int(44100*rng.uniform(.15,.9)); ir=rng.standard_normal(ln)*np.exp(-6.9*np.arange(ln)/ln); ir[:int(rng.uniform(0,400))]*=.2; ir/=np.sqrt((ir**2).sum()); x=x+rng.uniform(.05,.45)*fftconvolve(x,ir.astype('f'))[:n]
        if rng.random()<.5 and D.bg:
            # music behind the drums, from quiet to louder than them
            b=np.zeros(n,'f')
            for _ in range(rng.integers(1,3)):
                q,_o=seg(rng,D.bg[rng.integers(len(D.bg))],n//2+1); q=np.repeat(q,2)[:n]; q[1:-1]=.25*q[:-2]+.5*q[1:-1]+.25*q[2:]; b+=q*rng.uniform(.3,1)
            e=np.sqrt((x**2).mean()+1e-9)/np.sqrt((b**2).mean()+1e-9); x=x+b*e*10**(rng.uniform(-20,8)/20)
    elif rng.random()<.3 and D.own:       # another kit on top would confuse the labels: no; a little noise instead
        x=x+rng.standard_normal(n).astype('f')*10**(rng.uniform(-70,-45)/20)
    x=x/(np.abs(x).max()+1e-6)*10**(rng.uniform(-14,0)/20)
    y=np.zeros((T,12),'f'); v=np.zeros((T,12),'f'); m=np.zeros((T,12),'f')
    for a,(c,w) in zip(t,L[:,1:]):
        i=int(np.floor(a))
        for j in (i-1,i,i+1,i+2):
            h=1-abs(j-a)/2
            if 0<=j<T and h>0:
                if h>y[j,int(c)]: y[j,int(c)]=h; v[j,int(c)]=w/127; m[j,int(c)]=1
    return x,y,v,m
def tilt(rng,F):
    # the colour of a room, a microphone, a mixing desk: a smooth curve over the bands
    B=F.shape[0]; z=np.linspace(-1,1,84,dtype='f'); c=rng.normal(0,[.16,.10,.08],(B,3)); g=c[:,:1]*z+c[:,1:2]*np.cos(np.pi*z)+c[:,2:]*np.sin(2*np.pi*z)
    return F+g[:,None,:,None].astype('f')
def loader(q,seed,BS):
    rng=np.random.default_rng(seed); D=Pool(); k=0
    while True:
        k+=1
        if k%150==0: D.scan()
        try: b=[make(rng,D) for _ in range(BS)]
        except Exception as e: print('loader',e,flush=True); D.scan(); continue
        x,y,v,m=[np.stack(z) for z in zip(*b)]; q.put((tilt(rng,dfeat.feat(x)),y,v,m))
def infer(P,S,x,chunk=2048,pad=128):
    F=dfeat.feat(x); T=len(F); out=[]
    for a in range(0,T,chunk-2*pad):
        lo=a-pad; w=np.full((chunk,84,2),np.float32(-1.4)); s=max(0,lo); e=min(T,lo+chunk); w[s-lo:e-lo]=F[s:e]; o,v=_inf(P,S,w[None]); o=np.concatenate([np.asarray(jax.nn.sigmoid(o))[0],np.asarray(v)[0]],1)[pad:chunk-pad]; out.append(o)
        if a+chunk-2*pad>=T: break
    return np.concatenate(out)[:T]
@jax.jit
def _inf(P,S,F): o,v,_=dnet.fwd(P,S,F); return o,v
if __name__=='__main__':
    tag=sys.argv[1]; STEPS=int(sys.argv[2]); LIM=float(sys.argv[3])*3600 if len(sys.argv)>3 else 1e9; BS=12; q=queue.Queue(6); E=os.environ.get
    for i in range(int(E('NL',1))): threading.Thread(target=loader,args=(q,7+i,BS),daemon=True).start()
    P,S=dnet.init(c1=int(E('NC',20)),c2=2*int(E('NC',20)),d=int(E('ND',112)),h=int(E('NH',64))); st=0; ck=A+'ck/%s.pkl'%tag; os.makedirs(A+'ck',exist_ok=True)
    def mk(n):
        sch=optax.warmup_cosine_decay_schedule(2e-4,3e-3,min(300,n//4+1),n,3e-5); return optax.chain(optax.clip_by_global_norm(1.0),optax.adamw(sch,weight_decay=1e-4))
    opt=mk(max(STEPS,1000)); O=opt.init(P)
    if os.path.exists(ck): P,S,O,st=pickle.load(open(ck,'rb')); print('from',st)
    PW=jnp.array([2.5,2.5,5,5,3,4,5,5,5,5,4,3])
    def loss(P,S,F,y,v,m,k):
        o,vv,N=dnet.fwd(P,S,F,True,k); l=PW*y*jax.nn.softplus(-o)+(1-y)*jax.nn.softplus(o); return l.sum(-1).mean()+ (m*(vv-v)**2).sum()/(m.sum()+1)*.5,(N,l.sum(-1).mean())
    @jax.jit
    def step(P,S,O,F,y,v,m,k):
        (l,(N,b)),g=jax.value_and_grad(loss,has_aux=True)(P,S,F,y,v,m,k); u,O=opt.update(g,O,P); return optax.apply_updates(P,u),N,O,b
    if STEPS==0:                                  # as many as the time allows: twenty steps are timed first
        q0=q.get(); step(P,S,O,*q0,jax.random.PRNGKey(0)); z=time.time()
        for i in range(20): jax.block_until_ready(step(P,S,O,*q.get(),jax.random.PRNGKey(i)))
        STEPS=int(.96*LIM/((time.time()-z)/20)); print('steps',STEPS,(time.time()-z)/20,'s each',flush=True); opt=mk(STEPS); O=opt.init(P); step.clear_cache()
    def keep(n):
        np.savez(A+'ck/%s.tmp.npz'%tag,step=st,**{'/'.join(str(getattr(k,'key',k)) for k in p):np.asarray(v,'f') for p,v in jax.tree_util.tree_flatten_with_path({'P':P,'S':S})[0]}); os.replace(A+'ck/%s.tmp.npz'%tag,A+'ck/%s.now.npz'%tag)
    t=time.time(); r=[]; key=jax.random.PRNGKey(st)
    while st<STEPS and time.time()-t<LIM:
        key,k=jax.random.split(key); P,S,O,l=step(P,S,O,*q.get(),k); st+=1; r.append(float(l))
        if st%100==0: print(st,'loss %.4f'%np.mean(r[-100:]),round(time.time()-t),'s',flush=True); pickle.dump(jax.device_get((P,S,O,st)),open(ck+'.tmp','wb')); os.replace(ck+'.tmp',ck); keep(st)

    keep(st)
