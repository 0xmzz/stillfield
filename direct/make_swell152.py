#!/usr/bin/env python3
"""Bake the animated swell and whitecap tile for the 1.52 shore renderer.

This is a small, loopable Tessendorf-style deep-water spectrum.  The tile is
deliberately generated offline because a Quest can cheaply sample the result
while avoiding a large FFT or a simulated fluid volume during a session.

The output is ``(time, z, x, RGBA)`` RGBA8, 128 frames at 8 Hz.  A 16 second
loop is represented by 128 samples in the half-open interval ``[0, 16)``.  R
stores height in metres, G and B store the x and z height derivatives, and A
stores breaking whitecap coverage with short, advected foam trails.
"""
from __future__ import annotations

import argparse
import hashlib
from pathlib import Path

import numpy as np

SIZE = 256
FRAMES = 128
FPS = 8
PERIOD = FRAMES / FPS
WORLD_SIZE = 48.0
GRAVITY = 9.81
SEED = 152
HEIGHT_SCALE = 1.35
SLOPE_SCALE = 2.0


def _spectrum(n: int = SIZE) -> tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
    """Return kx, kz, h0 and integer loop frequencies.

    The wind points toward positive z, which is the shore direction in the
    Campfire world.  Two broad directional lobes represent the dominant swell
    and a cross-sea.  A small high-frequency tail supplies changing detail
    without making a Quest-scale horizon shimmer.
    """
    rng = np.random.default_rng(SEED)
    kx1 = 2.0 * np.pi * np.fft.fftfreq(n, d=WORLD_SIZE / n)
    kz1 = 2.0 * np.pi * np.fft.fftfreq(n, d=WORLD_SIZE / n)
    kx, kz = np.meshgrid(kx1, kz1)
    k = np.hypot(kx, kz)
    safe = np.maximum(k, 1.0e-5)
    ux, uz = kx / safe, kz / safe

    def lobe(kpeak: float, width: float, direction: tuple[float, float], weight: float) -> np.ndarray:
        # A smooth radial peak is less brittle than an unbounded Phillips k^-4
        # tail and makes the horizon stable after trilinear texture filtering.
        radial = np.exp(-0.5 * ((k - kpeak) / (width * kpeak)) ** 2)
        align = np.maximum(ux * direction[0] + uz * direction[1], 0.0)
        directional = 0.005 + 0.995 * align**(14 if kpeak<1.6 else 5)
        return weight * radial * directional

    # Six-to-eight metre wind swell, a longer background swell, and a smaller
    # oblique sea.  Positive z remains the dominant energy direction.
    power = (
        lobe(2.0 * np.pi / 7.4, 0.35, (0.08, 0.997), 1.00)
        + lobe(2.0 * np.pi / 13.5, 0.34, (-0.23, 0.973), 1.21)
        + lobe(2.0 * np.pi / 2.65, 0.54, (0.48, 0.877), 0.021)
    )
    # Suppress the DC term and wavelengths too small to survive the Quest
    # horizon footprint.  The capillary remainder is retained through the
    # analytic derivatives and gives foam edges something to break against.
    power *= np.exp(-0.055 * (k * 1.0) ** 2)
    power[k == 0] = 0.0

    h0 = (rng.standard_normal((n, n)) + 1j * rng.standard_normal((n, n)))
    h0 *= np.sqrt(np.maximum(power, 0.0) * 0.5)
    # Quantise the temporal dispersion to integer cycles over the loop.  This
    # preserves a physically ordered deep-water speed while making frame 128
    # exactly frame 0 for a seamless repeated animation.
    omega = np.sqrt(GRAVITY * safe)
    cycles = np.rint(omega * PERIOD / (2.0 * np.pi)).astype(np.int32)
    cycles = np.clip(cycles, 1, 96)
    cycles[k == 0] = 0
    return kx, kz, h0, cycles


