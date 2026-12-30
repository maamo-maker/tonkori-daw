import os; A2M=os.environ.get('A2M','.')
import sys; from render import *; import xml.etree.ElementTree as ET, multiprocessing as mp, glob
R=A2M+'/repos/'; SFIZZ=R+'sfizz/build/clients/sfizz_render'; SRT=44100
CLASSES=['kick','snare','stick','clap','chh','ohh','phh','tomL','tomM','tomH','crash','ride']
GMD={36:'kick',35:'kick',38:'snare',40:'snare',37:'stick',48:'tomH',50:'tomH',45:'tomM',47:'tomM',43:'tomL',58:'tomL',41:'tomL',46:'ohh',26:'ohh',42:'chh',22:'chh',44:'phh',49:'crash',55:'crash',57:'crash',52:'crash',51:'ride',59:'ride',53:'ride'}
GM={'kick':[36,36,35],'snare':[38,38,40],'stick':[37],'clap':[39],'chh':[42],'ohh':[46],'phh':[44],'tomL':[41,43],'tomM':[45,47],'tomH':[48,50],'crash':[49,57,55,52],'ride':[51,59,53]}
AVL={'kick':[36],'snare':[38,38,40],'stick':[37],'clap':[39],'chh':[42],'ohh':[46,48],'phh':[44],'tomL':[41,43],'tomH':[45,47],'crash':[49,57,55],'ride':[51,51,53,59]}
KITS=[('fs','fluid',p,GM) for p in (0,8,16,24,25,32,40)]+[('fs','tim',0,GM),('fs','cs',0,GM)]+[('fm',k,0,AVL) for k in ('pearl','bop','bophr','busk','zep')]*2
KITS+=[('sf',R+'karoryfer.swirly-drums/Programs/Full_kit.sfz',0,{'kick':[36],'snare':[38,38,40,39],'chh':[42],'ohh':[46],'phh':[44],'tomL':[41],'tomM':[45],'tomH':[47],'crash':[49],'ride':[51]}),
 ('sf',R+'karoryfer.big-rusty-drums/Programs/01-full.sfz',0,{'kick':[36,35],'snare':[38,38,39,40],'stick':[37],'chh':[42],'ohh':[46],'phh':[44],'tomL':[41,43],'tomM':[45],'tomH':[47],'crash':[49,49,52],'ride':[51,53,51]}),
 ('sf',R+'karoryfer.unruly-drums/Programs/01-kit-sticks.sfz',0,None),('sf',R+'karoryfer.unruly-drums/Programs/02-kit-brushes.sfz',0,None),
 ('sf',R+'virtuosity_drums/Programs/01-basic-kit.sfz',0,{'kick':[36,35],'snare':[38,39,40],'stick':[37],'chh':[42],'ohh':[46],'phh':[44],'tomL':[41,43],'tomH':[48,50],'crash':[49,57,55],'ride':[51,53,59]})]*3
KW=[('kick',['kick','bass drum','bd','bassdrum']),('stick',['stick','rim','side']),('snare',['snare','sd']),('clap',['clap']),('phh',['pedal','foot']),('ohh',['open','ohh','hh o']),('chh',['closed','close','hat','hh']),('tomL',['low tom','floor','tom 3','tom low','tom_l','tom l']),('tomM',['mid','tom 2']),('tomH',['tom']),('crash',['crash','splash','china']),('ride',['ride','bell'])]
def hydro(folder):
    f=glob.glob(folder+'/drumkit.xml')[0]; t=ET.parse(f).getroot()
    for e in t.iter(): e.tag=e.tag.split('}')[-1]
    m={}
    for ins in t.iter('instrument'):
        nm=(ins.findtext('name') or '').lower(); L=[(float(l.findtext('min') or 0),float(l.findtext('max') or 1),l.findtext('filename')) for l in ins.iter('layer')]
        if not L and ins.findtext('filename'): L=[(0,1,ins.findtext('filename'))]
        L=[(a,b,folder+'/'+c) for a,b,c in L if c and os.path.exists(folder+'/'+c)]
        if not L: continue
        for c,ks in KW:
            if any(k in nm for k in ks): m.setdefault(c,[]).append((float(ins.findtext('volume') or 1),L)); break
    return m
HY=[]
for d in sorted(glob.glob('/usr/share/hydrogen/data/drumkits/*')):
    try:
        m=hydro(d)
        if len(m)>=4 and 'kick' in m: HY.append((d,m))
    except Exception as e: pass
