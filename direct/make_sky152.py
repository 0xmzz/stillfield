"""Compile NASA catalogue radiance into an equal-area Quest sky lookup.

Build dependencies: numpy, scipy, OpenEXR, Pillow, astc-encoder-py. See
sky152-sources.txt for the two inputs and their respective credits.
"""
import argparse
from pathlib import Path
import hashlib
import numpy as np
from scipy.ndimage import gaussian_filter, map_coordinates, grey_opening
from PIL import Image
from horizon144 import axis_angle

SIDE = 8192
LEVELS = 6
NASA_SHA = "20363595f309da9626111937d6d75555530937914527abbd6d81132764434aa7"
HERE = Path(__file__).resolve().parent


def read_catalog(path):
    import OpenEXR
    with path.open('rb') as src:
        if hashlib.file_digest(src, 'sha256').hexdigest() != NASA_SHA:
            raise ValueError('Expected the NASA SVS Galactic 16K EXR')
    with OpenEXR.File(str(path)) as exr:
        stars = exr.channels()['RGB'].pixels
        assert stars.shape == (8192, 16384, 3)
        return stars


def coordinates(side, first, last):
    # Lambert azimuthal equal area. The whole visible sky fits on one disc.
    # A two percent guard ring supplies filtered values below the horizon.
    s = np.float32(side * .4875)
    x = (np.arange(side,dtype=np.float32)+.5-side/2)/s
    z = ((np.arange(first,last,dtype=np.float32)+.5-side/2)/s)[:,None]
    y = 1.-(x*x+z*z)
    k = np.sqrt(np.maximum(.001,1.+y))
    v = np.stack((x*k,y,z*k),axis=-1)
    # Match the orientation of the old view while giving the dust lanes
    # more room above the haze.  Galactic longitude increases to the left.
    el = .319
    axis = np.array([0.,np.sin(el),-np.cos(el)],np.float32)
    roll = axis_angle(axis, np.deg2rad(22.))
    rot = roll @ axis_angle(np.array([1.,0.,0.],np.float32), el)
    g = v @ rot
    lon = np.arctan2(g[...,0],-g[...,2])
    lat = np.arcsin(np.clip(g[...,1],-1.,1.))
    return .5+lon/(2*np.pi),.5-lat/np.pi,y


def sample(grid,x,y):
    height,width = grid.shape[:2]
    xx = x*width-.5
    yy = np.clip(y*height-.5,0,height-1)
    def channel(c):
        return map_coordinates(grid[:,:,c],(yy,xx),order=1,mode='grid-wrap',prefilter=False)
    return np.stack([channel(c) for c in range(3)],axis=-1)


