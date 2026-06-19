// =============================================================
//  web_ui.h — Front-end (HTML + CSS + JS) served from PROGMEM.
//  Kept separate so the UI can be edited without touching C++.
//
//  Key UI behaviours implemented here:
//   * Live stream wrapper has a FIXED aspect-ratio box, so the
//     displayed size stays consistent regardless of resolution.
//   * Resolution & quality changes do NOT alter the HUD layout.
//   * Settings load from the server on page open (persistence),
//     so a fresh browser shows the device's real current state.
//   * Gallery shows larger images, each with a Delete button,
//     newest-first, and lazy-loads on scroll.
// =============================================================
#ifndef WEB_UI_H
#define WEB_UI_H

#include <Arduino.h>

static const char INDEX_HTML[] PROGMEM = R"HTML(
<!DOCTYPE html><html lang="en"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>ESP32-CAM</title>
<style>
:root{
  --bg:#0f1115; --card:#1a1d24; --line:#232732; --accent:#4f8cff;
  --txt:#e6e9ef; --mut:#8b93a7; --ok:#39d98a; --warn:#ff5c5c;
}
*{box-sizing:border-box;margin:0;font-family:system-ui,Segoe UI,Roboto,sans-serif}
body{background:var(--bg);color:var(--txt)}

/* ---- Header / metrics HUD (layout is fixed, never shifts) ---- */
header{position:sticky;top:0;z-index:5;background:#13161c;
  border-bottom:1px solid var(--line);padding:10px 14px}
.metrics{display:flex;gap:10px;flex-wrap:wrap;align-items:center;font-size:13px}
.metric{background:var(--card);padding:6px 11px;border-radius:8px;
  display:flex;gap:6px;align-items:center;white-space:nowrap}
