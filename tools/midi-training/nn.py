import jax, jax.numpy as jnp, numpy as np
def ini(rng,*s,fan): return jnp.asarray(rng.standard_normal(s)*np.sqrt(2/fan),'f')
def conv(x,w,s=(1,1),dil=(1,1),pad='SAME'): return jax.lax.conv_general_dilated(x,w,s,pad,rhs_dilation=dil,dimension_numbers=('NHWC','HWIO','NHWC'))
def cbn_init(rng,k,i,o): return {'w':ini(rng,*k,i,o,fan=k[0]*k[1]*i),'g':jnp.ones(o),'b':jnp.zeros(o)},{'m':jnp.zeros(o),'v':jnp.ones(o)}
def cbn(p,s,x,train,stride=(1,1),dil=(1,1),act=True):
    y=conv(x,p['w'],stride,dil)
    if train:
        m=y.mean((0,1,2)); v=y.var((0,1,2)); s={'m':.95*s['m']+.05*m,'v':.95*s['v']+.05*v}
    else: m,v=s['m'],s['v']
    y=(y-m)/jnp.sqrt(v+1e-3)*p['g']+p['b']; return (jax.nn.relu(y) if act else y),s
def dense_init(rng,i,o,g=1.): return {'w':ini(rng,i,o,fan=i)*g*.7,'b':jnp.zeros(o)}
def dense(p,x): return x@p['w']+p['b']
def gru_init(rng,i,h):
    q=lambda n:np.linalg.qr(rng.standard_normal((n,n)))[0]
    return {'w':jnp.asarray(rng.standard_normal((i,3*h))/np.sqrt(i),'f'),'u':jnp.asarray(np.concatenate([q(h) for _ in range(3)],1),'f'),'b':jnp.zeros(3*h)}
def gru(p,x,rev=False):
    """x: T,B,I ; r,z,c in that order; the candidate uses r after the matrix product (one product a step)"""
    h=p['u'].shape[0]; X=x@p['w']+p['b']
    def step(s,a):
        u=s@p['u']; r=jax.nn.sigmoid(a[...,:h]+u[...,:h]); z=jax.nn.sigmoid(a[...,h:2*h]+u[...,h:2*h]); c=jnp.tanh(a[...,2*h:]+r*u[...,2*h:]); s=z*s+(1-z)*c; return s,s
    return jax.lax.scan(step,jnp.zeros((x.shape[1],h)),X,reverse=rev)[1]
def drop(key,x,p): return x*jax.random.bernoulli(key,1-p,x.shape)/(1-p)
