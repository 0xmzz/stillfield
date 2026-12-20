"""Compile the Poly Haven pit, an irregular charcoal bed and local ground shadows.
Usage: python direct/make_pit144.py <pit glTF + jpg directory> <ground maps directory>
"""
from pathlib import Path
import json, sys, struct
from PIL import Image
import numpy as np
from scipy.ndimage import gaussian_filter,maximum_filter
from scipy.spatial import ConvexHull
out=Path(__file__).parent
src,mat=map(Path,sys.argv[1:3])
asset=json.loads((src/'stone_fire_pit_2k.gltf').read_text())
raw=(src/'stone_fire_pit.bin').read_bytes()
def get(i):
    a=asset['accessors'][i]
    b=asset['bufferViews'][a['bufferView']]
    return np.frombuffer(raw,'<f4' if a['componentType']==5126 else '<u2',
        b['byteLength']//(4 if a['componentType']==5126 else 2),b['byteOffset']).reshape(a['count'],-1).copy()
def norm(v):
    return v/np.maximum(np.linalg.norm(v,axis=-1,keepdims=True),1.e-9)
def smooth(t):
    x=np.clip(t,0,1)
    return x*x*(3-2*x)
rng=np.random.default_rng(43375)
p,n,uv,indices=map(get,range(4))
indices=indices.astype(np.uint32).reshape(-1,3)
# Rotate the lowest side towards the seat and bury the open perimeter in the soil.
yaw=.883
c,s=np.cos(yaw),np.sin(yaw)
rot=np.array([[c,0,s],[0,1,0],[-s,0,c]])
p=p@rot
n=n@rot
x,y,z=p.T
r=np.hypot(x,z)
k=.36+.55*smooth((y+.015)/.046)
rise=1.-.26*smooth((z-.225)/.378)
unique,inv=np.unique(p.round(4),axis=0,return_inverse=True)
edges=np.sort(inv[indices[:,[[0,1],[1,2],[0,2]]]].reshape(-1,2))
ed,num=np.unique(edges,axis=0,return_counts=True)
rim=np.isin(inv,ed[num==1].ravel())
x*=1.24
z*=1.21
y[:]=(.36*(y+.186)+.55*np.maximum(0,y))*rise
y[rim]=-.009
n=norm(n/np.stack((np.full_like(x,1.24),k*rise,np.full_like(z,1.21)),axis=-1))
vertices=[np.column_stack((p,n,uv,np.zeros((len(p),2)),np.ones(len(p)),np.zeros(len(p))))]
faces=[indices]
# Top-down heightfield, resampled from the actual triangles, for contact and shadows.
N=512
def project(a):
    return (a+1.6)*(N/3.2)-.5
height=np.zeros((N,N),np.float32)
for tri in p[indices]:
    a,b,d=project(tri[:,[0,2]])
    origin=a.copy()
    b-=a
    d-=a
    det=b[0]*d[1]-b[1]*d[0]
    if abs(det)<.001: continue
    l,t=np.floor(np.min([origin,origin+b,origin+d],0)).astype(int)
    h,f=np.ceil(np.max([origin,origin+b,origin+d],0)).astype(int)
    dz,dx=np.mgrid[t:f+1,l:h+1]-origin[::-1,None,None]
    u=(dx*d[1]-dz*d[0])/det
    v=(dz*b[0]-dx*b[1])/det
    H=tri[0,1]+u*(tri[1,1]-tri[0,1])+v*(tri[2,1]-tri[0,1])
    patch=height[t:f+1,l:h+1]
    np.maximum(patch,np.where((u>=0)&(v>=0)&(u+v<=1),H,0),out=patch)
# A broad fire is a soft source; sample the changing emitting area instead of
# drawing concentric light bands. Alpha in the ground map is independent of its UVs.
Z,X=(np.mgrid[0:N,0:N]+.5-N/2)*(3.2/N)
shadow=np.zeros_like(height)
for a in np.arange(12)*np.pi/6:
    ox,oz=.14*np.sin(a),.13*np.cos(a)
    h=.26+.19*np.cos(a*5)
    blocked=np.zeros_like(height,dtype=bool)
    for t in np.linspace(.035,.68,29):
        ix=np.clip(project(X*(1-t)+ox*t).round().astype(int),0,N-1)
        iz=np.clip(project(Z*(1-t)+oz*t).round().astype(int),0,N-1)
        blocked|=height[iz,ix]>(.003+h*t)
    shadow+=(~blocked)/12.
shade=gaussian_filter(shadow,1.93)
contact=gaussian_filter(np.minimum(1,height*28),5)
shade=(.08+.92*shade)*(1-.9*contact)
shade=shade+(1-shade)*smooth((np.hypot(X,Z)-1.03)/.53)
def pack_ground(v):
    # The alpha channel uses world coordinates for two independent quantities.
    # Within the ring it holds diffuse bounce from the hot fragments. Outside,
    # it holds the fraction of the broad source visible beyond the stones.
    heat=np.zeros_like(height)
    occlusion=np.zeros_like(height)
    for channel,take,power in [(heat,v[:,8]==40,v[:,11]),(occlusion,v[:,8]<0,np.ones(len(v)))]:
        pix=project(v[take][:,[0,2]]).astype(int)
        np.maximum.at(channel,(pix[:,1],pix[:,0]),power[take])
    heat=gaussian_filter(maximum_filter(heat,5),4.4)
    occlusion=gaussian_filter(maximum_filter(occlusion,3),1.3)
    alpha=shade*(1.-.63*occlusion)
    inside=np.hypot(X,Z)<.61
    alpha[inside]=heat[inside]
    def layer(name,tag,rgb=False):
        img=Image.open(src/f'{name}_{tag}_2k.jpg').convert('RGB' if rgb else 'L')
        return np.asarray(img,dtype=np.float32)/255
    def surface(name):
        colour=layer(name,'diff',True)
        normal=layer(name,'nor_gl',True)
        relief=layer(name,'disp')
        ao=layer(name,'ao')
        return colour,np.dstack((normal[:,:,0],1.-normal[:,:,1],relief,ao))
    rock,relief=surface('forest_ground_04')
    leaf,other=surface('forest_floor')
    # Preserve a few clusters of windblown leaves, with the original height
    # and normals of each leaf. Use broad patches so they don't form a grid.
    a,b=np.mgrid[0:2048,0:2048].astype(np.float32)*np.float32(2*np.pi/2048)
    patches=.55*np.sin(2*a-b)+.34*np.cos(5*b-3*a)+.20*np.cos(5*a+3*b)
    select=smooth((leaf[:,:,0]-leaf[:,:,2]-.20)*5)*smooth((patches+.11)/.66)
    select=gaussian_filter(maximum_filter(select,5),1.5)[:,:,None]
    other[:,:,2]=np.clip(.317+other[:,:,2]*.32,0,1)
    relief=relief*(1.-select)+other*select
    colour=np.clip((1.-select)*rock+select*leaf*[.73,.69,.66],0,1)
    ground=Image.fromarray(np.uint8(colour*255.))
    ground.putalpha(Image.fromarray(np.uint8(np.clip(alpha*255,0,255))).resize(ground.size,Image.Resampling.BICUBIC))
    (out/'soil144.bin').write_bytes(ground.tobytes()+np.uint8(relief*255.).tobytes())

def load(tag):
    return Image.open(src/('stone_fire_pit_'+tag+'_2k.jpg')).convert('RGB')
albedo=load('diff')
occlusion,roughness,_=load('arm').split()
albedo.putalpha(occlusion)
nx,ny,nz=load('nor_gl').split()
bump=Image.merge('RGBA',(nx,ny,nz,roughness))
(out/'granite144.bin').write_bytes(albedo.tobytes()+bump.tobytes())
# Chipped charcoal and small pale flakes settled on the uneven bed. Internal
# fractures glow more strongly than their ash caps; keep cold fragments too.
count=len(p)
def chip(x,z,r,category):
    global count
    base=height[int(round(project(z))),int(round(project(x)))]
    if base>.060: return
    a=rng.uniform(0,np.pi)
    pts=rng.uniform(-1,1,(14,3))
    pts=norm(pts)*rng.uniform(.69,1.13,(len(pts),1))
    pts[:,1]=np.sign(pts[:,1])*np.abs(pts[:,1])**.57
    pts*=np.array([r,r*rng.uniform(.31,.77),r*rng.uniform(.4,.96)])
    pts=pts@np.array([[np.cos(a),0,np.sin(a)],[0,1,0],[-np.sin(a),0,np.cos(a)]])
    hull=ConvexHull(pts)
    tri=pts[hull.simplices]
    flat=tri.reshape(-1,3)
    normal=norm(.79*np.repeat(hull.equations[:,:3],3,0)+.21*norm(flat))
    q=flat+[x,base+r*.105,z]
    tc=(q[:,[0,2]]+q[:,1:2]*np.array([[.51,.82]]))*3.9+rng.random((1,2))
    link=np.clip((.46+.33*np.cos(23*x+np.sin(17*z))+.19*np.sin(z*33-x*4)+rng.uniform(-.34,.34)),0,1)
    if category<0: link=0
    values=np.tile([category,rng.random(),rng.uniform(.54,1),link],(len(q),1))
    vertices.append(np.column_stack((q,normal,tc,values)))
    faces.append(np.arange(count,count+len(q)).reshape(-1,3))
    count+=len(q)
for _ in range(285):
    a=rng.random()*np.pi*2
    r=.525*np.sqrt(rng.random())
    chip(r*np.cos(a),r*np.sin(a),.007+.058*rng.random()**2,40)
for _ in range(130):
    a=rng.uniform(-np.pi,np.pi)
    r=.88+.35*rng.random()**2
    chip(r*np.cos(a),r*np.sin(a),.005+.023*rng.random()**2,-1)
v=np.vstack(vertices).astype('<f4')
i=np.vstack(faces).astype('<u4').ravel()
pack_ground(v)
assert i.max()<len(v) and v.shape[1]==12 and np.isfinite(v).all()
(out/'pit144.bin').write_bytes(struct.pack('<II',len(v),len(i))+v.tobytes()+i.tobytes())
print('Hearth:',len(v),'vertices,',len(i)//3,'triangles. Extents',p.min(0),p.max(0))