def _height_and_slopes(h0: np.ndarray, kx: np.ndarray, kz: np.ndarray, cycles: np.ndarray, frame: int) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    phase = 2.0 * np.pi * cycles * (frame / FRAMES)
    # For ifft's exp(+i k.x), exp(-i omega t) travels along k.
    # Negative FFT indices are taken modulo size, including zero.
    analytic = h0 * np.exp(-1j * phase)
    H = analytic + np.conj(np.roll(analytic[::-1, ::-1], (1, 1), axis=(0, 1)))
    h = np.fft.ifft2(H).real.astype(np.float32)
    dx = np.fft.ifft2(1j * kx * H).real.astype(np.float32)
    dz = np.fft.ifft2(1j * kz * H).real.astype(np.float32)
    return h, dx, dz


def bake(frames: int = FRAMES, size: int = SIZE) -> np.ndarray:
    """Return the complete loop as uint8 ``(T, Z, X, 4)``."""
    if frames != FRAMES or size != SIZE:
        raise ValueError(f"swell152 is fixed at {FRAMES}x{SIZE}x{SIZE}")
    kx, kz, h0, cycles = _spectrum(size)
    raw: list[tuple[np.ndarray, np.ndarray, np.ndarray]] = []
    for frame in range(frames):
        raw.append(_height_and_slopes(h0, kx, kz, cycles, frame))

    # Set significant wave height in the generated field, preserving the
    # relationship between height and analytic slope.  This yields a controlled
    # rough sea without pretending the headset knows the user's local wind.
    all_height = np.concatenate([r[0].ravel() for r in raw])
    scale = 0.145 / max(float(all_height.std()), 1.0e-6)
    raw = [(h * scale, dx * scale, dz * scale) for h, dx, dz in raw]

    result = np.empty((frames, size, size, 4), dtype=np.uint8)
    # The strongest convergence is where the surface bends under
    # a crest. White water forms on the leading slope. Advect previous
    # foam mostly along Z and prime one full cycle before exporting.
    injection = []
    for height, dx, dz in raw:
        lap = sum(np.roll(height,j,k)-height for k in (0,1) for j in (-1,1))
        compression = -lap/(WORLD_SIZE/SIZE)**2
        steep = np.hypot(dx,dz)
        edge = np.clip((compression-.37)/.71,0,1)
        front = np.clip(.46-dz*1.85,0,1)
        crest = np.clip((height-.100)/.150,0,1)
        injection.append(edge*front*crest*np.clip(.55+steep*2.,0,1))
    foam = np.zeros((size,size),dtype=np.float32)
    for k in range(frames*2):
        frame = k % frames
        height,dx,dz=raw[frame]
        advected = .78*np.roll(foam,1,axis=0)+.16*foam+.06*np.roll(foam,(1,1),axis=(0,1))
        foam = np.maximum(advected*.837,injection[frame])
        if k<frames: continue
        result[frame, :, :, 0] = np.rint(np.clip(0.5 + height / HEIGHT_SCALE, 0.0, 1.0) * 255.0).astype(np.uint8)
        result[frame, :, :, 1] = np.rint(np.clip(0.5 + dx / SLOPE_SCALE, 0.0, 1.0) * 255.0).astype(np.uint8)
        result[frame, :, :, 2] = np.rint(np.clip(0.5 + dz / SLOPE_SCALE, 0.0, 1.0) * 255.0).astype(np.uint8)
        result[frame, :, :, 3] = np.rint(foam * 255.0).astype(np.uint8)
    return result


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=Path(__file__).with_name("swell152.bin"))
    args = parser.parse_args()
    data = bake()
    args.output.write_bytes(data.tobytes(order="C"))
    h = (data[..., 0].astype(np.float32) / 255.0 - 0.5) * HEIGHT_SCALE
    foam = data[..., 3].astype(np.float32) / 255.0
    print(f"{args.output} shape={data.shape} sha256={hashlib.sha256(args.output.read_bytes()).hexdigest()}")
    print(f"height_std={h.std():.4f}m foam_mean={foam.mean():.4f} foam_coverage={(foam > .12).mean():.4f}")


if __name__ == "__main__":
    main()
