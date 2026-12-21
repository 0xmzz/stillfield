from pathlib import Path
import numpy as np
from scipy import ndimage

here = Path(__file__).resolve().parent
src = here.parent / "prototypes/coast156"


def shingle(vertices, faces):
    """Reuse complete outcrops above a cut through the original coastal scan.

    Connectivity is welded only for finding islands. The authored normals,
    UV seams, tangent frames and materials remain intact in the exported mesh.
    """
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    stone = faces[(vertices[faces[:, 0], 12] == 0) &
                  (vertices[faces, 1].max(axis=1) > .27)]
    _, weld = np.unique(vertices[:, :3].round(4), axis=0, return_inverse=True)
    links = weld[stone]
    n = int(links.max()) + 1
    graph = coo_matrix((np.ones(links.size),(links.ravel(),np.roll(links,1,1).ravel())),shape=(n,n))
    labels = connected_components(graph,directed=False)[1][links[:,0]]
    pieces = []
    for label in np.unique(labels):
        selection = stone[labels == label]
        if len(selection) < 70: continue
        idx, tris = np.unique(selection.ravel(),return_inverse=True)
        rock = vertices[idx].copy()
        centre = (rock[:,:3].max(0)+rock[:,:3].min(0))*.5
        centre[1] = .284
        rock[:,:3] -= centre
        rock[:,:3] /= np.ptp(rock[:,[0,2]],axis=0).max()
        pieces.append((rock,tris.reshape(-1,3)))
    pieces.sort(key=lambda p: len(p[1]))
    if len(pieces)!=5: raise ValueError('Unexpected shore scan topology')
    # Groups follow dry seams and the back of the spit. Leave the central
    # sightline across the fire and the open-water wash unobstructed.
    placements=[
        (2,1.93,-.42,.39,.62),(1,1.67,-.39,.145,-.31),(0,1.92,-.13,.23,.7),
        (0,1.34,-1.47,.26,-.92),(2,1.54,-1.38,.13,2.1),
        (1,-1.69,.67,.26,-.7),(0,-1.98,.83,.44,.44),(2,-1.61,.91,.15,1.13),
        (2,-2.36,2.62,.49,1.29),(1,-2.03,2.83,.21,-.8),
        (3,3.54,1.21,1.52,-1.14),(1,3.12,1.73,.46,1.84),
        (4,-1.46,5.29,1.34,-.16),(0,-.96,4.87,.45,1.78),
        (2,-.68,5.06,.39,-2.2),(3,2.51,5.64,1.87,1.5),
        (2,2.22,4.89,.51,2.11),(0,1.84,4.57,.54,-.74),
        (1,1.53,4.67,.24,.14),(0,.31,5.44,.74,2.7)]
    blocks, groups, offset = [vertices],[faces],len(vertices)
    for k,x,z,size,angle in placements:
        piece,tri=pieces[k]
        piece=piece.copy()
        c,s=np.cos(angle),np.sin(angle)
        for column in (0,3,8):
            xz=piece[:,[column,column+2]]
            piece[:,[column,column+2]]=xz @ np.array([[c,-s],[s,c]])
        piece[:,:3]*=size
        piece[:,:3]+=[x,-.002,z]
        blocks.append(piece)
        groups.append(tri+offset)
        offset+=len(piece)
    return np.vstack(blocks).astype('<f4'),np.vstack(groups)


def pack():
    # Keep elevation and the signed distance from the mean waterline. The
    # last two channels point toward dry rock, even next to a vertical face.
    raw = np.fromfile(src / "contact.raw", "u1").reshape(1024, 1024)
    land = raw >= 123
    signed = (ndimage.distance_transform_edt(~land) - ndimage.distance_transform_edt(land)) * (48 / 1024)
    dz, dx = np.gradient(ndimage.gaussian_filter(signed, 1.2))
    n = np.hypot(dx, dz).clip(min=.001)
    data = np.stack([raw, (signed+1)*63.75, (1-dx/n)*127.5, (1-dz/n)*127.5], axis=2)
    data.round().clip(0,255).astype("u1").tofile(here / "reef156.bin")
    # Remove deep scan skirts. The nearby shelf is protected by the dry
    # sand test, while distant headlands need to reach below the troughs.
    mesh = (src / "cove.mesh").read_bytes()
    nv, ni = map(int, np.frombuffer(mesh, "<u4", 2))
    v = np.frombuffer(mesh, "<f4", nv*13, 8).reshape(-1,13)
    triangles = np.frombuffer(mesh, "<u4", ni, 8 + nv*52).reshape(-1,3)
    r = np.linalg.norm(v[:,(0,2)],axis=1)
    floor = -.54 - np.clip((r-5)/14,0,1)*1.12
    triangles = triangles[((v[:,1]-floor)[triangles] >= 0).any(1)]
    v,triangles=shingle(v,triangles)
    used, remap = np.unique(triangles.ravel(), return_inverse=True)
    if len(used) >= 65535:
        raise ValueError("Coast must fit the 16-bit index buffer")
    with (here / "coast156.bin").open("wb") as target:
        np.array([len(used),remap.size], "<u4").tofile(target)
        v[used].tofile(target)
        remap.astype("<u2").tofile(target)


if __name__ == "__main__":
    pack()