def synthkit(rng):
    """an analogue-style kit, new every time"""
    fs=SRT; t=np.arange(int(.9*fs))/fs; u=rng.uniform; K={}
    f0,f1,d=u(38,62),u(60,260),u(20,70); K['kick']=np.sin(2*np.pi*np.cumsum(f0+f1*np.exp(-t*d))/fs+u(0,1))*np.exp(-t*u(3.5,14))+u(0,.4)*rng.standard_normal(len(t))*np.exp(-t*u(300,1200))
    from scipy.signal import butter,sosfilt
    nz=lambda lo,hi:sosfilt(butter(2,[lo,min(hi,20000)],'band',fs=fs,output='sos'),rng.standard_normal(len(t)))
    a=u(150,240); K['snare']=(np.sin(2*np.pi*a*t)*np.exp(-t*u(15,40))+.6*np.sin(2*np.pi*a*u(1.5,1.9)*t)*np.exp(-t*30))*u(.3,1)+nz(u(800,2000),u(7000,14000))*np.exp(-t*u(9,28))*u(.5,1.6)
    c=nz(u(700,1200),u(2500,5000)); e=sum(np.where(t>=k,np.exp(-(t-k)*180),0) for k in (0,.011,.022))+np.where(t>=.03,np.exp(-(t-.03)*u(12,30)),0); K['clap']=c*e*1.5
    sq=sum(np.sign(np.sin(2*np.pi*f*u(.9,1.1)*t)) for f in (205,304,370,523,540,800)); mt=sosfilt(butter(4,u(6000,8500),'high',fs=fs,output='sos'),sq*.5+rng.standard_normal(len(t))*u(.3,2))
    K['chh']=mt*np.exp(-t*u(45,120))*.5; K['ohh']=mt*np.exp(-t*u(5,12))*.5; K['stick']=np.sin(2*np.pi*u(1200,1900)*t)*np.exp(-t*u(90,200))+.3*np.sin(2*np.pi*u(400,600)*t)*np.exp(-t*100)
    for n,b in (('tomL',u(65,95)),('tomM',u(95,140)),('tomH',u(140,210))): K[n]=np.sin(2*np.pi*np.cumsum(b+b*.8*np.exp(-t*u(12,40)))/fs)*np.exp(-t*u(5,12))
    w=nz(3000,18000); K['crash']=w*np.exp(-t*u(2.5,5)); K['ride']=.35*mt*np.exp(-t*u(3,6))+.2*np.sin(2*np.pi*u(3000,5000)*t)*np.exp(-t*6)
    for k in K: x=K[k].astype('f'); x[-2000:]*=np.linspace(1,0,2000); K[k]=x/np.abs(x).max()*{'chh':.35,'ohh':.4,'ride':.35,'crash':.6,'stick':.5}.get(k,.9)
    return K
G=[g for g in glob.glob(A2M+'/data/groove/*') if 'simplified' not in g.split('__')[-1]]
def groove(rng, T):
    """a drummer's playing, at a new tempo, with some of its parts changed; or hits thrown at random"""
    if rng.random()<.30:
        ev=[]; dens=rng.uniform(1.5,12); t=.1; W=rng.dirichlet(np.ones(len(CLASSES))*.8)
        W=.5*W+.5*np.array([.2,.2,.03,.03,.2,.06,.04,.05,.05,.05,.04,.05]); W/=W.sum()
        while t<T-.15:
            for c in rng.choice(len(CLASSES),size=rng.choice([1,1,1,2,2,3]),replace=False,p=W): ev.append((t+rng.normal(0,.002),CLASSES[c],int(np.clip(rng.normal(85,30),8,127))))
            t+=max(.045,rng.exponential(1/dens)) if rng.random()<.5 else rng.choice([1,1,2,2,3,4])*.5/dens+.03
        return ev
    p=pretty_midi.PrettyMIDI(G[rng.integers(len(G))]); n=[(x.start,GMD.get(x.pitch),x.velocity) for i in p.instruments for x in i.notes]; n=[x for x in n if x[1]]; n.sort()
    k=rng.uniform(.75,1.4); L=max(x[0] for x in n)*k; o=rng.uniform(0,max(0,L-T)); ev=[(a*k-o,c,v) for a,c,v in n if 0.05<=a*k-o<T-.1]
    if len(ev)<4: return groove(rng,T)
    sw={}; r=rng.random()
    if r<.15: sw={'chh':'ride'}
    elif r<.25: sw={'chh':'ohh'}
    elif r<.32: sw={'snare':'clap'}
    elif r<.4: sw={'snare':'stick'}
    elif r<.46: sw={'ride':'chh'}
    elif r<.54: sw={'chh':rng.choice(['tomL','phh'])}
    drop=set(rng.choice(CLASSES,size=rng.integers(0,3),replace=False)) if rng.random()<.3 else set()
    g=rng.uniform(.6,1.15); return [(a,sw.get(c,c),int(np.clip(v*g+rng.normal(0,4),6,127))) for a,c,v in ev if c not in drop]
