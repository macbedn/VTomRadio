// (MB) Strona panelu WWW: /logos.html – logo stacji. Wbudowana w program (bez wgrywania systemu plików).
// U góry stacja, która gra (albo wybrana z rankingu): podgląd i przyciski. Niżej 20 najczęściej słuchanych stacji.
// Wygląd jak inne podstrony panelu: style.css + theme.css z radia, logo radia u góry, przycisk "done" na dole.
#pragma once
#include <Arduino.h>
#include "stationlogo.h"
#define SL_HTML_STR2(x) #x
#define SL_HTML_STR(x)  SL_HTML_STR2(x) // rozmiar logo wstawiony do skryptu strony

const char stationlogo_html[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="pl">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>VTom Radio - logo stacji</title>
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
<h2 class="pagetitle" style="padding:0;">Logo stacji</h2>
<section>
<div class="title"><span id="curTitle">gra teraz</span></div>
<div class="cur"><div class="big" id="curImg">brak</div><div class="name"><b id="curName">...</b><span class="st" id="curSt"></span></div></div>
<div class="lg-actions" id="acts">
<div class="fb" id="up" title="Własny obrazek z komputera lub telefonu; radio go nigdy samo nie zmieni">wgraj plik</div>
<div class="fb" id="del" title="Ta stacja zostaje bez logo, radio nie będzie go szukać">usuń</div>
<div class="fb" id="again" title="Radio szuka logo tej stacji od nowa">szukaj od nowa</div>
</div>
<div id="back" class="hidden"><a id="backA">wróć do stacji, która gra</a></div>
</section>
<section>
<div class="title"><span>najczęściej słuchane (30 dni)</span></div>
<div class="hint">Minuty z ostatnich 30 dni, stacja liczy się po 2 min słuchania. Logo tych stacji zostaje w radiu na stałe. Kliknij stację, żeby zmienić jej logo.</div>
<div id="list"></div>
</section>
<details>
<summary>jak radio szuka logo</summary>
<p>Radio szuka logo tylko dla stacji, której słuchasz: po 15 s grania sprawdza nagłówek strumienia, bazę radio-browser.info,
laut.fm i stronę internetową stacji. Gdy zna już adres logo, po 5 s grania pobiera sam obrazek. Całej listy stacji
nie przegląda, żeby nie zakłócać dźwięku.</p>
<p>Na stałe w pamięci radia zostaje logo 20 najczęściej słuchanych stacji i logo wgrane ręcznie. Pozostałe radio trzyma
do wyłączenia (40 ostatnich) i w razie potrzeby pobiera ponownie.</p>
<p>Gdy radio wzięło błędne logo (np. wspólne logo sieci kilku stacji), zapisz właściwy obrazek ze strony stacji
i użyj <b>wgraj plik</b>. Przeglądarka sama go zmniejszy (także SVG, WebP, ICO).</p>
</details>
<input type="file" id="file" accept="image/*" style="display:none">
</div>
<div class="fb done" id="done">done</div>
<div id="copy">powered by <a target="_blank" href="https://github.com/VaraiTamas/VTomRadio.git">VTom Radio</a><span id="version"></span></div>
<script>
)rawliteral" "const SLW=" SL_HTML_STR(SLOGO_W) ";" R"rawliteral(
const SRC={1:'z nagłówka stacji (icy-logo)',2:'z bazy radio-browser',3:'z bazy radio-browser (po nazwie)',4:'wgrane ręcznie',5:'ze strony stacji',6:'z laut.fm'};
const RS={1:'nieobsługiwany format',2:'JPG progresywny',3:'za małe',4:'zbyt wydłużone',5:'za duże',6:'nie da się otworzyć',7:'niewidoczne na tle',8:'jednolita plama koloru',9:'błąd pobierania',10:'brak miejsca w radiu',11:'brak pamięci RAM'};
let data=null,sel=null,bg='#000000',timer=null,lastTxt='';
const $=id=>document.getElementById(id);
if(typeof fwVersion!=='undefined')$('version').innerText=` | v${fwVersion}`;
fetch('logo.svg').then(r=>r.ok?r.text():'').then(s=>{if(s)$('logo').innerHTML=s;}).catch(()=>{});
function esc(s){return s.replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));}
function has(it){return it.file||it.mem;}
function img(it){return '/logos/img?k='+it.k+'&v='+it.ver+(it.file?'':'m');}
function stText(it){
 if(it.st==2)return it.file?{t:'wgrane ręcznie',c:'ok'}:{t:'bez logo (usunięte, radio go nie szuka)',c:'bad'};
 if(has(it))return{t:'logo '+(SRC[it.src]||''),c:'ok'};
 if(it.st==1&&it.url)return{t:'logo pobierze się po 5 s słuchania',c:'ok'};
 if(it.st==3)return{t:'nie znaleziono logo',c:'bad'};
 if(it.st==4)return{t:'znalezione obrazki się nie nadają'+(RS[it.r]?' ('+RS[it.r]+')':''),c:'bad'};
 if(it.st==5)return{t:'błąd'+(RS[it.r]?': '+RS[it.r]:'')+', spróbuje później',c:'bad'};
 return{t:'jeszcze nie szukano (radio szuka po 15 s słuchania)',c:''};}
