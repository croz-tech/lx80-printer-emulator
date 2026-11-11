// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Single-page web interface served at "/".
//
// One self-contained HTML file (styles and script inline, no external files,
// so it also works on the setup access point without internet). It has four
// tabs:
//   Prints    stored jobs with thumbnails, viewer, download and delete;
//             storage gauge; self-test page; print an uploaded file.
//   Settings  output, sound, DIP switches and device settings.
//   Network   join a Wi-Fi network (with scan) or forget it.
//   Status    firmware, uptime, clock, port and memory figures.
// All data comes from the JSON API in web.cpp. The status is polled every
// 3 s, and the file list every 5 s while a job is printing.
//
// The text is stored in flash (PROGMEM) as a C++ raw string literal, so it
// can be edited here as ordinary HTML.
#pragma once
#include <pgmspace.h>

static const char INDEX_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>LX-80 Printer Emulator</title>
<style>
:root{--bg:#f4f3ef;--card:#fff;--ink:#1d1d1b;--muted:#6b6a65;--line:#dedcd5;--accent:#2f5d8a;--accent-ink:#fff;--warn:#a5481c;--ok:#2e7d4f;--bar:#e9e7e0}
@media (prefers-color-scheme:dark){:root{--bg:#161615;--card:#20201e;--ink:#ecebe6;--muted:#9c9a93;--line:#34332f;--accent:#7fb0de;--accent-ink:#10161c;--warn:#e38a5c;--ok:#6cc08f;--bar:#2c2b28}}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--ink);font:15px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
header{padding:16px;max-width:960px;margin:auto;display:flex;flex-wrap:wrap;gap:8px 16px;align-items:center}
header h1{font:600 20px ui-monospace,Menlo,Consolas,monospace;margin:0;letter-spacing:.5px}
.chips{display:flex;gap:6px;flex-wrap:wrap;margin-left:auto}
.chip{font-size:12px;padding:3px 9px;border-radius:99px;border:1px solid var(--line);background:var(--card);color:var(--muted)}
.chip.ok{color:var(--ok);border-color:currentColor}.chip.warn{color:var(--warn);border-color:currentColor}
main{max-width:960px;margin:auto;padding:0 16px 40px}
nav{display:flex;gap:4px;border-bottom:1px solid var(--line);margin-bottom:16px;overflow-x:auto}
nav button{background:none;border:0;border-bottom:2px solid transparent;color:var(--muted);padding:10px 12px;font:inherit;cursor:pointer}
nav button.on{color:var(--ink);border-bottom-color:var(--accent)}
.card{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:16px;margin-bottom:14px}
.card h2{font-size:15px;margin:0 0 12px}
.storage{display:flex;align-items:center;gap:12px;flex-wrap:wrap}
.bar{flex:1;min-width:160px;height:10px;background:var(--bar);border-radius:99px;overflow:hidden}
.bar>div{height:100%;background:var(--accent);width:0}
.bar.full>div{background:var(--warn)}
.muted{color:var(--muted)}.small{font-size:13px}
button.btn,label.btn{font:inherit;font-size:14px;padding:7px 13px;border-radius:7px;border:1px solid var(--line);background:var(--card);color:var(--ink);cursor:pointer;display:inline-block}
.btn.primary{background:var(--accent);color:var(--accent-ink);border-color:var(--accent)}
.btn.danger{color:var(--warn)}
.row{display:flex;gap:8px;flex-wrap:wrap;align-items:center}
.job{border-top:1px solid var(--line);padding:12px 0}
.job:first-child{border-top:0;padding-top:0}
.jobhead{display:flex;gap:8px;align-items:baseline;flex-wrap:wrap;margin-bottom:8px}
.jobhead b{font-family:ui-monospace,Menlo,Consolas,monospace}
.files{display:flex;gap:10px;flex-wrap:wrap}
.file{border:1px solid var(--line);border-radius:8px;padding:8px;width:150px;font-size:12px}
.file .thumb{display:block;width:132px;height:170px;object-fit:cover;object-position:top;background:#fff;border:1px solid var(--line);border-radius:4px;cursor:zoom-in;margin-bottom:6px}
.file .icon{width:132px;height:170px;display:flex;align-items:center;justify-content:center;border:1px dashed var(--line);border-radius:4px;margin-bottom:6px;font:600 18px ui-monospace,monospace;color:var(--muted);cursor:pointer}
.file a{color:var(--accent)}
.file .acts{display:flex;justify-content:space-between;margin-top:4px}
.linkbtn{background:none;border:0;padding:0;font:inherit;color:var(--warn);cursor:pointer}
form .grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(260px,1fr));gap:10px 18px}
.field{display:flex;flex-direction:column;gap:4px}
.field>span{font-size:13px;color:var(--muted)}
.check{display:flex;gap:8px;align-items:flex-start}
.check input{margin-top:3px}
input[type=text],input[type=password],input[type=number],select{font:inherit;padding:7px 9px;border:1px solid var(--line);border-radius:7px;background:var(--bg);color:var(--ink);width:100%}
input[type=range]{width:100%}
fieldset{border:0;padding:0;margin:0 0 6px}
legend{font-weight:600;margin-bottom:8px;padding:0}
table{border-collapse:collapse;width:100%}
td{padding:5px 0;border-bottom:1px solid var(--line);vertical-align:top}
td:first-child{color:var(--muted);width:42%;padding-right:12px}
.nets{margin-top:10px}
.net{display:flex;justify-content:space-between;width:100%;text-align:left;padding:8px 10px;border:1px solid var(--line);border-radius:7px;margin-bottom:6px;background:var(--bg);color:var(--ink);font:inherit;cursor:pointer}
dialog{border:1px solid var(--line);border-radius:10px;padding:0;background:var(--card);color:var(--ink);width:min(980px,96vw);max-height:92vh}
dialog::backdrop{background:#0008}
.dlghead{display:flex;justify-content:space-between;align-items:center;padding:10px 14px;border-bottom:1px solid var(--line);gap:10px}
.dlgbody{padding:14px;overflow:auto;max-height:calc(92vh - 60px)}
.dlgbody img{width:100%;background:#fff}
.dlgbody pre{margin:0;font:13px/1.35 ui-monospace,Menlo,Consolas,monospace;white-space:pre;overflow-x:auto}
#toast{position:fixed;left:50%;bottom:20px;transform:translateX(-50%);background:var(--ink);color:var(--bg);padding:9px 14px;border-radius:8px;font-size:14px;opacity:0;transition:opacity .2s;pointer-events:none;max-width:90vw}
#toast.show{opacity:1}
.hidden{display:none}
</style></head><body>
<header><h1>EPSON LX-80</h1><span class="muted small">printer emulator</span>
<div class="chips"><span class="chip" id="chipNet">…</span><span class="chip" id="chipJob">idle</span></div></header>
<main>
<div class="card storage"><b>Storage</b><div class="bar" id="bar"><div></div></div><span id="storageText" class="small muted"></span></div>
<nav><button data-tab="prints" class="on">Prints</button><button data-tab="settings">Settings</button><button data-tab="network">Network</button><button data-tab="status">Status</button></nav>

<section id="tab-prints">
<div class="card"><div class="row">
<button class="btn" id="btnTest">Print self-test page</button>
<label class="btn">Print a file…<input type="file" id="upload" class="hidden"></label>
<button class="btn" id="btnEnd">Finish current job</button>
<span style="flex:1"></span>
<button class="btn danger" id="btnDelAll">Delete all</button></div>
<p class="small muted" style="margin:10px 0 0">A job ends after the configured idle time. Each page is saved as an image; text and raw data are saved per job.</p></div>
<div class="card"><h2>Stored prints</h2><div id="jobs" class="muted">Loading…</div></div>
</section>

<section id="tab-settings" class="hidden"><form id="settingsForm">
<div class="card"><fieldset><legend>Output</legend><div class="grid">
<label class="check"><input type="checkbox" name="saveImage"><span>Save pages as images</span></label>
<label class="field"><span>Image format</span><select name="imageFormat"><option value="0">PNG (compressed, recommended)</option><option value="1">BMP (uncompressed, ~550 KB per page)</option></select></label>
<label class="check"><input type="checkbox" name="saveText"><span>Save text (.txt)</span></label>
<label class="check"><input type="checkbox" name="saveRaw"><span>Save raw printer data (.prn)</span></label>
<label class="check"><input type="checkbox" name="crop"><span>Crop page images after the last printed line</span></label>
<label class="field"><span>Paper above the first print line (top-of-form offset)</span><select name="topOffset"><option value="0">None (first line at the top edge)</option><option value="36">1/6 inch (one line)</option><option value="54">1/4 inch</option><option value="72">1/3 inch (two lines)</option><option value="108">1/2 inch (three lines)</option></select></label>
<label class="field"><span>Job ends after idle time (seconds)</span><input type="number" name="jobTimeout" min="1" max="3600"></label>
</div></fieldset></div>
<div class="card"><fieldset><legend>Sound</legend><div class="grid">
<label class="check"><input type="checkbox" name="sound"><span>Printer sound output</span></label>
<label class="field"><span>Volume <output id="volOut"></output></span><input type="range" name="volume" min="0" max="100"></label>
<label class="check"><input type="checkbox" name="realtime"><span>Print at real LX-80 speed while sound is on (host is paced like a real printer)</span></label>
</div></fieldset></div>
<div class="card"><fieldset><legend>Printer DIP switches</legend><div class="grid">
<label class="field"><span>International character set (SW 1-6..8)</span><select name="country" id="country"></select></label>
<label class="field"><span>Form length (SW 1-4)</span><select name="formLength12"><option value="0">11 inch</option><option value="1">12 inch</option></select></label>
<label class="check"><input type="checkbox" name="nlq"><span>NLQ at power-on (SW 1-2)</span></label>
<label class="check"><input type="checkbox" name="condensed"><span>Condensed at power-on (SW 1-1)</span></label>
<label class="check"><input type="checkbox" name="autoLineFeed"><span>Automatic line feed after CR (SW 2-3)</span></label>
<label class="check"><input type="checkbox" name="slashedZero"><span>Slashed zero (SW 2-1)</span></label>
<label class="check"><input type="checkbox" name="beeper"><span>Beeper enabled (SW 2-4)</span></label>
<label class="check"><input type="checkbox" name="softwareSelect"><span>Allow DC1/DC3 to select/deselect the printer (SW 2-2 off)</span></label>
</div><p class="small muted">Switch changes take effect immediately when idle, otherwise at the next reset (ESC @ or /INIT).</p></fieldset></div>
<div class="card"><fieldset><legend>Device</legend><div class="grid">
<label class="field"><span>Host name (http://<i>name</i>.local, applies after restart)</span><input type="text" name="hostname" maxlength="32"></label>
<label class="field"><span>Time zone (POSIX TZ)</span><input type="text" name="tz"></label>
</div></fieldset></div>
<div class="row"><button class="btn primary" type="submit">Save settings</button><button class="btn" type="button" id="btnReboot">Restart device</button></div>
</form></section>

<section id="tab-network" class="hidden">
<div class="card"><h2>Connection</h2><table id="netTable"></table>
<div class="row" style="margin-top:12px"><button class="btn danger" id="btnForget">Forget network (return to access-point mode)</button></div></div>
<div class="card"><h2>Join a Wi-Fi network</h2>
<form id="wifiForm"><div class="grid" style="display:grid;grid-template-columns:repeat(auto-fill,minmax(240px,1fr));gap:10px 18px">
<label class="field"><span>Network name (SSID)</span><input type="text" name="ssid" id="ssid" maxlength="32" required></label>
<label class="field"><span>Password</span><input type="password" name="pass" id="pass" maxlength="63"></label></div>
<div class="row" style="margin-top:12px"><button class="btn primary" type="submit">Connect</button><button class="btn" type="button" id="btnScan">Scan for networks</button></div></form>
<div class="nets" id="nets"></div>
<p class="small muted">After connecting, open the new address shown above (or http://<span class="hn">lx80</span>.local). If the network cannot be joined the open “<span class="apn">LX80-Printer</span>” access point comes back. Holding the reset button for 3 seconds also returns to access-point mode.</p></div>
</section>

<section id="tab-status" class="hidden"><div class="card"><h2>Device status</h2><table id="statusTable"></table></div></section>
</main>

<dialog id="viewer"><div class="dlghead"><b id="viewTitle"></b><div class="row"><a class="btn" id="viewDl">Download</a><button class="btn" id="viewClose">Close</button></div></div><div class="dlgbody" id="viewBody"></div></dialog>
<div id="toast"></div>

<script>
const $=s=>document.querySelector(s);
// ---- Helpers ----
// S: the last /api/status reply. busyFiles: a file-list request is in flight.
// S is replaced by every status poll, so state that must persist lives in its own variables:
// fileList is the list last shown on the Prints tab, lastActive whether a job was running.
let S={},busyFiles=false,fileList=[],lastActive;
// toast(): a short message at the bottom of the screen.
// api()/post(): fetch JSON, throwing the server's error message on failure.
// kb(): human-readable size. esc(): HTML-escape. rows(): fill a two-column table.
function toast(m){const t=$('#toast');t.textContent=m;t.classList.add('show');clearTimeout(t._h);t._h=setTimeout(()=>t.classList.remove('show'),2600)}
// Fetches a JSON API. A reply that is not valid JSON (typically cut off by a poor Wi-Fi link) is an error,
// never an empty object: callers such as the settings form must not mistake it for real data.
async function api(p,o){const r=await fetch(p,o);const t=await r.text();let j={};
 if(t){try{j=JSON.parse(t)}catch(e){throw new Error('Incomplete reply from the printer; please try again')}}
 if(!r.ok)throw new Error(j.error||r.statusText);return j}
const post=(p,d)=>api(p,{method:'POST',body:new URLSearchParams(d||{})});
function kb(n){return n>=1048576?(n/1048576).toFixed(2)+' MB':n>=1024?(n/1024).toFixed(1)+' KB':n+' B'}
function esc(s){return String(s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]))}
function rows(el,list){$(el).innerHTML=list.map(([k,v])=>`<tr><td>${esc(k)}</td><td>${v}</td></tr>`).join('')}
function dur(s){const d=Math.floor(s/86400),h=Math.floor(s%86400/3600),m=Math.floor(s%3600/60);return (d?d+'d ':'')+h+'h '+m+'m'}

// ---- Tabs: show the chosen section and refresh its data ----
document.querySelectorAll('nav button').forEach(b=>b.onclick=()=>{
 document.querySelectorAll('nav button').forEach(x=>x.classList.toggle('on',x===b));
 document.querySelectorAll('main>section').forEach(s=>s.classList.toggle('hidden',s.id!=='tab-'+b.dataset.tab));
 if(b.dataset.tab==='prints')loadFiles();if(b.dataset.tab==='settings')loadSettings()});

// ---- Status: header chips, storage gauge, Network and Status tables ----
async function loadStatus(){try{S=await api('/api/status')}catch(e){$('#chipNet').textContent='offline';$('#chipNet').className='chip warn';return}
 const n=S.net,f=S.fs,j=S.job,free=f.total-f.used,pct=f.total?f.used*100/f.total:0;
 $('#bar').firstElementChild.style.width=pct.toFixed(1)+'%';$('#bar').classList.toggle('full',S.storageFull||free<65536);
 $('#storageText').textContent=`${kb(free)} free of ${kb(f.total)} (${kb(f.used)} used)`+(S.storageFull?' — FULL: printer reports paper out':'');
 const cn=$('#chipNet');cn.textContent=n.sta?`Wi-Fi: ${n.ssid} · ${n.ip}`:n.ap?`Access point ${n.apSsid}`:n.state;cn.className='chip '+(n.sta?'ok':'warn');
 const cj=$('#chipJob');cj.textContent=S.paperOut?'paper out':j.active?`printing job ${j.number} · ${kb(j.bytes)}`:'idle';cj.className='chip '+(S.paperOut?'warn':j.active?'ok':'');
 document.querySelectorAll('.hn').forEach(e=>e.textContent=n.hostname);document.querySelectorAll('.apn').forEach(e=>e.textContent=n.apSsid);
 rows('#netTable',[['State',esc(n.state)],['Network',n.ssid?esc(n.ssid):'<span class="muted">not configured</span>'],['Address',n.sta?`<a href="http://${n.ip}/">${n.ip}</a> · <a href="http://${esc(n.hostname)}.local/">${esc(n.hostname)}.local</a>`:'—'],['Signal',n.sta?n.rssi+' dBm':'—'],['Access point',n.ap?`${esc(n.apSsid)} (open) · ${n.apIp}`:'off']]);
 rows('#statusTable',[['Firmware',S.version],['Uptime',dur(S.uptime)],['Clock',S.time||'<span class="muted">not set (needs internet)</span>'],['Bytes received',S.rxBytes.toLocaleString()],['Receive buffer',S.buffered+' bytes'],['Current job',j.active?`#${j.number}: ${j.bytes.toLocaleString()} bytes, ${j.pages} page image(s)`:'none'],['Jobs since start',j.completed],['Paper-out signal',S.paperOut?'<b style="color:var(--warn)">asserted</b>':'clear'],['Free memory',kb(S.heap)]]);
 if(j.active!==lastActive){lastActive=j.active;if(!$('#tab-prints').classList.contains('hidden'))loadFiles()}}

// ---- Prints: group files into jobs by name (jobNNNNN-pNN.ext), newest first ----
function parse(n){const m=n.match(/^job(\d+)(?:-p(\d+))?\.(\w+)$/);return m?{job:+m[1],page:m[2]?+m[2]:0,ext:m[3]}:{job:0,page:0,ext:n.split('.').pop()}}
async function loadFiles(){if(busyFiles)return;busyFiles=true;try{const files=await api('/api/files');const jobs={};
 for(const f of files){const p=parse(f.n);(jobs[p.job]=jobs[p.job]||[]).push(Object.assign(f,p))}
 const keys=Object.keys(jobs).map(Number).sort((a,b)=>b-a);
 fileList=files;
 if(!keys.length){$('#jobs').innerHTML='<span class="muted">No prints stored yet. Print something from the host computer, or use “Print self-test page”.</span>';return}
 $('#jobs').innerHTML=keys.map(k=>{const fl=jobs[k].sort((a,b)=>(a.ext==='txt')-(b.ext==='txt')||a.page-b.page||a.n.localeCompare(b.n));
  const t=Math.max(...fl.map(f=>f.t)),size=fl.reduce((a,f)=>a+f.s,0),busy=fl.some(f=>f.busy);
  const date=t>1600000000?new Date(t*1000).toLocaleString():'';
  return `<div class="job"><div class="jobhead"><b>${k?'Job '+k:'Other files'}</b><span class="small muted">${esc(date)} · ${kb(size)}${busy?' · printing…':''}</span><span style="flex:1"></span>${busy?'':`<button class="linkbtn small" data-deljob="${k}">Delete job</button>`}</div><div class="files">${fl.map(fileCard).join('')}</div></div>`}).join('');
 }catch(e){$('#jobs').textContent='Could not load files: '+e.message}finally{busyFiles=false}}
function fileCard(f){const u='/prints/'+encodeURIComponent(f.n),label=f.page?`Page ${f.page}`:f.ext==='txt'?'Text':f.ext==='prn'?'Raw data':f.n;
 const prev=f.ext==='png'&&!f.busy?`<img class="thumb" loading="lazy" src="${u}" data-view="${esc(f.n)}" alt="${label}">`:`<div class="icon" data-view="${esc(f.n)}">${esc(f.ext.toUpperCase())}</div>`;
 return `<div class="file">${prev}<div><b>${label}</b> <span class="muted">${kb(f.s)}</span></div><div class="acts"><a href="${u}?dl=1" download>Download</a>${f.busy?'':`<button class="linkbtn" data-del="${esc(f.n)}">Delete</button>`}</div></div>`}

// Clicks in the job list: open the viewer, delete a file or a whole job.
$('#jobs').onclick=async e=>{const t=e.target;
 if(t.dataset.view)return view(t.dataset.view);
 if(t.dataset.del){if(!confirm('Delete '+t.dataset.del+'?'))return;try{await post('/api/delete',{name:t.dataset.del});loadFiles();loadStatus()}catch(x){toast(x.message)}}
 if(t.dataset.deljob){const k=+t.dataset.deljob,names=fileList.filter(f=>parse(f.n).job===k).map(f=>f.n);if(!confirm(`Delete job ${k} (${names.length} files)?`))return;
  for(const n of names){try{await post('/api/delete',{name:n})}catch(x){toast(x.message)}}loadFiles();loadStatus()}};

// ---- Viewer dialog: image, text (form feeds shown as page breaks) or a note for raw data ----
async function view(n){const u='/prints/'+encodeURIComponent(n),ext=n.split('.').pop();$('#viewTitle').textContent=n;$('#viewDl').href=u+'?dl=1';const b=$('#viewBody');
 if(ext==='png'||ext==='bmp')b.innerHTML=`<img src="${u}" alt="${esc(n)}">`;
 else if(ext==='txt'){b.innerHTML='<pre>Loading…</pre>';const t=await (await fetch(u)).text();b.firstChild.textContent=t.replace(/\f/g,'\n────────────── page break ──────────────\n')}
 else{b.innerHTML='<p class="muted">Raw printer data — download it to keep it, or print it again with “Print a file…”.</p>'}
 $('#viewer').showModal()}
$('#viewClose').onclick=()=>$('#viewer').close();

// ---- Prints tab buttons ----
$('#btnTest').onclick=async()=>{try{await post('/api/testpage');toast('Self-test page sent to the printer')}catch(e){toast(e.message)}};
$('#btnEnd').onclick=async()=>{await post('/api/endjob');toast('Finishing job…');setTimeout(()=>{loadStatus();loadFiles()},1500)};
$('#btnDelAll').onclick=async()=>{if(!confirm('Delete all stored prints?'))return;try{const r=await post('/api/deleteall');toast(r.deleted+' files deleted');loadFiles();loadStatus()}catch(e){toast(e.message)}};
$('#upload').onchange=async e=>{const f=e.target.files[0];if(!f)return;const fd=new FormData();fd.append('file',f,f.name);toast('Sending '+f.name+'…');
 try{await api('/api/print',{method:'POST',body:fd});toast(f.name+' sent to the printer')}catch(x){toast(x.message)}e.target.value=''};

// ---- Settings: each form field's name matches a key of /api/settings ----
const form=$('#settingsForm');
// The form may only be saved once the current settings have been loaded into it: saving sends every field,
// so a form left at its blank defaults would overwrite the real settings. Until then Save is disabled.
const saveBtn=form.querySelector('[type=submit]');let settingsLoaded=false;saveBtn.disabled=true;
async function loadSettings(){try{const s=await api('/api/settings');if(!Array.isArray(s.countries))throw new Error('Incomplete settings from the printer; please try again');
 if(!$('#country').options.length)$('#country').innerHTML=s.countries.map((c,i)=>`<option value="${i}">${i}: ${esc(c)}</option>`).join('');
 for(const el of form.elements){if(!el.name||!(el.name in s))continue;const v=s[el.name];
  if(el.type==='checkbox')el.checked=v;else if(el.tagName==='SELECT'&&typeof v==='boolean')el.value=v?'1':'0';else el.value=v}
 showVol();settingsLoaded=true;saveBtn.disabled=false}catch(e){toast('Could not load settings: '+e.message)}}
// Volume is logarithmic, 0.4 dB per step (see VOLUME_RANGE_DB in audio.cpp): show the level in dB too.
function showVol(){const v=+form.volume.value;$('#volOut').textContent=v?`${v} (${v==100?'0':((v-100)*0.4).toFixed(1).replace('.0','')} dB)`:'0 (off)'}
form.volume.oninput=showVol;
form.onsubmit=async e=>{e.preventDefault();if(!settingsLoaded)return toast('Settings not loaded yet; open the Settings tab again');const d={};for(const el of form.elements){if(!el.name)continue;d[el.name]=el.type==='checkbox'?(el.checked?1:0):el.value}
 try{await post('/api/settings',d);toast('Settings saved')}catch(x){toast(x.message)}};
$('#btnReboot').onclick=async()=>{if(!confirm('Restart the emulator?'))return;await post('/api/reboot');toast('Restarting…')};

// ---- Network: join, forget, scan (polls /api/scan until the scan is done) ----
$('#wifiForm').onsubmit=async e=>{e.preventDefault();const d={ssid:$('#ssid').value,pass:$('#pass').value};
 try{await post('/api/wifi',d);toast('Connecting to '+d.ssid+'… watch the Connection panel for the new address')}catch(x){toast(x.message)}};
$('#btnForget').onclick=async()=>{if(!confirm('Forget the Wi-Fi network and return to access-point mode?'))return;await post('/api/forget');toast('Access point enabled')};
$('#btnScan').onclick=async()=>{$('#nets').innerHTML='<span class="muted small">Scanning…</span>';
 for(let i=0;i<20;i++){const r=await api('/api/scan');if(!r.scanning){const seen=new Set();
  $('#nets').innerHTML=r.networks.sort((a,b)=>b.rssi-a.rssi).filter(n=>n.ssid&&!seen.has(n.ssid)&&seen.add(n.ssid)).map(n=>`<button class="net" data-ssid="${esc(n.ssid)}"><span>${esc(n.ssid)}${n.secure?' 🔒':''}</span><span class="muted small">${n.rssi} dBm</span></button>`).join('')||'<span class="muted small">No networks found</span>';return}
  await new Promise(r=>setTimeout(r,700))}};
$('#nets').onclick=e=>{const b=e.target.closest('.net');if(b){$('#ssid').value=b.dataset.ssid;$('#pass').focus()}};

// ---- Start-up and periodic refresh ----
loadStatus();loadFiles();setInterval(loadStatus,3000);setInterval(()=>{if(!$('#tab-prints').classList.contains('hidden')&&S.job&&S.job.active)loadFiles()},5000);
</script></body></html>)HTML";
