import os; A2M=os.environ.get('A2M','.')
import sys; from render import *; import multiprocessing as mp, glob, collections, time
from scipy.signal import resample_poly
SFIZZ=A2M+'/repos/sfizz/build/clients/sfizz_render'; R=A2M+'/repos/'
TESTS=set([3+7*j for j in range(12)]+[100+11*j for j in range(6)]+[200+13*j for j in range(10)])
SONGS=[i for i in range(1,910) if i not in TESTS]
CHORD=[0,0,0,1,2,3,4,4,5,5,6,7,8,11,11,12,15,16,17,18,19,20,24,24,25,25,26,26,27,27,28,29,30,45,46,48,48,49,50,51,52,53,54,61,62,63,88,89,90,91,92,93,94,95]
LEAD=[0,4,11,21,22,24,25,26,27,29,30,40,40,41,42,43,52,52,53,54,56,56,57,58,60,64,65,65,66,66,67,68,69,70,71,71,72,73,73,74,75,79,80,81,81,82,84,85,87,104,110]
BASS=[32,33,33,34,35,36,38,39,43]
GR=[g for g in glob.glob(A2M+'/data/groove/*') if 'simplified' not in g.split('__')[-1]]
SFZ=[(R+'karoryfer.emilyguitar/emily_clean.sfz',(40,84)),(R+'karoryfer.emilyguitar/emily_basic.sfz',(40,84))]+[(p,(30,96)) for p in glob.glob(R+'jlearman.jRhodes3c/**/*.sfz',recursive=True)][:2]
QUAL=[[0,4,7],[0,3,7],[0,4,7,10],[0,3,7,10],[0,4,7,11],[0,3,6,10],[0,3,6,9],[0,4,8],[0,5,7],[0,2,7],[0,4,7,9],[0,4,7,10,14],[0,3,7,10,14],[0,4,7,11,14],[0,4,10,15],[0,4,10,13],[0,7],[0,12],[0,5,10,15],[0,3,7,11],[0,4,10,14,21]]
def cc_vib(ins,notes,rng):
    """a player's vibrato, slides and falls, as pitch bend"""
    d=rng.uniform(.08,.7); r=rng.uniform(4.3,7); sl=rng.random()<.4
    for n in notes:
        L=n.end-n.start; t=np.arange(n.start,n.end,.012); a=np.zeros(len(t))
        if L>.28 and rng.random()<.8: a+=d*np.clip((t-n.start-.12)/.25,0,1)*np.sin(2*np.pi*r*(t-n.start))
        if sl and rng.random()<.3: a+=-rng.uniform(.5,1.5)*np.exp(-(t-n.start)/.03)
        for x,b in zip(t,a): ins.pitch_bends.append(pretty_midi.PitchBend(int(np.clip(b/2*8192,-8192,8191)),float(x)))
        ins.pitch_bends.append(pretty_midi.PitchBend(0,float(n.end)))
def randchords(rng,T,lo=36,hi=88):
    N=[]; t=.1; root=rng.integers(0,12); step=rng.choice([.25,.33,.5,.5,.75,1,1.5,2,3]); mode=rng.choice(['block','block','arp','strum','mixed'])
    while t<T-.3:
        q=QUAL[rng.integers(len(QUAL))]; root=(root+rng.choice([0,5,7,2,3,4,9,10,1]))%12; b=int(rng.integers(lo,min(lo+24,hi-12))); b=b//12*12+root; p=sorted(set(int(b+i+12*rng.integers(0,2)*(rng.random()<.5)) for i in q)|({b-12} if rng.random()<.3 else set())); p=[x for x in p if 26<=x<=100]
        d=step*rng.choice([1,1,1,2]); m=mode if mode!='mixed' else rng.choice(['block','arp','strum']); v=int(rng.integers(40,115)); hold=rng.choice([.3,.6,.9,1.0,1.0])
        for i,x in enumerate(p):
            s=t+(i*min(.25,d/len(p)) if m=='arp' else i*rng.uniform(.008,.03) if m=='strum' else abs(rng.normal(0,.004))); e=t+d*hold
            if e-s>.05 and s<T-.1: N.append(pretty_midi.Note(int(np.clip(v+rng.normal(0,8),15,125)),x,float(s),float(min(e,T))))
        t+=d
    return N
def randline(rng,T,lo,hi):
    N=[]; t=.1; p=int(rng.integers(lo+4,hi-4)); g=rng.choice([.11,.14,.18,.25,.35,.5])
    while t<T-.2:
        d=g*rng.choice([1,1,1,2,2,3,4]); p=int(np.clip(p+rng.choice([-7,-5,-4,-3,-2,-2,-1,-1,0,0,1,1,2,2,3,4,5,7,12]),lo,hi)); e=t+d*rng.choice([.5,.85,.98,.98])
        if rng.random()>.12: N.append(pretty_midi.Note(int(rng.integers(45,120)),p,float(t),float(e)))
        t+=d
    return N
