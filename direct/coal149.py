"""Bake the fourth splitTex layer. No source images or runtime dependencies.

Coordinates are local to the grain, +U along the log. Longitudinal checks
open first. Short transverse splits terminate at a neighbouring check. RG
holds the relief normal, B the plate height, A the heat-facing aperture.
"""
from pathlib import Path
import hashlib
import numpy as np
from scipy.ndimage import map_coordinates, gaussian_filter

W = 1024
OUT = Path(__file__).with_name('coal149.bin')


def bake():
    rng = np.random.default_rng(814907)
    y, x = (np.indices((W, W), dtype='f')+.5) / W

    def field(rows, cols):
        lattice = rng.standard_normal((rows, cols), dtype='f')
        return map_coordinates(lattice, [y*rows, x*cols], order=3, mode='grid-wrap')

    # Directional warping gives grooves irregular lips. The short fractures
    # are staggered per row so the grain remains continuous across plates.
    fleck = field(350, 210)
    fibre = field(222, 38)
    swell = field(8, 6)
    u = x + .015*field(9, 6) + .005*field(45, 37) + .0012*fleck
    v = y + .016*field(10, 4) + .0044*field(33, 11) + .0019*fibre + .0011*fleck
    rows, cols = 31, 16
    row = v*rows
    band = np.floor(row).astype(int) % rows
    z = row % 1.
    rp = rng.random(rows)[band]
    # Several different lengths of splits, including incomplete crosscuts.
    rate = rng.integers(cols-5, cols+4, rows)[band]
    t = u*rate + rp + .12*(rp-.5)*z + .023*field(47, 21)
    tooth = np.floor(t).astype(int) % rate
    ids = band*(cols+4) + tooth
    scale = rng.uniform(.72, 1.05, rows*(cols+4))[ids]
    transverse = np.minimum(t % 1., 1.-t % 1.) * W / rate
    longways = np.minimum(z, 1.-z) * W / rows
    reach = np.clip(.48 + .54*field(26, 13) + .55*(.5-z), .02, 1)
    width = np.clip(.99 + .40*field(29, 13) + .20*swell, .28, 2.45)
    integrity = np.clip(.68+.69*field(24,9)+.32*fibre, .12, 1.)
    d = np.minimum(transverse/(reach+.03), longways/integrity) / width
    # Secondary hairline checks run partway along the grain.
    fine = np.abs(z-.49-.09*np.tanh(fibre*.41+swell))*W/rows
    split = np.clip(.08+.60*field(35, 18), 0., 1.)*np.exp(-.56*fine**2)
    bottom = np.exp(-.20*d**1.65)
    # Buried checks have height and normals but do not transmit light.
    # Patches of failed crust uncover wider branching slits.
    cover = .69*field(13, 8)+.53*field(39, 21)+.36*field(103, 70)+.12*fleck
    opened = np.clip(.26+.78*cover, 0., 1.)
    a = np.clip((bottom+.60*split+.22*np.exp(-d/5))*opened, 0., 1.)
    bevel = np.exp(-d/4.2)
    plate = scale*(.49+.18*(1-bevel)+.054*swell+.042*fibre)
    height = np.clip(plate-.19*bottom-.15*split+.049*fleck, .015, 1.)
    relief = gaussian_filter(height, .83, mode='wrap')
    nx, ny = [(np.roll(relief, 1, ax)-np.roll(relief, -1, ax))*3.25 for ax in (1, 0)]
    inv = .5/np.sqrt(1.+nx*nx+ny*ny)
    tex = np.stack([.5+nx*inv, .5+ny*inv, height, a], -1)
    return np.uint8(np.clip(np.rint(tex*255.), 0, 255))


if __name__ == '__main__':
    data = bake()
    OUT.write_bytes(data.tobytes())
    print('coal149.bin', data.nbytes, hashlib.sha256(OUT.read_bytes()).hexdigest())
    print('open fraction', (data[...,3] > 115).mean(), 'height mean', data[...,2].mean()/255.)
