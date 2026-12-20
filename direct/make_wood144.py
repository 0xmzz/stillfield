#!/usr/bin/env python3
"""Bake a compact, indexed mesh for the eight Stillfield hearth logs.

The previous timber asset was a soft point cloud. This asset is deliberately
made from real triangles so the Quest depth buffer can resolve bark silhouette,
split end grain, cracks, and small burned fragments. The binary starts with
two little-endian uint32 counts and then 12-float vertices:

    position, normal, uv, material id, log-axis position, AO, heat-mask

Material ids are log-specific. 1..8 are bark, 11..18 exposed split wood,
21..28 end grain and 31..38 carbon pieces. Along and heatMask are kept per
vertex so the combustion shader can animate individual log sections.
"""
from __future__ import annotations

from pathlib import Path
import math
import struct
import numpy as np

HERE = Path(__file__).resolve().parent
OUT = HERE / "wood144.bin"
SEED = 144081
SEGMENTS = 56
RINGS = 26

LOGS = [
    ((-.430,.101,-.290), (.415,.118,-.139), .114),
    (( .251,.087,-.390), (.116,.090, .433), .098),
    ((-.413,.103, .257), (.332,.164, .162), .096),
    ((-.327,.074, .394), (-.092,.338,-.269), .094),
    (( .405,.095, .264), (-.227,.362,-.285), .087),
    ((-.401,.153,-.104), (.259,.302, .042), .073),
    ((-.270,.175, .332), (.109,.313,-.125), .042),
    ((-.364,.070, .290), (.129,.217, .340), .029),
]