def compile_sky(stars,dust,side=SIDE):
    # Keep bright star photometry separate from the extended photographic
    # emission. Do not sharpen old JPEG stars or synthesize new coordinates.
    # Remove unresolved star discs from the low-resolution photograph.
    # Otherwise one genuine point can have a second, defocused copy.
    dust = grey_opening(dust,size=(9,9,1),mode=('nearest','wrap','nearest'))
    dust = gaussian_filter(dust.astype(np.float32)/255.,(.85,.85,0.),mode=('nearest','wrap','nearest'))
    # A lookup maps half-float input values to a bounded high-dynamic-range
    # display signal. A two-pixel footprint survives stereo minification.
    raw = np.arange(65536,dtype=np.uint16).view(np.float16).astype(np.float32)
    raw = np.clip(np.nan_to_num(raw,nan=0.),0.,1.)
    a = np.maximum(0.,raw-.000055)
    lut = np.uint8(np.clip(255.*(.71*np.sqrt(a)+.91*a**.70+.29*(1.-np.exp(-28.*a))),0,255))
    catalog = lut[stars.view(np.uint16)]
    # Resolved catalogue peaks are now projected separately in stereo.
    # Excise their broad footprint before resampling the unresolved field.
    # Work in bands, overlapping the full support of both morphology steps.
    from scipy.ndimage import maximum_filter
    for first in range(0,len(stars),160):
        last=min(first+160,len(stars))
        a=max(0,first-22)
        b=min(len(stars),last+22)
        luma=stars[a:b].astype(np.float32) @ np.array([.25,.60,.15],np.float32)
        mode=('nearest','wrap')
        core=maximum_filter(luma,size=7,mode=mode)
        # Leave faint sources in place. Only resolved peaks and their
        # immediate wings receive a local estimate of the background.
        mask=core[first-a:last-a]>.042
        patch=catalog[a:b].astype(np.float32)
        patch[core>.042]=0.
        weight=gaussian_filter((core<=.042).astype(np.float32),3.,mode=mode)
        mean=gaussian_filter(patch,(3.,3.,0.),mode=('nearest','wrap','nearest'))
        mean/=np.maximum(weight,.025)[:,:,None]
        # In a crowded cluster the entire neighbourhood can be bright.
        # When support for estimating the background disappears, preserve
        # that diffuse light. Fade the correction out before its estimate
        # becomes ill-conditioned. Overlapping rows always use source data.
        # An isolated 7x7 mask leaves 0.424 kernel support at its centre.
        # Reach full replacement just below that, even on the dim side.
        trust=np.clip((weight[first-a:last-a]-.17)/.24,0.,1.)
        trust=(trust*trust*(3.-2.*trust))[mask,None]
        local=catalog[first:last][mask].astype(np.float32)
        corrected=local+trust*(mean[first-a:last-a][mask]-local)
        catalog[first:last][mask]=np.uint8(np.clip(corrected+.5,0.,255.))
    output = np.zeros((side,side,4),np.uint8)
    output[:,:,3] = 255
    tint = np.array([.88,.97,1.14],np.float32)
    for first in range(0,side,112):
        last=min(first+112,side)
        u,v,alt = coordinates(side,first-8,last+8)
        gal=sample(dust,u,v)
        radiance=sample(catalog,u,v).astype(np.float32)/255.
        # The Galactic bulge is a field of faint, very dense sources.
        # Compress only the extended emission while leaving single bright
        # stars on a brighter, narrower response curve.
        density=gaussian_filter(radiance,(1.62,1.62,0.),mode='nearest')
        points=np.maximum(0.,radiance-density)
        nebula=radiance-points
        # Let the Milky Way's dust set the local contrast. The colour of
        # isolated sources still comes directly from the NASA map.
        dark=np.minimum(1.,np.maximum(0.,alt)*2.6)
        floor=(1.-dark[...,None])*np.array([.079,.077,.081],np.float32)+np.array([.021,.038,.080],np.float32)
        glow=np.maximum(.0,gal-.010)**.84
        field=glow*.565*tint+nebula*np.array([.88,.97,1.07],np.float32)
        field=field*.83+.17*field.mean(axis=2,keepdims=True)
        bright=np.maximum(field-.243,0)
        rgb=floor+np.minimum(field,.243)+.486*(1.-np.exp(-2.*bright))
        rgb+=1.36*points+.64*np.maximum(0.,points-.112)
        rgb[alt<-.068]=0
        output[first:last,:,:3]=np.clip(rgb[8:-8]*255.+.5,0.,255.).astype('uint8')
    return output


def layers(tex,levels):
    # Partly energy-preserving reduction. A point lying on a texel corner
    # contributes to all four children. No per-frame blinking or jitter.
    for i in range(levels):
        yield tex
        if i+1==levels:break
        n=tex.shape[0]//2
        child=np.empty((n,n,4),dtype=np.uint8)
        for k in range(0,n,96):
            s=tex[k*2:(k+96)*2].astype(np.float32)
            def down(a):
                return (a[::2,::2]+a[1::2,::2]+a[::2,1::2]+a[1::2,1::2])*.25
            mean=down(s)
            rms=np.sqrt(down(s*s))
            child[k:k+96]=np.uint8(np.clip(.34*mean+.66*rms+.5,0,255))
        tex=child


def main():
    from astc_encoder import ASTCConfig,ASTCContext,ASTCImage,ASTCProfile,ASTCSwizzle,ASTCType
    parser=argparse.ArgumentParser()
    parser.add_argument('catalog',type=Path)
    parser.add_argument('dust',type=Path)
    parser.add_argument('--out',type=Path,default=HERE/'sky152.bin')
    parser.add_argument('--threads',type=int,default=4)
    args=parser.parse_args()
    tex=compile_sky(read_catalog(args.catalog),np.asarray(Image.open(args.dust).convert('RGB')))
    print('Lambert catalogue projection complete',flush=True)
    config=ASTCConfig(ASTCProfile.LDR,4,4,quality=10)
    ctx=ASTCContext(config,threads=args.threads)
    sw=ASTCSwizzle.from_str('RGBA')
    with args.out.open('wb') as out:
        for i,pixels in enumerate(layers(tex,LEVELS)):
            n=len(pixels)
            frame=ASTCImage(ASTCType.U8,n,n,data=pixels.tobytes())
            encoded=ctx.compress(frame,sw)
            assert len(encoded)==n*n
            out.write(encoded)
            print(i,n,len(encoded),flush=True)
    with args.out.open('rb') as src:print(hashlib.file_digest(src,'sha256').hexdigest())


if __name__=='__main__':main()
