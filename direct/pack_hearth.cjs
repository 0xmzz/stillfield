// Pack CC0 Poly Haven material parameters for one texture-array lookup.
// Usage: node direct/pack_hearth.cjs <folder with the 1K JPGs>
// See README for the original sources. No fetching or runtime image decoding.
'use strict';
const fs=require('node:fs'),path=require('node:path');
const {execFileSync}=require('node:child_process');
const root=process.argv[2];
if(!root)throw new Error('Provide the folder containing the 1K maps.');
const side=1024, count=side*side;
const maps=['pine_bark','rock_3','forrest_ground_03'];
const out=Buffer.alloc(4*count*maps.length);
for(const [layer,asset] of maps.entries()){
  const decode=part=>{
    const file=path.resolve(root,asset+'_'+part+'_1k.jpg');
    const data=execFileSync('ffmpeg',['-v','error','-i',file,'-frames:v','1','-pix_fmt','rgb24','-f','rawvideo','pipe:1'],{maxBuffer:5*count});
    if(data.length!==3*count)throw new Error('Incorrect texture size '+file);
    return data;
  };
  const diffuse=decode('diff'),n=decode('nor_gl'),depth=decode('disp');
  const sums=[0,0,0,0],min=[255,255,255,255],max=[0,0,0,0];
  for(let i=0;i<count;i++){
    const j=i*3,idx=(layer*count+i)*4;
    out[idx]=Math.round(.27*diffuse[j]+.61*diffuse[j+1]+.12*diffuse[j+2]);
    out[idx+1]=n[j];out[idx+2]=255-n[j+1];out[idx+3]=depth[j];
    for(let k=0;k<4;k++){
      const v=out[idx+k];sums[k]+=v;min[k]=Math.min(min[k],v);max[k]=Math.max(max[k],v);
    }
  }
  console.log(asset,sums.map(x=>Math.round(x/count)),min,max);
}
fs.writeFileSync(path.join(__dirname,'hearth.bin'),out);
