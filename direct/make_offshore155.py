"""Preintegrate a distant thunderhead and lower scud for the Quest sky.
Two 1024 x 512 strips, rising from the horizon. Channels are optical
coverage, moonlight, internal scatter and wind-sheared precipitation.
All densities are procedural. The shader advects each layer separately.
"""
from pathlib import Path
import numpy as np
from scipy.ndimage import zoom, gaussian_filter, shift
import hashlib

H, W, Z = 512, 1024, 38
rng = np.random.default_rng(55124)
X = np.linspace(-1, 1, W, dtype='f')[None, :]
Y = np.linspace(-.035, .415, H, dtype='f')[:, None]

def clamp(x):
    return np.clip(x, 0, 1)

def noise(grid, size):
    a = rng.standard_normal(grid, dtype='f')
    return zoom(a, np.array(size)/grid, order=1, prefilter=False)

def bank(front):
    # Summit, spreading anvil, outflow and the rough underside of the shelf.
    if not front:
        lobes = [(-.22,.177,.29,.117,.00),(-.052,.242,.203,.116,-.017),(-.143,.317,.114,.064,.03),
                 (.086,.203,.232,.109,.023),(.087,.268,.137,.071,.036),(.27,.29,.256,.056,-.035),
                 (.07,.321,.236,.043,.045),(.414,.268,.167,.033,0.),
                 (.25,.163,.285,.106,-.01),(-.39,.139,.264,.063,0.),
                 (-.58,.117,.218,.048,.03),(.51,.137,.216,.047,-.01),
                 (.66,.111,.149,.032,.02),(.01,.125,.55,.069,-.01),(-.072,.125,.262,.074,-.068)]
    else:
        lobes = [(-.36,.1,.325,.045,.02),(-.18,.13,.21,.063,-.034),
                 (.09,.106,.23,.041,.04),(.24,.112,.18,.064,.02),
                 (.39,.09,.275,.032,-.01),(.568,.105,.156,.036,.01),
                 (-.69,.097,.171,.033,-.027),(-.016,.098,.421,.041,.0)]
    shape = (Z,H,W)
    # A reusable 3D turbulence field deforms both outer contours and density.
    f = np.zeros(shape,dtype='f')
    for k,a in [(6,.31),(12,.203),(24,.135),(48,.085),(96,.055),(192,.041),(384,.025)]:
        f += noise((min(Z,max(3,k//3)),k,4*k),shape)*a
    data = np.zeros_like(f)
    heights = np.linspace(-.22,.22,Z,dtype='f')
    for i,z in enumerate(heights):
        density = np.full((H,W),-3,dtype='f')
        for x,y,rx,ry,cz in lobes:
            a = 1 - ((X-x-.31*(Y-y)) / rx)**2 - ((Y-y)/ry)**2 - ((z-cz)/min(.162,rx*.70))**2
            density = np.maximum(density,a)
        # Condensation stops at a jagged cloud base.
        data[i] = clamp((density+f[i]*1.49)*1.54)*clamp((Y-.044+f[i]*.024)*37)
    del f
    # March from back to front for transmittance toward the moon. A second
    # integration sees the front faces and emission through intervening cloud.
    shadow = np.zeros((H,W),dtype='f')
    for i in range(Z-1,-1,-1):
        a = data[i]
        shadow=shift(shadow,(-7,4),order=1,mode='constant',prefilter=False)*.979
        shadow+=a*.25
        if i==Z-1:
            light=np.empty_like(data)
        light[i]=np.exp(-shadow)
    trans=np.ones_like(shadow)
    silver=np.zeros_like(shadow)
    glow=np.zeros_like(shadow)
    for i,z in enumerate(heights):
        a=1-np.exp(-data[i]*(.28 if front else .23))
        silver+=trans*a*(.04+light[i]*.96)
        center=np.exp(-((X+.005-.32*Y)/.191)**2-((Y-.166)/.104)**2-((z+.027)/.13)**2)
        glow+=trans*a*center*(.29+light[i]*.85)
        trans*=1-a
    cover=1-trans
    # Self-shadow with a narrow, textured rim on top of the anvil.
    silver=clamp(silver*1.35+.48*clamp(cover-gaussian_filter(cover,6)))
    glow=clamp(2.6*glow+.23*gaussian_filter(glow,16))
    streaks=noise((3,73),(H,W))*.181+noise((4,202),(H,W))*.117+noise((3,531),(H,W))*.056
    for j in range(H):
        streaks[j]=np.roll(streaks[j],int(-.24*j-.00095*j*j))
    x=X+.88*Y-.062
    if front:
        rain=.38*np.exp(-((x+.207)/.108)**2)+.55*np.exp(-((x-.27)/.095)**2)
    else:
        rain=.89*np.exp(-((x+.016)/.209)**2)+.32*np.exp(-((x-.408)/.143)**2)
    rain=clamp(rain*clamp((.158-Y)*16)*(.98+streaks))
    out=np.stack([cover,silver,glow,rain],axis=-1)
    out*=clamp((.97-abs(X))/.125)[...,None]*clamp((.406-Y)/.033)[...,None]
    return np.uint8(np.rint(255*clamp(out)))

if __name__=='__main__':
    raw=bank(False).tobytes()+bank(True).tobytes()
    dest=Path(__file__).with_name('offshore155.bin')
    dest.write_bytes(raw)
    print(len(raw), hashlib.sha256(raw).hexdigest())
