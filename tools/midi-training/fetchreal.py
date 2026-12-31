import os; A2M=os.environ.get('A2M','.')
import sys, os, io, json, numpy as np, soundfile as sf, requests, pretty_midi, time, glob
from math import gcd; from scipy.signal import resample_poly
from huggingface_hub import HfFileSystem; import pyarrow.parquet as pq
D=A2M+'/data/real/'; os.makedirs(D,exist_ok=True); TT=A2M+'/test/real/'; os.makedirs(TT,exist_ok=True)
fs=HfFileSystem(); S=requests.Session(); H='https://huggingface.co/datasets/'
def get(u,rng=None):
    for k in range(5):
        try:
            r=S.get(u,headers={'Range':'bytes=0-%d'%rng} if rng else {},timeout=120)
            if r.status_code in (200,206): return r.content
        except Exception as e: pass
        time.sleep(2*k+1)
    raise IOError(u)
def rs(x,a,b):
    if x.ndim>1: x=x.mean(1)
    g=gcd(a,b); return resample_poly(x,b//g,a//g).astype('f') if a!=b else x.astype('f')
def put(nm,x,lab,rate,test):
    x=x/max(1e-6,np.abs(x).max())*.9; lab=np.array(lab,'f').reshape(-1,np.array(lab).shape[-1] if len(lab) else 4)
    if test: sf.write(TT+nm+'.wav',x,rate,subtype='PCM_16'); np.savetxt(TT+nm+'.ref',lab[np.argsort(lab[:,0])],fmt='%.4f')
    else: np.save(D+nm+'.npy',(x*32767).astype('int16')); np.save(D+nm+'_l.npy',lab)
def flac_prefix(b):
    y=[]; f=sf.SoundFile(io.BytesIO(b))
    try:
        while True:
            z=f.read(65536,dtype='float32')
            if len(z)==0: break
            y.append(z)
    except Exception: pass
    return np.concatenate(y),f.samplerate
w=sys.argv[1]
if w=='guitar':
    k=0
    for i in range(18):
        try: f=fs.open('datasets/jhartquist/guitarset/data/train/%04d.parquet'%i,block_size=2**22)
        except FileNotFoundError: break
        pf=pq.ParquetFile(f)
        for g in range(pf.num_row_groups):
            t=pf.read_row_group(g,columns=['track_id','player','audio_mono_mic','notes']).to_pylist()
            for r in t:
                x,sr=sf.read(io.BytesIO(r['audio_mono_mic']['bytes']),dtype='float32'); pk=[c for c in r['notes'][0] if 'midi' in c][0]
                L=[(n['onset_s'],n['offset_s'],n[pk],80) for n in r['notes']]; test=int(r['player'])==5
                if test and hash(r['track_id'])%1==0 and k%5: k+=1; continue      # a fifth of the held-out player
                k+=test; put('gtr_'+r['track_id'],rs(x,sr,44100 if test else 22050),L,44100 if test else 22050,test)
        f.close(); print(i,len(glob.glob(D+'gtr*_l.npy')),len(glob.glob(TT+'gtr*.wav')),flush=True)
if w=='musicnet':
    base='DreamyWanderer/MusicNet'
    for sp in ('train',):
        d=[x for x in requests.get('https://huggingface.co/api/datasets/%s/tree/main/data/%s?limit=1000'%(base,sp),timeout=60).json() if x['path'].endswith('.wav')]
        rng=np.random.default_rng(1); 
        if sp=='train': d=[d[i] for i in rng.permutation(len(d))[:int(os.environ.get('MN',110))]]
        for x in d:
            T=60 if sp=='test' else 150; b=get(H+base+'/resolve/main/'+x['path'],int(44+T*44100*4+4000))
            try: a,sr=sf.read(io.BytesIO(b),dtype='float32')
            except Exception:
                a,sr=flac_prefix(b)
            a=a[:T*sr]; c=get(H+base+'/resolve/main/'+x['path'][:-4]+'.csv').decode().splitlines(); hd=c[0].split(','); I=[hd.index(q) for q in ('start_time','end_time','note','instrument')]
            L=[[float(q) for q in (l.split(',')[i] for i in I)] for l in c[1:]]; L=[(p/44100,q/44100,n,80,m) for p,q,n,m in L if p/44100<len(a)/sr-.05]
            put('mn_'+os.path.basename(x['path'])[:-4],rs(a,sr,44100 if sp=='test' else 22050),L,44100 if sp=='test' else 22050,sp=='test')
        print(sp,len(d),flush=True)
if w=='slakh':
    base='DreamyWanderer/Slakh2100-FLAC-Redux-Reduced'
    for sp,n in (('train',int(os.environ.get('SL',230))),):
        d=requests.get('https://huggingface.co/api/datasets/%s/tree/main/data/%s?limit=1000'%(base,sp),timeout=60).json(); rng=np.random.default_rng(2); d=[d[i] for i in rng.permutation(len(d))[:n]]
        for x in d:
            try:
                T=60; a,sr=flac_prefix(get(H+base+'/resolve/main/'+x['path']+'/mix.flac',int(5.2e6))); a=a[:T*sr]
                p=pretty_midi.PrettyMIDI(io.BytesIO(get(H+base+'/resolve/main/'+x['path']+'/all_src.mid'))); dur=len(a)/sr
                L=[(q.start,min(q.end,dur),q.pitch,q.velocity,-1 if i.is_drum else i.program) for i in p.instruments for q in i.notes if q.start<dur-.05]
                if len(L)<20: continue
                put('sl_'+os.path.basename(x['path']),rs(a,sr,44100),L,44100,sp=='test')
            except Exception as e: print('skip',x['path'],str(e)[:80])
        print(sp,len(d),flush=True)
if w=='egmd':
    import random; random.seed(3); n={'train':0,'test':0,'validation':0}
    for part in range(0,11,2):
        F=[q for q in fs.ls('datasets/turian/E-GMD/data',detail=False) if 'part-%02d-of'%part in q][:2]
        for q in F:
            f=fs.open(q,block_size=2**20); pf=pq.ParquetFile(f); G=list(range(pf.num_row_groups)); random.shuffle(G); c=0
            for g in G:
                if c>=int(sys.argv[2]): break
                m=pf.read_row_group(g,columns=['split','duration','kit_name','drummer','midi','example_id']).to_pylist()[0]
                if m['duration']<8 or (m['split']!='train' and n['test']>=24): continue
                r=pf.read_row_group(g,columns=['audio']).to_pylist()[0]; x,sr=sf.read(io.BytesIO(r['audio']['bytes']),dtype='float32'); T=40; x=x[:T*sr]
                p=pretty_midi.PrettyMIDI(io.BytesIO(m['midi'])); L=[(z.start,z.end,z.pitch,z.velocity) for i in p.instruments for z in i.notes if z.start<len(x)/sr-.05]
                test=m['split']!='train'
                if len(L)<5: continue
                n['test' if test else 'train']+=1; c+=1; put('eg_%s_%03d'%(m['kit_name'].replace(' ','').replace('/','')[:14],n['test' if test else 'train']),rs(x,sr,44100),L,44100,test)
            print(q[-26:],n,flush=True)
if w=='vocals':
    # VocalSet's singers (CC BY 4.0, Wilkins et al. 2018), their notes read by pYIN: a voice alone is easy to follow
    import librosa; f=fs.open('datasets/DynamicSuperb/VocalTechniqueClassification_VocalSet/data/test-00000-of-00001.parquet'); n=0
    for k,r in enumerate(pq.read_table(f).to_pylist()):
        if r['label'] in ('spoken','inhaled','vocal fry','trill','trillo','lip trill'): continue
        x,sr=sf.read(io.BytesIO(r['audio']['bytes']),dtype='float32'); x=rs(x,sr,22050)
        if len(x)<22050*2: continue
        p,v,c=librosa.pyin(x,fmin=70,fmax=1300,sr=22050,frame_length=2048,hop_length=221); m=librosa.hz_to_midi(p); L=[]; i=0; T=len(m)
        med=np.array([np.nanmedian(m[max(0,j-9):j+10]) if v[j] else np.nan for j in range(T)])
        while i<T:
            if np.isnan(med[i]): i+=1; continue
            j=i; q=round(float(med[i])); bad=0
            while j<T and not np.isnan(med[j]) and bad<6: bad=bad+1 if abs(med[j]-q)>.65 else 0; j+=1
            e=j-bad
            if (e-i)*.01>.09: L.append((i*221/22050,e*221/22050,round(float(np.nanmedian(med[i:e]))),80))
            i=max(e,i+1)
        if len(L)>=2: put('vo_%03d'%k,x,L,22050,False); n+=1
    print('voices',n)
if w=='urmp':
    base='Eredis02/URMP/resolve/main/'; f=json.loads(get('https://huggingface.co/api/datasets/Eredis02/URMP')); F=[x['rfilename'] for x in f['siblings']]
    sep=[x for x in F if '/AuSep_' in x]; rng=np.random.default_rng(4); seen={}
    for x in [sep[i] for i in rng.permutation(len(sep))]:
        ins=os.path.basename(x).split('_')[2]
        if seen.get(ins,0)>=2: continue
        seen[ins]=seen.get(ins,0)+1; a,sr=sf.read(io.BytesIO(get(H+base+x)),dtype='float32'); a=a[:60*sr]
        L=[[float(q) for q in l.split()] for l in get(H+base+x.replace('AuSep','Notes').replace('.wav','.txt')).decode().splitlines() if l.strip()]
        put('ur_%s%d'%(ins,seen[ins]),rs(a,sr,44100),[(p,p+d,69+12*np.log2(h/440),80) for p,h,d in L if p<len(a)/sr-.05],44100,True)
    for d in ['19_Pavane_cl_vn_vc','28_Fugue_fl_ob_cl_bn','32_Fugue_vn_vn_va_vc','42_Arioso_tpt_tpt_hn_tbn_tba','36_Rondeau_vn_vn_va_vc','44_K515_vn_vn_va_va_vc']:
        g=[x for x in F if x.startswith(d+'/')]; a,sr=sf.read(io.BytesIO(get(H+base+[x for x in g if 'AuMix' in x][0])),dtype='float32'); a=a[:60*sr]; L=[]
        for x in g:
            if '/Notes_' in x: L+=[[float(q) for q in l.split()] for l in get(H+base+x).decode().splitlines() if l.strip()]
        put('um_'+d[:11],rs(a,sr,44100),[(p,p+q,69+12*np.log2(h/440),80) for p,h,q in L if p<len(a)/sr-.05],44100,True)
    print(seen)
if w=='maestro':
    base='DreamyWanderer/MAESTRO-v3.0-FLAC'; f=json.loads(get('https://huggingface.co/api/datasets/'+base)); F=[x['rfilename'] for x in f['siblings']]; A=[x for x in F if x.endswith('.flac') and ('test' in x or True)]; print(len(A),A[:2],[x for x in F if not x.endswith(('.flac','.midi','.mid'))][:6])
    te=[x for x in A if '/test/' in x] or A; rng=np.random.default_rng(5)
    for x in [te[i] for i in rng.permutation(len(te))[:8]]:
        a,sr=flac_prefix(get(H+base+'/resolve/main/'+x,int(8e6))); a=a[:60*sr]; m=[y for y in F if y.rsplit('.',1)[0]==x.rsplit('.',1)[0] and y.endswith(('.midi','.mid'))]
        p=pretty_midi.PrettyMIDI(io.BytesIO(get(H+base+'/resolve/main/'+m[0]))); put('ma_'+os.path.basename(x)[:24].replace(' ','_')+str(abs(hash(x))%97),rs(a,sr,44100),[(n.start,n.end,n.pitch,n.velocity) for n in p.instruments[0].notes if n.start<len(a)/sr-.05],44100,True)
    print(len(glob.glob(TT+'ma_*.wav')))
