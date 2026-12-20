"""Transcode CGHEVEN's Campfire 03 Loop flame grid to a compact runtime field.

This reader accepts only the artist's specific 200-frame, uncompressed,
half-float EmberGen export. The archive digest pins the input. It deliberately
does not try to parse arbitrary VDBs. No third-party VDB runtime on Quest.
"""
from pathlib import Path
import struct
import hashlib
import sys
import zipfile
import numpy as np
from scipy.ndimage import zoom

HERE = Path(__file__).resolve().parent
DIGEST = 'da121787f48467b6dc66220a4dee3657131e092942a0c89771b8ab287685fdd3'
SIDE = (80, 88, 120)
TILE = (56, 60, 84)
LOW = np.array([24, 20, 0])
BLOCK = np.dtype([('mask', 'u1', 64), ('format', 'u1'), ('sample', '<f2', 512)])


def flame(frame):
    name = frame.index(b'flames')-4
    b = frame[name:]
    if b[4:10] != b'flames' or b'Tree_float_5_4_3_HalfFloat' not in b[:64]:
        raise ValueError('Expected the half-float flames grid')
    def prop(key,fmt):
        start = b.index(key)+len(key)
        kind_len = struct.unpack_from('<I', b, start)[0]
        return struct.unpack_from(fmt,b,start+8+kind_len)
    tree = b.index(b'AffineMap')+9+16*8
    if struct.unpack_from('<7I', b, tree) != (1,0,0,1,0,0,0):
        raise ValueError('Unsupported root layout')
    def children(start, count):
        bits = np.frombuffer(b,dtype='u1',count=count//8,offset=start)
        return np.flatnonzero(np.unpackbits(bits,bitorder='little'))
    # The archive has a single root child, always at the origin. Both
    # internal levels store two masks and an uncompressed table of half tiles.
    node = tree+28
    if not np.array_equal(children(node,32**3),[0]):
        raise ValueError('Unexpected upper node')
    lower = node+2*(32**3//8)+1+2*32**3
    keys = children(lower,16**3)
    leaves = lower+2*(16**3//8)+1+2*16**3
    masks = np.frombuffer(b,dtype='u1',offset=leaves,count=64*len(keys)).reshape(-1,64)
    values = np.frombuffer(b,dtype=BLOCK,offset=leaves+masks.size)
    if not np.array_equal(values['mask'],masks) or not np.all(values['format']==6):
        raise ValueError('Unexpected leaf storage')
    k, j = np.nonzero(np.unpackbits(masks,axis=1,bitorder='little'))
    if len(j)!=prop(b'file_voxel_count','<q')[0]:
        raise ValueError('VDB active count differs')
    xyz = np.column_stack(np.unravel_index(keys[k],(16,16,16)))*8
    xyz += np.column_stack(np.unravel_index(j,(8,8,8)))
    if not (np.array_equal(xyz.min(axis=0),prop(b'file_bbox_min','<3i')) and
            np.array_equal(xyz.max(axis=0),prop(b'file_bbox_max','<3i'))):
        raise ValueError('VDB bounds differ')
    xyz -= LOW
    if (xyz<0).any() or (xyz>=SIDE).any():
        raise ValueError('Flame outside the cropped box')
    # Square-root transfer allocates precision to the thin outer reaction zone.
    v = values['sample'][k,j].astype(np.float32)
    if not np.isfinite(v).all() or v.min()<0:
        raise ValueError('Bad flame samples')
    out = np.zeros(SIDE,'u1')
    out[tuple(xyz.T)] = np.rint(255*np.sqrt(np.minimum(v/1.45,1))).astype('u1')
    # Match the spacing of the live simulation. A black one-cell guard
    # prevents trilinear filtering from crossing an atlas tile boundary.
    small = zoom(out, np.divide(TILE,SIDE), order=1, mode="nearest",grid_mode=True)
    for axis in range(3):
        q = small.swapaxes(0,axis)
        q[0] = 0
        q[-1] = 0
    return small.transpose(2,1,0).copy()


def encode(frame):
    # Rows are run-length packed from their first to last occupied cell.
    rows = frame.reshape(-1,TILE[0])
    occupied = rows!=0
    start = occupied.argmax(axis=1)
    end = TILE[0]-occupied[:,::-1].argmax(axis=1)
    stream = bytearray()
    for r in np.flatnonzero(occupied.any(axis=1)):
        lo,hi = start[r],end[r]
        stream.extend(struct.pack('<HBB',r,lo,hi-lo))
        stream.extend(rows[r,lo:hi].tobytes())
    return stream


def build(path):
    if hashlib.sha256(path.read_bytes()).hexdigest()!=DIGEST:
        raise ValueError('Use the credited CampFire_03_Loop_VDB.zip')
    offsets = [0]
    body = bytearray()
    with zipfile.ZipFile(path) as archive:
        # The wrap crosses almost two ordinary frames of motion. Ease both
        # boundary samples by a fifth to avoid a speed bump every eight seconds.
        head = flame(archive.read('CampFire_03_Loop_VDB/CampFire_03_Loop_VDB_000.vdb')).astype(np.uint16)
        tail = flame(archive.read('CampFire_03_Loop_VDB/CampFire_03_Loop_VDB_199.vdb')).astype(np.uint16)
        for i in range(200):
            grid = flame(archive.read(f'CampFire_03_Loop_VDB/CampFire_03_Loop_VDB_{i:03}.vdb'))
            if i==0:
                grid = ((4*head+tail+2)//5).astype(np.uint8)
                first = grid.astype(np.int16)
            elif i==199:
                grid = ((4*tail+head+2)//5).astype(np.uint8)
            if i%50==0:
                layer = grid.astype(np.float32).sum(axis=(1,2))
                print(i, 'power', int(grid.sum()), 'peak z', layer.argmax(),
                      'height percentiles', np.searchsorted(layer.cumsum(),layer.sum()*np.array([.1,.5,.9,.99])))
            body.extend(encode(grid))
            offsets.append(len(body))
    print('loop seam relative energy',float(abs(first-grid).sum()/first.sum()))
    baked = struct.pack('<201I',*offsets)+body
    (HERE/'camp-motion.bin').write_bytes(baked)
    print(len(baked),hashlib.sha256(baked).hexdigest())


if __name__ == '__main__':
    build(Path(sys.argv[1]))
