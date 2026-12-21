"""The cliff mesh, 3D rock ranges and a single style preference."""
import hashlib
from pathlib import Path
import struct
import numpy as np

DIRECT = Path(__file__).resolve().parents[1]

def test_tide_layout_and_ranges():
    data = (DIRECT / "tide164.bin").read_bytes()
    assert hashlib.sha256(data).hexdigest() in (DIRECT / "assets.sha256").read_text()
    offset = 1024*1024*4
    atlas = np.frombuffer(data[:offset], "u1").reshape(1024, 1024, 4)
    for channel in range(3):
        assert atlas[:,:,channel].std() > 12
    assert atlas[512, 512, 3] == 0 and atlas[512,:,3].max() > 170
    nv, ni = struct.unpack_from("<II", data, offset)
    assert 0 < nv < 65535 and ni % 3 == 0
    vertices = np.frombuffer(data, "<f4", nv * 8, offset+8).reshape(nv, 8)
    indices = np.frombuffer(data, "<u2", offset=offset+8+32*nv)
    assert len(indices) == ni and indices.max() == nv-1
    assert np.isfinite(vertices).all()
    ranges = np.hypot(vertices[:,0],vertices[:,2])
    for layer, expected in enumerate((510,254,114)):
        band = vertices[:,6] == layer/2
        assert np.all((ranges[band]>.70*expected)&(ranges[band]<1.35*expected))
        assert np.min(vertices[band,1])<0<np.max(vertices[band,1])
    # No triangle joins independent ranges across the water.
    assert (np.ptp(vertices[indices,6].reshape(-1,3),axis=1)==0).all()

def test_style_is_not_a_journey():
    java = (DIRECT / "LakeActivity.java").read_text(encoding="utf-8")
    assert 'getBoolean("emberTide",true)' in java
    assert 'putBoolean("emberTide",emberTide)' in java
    choice = java.split("private void chooseWorld(int choice){")[1].split("boolean wasCamp")[0]
    assert "choice=CAMP;" in choice and "emberTideXR(emberTide);" in choice
    assert "save();" in choice and "return;" in choice
    for reset in ("worldXR(", "engine.", "clearCorrections(", "songs.", "stopSetFilm(", "endWatch("):
        assert reset not in choice
    bridge = (DIRECT / "bridge.cpp").read_text(encoding="utf-8")
    setter = bridge.split("METHOD(void, emberTideXR)")[1].split("METHOD(")[0]
    assert "visualLock" in setter and "state.emberTide =" in setter
    assert "journey." not in setter and setter.count("state.")==2
