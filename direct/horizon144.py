#!/usr/bin/env python3
"""Bake the Stillfield 1.44 night horizon.

The foreground is a real, CC0 equirectangular photograph from Poly Haven's
Lakeside Night HDRI.  A second real panorama from ESO is composited in the
spherical domain, with its galactic core placed just above the seated forward
horizon.  The output is deliberately a plain RGBA8 equirectangular texture so
the Quest shader can keep the sky infinitely distant and stereo-stable.
"""
from __future__ import annotations

import argparse
import math
from pathlib import Path

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter1d

PI = math.pi
TAU = 2.0 * PI
ESO_CREDIT = "ESO/S. Brunier, Milky Way panorama (eso0932a), CC BY 4.0"
POLY_CREDIT = "Poly Haven, Lakeside Night HDRI, CC0"


def axis_angle(axis: np.ndarray, angle: float) -> np.ndarray:
    axis = axis / np.linalg.norm(axis)
    x, y, z = axis
    c, s = math.cos(angle), math.sin(angle)
    return np.array([
        [c + x*x*(1-c), x*y*(1-c)-z*s, x*z*(1-c)+y*s],
        [y*x*(1-c)+z*s, c + y*y*(1-c), y*z*(1-c)-x*s],
        [z*x*(1-c)-y*s, z*y*(1-c)+x*s, c + z*z*(1-c)],
    ], dtype=np.float32)


def sample_equirect(image: np.ndarray, direction: np.ndarray) -> np.ndarray:
    """Bilinear sample an equirectangular RGB image at unit directions."""
    h, w, _ = image.shape
    lon = np.arctan2(direction[..., 0], -direction[..., 2])
    lat = np.arcsin(np.clip(direction[..., 1], -1.0, 1.0))
    sx = ((lon / TAU + 0.5) * w) % w
    sy = np.clip((0.5 - lat / PI) * h, 0, h - 1.001)
    x0 = np.floor(sx).astype(np.int32)
    x1 = (x0 + 1) % w
    y0 = np.floor(sy).astype(np.int32)
    y1 = np.minimum(y0 + 1, h - 1)
    fx = (sx - x0)[..., None].astype(np.float32)
    fy = (sy - y0)[..., None].astype(np.float32)
    c0 = image[y0, x0].astype(np.float32) * (1.0 - fx) + image[y0, x1].astype(np.float32) * fx
    c1 = image[y1, x0].astype(np.float32) * (1.0 - fx) + image[y1, x1].astype(np.float32) * fx
    return c0 * (1.0 - fy) + c1 * fy


def target_directions(width: int, height: int, first: int, last: int) -> tuple[np.ndarray, np.ndarray]:
    xs = (np.arange(width, dtype=np.float32) + 0.5) / width
    lon = xs[None, :] * TAU - PI
    elev = (0.5 - (np.arange(first,last, dtype=np.float32)[:, None] + 0.5) / height) * PI
    ce = np.cos(elev)
    direction = np.stack((np.sin(lon) * ce, np.sin(elev) * np.ones_like(lon),
                          -np.cos(lon) * ce), axis=-1)
    return direction, elev


