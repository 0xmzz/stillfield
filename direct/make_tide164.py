"""Bake Ember Tide's light curtains and three ranges of basalt, in metres.
R/G are integrated emissions at two altitudes. B is eroded stone relief,
A the upper envelope seen in the rippled, filtered reflection. The visible
headlands use indexed geometry, never the reflection map.
"""
import hashlib
from pathlib import Path
import struct
import numpy as np
from scipy.ndimage import gaussian_filter, gaussian_filter1d, map_coordinates

W = 1024
def unit(a):
    return (a-a.mean())/max(1.e-6,a.std())

def ribbons(rng):
    # Project oversampled, folded sheets of field lines. Where several
    # folds overlap, add their emission. A single arc can double back.
    x = np.arange(W*20)/(W*20)*np.pi - np.pi/2
    field = np.zeros((2,W,W))
    for j,(base,phase,gain) in enumerate(((.30,.3,1.),(.455,2.1,.55),(.565,3.8,.26))):
        def noise(s):return unit(gaussian_filter1d(rng.standard_normal(len(x)),s,mode='wrap'))
        a=x+.088*np.sin(x*10+phase)+.032*np.sin(x*24+.4+phase)+.0075*np.sin(x*52+phase)
        a+=.005*noise(54)
        y=base+.089*np.sin(x*4+phase)+.052*np.cos(x*10+1.4*phase)+.012*noise(216)
        y+=.033*np.sin(x*24+phase)+.002*noise(42)
        flux=np.exp(.42*noise(100)+.38*noise(21)+.41*noise(4))
        flux*=gain*(.66+.29*np.cos(x*6+phase))*.048
        ix=(np.rint((.5+a/np.pi)*W).astype(int))%W
        iy=np.clip(np.rint(y*W).astype(int),5,W-6)
        for k,rise,span in ((0,0,.098),(1,.07,.155)):
            line=np.zeros((W,W))
            np.add.at(line,(np.minimum(iy+int(rise*W),W-1),ix),flux)
            line=gaussian_filter(line,(6 if not k else 31,.68+k*.44),mode=('constant','wrap'))
            for r in range(1,W):line[r]+=np.exp(-1/(span*W))*line[r-1]
            field[k]+=line
    for k in range(2):
        a=field[k]
        a[:]=.76*a+.19*gaussian_filter(a,(14,6),mode='wrap')+.12*gaussian_filter(a,(38,25),mode='wrap')
        a[:]=1-np.exp(-a*(1.14 if k==0 else .88))
        a[:]*=np.clip((1-np.arange(W)[:,None]/W)*7,0,1)
    return field

def stone(rng):
    # Ridged multifractals with a small shear along the joints.
    y,x=(np.indices((W,W))+.5)/W
    def noise(h,w,xx,yy):
        return unit(map_coordinates(rng.normal(size=(h,w)),[yy*h,xx*w],order=1,mode='grid-wrap'))
    u=x+.017*np.sin(6.283185307*y)+.005*noise(8,19,x,y)
    z=0.
    for i in range(6):
        z=z+(.68**i)*np.abs(noise(6<<i,28<<i,u,y))
    z+=.36*noise(120,16,u,y+.015*z)+.27*noise(512,512,u,y)
    return np.clip(.46+.175*unit(z),0.,1.)

def cliffs(rng):
    # Horizontal bearings and height/range. Leave the pass open under
    # the storm. Ranges turn away from the head on both sides.
    ridges=[
        (510,[(-1.04,0),(-.83,.21),(-.68,.34),(-.57,.29),(-.52,.39),(-.45,.32),(-.41,.335),(-.28,.165),(-.23,.223),(-.196,.19),(-.125,.062),(-.07,.045),(-.022,-.025),(.24,-.02),(.31,.102),(.42,.159),(.49,.23),(.59,.211),(.73,.317),(.82,.19),(1.04,-.01)]),
        (254,[(-1.04,-.01),(-.77,.28),(-.61,.189),(-.52,.20),(-.46,.247),(-.388,.226),(-.371,.17),(-.333,.166),(-.303,.193),(-.289,.155),(-.26,.051),(-.19,.015),(-.164,-.02),(.195,-.02),(.23,.04),(.29,.065),(.325,.056),(.375,.164),(.406,.176),(.44,.135),(.6,.238),(.707,.214),(.86,.274),(1.04,-.01)]),
        (114,[(-1.04,-.02),(-.83,.11),(-.72,.138),(-.67,.188),(-.61,.203),(-.53,.168),(-.487,.09),(-.424,.082),(-.405,.096),(-.377,.075),(-.33,.012),(-.308,-.03),(.51,-.03),(.57,.105),(.61,.127),(.64,.172),(.69,.172),(.72,.195),(.79,.147),(.87,.175),(1.04,-.01)])]
    points=[];tri=[];envelope=np.zeros(W)
    for k,(distance,knots) in enumerate(ridges):
        n=801-80*k
        a=np.linspace(-1.04,1.04,n)
        def noise(s):return unit(gaussian_filter1d(rng.standard_normal(n),s,mode='reflect'))
        relief=noise(12)*.013+noise(4)*.008+noise(1)*.004+noise(.23)*.0019
        top=np.interp(a,*zip(*knots))
        top+=relief*np.clip(top*18,0,1)
        top*=np.clip((1.04-np.abs(a))*7,0,1)
        h=np.maximum(-.012,top)
        base=noise(17)*.028+noise(3)*.008+noise(.7)*.003
        base+=.026*np.sin(a*7+k*1.1)
        envelope=np.maximum(envelope,np.interp(((np.arange(W)+.5)/W-.5)*np.pi,a,h,left=0,right=0))
        off=sum(len(p) for p in points)
        for row,v in enumerate([0,.075,.16,.29,.45,.62,.795,.925,.972,1.]):
            bend=.005*(noise(3)+.35*noise(.51))
            r=distance*(1+base-.085*(1-v)**3+.045*v+bend)
            bearing=a+.0056*(v-1)*np.sin(16*a+k)
            height=v*h-.024*(1-v)+v*(1-v)*.026*noise(5)
            shade=np.gradient(r/distance)/np.gradient(a)
            direct=np.clip(.26-.59*shade*np.sign(a),0,1)
            key=direct*(.20+.80*v)+.26*np.maximum(0,(v-.92)/.08)
            points.append(np.stack([r*np.sin(bearing),r*height,-r*np.cos(bearing),bearing,height,key,np.full(n,k*.5),np.full(n,v)],axis=1))
            if row:
                b=np.arange(n-1)+off+(row-1)*n
                tri.append(np.stack([b,b+n,b+1,b+1,b+n,b+n+1],axis=1))
    p=np.concatenate(points).astype('<f4');idx=np.concatenate(tri).astype('<u2')
    assert len(p)<65535 and idx.max()==len(p)-1
    return np.clip(envelope*2,0,1),struct.pack('<II',len(p),idx.size)+p.tobytes()+idx.tobytes()

def bake():
    rng=np.random.default_rng(2164007)
    a=np.empty((W,W,4))
    a[:,:,0],a[:,:,1]=ribbons(rng)
    a[:,:,2]=stone(rng)
    a[:,:,3],mesh=cliffs(rng)
    return np.rint(a*255).astype('u1').tobytes()+mesh

if __name__=='__main__':
    data=bake()
    Path(__file__).with_name('tide164.bin').write_bytes(data)
    print(len(data),hashlib.sha256(data).hexdigest())
