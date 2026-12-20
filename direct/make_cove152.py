"""Compile a horizon material with an opacity channel for the photographed
treeline. Longitudes correspond to horizon144. The upper and lower poles
are unused because the separate star lookup and the ground cover them.
"""
from pathlib import Path
import sys
import hashlib
from PIL import Image
import numpy as np
from astc_encoder import ASTCConfig,ASTCContext,ASTCImage,ASTCProfile,ASTCSwizzle,ASTCType


def material(path):
    im=np.asarray(Image.open(path).convert('RGB'))
    assert im.shape == (4096,8192,3)
    raw=np.roll(im[1024:3072],round(8192*.95/(2*np.pi)),axis=1)
    output=np.empty((2048,8192,4),dtype='uint8')
    for first in range(0,2048,64):
        rows=slice(first,first+64)
        h=((1024.-(np.arange(first,first+64,dtype=np.float32)+.5))*(np.pi/4096.))[:,None]
        rgb=raw[rows].astype(np.float32)/255.
        r,g,b=rgb.transpose(2,0,1)
        # Keep individual twigs. A local sky key also cuts out the lower
        # ridge, so the galaxy never moves with the trees when leaning.
        skylight=.28*r+.36*g+.36*b
        alpha=np.clip((skylight-.36+.2*np.clip(h,0,.7)+.33*(b-r))/.176,0,1)
        alpha*=np.clip((h+.011)/.017,0,1)
        alpha=np.maximum(alpha,np.clip((h-.705)/.045,0,1))
        alpha=alpha*alpha*(3-2*alpha)
        land=rgb*np.array([.322,.386,.473],np.float32)
        # Retain the warm lights in the distant basin through cool haze.
        land+=np.clip((.056-np.abs(h))/.056,0,1)[...,None]*np.maximum(rgb-.75,0)*.32
        output[rows,:,:3]=np.clip(land*255.+.5,0,255).astype('uint8')
        output[rows,:,3]=np.rint(alpha*255).astype('uint8')
    return output


def main():
    source=material(Path(sys.argv[1]))
    ctx=ASTCContext(ASTCConfig(ASTCProfile.LDR,4,4,quality=10),threads=4)
    sw=ASTCSwizzle.from_str('RGBA')
    out=Path(__file__).with_name('cove152.bin')
    with out.open('wb') as stream:
        for i in range(7):
            h,w=source.shape[:2]
            stream.write(ctx.compress(ASTCImage(ASTCType.U8,w,h,data=source.tobytes()),sw))
            s=source.astype(np.uint16)
            source=((s[::2,::2]+s[1::2,::2]+s[::2,1::2]+s[1::2,1::2]+2)//4).astype('uint8')
    with out.open('rb') as f:print(out.stat().st_size,hashlib.file_digest(f,'sha256').hexdigest())


if __name__=='__main__':main()
