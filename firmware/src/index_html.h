#pragma once
static const char INDEX_HTML[] = R"html(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><title>Lamp</title>
<meta name="viewport" content="width=device-width,initial-scale=1">
<style>
:root{color-scheme:dark}
body{font:16px system-ui,sans-serif;background:#16181c;color:#e8e8ea;max-width:32rem;margin:0 auto;padding:1rem}
header{display:flex;align-items:center;gap:.75rem;margin-bottom:1rem}
h1{font-size:1.2rem;margin:0;flex:1}
button{font:inherit;color:inherit;background:#2a2d34;border:2px solid transparent;border-radius:.5rem;padding:.6rem 1rem;cursor:pointer}
button[aria-pressed=true]{border-color:#e8e8ea}
label{display:grid;grid-template-columns:6rem 1fr 2.5rem;gap:.75rem;align-items:center;margin:.9rem 0}
input{width:100%;height:1.8rem}
output{text-align:right;font-variant-numeric:tabular-nums}
#swatch{height:2.5rem;border-radius:.5rem}
#maps{display:grid;grid-template-columns:repeat(auto-fill,minmax(8.5rem,1fr));gap:.5rem;margin-top:1rem}
#maps button{padding:.4rem;text-align:left;font-size:.85rem}
#maps i{display:block;height:1.6rem;border-radius:.3rem;margin-bottom:.3rem}
#offline{color:#ffb454;font-size:.85rem}
[hidden]{display:none!important}
</style></head><body>
<header><h1>Lamp</h1><span id="offline">connecting…</span><button id="power">On</button></header>
<nav><button id="tab-rgb">RGB</button> <button id="tab-cmap">Colormaps</button></nav>
<label>Brightness<input type="range" id="a" max="255"><output></output></label>
<section id="rgb">
<label>Red<input type="range" id="r" max="255"><output></output></label>
<label>Green<input type="range" id="g" max="255"><output></output></label>
<label>Blue<input type="range" id="b" max="255"><output></output></label>
<div id="swatch"></div>
<p><button id="white">White</button></p>
</section>
<section id="cmap" hidden>
<label>Repeats<input type="range" id="nmaps" min="1" max="60"><output></output></label>
<label>Speed<input type="range" id="speed" max="20"><output></output></label>
<div id="maps"></div>
</section>
<script>
const $=id=>document.getElementById(id), sliders=['r','g','b','a','nmaps','speed'];
let ws, st=null, tab='rgb', busy=0, timer=null;
const send=c=>{ if(ws&&ws.readyState===1) ws.send(c); };
const val=id=>$(id).value;
const rgbCmd=()=>['rgb',val('r'),val('g'),val('b'),val('a')].join('/');
const colourCmd=()=>st&&st.white?'white/1/'+val('a'):rgbCmd();
const cmapCmd=n=>['cmap',n,val('a'),val('nmaps'),val('speed')].join('/');
function labels(){
  for(const id of sliders) $(id).nextElementSibling.value=val(id);
  $('swatch').style.background=`rgb(${val('r')},${val('g')},${val('b')})`;
}
function showTab(t){
  tab=t; $('rgb').hidden=t!=='rgb'; $('cmap').hidden=t!=='cmap';
  $('tab-rgb').setAttribute('aria-pressed',t==='rgb');
  $('tab-cmap').setAttribute('aria-pressed',t==='cmap');
}
function render(s){
  const modeChanged=!st||st.mode!==s.mode; st=s;
  if(modeChanged) showTab(s.mode);
  $('power').textContent=s.on?'On':'Off';
  $('power').setAttribute('aria-pressed',s.on);
  $('white').setAttribute('aria-pressed',s.mode==='rgb'&&s.white);
  for(const b of $('maps').children)
    b.setAttribute('aria-pressed',s.mode==='cmap'&&b.dataset.name===s.cmap);
  if(Date.now()<busy) return; // don't move sliders under the user's finger
  [$('r').value,$('g').value,$('b').value,$('a').value]=s.colors;
  $('nmaps').value=s.nmaps; $('speed').value=s.speed; labels();
}
function changed(id){
  labels(); busy=Date.now()+600;
  if(timer) return;
  timer=setTimeout(()=>{ timer=null; if(!st) return;
    const useMap=['nmaps','speed'].includes(id)||(id==='a'&&st.mode==='cmap');
    send(useMap?cmapCmd(st.cmap):id==='a'?colourCmd():rgbCmd());
  },40);
}
for(const id of sliders) $(id).addEventListener('input',()=>changed(id));
$('power').onclick=()=>send('power/toggle');
$('tab-rgb').onclick=()=>{ showTab('rgb'); send(colourCmd()); };
$('white').onclick=()=>send('white/toggle/'+val('a'));
$('tab-cmap').onclick=()=>{ showTab('cmap'); if(st) send(cmapCmd(st.cmap)); };
function connect(){
  ws=new WebSocket(`ws://${location.host}/ws`);
  ws.onopen=()=>{ $('offline').hidden=true; };
  ws.onmessage=e=>render(JSON.parse(e.data));
  ws.onclose=()=>{ $('offline').textContent='reconnecting…'; $('offline').hidden=false; setTimeout(connect,1500); };
}
fetch('/api/cmaps').then(r=>r.json()).then(list=>{
  for(const [name,...stops] of list){
    const b=document.createElement('button'), i=document.createElement('i');
    i.style.background=`linear-gradient(90deg,${stops})`;
    b.dataset.name=name; b.append(i,name); b.onclick=()=>send(cmapCmd(name));
    $('maps').append(b);
  }
  if(st) render(st);
});
labels(); showTab('rgb'); connect();
</script></body></html>)html";
