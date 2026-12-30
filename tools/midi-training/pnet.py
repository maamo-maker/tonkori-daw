from nn import *
def init(seed=0,c=40,h=32,heads=5):
    r=np.random.default_rng(seed); P={};S={}
    for n,k,i,o in (('a',(3,9),12,c),('b',(3,3),c,c),('c12',(1,3),c,c),('c7',(1,3),c,c),('c19',(1,3),c,c),('d',(3,3),c,c),('e',(3,5),c,c)): P[n],S[n]=cbn_init(r,k,i,o)
    P['f']=gru_init(r,c,h); P['g']=gru_init(r,c,h); P['o']=dense_init(r,2*h,heads,.3); P['o']['b']=P['o']['b']+jnp.array([-4.5,-3.,-4.5,0,-4.])[:heads]; return P,S
def fwd(P,S,x,train=False,key=None):
    """x: B,T,264,12 -> B,T,88,5: note start, sounding, note end, how hard, the lead"""
    N={}; y=jax.lax.conv_general_dilated(x,P['a']['w'],(1,3),((1,1),(3,3)),dimension_numbers=('NHWC','HWIO','NHWC')); 
    if train: m=y.mean((0,1,2)); v=y.var((0,1,2)); N['a']={'m':.95*S['a']['m']+.05*m,'v':.95*S['a']['v']+.05*v}
    else: m,v=S['a']['m'],S['a']['v']; N['a']=S['a']
    y=jax.nn.relu((y-m)/jnp.sqrt(v+1e-3)*P['a']['g']+P['a']['b'])
    z,N['b']=cbn(P['b'],S['b'],y,train); y=y+z; z=0
    for n,d in (('c12',12),('c7',7),('c19',19)): q,N[n]=cbn(P[n],S[n],y,train,dil=(1,d)); z=z+q
    y=y+z
    if train: k=jax.random.split(key,2); y=drop(k[0],y,.1)
    z,N['d']=cbn(P['d'],S['d'],y,train); y=y+z; z,N['e']=cbn(P['e'],S['e'],y,train); y=y+z
    B,T,F,C=y.shape; q=y.transpose(1,0,2,3).reshape(T,B*F,C); h=jnp.concatenate([gru(P['f'],q),gru(P['g'],q,True)],-1)
    if train: h=drop(k[1],h,.15)
    return dense(P['o'],h).reshape(T,B,F,-1).transpose(1,0,2,3),N
