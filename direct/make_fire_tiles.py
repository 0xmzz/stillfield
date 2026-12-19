"""Build the small, tileable material atlas used by the Campfire foreground.

The output is deliberately raw RGBA8 so the native renderer can upload it with
glTexStorage3D without an image decoder.  Three 512x512 layers are concatenated
in layer order: bark, charred wood, and forest floor/gravel.
"""
from __future__ import annotations

from pathlib import Path
import numpy as np
from scipy import ndimage

SIZE = 512
SEED = 0x51F13D
OUT = Path(__file__).with_name("fire-tiles.bin")


def periodic_noise(rng: np.random.Generator, sigma: float, *, shape=(SIZE, SIZE)) -> np.ndarray:
    """Smooth zero-one noise with wrap-around continuity at both edges."""
    a = rng.random(shape, dtype=np.float32)
    return ndimage.gaussian_filter(a, sigma=sigma, mode="wrap").astype(np.float32)


def normals(height: np.ndarray, strength: float = 1.0) -> tuple[np.ndarray, np.ndarray]:
    # Periodic central differences prevent an edge seam in tangent-space normals.
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * .5 * strength
    dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * .5 * strength
    return np.clip(.5 - dx, .04, .96), np.clip(.5 - dy, .04, .96)


def map_rgba(light: np.ndarray, height: np.ndarray, crevice: np.ndarray, strength=.95) -> np.ndarray:
    nx, ny = normals(height, strength)
    out = np.empty((SIZE, SIZE, 4), dtype=np.uint8)
    out[..., 0] = np.clip(light * 255.0 + .5, 0, 255).astype(np.uint8)
    out[..., 1] = np.clip(nx * 255.0 + .5, 0, 255).astype(np.uint8)
    out[..., 2] = np.clip(ny * 255.0 + .5, 0, 255).astype(np.uint8)
    out[..., 3] = np.clip(crevice * 255.0 + .5, 0, 255).astype(np.uint8)
    return out


def field(rng, sigma):
    n = periodic_noise(rng, sigma)
    return (n - n.mean()) / max(float(n.std()), 1e-6)


def sample(field, y, x):
    return ndimage.map_coordinates(field, [y, x], order=1, mode="grid-wrap")


def cells(rng, count, y, x, stretch=1.):
    """Distance to the nearest actual bisector of two adjacent seed points."""
    from scipy.spatial import cKDTree
    size = np.array([SIZE, SIZE / stretch])
    seeds = rng.random((count, 2)) * size
    p = np.stack((y, x / stretch), axis=-1) % size
    dist, ids = cKDTree(seeds, boxsize=size).query(p, k=3)
    delta = np.abs(seeds[ids[..., :1]] - seeds[ids[..., 1:]])
    length = np.linalg.norm(np.minimum(delta, size-delta), axis=3)
    edge = np.min((dist[..., 1:]**2 - dist[..., :1]**2) / np.maximum(2*length, .001), axis=2)
    return edge, rng.random(count)[ids[..., 0]], dist[..., 0]


def surface(light, height, cracks, strength):
    # Centre albedo independently of surface relief.
    return map_rgba(light-light.mean()+.475, height, cracks, strength)


def bark(rng):
    y, x = np.indices((SIZE, SIZE), dtype=np.float32)
    y += 3.2*field(rng,(20.,42.)) + 1.1*field(rng,(8.,12.)) + .4*field(rng,(1.8,3.8))
    def fibre(width, length):
        return sample(field(rng, (width, length)), y, x)
    ridge = fibre(4.,29.)
    strips = fibre(1.45,22.)
    fine = fibre(.38,8.)
    line = np.clip((-strips-.78)*.97, 0, 1)
    fissure = np.clip((-ridge-.95)*1.5, 0, 1)
    split = np.maximum(line*(.61+.28*np.clip(-fine,0,1)),fissure)
    flakes = field(rng, (.8,1.8))
    height = .095*ridge + .071*strips + .031*fine - .105*split + .032*flakes
    color = height*.51 + .052*fine - .14*split + .052*flakes + .04*field(rng,8.)
    return surface(color, height, split, 2.45)


