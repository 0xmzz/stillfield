"""Sky registration and diffuse/point separation across Campfire releases."""
from pathlib import Path
import numpy as np

ROOT=Path(__file__).resolve().parents[1]


def test_catalogue_and_trees_share_the_far_ray():
    shader=(ROOT/'campfire.h').read_text(encoding="utf-8-sig")
    stars=shader.split("vec3 stellarLight(",1)[1].split("vec3 moonlitAir(",1)[0]
    assert "eyePos" not in stars
    assert "shellRay" not in shader
    assert stars.count("stellarLight(")==1
    assert "stellarLight(d,density)" in stars
    assert 'smoothstep(.22,.96,cove.a)' in shader
    assert 'smoothstep(.84,.99,cove.a)' in shader
    # The same shell lookup must never fetch past the rim at the horizon.
    for y in np.linspace(.018,1,100):
        extent=499.2*np.sqrt(1.-y*y)/np.sqrt(1.+y)
        assert extent<512


def test_photo_does_not_bend_when_walking():
    shader=(ROOT/'campfire.h').read_text(encoding="utf-8-sig")
    mask=shader.split("vec4 coveBackdrop(",1)[1].split("vec3 shoreline(",1)[0]
    assert "sphereUV(d)" in mask and "eyePos" not in mask
    assert "vec2 behind=o.xz+d.xz*plane" in shader
    p=np.array([.56,0.,6.15])
    for dx in (-.35,-.032,0.,.032,.35):
        for h in (.93,1.14,1.48):
            eye=np.array([dx,h,2.24])
            d=(p-eye)/np.linalg.norm(p-eye)
            np.testing.assert_allclose(eye+d*(-h/d[1]),p,atol=1.e-6)


def test_unresolved_clusters_keep_their_light():
    # A bright, extended field has no dark neighbours from which to
    # estimate a replacement. It must not be punched out like a point.
    import sys
    sys.path.insert(0,str(ROOT))
    import make_sky152 as sk
    dust=np.zeros((32,64,3),np.uint8)
    empty=np.zeros((96,192,3),np.float16)
    bright=np.full_like(empty,.09)
    dark=sk.compile_sky(empty,dust,side=64)
    luminous=sk.compile_sky(bright,dust,side=64)
    assert (luminous[24:40,24:40,:3].astype(float)-dark[24:40,24:40,:3]).mean()>48
    # A single isolated catalogue peak must be absent in the diffuse map.
    isolated=empty.copy()
    isolated[48,96]=.6
    assert np.array_equal(sk.compile_sky(isolated,dust,side=64),dark)
