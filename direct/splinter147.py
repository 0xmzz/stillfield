#!/usr/bin/env python3
"""Bake the 1.47 hero-log mesh.

The seven supporting logs retain the reviewed 1.44 geometry.  The front,
crosswise log (material family 3) gets a denser irregular silhouette, recessed
longitudinal fissures and a stepped, broken end cap.  The file format remains
the existing 12-float vertex stream used by ``Shore``.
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

OUT = HERE / "wood147.bin"
# Preserve the reviewed random stream for the seven unchanged support logs.
SEED = base.SEED
HERO = 3
SEGMENTS = 72
RINGS = 34


def unit(v: np.ndarray) -> np.ndarray:
    n = float(np.linalg.norm(v))
    return v / n if n > 1e-10 else np.array([0.0, 1.0, 0.0])


def vertex(mesh: base.Mesh, p, n, uv, mid, along, ao, heat) -> int:
    return mesh.vertex(p, unit(np.asarray(n, dtype=np.float64)), uv, mid, along, ao, heat)


def hero_cap(mesh: base.Mesh, ring: list[int], center: np.ndarray, axis: np.ndarray,
             side: np.ndarray, other: np.ndarray, radius: float, sign: float,
             along: float, phase: float, lid: int) -> None:
    """Build a slightly concave, rough end grain instead of a flat fan."""
    outer = [np.asarray(mesh.v[i][:3], dtype=np.float64) for i in ring]
    # A true cap gets two concentric rows.  The inner row is recessed and has
    # its own normals, leaving a visible broken ring around the end grain.
    inner: list[int] = []
    outer_ids: list[int] = []
    for j, p in enumerate(outer):
        th = math.tau * j / SEGMENTS
        # cap_depth is deliberately small, but enough to catch grazing light
        # and prevent the end from reading as a perfect planar disk.
        cap_depth = radius * (.014 + .026 * (0.5 + 0.5 * math.sin(th * 5. + phase)))
        q = p - axis * sign * cap_depth
        rr = 0.80 + .075 * math.sin(th * 7. + phase) + .038 * math.sin(th * 19. - phase)
        c = center - axis * sign * cap_depth * .56
        q = c + (q - c) * rr
        nn = unit(axis * sign * .87 + (q - c) * (.8 / max(radius, .001)))
        u = .5 + .47 * float(np.dot(q - center, side)) / radius
        v = .5 + .47 * float(np.dot(q - center, other)) / radius
        outer_ids.append(vertex(mesh, p, axis * sign, (u, v), 20 + lid, along, .95, .08))
        inner.append(vertex(mesh, q, nn, (.5 + .39 * (u - .5) / .47,
                                           .5 + .39 * (v - .5) / .47),
                            20 + lid, along, .89, .22))

    c = center - axis * sign * radius * .031
    ci = vertex(mesh, c, axis * sign, (.5, .5), 20 + lid, along, .87, .34)
    for j in range(SEGMENTS):
        k = (j + int(phase * 11.0) + (0 if sign > 0 else 7)) % SEGMENTS
        n = (k + 1) % SEGMENTS
        if sign < 0:
            mesh.tri(outer_ids[k], inner[k], outer_ids[n])
            mesh.tri(outer_ids[n], inner[k], inner[n])
            mesh.tri(inner[k], ci, inner[n])
        else:
            mesh.tri(outer_ids[k], outer_ids[n], inner[k])
            mesh.tri(outer_ids[n], inner[n], inner[k])
            mesh.tri(inner[k], inner[n], ci)

    # Cracks are narrow recessed ribbons rather than dark lines painted on a
    # plane.  Material 41 is reserved for these future emissive inner surfaces.
    for crack in range(8):
        th = phase + math.tau * crack / 8.0 + .11 * math.sin(crack * 2.7)
        lo = .16 + .035 * (crack & 1)
        hi = .68 + .11 * math.sin(crack * 1.7 + phase) ** 2
        width = .010 + .009 * (crack % 3) / 2.0
        pts = []
        for rr, off in ((lo, -width), (hi, -width * .34),
                        (hi, width * .34), (lo, width)):
            a = th + off
            p = center + (side * math.cos(a) + other * math.sin(a)) * radius * rr
            # Keep cracks just above the cap plane. The previous version put
            # them behind the cap, where they could never be seen.
            p += axis * sign * radius * (.004 + .002 * math.sin(crack + phase))
            pts.append(p)
        ids = [vertex(mesh, p, axis * sign, (.5 + .4 * (p[0] - center[0]),
                                             .5 + .4 * (p[2] - center[2])),
                      41, along, .70, .92) for p in pts]
        mesh.quad(ids[0], ids[1], ids[2], ids[3])


def hero_log(mesh: base.Mesh, rng: np.random.Generator, lid: int,
             start, end, radius: float) -> None:
    a = np.asarray(start, dtype=np.float64)
    b = np.asarray(end, dtype=np.float64)
    vec = b - a
    length = float(np.linalg.norm(vec))
    axis = unit(vec)
    side, other = base.basis(axis)
    phase = .413 * math.tau  # fixed art direction keeps the hero reproducible
    rings: list[list[int]] = []
    for r in range(RINGS + 1):
        t = r / RINGS
        swell = 1.0 + .061 * math.sin(t * 5.1 + phase) + .031 * math.sin(t * 17. + 2.1)
        swell *= 1.0 - .075 * max(0.0, t - .86)
        centre = a + vec * t
        centre += .011 * radius * (math.sin(t * 4.2 + phase) * side +
                                   math.sin(t * 7.4 + 1.4) * other)
        row: list[int] = []
        for s in range(SEGMENTS + 1):
            th = math.tau * s / SEGMENTS
            radial = unit(math.cos(th) * side + math.sin(th) * other)
            grain = .026 * math.sin(th * 7.0 + t * 70. + phase)
            grain += .013 * math.sin(th * 17. - t * 29. + 1.8)
            rr = radius * swell * (1.0 + grain)
            # A broken, shallow bark peel follows the top/front edge.  It
            # remains closed so the depth prepass never sees a hole.
            peel = max(0.0, math.cos(th - 1.08 + .19 * math.sin(t * 8.))) ** 18
            rr *= 1.0 - .075 * peel
            notch = max(0.0, math.cos(th * 8.0 + phase + .17 * math.sin(t * 12.))) ** 21
            rr *= 1.0 - .060 * notch
            # The viewer-facing side has an actual hand-split V groove.  Faces
            # spanning the front wedge are omitted below and replaced with an
            # inset lattice, rather than drawing a dark strip on a closed tube.
            front_ang = math.atan2(math.sin(th), math.cos(th))
            front = math.exp(-((front_ang / .31) ** 2))
            rr *= 1.0 - .17 * front * (.84 + .16 * math.sin(t * 8. + phase))
            # Flatten the top into a broad, rough split plane.
            top_ang = math.atan2(math.sin(th + math.pi / 2.), math.cos(th + math.pi / 2.))
            top_flat = max(0.0, math.cos(min(abs(top_ang)/.81,1.)*math.pi/2)) ** 2
            rr *= 1.0 - .115 * top_flat
            axial = .060 * math.sin(th * 3. + phase) + .039 * math.sin(th * 15. + t * 3.)
            axial += .026 * math.sin(t * 41. + th * 2.)
            # Distort the lips along the grain rather than cutting a straight slot.
            jitter=.046*math.sin(11.*t+.2)+.052*math.sin(32.*t+1.6)+.026*math.sin(73.*t)
            taper=.52+.16*math.cos(16.*t)+.19*math.sin(32.*t)-.08*math.sin(77.*t)
            dth=(jitter+front_ang*(taper-1.))*math.exp(-((front_ang/.46)**4))
            radial=unit(math.cos(th+dth)*side+math.sin(th+dth)*other)
            p = centre + radial * rr + axis * axial * radius
            n = unit(radial + axis * (.18 * math.sin(th * 9. + t * 43.)))
            mat = 10 + lid if (peel > .35 or notch > .35 or top_flat > .48) else lid
            hot = .12 + .22 * max(0.0, math.sin(th * 2. + phase))
            hot += .24 * notch + .21 * peel
            hot += .20 * max(0.0, math.sin(th * 13. + t * 51. + 1.3))
            ao = .76 + .22 * max(0.0, n[1])
            row.append(vertex(mesh, p, n, (t * length * 2.7, s / SEGMENTS),
                              mat, t, ao, min(1.0, hot)))
        rings.append(row)

    for r in range(RINGS):
        for s in range(SEGMENTS):
            midang = math.atan2(math.sin(math.tau * (s + .5) / SEGMENTS),
                                math.cos(math.tau * (s + .5) / SEGMENTS))
            # Leave a six-segment opening (about 30 degrees) in the front.
            if abs(midang) < .30:
                continue
            a0, a1 = rings[r][s], rings[r][s + 1]
            b0, b1 = rings[r + 1][s], rings[r + 1][s + 1]
            mesh.tri(a0, a1, b1)
            mesh.tri(a0, b1, b0)

    hero_cap(mesh, rings[0], a, axis, side, other, radius, -1.0, .02, phase, lid)
    hero_cap(mesh, rings[-1], b, axis, side, other, radius, 1.0, .98, phase + .47, lid)

    # Inner groove lattice. Cross-section radii form two bark lips, sloped
    # walls and a dark recessed floor. It closes the side cut with real
    # geometry and remains visible through the true opening.
    groove_angles = (-.30, -.15, 0.0, .15, .30)
    previous: list[int] | None = None
    for j in range(RINGS + 1):
        t = j / RINGS
        c0 = a + vec * t
        current: list[int] = []
        lip_a, lip_b = rings[j][-4], rings[j][3]
        left, right = (np.array(mesh.v[q][:3]) for q in (lip_a,lip_b))
        for g, ang in enumerate(groove_angles):
            # Share the lip positions exactly, including their axial splinters.
            f=g*.25
            across=unit(right-left)
            mid=left+(right-left)*f
            depth=(.14+.070*math.sin(29.*t+.9)+.052*math.cos(87.*t))*radius
            depth*=math.sin(math.pi*f)
            p=mid-side*depth
            n=unit(side+across*((2-g)*.92))
            current.append(vertex(mesh,p,n,(t*length*2.7,f),41,t,.63+.24*abs(2-g)/2,
                                  .91-.11*abs(2-g)))
        if previous is not None:
            for g in range(4):
                mesh.quad(previous[g], current[g], current[g + 1], previous[g + 1])
        previous = current

    # Seal the cut ends against the new V profile.
    for ring,j in ((rings[0],0),(rings[-1],RINGS)):
        pos=len(mesh.v)-5*(RINGS+1-j)
        # Walk the 6 original segments against the 4 spans of the inset.
        # Both endpoints of the traces already coincide.
        edge = [ring[(SEGMENTS-3+k)%SEGMENTS] for k in range(7)]
        for a,b,c in ((edge[0],edge[1],pos+1),(edge[1],edge[2],pos+1),
                      (pos+1,edge[2],pos+2),(edge[2],edge[3],pos+2),
                      (edge[3],edge[4],pos+2),(pos+2,edge[4],pos+3),
                      (edge[4],edge[5],pos+3),(edge[5],edge[6],pos+3)):
            mesh.tri(a,b,c)


def write_mesh(mesh: base.Mesh) -> None:
    vertices = np.asarray(mesh.v, dtype="<f4")
    indices = np.asarray(mesh.i, dtype="<u4")
    if vertices.ndim != 2 or vertices.shape[1] != 12:
        raise RuntimeError(f"unexpected vertex shape {vertices.shape}")
    if not np.isfinite(vertices).all():
        raise RuntimeError("non-finite vertex data")
    nlen = np.linalg.norm(vertices[:, 3:6], axis=1)
    if float(np.max(np.abs(nlen - 1.0))) > .025:
        raise RuntimeError("normal normalization failed")
    if int(indices.max()) >= len(vertices):
        raise RuntimeError("index out of range")
    with OUT.open("wb") as f:
        f.write(struct.pack("<II", len(vertices), len(indices)))
        f.write(vertices.tobytes())
        f.write(indices.tobytes())
    mids = sorted(set(vertices[:, 8].astype(int).tolist()))
    print(f"{OUT} vertices={len(vertices)} indices={len(indices)} triangles={len(indices)//3} bytes={OUT.stat().st_size}")
    print("bounds", vertices[:, :3].min(0), vertices[:, :3].max(0))
    print("materials", mids)
    print("normal max error", float(np.max(np.abs(nlen - 1.0))))


def main() -> None:
    rng = np.random.default_rng(SEED)
    mesh = base.Mesh()
    for lid, spec in enumerate(base.LOGS, 1):
        if lid == HERO:
            # Consume the exact random stream used by the reviewed 1.44 hero
            # so that logs 4..8 stay byte-for-byte identical to their prior
            # build.  The discarded mesh is never written.
            discarded = base.Mesh()
            base.bark_log(discarded, rng, lid, *spec)
            base.carbon_chunks(discarded, rng, lid, *spec)
            hero_log(mesh, rng, lid, *spec)
            base.carbon_chunks(mesh, np.random.default_rng(14733),lid,*spec)
        else:
            base.bark_log(mesh, rng, lid, *spec)
            base.carbon_chunks(mesh, rng, lid, *spec)
    write_mesh(mesh)

    # Nominal crown points before displacement. Flame roots start below them.
    a = np.asarray(base.LOGS[HERO - 1][0], dtype=np.float64)
    b = np.asarray(base.LOGS[HERO - 1][1], dtype=np.float64)
    axis = unit(b - a)
    up = np.array([0.0, 1.0, 0.0])
    top = unit(up - axis * float(np.dot(up, axis)))
    for t in (.25, .55, .75):
        print("root", t, np.round(a + (b - a) * t + top * base.LOGS[HERO - 1][2] * 1.01, 6))


if __name__ == "__main__":
    main()
