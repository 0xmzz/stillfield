"""Compile directions and relative strengths from the NASA 16K Galactic EXR.

Each cell in the stellar lookup contains the displacement to a nearby peak,
its strength and spectral tint. No random stars, photos or display pixels
are generated here. Inputs and attribution in sky152-sources.txt.
"""
from pathlib import Path
import argparse
import hashlib

import numpy as np
from scipy.ndimage import maximum_filter
from horizon144 import axis_angle
from make_sky152 import read_catalog

SIDE = 1024
WEIGHTS = np.array([.25,.60,.15],np.float32)


def project(x, y):
    """Inverse of make_sky152.coordinates, in lookup cell units."""
    lon = (x/16384.-.5)*(2.*np.pi)
    lat = (.5-y/8192.)*np.pi
    g = np.stack((np.sin(lon)*np.cos(lat), np.sin(lat), -np.cos(lon)*np.cos(lat)),axis=-1)
    el = .319
    axis = np.array([0.,np.sin(el),-np.cos(el)],np.float32)
    rot = axis_angle(axis,np.deg2rad(22.)) @ axis_angle(np.array([1.,0.,0.],np.float32), el)
    v = g @ rot.T
    uv = .5+.4875*v[:,(0,2)]/np.sqrt(np.maximum(.001,1.+v[:,1:2]))
    return uv*SIDE,v[:,1]


def extract(stars):
    # Tiled local maxima with overlapping rows. Discard dark unresolved
    # sources here. Their integrated light is already in the sky pyramid.
    hits = []
    h,w,_=stars.shape
    for start in range(0,h,192):
        end=min(start+192,h)
        first=max(0,start-3)
        slab=stars[first:end+3].astype(np.float32) @ WEIGHTS
        local=maximum_filter(slab,size=7,mode=('nearest','wrap'))
        y,x=np.nonzero((slab==local)&(slab>.042))
        valid=(first+y>=start)&(first+y<end)
        hits.append((x[valid],first+y[valid]))
    x,y=(np.concatenate(v) for v in zip(*hits))
    # A saturated point can occupy several adjacent EXR samples. Take
    # the centroid and colour from the point's integrated neighbourhood.
    dy,dx=np.mgrid[-4:5,-4:5].reshape(2,-1)
    tile=stars[(y[:,None]+dy).clip(0,h-1),(x[:,None]+dx)%w].astype(np.float32)
    flux=tile @ WEIGHTS
    floor=np.percentile(flux,20,axis=1).astype(np.float32)[:,None]
    light=np.maximum(0.,flux-floor)
    total=light.sum(axis=1).clip(.0001)
    x=x+.5+(light@dx.astype(np.float32))/total
    y=y+.5+(light@dy.astype(np.float32))/total
    uv,alt=project(x,y)
    colour=tile.sum(axis=1)
    tint=(colour[:,2]-colour[:,0])/(colour[:,0]+colour[:,2]+1.e-6)
    strength=np.log2(1.+total*6.)/7.2
    valid=(alt>.018)&(strength>.058)
    return uv[valid],strength[valid].clip(0,1),tint[valid].clip(-.6,.6)


def pack(points,strength,tint):
    # One winner per cell with a two-cell apron. Copies of the same
    # centre share a 1/64-cell grid, including across lookup boundaries.
    data=np.zeros((SIDE,SIDE,4),np.uint8)
    best=np.full((SIDE,SIDE),-100.,np.float32)
    pos=np.rint(points*64.).astype(np.int32)
    center=pos//64
    for oy in range(-2,3):
        for ox in range(-2,3):
            cell=center+[ox,oy]
            delta=pos-cell*64-32
            r2=(delta.astype(np.float32)**2).sum(axis=1)/(64.*64.)
            score=.32*strength-r2
            indices=np.flatnonzero((r2<1.98**2)&(cell.min(axis=1)>=0)&(cell.max(axis=1)<SIDE))
            # Stable, deterministic tie break for clipped peak plateaus.
            i=indices[np.argsort(score[indices],kind='stable')]
            x,y=cell[i].T
            win=score[i]>best[y,x]
            i=i[win]
            x,y=cell[i].T
            best[y,x]=score[i]
            data[y,x,:2]=delta[i]+128
            data[y,x,2]=np.rint(strength[i]*255)
            data[y,x,3]=np.rint(127.5+tint[i]*205.)
    return data


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('catalog',type=Path)
    parser.add_argument('--out',type=Path,default=Path(__file__).with_name('stars161.bin'))
    args=parser.parse_args()
    points,strength,tint=extract(read_catalog(args.catalog))
    print(len(points),'candidate peaks',np.percentile(strength,[5,25,50,80,95,99,99.9]))
    data=pack(points,strength,tint)
    args.out.write_bytes(data.tobytes())
    print(np.count_nonzero(data[:,:,2]),'cells',hashlib.sha256(data.tobytes()).hexdigest())


if __name__=='__main__':
    main()