def charred(rng):
    y, x = np.indices((SIZE, SIZE), dtype=np.float32)
    y += 3.7*field(rng,(12.,24.)) + 1.43*field(rng,(3.,7.)) + .46*field(rng,(.9,1.6))
    x += 3.25*field(rng,12.) + 1.56*field(rng,3.8) + .58*field(rng,1.)
    edge, variation, _ = cells(rng, 435, y, x, 1.34)
    vein, _, _ = cells(rng, 1840, y, x, 1.94)
    sliver = sample(field(rng,(.67,10.)),y,x)
    ash = field(rng, (2.9,5.4))
    width = np.clip(1.05 + .37*ash + .23*sliver, .33, 2.23)
    gap = np.exp(-(edge/width)**1.62)
    thinner = np.exp(-(vein/.72)**1.4)*np.clip(.46+.49*field(rng,11.),0,.92)
    crack = np.maximum(gap,thinner)
    bevel = np.exp(-edge/2.65)
    fine = field(rng, (.44,1.1))
    height = .11*variation + .059*ash + .026*sliver - .19*bevel - .143*crack + .027*fine
    color = .22*variation+.075*ash + .041*sliver + .057*fine - .235*crack - .084*bevel
    return surface(color, height, crack, 2.24)


def floor_gravel(rng):
    y, x = np.indices((SIZE, SIZE), dtype=np.float32)
    y += 1.32*field(rng,5.) + .42*field(rng,1.2)
    x += 1.83*field(rng,7.) + .45*field(rng,1.)
    edge, value, dist = cells(rng, 735, y, x, 1.37)
    radius = 3.4+value*9.3
    stones = np.clip((radius-dist)/3.2,0,1)*np.clip(edge/2.4,0,1)
    sand = field(rng, (.8,1.25))
    fleck = field(rng,.32)
    rough = field(rng,2.1)
    cracks = np.clip(.32-.18*sand + .31*np.exp(-edge/1.76)-.37*stones,0,1)
    height = .23*stones + .048*rough + .037*sand + .032*fleck - .13*cracks
    light = (.15*value+.14)*stones + .076*sand + .079*fleck + .044*rough - .17*cracks
    return surface(light, height, cracks, 2.45)


def close_periodic_edges(layer: np.ndarray) -> np.ndarray:
    """Make the texel seam exact as well as statistically tileable.

    The wrapped filters already make the transition smooth. Averaging the
    opposite edge texels removes the last one-texel interpolation step at the
    GL_REPEAT boundary, which is especially useful in a headset close to the
    logs.
    """
    out = layer.copy()
    x = ((out[:, 0].astype(np.uint16) + out[:, -1].astype(np.uint16)) // 2).astype(np.uint8)
    y = ((out[0].astype(np.uint16) + out[-1].astype(np.uint16)) // 2).astype(np.uint8)
    out[:, 0] = x
    out[:, -1] = x
    out[0] = y
    out[-1] = y
    out[0, 0] = out[0, -1] = out[-1, 0] = out[-1, -1] = np.mean(
        [out[0, 0], out[0, -1], out[-1, 0], out[-1, -1]], axis=0, dtype=np.float64
    ).astype(np.uint8)
    return out


def main() -> None:
    rng = np.random.default_rng(SEED)
    layers = np.stack(tuple(close_periodic_edges(layer) for layer in
                           (bark(rng), charred(rng), floor_gravel(rng))), axis=0)
    data = layers.tobytes(order="C")
    if len(data) != 3 * SIZE * SIZE * 4:
        raise RuntimeError(f"bad atlas size {len(data)}")
    OUT.write_bytes(data)
    # A quick seam check catches accidental non-periodic operations in future
    # edits. Central-difference normals and all noise sources are wrapped.
    for i, layer in enumerate(layers):
        seam_x = np.abs(layer[:, 0].astype(int) - layer[:, -1].astype(int)).mean()
        seam_y = np.abs(layer[0].astype(int) - layer[-1].astype(int)).mean()
        print(f"layer {i}: mean={layer[...,0].mean()/255:.3f} alpha={layer[...,3].mean()/255:.3f} seams={seam_x:.2f},{seam_y:.2f}")
    print(f"wrote {OUT} ({len(data)} bytes, RGBA8 array 3x{SIZE}x{SIZE})")


if __name__ == "__main__":
    main()