def keyfor(m,c,rng,mem):
    if c not in mem: mem[c]=rng.choice(m[c])
    return int(mem[c] if rng.random()<.8 else rng.choice(m[c]))
def one(j, T=20.0, kits=None):
    rng=np.random.default_rng(1000+j); random.seed(j); ev=groove(rng,T); r=rng.random(); lab=[]
    try:
        if r<.12 and kits is None:
            K=synthkit(rng); out=np.zeros(int(T*SRT)+SRT,'f'); last={}
            for a,c,v in sorted(ev): 
                if c=='phh': continue
                x=K[c]*(v/127)**1.5; o=int(a*SRT); out[o:o+len(x)]+=x[:len(out)-o]; lab.append((a,c,v))
            x=out[:int(T*SRT)]; name='synth'
        elif r<.27 and kits is None:
            d,m=HY[rng.integers(len(HY))]; name=os.path.basename(d); out=np.zeros(int(T*SRT)+3*SRT,'f'); C={}
            for a,c,v in ev:
                if c not in m: continue
                if c not in C: C[c]=m[c][rng.integers(len(m[c]))]
                vol,L=C[c]; q=v/127; z=[l for l in L if l[0]<=q<=l[1]] or L; f=z[rng.integers(len(z))][2]
                if f not in C: y,sr=sf.read(f,dtype='float32'); y=y.mean(1) if y.ndim>1 else y; y=np.interp(np.arange(int(len(y)*SRT/sr))*sr/SRT,np.arange(len(y)),y).astype('f') if sr!=SRT else y; C[f]=y[:3*SRT]
                y=C[f]*vol*q**(1.0 if len(L)>1 else 1.5); o=int(a*SRT); y=y[:len(out)-o]; out[o:o+len(y)]+=y; lab.append((a,c,v))
            x=out[:int(T*SRT)]
        else:
            ks=kits or KITS; kind,p,prog,m=ks[rng.integers(len(ks))]; name=os.path.basename(p)+str(prog)
            if m is None: m={k:v for k,v in {'kick':[36],'snare':[38,38,40],'stick':[37],'chh':[42],'ohh':[46],'phh':[44],'tomL':[41,43],'tomM':[45],'tomH':[47],'crash':[49],'ride':[51,53]}.items()}
            N=[]; mem={}
            for a,c,v in ev:
                if c not in m: continue
                N.append(pretty_midi.Note(v,keyfor(m,c,rng,mem),a,a+.15)); lab.append((a,c,v))
            i=inst(prog,N,kind!='fm'); P=pm(i)
            if 'kit-' in p: lab=[(a+(.033 if c=='phh' else 0),c,v) for a,c,v in lab]
            if kind in ('fs','fm'): x=fs_render(P,p,SRT,reverb=rng.random()<.4,gain=.4,seconds=T)
            else:
                d=tempfile.mkdtemp(); 
                for q in N: pass
                P.write(d+'/a.mid'); subprocess.run([SFIZZ,'--sfz',p,'--midi',d+'/a.mid','--wav',d+'/a.wav','--samplerate',str(SRT),'--quality','2'],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,timeout=300)
                y,_=sf.read(d+'/a.wav',dtype='float32'); y=y.mean(1) if y.ndim>1 else y; n=int(T*SRT); x=np.pad(y,(0,max(0,n-len(y))))[:n]; subprocess.run(['rm','-rf',d])
        pk=np.abs(x).max()
        if not np.isfinite(pk) or pk<1e-4 or len(lab)<3: return None
        x=x/pk*.9; lab=np.array([(a,CLASSES.index(c),v) for a,c,v in lab],'f'); lab=lab[np.argsort(lab[:,0])]
        return name,(x*32767).astype('int16'),lab
    except Exception as e: return ('ERR '+str(e)[:100],None,None)
def work(j):
    r=one(j)
    if r is None or r[1] is None: return (j,r[0] if r else 'none')
    np.save(A2M+'/data/drums/%05d.npy'%j,r[1]); np.save(A2M+'/data/drums/%05d_l.npy'%j,r[2]); return (j,r[0])
if __name__=='__main__':
    os.makedirs(A2M+'/data/drums',exist_ok=True); a,b=int(sys.argv[1]),int(sys.argv[2]); import collections,time; t=time.time(); C=collections.Counter()
    print(len(G),'performances',len(HY),'hydrogen kits',[ (os.path.basename(d),len(m)) for d,m in HY])
    with mp.Pool(int(os.environ.get('NP',2))) as P:
        for j,n in P.imap_unordered(work,range(a,b)): C[n]+=1
    print(dict(C),round(time.time()-t),'s')
