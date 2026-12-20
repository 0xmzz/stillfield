"""Bake the stationary XZ part of the firepit. No changes to the stereo depth pass.
Run from the root with python -B direct/make_ember_transport.py. Requires numpy/scipy.
The file is 24 world-aligned 64 by 64 planes, one for each section of split wood.
"""
from pathlib import Path
import struct
import numpy as np
from scipy.ndimage import gaussian_filter
from make_wood144 import LOGS
from reciprocal import transport

ROOT = Path(__file__).resolve().parent
N, SPAN = 64, 2.56
z, x = (np.mgrid[:N, :N] + .5 - N/2) * (SPAN/N)
radius = np.hypot(x, z)

def rock_profile():
    data = (ROOT / 'pit144.bin').read_bytes()
    nv, ni = struct.unpack_from('<II', data)
    v = np.frombuffer(data, '<f4', nv*12, 8).reshape(nv,12)
    indices = np.frombuffer(data, '<u4', ni, 8+48*nv).reshape(-1,3)
    # Supersample each triangle footprint to keep the narrow gaps in the ring.
    size = 4*N
    height = np.zeros((size, size), np.float32)
    for tri in v[indices[v[indices[:,0],8] == 0],:3]:
        xy = tri[:,[0,2]] * (size/SPAN) + (size-1)/2
        a, b, c = xy
        b, c = b-a, c-a
        det = b[0]*c[1] - b[1]*c[0]
        if abs(det) < 1.e-6:
            continue
        left, top = np.clip(np.floor(xy.min(axis=0)).astype(int), 0, size)
        right, bottom = np.clip(np.ceil(xy.max(axis=0)).astype(int)+1, 0, size)
        dz, dx = np.mgrid[top:bottom,left:right] - a[::-1,None,None]
        u = (dx*c[1] - dz*c[0])/det
        w = (dz*b[0] - dx*b[1])/det
        y = tri[0,1] + u*(tri[1,1]-tri[0,1]) + w*(tri[2,1]-tri[0,1])
        tile = height[top:bottom,left:right]
        np.maximum(tile, np.where((u>=0)&(w>=0)&(u+w<=1), y, 0), out=tile)
    return height.reshape(N,4,N,4).mean(axis=(1,3))

def bake():
    height = rock_profile()
    rock = np.clip((height-.012)/.133, 0, 1)
    # This layer represents light travelling close to the ash. The higher
    # splits cast real 3D shadows separately and must not plug holes here.
    depth = .049 + .95*rock**1.25
    src = []
    for a,b,r in LOGS:
        dx, dz = b[0]-a[0], b[2]-a[2]
        u = np.clip(((x-a[0])*dx + (z-a[2])*dz)/(dx*dx+dz*dz),0,1)
        h = a[1]+u*(b[1]-a[1])
        d2 = (x-a[0]-u*dx)**2 + (z-a[2]-u*dz)**2
        depth += .25*np.clip(1.-(h-r)/.112,0,1)*np.exp(-d2/(r*r*.91))
        for along in (.11,.50,.89):
            # The low channel has broad sources where a split faces the fuel
            # bed, retaining three separately addressable sections per log.
            patch = np.exp(-.5*d2/(.035+.54*r)**2 - .5*((u-along)/.156)**2)
            patch *= (.33+.67*np.exp(-3.8*radius**2)) / (.79+2.7*h)
            src.append(patch)
    opacity = 1.-np.exp(-depth)
    emission = np.stack(src,axis=2).astype(np.float32)
    incident = transport(opacity, emission)
    # A second pass scatters some diffuse energy from the ring back toward
    # the bed. The cool upper faces are lit by the direct visibility field.
    reflect = (.055+.17*rock)*opacity
    incident += transport(opacity, incident*reflect[...,None])
    result = gaussian_filter(incident,(.51,.51,0),mode='constant')
    # Fold all fixed attenuation into the coefficients. Keep enough precision
    # in the penumbra to avoid bands as the blowing direction changes.
    result *= np.clip((1.26-radius)/.31,0,1)[...,None]
    result /= np.percentile(result.sum(axis=2)[radius<.44], 94)
    assert np.isfinite(result).all() and (result>=0).all()
    data = np.rint(np.clip(result*1536.,0,255)).astype(np.uint8)
    for lo,hi in [(0,.32),(.32,.54),(.54,.75),(.75,1.),(1.,1.25)]:
        near = (radius>=lo)&(radius<hi)
        print(f'r={lo:.2f}..{hi:.2f}  mean={data.sum(axis=2)[near].mean()/1536.:.4f}')
    print('saturated fractions', (data==255).mean(), 'peak',float(result.max()))
    assert data.shape == (64,64,24) and data.sum(axis=(0,1)).min()>0
    assert np.all(data[[0,-1]]==0) and np.all(data[:,[0,-1]]==0)
    return data.transpose(2,0,1).tobytes()

if __name__ == '__main__':
    (ROOT/'ember_transport.bin').write_bytes(bake())
