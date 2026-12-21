"""Build the ASTC material array used by the Coast 156 shoreline.

The source is eight RGBA layers in maps.raw. Layers are paired per scan
(albedo/occlusion followed by normal/roughness). Each mip level stores all
eight layers consecutively, matching glCompressedTexSubImage3D.
"""
from pathlib import Path
import hashlib
import sys

import numpy as np

SIZE = 1536
LAYERS = 8
LEVELS = 11
BLOCK = 4
RAW_NAME = "maps.raw"
OUT_NAME = "rock156.bin"


def mip_chain(source: np.ndarray):
    current = source
    yield current
    for _ in range(1, LEVELS):
        # All dimensions in this chain are even until the final 1x1 level.
        height, width = current.shape[1:3]
        new_height, new_width = max(1, height // 2), max(1, width // 2)
        cropped = current[:, :new_height * 2, :new_width * 2].astype(np.uint16)
        current = (
            cropped[:, 0::2, 0::2]
            + cropped[:, 1::2, 0::2]
            + cropped[:, 0::2, 1::2]
            + cropped[:, 1::2, 1::2]
            + 2
        ) // 4
        current = current.astype(np.uint8)
        yield current


def expected_size() -> int:
    total = 0
    width = height = SIZE
    for _ in range(LEVELS):
        total += ((width + BLOCK - 1) // BLOCK) * ((height + BLOCK - 1) // BLOCK) * 16 * LAYERS
        width = max(1, width // 2)
        height = max(1, height // 2)
    return total


def build(source_path: Path, output_path: Path) -> str:
    from astc_encoder import ASTCConfig, ASTCContext, ASTCImage, ASTCProfile, ASTCSwizzle, ASTCType
    source = np.fromfile(source_path, dtype=np.uint8)
    expected = SIZE * SIZE * LAYERS * 4
    if source.size != expected:
        raise ValueError(f"{source_path} is {source.size} bytes, expected {expected}")
    source = source.reshape(LAYERS, SIZE, SIZE, 4)
    context = ASTCContext(ASTCConfig(ASTCProfile.LDR, BLOCK, BLOCK, quality=8), threads=4)
    swizzle = ASTCSwizzle.from_str("RGBA")
    with output_path.open("wb") as stream:
        for level, mip in enumerate(mip_chain(source)):
            height, width = mip.shape[1:3]
            for layer in mip:
                encoded = context.compress(
                    ASTCImage(ASTCType.U8, width, height, data=layer.tobytes()), swizzle
                )
                stream.write(encoded)
            print(f"level {level}: {width}x{height} x {LAYERS}", flush=True)
    if output_path.stat().st_size != expected_size():
        raise RuntimeError(f"encoded size {output_path.stat().st_size} does not match {expected_size()}")
    return hashlib.sha256(output_path.read_bytes()).hexdigest()


if __name__ == "__main__":
    root = Path(__file__).resolve().parent
    source_name = Path(sys.argv[1]) if len(sys.argv) > 1 else root.parent / "prototypes/coast156/maps.raw"
    output_name = Path(sys.argv[2]) if len(sys.argv) > 2 else root / OUT_NAME
    print(output_name.stat().st_size if output_name.exists() else "writing", build(source_name, output_name))
