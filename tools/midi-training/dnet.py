from nn import *; NC=12
def init(seed=0,c1=20,c2=40,d=112,h=64):
    r=np.random.default_rng(seed); P={};S={}
    for n,k,i,o in (('a',(3,3),2,c1),('b',(3,3),c1,c1),('c',(3,3),c1,c2),('d',(3,3),c2,c2)): P[n],S[n]=cbn_init(r,k,i,o)
    P['e'],S['e']=cbn_init(r,(3,9),c2,d); P['f']=gru_init(r,d,h); P['g']=gru_init(r,d,h); P['o']=dense_init(r,2*h,NC,.3); P['v']=dense_init(r,2*h,NC,.3); P['o']['b']=P['o']['b']-3.5; return P,S
def pool3(x): return x[:,:,:x.shape[2]//3*3].reshape(x.shape[0],x.shape[1],-1,3,x.shape[3]).max(3)
def fwd(P,S,x,train=False,key=None):
    N={}; y,N['a']=cbn(P['a'],S['a'],x,train); y,N['b']=cbn(P['b'],S['b'],y,train); y=pool3(y)
    if train: k=jax.random.split(key,3); y=drop(k[0],y,.1)
    y,N['c']=cbn(P['c'],S['c'],y,train); y,N['d']=cbn(P['d'],S['d'],y,train); y=pool3(y)      # B T 9 c2
    if train: y=drop(k[1],y,.15)
    z=jax.lax.conv_general_dilated(y,P['e']['w'],(1,1),((1,1),(0,0)),dimension_numbers=('NHWC','HWIO','NHWC'))
    if train: m=z.mean((0,1,2)); v=z.var((0,1,2)); N['e']={'m':.95*S['e']['m']+.05*m,'v':.95*S['e']['v']+.05*v}
    else: m,v=S['e']['m'],S['e']['v']; N['e']=S['e']
    y=jax.nn.relu((z-m)/jnp.sqrt(v+1e-3)*P['e']['g']+P['e']['b'])[:,:,0].transpose(1,0,2)
    if train: y=drop(k[2],y,.2)
    h=jnp.concatenate([gru(P['f'],y),gru(P['g'],y,True)],-1).transpose(1,0,2); return dense(P['o'],h),dense(P['v'],h),N
