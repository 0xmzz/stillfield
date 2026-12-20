#!/usr/bin/env python3
"""Bake the 1.49 hearth timber with softer silhouettes and rounded char.

The binary keeps the existing 12-float vertex ABI used by ``Shore``.  The
support logs use a low-frequency cross-section rather than repeated angular
notches.  Exposed split wood follows one broad, irregular plane and carbon
pieces are low-poly ellipsoids that sit in the bark instead of floating as
boxes.  The hero log keeps the reviewed V groove from ``splinter147``.
"""
from __future__ import annotations

from pathlib import Path
import math
import struct
import sys

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import make_wood144 as base
from splinter147 import hero_log

OUT = HERE / "wood149.bin"
SEED = 149081
SEGMENTS = 56
RINGS = 31
HERO = 3


def unit(v: np.ndarray) -> np.ndarray:
    n = float(np.linalg.norm(v))
    return v / n if n > 1e-10 else np.array([0.0, 1.0, 0.0])


def vertex(mesh: base.Mesh, p, n, uv, mid, along, ao, heat) -> int:
    return mesh.vertex(p, unit(np.asarray(n, dtype=np.float64)), uv, mid,
                       along, ao, heat)


def exposure_angle(lid: int) -> float:
    # Direction of the broad sawn or peeled face around each log.  These are
    # deliberately different, so adjacent logs do not read as one cylinder.
    return (-1.0, -1.87, -2.02, -.38, -1.83, -1.17, .41, -1.5)[lid - 1]


def split_band(th: float, t: float, lid: int, phase: float) -> float:
    """A soft exposed-wood band with a broken, grain-following boundary."""
    centre = exposure_angle(lid) + .08 * math.sin(t * 7. + phase)
    d = math.atan2(math.sin(th - centre), math.cos(th - centre))
    edge = .48 + .055 * math.sin(t * 10. + phase) + .035 * math.sin(t * 31. + lid)
    return math.exp(-((d / edge) ** 4))


def cap(mesh: base.Mesh, outer: list[int], centre: np.ndarray, axis: np.ndarray,
        side: np.ndarray, other: np.ndarray, radius: float, sign: float,
        t: float, lid: int, phase: float) -> None:
    """Concave end grain with a dark bark rim and no flat fan."""
    pts = [np.asarray(mesh.v[i][:3], dtype=np.float64) for i in outer]
    inner: list[int] = []
    out_ids: list[int] = []
    for j, p in enumerate(pts):
        th = math.tau * j / SEGMENTS
        depth = radius * (.014 + .016 * (0.5 + .5 * math.sin(th * 5 + phase)))
        c = centre - axis * sign * depth * .6
        rr = .81 + .045 * math.sin(th * 7 + phase) + .028 * math.sin(th * 13 - phase)
        q = c + (p - c) * rr - axis * sign * depth
        nn = unit(axis * sign * .84 + (q - c) * (.78 / max(radius, .001)))
        uv = (.5 + .45 * float(np.dot(p - centre, side)) / radius,
              .5 + .45 * float(np.dot(p - centre, other)) / radius)
        out_ids.append(vertex(mesh, p, axis * sign, uv, 20 + lid, t, .92, .08))
        inner.append(vertex(mesh, q, nn, (.5 + rr * (uv[0] - .5),
                                          .5 + rr * (uv[1] - .5)),
                            20 + lid, t, .88, .25))
    ci = vertex(mesh, centre - axis * sign * radius * .03, axis * sign,
                (.5, .5), 20 + lid, t, .86, .32)
    for j in range(SEGMENTS):
        k = (j + int(phase * 9)) % SEGMENTS
        n = (k + 1) % SEGMENTS
        if sign < 0:
            mesh.tri(out_ids[k], inner[k], out_ids[n])
            mesh.tri(out_ids[n], inner[k], inner[n])
            mesh.tri(inner[k], ci, inner[n])
        else:
            mesh.tri(out_ids[k], out_ids[n], inner[k])
            mesh.tri(out_ids[n], inner[n], inner[k])
            mesh.tri(inner[k], inner[n], ci)


