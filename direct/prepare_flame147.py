"""Bake Larvis's CC BY-SA 4.0 log fire into an emission + velocity texture.
python -B direct/prepare_flame147.py path/to/Kaminfeuer.webm
Requires NumPy, OpenCV (DIS) and ffmpeg. No source frames or audio are played
by the application. See flame147-sources.txt for credit and adaptation terms.
"""
from pathlib import Path
import numpy as np
import cv2
import hashlib, subprocess, sys

HERE = Path(__file__).resolve().parent
N, W = 240, 256
SOURCE_SHA = '6877a624fb725ea225c06b9341280a340240bf036fab90443be58cedb8dfd87e'
BANDS = ( (.222, .39), (.496, .57), (.798, .398) )

def ramp(x):
    v=np.clip(x,0.,1.)
    return v*v*(3.-2.*v)

def prepare(path):
    if hashlib.sha256(path.read_bytes()).hexdigest()!=SOURCE_SHA:
        raise ValueError('Expected the original 1280x720 Kaminfeuer.webm')
    raw=subprocess.check_output(['ffmpeg','-loglevel','error','-threads','2','-i',str(path),
        '-vf','crop=474:416:382:14,scale=256:256:flags=lanczos,vflip',
        '-pix_fmt','rgb24','-an','-f','rawvideo','-'])
    frames=np.frombuffer(raw,np.uint8).reshape(-1,W,W,3)
    v,u=(np.mgrid[0:W,0:W].astype('f')+.5)/W
    # Hold the bottom behind the split. Remove the brown firebox reflection
    # using the lower temporal percentile, retaining moving fine amber edges.
    base=np.percentile(frames[::3,:,:,:2],6,axis=0).astype('f')
    mask=ramp(u/.071)*ramp((1.-u)/.062)*ramp(v/.029)*ramp((1.-v)/.144)
    mask*=ramp((u-.068+.066*ramp(v*4))/.047)
    def matte(a):
        rg=np.maximum(0.,a[...,:2].astype('f')-np.minimum(base*.98,50.))
        return np.clip((rg-3.)*np.array([1.13,1.08],np.float32),0,255)*(mask*ramp((rg[:,:,1]-1)/19))[...,None]
    loop=np.empty((N,W,W,2),np.uint8)
    for i in range(N):
        a=matte(frames[i])
        if i<22:
            b=matte(frames[i+N])
            # Each bank has a different clock, so these transitions never coincide.
            alpha=ramp((i+(.5-u)*5.)/16.-.17)
            a=b+(a-b)*alpha[...,None]
        loop[i]=np.rint(a).astype('B')
    flow=cv2.DISOpticalFlow.create(cv2.DISOPTICAL_FLOW_PRESET_MEDIUM)
    # The 25 fps container repeats one exposure each second. Synthesize
    # only those missing instants from the two surrounding real exposures.
    grid=np.stack((u*W-.5,v*W-.5),axis=-1).astype('f')
    for j in range(1,N-1):
        if not np.array_equal(loop[j],loop[j-1]):
            continue
        a,b=loop[j-1],loop[j+1]
        f=flow.calc(a[...,0].copy(),b[...,0].copy(),None)
        r=flow.calc(b[...,0].copy(),a[...,0].copy(),None)
        mid=.25*(f-r)
        l=cv2.remap(a,grid-mid,None,cv2.INTER_LINEAR)
        h=cv2.remap(b,grid+mid,None,cv2.INTER_LINEAR)
        loop[j]=cv2.addWeighted(l,.5,h,.5,0.)
    loop[:,[0,-1]]=0
    loop[:,:,[0,-1]]=0
    packed=np.zeros((N,W,W,4),np.uint8)
    packed[...,:2]=loop
    lights=np.zeros((N,3,4),'<f4')
    gray=np.uint8(.48*loop[...,0]+.52*loop[...,1])
    for i in range(N):
        src=gray[i]
        dst=gray[(i+1)%N]
        fwd=flow.calc(src,dst,None)
        rev=flow.calc(dst,src,None)
        velocity=cv2.GaussianBlur((fwd-rev)*.5,(5,5),1.2)
        support=np.maximum(src,dst)
        velocity*=ramp(cv2.GaussianBlur(support,(19,19),4.)/13.)[...,None]
        packed[i,:,:,2:]=np.clip(np.rint(velocity*5.)+128,0,255)
        for k,(center,span) in enumerate(BANDS):
            loc=(u-center)/span
            w=(src.astype('f')/255.)**1.65*ramp((.5-np.abs(loc))/.17)
            mass=w.sum()+.001
            lights[i,k]=[(w*loc).sum()/mass,(w*v).sum()/mass,mass,0]
    # Two frames of temporal averaging keep specular light from snapping.
    lights=.28*np.roll(lights,1,axis=0)+.44*lights+.28*np.roll(lights,-1,axis=0)
    lights[:,:,2]=np.sqrt(lights[:,:,2]/np.mean(lights[:,:,2],axis=0))
    data=lights.astype('<f4').tobytes()+packed.tobytes()
    (HERE/'flame147.bin').write_bytes(data)
    print(len(data),hashlib.sha256(data).hexdigest(), 'energy range',lights[:,:,2].min(),lights[:,:,2].max())

if __name__=='__main__':
    cv2.setNumThreads(2)
    prepare(Path(sys.argv[1]))
