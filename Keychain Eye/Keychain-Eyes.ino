#include <Wire.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <LittleFS.h>
#include "driver/gpio.h"
#include "esp_sleep.h"
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#define SDA_PIN 8
#define SCL_PIN 9
#define BTN_PIN 3
#define SCREEN_W 128
#define SCREEN_H 64
#define OLED_ADDR 0x3C

#define MAX_GIF_FRAMES 36

Adafruit_SSD1306 display(SCREEN_W, SCREEN_H, &Wire, -1, 200000UL, 200000UL);
Preferences prefs;

const char* AP_SSID = "KeyChain-Eye";
const char* AP_PASS = "12345678";

WebServer server(80);

enum DisplayMode : uint8_t { MODE_EYES = 0, MODE_PHOTO = 1, MODE_GIF = 2 };
DisplayMode dispMode = MODE_EYES;

bool fsReady = false;
bool hasPhoto = false;
bool screenOff = false;
bool standbyPending = false;
bool newImgPending = false;
bool newGifPending = false;
uint8_t colOffset = 2;
unsigned long standbyAt = 0;

// Photo buffers
uint8_t imgBuf[1024];
uint8_t uploadTmp[1024];
size_t uploadLen = 0;
size_t uploadTotal = 0;

// GIF buffers & upload state
uint8_t gifBuf[MAX_GIF_FRAMES][1024];
uint16_t gifDelay[MAX_GIF_FRAMES];
uint8_t gifCount = 0;
uint8_t gifFrame = 0;

bool gifUploading = false;
bool gifRxErr = false;
uint8_t gifRxHdr[4];
uint8_t gifRxCount = 0;
size_t gifRxPos = 0;

// Photo animations
uint8_t imgAnim = 4;
bool animActive = false;
uint8_t animType = 0;
uint8_t autoIdx = 0;
unsigned long animStart = 0;
unsigned long nextImgAnim = 0;
const unsigned long ANIM_GAP = 5000;

// Robot eyes
const int EYE_W = 36;
const int EYE_H = 40;
const int EYE_R = 10;
const int EYE_LX = 20;
const int EYE_RX = 72;
const int EYE_CY = 30;

float lookX = 0, lookY = 0;
float tgtX = 0, tgtY = 0;
unsigned long nextLook = 0;
unsigned long nextBlink = 0;
unsigned long blinkStart = 0;
bool blinking = false;
unsigned long lastFrame = 0;

enum Mood { MOOD_NORMAL = 0, MOOD_ANGRY, MOOD_FUNNY, MOOD_LOVE, MOOD_SLEEPY, MOOD_SAD };
Mood mood = MOOD_NORMAL;
Mood lastMood = MOOD_NORMAL;
unsigned long nextMoodAt = 0;
unsigned long moodEnd = 0;
int funnyStyle = 0;

uint8_t faceSel = 0;
const Mood SEL_MOOD[8] = { MOOD_NORMAL, MOOD_NORMAL, MOOD_ANGRY, MOOD_FUNNY,
                           MOOD_FUNNY, MOOD_LOVE, MOOD_SLEEPY, MOOD_SAD };

bool btnLast = HIGH;
unsigned long btnTime = 0;

