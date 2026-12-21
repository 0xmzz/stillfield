from readmesh import readmesh
import numpy as np, struct
from scipy import ndimage as nd
import math
def norm(x):return x/np.maximum(np.linalg.norm(x,axis=1,keepdims=True),1e-8)
def ease(a,b,x):
    k=np.clip((x-a)/(b-a),0,1)
    return k*k*(3-2*k)
names=['coast_land_rocks_02','coast_rocks_03','coast_line_02','coastal_cliff_01']
# surveyed coordinates, original dimensions are metres
params=[(-3.62,-3.18,-.34,.73,.218),(7.81,-7.59,.48,.72,1.015),(-14.86,-14.31,.72,.74,.77),(-26.84,-23.6,.89,.59,1.16)]
blocks=[];ix=[];at=0
H=np.full((1024,1024),-10.,dtype=np.float32)
for layer,(tx,tz,rot,scale,water) in enumerate(params):
    n=names[layer]
    p,N,uv,t=readmesh(n)
    t=np.fromfile(n+'.idx','<u4').reshape(-1,3)
    c,s=math.cos(rot),math.sin(rot)
    T=np.array([[c,0,s],[0,1,0],[-s,0,c]],np.float32)
    pos=(p-[0,water,0])@T.T*scale+[tx,0,tz]
    if layer==3:
        # Keep the broken top, taper into the bay at the edges of the scan.
        pos[:,1]-=ease(28,45,p[:,0])*5.1+ease(-28,-44,p[:,0])*4
        pos[:,1]-=1.5*(1-ease(.7,3,p[:,1]))
        pos[:,1]*=1.06+.22*np.cos(.132*p[:,0])+.143*np.cos(.314*p[:,0]+.31)
        pos[:,1]-=ease(13,40,p[:,0])*2.4
    else:
        mx=p[:,(0,2)].min(0)
        rg=np.ptp(p[:,(0,2)],axis=0)
        grid=((p[:,(2,0)]-mx[::-1])/rg[::-1]*192+3).astype(int).T
        a=np.zeros((199,199),bool)
        a[tuple(grid)]=True
        a=nd.binary_fill_holes(nd.binary_closing(a,iterations=2))
        edge=nd.distance_transform_edt(a)[tuple(grid)]
        drops=(1-ease(.5,24,edge))
        pos[:,1]-=drops*(.52 if layer!=2 else 1.18)
        if layer==0:
            pos[:,1]-=.55*ease(.4,1.38,pos[:,2])
            pos[:,1]-=.155*ease(-2.2,-.37,pos[:,2])
            pos[:,1]+=.15*(1.-ease(-1.1,-.15,p[:,0]))
        if layer==2:pos[:,1]+=np.maximum(0,(p[:,1]-.59))*.37
    # Prevent any part from entering the hearth and cut away open ends below the water.
    dist=np.linalg.norm(pos[:,(0,2)],axis=1)
    pos[:,1]-=1.14*(1-ease(1.38,1.93,dist))
    # A shore contour for foam, indirect light and the contact shadow.
    ind=np.floor((pos[:,(2,0)]+[40.,24.])*(1024/48)).astype(int)
    ok=((ind>=0)&(ind<1024)).all(1)
    np.maximum.at(H,tuple(ind[ok].T),pos[ok,1])
    v,rev=np.unique(t.flatten(),return_inverse=True)
    faces=rev.reshape(-1,3)
    coords=pos[v]; normal=norm(N[v]@T.T)
    tex=uv[v]
    tri=coords[faces]; txy=tex[faces]
    du=txy[:,1]-txy[:,0]; dv=txy[:,2]-txy[:,0]
    dp=tri[:,1]-tri[:,0]; dq=tri[:,2]-tri[:,0]
    r=np.sign(du[:,0]*dv[:,1]-du[:,1]*dv[:,0])[:,None]
    tangent=norm((dp*dv[:,1:2]-dq*du[:,1:2])*r)
    bitangent=norm((dq*du[:,0:1]-dp*dv[:,0:1])*r)
    sums=np.zeros((len(v),6))
    for f in faces.T:np.add.at(sums,f,np.column_stack([tangent,bitangent]))
    tangent=norm(sums[:,:3]-normal*np.sum(normal*sums[:,:3],axis=1)[:,None])
    sign=np.sign(np.sum(np.cross(normal,tangent)*sums[:,3:],axis=1))
    # Tangent-space OpenGL map (up = negative glTF v).
    data=np.column_stack([coords,normal,tex,tangent,-sign,np.full(len(v),layer*2)])
    blocks.append(data);ix.append(faces+at);at+=len(v)
    print(n,len(v),len(faces),np.round(coords.min(0),2),np.round(coords.max(0),2))
# From the other headland, keep only the tallest eroded crown visible.
# The wave plane occludes the foot. The opening to the storm stays clear.
shelf=blocks[3].copy()
x=shelf[:,0]+26.84
z=shelf[:,2]+23.6
ang=-1.52
sn,cs=np.sin(ang),np.cos(ang)
shelf[:,0]=54.3+1.67*(cs*x+sn*z)
shelf[:,2]=-66.1+1.67*(-sn*x+cs*z)
shelf[:,1]=shelf[:,1]*1.51-.95-1.42*(np.cos(x*.368+.41)**4)-2.5*ease(-2,10,x)
for a,b in [(3,5),(8,10)]:
    xx=shelf[:,a].copy()
    shelf[:,a]=cs*xx+sn*shelf[:,b]
    shelf[:,b]=-sn*xx+cs*shelf[:,b]
local=ix[3]-(at-len(shelf))
sub=local[(shelf[local,1].max(1)>-2.85)]
keep,rev=np.unique(sub.ravel(),return_inverse=True)
blocks.append(shelf[keep]);ix.append(rev.reshape(-1,3)+at)
print('Offshore',len(keep),len(sub),shelf[keep,:3].min(0),shelf[keep,:3].max(0))
H=nd.maximum_filter(H,3)
H=nd.grey_closing(H,size=(4,4))
H=nd.gaussian_filter(np.clip(H,-1.7,1.7),.9)
waterdepth=np.array(np.clip((H+1.7)/3.4,0,1)*255,dtype='u1')
waterdepth.tofile('contact.raw')
verts=np.vstack(blocks).astype('f')
indices=np.vstack(ix).astype('<u4')
with open('cove.mesh','wb') as f:
    f.write(struct.pack('<II',len(verts),indices.size));verts.tofile(f);indices.tofile(f)
print('vertices',len(verts),'triangles',len(indices))
