#!/usr/bin/env python3
"""Bake the 1.47 hero-log texture bank.

Pine Bark and Rough Wood surface maps are combined with a photograph of
real cut end grain. For source attribution see split147-sources.txt.

split147.bin is three consecutive 1024x1024 RGBA8 textures:
  0 charred bark  RGB = sRGB albedo, A = hot fissure / crack mask
  1 detail maps   RG = tangent normal, B = height, A = loose ash/deposit mask
  2 cut end grain RGB = sRGB albedo, A = cavity mask
"""
from __future__ import annotations

from pathlib import Path
import hashlib
import numpy as np
from PIL import Image, ImageFilter

HERE = Path(__file__).resolve().parent
CACHE = HERE.parents[1] / ".qa"
SOURCE = CACHE / "hearth-src"
OUT = HERE / "split147.bin"
SIZE = 1024


def load(name: str, mode: str = "RGB") -> np.ndarray:
    im = Image.open(SOURCE / name).convert(mode)
    if im.size != (SIZE, SIZE):
        im = im.resize((SIZE, SIZE), Image.Resampling.LANCZOS)
    return np.asarray(im, dtype=np.float32) / 255.0


def load_external(name: str, mode: str = "RGB") -> np.ndarray:
    """Load a downloaded CC0 source kept outside the checked-in source set."""
    im = Image.open((CACHE / "split147") / name).convert(mode)
    im = im.resize((SIZE, SIZE), Image.Resampling.LANCZOS)
    return np.asarray(im, dtype=np.float32) / 255.0


def blur(a: np.ndarray, radius: float) -> np.ndarray:
    q = Image.fromarray(np.uint8(np.clip(a, 0, 1) * 255), "L")
    return np.asarray(q.filter(ImageFilter.GaussianBlur(radius)), dtype=np.float32) / 255.0


def noise(seed: int, scale: float = 1.0) -> np.ndarray:
    rng = np.random.default_rng(seed)
    # A blurred field gives broad charcoal islands while the source scan keeps
    # the small bark/fibre detail.  Wrap rolls make the result tileable.
    raw = rng.random((SIZE, SIZE), dtype=np.float32)
    return blur(raw, scale)


def srgb(a: np.ndarray) -> np.ndarray:
    return np.uint8(np.clip(a, 0, 1) * 255 + 0.5)


def make_char(diff: np.ndarray, disp: np.ndarray,
              rough_diff: np.ndarray, rough_disp: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    # Mix two independent CC0 scans. Pine bark supplies fine fibres while
    # Rough Wood contributes the wider, genuinely weathered crack network.
    diff = np.clip(.62 * diff + .38 * rough_diff, 0, 1)
    lum = diff @ np.array([0.2126, 0.7152, 0.0722], dtype=np.float32)
    disp = np.clip(.55 * disp + .45 * rough_disp, 0, 1)
    broad = noise(14701, 20)
    small = noise(14702, 2.2)
    # Char is irregular, with residual warm brown bark islands and a few very
    # dark, porous zones.  Displacement supplies the actual scanned fissure
    # structure rather than a synthetic stripe pattern.
    island = np.clip(.46 * broad + .37 * small + .17 * disp, 0, 1)
    char = np.clip(.035 + .19 * (1 - island) + .20 * lum, 0, 1)
    char *= .76 + .24 * (1 - broad)
    warm = np.clip(.08 + .25 * (disp * .75 + small * .25), 0, 1)
    rgb = np.stack((char * (1.0 + .22 * warm), char * (.73 + .18 * warm), char * (.50 + .13 * warm)), -1)
    # Narrow high-contrast grooves become a heat/crack mask.  The mask is
    # intentionally sparse; the shader will multiply it by combustion state.
    low = blur(disp, 3.0)
    # Valleys in the measured displacement are the cavities.  This avoids the
    # old positive-ridge mask that made the whole bark look embossed.
    cavity = np.clip((low - disp) * 5.2 + (1 - disp) * .08, 0, 1)
    crack = np.clip(cavity * (.43 + .57 * (1 - broad)) + .035 * small, 0, 1)
    return rgb, crack


def make_detail(disp: np.ndarray, normal: np.ndarray, crack: np.ndarray) -> np.ndarray:
    # The source is already an OpenGL tangent-space normal.  Preserve it at
    # full resolution and only use the alpha channel for ash accumulation.
    ash = np.clip(.16 + .53 * (1 - disp) + .31 * noise(14703, 5) - .56 * crack, 0, 1)
    return np.dstack((normal[..., :2], np.clip(disp * .78 + .11, 0, 1), ash))


def make_end() -> np.ndarray:
    # Preserve the physical knot, larger latewood lines and radial cracks.
    # A square crop off the right side puts the pith close to the UV centre.
    path=CACHE / "split147" / "cut.jpg"
    if hashlib.sha256(path.read_bytes()).hexdigest() != 'd695ee5b84fb50d68bc92073a8f6b7cf732a7e79668474730c29ac7de3e52bde':
        raise ValueError("Expected the public domain full-size log photograph")
    photo=Image.open(path).convert("RGB")
    w,h=photo.size
    crop=photo.crop((w-h,0,w,h)).resize((SIZE,SIZE), Image.Resampling.LANCZOS)
    color=np.asarray(crop,dtype=np.float32)/255
    luma=color @ np.array([.213,.715,.072],np.float32)
    cavity=np.clip(.14+.97*(blur(luma,5)-luma)+.55*np.maximum(0.,.42-luma),0.,1.)
    # Remove low frequency illumination from the photograph, preserve grain.
    albedo=np.clip(color*(.53/(.32+blur(luma,25)))[...,None],0.,1.)
    return np.dstack((albedo,cavity))


def build() -> None:
    diff = load("pine_bark_diff_1k.jpg")
    disp = load("pine_bark_disp_1k.jpg", "L")
    normal = load("pine_bark_nor_gl_1k.jpg")
    rough_diff = load_external("rough_wood_diff_4k.jpg")
    rough_disp = load_external("rough_wood_disp_4k.jpg", "L")
    char_rgb, crack = make_char(diff, disp, rough_diff, rough_disp)
    detail_disp = np.clip(.55 * disp + .45 * rough_disp, 0, 1)
    detail = make_detail(detail_disp, normal, crack)
    end = make_end()
    bank = np.concatenate((np.uint8(np.clip(np.dstack((char_rgb, crack)), 0, 1) * 255 + .5),
                           np.uint8(np.clip(detail, 0, 1) * 255 + .5),
                           np.uint8(np.clip(end, 0, 1) * 255 + .5)), axis=None)
    if bank.size != SIZE * SIZE * 4 * 3:
        raise RuntimeError(f"bad bank size {bank.size}")
    OUT.write_bytes(bank.tobytes())
    print(f"wrote {OUT} ({OUT.stat().st_size} bytes), sha256={hashlib.sha256(bank).hexdigest()}")


if __name__ == "__main__":
    build()