def estimate_skyline(image: np.ndarray, columns: int = 2048) -> np.ndarray:
    """Estimate the real land/tree silhouette elevation for each longitude."""
    h, w, _ = image.shape
    # A modestly downsampled profile is enough for an occlusion mask and avoids
    # bringing high-frequency water texture into the sky segmentation.
    small = np.asarray(Image.fromarray(image).resize((columns, max(256, h // 4)), Image.Resampling.BILINEAR), dtype=np.float32)
    profile = gaussian_filter1d(small.mean(axis=2), 8.0, axis=0)
    lo, hi = int(profile.shape[0] * 0.30), int(profile.shape[0] * 0.63)
    skyline_row = np.argmin(np.diff(profile, axis=0)[lo:hi], axis=0) + lo
    # Keep the transition conservative.  It is better for a few stars to be
    # hidden behind the photographed ridge than for a star cloud to paint over
    # a tree or mountain.
    elevation = (0.5 - skyline_row.astype(np.float32) / profile.shape[0]) * PI
    return np.clip(elevation, -0.02, 0.48)


def bake(source: Path, milky_way: Path, output: Path, width: int, height: int,
         preview: Path | None) -> None:
    if width <= 0 or height <= 0 or width % 2 or height % 2:
        raise ValueError("width and height must be positive even numbers")
    base = np.asarray(Image.open(source).convert("RGB"), dtype=np.uint8)
    eso = np.asarray(Image.open(milky_way).convert("RGB"), dtype=np.uint8)
    out = np.empty((height, width, 4), dtype=np.uint8)
    for first in range(0,height,160):
        last=min(height,first+160)
        directions, elev = target_directions(width, height, first, last)

        # Move the bright lights in the source panorama away from the straight-ahead
        # seated view, while retaining the real lake and tree silhouettes.
        base_dir = directions.copy()
        base_lon = np.arctan2(base_dir[..., 0], -base_dir[..., 2]) - 0.95
        base_dir[..., 0] = np.sin(base_lon) * np.cos(np.arcsin(base_dir[..., 1]))
        base_dir[..., 2] = -np.cos(base_lon) * np.cos(np.arcsin(base_dir[..., 1]))
        base_rgb = sample_equirect(base, base_dir) / 255.0
        skyline = estimate_skyline(base)
        base_w = base.shape[1]
        source_x = ((base_lon / TAU + 0.5) * base_w) % base_w
        skyline_elev = np.interp(source_x, np.arange(skyline.size, dtype=np.float32) * base_w / skyline.size,
                                 skyline, period=base_w)

        # Night grade in linear-ish display space.  Preserve real texture detail but
        # keep the horizon subdued enough for the fire to light the nearby world.
        grade = np.array([0.72, 0.84, 1.08], dtype=np.float32)
        horizon_fade = np.clip((elev + 0.10) / 0.55, 0.0, 1.0)
        exposure = 0.43 + 0.18 * horizon_fade
        base_rgb *= grade[None, None, :] * exposure[..., None]
        base_rgb = np.clip(base_rgb, 0.0, 1.0)

        # Place the ESO galactic core at azimuth 0, elevation +0.24 radians, then
        # roll its plane so the dust lane sweeps diagonally through the view.
        core_elevation = 0.24
        core = np.array([0.0, math.sin(core_elevation), -math.cos(core_elevation)], dtype=np.float32)
        orient = axis_angle(np.array([1.0, 0.0, 0.0], dtype=np.float32), core_elevation)
        orient = axis_angle(core, math.radians(22.0)) @ orient
        source_dir = directions @ orient
        eso_rgb = sample_equirect(eso, source_dir) / 255.0
        eso_luma = eso_rgb.max(axis=-1)
        # ESO's JPEG is nearly black outside the stars.  A soft threshold keeps its
        # faint star field and clouds while preventing a rectangular pasted patch.
        star_mask = np.clip((eso_luma - 0.010) / 0.075, 0.0, 1.0)
        star_mask = star_mask * star_mask * (3.0 - 2.0 * star_mask)
        # Occlude the composited layer with the actual photographed ridge/tree line.
        # The fade leaves a soft atmospheric edge instead of a hard pasted cutout.
        horizon_clear = np.clip((elev - skyline_elev + 0.018) / 0.080, 0.0, 1.0)
        star_mask *= horizon_clear
        # Preserve the full celestial sphere. Suppress only the low limb around
        # the taller trees, maintaining continuity over both poles and the seam.
        flank = np.clip((-directions[..., 2] - .12) / .32, 0., 1.)
        high = np.clip((elev-.13)/.37,0.,1.)
        star_mask *= np.maximum(flank, high)
        galaxy = np.power(np.clip(eso_rgb, 0.0, 1.0), 0.70)
        # Keep the real panorama underneath and add a restrained photographic sky
        # layer.  This makes the bright core legible without washing out the stars.
        base_rgb = np.clip(base_rgb + galaxy * star_mask[..., None] * 0.72, 0.0, 1.0)

        # The source horizon is real water and land.  Cool the lower view slightly
        # while leaving its texture and distant lights intact for fire reflections.
        lower = np.clip((-elev + 0.20) / 0.50, 0.0, 1.0)[..., None]
        base_rgb *= 1.0 - 0.10 * lower
        base_rgb[..., 2] += 0.018 * lower[..., 0]
        out[first:last,:, :3] = np.clip(base_rgb * 255.0 + 0.5, 0, 255).astype(np.uint8)
        out[first:last,:, 3] = 255
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(out.tobytes(order="C"))
    print(f"{output} {width}x{height} RGBA8")
    print(f"sources: {POLY_CREDIT}; {ESO_CREDIT}")
    if preview:
        Image.fromarray(out[..., :3], "RGB").resize((1200, 600), Image.Resampling.LANCZOS).save(preview, quality=92)
        print(f"preview {preview}")
        # A seated forward-view check is easier to judge than an equirectangular
        # strip.  It covers a 90 degree horizontal and vertical field of view.
        ph = pw = 1024
        yy, xx = np.mgrid[0:ph, 0:pw].astype(np.float32)
        tan_half = math.tan(math.radians(45.0))
        ray = np.stack(((xx + 0.5 - pw * 0.5) / (pw * 0.5) * tan_half,
                        -(yy + 0.5 - ph * 0.5) / (ph * 0.5) * tan_half,
                        -np.ones_like(xx)), axis=-1)
        ray /= np.linalg.norm(ray, axis=-1, keepdims=True)
        forward = sample_equirect(out[..., :3], ray).astype(np.uint8)
        perspective_path = preview.with_name(preview.stem + "-forward.jpg")
        Image.fromarray(forward, "RGB").save(perspective_path, quality=94, subsampling=0)
        print(f"perspective {perspective_path} fov=90deg")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--source", type=Path, default=Path("../.qa/horizon144/lakeside_night.jpg"))
    parser.add_argument("--milky-way", type=Path, default=Path("../.qa/sky142/eso0932a.jpg"))
    parser.add_argument("--output", type=Path, default=Path(__file__).with_name("horizon144.rgba"))
    parser.add_argument("--preview", type=Path, default=Path("../.qa/horizon144/horizon144-preview.jpg"))
    parser.add_argument("--width", type=int, default=6000)
    parser.add_argument("--height", type=int, default=3000)
    args = parser.parse_args()
    bake(args.source, args.milky_way, args.output, args.width, args.height, args.preview)


if __name__ == "__main__":
    main()