def dedupe(N,T): return window(N,0,T)
def shift(N,k,lo=24,hi=105): return [pretty_midi.Note(n.velocity,n.pitch+k,n.start,n.end) for n in N if lo<=n.pitch+k<=hi]
def one(j,T=20.0):
    rng=np.random.default_rng(50000+j); random.seed(j); r=rng.random(); parts=[]     # (notes, program, lead?)
    sfont=rng.choice(['fluid','fluid','fluid','fluid','tim','cs']); kind=None; has_lead=False
    if r<.62:
        p=pop(SONGS[rng.integers(len(SONGS))]); e=p.get_end_time(); t0=rng.uniform(5,max(6,e-T-5)); g=lambda nm:window([n for i in p.instruments if i.name==nm for n in i.notes],t0,t0+T); mel,bri,pn=g('MELODY'),g('BRIDGE'),g('PIANO'); k=int(rng.integers(-6,6)); q=rng.random()
        if q<.33: parts=[(shift(pn,k),rng.choice(CHORD),0)]; kind='chords'
        elif q<.5: parts=[(shift(mel or bri,k+int(rng.choice([-24,-12,-12,0,0]))),rng.choice(LEAD),1)]; kind='line'; has_lead=True
        else:
            kind='band'; has_lead=bool(mel); parts=[(shift(pn,k),rng.choice(CHORD),0)]
            if mel: parts.append((shift(mel,k+int(rng.choice([-12,0,0]))),rng.choice(LEAD),1))
            if bri and rng.random()<.6: parts.append((shift(bri,k),rng.choice(CHORD+LEAD),0))
            low={}
            for n in pn:
                b=round(n.start*rng.choice([2,4]))
                if b not in low or n.pitch<low[b].pitch: low[b]=n
            if rng.random()<.8: parts.append((window(shift([pretty_midi.Note(int(rng.integers(75,115)),n.pitch%12+28+(12 if n.pitch%12<4 and rng.random()<.5 else 0),n.start,max(n.end,n.start+.15)) for n in low.values()],k),0,T),rng.choice(BASS),0))
    elif r<.86:
        lo=int(rng.choice([33,40,48,55])); parts=[(randchords(rng,T,lo,lo+44),rng.choice(CHORD),0)]; kind='chords'
        if rng.random()<.35: parts.append((randline(rng,T,60,90),rng.choice(LEAD),1)); has_lead=True
        if rng.random()<.3: parts.append((randline(rng,T,28,50),rng.choice(BASS),0))
    else: lo=int(rng.choice([28,40,50,55,60])); parts=[(randline(rng,T,lo,lo+30),rng.choice(LEAD if lo>38 else BASS),1)]; kind='line'; has_lead=True
    out=np.zeros(int(T*44100),'f'); lab=[]; used=0
    for N,prog,ld in parts:
        N=dedupe(N,T)
        if len(N)<2: continue
        if ld: 
            N.sort(key=lambda n:n.start)
            for a,b in zip(N,N[1:]): a.end=min(a.end,b.start-.002)
            N=[n for n in N if n.end-n.start>.03]
        vs=rng.uniform(.6,1.15)
        for n in N: n.velocity=int(np.clip(n.velocity*vs,10,127))
        try:
            if not ld and rng.random()<.09:
                p,(lo,hi)=SFZ[rng.integers(len(SFZ))]; N=[n for n in N if lo<=n.pitch<=hi]; d=tempfile.mkdtemp(); pm(inst(0,N)).write(d+'/a.mid'); subprocess.run([SFIZZ,'--sfz',p,'--midi',d+'/a.mid','--wav',d+'/a.wav','--samplerate','44100'],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,timeout=200); x,_=sf.read(d+'/a.wav',dtype='float32'); x=x.mean(1); x=np.pad(x,(0,max(0,len(out)-len(x))))[:len(out)]; subprocess.run(['rm','-rf',d])
            else:
                i=inst(int(prog),N)
                if ld and prog not in range(0,24) and rng.random()<.75: cc_vib(i,N,rng)
                x=fs_render(pm(i),sfont if rng.random()<.8 else 'fluid',44100,reverb=rng.random()<.4,seconds=T)
        except Exception as e: continue
        pk=np.sqrt((x**2).mean())
        if pk<1e-5: continue
        lv=(rng.uniform(.7,1.4) if ld else rng.uniform(.5,1.1))
        out+=x/pk*.1*lv; lab+=[(n.start,n.end,n.pitch,n.velocity,ld,has_lead) for n in N]; used+=1
    if not used or len(lab)<4: return None
    if kind=='band' and rng.random()<.6 or rng.random()<.12:
        p=pretty_midi.PrettyMIDI(GR[rng.integers(len(GR))]); N=[pretty_midi.Note(n.velocity,n.pitch,n.start,n.start+.1) for i in p.instruments for n in i.notes if n.start<T]
        x=fs_render(pm(inst(int(rng.choice([0,8,16,24,25,32,40])),N,True)),rng.choice(['fluid','tim','cs']),44100,seconds=T); pk=np.sqrt((x**2).mean()); out+=x/(pk+1e-6)*.1*rng.uniform(.3,1.3)
    x=resample_poly(out,1,2).astype('f'); x=x/np.abs(x).max()*.9; lab=np.array(lab,'f'); return kind,(x*32767).astype('int16'),lab[np.argsort(lab[:,0])]
def work(j):
    f=A2M+'/data/pitch/%05d'%j
    if os.path.exists(f+'_l.npy'): return 'had'
    try: r=one(j)
    except Exception as e: return 'ERR '+repr(e)[:90]
    if r is None: return 'none'
    np.save(f+'.npy',r[1]); np.save(f+'_l.npy',r[2]); return r[0]
if __name__=='__main__':
    os.makedirs(A2M+'/data/pitch',exist_ok=True); t=time.time(); C=collections.Counter()
    with mp.Pool(int(sys.argv[3])) as P:
        for n in P.imap_unordered(work,range(int(sys.argv[1]),int(sys.argv[2]))): C[n]+=1
    print(dict(C),round(time.time()-t),'s',flush=True)