def basis(axis: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    helper = np.array([0., 1., 0.], dtype=np.float64)
    if abs(float(np.dot(axis, helper))) > .92:
        helper = np.array([1., 0., 0.], dtype=np.float64)
    side = np.cross(axis, helper)
    side /= np.linalg.norm(side)
    other = np.cross(axis, side)
    return side, other


def unit(v: np.ndarray) -> np.ndarray:
    n = np.linalg.norm(v)
    return v / n if n > 1e-10 else np.array([0., 1., 0.])


class Mesh:
    def __init__(self) -> None:
        self.v: list[list[float]] = []
        self.i: list[int] = []

    def vertex(self, p, n, uv, mid, along, ao, heat) -> int:
        self.v.append([
            float(p[0]), float(p[1]), float(p[2]),
            float(n[0]), float(n[1]), float(n[2]),
            float(uv[0]), float(uv[1]), float(mid),
            float(np.clip(along, 0., 1.)), float(np.clip(ao, 0., 1.)),
            float(np.clip(heat, 0., 1.)),
        ])
        return len(self.v) - 1

    def tri(self, a, b, c) -> None:
        self.i.extend((a, b, c))

    def quad(self, a, b, c, d) -> None:
        self.tri(a, b, c)
        self.tri(a, c, d)


def split_shape(th, lid, along, phase):
    # A hand split has two roughly planar breaks, running in the direction
    # of the grain. Vary their orientation and width on every piece.
    face = (-1.0, -1.87, -2.02, -.38, -1.83, -1.17, .41, -1.5)[lid-1]
    disks = (.86,.34,.57,.45,.43,.39,.61,.77)
    def clipped(d, offset):
        return d / max(.001, math.cos(th - offset))
    split = disks[lid-1] + .045*math.sin(3.2*along+phase) + .038*math.sin(23*th+lid)
    left = clipped(split, face)
    right = clipped(.50+.10*math.sin(lid)+.034*math.cos(29*th),face+1.86)
    if left < min(right,1.): return left, face
    if right < 1.: return right, face+1.86
    return 1., None


def bark_log(mesh: Mesh, rng: np.random.Generator, lid: int, start, end, radius: float) -> None:
    a = np.asarray(start, dtype=np.float64)
    b = np.asarray(end, dtype=np.float64)
    vec = b - a
    length = float(np.linalg.norm(vec))
    axis = vec / length
    side, other = basis(axis)
    phase = rng.uniform(0., math.tau)
    ring_ids: list[list[int]] = []

    for r in range(RINGS + 1):
        along = r / RINGS
        swell = 1.0 + .045 * math.sin(along * 5.7 + phase) + .022 * math.sin(along * 17. + lid)
        swell *= 1.0 - .055 * max(0., along - .88) * (1. + .3 * lid)
        center = a + vec * along + .093*radius*(math.sin(along*4.38+phase)*side+math.sin(6.7*along)*other)
        row: list[int] = []
        for s in range(SEGMENTS + 1):
            th = math.tau * s / SEGMENTS
            grain = .022 * math.sin(th * (7.0 + lid % 3) + along * 62. + phase)
            grain += .011 * math.sin(th * 19. - along * 31. + lid)
            radial = unit(math.cos(th) * side + math.sin(th) * other)
            rr = radius * swell * (1. + grain)
            if along > .83:
                rr *= 1. - .09 * (along - .83) / .17 * max(0., math.sin(th * 3. + phase))
            cut, orient = split_shape(th,lid,along,phase)
            # Uneven saw or axe break; a few deep grain fissures along the sides.
            notch = max(0.,math.cos(th*7+phase+.13*math.sin(along*15)))**19
            rr *= cut * (1.-.093*notch)
            axial = .093*math.sin(th*3.+phase)+.055*math.sin(th*14.+phase)+.11*math.cos(th)
            p = center + radial*rr + axial*axis*radius*(abs(along-.5)*2.)**6

            n = unit(radial + axis * (.12 * math.sin(th * 8. + along * 40. + phase)))
            bark_id = lid
            if orient is not None:
                n=unit(math.cos(orient)*side + math.sin(orient)*other + .08*n)
                bark_id=10+lid
            hot = .08 + .21 * max(0., math.sin(th * 2. + phase))
            hot += .27*notch + .23 * math.exp(-((along - .82) / .20) ** 2)
            hot += .18 * max(0., math.sin(th * 11. + along * 57. + lid))
            ao = .78 + .20 * max(0., n[1])
            row.append(mesh.vertex(p, n, (along * length * 2.4, s / SEGMENTS), bark_id,
                                   along, ao, min(1., hot)))
        ring_ids.append(row)

    for r in range(RINGS):
        for s in range(SEGMENTS):
            a0, a1 = ring_ids[r][s], ring_ids[r][s + 1]
            b0, b1 = ring_ids[r + 1][s], ring_ids[r + 1][s + 1]
            # Ring order runs around the axis.  This winding puts the side
            # normal along the outward radial vector (the generic quad helper
            # is intentionally retained for caps and small facets below).
            mesh.tri(a0, a1, b1)
            mesh.tri(a0, b1, b0)

    for end_index, (center, sign) in enumerate(((a, -1.), (b, 1.))):
        cap_mid = 20 + lid
        split_mid = 10 + lid
        outer = ring_ids[0 if end_index == 0 else RINGS]
        cap_center = center - axis * sign * radius*.055
        cidx = mesh.vertex(cap_center, axis * sign, (.5, .5), cap_mid,
                           .02 if end_index == 0 else .98, .93, .12)
        for s in range(SEGMENTS):
            j = (s + (lid * 3 + end_index * 5)) % SEGMENTS
            p0 = mesh.v[outer[j]][:3]
            p1 = mesh.v[outer[j + 1]][:3]
            mid = cap_mid
            u0,v0 = .5+.47*np.array([np.dot(p0-center,side),np.dot(p0-center,other)])/radius
            u1,v1 = .5+.47*np.array([np.dot(p1-center,side),np.dot(p1-center,other)])/radius
            q0 = mesh.vertex(p0, axis * sign, (u0, v0), mid,
                             .02 if end_index == 0 else .98, .95, .18 if mid == split_mid else .07)
            q1 = mesh.vertex(p1, axis * sign, (u1, v1), mid,
                             .02 if end_index == 0 else .98, .95, .18 if mid == split_mid else .07)
            mesh.tri(cidx, q1, q0) if sign < 0 else mesh.tri(cidx, q0, q1)

    for k in range(18):
        end_index = k & 1
        center = a if end_index == 0 else b
        sign = -1. if end_index == 0 else 1.
        th = math.tau * (k / 18.) + phase
        radial = unit(math.cos(th) * side + math.sin(th) * other)
        tangent = unit(axis * sign * .87 + radial * (.34 + .14 * rng.random()))
        width = radius * (.025 + .04 * rng.random())
        length_s = radius * (.08 + .28 * rng.random())
        base = center + radial * radius * (.75*split_shape(th,lid,0. if end_index==0 else 1.,phase)[0]) + axis * sign * .005
        tip = base + tangent * length_s + radial * radius * .08
        n = unit(np.cross(tangent, radial))
        if np.linalg.norm(n) < .1:
            n = radial
        left0, right0 = base - radial * width, base + radial * width
        left1, right1 = tip - radial * width * .18, tip + radial * width * .18
        mid = 10 + lid
        p0 = mesh.vertex(left0, n, (0., .2), mid, .01 if end_index == 0 else .99, .82, .78)
        p1 = mesh.vertex(left1, n, (1., .2), mid, .02 if end_index == 0 else .98, .72, .62)
        p2 = mesh.vertex(right1, n, (1., .8), mid, .02 if end_index == 0 else .98, .72, .62)
        p3 = mesh.vertex(right0, n, (0., .8), mid, .01 if end_index == 0 else .99, .82, .78)
        mesh.quad(p0, p1, p2, p3)
        mesh.quad(p3, p2, p1, p0)


def carbon_chunks(mesh: Mesh, rng: np.random.Generator, lid: int, start, end, radius: float) -> None:
    a, b = np.asarray(start, dtype=np.float64), np.asarray(end, dtype=np.float64)
    axis = unit(b - a)
    side, other = basis(axis)
    for k in range(10):
        t = rng.uniform(.14, .92)
        th = rng.uniform(0., math.tau)
        c = a + (b - a) * t + (side * math.cos(th) + other * math.sin(th)) * radius * split_shape(th,lid,t,0.)[0] * rng.uniform(.83, 1.05)
        c[1] -= rng.uniform(.001, .007)
        scale = np.array([radius * rng.uniform(.08, .20), radius * rng.uniform(.035, .11),
                          radius * rng.uniform(.06, .16)])
        tangent = unit(axis + side * rng.uniform(-.25, .25))
        s2 = unit(np.cross(tangent, np.array([0., 1., 0.])))
        if np.linalg.norm(s2) < .1:
            s2 = other
        s3 = unit(np.cross(tangent, s2))
        corners = []
        for sx, sy, sz in ((-1,-1,-1),(1,-1,-1),(1,1,-1),(-1,1,-1),
                           (-1,-1,1),(1,-1,1),(1,1,1),(-1,1,1)):
            corners.append(c + tangent * sx * scale[0] + s2 * sy * scale[1] + s3 * sz * scale[2])
        faces = ((0,1,2,3),(4,7,6,5),(0,4,5,1),(1,5,6,2),(2,6,7,3),(4,0,3,7))
        for face in faces:
            ids = []
            for corner in face:
                p = corners[corner]
                n = unit(p - c)
                ids.append(mesh.vertex(p, n, (corner & 1, (corner >> 1) & 1), 30 + lid,
                                       t, .45, rng.uniform(.65, 1.0)))
            mesh.quad(*ids)


def main() -> None:
    rng = np.random.default_rng(SEED)
    mesh = Mesh()
    for lid, spec in enumerate(LOGS, 1):
        bark_log(mesh, rng, lid, *spec)
        carbon_chunks(mesh, rng, lid, *spec)
    vertices = np.asarray(mesh.v, dtype="<f4")
    indices = np.asarray(mesh.i, dtype="<u4")
    if vertices.ndim != 2 or vertices.shape[1] != 12:
        raise RuntimeError(f"unexpected vertex shape {vertices.shape}")
    if len(vertices) >= 2**32 or len(indices) >= 2**32:
        raise RuntimeError("mesh is too large for uint32 index header")
    if not np.isfinite(vertices).all():
        raise RuntimeError("non-finite vertex data")
    normal_len = np.linalg.norm(vertices[:, 3:6], axis=1)
    if float(np.max(np.abs(normal_len - 1.)) > .025):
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
    print("normal max error", float(np.max(np.abs(normal_len - 1.))))


if __name__ == "__main__":
    main()
