import os; A2M=os.environ.get('A2M','.')
import numpy as np, pretty_midi, subprocess, os, soundfile as sf, glob, re, tempfile, copy, random
SF={'fluid':'/usr/share/sounds/sf2/FluidR3_GM.sf2','muse':'/usr/share/sounds/sf2/MuseScore_General_Full.sf2','tim':'/usr/share/sounds/sf2/TimGM6mb.sf2','cs':'/usr/share/sounds/sf2/sf_GMbank.sf2',
    'pearl':'/usr/share/sounds/sf2/Black_Pearl_4_LV2.sf2','bop':'/usr/share/sounds/sf2/Blonde_Bop_LV2.sf2','bophr':'/usr/share/sounds/sf2/Blonde_Bop_HR_LV2.sf2','busk':'/usr/share/sounds/sf2/Buskmans_Holiday_LV2.sf2','zep':'/usr/share/sounds/sf2/Red_Zeppelin_4_LV2.sf2'}
def fs_render(pm, sfont, rate=44100, reverb=True, gain=0.5, seconds=None):
    d=tempfile.mkdtemp(); m=d+'/a.mid'; w=d+'/a.wav'; pm.write(m)
    subprocess.run(['fluidsynth','-ni','-q','-g',str(gain),'-r',str(rate),'-R',str(int(reverb)),'-C','0','-O','float','-T','wav','-F',w,SF.get(sfont,sfont),m],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    x,_=sf.read(w,dtype='float32'); os.remove(m); os.remove(w); os.rmdir(d)
    x=x.mean(1) if x.ndim>1 else x
    if seconds is not None:
        n=int(seconds*rate); x=np.pad(x,(0,max(0,n-len(x))))[:n]
    return x
class Sfz:
    """a small player of sampled pianos: one region per key and velocity, decay as recorded, a short release"""
    def __init__(s, path, rate=44100):
        s.rate=rate; s.reg=[]; s.cache={}; root=os.path.dirname(path); txt=open(path,errors='ignore').read(); txt=re.sub(r'//.*','',txt)
        g={}
        for tag,body in re.findall(r'<(\w+)>([^<]*)',txt):
            kv=dict(re.findall(r'(\w+)=(.*?)(?=\s+\w+=|\s*$)',body.strip().replace('\r',''),re.S))
            if tag=='group': g=kv
            elif tag=='region':
                a={**g,**kv}
                if 'sample' not in a or a.get('trigger','attack')!='attack': continue
                k=a.get('key'); lo=int(a.get('lokey',k or 0)); hi=int(a.get('hikey',k or 127)); c=int(a.get('pitch_keycenter',k or 60))
                s.reg.append((lo,hi,int(a.get('lovel',0)),int(a.get('hivel',127)),c,os.path.join(root,a['sample'].strip().replace('\\','/')),float(a.get('volume',0)),float(a.get('tune',0))))
    def sample(s,p):
        if p not in s.cache:
            x,r=sf.read(p,dtype='float32'); x=x.mean(1) if x.ndim>1 else x; s.cache[p]=(x[:int(12*r)],r)
        return s.cache[p]
    def render(s, notes, seconds, rel=0.18):
        out=np.zeros(int(seconds*s.rate)+s.rate,dtype='float32')
        for n in notes:
            c=[r for r in s.reg if r[0]<=n.pitch<=r[1] and r[2]<=n.velocity<=r[3]]
            if not c: continue
            r=random.choice(c); x,xr=s.sample(r[5]); ratio=2**((n.pitch-r[4]+r[7]/100)/12)*xr/s.rate
            L=int(min((n.end-n.start+rel)*s.rate,(len(x)-2)/ratio)); 
            if L<=0: continue
            pos=np.arange(L)*ratio; i=pos.astype(int); f=(pos-i).astype('f'); y=x[i]*(1-f)+x[i+1]*f
            R=min(L,int(rel*s.rate)); 
            if n.end-n.start+rel<=L/s.rate+0.01: y[-R:]*=np.exp(-np.linspace(0,5,R)).astype('f')
            y=y*10**(r[6]/20)*(0.25+0.75*(n.velocity/127)**1.2)
            o=int(n.start*s.rate); y=y[:max(0,len(out)-o)]; out[o:o+len(y)]+=y
        return out[:int(seconds*s.rate)]
def salamander(rate=44100, root=A2M+'/repos/SalamanderGrandPiano/Samples/'):
    """the sampled grand by its file names: A0v1.flac to C8v16.flac, every third key, 16 velocities"""
    s=Sfz.__new__(Sfz); s.rate=rate; s.reg=[]; s.cache={}
    N={'C':0,'D#':3,'F#':6,'A':9}
    for f in sorted(os.listdir(root)):
        m=re.match(r'([A-G]#?)(\d)v(\d+)\.flac$',f)
        if not m: continue
        k=N[m[1]]+12*(int(m[2])+1); v=int(m[3])
        s.reg.append((k-1,k+1,(v-1)*8,v*8-1 if v<16 else 127,k,root+f,0.0,0.0))
    return s
def rev(x, rate, t60=0.5, wet=0.12, rng=np.random):
    from scipy.signal import fftconvolve
    n=int(t60*rate); ir=(rng.standard_normal(n)*np.exp(-6.9*np.arange(n)/n)).astype('f'); ir/=np.sqrt((ir**2).sum()); 
    return x+wet*fftconvolve(x,ir)[:len(x)].astype('f')
def pop(i):
    return pretty_midi.PrettyMIDI(A2M+'/repos/POP909-Dataset/POP909/%03d/%03d.mid'%(i,i))
def window(notes, t0, t1):
    out=[]; last={}
    for n in sorted(notes,key=lambda n:(n.start,-n.end)):
        if n.start<t0 or n.start>=t1-0.1: continue
        a=n.start-t0; b=min(n.end,t1)-t0
        if b-a<0.03: continue
        k=n.pitch
        if k in last and a<last[k].end:
            if a-last[k].start<0.04: continue
            last[k].end=a-0.005
        m=pretty_midi.Note(n.velocity,n.pitch,a,b); last[k]=m; out.append(m)
    return [n for n in out if n.end-n.start>0.02]
def inst(program, notes, drum=False):
    i=pretty_midi.Instrument(program,is_drum=drum); i.notes=notes; return i
def pm(*insts):
    p=pretty_midi.PrettyMIDI(resolution=960,initial_tempo=120); p.instruments=list(insts); return p
def save_ref(path, notes):
    np.savetxt(path,[[n.start,n.end,n.pitch,n.velocity] for n in sorted(notes,key=lambda n:n.start)],fmt='%.4f %.4f %d %d')
def norm(x, peak=0.5): m=np.abs(x).max(); return x*(peak/m) if m>0 else x
