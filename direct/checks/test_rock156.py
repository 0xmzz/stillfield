"""Checks for the packed ASTC 4x4 coastal material array."""
from pathlib import Path
import hashlib
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import make_rock156


def test_packed_size_and_levels():
    packed = ROOT / "rock156.bin"
    assert packed.is_file()
    assert packed.stat().st_size == make_rock156.expected_size()
    width = height = make_rock156.SIZE
    offset = 0
    for _ in range(make_rock156.LEVELS):
        level = ((width + 3) // 4) * ((height + 3) // 4) * 16 * make_rock156.LAYERS
        offset += level
        width = max(1, width // 2)
        height = max(1, height // 2)
    assert offset == packed.stat().st_size


def test_packed_hash_is_recorded_and_astc_blocks_are_aligned():
    packed = ROOT / "rock156.bin"
    digest = hashlib.sha256(packed.read_bytes()).hexdigest()
    assert digest in (ROOT / "assets.sha256").read_text()
    assert packed.stat().st_size % 16 == 0
