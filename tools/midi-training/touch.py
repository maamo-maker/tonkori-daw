# how hard a key was struck, from the recording itself (AudioToMidi.h, touch): four weights, fitted on the training's own
# sampled instruments playing the training's own songs. Prints them. Run it from the folder prepare.sh made.
from render import *
from pfeat import spec
from scipy.signal import resample_poly
from pitchgen import SONGS, inst
PROGRAMS=[0,0,0,1,2,4,5,6,11,12,16,24,24,25,26,27,29,40,46,48,48,61,73,0,4,25,0,24]; T=30

def power(L): return np.maximum(0,10**(L/.6)-.03)**2
def measured(x,notes):
    """each note's true velocity; its pitch from middle C, and squared; how loud its key is, and everything, just after its start"""
    p=np.sort(np.abs(x[:len(x)//4410*4410]).reshape(-1,4410).max(1)); S=spec(resample_poly(x,1,2)*.6/p[int((len(p)-1)*.98)])
    A=np.pad(power(S[...,0]),((0,8),(0,120))); K=np.arange(88)*3+1
    key=10*np.log10(A[:,K]+A[:,K+36]+A[:,K+57]+1e-3); all_=10*np.log10(np.pad(power(S[...,1])[:,:264].sum(1),(0,8))+1e-3); o=[]
    for n in notes:
        f=int(round(n.start*50)); k=n.pitch-21; d=n.pitch-60
        if f<len(S)-6 and 0<=k<88: o.append([n.velocity,d,d*d,key[f+1:f+6,k].max(),all_[f:f+6].max()])
    return np.array(o,float)

if __name__=='__main__':
    r=np.random.default_rng(11); M=[]
    for j,program in enumerate(PROGRAMS*2):
        p=pop(SONGS[r.integers(len(SONGS))]); part=lambda name: window([n for i in p.instruments if i.name==name for n in i.notes],40,40+T)
        notes=part('PIANO'); play=[inst(program,notes)]
        if j%28>=23: tune=part('MELODY'); play.append(inst([65,73,40,56,52][j%28-23],tune)); notes=notes+tune
        if len(notes)<8: continue
        m=measured(fs_render(pm(*play),['fluid','tim','cs'][j%3],44100,seconds=T),notes); M.append(m-m.mean(0))      # each against the rest of its clip
    M=np.vstack(M); X,y=M[:,1:],M[:,0]; w=np.linalg.solve(X.T@X+np.diag([100,1e6,100,100]),X.T@y)
    print(len(M),'notes; pitch %.3f, pitch squared %.5f, the key %.3f, everything %.3f; follows the touch at %.2f'%(*w,np.corrcoef(X@w,y)[0,1]))
