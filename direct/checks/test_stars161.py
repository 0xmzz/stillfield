"""Directional registration, lookup packing and geometry coverage on Quest."""
import hashlib
from pathlib import Path
import sys
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
import make_sky152 as sky
import make_stars161 as stars


def test_catalogue_alignment():
    n=stars.SIDE
    for row in (25,145,342,511,720,998):
        u,v,h=sky.coordinates(n,row,row+1)
        x=np.nonzero(h[0]>.02)[0][::17]
        points,alt=stars.project(u[0,x]*16384,v[0,x]*8192)
        assert np.allclose(points[:,0],x+.5,rtol=0,atol=.006)
        assert np.allclose(points[:,1],row+.5,rtol=0,atol=.006)
        assert np.allclose(h[0,x],alt,atol=2.e-5)


def test_subcell_centres_are_continuous():
    # A bright point spanning a cell boundary decodes to the same precise
    # location on all four sides. The peak itself may lie between pixels.
    pos=np.array([[280.997,612.011],[611.87,300.70]])
    packed=stars.pack(pos,np.array([.7,.3]),np.array([.41,-.5]))
    for x,y in [(280,611),(281,611),(280,612),(281,612)]:
        entry=packed[y,x].astype(float)
        decoded=np.array([x+.5,y+.5])+(entry[:2]-128)/64.
        assert np.max(np.abs(decoded-pos[0]))<=.5/64.
        assert entry[2]>0 and entry[3]>128
    assert packed[300,611,3]<128 and not packed[0,0].any()


def test_star_asset():
    buf=(ROOT/'stars161.bin').read_bytes()
    assert len(buf)==stars.SIDE**2*4
    assert hashlib.sha256(buf).hexdigest() in (ROOT/'assets.sha256').read_text(encoding="utf-8")
    a=np.frombuffer(buf,np.uint8).reshape(stars.SIDE,stars.SIDE,4)
    y,x=np.nonzero(a[:,:,2])
    dx,dy=a[y,x,:2].T.astype(int)-128
    u,v=x*64+32+dx,y*64+32+dy
    assert np.unique(u+v*65536).size==32625
    assert np.max(np.hypot(u/64.-512,v/64.-512))<.4875*1024
    assert not a[0].any() and not a[-1].any()


def test_projected_envelopes_cover_the_geometry():
    # Radius is measured at the inscribed circle of each 16-sided prism.
    for name in ('pit144','wood149'):
        raw=(ROOT/(name+'.bin')).read_bytes()
        count=int.from_bytes(raw[:4],'little')
        p=np.frombuffer(raw,'<f4',count*12,8).reshape(-1,12)
        x,y,z=p[:,:3].T
        r=np.hypot(x,z)
        keep=np.zeros(len(r),dtype=bool)
        for radius,lo,hi in [(1.266,-.060,.078),(.955,-.04,.269),(.78,-.05,.52)]:
            keep |= (r<=radius*np.cos(np.pi/16))&(y>=lo)&(y<=hi)
        assert np.all(keep),name
