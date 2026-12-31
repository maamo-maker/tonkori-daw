# The trained weights as the app reads them (src/midi/nets/Nets.cpp): pack.py in.npz out.tkn
import sys, struct, numpy as np
def pack(z, out):
    T={}; names=sorted({k.split('/')[1] for k in z if k.startswith('P/')})
    for n in names:
        p={k.split('/')[2]:np.asarray(z[k],'f8') for k in z if k.startswith('P/%s/'%n)}
        if 'g' in p:        # a convolution: its normalisation is multiplied in
            s=p['g']/np.sqrt(z['S/%s/v'%n]+1e-3); T[n]=p['w']*s; T[n+'/b']=p['b']-z['S/%s/m'%n]*s
        else:
            for k,v in p.items(): T[n+'/'+k]=v
    with open(out,'wb') as f:
        f.write(b'TKN1'+struct.pack('<I',len(T)))
        for k,v in sorted(T.items()):
            f.write(struct.pack('<I',len(k))+k.encode()+struct.pack('<I',v.ndim)+struct.pack('<%dI'%v.ndim,*v.shape)+v.astype('<f2').tobytes())
    return sum(v.size for v in T.values())
if __name__=='__main__': print(pack(np.load(sys.argv[1]),sys.argv[2]),'values')