const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>KeyChain OLED</title>
<style>
  body{font-family:system-ui,sans-serif;background:#10141a;color:#e8eef5;margin:0;padding:16px;max-width:480px;margin:auto}
  h2{margin:0 0 4px}
  h3{margin:18px 0 6px;font-size:16px}
  p.sub{margin:0 0 10px;color:#8fa1b3;font-size:13px}
  .btns{display:flex;gap:8px;margin-bottom:12px}
  .filebtn,button{flex:1;text-align:center;background:#2563eb;color:#fff;border:0;border-radius:10px;padding:12px 6px;font-size:14px;cursor:pointer;box-sizing:border-box}
  .filebtn{position:relative;overflow:hidden;display:block;user-select:none;-webkit-user-select:none}
  .filebtn.alt{background:#7c3aed}
  .filebtn.gif{background:#db2777}
  .filebtn input[type=file]{position:absolute;top:0;left:0;width:100%;height:100%;opacity:0;cursor:pointer;font-size:100px}
  button.go{background:#16a34a;width:100%;margin-top:6px;font-size:15px}
  button.mode{background:#475569;padding:10px 6px;font-size:14px}
  canvas{width:100%;image-rendering:pixelated;background:#000;border:2px solid #334155;border-radius:6px;display:block;aspect-ratio:2/1}
  .row{display:flex;align-items:center;gap:10px;margin:10px 0;font-size:14px}
  .row span{width:90px;color:#8fa1b3}
  .row input[type=range]{flex:1}
  .row b{width:40px;text-align:right;font-weight:600;color:#93c5fd}
  select{background:#1e293b;color:#fff;border:1px solid #334155;border-radius:6px;padding:6px}
  hr{border:0;border-top:1px solid #334155;margin:18px 0 4px}
  .chips{display:grid;grid-template-columns:repeat(2,1fr);gap:8px}
  .chips button{background:#1e293b;border:1px solid #334155;padding:10px 6px;font-size:14px}
  .chips button.on{background:#2563eb;border-color:#93c5fd}
  .chips button.wide{grid-column:span 2}
  .chips button.warn{background:#7f1d1d;border-color:#ef4444}
  #st{margin-top:10px;font-size:14px;min-height:20px;color:#fbbf24}
  .hide{display:none}
</style>
</head>
<body>
<h2>KeyChain OLED</h2>
<p class="sub">Pick a photo or GIF &rarr; preview 128x64 &rarr; send to OLED</p>

<div class="btns">
  <div class="filebtn">📷 Camera
    <input type="file" id="cam" accept="image/*" capture="environment">
  </div>
  <div class="filebtn alt">🖼 Gallery
    <input type="file" id="gal" accept="image/*">
  </div>
  <div class="filebtn gif">🎞 Add GIF
    <input type="file" id="gifIn" accept="image/gif">
  </div>
</div>

<canvas id="cv" width="128" height="64"></canvas>

<div class="row"><span>Contrast</span><input type="range" id="con" min="0.5" max="3" step="0.05" value="1.2"></div>
<div class="row"><span>Brightness</span><input type="range" id="bri" min="-100" max="100" step="1" value="0"></div>
<div class="row hide" id="spdRow"><span>GIF Speed</span><input type="range" id="spd" min="0.25" max="2.5" step="0.05" value="1"><b id="spdVal">1.0x</b></div>
<div class="row"><span>Fit</span>
  <select id="fit">
    <option value="cover">Cover (crop)</option>
    <option value="contain">Contain (full image)</option>
    <option value="stretch">Stretch</option>
  </select>
</div>
<div class="row"><label><input type="checkbox" id="dith" checked> Dithering (shading)</label>
  <label><input type="checkbox" id="inv"> Invert</label></div>

<button class="go" id="send">⬆ Send to OLED</button>
<div id="st"></div>

<hr>
<h3>Switch display</h3>
<div class="btns">
  <button class="mode" id="eyes">👀 Eyes</button>
  <button class="mode" id="showPhoto">🖼 Saved Photo</button>
  <button class="mode" id="showGif">🎞 Saved GIF</button>
</div>

<h3>Photo animation</h3>
<p class="sub">Plays every 5 seconds while a static photo is on the OLED.</p>
<div class="chips" id="animBox"></div>

<h3>Robot face animation</h3>
<p class="sub">Used while the robot eyes are showing. Pick one, or Auto for random moods.</p>
<div class="chips" id="faceBox"></div>

<h3>OLED display type</h3>
<p class="sub">Pick the column offset that removes any edge strip.</p>
<div class="chips" id="drvBox"></div>

<h3>Power</h3>
<p class="sub">Screen OFF keeps WiFi on. Standby is deep sleep: WiFi turns off and you wake it with the keychain button.</p>
<div class="chips">
  <button id="scrOff">🌙 Screen OFF</button>
  <button id="scrOn">☀ Screen ON</button>
  <button id="stby" class="wide warn">🔋 Standby (deep sleep)</button>
</div>

<script>
const W=128,H=64,MAX_GIF=36;
const cv=document.getElementById('cv');
const ctx=cv.getContext('2d',{willReadFrequently:true});
ctx.imageSmoothingEnabled=true;
ctx.imageSmoothingQuality='high';
const $=id=>document.getElementById(id);
const st=t=>$('st').textContent=t;

let mediaType='none'; // 'photo' | 'gif'
let img=null;
let gifFrames=[];     // [{cv, delay}]
let gifTimer=null, gifIdx=0;
const bytes=new Uint8Array(1024);

function stopPreview(){
  if(gifTimer){clearTimeout(gifTimer);gifTimer=null;}
}

function convertSource(src, outBytes){
  const iw=src.naturalWidth||src.width;
  const ih=src.naturalHeight||src.height;
  ctx.fillStyle='#000';ctx.fillRect(0,0,W,H);
  const fit=$('fit').value;
  if(fit==='stretch'){
    ctx.drawImage(src,0,0,W,H);
  }else{
    const s=fit==='cover'?Math.max(W/iw,H/ih):Math.min(W/iw,H/ih);
    const dw=iw*s, dh=ih*s;
    ctx.drawImage(src,(W-dw)/2,(H-dh)/2,dw,dh);
  }
  const d=ctx.getImageData(0,0,W,H);
  const px=d.data;
  const c=+$('con').value, b=+$('bri').value;
  const g=new Float32Array(W*H);
  for(let i=0;i<W*H;i++){
    let v=0.299*px[i*4]+0.587*px[i*4+1]+0.114*px[i*4+2];
    v=(v-128)*c+128+b;
    g[i]=v<0?0:(v>255?255:v);
  }
  const bit=new Uint8Array(W*H);
  if($('dith').checked){
    for(let y=0;y<H;y++)for(let x=0;x<W;x++){
      const i=y*W+x, old=g[i], nw=old<128?0:255;
      bit[i]=nw?1:0;
      const err=old-nw;
      if(x+1<W) g[i+1]+=err*7/16;
      if(y+1<H){
        if(x>0) g[i+W-1]+=err*3/16;
        g[i+W]+=err*5/16;
        if(x+1<W) g[i+W+1]+=err/16;
      }
    }
  }else{
    for(let i=0;i<W*H;i++) bit[i]=g[i]>=128?1:0;
  }
  if($('inv').checked) for(let i=0;i<W*H;i++) bit[i]^=1;

  outBytes.fill(0);
  for(let y=0;y<H;y++)for(let x=0;x<W;x++){
    const i=y*W+x, v=bit[i];
    if(v) outBytes[y*16+(x>>3)]|=(0x80>>(x&7));
    const o=i*4, c8=v?255:0;
    px[o]=px[o+1]=px[o+2]=c8; px[o+3]=255;
  }
  ctx.putImageData(d,0,0);
}

function render(){
  if(mediaType==='photo' && img){
    convertSource(img, bytes);
  }else if(mediaType==='gif' && gifFrames.length){
    convertSource(gifFrames[gifIdx%gifFrames.length].cv, bytes);
  }
}

function playPreview(){
  stopPreview();
  if(mediaType!=='gif' || !gifFrames.length) return;
  const f=gifFrames[gifIdx%gifFrames.length];
  convertSource(f.cv, bytes);
  gifIdx=(gifIdx+1)%gifFrames.length;
  const spd=+$('spd').value;
  const ms=Math.max(45,Math.min(2000,Math.round(f.delay/spd)));
  gifTimer=setTimeout(playPreview, ms);
}

function subsampleFrames(raw){
  if(raw.length<=MAX_GIF) return raw;
  const out=[];
  const step=raw.length/MAX_GIF;
  for(let k=0;k<MAX_GIF;k++){
    const a=Math.floor(k*step);
    const b=Math.min(raw.length, Math.floor((k+1)*step));
    let sumDelay=0;
    for(let j=a;j<Math.max(a+1,b);j++) sumDelay+=raw[j].delay;
    out.push({cv:raw[a].cv, delay:Math.max(45,Math.min(2000,sumDelay))});
  }
  return out;
}

function readBuf(f){
  if(f.arrayBuffer) return f.arrayBuffer();
  return new Promise((res,rej)=>{
    const fr=new FileReader();
    fr.onload=e=>res(e.target.result);
    fr.onerror=rej;
    fr.readAsArrayBuffer(f);
  });
}

// Pure-JS GIF87a/89a LZW decoder fallback (works offline on all browsers)
function decodeGifJS(buf){
  const u=new Uint8Array(buf);
  if(u.length<13||u[0]!==71||u[1]!==73||u[2]!==70) throw new Error('Not a valid GIF');
  let p=6;
  const u16=()=>{const v=u[p]|(u[p+1]<<8);p+=2;return v;};
  const gw=u16(), gh=u16();
  const pf=u[p++]; p+=2;
  const readCT=n=>{const t=u.subarray(p,p+n*3);p+=n*3;return t;};
  const gct=(pf&0x80)?readCT(1<<((pf&7)+1)):null;

  const c=document.createElement('canvas'); c.width=gw; c.height=gh;
  const cx=c.getContext('2d',{willReadFrequently:true});
  const sc=Math.min(1, 200/Math.max(gw,gh));
  const sw=Math.max(1,Math.round(gw*sc)), sh=Math.max(1,Math.round(gh*sc));
  const frames=[];
  let disp=0, transF=0, transI=0, delay=100;

  while(p<u.length){
    const b=u[p++];
    if(b===0x3B) break;
    if(b===0x21){
      const lbl=u[p++];
      if(lbl===0xF9){
        const sz=u[p++];
        if(sz===4){
          const g=u[p++];
          disp=(g>>2)&7; transF=g&1;
          delay=u16()*10; if(delay<20) delay=100;
          transI=u[p++];
        }else p+=sz;
      }
      while(p<u.length){const n=u[p++]; if(!n) break; p+=n;}
    }else if(b===0x2C){
      const lx=u16(), ly=u16(), iw=u16(), ih=u16(), ip=u[p++];
      const lct=(ip&0x80)?readCT(1<<((ip&7)+1)):null;
      const ct=lct||gct;
      const ilace=ip&0x40;
      const minCS=u[p++];
      const chunks=[]; let tot=0;
      while(p<u.length){const n=u[p++]; if(!n) break; chunks.push(u.subarray(p,p+n)); tot+=n; p+=n;}
      const data=new Uint8Array(tot);
      let o=0; for(const ch of chunks){data.set(ch,o); o+=ch.length;}

      const out=new Uint8Array(iw*ih);
      const clear=1<<minCS, eoi=clear+1;
      let cs=minCS+1, next=eoi+1, mask=(1<<cs)-1;
      const pref=new Int16Array(4096), suff=new Uint8Array(4096), stk=new Uint8Array(4096);
      for(let i=0;i<clear;i++){pref[i]=-1; suff[i]=i;}
      let bitPos=0, outPos=0, oldCode=-1, firstChar=0;
      const readCode=()=>{
        const bp=bitPos>>3, bo=bitPos&7;
        if(bp>=data.length) return eoi;
        const v=data[bp]|((data[bp+1]||0)<<8)|((data[bp+2]||0)<<16);
        bitPos+=cs;
        return (v>>bo)&mask;
      };
      while(outPos<out.length){
        const code=readCode();
        if(code===eoi) break;
        if(code===clear){cs=minCS+1; next=eoi+1; mask=(1<<cs)-1; oldCode=-1; continue;}
        let c2=code, sp=0;
        if(code>=next){
          if(oldCode<0) break;
          stk[sp++]=firstChar; c2=oldCode;
        }
        while(c2>=clear){
          if(sp>=4096) break;
          stk[sp++]=suff[c2]; c2=pref[c2];
        }
        firstChar=suff[c2]; stk[sp++]=firstChar;
        while(sp>0 && outPos<out.length) out[outPos++]=stk[--sp];
        if(oldCode>=0 && next<4096){
          pref[next]=oldCode; suff[next]=firstChar; next++;
          if(next===(1<<cs) && cs<12){cs++; mask=(1<<cs)-1;}
        }
        oldCode=code;
      }

      const prev=(disp===3)?cx.getImageData(0,0,gw,gh):null;
      if(iw>0 && ih>0 && ct){
        const id=cx.getImageData(0,0,gw,gh), px=id.data;
        const ps=[0,4,2,1], pt=[8,8,4,2];
        const drawRow=(ry,sr)=>{
          const dy=ly+ry; if(dy<0||dy>=gh) return;
          for(let x=0;x<iw;x++){
            const dx=lx+x; if(dx<0||dx>=gw) continue;
            const ci=out[sr*iw+x];
            if(transF && ci===transI) continue;
            const q=(dy*gw+dx)*4;
            px[q]=ct[ci*3]; px[q+1]=ct[ci*3+1]; px[q+2]=ct[ci*3+2]; px[q+3]=255;
          }
        };
        if(ilace){
          let sr=0;
          for(let pass=0;pass<4;pass++)
            for(let y=ps[pass];y<ih;y+=pt[pass]) drawRow(y,sr++);
        }else{
          for(let y=0;y<ih;y++) drawRow(y,y);
        }
        cx.putImageData(id,0,0);
      }
      const fc=document.createElement('canvas'); fc.width=sw; fc.height=sh;
      fc.getContext('2d').drawImage(c,0,0,sw,sh);
      frames.push({cv:fc, delay});
      if(disp===2) cx.clearRect(lx,ly,iw,ih);
      else if(disp===3 && prev) cx.putImageData(prev,0,0);
      disp=0; transF=0; delay=100;
    }else break;
  }
  if(!frames.length) throw new Error('No GIF frames found');
  return subsampleFrames(frames);
}

async function decodeGif(buf){
  if('ImageDecoder' in window){
    try{
      const dec=new ImageDecoder({data:buf, type:'image/gif'});
      await dec.tracks.ready;
      const count=dec.tracks.selectedTrack.frameCount;
      if(count>=1){
        const raw=[];
        const step=count>MAX_GIF ? count/MAX_GIF : 1;
        const keep=new Set();
        const nOut=Math.min(count, MAX_GIF);
        for(let k=0;k<nOut;k++) keep.add(Math.floor(k*step));
        let accDelay=0;
        for(let i=0;i<count;i++){
          const res=await dec.decode({frameIndex:i});
          const vf=res.image;
          const dMs=vf.duration ? Math.max(20, Math.round(vf.duration/1000)) : 100;
          accDelay+=dMs;
          if(keep.has(i)){
            const gw=vf.displayWidth||vf.codedWidth;
            const gh=vf.displayHeight||vf.codedHeight;
            const sc=Math.min(1, 200/Math.max(gw,gh));
            const fc=document.createElement('canvas');
            fc.width=Math.max(1,Math.round(gw*sc));
            fc.height=Math.max(1,Math.round(gh*sc));
            fc.getContext('2d').drawImage(vf,0,0,fc.width,fc.height);
            raw.push({cv:fc, delay:Math.max(45,Math.min(2000,accDelay))});
            accDelay=0;
          }
          vf.close();
        }
        dec.close();
        if(raw.length) return raw;
      }
    }catch(e){}
  }
  return decodeGifJS(buf);
}

async function loadGifFile(f){
  stopPreview();
  st('Decoding GIF...');
  try{
    const buf=await readBuf(f);
    gifFrames=await decodeGif(buf);
    mediaType='gif';
    img=null;
    gifIdx=0;
    $('spdRow').classList.remove('hide');
    $('send').textContent='⬆ Send GIF to OLED ('+gifFrames.length+' frames)';
    playPreview();
    st('GIF ready ('+gifFrames.length+' frames). Adjust settings, then tap Send GIF to OLED.');
  }catch(e){
    st('❌ Could not decode GIF: '+(e.message||'invalid file'));
  }
}

function loadPhotoFile(f){
  stopPreview();
  st('Loading photo...');
  const i=new Image();
  i.onload=()=>{
    if(i.src.startsWith('blob:')) URL.revokeObjectURL(i.src);
    img=i;
    gifFrames=[];
    mediaType='photo';
    $('spdRow').classList.add('hide');
    $('send').textContent='⬆ Send Photo to OLED';
    render();
    st('Photo ready. Adjust settings, then tap Send Photo to OLED.');
  };
  i.onerror=()=>{st('❌ Could not read this image. Try a JPG, PNG, or GIF.');};
  if(typeof FileReader!=='undefined'){
    const fr=new FileReader();
    fr.onload=e=>{i.src=e.target.result;};
    fr.onerror=()=>{i.src=URL.createObjectURL(f);};
    fr.readAsDataURL(f);
  }else{
    i.src=URL.createObjectURL(f);
  }
}

function handleFile(input, forceGif){
  const f=input.files&&input.files[0];
  input.value='';
  if(!f) return;
  const isGif=forceGif || f.type==='image/gif' || /\.gif$/i.test(f.name||'');
  if(isGif) loadGifFile(f);
  else loadPhotoFile(f);
}

$('cam').onchange=e=>handleFile(e.target, false);
$('gal').onchange=e=>handleFile(e.target, false);
$('gifIn').onchange=e=>handleFile(e.target, true);
['con','bri','fit','dith','inv'].forEach(id=>$(id).oninput=render);
$('spd').oninput=()=>{ $('spdVal').textContent=(+$('spd').value).toFixed(2)+'x'; };

$('send').onclick=async()=>{
  if(mediaType==='none'){st('Pick a photo or GIF first.');return;}
  if(mediaType==='photo'){
    render();
    st('Sending photo to OLED...');
    try{
      const fd=new FormData();
      fd.append('img',new Blob([bytes],{type:'application/octet-stream'}),'img.bin');
      const r=await fetch('/upload',{method:'POST',body:fd});
      const txt=await r.text();
      st(r.ok?'✅ Photo is on the OLED and saved!':'❌ Error: '+txt);
    }catch(e){
      st('❌ Connection error. Is your phone connected to KeyChain-Eye WiFi?');
    }
  }else if(mediaType==='gif'){
    stopPreview();
    const n=gifFrames.length;
    const spd=+$('spd').value;
    st('Converting '+n+' frames...');
    const pack=new Uint8Array(4+n*1026);
    pack[0]=71; pack[1]=73; pack[2]=70; pack[3]=n; // 'G','I','F', count
    const fBytes=new Uint8Array(1024);
    for(let i=0;i<n;i++){
      convertSource(gifFrames[i].cv, fBytes);
      const ms=Math.max(45,Math.min(2000,Math.round(gifFrames[i].delay/spd)));
      const off=4+i*1026;
      pack[off]=ms&0xFF;
      pack[off+1]=(ms>>8)&0xFF;
      pack.set(fBytes, off+2);
    }
    playPreview();
    st('Uploading GIF ('+Math.round(pack.length/1024)+' KB)...');
    try{
      const fd=new FormData();
      fd.append('gif',new Blob([pack],{type:'application/octet-stream'}),'gif.bin');
      const r=await fetch('/uploadgif',{method:'POST',body:fd});
      const txt=await r.text();
      st(r.ok?'✅ GIF is playing on the OLED and saved!':'❌ Error: '+txt);
    }catch(e){
      st('❌ Upload failed. Stay close to the keychain and try again.');
    }
  }
};

// ----- mode switch buttons -----
$('eyes').onclick=async()=>{
  try{await fetch('/eyes');st('👀 Robot eyes are back.');}
  catch(e){st('❌ Connection error.');}
};
$('showPhoto').onclick=async()=>{
  try{
    const r=await fetch('/photo');
    st(r.ok?'🖼 Showing saved photo.':'ℹ '+await r.text());
  }catch(e){st('❌ Connection error.');}
};
$('showGif').onclick=async()=>{
  try{
    const r=await fetch('/gif');
    st(r.ok?'🎞 Playing saved GIF.':'ℹ '+await r.text());
  }catch(e){st('❌ Connection error.');}
};

// ----- power buttons -----
async function pw(m,msg){
  try{await fetch('/power?m='+m);st(msg);}
  catch(e){st(m==='standby'?msg:'❌ Connection error.');}
}
$('scrOff').onclick=()=>pw('off','🌙 Screen is OFF. Tap Screen ON to turn it back on.');
$('scrOn').onclick=()=>pw('on','☀ Screen is ON.');
$('stby').onclick=()=>{
  if(confirm('Go to standby? WiFi will turn off. Press the button on the keychain to wake it up.'))
    pw('standby','🔋 Standby. Press the button on the keychain to wake it up.');
};

// ----- option chips -----
function mark(box,v){[...box.children].forEach(b=>b.classList.toggle('on',+b.dataset.v===v));}
function chips(boxId,url,labels,msg){
  const box=$(boxId);
  labels.forEach((t,i)=>{
    const b=document.createElement('button');
    b.textContent=t; b.dataset.v=i;
    b.onclick=async()=>{
      try{await fetch(url+'?m='+i);mark(box,i);st(msg+': '+t.replace(/^\S+\s/,''));}
      catch(e){st('❌ Connection error.');}
    };
    box.appendChild(b);
  });
  fetch(url).then(r=>r.text()).then(v=>mark(box,+v)).catch(()=>{});
}
chips('animBox','/anim',['⏹ Static','😉 Blink','↔ Slide','🔍 Zoom','🔀 Auto (cycle)'],'Photo animation');
chips('faceBox','/face',['🔀 Auto (random)','😐 Normal','😠 Angry','😄 Funny - Happy','🤪 Funny - Wacky','😍 Love','😴 Sleepy','😢 Sad'],'Robot face');
chips('drvBox','/drv',['0 px (SSD1306)','2 px (SH1106)','4 px (SH1106/CH1116)'],'Column offset');
</script>
</body>
</html>
)rawliteral";

void oledCmd(uint8_t c) {
  Wire.beginTransmission(OLED_ADDR);
  Wire.write(0x00);
  Wire.write(c);
  Wire.endTransmission();
}

void flushDisplay() {
  uint8_t* buf = display.getBuffer();
  static const uint8_t zeros[4] = {0, 0, 0, 0};

  Wire.beginTransmission(OLED_ADDR);
  Wire.write(0x00);
  Wire.write(0x2E); // Stop any hardware scroll
  Wire.write(0x40); // Display start line = 0
  Wire.write(0xD3); // Display offset = 0
  Wire.write(0x00);
  if (colOffset == 0) {
    Wire.write(0x20); // Page addressing mode for SSD1306
    Wire.write(0x02);
  }
  Wire.endTransmission();

  for (uint8_t page = 0; page < 8; page++) {
    for (uint8_t attempt = 0; attempt < 2; attempt++) {
      bool ok = true;
      Wire.beginTransmission(OLED_ADDR);
      Wire.write(0x00);
      Wire.write(0xB0 | page);
      Wire.write(0x00);
      Wire.write(0x10);
      if (Wire.endTransmission() != 0) ok = false;

      if (colOffset > 0 && ok) {
        Wire.beginTransmission(OLED_ADDR);
        Wire.write(0x40);
        Wire.write(zeros, colOffset);
        if (Wire.endTransmission() != 0) ok = false;
      }

      uint8_t* row = buf + (page * 128);
      for (uint8_t col = 0; col < 128 && ok; col += 16) {
        Wire.beginTransmission(OLED_ADDR);
        Wire.write(0x40);
        Wire.write(row + col, 16);
        if (Wire.endTransmission() != 0) ok = false;
      }

      if (colOffset > 0 && colOffset < 4 && ok) {
        Wire.beginTransmission(OLED_ADDR);
        Wire.write(0x40);
        Wire.write(zeros, 4 - colOffset);
        if (Wire.endTransmission() != 0) ok = false;
      }

      if (ok) break;
    }
  }
}

void showSavedImage() {
  display.clearDisplay();
  display.drawBitmap(0, 0, imgBuf, SCREEN_W, SCREEN_H, SSD1306_WHITE);
  flushDisplay();
}

void showGifFrame(uint8_t idx) {
  if (gifCount == 0) return;
  idx %= gifCount;
  display.clearDisplay();
  display.drawBitmap(0, 0, gifBuf[idx], SCREEN_W, SCREEN_H, SSD1306_WHITE);
  flushDisplay();
}

void saveGifToFS() {
  if (!fsReady || gifCount == 0) return;
  File f = LittleFS.open("/gif.bin", "w");
  if (!f) return;
  uint8_t hdr[4] = {'G', 'I', 'F', gifCount};
  f.write(hdr, 4);
  for (uint8_t i = 0; i < gifCount; i++) {
    uint8_t d[2] = {(uint8_t)(gifDelay[i] & 0xFF), (uint8_t)(gifDelay[i] >> 8)};
    f.write(d, 2);
    f.write(gifBuf[i], 1024);
  }
  f.close();
}

bool loadGifFromFS() {
  if (!fsReady || !LittleFS.exists("/gif.bin")) return false;
  File f = LittleFS.open("/gif.bin", "r");
  if (!f) return false;
  uint8_t hdr[4];
  if (f.read(hdr, 4) != 4 || hdr[0] != 'G' || hdr[1] != 'I' || hdr[2] != 'F' ||
      hdr[3] == 0 || hdr[3] > MAX_GIF_FRAMES) {
    f.close();
    return false;
  }
  uint8_t cnt = hdr[3];
  for (uint8_t i = 0; i < cnt; i++) {
    uint8_t d[2];
    if (f.read(d, 2) != 2 || f.read(gifBuf[i], 1024) != 1024) {
      f.close();
      return false;
    }
    uint16_t ms = (uint16_t)d[0] | ((uint16_t)d[1] << 8);
    if (ms < 45) ms = 45;
    if (ms > 2000) ms = 2000;
    gifDelay[i] = ms;
  }
  f.close();
  gifCount = cnt;
  gifFrame = 0;
  return true;
}

void goToEyes() {
  dispMode = MODE_EYES;
  animActive = false;
  prefs.putUChar("mode", MODE_EYES);
  unsigned long now = millis();
  mood = MOOD_NORMAL;
  nextBlink = now + 1500;
  nextLook = now + 500;
  nextMoodAt = now + random(5000, 9000);
  lastFrame = 0;
}

void handleRoot() {
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/html; charset=utf-8", INDEX_HTML);
}

void handleUploadData() {
  HTTPUpload& upload = server.upload();
  if (upload.status == UPLOAD_FILE_START) {
    uploadLen = 0;
    uploadTotal = 0;
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    uploadTotal += upload.currentSize;
    size_t space = (uploadLen < 1024) ? (1024 - uploadLen) : 0;
    size_t n = (upload.currentSize < space) ? upload.currentSize : space;
    if (n > 0) {
      memcpy(uploadTmp + uploadLen, upload.buf, n);
      uploadLen += n;
    }
  }
}

void handleUploadDone() {
  if (uploadTotal != 1024 || uploadLen != 1024) {
    server.send(400, "text/plain", "Wrong size (" + String(uploadTotal) + "/1024 bytes)");
    return;
  }
  memcpy(imgBuf, uploadTmp, 1024);
  hasPhoto = true;
  newImgPending = true;
  server.send(200, "text/plain", "OK");
}

void handleGifUploadData() {
  HTTPUpload& upload = server.upload();
  if (upload.status == UPLOAD_FILE_START) {
    gifUploading = true;
    gifRxPos = 0;
    gifRxErr = false;
    gifRxCount = 0;
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (gifRxErr) return;
    for (size_t i = 0; i < upload.currentSize; i++) {
      uint8_t b = upload.buf[i];
      if (gifRxPos < 4) {
        gifRxHdr[gifRxPos] = b;
        if (gifRxPos == 3) {
          if (gifRxHdr[0] != 'G' || gifRxHdr[1] != 'I' || gifRxHdr[2] != 'F' ||
              gifRxHdr[3] == 0 || gifRxHdr[3] > MAX_GIF_FRAMES) {
            gifRxErr = true;
            return;
          }
          gifRxCount = gifRxHdr[3];
        }
      } else {
        size_t rel = gifRxPos - 4;
        size_t fIdx = rel / 1026;
        size_t fOff = rel % 1026;
        if (fIdx >= gifRxCount) {
          gifRxErr = true;
          return;
        }
        if (fOff == 0) {
          gifDelay[fIdx] = b;
        } else if (fOff == 1) {
          gifDelay[fIdx] |= ((uint16_t)b << 8);
          if (gifDelay[fIdx] < 45) gifDelay[fIdx] = 45;
          if (gifDelay[fIdx] > 2000) gifDelay[fIdx] = 2000;
        } else {
          gifBuf[fIdx][fOff - 2] = b;
        }
      }
      gifRxPos++;
    }
  } else if (upload.status == UPLOAD_FILE_ABORTED) {
    gifUploading = false;
    gifRxErr = true;
  }
}

void handleGifUploadDone() {
  gifUploading = false;
  size_t expected = 4 + (size_t)gifRxCount * 1026;
  if (gifRxErr || gifRxCount == 0 || gifRxPos != expected) {
    gifCount = 0;
    loadGifFromFS();
    server.send(400, "text/plain", "Bad GIF upload (" + String(gifRxPos) + "/" + String(expected) + " bytes)");
    return;
  }
  gifCount = gifRxCount;
  gifFrame = 0;
  newGifPending = true;
  server.send(200, "text/plain", "OK");
}

void handleEyes() {
  if (screenOff) {
    oledCmd(SSD1306_DISPLAYON);
    screenOff = false;
  }
  goToEyes();
  server.send(200, "text/plain", "OK");
}

void handlePhotoMode() {
  if (!hasPhoto) {
    server.send(404, "text/plain", "No photo saved yet.");
    return;
  }
  if (screenOff) {
    oledCmd(SSD1306_DISPLAYON);
    screenOff = false;
  }
  dispMode = MODE_PHOTO;
  animActive = false;
  nextImgAnim = millis() + ANIM_GAP;
  prefs.putUChar("mode", MODE_PHOTO);
  showSavedImage();
  server.send(200, "text/plain", "OK");
}

void handleGifMode() {
  if (gifCount == 0) {
    server.send(404, "text/plain", "No GIF saved yet.");
    return;
  }
  if (screenOff) {
    oledCmd(SSD1306_DISPLAYON);
    screenOff = false;
  }
  dispMode = MODE_GIF;
  animActive = false;
  gifFrame = 0;
  lastFrame = millis();
  prefs.putUChar("mode", MODE_GIF);
  showGifFrame(0);
  server.send(200, "text/plain", "OK");
}

void handleAnim() {
  if (server.hasArg("m")) {
    int m = server.arg("m").toInt();
    if (m < 0 || m > 4) m = 0;
    imgAnim = m;
    prefs.putUChar("anim", imgAnim);
    animActive = false;
    nextImgAnim = millis() + 600;
    if (dispMode == MODE_PHOTO && !screenOff) showSavedImage();
  }
  server.send(200, "text/plain", String(imgAnim));
}

void handleFace() {
  if (server.hasArg("m")) {
    int m = server.arg("m").toInt();
    if (m < 0 || m > 7) m = 0;
    faceSel = m;
    prefs.putUChar("face", faceSel);
    if (faceSel == 0) {
      mood = MOOD_NORMAL;
      nextMoodAt = millis() + 2000;
    }
    lastFrame = 0;
  }
  server.send(200, "text/plain", String(faceSel));
}

void handleDrv() {
  if (server.hasArg("m")) {
    int m = server.arg("m").toInt();
    if (m < 0 || m > 2) m = 0;
    colOffset = m * 2;
    prefs.putUChar("coloff", colOffset);
    if (!screenOff) {
      if (dispMode == MODE_PHOTO) showSavedImage();
      else if (dispMode == MODE_GIF) showGifFrame(gifFrame);
      else lastFrame = 0;
    }
  }
  server.send(200, "text/plain", String(colOffset / 2));
}

void turnScreenOff() {
  screenOff = true;
  animActive = false;
  oledCmd(SSD1306_DISPLAYOFF);
}

void turnScreenOn() {
  oledCmd(SSD1306_DISPLAYON);
  screenOff = false;
  animActive = false;
  nextImgAnim = millis() + ANIM_GAP;
  if (dispMode == MODE_PHOTO) showSavedImage();
  else if (dispMode == MODE_GIF) { lastFrame = millis(); showGifFrame(gifFrame); }
  else lastFrame = 0;
}

void goStandby() {
  display.clearDisplay();
  flushDisplay();
  oledCmd(SSD1306_DISPLAYOFF);
  server.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  prefs.end();
  if (fsReady) LittleFS.end();

  while (digitalRead(BTN_PIN) == LOW) delay(10);
  gpio_pullup_en((gpio_num_t)BTN_PIN);
  gpio_pulldown_dis((gpio_num_t)BTN_PIN);
  gpio_hold_en((gpio_num_t)BTN_PIN);
  gpio_deep_sleep_hold_en();
  esp_deep_sleep_enable_gpio_wakeup(1ULL << BTN_PIN, ESP_GPIO_WAKEUP_GPIO_LOW);
  esp_deep_sleep_start();
}

void handlePower() {
  String m = server.arg("m");
  if (m == "off") {
    turnScreenOff();
  } else if (m == "on") {
    turnScreenOn();
  } else if (m == "standby") {
    standbyPending = true;
    standbyAt = millis() + 800;
  }
  server.send(200, "text/plain", screenOff ? "off" : "on");
}

void drawScaledImage(float s) {
  int dw = (int)(SCREEN_W * s);
  int dh = (int)(SCREEN_H * s);
  if (dw < 1) dw = 1;
  if (dh < 1) dh = 1;
  int x0 = (SCREEN_W - dw) / 2;
  int y0 = (SCREEN_H - dh) / 2;
  for (int y = 0; y < dh; y++) {
    int sy = (y * SCREEN_H) / dh;
    for (int x = 0; x < dw; x++) {
      int sx = (x * SCREEN_W) / dw;
      if (imgBuf[sy * 16 + (sx >> 3)] & (0x80 >> (sx & 7))) {
        display.drawPixel(x0 + x, y0 + y, SSD1306_WHITE);
      }
    }
  }
}

void startImgAnim(unsigned long now) {
  if (imgAnim == 4) {
    animType = (autoIdx % 3) + 1;
    autoIdx++;
  } else {
    animType = imgAnim;
  }
  animActive = true;
  animStart = now;
}

void runImgAnim(unsigned long now) {
  unsigned long t = now - animStart;
  bool done = false;

  display.clearDisplay();

  if (animType == 1) {
    const unsigned long D = 360;
    if (t >= D) {
      done = true;
    } else {
      float c;
      if (t < 150)      c = t / 150.0f;
      else if (t < 210) c = 1.0f;
      else              c = 1.0f - (t - 210) / 150.0f;
      display.drawBitmap(0, 0, imgBuf, SCREEN_W, SCREEN_H, SSD1306_WHITE);
      int cover = (int)(c * 32);
      if (cover > 0) {
        display.fillRect(0, 0, SCREEN_W, cover, SSD1306_BLACK);
        display.fillRect(0, SCREEN_H - cover, SCREEN_W, cover, SSD1306_BLACK);
      }
    }
  } else if (animType == 2) {
    const unsigned long D = 900;
    if (t >= D) {
      done = true;
    } else {
      int x;
      if (t < 450) {
        float p = t / 450.0f;
        x = (int)(SCREEN_W * p * p);
      } else {
        float p = (t - 450) / 450.0f;
        x = -SCREEN_W + (int)(SCREEN_W * (1.0f - (1.0f - p) * (1.0f - p)));
      }
      display.drawBitmap(x, 0, imgBuf, SCREEN_W, SCREEN_H, SSD1306_WHITE);
    }
  } else {
    const unsigned long D = 700;
    if (t >= D) {
      done = true;
    } else {
      float p = t / (float)D;
      float s = 0.05f + 0.95f * (1.0f - (1.0f - p) * (1.0f - p));
      drawScaledImage(s);
    }
  }

  if (done) {
    showSavedImage();
    animActive = false;
    nextImgAnim = now + ANIM_GAP;
    return;
  }
  flushDisplay();
}

void drawEye(int x, int top, int w, int h) {
  int r = EYE_R;
  if (r > h / 2) r = h / 2;
  if (r > w / 2) r = w / 2;
  display.fillRoundRect(x, top, w, h, r, SSD1306_WHITE);
}

void drawHeart(int cx, int cy, int s) {
  int r = s / 2;
  display.fillCircle(cx - r, cy - r / 2, r, SSD1306_WHITE);
  display.fillCircle(cx + r, cy - r / 2, r, SSD1306_WHITE);
  display.fillTriangle(cx - s, cy - r / 3, cx + s, cy - r / 3, cx, cy + s, SSD1306_WHITE);
}

void updateMood(unsigned long now) {
  if (faceSel != 0) {
    mood = SEL_MOOD[faceSel];
    funnyStyle = (faceSel == 4) ? 1 : 0;
    return;
  }

  if (mood == MOOD_NORMAL) {
    if (now >= nextMoodAt) {
      Mood m;
      do { m = (Mood)random(1, 6); } while (m == lastMood);
      mood = m;
      lastMood = m;
      funnyStyle = random(0, 2);
      moodEnd = now + random(2800, 5000);
    }
  } else if (now >= moodEnd) {
    mood = MOOD_NORMAL;
    nextMoodAt = now + random(6000, 14000);
  }
}

void drawEyes() {
  unsigned long now = millis();
  updateMood(now);

  if (now >= nextLook) {
    tgtX = random(-10, 11);
    tgtY = random(-6, 7);
    if (random(0, 4) == 0) { tgtX = 0; tgtY = 0; }
    nextLook = now + random(1200, 3500);
  }
  lookX += (tgtX - lookX) * 0.25f;
  lookY += (tgtY - lookY) * 0.25f;

  int h = EYE_H;
  if (!blinking && now >= nextBlink) {
    blinking = true;
    blinkStart = now;
  }
  if (blinking) {
    unsigned long t = now - blinkStart;
    if (t < 80)       h = EYE_H - (36 * t) / 80;
    else if (t < 160) h = 4 + (36 * (t - 80)) / 80;
    else {
      blinking = false;
      nextBlink = now + random(2000, 5500);
      if (random(0, 5) == 0) nextBlink = now + 250;
    }
  }
  if (h < 4) h = 4;

  display.clearDisplay();

  if (mood == MOOD_NORMAL) {
    int cy = EYE_CY + (int)lookY;
    int top = cy - h / 2;
    drawEye(EYE_LX + (int)lookX, top, EYE_W, h);
    drawEye(EYE_RX + (int)lookX, top, EYE_W, h);

  } else if (mood == MOOD_ANGRY) {
    int shake = random(-1, 2);
    int cy = EYE_CY + 3;
    int top = cy - h / 2;
    int lx = EYE_LX + (int)(lookX / 3) + shake;
    int rx = EYE_RX + (int)(lookX / 3) + shake;
    int slant = (22 * h) / EYE_H;
    drawEye(lx, top, EYE_W, h);
    drawEye(rx, top, EYE_W, h);

    display.fillTriangle(lx - 1, top - 1, lx + EYE_W + 1, top - 1, lx + EYE_W + 1, top + slant, SSD1306_BLACK);
    display.fillTriangle(rx - 1, top - 1, rx + EYE_W + 1, top - 1, rx - 1, top + slant, SSD1306_BLACK);

  } else if (mood == MOOD_FUNNY) {
    if (funnyStyle == 0) {
      int cy = EYE_CY + (int)(3 * sin(now / 120.0));
      int lcx = EYE_LX + EYE_W / 2;
      int rcx = EYE_RX + EYE_W / 2;
      drawEye(EYE_LX, cy - 20, EYE_W, 40);
      drawEye(EYE_RX, cy - 20, EYE_W, 40);
      display.fillCircle(lcx, cy + 14, 15, SSD1306_BLACK);
      display.fillCircle(rcx, cy + 14, 15, SSD1306_BLACK);
    } else {
      bool swap = ((now / 450) % 2) == 0;
      int wig = (int)(2 * sin(now / 60.0));
      int lw = swap ? 36 : 26, lh = swap ? 40 : 22;
      int rw = swap ? 26 : 36, rh = swap ? 22 : 40;
      drawEye(38 - lw / 2, EYE_CY - lh / 2 + wig, lw, lh);
      drawEye(90 - rw / 2, EYE_CY - rh / 2 - wig, rw, rh);
    }

  } else if (mood == MOOD_LOVE) {
    int s = (int)(15 + 3 * sin(now / 120.0));
    drawHeart(EYE_LX + EYE_W / 2, EYE_CY - 3, s);
    drawHeart(EYE_RX + EYE_W / 2, EYE_CY - 3, s);

  } else if (mood == MOOD_SLEEPY) {
    int eh = 30;
    int cy = EYE_CY + 4;
    int top = cy - eh / 2;
    int droop = 10 + (int)(10 * (0.5 + 0.5 * sin(now / 500.0)));
    drawEye(EYE_LX, top, EYE_W, eh);
    drawEye(EYE_RX, top, EYE_W, eh);
    display.fillRect(EYE_LX - 1, top - 1, EYE_W + 2, droop + 1, SSD1306_BLACK);
    display.fillRect(EYE_RX - 1, top - 1, EYE_W + 2, droop + 1, SSD1306_BLACK);
    int zp = (now / 60) % 40;
    display.setTextColor(SSD1306_WHITE);
    display.setTextSize(1);
    display.setCursor(100, 14 - zp / 4);
    display.print("z");
    display.setTextSize(2);
    display.setCursor(110, 8 - zp / 5);
    display.print("Z");

  } else {
    int cy = EYE_CY - 2;
    int top = cy - h / 2;
    int lx = EYE_LX + (int)(lookX / 4);
    int rx = EYE_RX + (int)(lookX / 4);
    int slant = (18 * h) / EYE_H;
    drawEye(lx, top, EYE_W, h);
    drawEye(rx, top, EYE_W, h);
    display.fillTriangle(lx - 1, top - 1, lx + EYE_W + 1, top - 1, lx - 1, top + slant, SSD1306_BLACK);
    display.fillTriangle(rx - 1, top - 1, rx + EYE_W + 1, top - 1, rx + EYE_W + 1, top + slant, SSD1306_BLACK);
    int ty = (cy - EYE_H / 2) + EYE_H - 4 + (int)((now / 60) % 40);
    if (ty < 62) {
      int tx = lx + 8;
      display.fillCircle(tx, ty, 2, SSD1306_WHITE);
      display.fillTriangle(tx - 2, ty, tx + 2, ty, tx, ty - 5, SSD1306_WHITE);
    }
  }

  flushDisplay();
}

void checkButton() {
  bool b = digitalRead(BTN_PIN);
  if (b != btnLast && millis() - btnTime > 40) {
    btnTime = millis();
    btnLast = b;
    if (b == LOW) {
      if (screenOff) turnScreenOn();
      else goToEyes();
    }
  }
}

void setup() {
  Serial.begin(115200);
  gpio_hold_dis((gpio_num_t)BTN_PIN);
  gpio_deep_sleep_hold_dis();
  pinMode(BTN_PIN, INPUT_PULLUP);
  btnLast = digitalRead(BTN_PIN);

  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(200000);

  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
    Serial.println("OLED not found! Check SDA=8, SCL=9 and address 0x3C.");
    while (true) delay(1000);
  }

  fsReady = LittleFS.begin(true);

  prefs.begin("keychain", false);
  colOffset = prefs.getUChar("coloff", 2);
  if (colOffset > 4 || (colOffset % 2) != 0) colOffset = 2;
  imgAnim = prefs.getUChar("anim", 4);
  if (imgAnim > 4) imgAnim = 4;
  faceSel = prefs.getUChar("face", 0);
  if (faceSel > 7) faceSel = 0;

  display.clearDisplay();
  flushDisplay();

  randomSeed(micros());

  unsigned long now = millis();
  nextBlink = now + 2000;
  nextLook = now + 1000;
  nextMoodAt = now + random(5000, 9000);
  nextImgAnim = now + ANIM_GAP;

  if (prefs.getBytesLength("bmp") == 1024) {
    prefs.getBytes("bmp", imgBuf, 1024);
    hasPhoto = true;
  }
  bool hasGif = loadGifFromFS();

  uint8_t savedMode = prefs.getUChar("mode", prefs.getBool("img", false) ? MODE_PHOTO : MODE_EYES);
  if (savedMode == MODE_GIF && hasGif) {
    dispMode = MODE_GIF;
    lastFrame = now;
    showGifFrame(0);
  } else if (savedMode == MODE_PHOTO && hasPhoto) {
    dispMode = MODE_PHOTO;
    showSavedImage();
  } else {
    dispMode = MODE_EYES;
  }

  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);

  Serial.print("AP IP: ");
  Serial.println(WiFi.softAPIP());

  server.on("/", HTTP_GET, handleRoot);
  server.on("/upload", HTTP_POST, handleUploadDone, handleUploadData);
  server.on("/uploadgif", HTTP_POST, handleGifUploadDone, handleGifUploadData);
  server.on("/eyes", HTTP_GET, handleEyes);
  server.on("/photo", HTTP_GET, handlePhotoMode);
  server.on("/gif", HTTP_GET, handleGifMode);
  server.on("/anim", HTTP_GET, handleAnim);
  server.on("/face", HTTP_GET, handleFace);
  server.on("/drv", HTTP_GET, handleDrv);
  server.on("/power", HTTP_GET, handlePower);
  server.begin();
}

void loop() {
  server.handleClient();
  checkButton();

  unsigned long now = millis();

  if (standbyPending && now >= standbyAt) goStandby();

  if (newImgPending) {
    newImgPending = false;
    if (screenOff) {
      oledCmd(SSD1306_DISPLAYON);
      screenOff = false;
    }
    dispMode = MODE_PHOTO;
    animActive = false;
    nextImgAnim = now + ANIM_GAP;
    prefs.putBytes("bmp", imgBuf, 1024);
    prefs.putUChar("mode", MODE_PHOTO);
    showSavedImage();
    return;
  }

  if (newGifPending) {
    newGifPending = false;
    if (screenOff) {
      oledCmd(SSD1306_DISPLAYON);
      screenOff = false;
    }
    dispMode = MODE_GIF;
    animActive = false;
    gifFrame = 0;
    lastFrame = now;
    saveGifToFS();
    prefs.putUChar("mode", MODE_GIF);
    showGifFrame(0);
    return;
  }

  if (screenOff || gifUploading) {
    delay(5);
    return;
  }

  if (dispMode == MODE_GIF && gifCount > 0) {
    if (now - lastFrame >= gifDelay[gifFrame]) {
      lastFrame = now;
      gifFrame = (gifFrame + 1) % gifCount;
      showGifFrame(gifFrame);
    }
  } else if (dispMode == MODE_PHOTO) {
    if (animActive) {
      if (now - lastFrame >= 45) {
        lastFrame = now;
        runImgAnim(now);
      }
    } else if (imgAnim != 0 && now >= nextImgAnim) {
      startImgAnim(now);
    }
  } else if (now - lastFrame >= 45) {
    lastFrame = now;
    drawEyes();
  }
}