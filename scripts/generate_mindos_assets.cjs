// npm dependency: sharp@0.34.5 (or Codex bundled sharp); SVGs remain the source of truth.
const fs=require('fs'),path=require('path');
const sharp=require(process.env.MINDOS_SHARP || 'sharp');
const root=path.resolve(__dirname,'..');
(async()=>{
 let source='#pragma once\n#include <cstdint>\nnamespace mindos {\n';
 for(const [file,name,width,height] of [['mindink-logo-transparent.svg','MindInkLogo',320,142],['github_logo_icon_229278.svg','GithubIcon',64,64],['binio-ref-b.svg','BlogIcon',64,64],['notes-icon.svg','NotesIcon',32,32]]) {
  const raw=await sharp(path.join(root,'assets',file)).resize(width,height,{fit:'contain',background:'#ffffff'}).flatten({background:'#ffffff'}).greyscale().threshold(160).raw().toBuffer();
  const channels=raw.length/(width*height), bytes=Buffer.alloc(Math.ceil(width/8)*height,255);
  for(let y=0;y<height;y++)for(let x=0;x<width;x++)if(raw[(y*width+x)*channels]<128)bytes[y*Math.ceil(width/8)+(x>>3)] &= ~(0x80>>(x&7));
  let block=`inline constexpr int ${name}Width=${width}, ${name}Height=${height};\ninline const uint8_t ${name}[] = {\n`;
  for(let i=0;i<bytes.length;i+=24)block+=Array.from(bytes.subarray(i,i+24),b=>'0x'+b.toString(16).padStart(2,'0')).join(',')+',\n';
  block+='};\n';
  if(name==='NotesIcon')fs.writeFileSync(path.join(root,'firmware/src/components/icons/notes.h'),'#pragma once\n#include <cstdint>\n// Generated from assets/notes-icon.svg.\n'+block);
  else source+=block;
  await sharp(path.join(root,'assets',file)).resize(width,height,{fit:'contain',background:'#ffffff'}).flatten({background:'#ffffff'}).threshold(160).png().toFile(path.join(root,'assets',name+'.png'));
 }
 fs.writeFileSync(path.join(root,'firmware/src/voice_notes/BrandAssets.h'),source+'}\n');
})();