.metric b{color:var(--accent)}
.bar{width:54px;height:6px;background:#2a2f3a;border-radius:3px;overflow:hidden}
.bar i{display:block;height:100%;width:0;background:var(--accent);transition:width .4s}
.dot{width:9px;height:9px;border-radius:50%;background:var(--warn)}
.dot.on{background:var(--ok)}
.tabs{display:flex;gap:8px;margin-top:10px}
.tab{flex:0 0 auto;background:var(--card);border:1px solid var(--line);
  color:var(--mut);padding:8px 16px;border-radius:8px;cursor:pointer;font-size:14px}
.tab.active{color:#fff;border-color:var(--accent);background:#1f2733}

main{padding:16px;max-width:1100px;margin:0 auto}
.controls{display:flex;gap:10px;flex-wrap:wrap;margin-bottom:14px;align-items:center}
button{background:var(--accent);border:0;color:#fff;padding:9px 16px;
  border-radius:8px;cursor:pointer;font-size:14px}
button.off{background:#2a2f3a}
button.danger{background:var(--warn)}
select{background:var(--card);color:var(--txt);border:1px solid #2a2f3a;
  padding:8px;border-radius:8px}
label.fld{display:flex;gap:6px;align-items:center;color:var(--mut);font-size:13px}

/* ---- FIXED-SIZE stream box: keeps a 4:3 area no matter the
        camera resolution, so the picture never jumps around. ---- */
#stage{background:#000;border-radius:12px;overflow:hidden;width:100%;
  aspect-ratio:4/3;display:flex;justify-content:center;align-items:center}
#stage img{width:100%;height:100%;object-fit:contain;display:block}
.placeholder{color:var(--mut);text-align:center;padding:20px}

/* ---- Gallery: larger cards, responsive grid ---- */
.gallery{display:grid;gap:14px;
  grid-template-columns:repeat(auto-fill,minmax(240px,1fr))}
.shot{background:var(--card);border:1px solid var(--line);
  border-radius:12px;overflow:hidden;display:flex;flex-direction:column}
.shot img{width:100%;aspect-ratio:4/3;object-fit:cover;background:#000;display:block}
.shot .row{display:flex;justify-content:space-between;align-items:center;padding:8px 10px}
.shot .cap{font-size:13px;color:var(--mut)}
.shot .del{background:transparent;color:var(--warn);border:1px solid var(--warn);
  padding:5px 10px;font-size:12px;border-radius:7px}

.hidden{display:none}
#loadMore{margin:18px auto;display:block}
@media(max-width:480px){
  .gallery{grid-template-columns:1fr}
  .metric{font-size:12px;padding:5px 9px}
}
</style></head><body>

<header>
  <div class="metrics">
    <div class="metric">🌡 <b id="temp">--</b>°C</div>
    <div class="metric">CPU0 <div class="bar"><i id="b0"></i></div><b id="c0">--</b>%</div>
    <div class="metric">CPU1 <div class="bar"><i id="b1"></i></div><b id="c1">--</b>%</div>
    <div class="metric">Res <b id="res">--</b></div>
    <div class="metric">SD <div class="dot" id="sd"></div></div>
    <div class="metric">Motion <div class="dot" id="md"></div> <span id="score">0</span>%</div>
  </div>
  <div class="tabs">
    <div class="tab active" data-t="live">Live Stream</div>
    <div class="tab" data-t="gallery">Motion Gallery</div>
  </div>
</header>

<main>
  <!-- ============ LIVE ============ -->
  <section id="live">
    <div class="controls">
      <button id="streamBtn" class="off">▶ Start Stream</button>
      <button id="motionBtn" class="off">Motion: OFF</button>
      <label class="fld">Res
        <select id="resSel">
          <option>QVGA</option><option>CIF</option><option>VGA</option>
          <option>SVGA</option><option>XGA</option><option>SXGA</option><option>UXGA</option>
        </select>
      </label>
      <label class="fld">Quality
        <select id="qSel">
          <option value="8">High</option>
          <option value="12">Medium</option>
          <option value="20">Low</option>
        </select>
      </label>
    </div>
    <div id="stage"><div class="placeholder">Stream is stopped. Press Start.</div></div>
  </section>

  <!-- ============ GALLERY ============ -->
  <section id="gallery" class="hidden">
    <div class="controls">
      <button id="refresh">↻ Refresh</button>
      <span class="metric"><b id="gcount">0</b> captures</span>
    </div>
    <div class="gallery" id="grid"></div>
    <button id="loadMore" class="hidden">Load more</button>
  </section>
</main>

<script>
const $=id=>document.getElementById(id);
let streamOn=false;

/* ---------- Tab switching ---------- */
document.querySelectorAll('.tab').forEach(t=>t.onclick=()=>{
  document.querySelectorAll('.tab').forEach(x=>x.classList.remove('active'));
  t.classList.add('active');
  const gallery=t.dataset.t==='gallery';
  $('live').classList.toggle('hidden',gallery);
  $('gallery').classList.toggle('hidden',!gallery);
  if(gallery) resetGallery();
});

/* ---------- Load current device state on page open ----------
   This makes the UI reflect persisted settings even after a
   browser refresh / new client. */
async function loadState(){
  try{
    const m=await (await fetch('/api/metrics')).json();
    $('res').textContent=m.res;
    $('resSel').value=m.res;
    $('qSel').value=m.quality;
    setMotionUI(m.motion===1);
  }catch(e){}
}

/* ---------- Live stream toggle ---------- */
$('streamBtn').onclick=async()=>{
  streamOn=!streamOn;
  await fetch('/api/stream?on='+(streamOn?1:0));
  if(streamOn){
    $('stage').innerHTML='<img src="/stream?t='+Date.now()+'">';
    $('streamBtn').textContent='⏹ Stop Stream';
    $('streamBtn').classList.remove('off');
  }else{
    $('stage').innerHTML='<div class="placeholder">Stream is stopped. Press Start.</div>';
    $('streamBtn').textContent='▶ Start Stream';
    $('streamBtn').classList.add('off');
  }
};

/* ---------- Motion toggle ---------- */
function setMotionUI(on){
  $('motionBtn').textContent='Motion: '+(on?'ON':'OFF');
  $('motionBtn').classList.toggle('off',!on);
  $('motionBtn').dataset.on=on?1:0;
}
$('motionBtn').onclick=async()=>{
  const on=$('motionBtn').dataset.on!=='1';
  await fetch('/api/motion?on='+(on?1:0));
  setMotionUI(on);
};

/* ---------- Resolution change (persists server-side) ----------
   The stream <img> stays in the fixed 4:3 box, so the displayed
   size does NOT change — only the underlying frame resolution. */
$('resSel').onchange=async e=>{
  await fetch('/api/resolution?size='+e.target.value);
  $('res').textContent=e.target.value;
};

/* ---------- Quality change (persists server-side) ---------- */
$('qSel').onchange=async e=>{
  await fetch('/api/quality?q='+e.target.value);
};

/* ---------- Metrics polling (every 2s) ---------- */
async function poll(){
  try{
    const m=await (await fetch('/api/metrics')).json();
    $('temp').textContent=m.temp.toFixed(1);
    $('c0').textContent=m.core0; $('b0').style.width=m.core0+'%';
    $('c1').textContent=m.core1; $('b1').style.width=m.core1+'%';
    $('res').textContent=m.res;
    $('score').textContent=m.score;
    $('sd').classList.toggle('on',m.sd===1);
    $('md').classList.toggle('on',m.motion===1);
  }catch(e){}
}
setInterval(poll,2000);

/* ---------- Gallery (lazy load + delete) ---------- */
let offset=0,total=0,loading=false;
const PAGE=9;

function prettyDate(name){
  const m=name.match(/M_(\d{4})(\d{2})(\d{2})_(\d{2})(\d{2})(\d{2})/);
  return m? `${m[1]}-${m[2]}-${m[3]}  ${m[4]}:${m[5]}:${m[6]}` : name;
}
function resetGallery(){ offset=0; total=0; $('grid').innerHTML=''; loadPage(); }

async function loadPage(){
  if(loading) return; loading=true;
  try{
    const d=await (await fetch(`/api/list?offset=${offset}&count=${PAGE}`)).json();
    total=d.total; $('gcount').textContent=total;
    d.files.forEach(addCard);
    offset+=d.files.length;
    $('loadMore').classList.toggle('hidden',offset>=total);
  }catch(e){}
  loading=false;
}
function addCard(f){
  const div=document.createElement('div');
  div.className='shot';
  div.innerHTML=`
    <img loading="lazy" src="/api/img?f=${f}">
    <div class="row">
      <span class="cap">${prettyDate(f)}</span>
      <button class="del">Delete</button>
    </div>`;
  div.querySelector('.del').onclick=async()=>{
    if(!confirm('Delete this capture?')) return;
    const r=await (await fetch('/api/delete?f='+f)).json();
    if(r.ok){ div.remove(); total--; $('gcount').textContent=total; }
  };
  $('grid').appendChild(div);
}
$('loadMore').onclick=loadPage;
$('refresh').onclick=resetGallery;
window.addEventListener('scroll',()=>{
  if(!$('gallery').classList.contains('hidden') &&
     window.innerHeight+window.scrollY>=document.body.offsetHeight-200 &&
     offset<total) loadPage();
});

/* ---------- Boot ---------- */
loadState();
poll();
</script></body></html>
)HTML";

#endif