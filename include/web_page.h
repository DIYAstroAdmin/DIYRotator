// Single page web site. Self-contained: it must work without internet access.
// Dark with red accents, to be kind to night vision.
#pragma once

static const char WEB_PAGE[] = R"HTML(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>DIY Rotator</title>
<style>
:root{--bg:#0d0808;--card:#190f0f;--line:#4a2626;--text:#e6b8b0;--dim:#b07f78;--hot:#ff6b5a}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--text);font:16px/1.45 system-ui,sans-serif}
main{max-width:900px;margin:auto;padding:16px;display:grid;gap:16px;
grid-template-columns:repeat(auto-fit,minmax(min(100%,340px),1fr))}
header,.wide{grid-column:1/-1}
h1{font-size:1.4rem;margin:0}h2{font-size:1.05rem;margin:0 0 12px}h3{font-size:.95rem;margin:16px 0 4px}
section{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:16px;min-width:0}
.dim{color:var(--dim);font-size:.88rem;margin:4px 0}
.warn{border-color:var(--hot)}
svg{display:block;width:min(100%,220px);margin:0 auto 8px}
.big{font-size:2.2rem;text-align:center;font-variant-numeric:tabular-nums}
dl{display:grid;grid-template-columns:auto 1fr;gap:4px 12px;margin:12px 0 0}
dt{color:var(--dim)}dd{margin:0;text-align:right;font-variant-numeric:tabular-nums;overflow-wrap:anywhere}
.row{display:flex;flex-wrap:wrap;gap:8px;margin:8px 0}
.row input{flex:1 1 90px;width:auto}
label{display:block;margin:10px 0 0}
label.check{display:flex;gap:8px;align-items:center}
input{width:100%;min-width:0;padding:9px;background:#0d0808;color:var(--text);border:1px solid var(--line);border-radius:6px;font:inherit}
input[type=checkbox]{width:20px;height:20px;accent-color:var(--hot)}
button{padding:9px 14px;background:#3a1a1a;color:var(--text);border:1px solid var(--line);border-radius:6px;font:inherit;cursor:pointer}
button:hover{border-color:var(--hot)}
button.stop{background:var(--hot);color:#1a0500;font-weight:700;width:100%}
:focus-visible{outline:2px solid var(--hot);outline-offset:2px}
#msg{min-height:1.5em;margin:4px 0 0}
.cols{display:grid;gap:0 16px;grid-template-columns:repeat(auto-fit,minmax(min(100%,230px),1fr))}
[hidden]{display:none}
</style></head><body><main>
<header><h1 id="title">DIY Rotator</h1><p id="msg" role="status" class="dim">Connecting…</p></header>

<section id="unknown" class="wide warn" hidden>
<h2>Check the rotator's position</h2>
<p>The physical position has not been set, or power was lost during a move. Cable limits
may be wrong. Choose <b>Auto home</b> to find home with the sensor, or untwist the cables
and choose <b>Set home here</b>. If the angle shown is right, choose <b>Position is correct</b>.</p>
<div class="row"><button data-cmd="sethome" data-ask="Make the current orientation home (0°)?">Set home here</button>
<button data-cmd="home" data-ask="Turn the rotator to find home with the sensor? Travel limits are not applied while searching.">Auto home</button>
<button data-cmd="confirm">Position is correct</button></div></section>
<section id="storage" class="wide warn" hidden><h2>Storage error</h2>
<p>The position could not be saved and will be lost when power is removed.</p></section>

<section><h2>Position</h2>
<svg viewBox="-110 -110 220 220" aria-hidden="true">
<circle r="100" fill="none" stroke="var(--line)" stroke-width="3"/>
<path d="M0-100v12M100 0h-12M0 100v-12M-100 0h12" stroke="var(--dim)" stroke-width="3"/>
<line id="aim" y2="-96" stroke="var(--dim)" stroke-width="2" stroke-dasharray="5 5"/>
<g id="cam"><rect x="-44" y="-30" width="88" height="60" rx="4" fill="none" stroke="var(--text)" stroke-width="3"/>
<path d="M0-30V-84M-8-70L0-84L8-70" fill="none" stroke="var(--hot)" stroke-width="4"/></g></svg>
<div class="big" id="position">–</div>
<dl><dt>State</dt><dd id="state">–</dd><dt>Target</dt><dd id="target">–</dd>
<dt>Mechanical</dt><dd id="mechanical">–</dd><dt>Cable angle from home</dt><dd id="physical">–</dd>
<dt>Step size</dt><dd id="step">–</dd>
<dt>Home sensor</dt><dd id="sensor">–</dd><dt>Last auto home</dt><dd id="homed">–</dd></dl></section>

<section><h2>Control</h2>
<button class="stop" data-cmd="halt">Stop</button>
<div class="row"><button data-cmd="move" data-value="-10">−10°</button>
<button data-cmd="move" data-value="-1">−1°</button>
<button data-cmd="move" data-value="1">+1°</button>
<button data-cmd="move" data-value="10">+10°</button></div>
<label for="angle">Angle (0 to 359.99°)</label>
<input id="angle" type="number" min="0" max="359.9999" step="any" value="0">
<div class="row"><button data-cmd="moveabs" data-input>Go to position</button>
<button data-cmd="movemech" data-input>Go to mechanical</button>
<button data-cmd="sync" data-input>Sync position</button></div>
<p class="dim">Sync tells the rotator its current sky angle without moving it.</p>
<label class="check"><input type="checkbox" id="reverse">Reverse direction</label>
<div class="row"><button data-cmd="sethome" data-ask="Make the current orientation home (0°)? Cable limits are measured from home.">Set home here</button>
<button data-cmd="home" data-ask="Turn the rotator to find home with the sensor? Travel limits are not applied while searching.">Auto home</button></div>
<p class="dim">Cable limits are measured from home. Set it with the cables untwisted, or use the home sensor.</p></section>

<section class="wide"><h2>Rotator settings</h2><form id="mech"><div class="cols">
<div><h3>Gearing</h3>
<label>Half-steps per motor turn<input name="stepsPerRev" type="number" step="any" min="100" max="100000" required></label>
<label>Gear ratio (motor turns per rotator turn)<input name="gearRatio" type="number" step="any" min="0.1" max="1000" required></label>
<label>Backlash (half-steps, 0 = off)<input name="backlash" type="number" min="0" max="5000" required></label>
<p class="dim">Every move ends in the same direction, overshooting by this amount when needed. The overshoot may pass a cable limit.</p>
<label class="check"><input name="invert" type="checkbox">Invert motor direction</label></div>
<div><h3>Motion</h3>
<label>Maximum speed (half-steps/s)<input name="maxSpeed" type="number" min="50" max="1000" required></label>
<label>Acceleration (half-steps/s²)<input name="accel" type="number" min="50" max="5000" required></label>
<label class="check"><input name="fullSteps" type="checkbox">Full steps</label>
<p class="dim">More torque, at half the resolution. Speeds and backlash stay in half-steps.</p>
<label class="check"><input name="hold" type="checkbox">Keep motor powered when idle</label>
<p class="dim">Adds heat near the camera. Use it only if the load slips.</p></div>
<div><h3>Cable limits</h3>
<label class="check"><input name="limits" type="checkbox">Limit travel</label>
<label>Minimum (° from home)<input name="limitMin" type="number" step="any" min="-720" max="720" required></label>
<label>Maximum (° from home)<input name="limitMax" type="number" step="any" min="-720" max="720" required></label>
<p class="dim">With less than 360° of travel, some angles cannot be reached.</p></div>
<div><h3>Home sensor</h3>
<label>Sensor edge (° from home)<input name="homeOffset" type="number" step="any" min="-360" max="360" required></label>
<p class="dim">Where the sensor changes from high to low as the cable angle increases. Takes effect at the next auto home. Use 180 if home is found at the wrong edge.</p>
<label class="check"><input name="homeAtStart" type="checkbox">Auto home at power-up</label>
<p class="dim">Also at any start-up when the position is unknown.</p></div>
</div><div class="row"><button>Save rotator settings</button></div></form></section>

<section class="wide"><h2>Name and network</h2><p id="net" class="dim"></p><form id="netform"><div class="cols">
<div><label>Device name<input name="name" maxlength="32" required></label>
<label>Hostname<input name="hostname" maxlength="31" pattern="[A-Za-z0-9]([A-Za-z0-9\-]*[A-Za-z0-9])?" required></label></div>
<div><label>WiFi network<input name="wifiSsid" maxlength="32" autocomplete="off"></label>
<label>WiFi password<input name="wifiPass" type="password" maxlength="63" autocomplete="new-password"></label>
<p class="dim">Leave blank to keep the saved password, unless you change the network.</p></div>
<div><label>New setup access point password<input name="apPass" type="password" minlength="8" maxlength="63" autocomplete="new-password"></label>
<p class="dim">Leave blank to keep it. The access point starts when WiFi is unavailable.</p></div>
</div><div class="row"><button>Save and restart</button></div></form></section>
<p class="wide dim" id="version"></p>
</main>
<script>
const $=id=>document.getElementById(id), deg=v=>v.toFixed(2)+'°';
let savedSsid='', hold=0;
function say(t){$('msg').textContent=t;hold=Date.now()+5000}
async function post(url,data){
  const r=await fetch(url,{method:'POST',headers:{'X-DIYRotator':'1'},body:new URLSearchParams(data)});
  if(!r.ok)throw Error(await r.text());
}
async function act(cmd,value=''){
  try{await post('/web/action',{cmd,value});say('Done');await refresh()}catch(e){say(e.message)}
}
async function refresh(){
  try{
    const r=await fetch('/web/status',{signal:AbortSignal.timeout(4000)});
    if(!r.ok)throw Error();
    const s=await r.json(),m=s.rotator,n=s.network;
    $('position').textContent=deg(m.position);$('target').textContent=deg(m.target);
    $('mechanical').textContent=deg(m.mechanical);$('physical').textContent=deg(m.physical);
    $('step').textContent=m.stepSize.toFixed(4)+'°';$('state').textContent=m.homing?'Homing':m.moving?'Moving':'Idle';
    $('sensor').textContent=(m.sensorHigh?'High':'Low')+' ('+m.sensorMv+' mV)';
    $('homed').textContent=m.homing?'In progress':m.homeResult||'Not since start-up';
    // Position angle is drawn counter-clockwise, as on the sky.
    $('cam').setAttribute('transform','rotate('+-m.position+')');
    $('aim').setAttribute('transform','rotate('+-m.target+')');
    $('reverse').checked=m.reverse;
    $('unknown').hidden=m.positionKnown;$('storage').hidden=m.storageOk;
    $('net').textContent=(n.connected?'Connected to '+n.ssid+' at '+n.ip+' ('+n.rssi+' dBm), '+n.hostname+'. ':'Not connected to a WiFi network. ')
      +(n.ap?'Access point '+n.apSsid+' is on at '+n.apIp+'.':'');
    $('version').textContent='Firmware '+s.version+'. Alpaca API on port '+(location.port||80)+'.';
    if(Date.now()>hold)$('msg').textContent='Connected';
  }catch(e){$('msg').textContent='No response from the rotator. Retrying…'}
}
async function load(){
  const r=await fetch('/web/settings');
  if(!r.ok)throw Error('Could not load settings');
  const s=await r.json();
  savedSsid=s.wifiSsid;$('title').textContent=document.title=s.name;
  for(const k in s){
    const el=document.querySelector('form [name="'+k+'"]');
    if(el)el.type==='checkbox'?el.checked=s[k]:el.value=s[k];
  }
}
document.querySelectorAll('[data-cmd]').forEach(b=>b.onclick=()=>{
  if(b.dataset.ask&&!confirm(b.dataset.ask))return;
  if('input' in b.dataset&&!$('angle').reportValidity())return;
  act(b.dataset.cmd,'input' in b.dataset?$('angle').value:b.dataset.value);
});
$('reverse').onchange=e=>act('reverse',e.target.checked);
$('mech').onsubmit=async e=>{
  e.preventDefault();
  const data={};
  for(const el of e.target.elements)if(el.name)data[el.name]=el.type==='checkbox'?el.checked:el.value;
  try{await post('/web/settings',data);await load();say('Settings saved');refresh()}catch(x){say(x.message)}
};
$('netform').onsubmit=async e=>{
  e.preventDefault();
  const data=Object.fromEntries(new FormData(e.target));
  if(!data.wifiPass&&data.wifiSsid===savedSsid)delete data.wifiPass;
  if(!data.apPass)delete data.apPass;
  try{
    await post('/web/settings',data);
    await post('/web/action',{cmd:'restart'});
    say('Saved. Restarting. If the network changed, reconnect to it and open http://'+data.hostname+'.local/');
    hold=Date.now()+60000;
  }catch(x){say(x.message)}
};
(async function poll(){await refresh();setTimeout(poll,1000)})();
(async function init(){try{await load()}catch(e){setTimeout(init,2000)}})();
</script></body></html>
)HTML";
