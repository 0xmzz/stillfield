"""Cross-check the packaged ocean recording, native timing and foam channels."""
from pathlib import Path
import re
import numpy as np
from scipy import ndimage, signal

HERE = Path(__file__).resolve().parents[1]


def test_breaks_match_recording():
    pcm = np.fromfile(HERE / 'surf154.pcm', '<i2').astype(float).reshape(-1, 2) / 32768
    assert pcm.shape == (64 * 24000, 2)
    assert np.abs(pcm[0] - pcm[-1]).max() < .025
    assert .01 < pcm.std() < .20 and np.abs(pcm).max() < .99
    assert (pcm[:, 0] - pcm[:, 1]).std() > .001
    db = 10 * np.log10(1.e-10 + (pcm * pcm).reshape(3200, -1).mean(axis=1))
    envelope = ndimage.gaussian_filter1d(db, 5, mode='wrap')
    peaks = signal.find_peaks(envelope, prominence=4, distance=165)[0] / 50
    table = (HERE / 'shore_break.h').read_text(encoding='utf-8').split('hits[]={')[1].split('};')[0]
    anchors = [float(t) for t in re.findall(r'\{([0-9.]+)f,', table)]
    assert len(anchors) == len(peaks) == 10
    np.testing.assert_allclose(anchors, peaks, atol=.021, rtol=0)


def test_foam_tile():
    tile = np.fromfile(HERE / 'spindrift154.bin', 'u1').reshape(512, 512, 4)
    for channel in tile.transpose(2, 0, 1):
        assert np.ptp(channel) > 90
        assert np.mean(np.abs(channel[0].astype(float) - channel[-1])) < 45
        assert np.mean(np.abs(channel[:, 0].astype(float) - channel[:, -1])) < 45
