#ifndef WEB_DEBUG_PAGE_H
#define WEB_DEBUG_PAGE_H

// The /debug page. The firmware sends the form token between the two parts.
static const char k_szDebugPageStart[] =
    R"HTML(<!DOCTYPE html><html><head><meta charset="utf-8"><title>Sensor test</title>
<meta name="viewport" content="width=device-width,initial-scale=1"><style>
body{font-family:sans-serif;max-width:40em;margin:1em auto;padding:0 1em}
table{border-collapse:collapse;width:100%}td{padding:.3em;border-bottom:1px solid #ccc}
td+td{text-align:right}input,select{width:7em;padding:.3em;font-size:1em}
button{padding:.5em 1em;font-size:1em;margin:.3em .3em .3em 0}
label{display:block;margin:.5em 0}#message{position:sticky;top:0;background:#ffd;padding:.5em}
</style></head><body><h1>Sensor test</h1>
<p><a href="/sensors">Sensors</a> | <a href="/config">Settings</a></p>
<p id="message">Loading...</p>

<h2>Test mode</h2>
<p>Pauses uploads and rain counting, so you can turn the vane and pour water. It ends by itself
after 15 minutes. Real rain that falls during test mode is not counted.</p>
<p><b id="mode"></b></p>
<button onclick="act('test_start')">Start test mode / count from zero</button>
<button onclick="act('test_stop')">End test mode</button>

<h2>Live values</h2><table id="live"></table>
<button onclick="act('check')">Check sensors again</button>
<button onclick="act('scan')">Scan the I2C bus</button>

<h2>Calibration</h2>
<p>Every change is shown first and saved only after you confirm it.</p>
<p><b>Wind speed range</b>: the sensor's output in calm air and at full scale, from its
datasheet. In use: <span id="range"></span></p>
<label><select id="preset" onchange="usePreset()"><option value="">Custom
<option value="0,5">0-5 V<option value="1,5">1-5 V</select> output type</label>
<label><input id="rangeMin" inputmode="decimal" oninput="matchPreset()"> V in calm air</label>
<label><input id="rangeMax" inputmode="decimal" oninput="matchPreset()"> V at full scale</label>
<label><input id="rangeSpeed" inputmode="decimal"> m/s at full scale</label>
<button onclick="setRange()">Change the range</button>
<p>This replaces a measured zero, so measure the zero again afterwards.</p>
<p><b>Wind speed zero</b> (test mode): hold the cups still for 10 seconds.<br>
<button onclick="act('zero_start')">Measure</button>
<button id="zeroUse" onclick="propose('wind_zero')" disabled>Use</button>
<span id="zero"></span></p>
<p><b>Wind direction</b> (test mode): hold the vane in a known direction.<br>
<select id="direction"><option value="0">North<option value="45">Northeast<option value="90">East
<option value="135">Southeast<option value="180">South<option value="225">Southwest
<option value="270">West<option value="315">Northwest</select>
<button onclick="propose('direction')">Calibrate</button></p>
<p><b>Values from a trusted instrument</b></p>
<label><input id="temperature" inputmode="decimal"> &deg;C
<button onclick="propose('temperature')">Calibrate</button></label>
<label><input id="humidity" inputmode="decimal"> % humidity
<button onclick="propose('humidity')">Calibrate</button></label>
<label><input id="pressure" inputmode="decimal"> hPa at sea level
<button onclick="propose('pressure')">Calibrate</button></label>

<h2>Rain sensor</h2><table id="rain"></table>
<p>In test mode, tip the bucket by hand: each tip should add 1 tip and about 0.28 mm.</p>
<button onclick="act('rain_restart')">Restart the rain sensor</button>
<p><b>Water test</b> (test mode): count from zero, then slowly pour a measured amount of water
into the funnel. It needs at least 20 tips. The funnel opening is length x width, or
3.14 x radius x radius. A new multiplier also rescales the rain totals already stored.</p>
<label><input id="water" inputmode="decimal"> ml poured</label>
<label><input id="funnel" inputmode="decimal"> cm&sup2; funnel opening</label>
<button onclick="propose('rain')">Calculate the multiplier</button>

<h2>Rain waiting for upload</h2>
<p>For "Rain per period". While offline, finished periods wait here and keep their times.</p>
<table id="log"></table>

<h2 id="uploads">Uploads</h2>
<p>The last 20 attempts. They are kept over restarts, but not over a power cut.</p>
<table id="upSummary"></table><br><table id="upList"></table>
<script>const token=")HTML";

static const char k_szDebugPageEnd[] = R"HTML(";
const $=id=>document.getElementById(id);
const num=(v,d,unit)=>v===null?'no reading':v.toFixed(d)+(unit||'');
function rows(id,list){
  const t=$(id);t.textContent='';
  for(const [name,value] of list){
    const r=t.insertRow();r.insertCell().textContent=name;r.insertCell().textContent=value;
  }
}
async function post(data){
  const r=await fetch('/debug/action',{method:'POST',
    body:new URLSearchParams({token,...data})});
  if(!(r.headers.get('content-type')||'').includes('json'))throw new Error('HTTP '+r.status);
  return r.json();
}
async function act(what,data){
  $('message').textContent='Working...';
  try{
    const r=await post({do:what,...data});
    $('message').textContent=r.message;
    return r;
  }catch(e){$('message').textContent='No answer from the station. Please try again.';}
}
async function propose(what){
  const data={what};
  if(what==='rain'){data.value=$('water').value;data.area=$('funnel').value;}
  else if($(what))data.value=$(what).value;
  const r=await act('calculate',data);
  if(!r||!r.ok)return;
  if(confirm(r.label+'\nNow: '+r.old+'\nNew: '+r.new+'\n\nSave the new value?'))
    await act('apply',{key:r.key,value:r.new});
  else $('message').textContent='Nothing was changed.';
}
function usePreset(){
  const p=$('preset').value;
  if(p)[$('rangeMin').value,$('rangeMax').value]=p.split(',');
}
function matchPreset(){
  const p=$('rangeMin').value.trim()+','+$('rangeMax').value.trim();
  $('preset').value=p==='0,5'||p==='1,5'?p:'';
}
async function setRange(){
  const data={min:$('rangeMin').value,max:$('rangeMax').value,speed:$('rangeSpeed').value};
  const r=await act('range_check',data);
  if(!r||!r.ok)return;
  if(confirm('Wind speed range\nNow: '+r.old+'\nNew: '+r.new+'\n\nSave the new range?'))
    await act('range_save',data);
  else $('message').textContent='Nothing was changed.';
}
let rangeShown='';
function showRange(d){
  $('range').textContent=d.rangeMin+'-'+d.rangeMax+' V = 0-'+d.rangeSpeed+' m/s';
  if($('range').textContent===rangeShown)return; // keep what is being typed
  rangeShown=$('range').textContent;
  for(const id of ['rangeMin','rangeMax','rangeSpeed'])$(id).value=d[id];
  matchPreset();
}
function show(d){
  showRange(d);
  const state=ok=>ok?'OK':'ERROR';
  $('mode').textContent=d.test>0?'Test mode is ON, '+Math.ceil(d.test/60)+' min left':
    'Test mode is off';
  rows('live',[
    ['ADS1115',state(d.ads)],
    ['Wind speed',num(d.v1,3,' V')+' = '+num(d.speed,1,' km/h')],
    ['Wind direction',num(d.v0,3,' V')+' = '+num(d.sensorDir,0,'\u00b0')+', corrected '+
      num(d.dir,0,'\u00b0')],
    ['Unused inputs A2, A3',num(d.v2,3,' V')+', '+num(d.v3,3,' V')],
    ['SHT31',state(d.sht)],
    ['Temperature: sensor / corrected',num(d.rawT,2)+' / '+num(d.t,2,' \u00b0C')],
    ['Humidity: sensor / corrected',num(d.rawH,1)+' / '+num(d.h,1,' %')],
    ['BME280',state(d.bme)],
    ['Pressure: sensor / at sea level',num(d.rawP,2)+' / '+num(d.p,2,' hPa')]]);
  rows('rain',[
    ['Rain sensor',state(d.rain)],
    ['Firmware version',d.rainVersion],
    ['Running for',num(d.rainHours,1,' hours')],
    ['Counter since the sensor started',num(d.counter,2,' mm')+', '+d.tips+' tips'],
    ['This test',d.testTips+' tips'],
    ['This test, sensor / with multiplier',num(d.testMm,2)+' / '+num(d.testMm*d.factor,2,' mm')]]);
  $('zero').textContent=['','Measuring: '+d.zeroCount+' of 10',num(d.zero,3,' V, steady'),
    'The voltage was not steady. Try again.'][d.zeroState];
  $('zeroUse').disabled=d.zeroState!==2;
  rows('log',[
    ['File area',state(d.logReady)],
    ['Periods waiting',d.logCount],
    ['Oldest',d.logOldest?new Date(d.logOldest*1000).toLocaleString():'-'],
    ['Last rain upload',d.logStatus?'HTTP status '+d.logStatus:'none since the last restart']]);
  const results=['running','OK','refused by ThingSpeak','no connection','TIMEOUT','no usable reply',
    'the station restarted'];
  const seconds=ms=>(ms/1000).toFixed(1)+' s';
  rows('upSummary',[
    ['Attempts',d.upTotal],['Failed',d.upFailed],['Timeouts',d.upTimeouts],
    ['Longest',seconds(d.upLongest)]]);
  rows('upList',d.uploads.map(([start,ms,result,status,isLog])=>[
    (start?new Date(start*1000).toLocaleString():'time not known')+(isLog?' (rain)':''),
    (result===0||result===6?'':seconds(ms)+', ')+results[result]+
      (result>1&&result<6?' ('+status+')':'')]));
}
async function poll(){
  try{
    const r=await fetch('/debug/data');
    if(!r.ok)throw new Error();
    show(await r.json());
    if(/^(Loading|No live)/.test($('message').textContent))$('message').textContent='Ready.';
  }catch(e){
    $('message').textContent='No live values: the station is busy or offline. Trying again...';
  }
  setTimeout(poll,2000);
}
poll();
</script></body></html>)HTML";

#endif // WEB_DEBUG_PAGE_H