async function post(params){const r=await fetch('/logos/cmd',{method:'POST',body:new URLSearchParams(params)});return r.ok;}
// Radio odpytywane rzadko (30 s) i wcale, gdy karta jest ukryta. /logos/info nie czyta pamięci flash.
async function load(){
 clearTimeout(timer);
 if(document.hidden)return;
 let txt;
 try{const r=await fetch('/logos/info',{cache:'no-store'});
  if(r.status==503){$('curSt').textContent='Radio wgrywa program lub pliki, panel poczeka...';timer=setTimeout(load,30000);return;}
  txt=await r.text();data=JSON.parse(txt);}catch(e){$('curSt').textContent='Błąd odczytu z radia';timer=setTimeout(load,60000);return;}
 if(txt!==lastTxt){lastTxt=txt;render();}
 timer=setTimeout(load,data.busy?5000:30000);}
document.addEventListener('visibilitychange',()=>{if(!document.hidden)load();});
function shown(){if(sel&&data.cur&&sel==data.cur.n)sel=null;if(sel){const t=data.top.find(x=>x.n==sel);if(t)return t;sel=null;}return data.cur;}
function render(){
 const it=shown();
 $('curTitle').textContent=sel?'wybrana stacja':(data.playing?'gra teraz':'ostatnio grana');
 $('back').classList.toggle('hidden',!sel);
 $('acts').classList.toggle('hidden',!it);
 if(!it){$('curImg').innerHTML='—';$('curName').textContent='Radio nie gra stacji z listy';$('curSt').textContent='';}
 else{
  $('curImg').innerHTML=has(it)?'<img src="'+img(it)+'">':'brak';
  $('curName').textContent=it.n+'. '+it.name;
  const st=stText(it);let t=st.t;if(data.busy&&data.busy.startsWith(it.n+'. '))t='radio szuka teraz logo...';
  $('curSt').textContent=t+(it.min?' · słuchane '+it.min+' min':'');$('curSt').className='st '+st.c;
  $('del').classList.toggle('hidden',it.st==2&&!it.file);}
 const rows=[];
 data.top.forEach((t,i)=>{rows.push('<div class="row'+(t.n==sel?' sel':'')+'" data-n="'+t.n+'"><div class="rk">'+(i+1)+'.</div><div class="logo">'+
  (has(t)?'<img loading="lazy" src="'+img(t)+'">':'brak')+'</div><div class="nm">'+esc(t.name)+'</div><div class="min">'+t.min+' min</div></div>');});
 $('list').innerHTML=rows.length?rows.join(''):'<div class="hint" style="margin:12px">Jeszcze brak danych: stacja trafi tutaj po 2 min słuchania.</div>';}
$('list').addEventListener('click',e=>{const r=e.target.closest('.row');if(!r)return;sel=+r.dataset.n;render();window.scrollTo({top:0,behavior:'smooth'});});
$('backA').onclick=()=>{sel=null;render();};
$('again').onclick=async()=>{const it=shown();if(!it)return;await post({a:'one',n:it.n});setTimeout(load,1500);};
$('del').onclick=async()=>{const it=shown();if(!it)return;if(!confirm('Usunąć logo stacji '+it.name+'? Radio nie będzie go szukać (chyba że klikniesz szukaj od nowa).'))return;await post({a:'del',k:it.k});load();};
$('up').onclick=()=>{if(!shown())return;$('file').value='';$('file').click();};
$('done').onclick=()=>{window.location.href='/';};
$('file').onchange=async()=>{const f=$('file').files[0];const it=shown();if(!f||!it)return;const upKey=it.k;
 const url=URL.createObjectURL(f);const im=new Image();
 im.onload=async()=>{
  let w=im.naturalWidth||im.width,h=im.naturalHeight||im.height;if(!w||!h){w=h=256;}
  // pomniejszanie stopniami (lepsza jakość niż jednym skokiem)
  let src=im,sw=w,sh=h;
  const S=SLW;
  while(Math.max(sw,sh)>2*S){const c=document.createElement('canvas');c.width=Math.max(1,Math.round(sw/2));c.height=Math.max(1,Math.round(sh/2));
   const x=c.getContext('2d');x.imageSmoothingQuality='high';x.drawImage(src,0,0,c.width,c.height);src=c;sw=c.width;sh=c.height;}
  const c=document.createElement('canvas');c.width=S;c.height=S;const x=c.getContext('2d');
  x.fillStyle=bg;x.fillRect(0,0,S,S);x.imageSmoothingQuality='high';
  const s=Math.min(S/sw,S/sh),tw=Math.round(sw*s),th=Math.round(sh*s);
  x.drawImage(src,Math.floor((S-tw)/2),Math.floor((S-th)/2),tw,th);
  const p=x.getImageData(0,0,S,S).data;const out=new Uint16Array(S*S);
  for(let i=0;i<S*S;i++){const r=p[i*4],g=p[i*4+1],b=p[i*4+2];out[i]=((r&0xF8)<<8)|((g&0xFC)<<3)|(b>>3);}
  URL.revokeObjectURL(url);
  const r=await fetch('/logos/upload?k='+upKey,{method:'POST',headers:{'Content-Type':'application/octet-stream'},body:out.buffer});
  if(!r.ok)alert('Nie udało się wgrać logo');load();};
 im.onerror=()=>{URL.revokeObjectURL(url);alert('Przeglądarka nie umie otworzyć tego pliku');};
 im.src=url;};
fetch('/theme').then(r=>r.json()).then(t=>{if(t.background)bg=t.background;}).catch(()=>{});
load();
</script>
</body>
</html>
)rawliteral";
