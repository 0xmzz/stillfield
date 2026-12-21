import numpy as np, json
from pathlib import Path
def readmesh(name):
    meta=json.loads(Path(name+'_2k.gltf').read_text())
    blob=Path(name+'.bin').read_bytes()
    def pull(idx):
        a=meta['accessors'][idx]
        b=meta['bufferViews'][a['bufferView']]
        n={'VEC3':3,'VEC2':2,'SCALAR':1}[a['type']]
        t={5123:'<u2',5125:'<u4',5126:'<f4'}[a['componentType']]
        return np.frombuffer(blob,t,a['count']*n,b.get('byteOffset',0)+a.get('byteOffset',0)).reshape(-1,n)
    pr=meta['meshes'][0]['primitives'][0]
    pos,uv,nrm=[pull(pr['attributes'][k]) for k in ['POSITION','TEXCOORD_0','NORMAL']]
    tri=pull(pr['indices']).reshape(-1,3)
    return pos,nrm,uv,tri
if __name__=='__main__':
    for file in sorted(Path('.').glob('*.gltf')):
        name=file.name[:-8]
        try:p,n,uv,t=readmesh(name)
        except Exception as e:print(e);continue
        print(name,len(t),p.min(0).round(2),p.max(0).round(2),np.percentile(p[:,1],[5,30,50,80,95]).round(2),n.mean(0).round(2))
        h=np.full((17,38),-100.)
        ix,iz=np.rint((p[:,(0,2)]-p[:,(0,2)].min(0))/np.ptp(p[:,(0,2)],axis=0)*[37,16]).astype(int).T
        np.maximum.at(h,(iz,ix),p[:,1])
        shades='.,:~-=+**#%M@'
        idx=np.clip(((h-p[:,1].min())*12/(p[:,1].max()-p[:,1].min())).astype(int),0,12)
        for j,row in enumerate(idx):
            print(''.join(shades[v] if h[j,i]>-50 else ' ' for i,v in enumerate(row)))