def rounded_char(mesh: base.Mesh, rng: np.random.Generator, lid: int,
                 start, end, radius: float, phase: float) -> None:
    """Attach soft-edged, irregular carbon clumps to the lower bark."""
    a, b = np.asarray(start, dtype=np.float64), np.asarray(end, dtype=np.float64)
    axis = unit(b - a)
    side, other = base.basis(axis)
    # Six separate clumps are enough to break the silhouette without the
    # rectangular chunks that made the previous logs look assembled.
    for k in range(6):
        t = float(rng.uniform(.16, .91))
        th = float(rng.uniform(0., math.tau))
        radial = unit(math.cos(th) * side + math.sin(th) * other)
        # Seat every flake in the nearest real surface, including the flats.
        surface = [v for v in mesh.v if v[8] in (lid, 10+lid) and abs(v[9]-t)<.031]
        guess = a + (b-a)*t + radial*radius
        anchor = min(surface, key=lambda v: np.linalg.norm(guess-v[:3]))
        radial = np.asarray(anchor[3:6])
        centre = np.asarray(anchor[:3])-radial*radius*.022
        t = anchor[9]
        tangent = unit(axis + side * rng.uniform(-.22, .22) + other * rng.uniform(-.16, .16))
        s2 = unit(np.cross(tangent, radial))
        if np.linalg.norm(s2) < .1:
            s2 = other
        s3 = unit(np.cross(tangent, s2))
        length = radius * rng.uniform(.09, .20)
        width = radius * rng.uniform(.030, .075)
        depth = radius * rng.uniform(.045, .10)
        rings: list[list[int]] = []
        for rr in (0., .52, 1.):
            ring: list[int] = []
            ring_scale = math.sin(math.pi * (.08 + .84 * rr))
            along = t + (rr - .5) * .03
            for j in range(7):
                ang = math.tau * j / 7 + phase * .3 + k * .71
                wobble = 1. + .11 * math.sin(j * 3. + k) + .05 * math.sin(j * 5. + phase)
                p = (centre + tangent * ((rr - .5) * length)
                     + s2 * (math.cos(ang) * width * ring_scale * wobble)
                     + s3 * (math.sin(ang) * depth * ring_scale * wobble))
                n = unit((p - centre) + tangent * (.22 * (rr - .5) * length))
                ring.append(vertex(mesh, p, n, (rr, j / 7), 30 + lid,
                                   float(np.clip(along, .01, .99)), .48, .82))
            rings.append(ring)
        for j in range(7):
            n = (j + 1) % 7
            mesh.tri(rings[0][j], rings[0][n], rings[1][n])
            mesh.tri(rings[0][j], rings[1][n], rings[1][j])
            mesh.tri(rings[1][j], rings[1][n], rings[2][n])
            mesh.tri(rings[1][j], rings[2][n], rings[2][j])
        for j in range(1,6):
            mesh.tri(rings[0][0],rings[0][j+1],rings[0][j])
            mesh.tri(rings[2][0],rings[2][j],rings[2][j+1])


