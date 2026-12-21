from pathlib import Path
import numpy as np
import struct
import hashlib

ROOT=Path(__file__).resolve().parents[1]


def test_coast_mesh_and_shader_layout():
    raw=(ROOT/'coast156.bin').read_bytes()
    nv,ni=struct.unpack_from('<II',raw)
    assert 0 < nv < 65535 and 0 < ni < 250000 and ni%3==0
    assert len(raw)==8+nv*52+ni*2
    v=np.frombuffer(raw,'<f4',nv*13,8).reshape(nv,13)
    indices=np.frombuffer(raw,'<u2',ni,8+nv*52)
    assert np.isfinite(v).all()
    assert np.unique(indices).size==nv and indices.max()<nv
    assert set(v[:,12])=={0,2,4,6}
    assert (np.linalg.norm(v[:,[0,2]],axis=1)[v[:,1]>0] > 1.3).all()
    shader=(ROOT/'ledge156.h').read_text()
    assert 'count,GL_UNSIGNED_SHORT' in shader
    assert '1024,1024,GL_RGBA,GL_UNSIGNED_BYTE,sf156contact' in shader


def test_reef_signed_distance_and_direction():
    reef=np.fromfile(ROOT/'reef156.bin',np.uint8).reshape(1024,1024,4)
    land=reef[:,:,0]>=123
    d=reef[:,:,1].astype(float)/63.75-1
    assert np.all(d[land]<0) and np.all(d[~land]>0)
    # Look up the direction of dry land just off the waterline.
    near=(d>0)&(d<.3)
    assert near.sum()>3000
    dz,dx=np.gradient(d)
    m=reef[:,:,2:].astype(float)/127.5-1
    assert np.mean((m[:,:,0]*dx+m[:,:,1]*dz)[near]<0)>.93


def test_all_reef_assets_are_pinned_to_build():
    script=(ROOT/'assets.sha256').read_text()
    asm=(ROOT/'fire_tiles.S').read_text()
    for name in ['coast156.bin','rock156.bin','reef156.bin']:
        assert hashlib.sha256((ROOT/name).read_bytes()).hexdigest() in script
        assert '.incbin "'+name+'"' in asm
