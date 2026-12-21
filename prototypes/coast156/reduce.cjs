const fs=require("fs"),{MeshoptSimplifier:M}=require("meshoptimizer");
(async function(){
await M.ready;
for(const [name,target] of [['coast_land_rocks_02',16500],['coast_rocks_03',16200],['coast_line_02',13200],['coastal_cliff_01',12600]]){
 const meta=JSON.parse(fs.readFileSync(name+'_2k.gltf','utf8')), blob=fs.readFileSync(name+'.bin');
 const data=i=>{const a=meta.accessors[i],b=meta.bufferViews[a.bufferView];let n=a.type=='VEC3'?3:a.type=='VEC2'?2:1;
 return new (a.componentType===5126?Float32Array:a.componentType===5125?Uint32Array:Uint16Array)(blob.buffer,blob.byteOffset+(b.byteOffset||0)+(a.byteOffset||0),n*a.count)};
 const p=data(0),uv=data(1),ini=new Uint32Array(data(3));
 const [indices,err]=M.simplifyWithAttributes(ini,p,3,uv,2,[.045,.045],null,target*3,.04,['Prune']);
 console.log(name,ini.length/3,indices.length/3,err);fs.writeFileSync(name+'.idx',Buffer.from(indices.buffer,indices.byteOffset,indices.byteLength))
}
})();
