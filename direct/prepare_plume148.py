"""Make a motion-matched flame bank from Diego Sanchez's isolated wood fire.
python -B direct/prepare_plume148.py path/to/8710513-hd_1080_1920_30fps.mp4
The recording stays on the authoring machine. See plume148-sources.txt.
"""
from pathlib import Path
import cv2, sys, hashlib, subprocess
import numpy as np
from scipy.spatial.distance import cdist

HERE=Path(__file__).resolve().parent
N=800
S=192
SHA='3a0d54655e5da86d9d0cd9cf4f7b8263d31cd335aa21302f68f9841520ec7992'
def ramp(x):
    y=np.clip(x,0.,1.)
    return y*y*(3.-2.*y)

def match(texture,physical):
    # Rows of the table describe a transition from the end of one short
    # run to the beginning of another. Cross only at similar flame shapes.
    vel=texture-np.roll(texture,1,axis=0)
    cost=cdist(texture,texture,metric='sqeuclidean')+.22*cdist(vel,vel,metric='sqeuclidean')
    f=physical[:,:6].astype('f')
    scaled=(f-f.mean(0))/(.001+f.std(0))
    scaled*=np.array([.78,.44,.77,.44,.29,.26])
    cost+=cdist(scaled,scaled,'sqeuclidean')
    # Prefer matches of the incoming motion and both adjacent silhouettes.
    cost+=.23*np.roll(cost,(1,1),(0,1))+.29*np.roll(cost,(-1,-1),(0,1))
    candidates=np.abs(np.arange(N)[None,:]-np.arange(N)[:,None])
    cost[(candidates<82)|(candidates>N-70)]=np.inf
    cost[:,:12]=np.inf
    cost[:,N-165:]=np.inf
    rng=np.random.default_rng(815007)
    # Choose the route offline. The headset does two frame fetches on
    # transitions as on ordinary frames and never seeks a movie decoder.
    visits=np.zeros(N,np.float32)
    route=[]
    pos=43
    jumps=[]
    # Close with an ordinary continuous run around frame 43.
    for j in range(90):
        ends=np.arange(pos+67,min(N-3,pos+162))
        if not len(ends): raise ValueError('bad source range')
        scores=cost[ends]+.9*np.roll(visits,-45)[None,:]
        scores+=rng.uniform(0.,2.8,scores.shape)
        if j==89:
            # Search for a matched destination near the beginning, then
            # play all the way to frame 42 before the index wraps.
            scores[:,41:]=np.inf
            if not np.isfinite(scores).any():
                scores=cost[ends].copy()
                scores[:,42:]=np.inf
        row,col=np.unravel_index(scores.argmin(),scores.shape)
        if not np.isfinite(scores[row,col]):raise ValueError((j,pos))
        end=int(ends[row])
        route.extend(range(pos,end))
        jumps.append((end-1,col))
        visits[pos:end]+=1
        pos=col
    route.extend(range(pos,43))
    route=np.array(route,dtype='<u2')
    assert len(route)<16384 and route.max()<N
    print(len(route),'indices, cuts',len(jumps),'used frames',np.count_nonzero(visits),flush=True)
    return route

def bake(path):
    if hashlib.sha256(path.read_bytes()).hexdigest()!=SHA:raise ValueError('Expected the HD original')
    rgb=np.frombuffer(subprocess.check_output(['ffmpeg','-loglevel','error','-threads','2',
        '-filter_threads','1','-i',str(path),'-vf',
        'fps=10,crop=816:1012:126:50,scale=192:192:flags=lanczos,vflip',
        '-frames:v',str(N),'-pix_fmt','rgb24','-an','-f','rawvideo','-']),np.uint8).reshape(N,S,S,3)
    v,u=(np.mgrid[0:S,0:S].astype('f')+.5)/S
    ref=(np.percentile(rgb[::10],3,axis=0)).astype('f')
    # Feather around the crown of the physical wood. Preserve the separated
    # lobes that the camera caught above it and discard isolated sensor noise.
    foot=.045+.056*ramp((.44-u)/.16)+.028*ramp((u-.59)/.084)
    matte=ramp((v-foot)/.066)*ramp((1.-v)/.075)*ramp(u/.064)*ramp((1.-u)/.07)
    plane=np.zeros((N,S,S,4),np.uint8)
    desc=np.zeros((N,8),'<f4')
    thumbs=np.empty((N,12*12),'f')
    for i,raw in enumerate(rgb):
        source=np.maximum(0.,raw.astype('f')-ref*.85)
        y=.57*source[:,:,0]+.43*source[:,:,1]
        cc,labels,st,_=cv2.connectedComponentsWithStats(np.uint8(y>23),8)
        keep=np.float32(st[:,4]>4)
        keep[0]=0
        mask=cv2.GaussianBlur(keep[labels],(5,5),.79)
        scaled=source[...,:2]*[1.04,1.025]
        plane[i,:,:,:2]=np.uint8(np.clip(scaled*(matte*mask)[...,None],0,255)+.5)
        strength=plane[i,:,:,0]/255.
        energy=strength**1.8
        m=energy.sum()+1.e-5
        base=energy*ramp((.25-v)/.14)
        # Centroid, total radiant energy, root, detached shape and tip count.
        separate=(st[1:,4]>30)&(st[1:,1]>.19*S)
        tips=np.count_nonzero(np.diff((strength[int(.39*S)]>.3).astype('b'))>0)
        desc[i,:6]=[(energy*(u-.5)).sum()/m,(energy*v).sum()/m,m,
                     (base*u).sum()/(base.sum()+.001),separate.sum(),tips]
        thumbs[i]=cv2.resize(np.float32(strength),(12,12),interpolation=cv2.INTER_AREA).reshape(-1)
    plane[:,[0,-1],:,:2]=0
    plane[:,:,[0,-1],:2]=0
    path_ids=match(thumbs,desc)
    print('estimating motion',flush=True)
    flow=cv2.DISOpticalFlow.create(cv2.DISOPTICAL_FLOW_PRESET_MEDIUM)
    gray=np.uint8(.57*plane[...,0]+.43*plane[...,1])
    for i in range(N):
        a,b=gray[i],gray[(i+1)%N]
        f=flow.calc(a,b,None)
        r=flow.calc(b,a,None)
        velocity=cv2.GaussianBlur((f-r)*.5,(3,3),1.1)
        support=ramp(cv2.GaussianBlur(np.maximum(a,b),(13,13),3.)/26.)
        plane[i,:,:,2:]=np.uint8(np.clip(np.rint(velocity*support[...,None]*5)+128,0,255))
    desc[:,:3]=(.24*np.roll(desc,1,axis=0)+.52*desc+.24*np.roll(desc,-1,axis=0))[:,:3]
    desc[:,2]=np.sqrt(desc[:,2]/desc[:,2].mean())
    # Fixed, little-endian resource, with a padded route table for alignment.
    ids=np.zeros(16384,dtype='<u2')
    ids[0]=len(path_ids)
    ids[1:1+len(path_ids)]=path_ids
    out=HERE/'plume148.bin'
    with out.open('wb') as w:
        ids.tofile(w);desc.tofile(w);plane.tofile(w)
    with out.open('rb') as r:print(out.stat().st_size,hashlib.file_digest(r,'sha256').hexdigest())
if __name__=='__main__':
    cv2.setNumThreads(2)
    bake(Path(sys.argv[1]))
