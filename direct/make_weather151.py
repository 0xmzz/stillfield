#!/usr/bin/env python3
"""Bake the periodic water and weather field used by Campfire 1.51.

The file is intentionally an ordinary RGBA8 tile so it can be loaded once and
filtered by GLES on Quest.  All coordinates are toroidal.  There is no edge
seam, random state, or dependency on an external image.

Channels
  R,G  signed water slopes, encoded as .5 + slope.  The unquantised slope
       standard deviation is 0.10 and the safe range is roughly +/- .38.
  B    cloud optical density, 0 for open sky and 1 for the densest bank.
  A    cloud-facing-light factor.  It includes a soft self-shadow and a cool
       silver edge, so multiplying it by the local moon/sky colour gives depth.
"""
from __future__ import annotations

import argparse
from pathlib import Path

import numpy as np

SIZE = 1024
SEED = 151


def bake(size: int = SIZE) -> np.ndarray:
    if size < 64 or size & (size - 1):
        raise ValueError("size must be a power of two >= 64")
    rng = np.random.default_rng(SEED)
    ky = np.fft.fftfreq(size)[:, None] * size
    kx = np.fft.rfftfreq(size)[None, :] * size
    k2 = kx**2+ky**2
    k2[0, 0] = 1

    def spectrum(amplitude):
        coeff = np.fft.rfft2(rng.standard_normal((size, size))) * amplitude
        coeff[0, 0] = 0
        result = np.fft.irfft2(coeff)
        return (result / result.std()).astype(np.float32)

    # A directional deep-water height spectrum. Suppress both DC and the
    # sub-pixel capillaries. The second moving scale in the shader changes
    # the interference pattern without scrolling a picture of the water.
    wind = (ky*.978+kx*.207)**2/k2
    waves = np.sqrt(.22+.78*wind)*np.exp(-7./k2-k2/14600.)/k2
    height = spectrum(waves)
    sy, sx = [(np.roll(height,-1,a)-np.roll(height,1,a))*.5 for a in range(2)]
    unit = .10/np.sqrt((sx.var()+sy.var())*.5)
    sx, sy = [np.clip(s*unit,-.38,.38) for s in (sx, sy)]

    # Integrate a wind-sheared cloud slab from below. Billows at three
    # scales cut holes in a broken bank. The oblique light path is marched
    # from the top of the slab. Only density and light are needed on Quest.
    broad = spectrum((5.+1.9*kx*kx+ky*ky)**(-.91)*np.exp(-k2/950))
    billow = spectrum((120.+k2)**(-.91)*np.exp(-k2/8000))
    fine = spectrum((1140.+k2)**(-.94)*np.exp(-k2/52100))
    vapour = .68*broad + .34*billow + .115*fine
    depth = np.zeros_like(height)
    illumination = np.zeros_like(height)
    shadow = np.zeros_like(height)
    for i in range(23, -1, -1):
        h = (i+.5)/24.
        advect = int(round(48*h))
        puff = np.roll(billow, (i, advect), (0,1))
        detail = np.roll(fine, (-i, advect), (0,1))
        column = vapour+.32*puff+.14*detail - .03 - 3.75*(h-.43)**2
        density = np.clip(column*1.35,0,1)
        shadow = np.roll(shadow,(2,6),(0,1))
        visibility = np.exp(-shadow)
        opacity = density*.125
        illumination = illumination*(1-opacity)+visibility*opacity
        depth += density*.088
        shadow += density*.215
    cover = 1-np.exp(-depth)
    # Store integrated radiance so transparent texels filter correctly.
    lit = np.clip(.19*cover+1.23*illumination,0.,1.)
    return np.rint(np.stack([.5+sx,.5+sy,cover,lit],axis=-1)*255.).astype(np.uint8)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--output", type=Path, default=Path(__file__).with_name("weather151.bin"))
    parser.add_argument("--size", type=int, default=SIZE)
    parser.add_argument("--preview", type=Path, default=None)
    args = parser.parse_args()
    image = bake(args.size)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(image.tobytes(order="C"))
    print(f"{args.output} {args.size}x{args.size} RGBA8")
    print(f"sha256={__import__('hashlib').sha256(args.output.read_bytes()).hexdigest()}")
    print("water slope std", float(np.std((image[..., :2].astype(np.float32) / 255.0 - .5))))
    print("cloud coverage", float(np.mean(image[..., 2] > 16) ))
    if args.preview:
        try:
            from PIL import Image
            preview = np.concatenate((image[..., :3], np.full((*image.shape[:2], 1), 255, np.uint8)), axis=2)
            Image.fromarray(preview, "RGBA").save(args.preview)
            print(f"preview={args.preview}")
        except ImportError:
            print("Pillow unavailable, skipped preview")


if __name__ == "__main__":
    main()