def support_log(mesh: base.Mesh, rng: np.random.Generator, lid: int,
                start, end, radius: float) -> None:
    a, b = np.asarray(start, dtype=np.float64), np.asarray(end, dtype=np.float64)
    vec = b - a
    length = float(np.linalg.norm(vec))
    axis = unit(vec)
    side, other = base.basis(axis)
    phase = float(rng.uniform(0., math.tau))
    # Different wedges of the same trunk. Plane depths drift gently with
    # the grain. A deep irregular check breaks each remaining bark shoulder.
    cut = (.75,.54,.73,.60,.59,.63,.81,.76)[lid-1]
    split = exposure_angle(lid)
    furrows = rng.uniform(.0,math.tau,5)
    rings: list[list[int]] = []
    for r in range(RINGS + 1):
        t = r / RINGS
        centre = a + vec * t
        centre += radius * (.055 * math.sin(t * 4.7 + phase) * side
                             + .042 * math.sin(t * 6.1 + lid) * other)
        if lid==8:
            # The front sliver is a crooked twig pressed into the split.
            centre+=radius*(.20*math.sin(7*t)*other+.18*math.sin(11*t)*side)
        swell = 1. + .045 * math.sin(t * 5.3 + phase) + .018 * math.sin(t * 15. + lid)
        swell *= 1. - .06 * max(0., t - .87)
        if lid==8:
            swell*=.91-.33*t+.073*math.sin(21*t)
        row: list[int] = []
        for s in range(SEGMENTS + 1):
            th = math.tau * s / SEGMENTS
            radial = unit(math.cos(th) * side + math.sin(th) * other)
            low = .018 * math.sin(th * 3. + t * 9. + phase)
            high = .009 * math.sin(th * 7. - t * 31. + lid)
            rr = radius * swell * (1. + low + high)
            broad = split + .094*math.sin(4.5*t+phase)
            if lid==8:
                broad+=.44*math.sin(8*t)+.18*math.cos(15*t)
            bevel = broad + 1.72 + .08*math.sin(5.1*t+lid)
            exposed = split_band(th, t, lid, phase)
            c0 = (cut+.042*math.sin(10.*t+phase))/max(.01,math.cos(th-broad))
            c1 = (.78+.06*math.cos(9.*t+phase))/max(.01,math.cos(th-bevel))
            face = broad if c0<c1 else bevel
            ratio = min(c0,c1)
            plane = np.clip((1.045-ratio)/.124,0.,1.)
            exposed=max(plane,exposed)
            check=0.
            for f, phi in enumerate(furrows):
                angle=th-phi-.063*math.sin(8.*t+phi)
                check=max(check,max(0.,math.cos(angle))**180*(.64+.36*math.cos(7*t+f)))
            rr*=min(1.,ratio)*(1.-.117*check)
            # A few long bark plates are raised and rounded, never repeated
            # at every segment. Their normals make the grain catch light.
            plate = max(0., math.cos(th * 2. - phase + .6)) ** 14
            rr *= 1. + .018 * plate * math.sin(t * 13. + phase)
            # Only the last few centimetres participate in the axe break.
            end=(t*2.-1.)**9
            uneven=.105*math.sin(3*th+lid)+.052*math.sin(8*th+phase)-.222*check
            p = centre + radial * rr + axis*radius*end*uneven
            normal = side*math.cos(face) + other*math.sin(face)
            n = unit(radial*(1-plane)+normal*plane+axis*(.064*math.sin(th*5.+t*22.+phase)))
            mat = 10 + lid if exposed > .33 else lid
            hot = (.09 + .16 * max(0., math.sin(th * 2. + phase))
                   + .16 * exposed + .10 * plate+.55*check)
            row.append(vertex(mesh, p, n, (t * length * 2.55, s / SEGMENTS),
                              mat, t, .78 + .19 * max(0., n[1]), min(1., hot)))
        rings.append(row)
    for r in range(RINGS):
        for s in range(SEGMENTS):
            mesh.tri(rings[r][s], rings[r][s + 1], rings[r + 1][s + 1])
            mesh.tri(rings[r][s], rings[r + 1][s + 1], rings[r + 1][s])
    cap(mesh, rings[0], a, axis, side, other, radius, -1., .02, lid, phase)
    cap(mesh, rings[-1], b, axis, side, other, radius, 1., .98, lid, phase + .4)
    rounded_char(mesh, rng, lid, start, end, radius, phase)


def write_mesh(mesh: base.Mesh) -> None:
    verts = np.asarray(mesh.v, dtype="<f4")
    inds = np.asarray(mesh.i, dtype="<u4")
    if verts.ndim != 2 or verts.shape[1] != 12 or not np.isfinite(verts).all():
        raise RuntimeError("invalid vertex stream")
    if inds.size == 0 or int(inds.max()) >= len(verts):
        raise RuntimeError("invalid index stream")
    nlen = np.linalg.norm(verts[:, 3:6], axis=1)
    if float(np.max(np.abs(nlen - 1.))) > .025:
        raise RuntimeError("normal normalization failed")
    with OUT.open("wb") as f:
        f.write(struct.pack("<II", len(verts), len(inds)))
        f.write(verts.tobytes())
        f.write(inds.tobytes())
    print(f"{OUT} vertices={len(verts)} indices={len(inds)} triangles={len(inds)//3} bytes={OUT.stat().st_size}")
    print("bounds", verts[:, :3].min(0), verts[:, :3].max(0))
    print("materials", sorted(set(verts[:, 8].astype(int).tolist())))
    print("normal max error", float(np.max(np.abs(nlen - 1.))))
    # Crown coordinates are useful when matching the ignition roots in GLSL.
    for lid in (7, 3):
        a = np.asarray(base.LOGS[lid - 1][0], dtype=np.float64)
        b = np.asarray(base.LOGS[lid - 1][1], dtype=np.float64)
        axis = unit(b - a)
        top = unit(np.array([0., 1., 0.]) - axis * float(np.dot(axis, [0., 1., 0.])))
        for t in ((.42, .62) if lid == 7 else (.25, .55, .75)):
            print("root", lid, t, np.round(a + (b - a) * t + top * base.LOGS[lid - 1][2] * 1.01, 6))


def main() -> None:
    rng = np.random.default_rng(SEED)
    mesh = base.Mesh()
    for lid, spec in enumerate(base.LOGS, 1):
        if lid == HERO:
            # Keep the existing hero groove and root positions while replacing
            # its blocky carbon chunks with the same rounded treatment.
            hero_log(mesh, rng, lid, *spec)
            rounded_char(mesh, rng, lid, *spec, phase=.413 * math.tau)
        else:
            support_log(mesh, rng, lid, *spec)
    write_mesh(mesh)


if __name__ == "__main__":
    main()
