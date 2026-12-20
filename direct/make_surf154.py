"""Compile trpete's gravel wash and SamsterBirdies' stereo surf. See surf154-sources.txt."""
from pathlib import Path
import numpy as np
from scipy import signal,ndimage
import hashlib,sys,subprocess
here=Path(__file__).parent
rate=24000
length=64*rate
def read(root,name,digest):
    p=root/(name+'.mp3')
    assert hashlib.sha256(p.read_bytes()).hexdigest()==digest
    data=subprocess.check_output(['ffmpeg','-v','error','-i',p,'-ac','2','-ar',str(rate),'-f','s16le','-'])
    return np.frombuffer(data,'<i2').reshape(-1,2).astype(float)/32768

def mix(root):
    sea=read(root,'578524','fd505dbd43cb1c3508f884279bf5d3e060bb14f2bc3d9b4cce334eb7a75b5d7f')
    beach=read(root,'712274','a9914f29ccb95a2e2355d688f8a36a591bdc7ca36c5fa7e012c9584edc03e62a')
    # The join lies between swells. Cross the two open ends at equal power.
    start=round(80.40*rate)
    out=sea[start:start+length].copy()
    overlap=round(1.05*rate)
    t=np.linspace(0,np.pi/2,overlap)[:,None]
    out[-overlap:]=np.cos(t)*out[-overlap:]+np.sin(t)*sea[start-overlap:start]
    # Add a little close gravel and hiss beneath each incoming roller.
    # Preserve the stereo image and the natural lengths of the two recordings.
    for a,b,pan in [(2.19,40.14,-.18),(11.09,44.36,.25),(15.73,52.56,.32),
                    (20.79,61.20,-.26),(26.53,66.92,-.16),(33.85,72.86,.24),
                    (38.31,79.10,.18),(45.24,83.44,-.19),(53.72,89.66,.11),(60.72,93.78,-.19)]:
        n=np.arange(-rate,round(2.4*rate))
        blend=np.sin(np.linspace(0,np.pi,n.size))**2
        out[round(a*rate)+n]+=.37*beach[round(b*rate)+n]*blend[:,None]*[1-pan,1+pan]
    # Avoid a sub-bass thump at a wrap by warming the filter with the last second.
    sos=signal.butter(2,69,'highpass',fs=rate,output='sos')
    x=signal.sosfilt(sos,np.concatenate([out[-rate:],out]),axis=0)[rate:]
    y=.68*np.tanh(x*(.070/x.std()/.68))
    pcm=np.rint(y*32767).astype('<i2')
    raw=pcm.tobytes()
    (here/'surf154.pcm').write_bytes(raw)
    print('stereo 64 s, peak',abs(y).max(),'rms',y.std(),'end step',np.max(abs(y[-1]-y[0])),hashlib.sha256(raw).hexdigest())
    # Energy in 20 ms frames, smoothed over ten frames. Inspect the
    # surf envelope before choosing impact times in shore_break.h.
    sm=ndimage.gaussian_filter1d(10*np.log10(1.e-10+(y*y).reshape(3200,-1).mean(axis=1)),5,mode='wrap')
    peaks=signal.find_peaks(sm,prominence=4,distance=165)[0]
    for k in peaks:
        attack=np.where(sm[:k]<sm[k]-6)[0]
        print('attack/peak/dBFS',round(attack[-1]/50,2) if len(attack) else 0,k/50,round(sm[k],2))
if __name__=='__main__':mix(Path(sys.argv[1]))
