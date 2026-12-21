const fs=require('fs'),{execFileSync}=require('child_process');
const f=fs.openSync("maps.raw","w"),sz=1536;
for(let n of ['coast_land_rocks_02','coast_rocks_03','coast_line_02','coastal_cliff_01']){
 const data=what=>execFileSync("ffmpeg",["-v","error","-threads","1","-i",n+"_"+what+"_2k.jpg","-vf","scale="+sz+":"+sz+":flags=lanczos","-pix_fmt","rgb24","-f","rawvideo","-"],{maxBuffer:20000000});
 let base=data('diff'),normal=data('nor_gl'),arm=data('arm');
 let body=Buffer.alloc(sz*sz*4),relief=Buffer.alloc(sz*sz*4);
 for(let i=0;i<sz*sz;i++){
 for(let j=0;j<3;j++){body[4*i+j]=base[3*i+j];relief[4*i+j]=normal[3*i+j]}
 body[4*i+3]=arm[3*i];relief[4*i+3]=arm[3*i+1]
 }
 fs.writeSync(f,body);fs.writeSync(f,relief);console.log(n,body.length)
}
fs.closeSync(f);
