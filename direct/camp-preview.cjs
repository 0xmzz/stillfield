// Keep the interactive 1.39 desktop preview separate from the native Quest 1.55 renderer.
// No microphone, network or session storage. Run with node direct/camp-preview.cjs.
const fs=require('node:fs'),path=require('node:path');
const src=file=>fs.readFileSync(path.resolve(__dirname,file),'utf8');
const parts=file=>[...src(file).matchAll(/R"GLSL\(([\s\S]+?)\)GLSL"/g)].map(x=>x[1]);
const [color]=parts('atmosphere.h'),[fullscreen]=parts('scene.cpp');
const [pit,sparks,light]=parts('legacy/campfire.h');
const tone=s=>s.replace('void main(',color+'\nvoid main(');
const lake=fs.readFileSync(path.resolve(__dirname,'../public/assets/nightfall-alps.png')).toString('base64');
const html=src('camp-preview.html')
    .replace('/* SHADERS */',()=>JSON.stringify([[fullscreen,tone(pit)],[sparks,tone(light)]]))
    .replace('/* FIRE */',()=>src('fire.js'))
    .replace('/* MATERIALS */',()=>fs.readFileSync(path.resolve(__dirname,'fire-tiles.bin')).toString('base64'))
    .replace('/* HEARTH */',()=>fs.readFileSync(path.resolve(__dirname,'hearth.bin')).toString('base64'))
    .replace('/* LAKE */',()=>lake);
const target=path.resolve(__dirname,'../dist/Stillfield-Campfire.html');
fs.mkdirSync(path.dirname(target),{recursive:true});
fs.writeFileSync(target,html);
console.log(target);
