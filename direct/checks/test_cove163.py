"""Bounds and frame ordering for the wet shelf and travelling shower."""
from pathlib import Path
import math
import re

ROOT = Path(__file__).resolve().parents[1]
SWELL = (ROOT / 'swell.h').read_text(encoding="utf-8-sig")
RAIN = (ROOT / 'rain163.h').read_text(encoding="utf-8-sig")


def test_shelf_samples_do_not_move_with_the_camera():
    rays, rings = map(int, re.search(r"rays=(\d+),rings=(\d+)", SWELL).groups())
    assert rays*rings < 65535
    assert "i<64?1.64f+.079f*i:6.696f*std::exp(.0535f*(i-64))" in SWELL
    r = [1.64 + .079*i if i<64 else 6.696*math.exp(.0535*(i-64)) for i in range(rings)]
    assert r[-1] > 178 and r[-1]<205
    assert all(a<b for a,b in zip(r,r[1:]))
    assert max(b-a for a,b in zip(r,r[1:]) if a<6.4) < .081
    assert "eyePos" not in SWELL.split("void main(){",1)[1].split("constexpr const char* SPRAY_FS",1)[0]


def test_rain_has_a_world_path_and_stays_out_at_sea():
    assert "gl_InstanceID" in RAIN
    trajectory=RAIN.split("uint id=uint(gl_InstanceID)",1)[1].split("vec3 rel=p-",1)[0]
    for name in ("eyePos","eyeQuat","gl_FragCoord","breath","fire"):
        assert name not in trajectory
    assert "fract(seed-velocity*seconds/rangeY)" in trajectory
    assert "6.9+f*(12.+11.*f)" in trajectory and "2.24-depth" in trajectory
    for i in range(101):
        f=i/100
        depth=6.9+f*(12.+11.*f)
        assert 2.24-depth+.092*.83 < -4.5
        for strength in (0.,.5,1.):
            velocity=5.1+2.55*strength
            height=2.2+depth*.39
            y=lambda t:height*((.55-velocity*t/height)%1)-.83
            assert abs((y(0.)-y(1/72))*72-velocity)<1.e-5


def test_spray_and_rain_respect_the_opaque_depth_pass():
    parts=["ledge.draw(s,e", "glDrawElements(GL_TRIANGLE_STRIP", "glDrawArrays(GL_POINTS",
           "rain.draw(s,e", "glInvalidateFramebuffer("]
    positions=[SWELL.index(x) for x in parts]
    assert positions==sorted(positions)
    assert 'front.roller[2]>.01f' in SWELL
    assert SWELL.index("glDepthMask(GL_FALSE)")<positions[2]<SWELL.rindex("glDepthMask(GL_TRUE)")
    assert RAIN.index("glDepthMask(GL_FALSE)")<RAIN.index("glDrawArraysInstanced")<RAIN.index("glDepthMask(GL_TRUE)")
    assert 'gl_Position=vec4(clip,z-.036,z);' in RAIN and 'return vec4(clip,z-.036,z);' in SWELL
    assert "glDisable(GL_DEPTH_TEST)" not in RAIN
