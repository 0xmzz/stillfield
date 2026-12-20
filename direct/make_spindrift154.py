"""Tileable sea foam for the breaking front. No remote texture dependencies."""
from pathlib import Path
import numpy as np
from scipy.ndimage import gaussian_filter
from scipy.spatial import cKDTree

def bake(size=512):
    rand=np.random.default_rng(128154)
    def field(scale):
        a=gaussian_filter(rand.normal(size=(size,size)),scale,mode='wrap')
        return (a-a.mean())/a.std()
    xy=np.stack(np.meshgrid(np.arange(size),np.arange(size)),axis=-1).astype(float)
    # Large rafts split into smaller bubbles. Offset the query domain at
    # several scales so successive cell boundaries are not straight lines.
    def film(count):
        sites=rand.random((count,2))*size
        d=cKDTree(sites,boxsize=size).query(xy.reshape(-1,2)%size,k=2)[0]
        return np.exp(-((d[:,1]-d[:,0])/(1.45+17/np.sqrt(count)))**2).reshape(size,size)
    xy+=np.stack([field(16)*7+field(3)*1.5+field(.7)*.4 for _ in range(2)],axis=-1)
    mat=field(17)*.55+field(6)*.32+field(2)*.27+field(.45)*.15
    cells=film(510)*.9+film(2700)*.62+film(15000)*.36
    foam=.27+.18*mat+.40*cells+.10*field(.55)
    crust=field(39)*.42+field(9)*.39+field(2)*.28+field(.8)*.16
    h=field(4)+.47*field(1.7)+.21*field(.72)
    slopes=[np.roll(h,1,i)-np.roll(h,-1,i) for i in (1,0)]
    channels=[.5+.105*s/s.std() for s in slopes]+[foam,.5+.28*crust]
    return np.rint(255*np.clip(np.stack(channels,-1),0,1)).astype('u1')

if __name__=='__main__':
    data=bake()
    data.tofile(Path(__file__).with_name('spindrift154.bin'))
    print(data.shape,data.mean((0,1)),data.std((0,1)))
