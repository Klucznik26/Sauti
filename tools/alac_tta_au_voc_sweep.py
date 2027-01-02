"""Test tool (not a product): differential sweep of ALAC (MP4 and CAF), TTA, AU and VOC.  Random signals are encoded with FFmpeg and decoded with build/maktabasauti_cli.  ALAC and TTA are lossless: the PCM must equal
the source bit for bit.  AU and VOC must equal what FFmpeg decodes (1e-6).  The first failing channel order is reported as a permutation, so a swapped layout is not mistaken for a broken decoder.
usage (from the repository root): python3 -I tools/alac_tta_au_voc_sweep.py [seed]  - needs ffmpeg and numpy; uses a temporary directory."""
import subprocess,numpy as np,os,sys,tempfile
CLI=os.path.abspath('build/maktabasauti_cli')
work=tempfile.TemporaryDirectory();os.chdir(work.name)
rng=np.random.RandomState(int(sys.argv[1]) if len(sys.argv)>1 else 5)
LAY={1:'mono',2:'stereo',3:'3.0',4:'4.0',5:'5.0',6:'5.1',7:'6.1(back)',8:'7.1(wide-side)'}
ALAC_LAY={1:'mono',2:'stereo',3:'3.0',4:'4.0',5:'5.0',6:'5.1',7:'6.1(back)',8:'7.1(wide)'}
def sig(kind,n,ch,bits):
    full=2**(bits-1)-1;t=np.arange(n)
    if kind=='noise': x=rng.randint(-full-1,full+1,(n,ch))
    elif kind=='tone': x=np.stack([0.7*full*np.sin(2*np.pi*(300+170*c)*t/44100+c) for c in range(ch)],1)
    elif kind=='silence': x=np.zeros((n,ch))
    elif kind=='square': x=np.stack([np.where((t//(50+c))%2,full,-full-1) for c in range(ch)],1)
    elif kind=='lowbits': x=rng.randint(-8,8,(n,ch))*(1<<(bits//2))
    else: x=np.zeros((n,ch));x[::997]=full;x[5::1013]=-full-1
    return np.clip(x.astype(np.int64),-full-1,full)
KIND=['noise','tone','silence','square','lowbits','impulse']
jobs=[]
for ch in range(1,9):
    for bits in (16,24):
        for ext in ('m4a','caf'): jobs.append(('alac',ext,ch,bits))
    for bits in (8,16,24): jobs.append(('tta','tta',ch,bits))
for ch in (1,2,4,6):
    for c in ('pcm_s8','pcm_s16be','pcm_s24be','pcm_s32be','pcm_f32be','pcm_f64be','pcm_alaw','pcm_mulaw'): jobs.append((c,'au',ch,0))
for ch in (1,2):
    for c in ('pcm_u8','pcm_s16le','pcm_alaw','pcm_mulaw'): jobs.append((c,'voc',ch,0))
cnt={};bad=0
def fail(*a):
    global bad
    bad+=1;print(*a)
for i,(codec,ext,ch,bits) in enumerate(jobs):
    rate=int(rng.choice([8000,22050,44100,48000,96000]));n=int(rng.randint(2000,30000));kind=KIND[i%6]
    lossless=bits!=0
    b=bits or 16
    x=sig(kind,n,ch,b)
    if b==8: (x+128).astype('u1').tofile('in.raw');sf='u8'
    elif b==16: x.astype('<i2').tofile('in.raw');sf='s16le'
    else: (x*256).astype('<i4').tofile('in.raw');sf='s32le'
    lay=(ALAC_LAY if codec=='alac' else LAY)[ch];f='t.'+ext
    cmd=['ffmpeg','-v','error','-y','-f',sf,'-ar',str(rate),'-ac',str(ch),'-channel_layout',lay,'-i','in.raw','-c:a',codec]
    if codec in('alac','tta'): cmd+=['-sample_fmt',{('alac',16):'s16p',('alac',24):'s32p',('tta',8):'u8',('tta',16):'s16',('tta',24):'s32'}[(codec,bits)]]
    r=subprocess.run(cmd+[f],capture_output=True,text=True)
    k=codec if lossless else ext
    if r.returncode: print('skip (encoder):',codec,ext,ch,bits,r.stderr.strip()[-90:]);continue
    cnt[k]=cnt.get(k,0)+1
    if os.path.exists('o.f32'): os.remove('o.f32')
    u=subprocess.run([CLI,f,'o.f32'],capture_output=True,text=True)
    if u.returncode or not os.path.exists('o.f32'): fail('FAIL decode',codec,ext,kind,ch,rate,bits,(u.stdout+u.stderr).strip()[-90:]);continue
    y=np.fromfile('o.f32','<f4')
    if lossless: ref=(x/2.0**(b-1)).astype('<f4');tol=0.0
    else:
        subprocess.run(['ffmpeg','-v','error','-y','-i',f,'-f','f32le','ref.f32'],check=True);ref=np.fromfile('ref.f32','<f4').reshape(-1,ch);tol=1e-6
    if y.size!=ref.size: fail('LENGTH',codec,ext,kind,ch,rate,bits,y.size//ch,len(ref));continue
    y=y.reshape(-1,ch);d=float(np.max(np.abs(y-ref)))
    if d>tol:
        perm=[next((j for j in range(ch) if np.array_equal(y[:,c],ref[:,j])),-1) for c in range(ch)]
        fail('MISMATCH',codec,ext,kind,ch,rate,bits,d,'order',perm)
print('files',cnt,'bad',bad)
sys.exit(1 if bad or not cnt else 0)
