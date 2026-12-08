// (MB) Web panel page: /logos.html - station logos. Built into the firmware (no file system upload needed).
// At the top the playing station (or one picked from the ranking): preview and buttons. Below the 20 most listened stations.
// Looks like the other panel pages: style.css + theme.css from the radio, radio logo at the top, "done" button at the bottom.
#pragma once
#include <Arduino.h>
#include "stationlogo.h"
#define SL_HTML_STR2(x) #x
#define SL_HTML_STR(x)  SL_HTML_STR2(x) // logo size inserted into the page script

const char stationlogo_html[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>VTom Radio - station logos</title>
<script type="text/javascript" src="variables.js"></script>
<link rel="stylesheet" href="theme.css" type="text/css">
<link rel="stylesheet" href="style.css" type="text/css">
<style>
.lg-page{max-width:580px;margin:0 auto;padding:10px 20px 14px 20px}
.lg-page section{margin-top:30px}
.cur{display:flex;gap:18px;align-items:center;padding:6px 4px 14px}
.big{width:128px;height:128px;flex:none;display:flex;align-items:center;justify-content:center;font-size:13px;color:var(--accent-dark);border:1px solid var(--section-border);border-radius:6px;overflow:hidden}
.big img{width:128px;height:128px;image-rendering:pixelated}
.cur .name{flex:1;min-width:0}
.cur .name b{display:block;font-size:19px;font-weight:normal;color:var(--main-text-color);margin-bottom:6px}
.st{font-size:13px;color:var(--accent-dark)}
.st.ok{color:var(--accent-color)}
.st.bad{color:#c97b5a}
.lg-actions{display:flex;flex-wrap:wrap;gap:10px;justify-content:center}
.lg-actions .fb{margin:0;min-width:0;font-size:14px;padding:6px 14px}
#back{font-size:13px;text-align:center;margin-top:12px}
#back a{color:var(--accent-color);cursor:pointer}
#list{border:solid 1px var(--accent-color);background:var(--main-bg-color)}
.row{display:flex;gap:12px;align-items:center;padding:6px 10px;background:var(--main-bg-color);cursor:pointer}
.row:nth-child(odd){background:var(--odd-bg-color)}
.row:hover,.row.sel{background:var(--playlist-hover)}
.rk{flex:none;width:22px;text-align:right;font-size:14px;color:var(--accent-dark)}
.logo{width:48px;height:48px;flex:none;display:flex;align-items:center;justify-content:center;font-size:10px;color:var(--accent-dark);border:1px solid var(--section-border);border-radius:4px;overflow:hidden}
.logo img{width:48px;height:48px}
.row .nm{flex:1;min-width:0;font-size:16px;color:var(--main-text-color);overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.min{flex:none;font-size:13px;color:var(--accent-dark)}
.hint{font-size:13px;text-align:center;color:var(--accent-dark);margin:4px 0 12px}
details{margin-top:18px;font-size:13px;color:var(--main-text-color)}
details summary{cursor:pointer;text-align:center;color:var(--accent-color);text-transform:uppercase;font-size:14px}
details p{margin:8px 0;line-height:1.45}
@media screen and (max-width:480px){.big,.big img{width:96px;height:96px}.cur .name b{font-size:17px}}
</style>
</head>
<body>
<div class="lg-page">
<div id="logo" class="ls"></div>
<h2 class="pagetitle" style="padding:0;">Station logos</h2>
<section>
<div class="title"><span id="curTitle">now playing</span></div>
<div class="cur"><div class="big" id="curImg">none</div><div class="name"><b id="curName">...</b><span class="st" id="curSt"></span></div></div>
<div class="lg-actions" id="acts">
<div class="fb" id="up" title="Your own image from a computer or phone; the radio never replaces it">upload file</div>
<div class="fb" id="del" title="This station stays without a logo, the radio will not search for one">delete</div>
<div class="fb" id="again" title="The radio searches for this station's logo again">search again</div>
</div>
<div id="back" class="hidden"><a id="backA">back to the playing station</a></div>
</section>
<section>
<div class="title"><span>most listened (30 days)</span></div>
<div class="hint">Minutes from the last 30 days; a station counts after 2 min of listening. Logos of these stations are kept in the radio permanently. Click a station to change its logo.</div>
<div id="list"></div>
</section>
<details>
<summary>how the radio finds logos</summary>
<p>The radio looks for a logo only for the station you are listening to: after 15 s of playback it checks the stream header,
the radio-browser.info database, laut.fm and the station's website. Once the logo address is known, the image itself is
downloaded after 5 s of playback. The whole station list is never scanned, so the sound is not disturbed.</p>
<p>Logos of the 20 most listened stations and uploaded logos are kept in the radio's memory permanently. The rest are kept
until power-off (the last 40) and downloaded again when needed. While the radio is playing, an uploaded logo is shown
at once and saved to flash memory after playback stops.</p>
<p>If the radio picked a wrong logo (e.g. a network logo shared by several stations), save the correct image from the
station's website and use <b>upload file</b>. The browser resizes it by itself (SVG, WebP and ICO work too).</p>
</details>
<input type="file" id="file" accept="image/*" style="display:none">
</div>
<div class="fb done" id="done">done</div>
<div id="copy">powered by <a target="_blank" href="https://github.com/VaraiTamas/VTomRadio.git">VTom Radio</a><span id="version"></span></div>
<script>
)rawliteral" "const SLW=" SL_HTML_STR(SLOGO_W) ";" R"rawliteral(
const SRC={1:'from the stream header (icy-logo)',2:'from radio-browser',3:'from radio-browser (by name)',4:'uploaded',5:'from the station website',6:'from laut.fm'};
const RS={1:'unsupported format',2:'progressive JPG',3:'too small',4:'too elongated',5:'too large',6:'cannot be opened',7:'invisible on the background',8:'a single flat color',9:'download error',10:'no space in the radio',11:'out of RAM'};
let data=null,sel=null,bg='#000000',timer=null,lastTxt='';
// (MB) "search again": the panel waits for the result (waitN) and then shows it (note for station noteN)
const RES={1:'logo found',2:'nothing better found, the old logo stays',3:'the radio could not search now (audio buffer too low or an upload in progress), try again in a minute'};
let waitN=0,waitAt=0,note='',noteN=0;
const $=id=>document.getElementById(id);
if(typeof fwVersion!=='undefined')$('version').innerText=` | v${fwVersion}`;
fetch('logo.svg').then(r=>r.ok?r.text():'').then(s=>{if(s)$('logo').innerHTML=s;}).catch(()=>{});
function esc(s){return s.replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));}
function has(it){return it.file||it.mem;}
function img(it){return '/logos/img?k='+it.k+'&v='+it.ver+(it.file?'':'m');}
function stText(it){
 if(it.st==2)return it.file?{t:'uploaded',c:'ok'}:(it.mem?{t:'uploaded, saved to flash when playback stops',c:'ok'}:{t:'no logo (deleted, the radio does not search)',c:'bad'});
 if(has(it))return{t:'logo '+(SRC[it.src]||''),c:'ok'};
 if(it.url)return{t:'logo will download after 5 s of listening',c:'ok'};
 if(it.st==3)return{t:'no logo found',c:'bad'};
 if(it.st==4)return{t:'the images found are not usable'+(RS[it.r]?' ('+RS[it.r]+')':''),c:'bad'};
 if(it.st==5)return{t:'error'+(RS[it.r]?': '+RS[it.r]:'')+', will retry later',c:'bad'};
 return{t:'not searched yet (the radio searches after 15 s of listening)',c:''};}
async function post(params){const r=await fetch('/logos/cmd',{method:'POST',body:new URLSearchParams(params)});return r.ok;}
// The radio is polled rarely (30 s) and not at all when the tab is hidden. /logos/info does not read flash.
async function load(){
 clearTimeout(timer);
 if(document.hidden)return;
 let txt;
 try{const r=await fetch('/logos/info',{cache:'no-store'});
  if(r.status==503){$('curSt').textContent='The radio is updating firmware or files, the panel will wait...';timer=setTimeout(load,30000);return;}
  txt=await r.text();data=JSON.parse(txt);}catch(e){$('curSt').textContent='Error reading from the radio';timer=setTimeout(load,60000);return;}
 let chg=txt!==lastTxt;
 if(waitN){const r=data.res||{};
  if(r.n==waitN&&data.cmd!=waitN){noteN=waitN;note=RES[r.r]||'';waitN=0;chg=true;}
  else if(Date.now()-waitAt>300000){waitN=0;chg=true;}}
 if(chg){lastTxt=txt;render();}
 timer=setTimeout(load,waitN?3000:(data.busy?5000:30000));}
document.addEventListener('visibilitychange',()=>{if(!document.hidden)load();});
function shown(){if(sel&&data.cur&&sel==data.cur.n)sel=null;if(sel){const t=data.top.find(x=>x.n==sel);if(t)return t;sel=null;}return data.cur;}
function render(){
 const it=shown();
 $('curTitle').textContent=sel?'selected station':(data.playing?'now playing':'last played');
 $('back').classList.toggle('hidden',!sel);
 $('acts').classList.toggle('hidden',!it);
 if(!it){$('curImg').innerHTML='—';$('curName').textContent='The radio is not playing a station from the list';$('curSt').textContent='';}
 else{
  $('curImg').innerHTML=has(it)?'<img src="'+img(it)+'">':'none';
  $('curName').textContent=it.n+'. '+it.name;
  const st=stText(it);let t=st.t;
  if(noteN==it.n&&note)t=note;
  if(waitN==it.n)t='waiting for the radio...';
  if(data.busy&&data.busy.startsWith(it.n+'. '))t='the radio is searching for a logo now...';
  $('curSt').textContent=t+(it.min?' · listened '+it.min+' min':'');$('curSt').className='st '+st.c;
  $('del').classList.toggle('hidden',it.st==2&&!it.file);}
 const rows=[];
 data.top.forEach((t,i)=>{rows.push('<div class="row'+(t.n==sel?' sel':'')+'" data-n="'+t.n+'"><div class="rk">'+(i+1)+'.</div><div class="logo">'+
  (has(t)?'<img loading="lazy" src="'+img(t)+'">':'none')+'</div><div class="nm">'+esc(t.name)+'</div><div class="min">'+t.min+' min</div></div>');});
 $('list').innerHTML=rows.length?rows.join(''):'<div class="hint" style="margin:12px">No data yet: a station appears here after 2 min of listening.</div>';}
$('list').addEventListener('click',e=>{const r=e.target.closest('.row');if(!r)return;sel=+r.dataset.n;render();window.scrollTo({top:0,behavior:'smooth'});});
$('backA').onclick=()=>{sel=null;render();};
$('again').onclick=async()=>{const it=shown();if(!it)return;note='';noteN=0;
 let ok=false;try{ok=await post({a:'one',n:it.n});}catch(e){}
 if(!ok){$('curSt').textContent='The radio did not accept the command (busy with an upload?), try again in a moment';$('curSt').className='st bad';return;}
 waitN=it.n;waitAt=Date.now();render();setTimeout(load,1500);};
$('del').onclick=async()=>{const it=shown();if(!it)return;if(!confirm('Delete the logo of '+it.name+'? The radio will not search for it (unless you click search again).'))return;note='';noteN=0;let ok=false;try{ok=await post({a:'del',k:it.k});}catch(e){}
 if(!ok){$('curSt').textContent='The radio did not accept the command (busy with an upload?), try again in a moment';$('curSt').className='st bad';return;}
 load();};
$('up').onclick=()=>{if(!shown())return;$('file').value='';$('file').click();};
$('done').onclick=()=>{window.location.href='/';};
$('file').onchange=async()=>{const f=$('file').files[0];const it=shown();if(!f||!it)return;const upKey=it.k;
 const url=URL.createObjectURL(f);const im=new Image();
 im.onload=async()=>{
  let w=im.naturalWidth||im.width,h=im.naturalHeight||im.height;if(!w||!h){w=h=256;}
  // scaling down in steps (better quality than one jump)
  let src=im,sw=w,sh=h;
  const S=SLW;
  while(Math.min(sw,sh)>2*S){const c=document.createElement('canvas');c.width=Math.max(1,Math.round(sw/2));c.height=Math.max(1,Math.round(sh/2));
   const x=c.getContext('2d');x.imageSmoothingQuality='high';x.drawImage(src,0,0,c.width,c.height);src=c;sw=c.width;sh=c.height;}
  const c=document.createElement('canvas');c.width=S;c.height=S;const x=c.getContext('2d');
  x.fillStyle=bg;x.fillRect(0,0,S,S);x.imageSmoothingQuality='high';
  const s=Math.max(S/sw,S/sh),tw=Math.round(sw*s),th=Math.round(sh*s);
  x.drawImage(src,Math.floor((S-tw)/2),Math.floor((S-th)/2),tw,th);
  const p=x.getImageData(0,0,S,S).data;const out=new Uint16Array(S*S);
  for(let i=0;i<S*S;i++){const r=p[i*4],g=p[i*4+1],b=p[i*4+2];out[i]=((r&0xF8)<<8)|((g&0xFC)<<3)|(b>>3);}
  URL.revokeObjectURL(url);
  const r=await fetch('/logos/upload?k='+upKey,{method:'POST',headers:{'Content-Type':'application/octet-stream'},body:out.buffer});
  if(!r.ok)alert('Logo upload failed');load();};
 im.onerror=()=>{URL.revokeObjectURL(url);alert('The browser cannot open this file');};
 im.src=url;};
fetch('/theme').then(r=>r.json()).then(t=>{if(t.background)bg=t.background;}).catch(()=>{});
load();
</script>
</body>
</html>
)rawliteral";
