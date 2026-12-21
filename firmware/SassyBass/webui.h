// =====================================================================
//  Captain Catfish's web page (on the home network): http://catfish.local - aviation "glass cockpit" theme
//  Personas (traits, backstory, voice, style), memory, volume, logs, backup.
// =====================================================================
#pragma once
#include <WebServer.h>
#include <ArduinoJson.h>
#include "persona.h"
#include "logtee.h"
#include "weather.h"
#define SAVE_OR_FAIL() if (!savePersonas()) { web.send(507, "text/plain", "Couldn't save: the Captain's storage is full"); return; }

extern WebServer web;
void servoStateJson(JsonObject o);
void musicStateJson(JsonObject o);
void welcomeStateJson(JsonObject o);
#ifdef SASSY_CAMERA
extern bool camReady;
void camStateJson(JsonObject o);
#endif
extern int volume;
void setVolume(int v);
void testMotor(const String &which);
void wakeListJson(JsonArray arr);
String activeWakeName();
bool setWakeWord(const String &id);

static const char WEB_PAGE[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Captain Catfish · Flight Deck</title>
<style>
:root{--bg:#070d16;--card:#0e1a2b;--ink:#e6edf6;--mute:#8fa6c2;--acc:#f5b83d;--line:#22364f;--warn:#ff6b5a;--hud:#5ef0c6}
*{box-sizing:border-box}body{margin:0;font-family:-apple-system,"Segoe UI",Roboto,sans-serif;color:var(--ink);
 background:var(--bg) radial-gradient(ellipse at 50% -30%,#173353 0%,var(--bg) 55%) fixed}
header{padding:16px 18px 8px;display:flex;align-items:center;gap:12px;border-bottom:1px solid var(--line);
 background:linear-gradient(180deg,#0d1d33,#070d16)}
header h1{margin:0;font-size:1.3em;letter-spacing:.12em;text-transform:uppercase}
header h1 small{display:block;font:600 .5em ui-monospace,Menlo,Consolas,monospace;letter-spacing:.3em;color:var(--hud)}
.mono{font-family:ui-monospace,Menlo,Consolas,monospace}
#status{color:var(--mute);font-size:.85em;margin-left:auto;text-align:right}
nav{display:flex;gap:6px;padding:8px 14px;position:sticky;top:0;background:var(--bg);z-index:2;border-bottom:1px solid var(--line)}
nav button{flex:1;background:none;border:0;color:var(--mute);padding:10px;font-size:1em;border-radius:8px;cursor:pointer}
nav button{font:600 .72em ui-monospace,Menlo,Consolas,monospace;letter-spacing:.12em;text-transform:uppercase}
nav button.on{background:var(--card);color:var(--acc);font-weight:700;box-shadow:inset 0 -2px 0 var(--acc)}
main{max-width:720px;margin:0 auto;padding:10px 14px 60px}main.wide{max-width:1200px}
.camgrid{display:grid;gap:0 18px}
.camside .card{margin-top:12px}
@media(min-width:900px){.camgrid{grid-template-columns:minmax(0,1fr) 460px}
 .camside{grid-column:2;grid-row:1;position:sticky;top:58px;align-self:start;max-height:calc(100vh - 64px);overflow:auto}
 .cammain{grid-column:1;grid-row:1}}
@media(max-width:899px){.camside{position:sticky;top:50px;z-index:1;background:var(--bg);padding-bottom:4px}
 .camside #camimg{width:auto!important;max-width:100%;max-height:34vh;display:block;margin:0 auto}.camside .card{padding:10px 12px;margin:8px 0}
 .camside textarea{min-height:0}}
.card{background:linear-gradient(180deg,#101e31,#0c1727);border:1px solid var(--line);border-radius:8px;padding:14px 16px;margin:12px 0;position:relative}
.card::before{content:"";position:absolute;left:10px;right:10px;top:0;height:1px;background:linear-gradient(90deg,transparent,#3d5f88,transparent)}
h2{font:700 .8em ui-monospace,Menlo,Consolas,monospace;letter-spacing:.16em;text-transform:uppercase;margin:0 0 12px;color:var(--acc)}
label{display:block;font-size:.85em;color:var(--mute);margin:10px 0 4px}
input,select,textarea{width:100%;padding:10px;border-radius:6px;border:1px solid var(--line);background:#081322;color:var(--ink);font-size:1em}
textarea{min-height:110px;resize:vertical}
.row{display:flex;gap:8px;align-items:center}.row>*{flex:1}
button.b{background:var(--acc);color:#1a1200;border:0;border-radius:9px;padding:11px 14px;font-weight:700;font-size:.95em;cursor:pointer}
button.s{background:#16263c;color:var(--ink);border:0;border-radius:9px;padding:10px 12px;font-size:.9em;cursor:pointer}
button.d{background:#5a2323;color:#fdd;border:0;border-radius:9px;padding:10px 12px;cursor:pointer}
.trait{display:grid;grid-template-columns:96px 1fr 38px;gap:10px;align-items:center;margin:8px 0}
.trait span{font-size:.9em}.trait b{text-align:right;font-variant-numeric:tabular-nums}
input[type=range]{padding:0;accent-color:var(--acc)}
.pill{display:inline-block;font-size:.75em;background:var(--hud);color:#03231a;border-radius:20px;padding:2px 8px;margin-left:6px;vertical-align:middle}
.fact{display:flex;gap:8px;align-items:center;border-bottom:1px solid var(--line);padding:8px 0}.fact div{flex:1}
pre{background:#050a12;color:var(--hud);padding:10px;border-radius:8px;white-space:pre-wrap;font-size:.78em;max-height:60vh;overflow:auto}
.hint{color:var(--mute);font-size:.8em;margin-top:4px}
#toast{position:fixed;bottom:16px;left:50%;transform:translateX(-50%);background:var(--acc);color:#1a1200;padding:10px 16px;border-radius:9px;font-weight:600;display:none}
.tab{display:none}.tab.on{display:block}
.seg{display:flex;gap:6px;margin:12px 0 0}.seg button{flex:1;background:var(--card);border:1px solid var(--line);color:var(--mute);padding:10px;border-radius:10px;font-size:.95em;cursor:pointer}
.seg button.on{background:var(--acc);color:#1a1200;font-weight:700;border-color:var(--acc)}
</style></head><body>
<header><h1>&#x2708;&#xFE0F; Captain Catfish<small>FLIGHT DECK &middot; CATFISH.LOCAL</small></h1><div id="status" class="mono"></div></header>
<nav><button data-t="persona" class="on">Crew</button><button data-t="memory">Logbook</button><button data-t="camera" id="camnav" style="display:none">Radar</button><button data-t="music">Music</button><button data-t="billy">Cockpit</button><button data-t="logs">Black box</button></nav>
<main>
<section id="persona" class="tab on">
 <div class="seg"><button data-g="fish" class="on">&#x1F41F; Fish</button><button data-g="pilot">&#x2708;&#xFE0F; Pilots</button><button data-g="assistant">&#x1F4AC; Assistants</button></div>
 <div class="card"><div class="row"><select id="psel"></select></div>
  <div class="row" style="margin-top:8px"><button class="b" id="mkactive">Use this persona</button><button class="s" id="pnew">New</button><button class="s" id="pdup">Duplicate</button><button class="d" id="pdel">Delete</button></div>
  <div class="hint">Changes apply at the Captain's next chat (or right away if he's chatting).</div></div>
 <div class="card"><h2>Identity</h2>
  <label>Name</label><input id="pname">
  <label>Voice</label><select id="pvoice"></select>
  <div class="hint">Listen to every voice in Google AI Studio's Stream page.</div>
  <label>Voice, accent &amp; style</label><textarea id="pinstr" placeholder="e.g. Thick Cajun accent, slow and sly. Loves crawfish."></textarea>
  <div id="pcamwrap" style="display:none"><label>When the camera spots someone (optional)</label><textarea id="pcamgreet" rows="2" placeholder="e.g. You're the security system and you just caught an intruder. Sound the alarm!"></textarea>
  <div class="hint">Replaces the normal camera greeting while this persona is active.</div></div></div>
 <div class="card"><h2>Personality</h2><div id="traits"></div></div>
 <div class="card" id="bscard"><h2>Backstory</h2>
<div id="bsfields"></div></div>
 <button class="b" id="psave" style="width:100%">Save persona</button>
</section>
<section id="memory" class="tab">
 <div class="card"><h2>What the Captain remembers</h2>
  <div class="hint">The Captain adds to this when you tell him things ("Captain, remember my dog is named Rex"). Used in every chat.</div>
  <div id="facts"></div>
  <div class="row" style="margin-top:10px"><input id="newfact" placeholder="Add a fact..."><button class="s" id="addfact" style="flex:0 0 auto">Add</button></div></div>
</section>
<section id="camera" class="tab"><div class="camgrid">
<div class="camside">
 <div class="card"><h2>Live view <span class="pill" id="camfps"></span></h2>
  <div style="position:relative;line-height:0"><img id="camimg" style="width:100%;border-radius:8px;background:#000;min-height:120px">
  <canvas id="camcv" style="position:absolute;left:0;top:0;width:100%;height:100%;pointer-events:none"></canvas></div>
  <div class="hint" id="camhint"></div>
  <div class="row" style="margin-top:8px"><label class="row" style="color:var(--ink)"><input type="checkbox" id="c_vflip" style="width:auto;flex:0 0 auto;margin-right:8px">Flip</label>
  <label class="row" style="color:var(--ink)"><input type="checkbox" id="c_hmirror" style="width:auto;flex:0 0 auto;margin-right:8px">Mirror</label></div></div>
 <div class="card"><h2>Teach the Captain a face</h2>
  <div class="row"><input id="pp_name" placeholder="Name, e.g. Mike" maxlength="23"><button class="b" id="pp_add" style="flex:0 0 auto">Capture face</button></div>
  <textarea id="pp_notes" rows="2" style="margin-top:8px;min-height:0" placeholder="What the Captain should know, e.g. my buddy, airline pilot, flies 737s"></textarea>
  <div class="hint">2-4 feet away, look at the Captain, good light. Capture 3-5 times per person at slightly different angles. Faces stay on the Captain; only names and notes go to Gemini.</div></div>
</div>
<div class="cammain">
 <div class="card"><h2>People the Captain knows</h2>
  <div id="people"></div>
  <div class="trait"><span>Match strictness</span><input type="range" id="c_match" min="30" max="80"><b id="c_matchv"></b></div>
  <div class="hint">Higher = fewer mix-ups but may not recognise people as easily. Names show on the face box in the live view.</div></div>
 <div class="card"><h2>Picture</h2>
  <div class="trait"><span>Brightness</span><input type="range" class="sen" data-k="brightness" min="-2" max="2"><b></b></div>
  <div class="trait"><span>Contrast</span><input type="range" class="sen" data-k="contrast" min="-2" max="2"><b></b></div>
  <div class="trait"><span>Saturation</span><input type="range" class="sen" data-k="saturation" min="-2" max="2"><b></b></div>
  <div class="trait"><span>Exposure level</span><input type="range" class="sen" data-k="ae_level" min="-2" max="2"><b></b></div>
  <div class="trait"><span>Gain ceiling</span><input type="range" class="sen" data-k="gainceiling" min="0" max="6"><b></b></div>
  <label>White balance</label><select class="sen" data-k="wb_mode"><option value="0">Auto</option><option value="1">Sunny</option><option value="2">Cloudy</option><option value="3">Office</option><option value="4">Home</option></select>
  <label>Effect</label><select class="sen" data-k="effect"><option value="0">None</option><option value="1">Negative</option><option value="2">Grayscale</option><option value="3">Red tint</option><option value="4">Green tint</option><option value="5">Blue tint</option><option value="6">Sepia</option></select>
  <div class="row" style="margin-top:10px;flex-wrap:wrap">
   <label class="row" style="color:var(--ink)"><input type="checkbox" class="sen" data-k="awb" style="width:auto;flex:0 0 auto;margin-right:6px">Auto white balance</label>
   <label class="row" style="color:var(--ink)"><input type="checkbox" class="sen" data-k="aec" style="width:auto;flex:0 0 auto;margin-right:6px">Auto exposure</label>
   <label class="row" style="color:var(--ink)"><input type="checkbox" class="sen" data-k="agc" style="width:auto;flex:0 0 auto;margin-right:6px">Auto gain</label>
   <label class="row" style="color:var(--ink)"><input type="checkbox" class="sen" data-k="lenc" style="width:auto;flex:0 0 auto;margin-right:6px">Lens correction</label></div>
  <div class="row" style="margin-top:8px"><button class="s" id="sen_reset">Reset picture settings</button></div></div>
 <div class="card"><h2>Wake the Captain when the camera sees...</h2>
  <label class="row" style="color:var(--ink);font-size:1em"><input type="checkbox" id="c_trigger" style="width:auto;flex:0 0 auto;transform:scale(1.3);margin-right:10px">Camera wake-up on</label>
  <div id="camclasses" style="margin-top:8px"></div>
  <div class="trait"><span>Confidence</span><input type="range" id="c_score" min="30" max="95"><b id="c_scorev"></b></div>
  <div class="hint">Lower = triggers more easily (and more false alarms). The boxes in the live view show what clears this bar.</div>
  <label>Don't wake again for</label><select id="c_cooldown"><option value="60">1 minute after a chat</option><option value="300">5 minutes after a chat</option><option value="900">15 minutes after a chat</option><option value="3600">1 hour after a chat</option></select>
  <label>And only after they've been gone for</label><select id="c_rearm"><option value="10">10 seconds</option><option value="20">20 seconds</option><option value="60">1 minute</option><option value="300">5 minutes</option></select>
  <label class="row" style="color:var(--ink);margin-top:10px"><input type="checkbox" id="c_snapshot" style="width:auto;flex:0 0 auto;margin-right:10px">Show Gemini a picture when greeting (so the Captain can say "nice hat")</label>
  <div class="hint">Pictures only go to Google during a chat: with the greeting, or when you ask the Captain "what do you see?".</div>
  <div class="hint" id="cammodels"></div></div>
</div></div>
</section>
<section id="music" class="tab">
 <div class="card"><h2>Songs <span class="pill" id="mu_sd"></span></h2>
  <div class="hint" id="mu_now"></div>
  <div class="row" style="margin-top:8px"><button class="b" id="mu_rand">Play a random song</button><button class="d" id="mu_stop">Stop</button></div>
  <label class="row" style="color:var(--ink);margin-top:10px"><input type="checkbox" id="mu_dance" style="width:auto;flex:0 0 auto;margin-right:10px">Head &amp; tail dance to songs</label>
  <label class="row" style="color:var(--ink);margin-top:6px"><input type="checkbox" id="mu_mouth" style="width:auto;flex:0 0 auto;margin-right:10px">Mouth sings along</label>
  <div id="mu_list" style="margin-top:10px"></div></div>
 <div class="card"><h2>Add songs</h2>
  <input type="file" id="mu_file" accept=".mp3,audio/mpeg" multiple>
  <div class="row" style="margin-top:8px"><button class="b" id="mu_up">Upload to SD card</button></div>
  <div style="height:8px;background:var(--line);border-radius:4px;margin-top:10px;overflow:hidden"><div id="mu_bar" style="height:100%;width:0;background:var(--acc)"></div></div>
  <div class="hint" id="mu_msg">MP3 files go in the SD card's /music folder. Name them how you'd say them ("Take Me To The River.mp3") so the Captain can find them when you ask him to sing. The Captain can't chat while a file uploads.</div></div>
<div class="card"><h2>&#127873; Gift welcome message</h2>
  <div class="hint">The Captain records this in his own voice (the active persona), saves it on the SD card, and plays it the next time he's powered on, before Wi-Fi setup. Put the setup steps in it.</div>
  <textarea id="wl_script" rows="9" style="margin-top:8px"></textarea>
  <div class="row" style="margin-top:8px"><button class="b" id="wl_rec">Record it</button><button class="s" id="wl_play">Play it</button></div>
  <label class="row" style="color:var(--ink);margin-top:10px"><input type="checkbox" id="wl_arm" style="width:auto;flex:0 0 auto;margin-right:10px">Play it at the next power-up (once)</label>
  <div class="row" style="margin-top:10px"><button class="d" id="wl_gift">Gift-wrap the Captain</button></div>
  <div class="hint" id="wl_status">Gift-wrap = arm the message, forget this Wi-Fi (the Gemini key, personas and songs stay) and restart into setup mode. Unplug him once it restarts.</div></div>
</section>
<section id="billy" class="tab">
 <div class="card"><h2>Servo setup</h2>
  <div class="hint" id="sv_status">Checking for the servo board...</div>
  <label>Servo board address</label><select id="sv_addr"><option value="65">0x41 (A0 bridged)</option><option value="66">0x42 (A1)</option><option value="67">0x43 (A0+A1)</option><option value="68">0x44 (A2)</option></select>
  <label>Longest a servo may hold a pose</label><select id="sv_hold"><option value="4">4 seconds</option><option value="6">6 seconds</option><option value="8">8 seconds</option><option value="12">12 seconds</option><option value="20">20 seconds</option></select>
  <div class="hint">After this, the head/tail goes back to rest and relaxes, so a stalled servo can't overheat.</div>
  <div id="sv_parts"></div>
  <div class="hint">Before fitting a horn: tap <b>Center 90&deg;</b>, wait for the servo to stop, then press the horn on. With the bracket fitted, nudge it to each end of travel and save it as <b>In</b> (resting) and <b>Out</b>. Stop short of where it binds or buzzes.</div></div>
 <div class="card"><h2>Unhinged mode &#x1F92C;</h2>
  <label class="row" style="color:var(--ink);font-size:1em"><input type="checkbox" id="unh" style="width:auto;flex:0 0 auto;transform:scale(1.4);margin-right:10px">The Captain swears, gets crude and roasts harder</label>
  <div class="hint">For adults. Applies to every persona. Google's own safety filters still apply, so he may hold back on the worst stuff.</div></div>
 <div class="card"><h2>Wake word</h2><select id="wake"></select>
  <div class="hint" id="wakehint"></div></div>
 <div class="card"><h2>Weather location</h2>
  <div class="row"><input id="wplace" placeholder="City, state or ZIP (blank = guess from internet)" style="flex:1">
  <select id="wunits" style="flex:0 0 70px"><option value="F">&deg;F</option><option value="C">&deg;C</option></select></div>
  <div class="row" style="margin-top:8px"><button class="b" id="wsave">Save</button><button class="s" id="wtest">Test</button></div>
  <div class="hint" id="whint"></div></div>
 <div class="card"><h2>Time zone</h2><select id="tz">
  <option value="EST5EDT,M3.2.0,M11.1.0">Eastern</option><option value="CST6CDT,M3.2.0,M11.1.0">Central</option>
  <option value="MST7MDT,M3.2.0,M11.1.0">Mountain</option><option value="MST7">Arizona</option>
  <option value="PST8PDT,M3.2.0,M11.1.0">Pacific</option><option value="AKST9AKDT,M3.2.0,M11.1.0">Alaska</option>
  <option value="HST10">Hawaii</option><option value="GMT0BST,M3.5.0/1,M10.5.0">UK</option>
  <option value="CET-1CEST,M3.5.0,M10.5.0/3">Central Europe</option></select>
  <div class="hint" id="clock"></div></div>
 <div class="card"><h2>Volume</h2><div class="trait"><span>Volume</span><input type="range" id="vol" min="0" max="100"><b id="volv"></b></div></div>
 <div class="card"><h2>Motor test</h2><div class="row"><button class="s" data-m="mouth">Mouth</button><button class="s" data-m="head">Head</button><button class="s" data-m="tail">Tail</button></div></div>
 <div class="card"><h2>Backup</h2><div class="row"><button class="s" id="export">Download backup</button><button class="s" id="importb">Restore backup</button></div>
  <input type="file" id="importf" accept=".json" style="display:none">
  <div class="row" style="margin-top:8px"><button class="d" id="presets">Reset personas to presets</button></div></div>
 <div class="card"><h2>System</h2><div class="hint" id="sysinfo"></div>
  <div class="row" style="margin-top:8px"><button class="s" id="restart">Restart the Captain</button><a href="/diag" class="s" style="text-align:center;padding:10px;border-radius:9px;background:#23463a;color:var(--ink);text-decoration:none">Audio diagnostics</a></div></div>
</section>
<section id="logs" class="tab"><div class="card"><h2>Live log</h2><pre id="log">Loading...</pre></div></section>
</main><div id="toast"></div>
<script>
const VOICES=[["Algenib","male, gravelly"],["Charon","male, informative"],["Puck","male, upbeat"],["Fenrir","male, excitable"],["Orus","male, firm"],["Enceladus","male, breathy"],["Iapetus","male, clear"],["Umbriel","male, easy-going"],["Algieba","male, smooth"],["Rasalgethi","male, informative"],["Alnilam","male, firm"],["Schedar","male, even"],["Achird","male, friendly"],["Zubenelgenubi","male, casual"],["Sadachbia","male, lively"],["Sadaltager","male, knowledgeable"],["Zephyr","female, bright"],["Kore","female, firm"],["Leda","female, youthful"],["Aoede","female, breezy"],["Callirrhoe","female, easy-going"],["Autonoe","female, bright"],["Despina","female, smooth"],["Erinome","female, clear"],["Laomedeia","female, upbeat"],["Achernar","female, soft"],["Gacrux","female, mature"],["Pulcherrima","female, forward"],["Vindemiatrix","female, gentle"],["Sulafat","female, warm"]];
const TRAITS=["humor","sarcasm","honesty","confidence","warmth","curiosity","verbosity","formality"];
const $=s=>document.querySelector(s);let S=null,cur=null;
const BS={fish:[["origin","Where he's from"],["species","Species"],["caught","How he was caught"],["purpose","Original purpose"],["awakening","How he became self-aware"]],
pilot:[["callsign","Callsign / nickname"],["hometown","Hometown"],["aircraft","What they fly"],["career","Career (airline, military, bush, crop duster...)"],["hours","Flight hours / experience"],["story","Favorite flying story"]],assistant:[]};
const GROUP_NEW={fish:["New Fish","Puck"],pilot:["New Pilot","Charon"],assistant:["New Assistant","Sulafat"]};
let G="fish";const ptype=p=>["pilot","assistant"].includes(p.type)?p.type:"fish";
document.querySelectorAll(".seg button").forEach(b=>b.onclick=()=>{setGroup(b.dataset.g);cur=null;renderSel(null)});
function setGroup(g){G=g;document.querySelectorAll(".seg button").forEach(x=>x.classList.toggle("on",x.dataset.g==g));
 $("#bsfields").innerHTML=BS[g].map(f=>`<label>${f[1]}</label><input id="b_${f[0]}">`).join("");$("#bscard").style.display=BS[g].length?"":"none"}
setGroup("fish");
function toast(t){const e=$("#toast");e.textContent=t;e.style.display="block";setTimeout(()=>e.style.display="none",1800)}
async function api(p,b){const r=await fetch(p,b===undefined?{}:{method:"POST",headers:{"Content-Type":"application/json"},body:JSON.stringify(b)});if(!r.ok)throw new Error(await r.text());const ct=r.headers.get("content-type")||"";return ct.includes("json")?r.json():r.text()}
document.querySelectorAll("nav button").forEach(b=>b.onclick=()=>{document.querySelectorAll("nav button,.tab").forEach(e=>e.classList.remove("on"));b.classList.add("on");$("#"+b.dataset.t).classList.add("on");if(b.dataset.t=="logs")loadLog();if(b.dataset.t=="camera")camLoop();document.querySelector("main").classList.toggle("wide",b.dataset.t=="camera")});
const CAMCLS=[["person","Person"],["dog","Dog"],["cat","Cat"],["face","Face (close-up)"]];let camOn=false,camCfgShown=false;
function camRender(){const C=S.cam;if(!C)return;$("#camnav").style.display="";const c=C.cfg;
 if(!camCfgShown){camCfgShown=true;$("#camclasses").innerHTML=CAMCLS.map(x=>`<label class="row" style="color:var(--ink);margin:6px 0"><input type="checkbox" class="ccls" value="${x[0]}" style="width:auto;flex:0 0 auto;margin-right:10px">${x[1]}</label>`).join("");
  document.querySelectorAll(".ccls").forEach(e=>e.onchange=camSave);
  ["c_trigger","c_snapshot","c_vflip","c_hmirror","c_cooldown","c_rearm","c_score","c_match"].forEach(id=>$("#"+id).onchange=camSave);
  $("#c_score").oninput=e=>$("#c_scorev").textContent=e.target.value+"%";$("#c_match").oninput=e=>$("#c_matchv").textContent=e.target.value+"%";
  document.querySelectorAll(".sen").forEach(e=>{e.onchange=camSensorSave;if(e.type=="range")e.oninput=()=>e.nextElementSibling.textContent=e.value});
  $("#sen_reset").onclick=async()=>{await api("/api/cam",{sensor:{brightness:0,contrast:0,saturation:0,ae_level:0,gainceiling:2,wb_mode:0,effect:0,awb:true,aec:true,agc:true,lenc:true}});toast("Picture reset");camCfgShown=false;load()};
  $("#pp_add").onclick=async()=>{const n=$("#pp_name").value.trim();if(!n)return toast("Enter a name first");$("#pp_add").disabled=true;$("#pp_add").textContent="Looking...";
   try{await api("/api/cam/enroll",{name:n,notes:$("#pp_notes").value.trim()});toast("Got "+n+"'s face");}catch(e){toast(e.message)}$("#pp_add").disabled=false;$("#pp_add").textContent="Capture face";load()}}
 $("#c_trigger").checked=c.trigger;$("#c_snapshot").checked=c.snapshot;$("#c_vflip").checked=c.vflip;$("#c_hmirror").checked=c.hmirror;
 $("#c_score").value=c.score;$("#c_scorev").textContent=c.score+"%";$("#c_match").value=c.match||50;$("#c_matchv").textContent=(c.match||50)+"%";
 const q=c.sensor||{},def={brightness:0,contrast:0,saturation:0,ae_level:0,gainceiling:2,wb_mode:0,effect:0,awb:true,aec:true,agc:true,lenc:true};
 document.querySelectorAll(".sen").forEach(e=>{const v=q[e.dataset.k]??def[e.dataset.k];if(e.type=="checkbox")e.checked=!!v;else{e.value=v;if(e.type=="range")e.nextElementSibling.textContent=v}});
 $("#people").innerHTML=(c.people||[]).map(p=>`<div class="row" style="align-items:center;margin:6px 0"><b style="flex:0 0 auto">${esc(p.name)}</b><span class="hint" style="flex:1;margin:0 8px">${(p.ids||[]).length} photo(s)${p.notes?" · "+esc(p.notes):""}</span><button class="s" style="flex:0 0 auto" onclick="camForget('${esc(p.name).replace(/'/g,"\\'")}')">Forget</button></div>`).join("")||'<div class="hint">Nobody yet.</div>';$("#c_cooldown").value=c.cooldown;$("#c_rearm").value=c.rearm;
 document.querySelectorAll(".ccls").forEach(e=>e.checked=c.classes.includes(e.value));
 $("#cammodels").textContent=(C.status||("Models: "+(C.models.filter(m=>m.loaded).map(m=>m.id).join(", ")||"none loaded")))+(C.storage?" · storage "+C.storage:"");
 $("#camhint").textContent=`${C.sensor} · `+(C.detecting?"detection running":"detection paused while the Captain is chatting")}
function esc(s){return String(s||"").replace(/[&<>"]/g,c=>({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;"}[c]))}
async function camForget(n){if(!confirm("Forget "+n+"?"))return;await api("/api/cam/forget",{name:n});toast("Forgot "+n);load()}
async function camSensorSave(){const o={};document.querySelectorAll(".sen").forEach(e=>o[e.dataset.k]=e.type=="checkbox"?e.checked:+e.value);await api("/api/cam",{sensor:o})}
// ---- gift welcome
function wlRender(){const W=S.welcome;if(!W)return;if(!$("#wl_script").dataset.init){$("#wl_script").dataset.init=1;$("#wl_script").value=W.script||""}
 $("#wl_arm").checked=!!W.armed;$("#wl_rec").textContent=W.recording?"Recording...":"Record it";$("#wl_play").disabled=!W.have;}
$("#wl_rec").onclick=()=>api("/api/welcome/record",{script:$("#wl_script").value}).then(()=>{toast("The Captain is recording it - listen!");setTimeout(load,4000)}).catch(e=>toast(e.message));
$("#wl_play").onclick=()=>api("/api/welcome/play",{}).catch(e=>toast(e.message));
$("#wl_arm").onchange=e=>api("/api/welcome/arm",{on:e.target.checked}).then(()=>toast(e.target.checked?"Plays at the next power-up":"Off"));
$("#wl_gift").onclick=async()=>{if(!confirm("Gift-wrap the Captain? He forgets this Wi-Fi, restarts into setup mode, and plays the welcome message the next time he's powered on."))return;
 try{await api("/api/welcome/gift",{});toast("Gift-wrapped! Unplug him now.")}catch(e){toast(e.message)}};
// ---- songs
function muRender(){const M=S.music;if(!M)return;$("#mu_dance").checked=M.dance!==false;$("#mu_mouth").checked=M.mouth!==false;
 $("#mu_sd").textContent=M.sd?`${M.freeMB} MB free`:"no SD card";
 $("#mu_now").textContent=M.playing?"\u266A Playing: "+M.playing.replace(/\.mp3$/i,""):(M.sd?(M.songs.length+" song(s). Or just ask the Captain to sing one."):"Put a micro-SD card (FAT32) in the Captain's slot and restart him.");
 $("#mu_list").innerHTML=(M.songs||[]).map(s=>`<div class="row" style="align-items:center;margin:6px 0"><span style="flex:1">${esc(s.f.replace(/\.mp3$/i,""))} <span class="hint">${(s.kb/1024).toFixed(1)} MB</span></span><button class="s" style="flex:0 0 auto" data-play="${esc(s.f)}">&#9654;</button><button class="d" style="flex:0 0 auto;margin-left:6px" data-del="${esc(s.f)}">&#10005;</button></div>`).join("");
 document.querySelectorAll("#mu_list [data-play]").forEach(b=>b.onclick=()=>api("/api/music/play",{f:b.dataset.play}).then(()=>setTimeout(load,800)).catch(e=>toast(e.message)));
 document.querySelectorAll("#mu_list [data-del]").forEach(b=>b.onclick=async()=>{if(!confirm("Delete "+b.dataset.del+"?"))return;await api("/api/music/delete",{f:b.dataset.del});load()})}
$("#mu_rand").onclick=()=>api("/api/music/play",{f:""}).then(()=>setTimeout(load,800)).catch(e=>toast(e.message));
$("#mu_dance").onchange=$("#mu_mouth").onchange=()=>api("/api/music/opts",{dance:$("#mu_dance").checked,mouth:$("#mu_mouth").checked}).then(()=>toast("Saved"));
$("#mu_stop").onclick=()=>api("/api/music/stop",{}).then(()=>setTimeout(load,600));
$("#mu_up").onclick=async()=>{const files=[...$("#mu_file").files];if(!files.length)return toast("Pick some MP3s first");
 for(let i=0;i<files.length;i++){const f=files[i];$("#mu_msg").textContent=`Uploading ${f.name} (${i+1}/${files.length})...`;
  const ok=await new Promise(res=>{const x=new XMLHttpRequest();x.open("POST","/api/music/upload");x.upload.onprogress=e=>{if(e.lengthComputable)$("#mu_bar").style.width=(100*e.loaded/e.total)+"%"};
   x.onload=()=>{if(x.status!=200)toast(f.name+": "+x.responseText);res(x.status==200)};x.onerror=()=>{toast(f.name+": upload failed");res(false)};const fd=new FormData();fd.append("file",f,f.name);x.send(fd)});
  if(!ok)break}
 $("#mu_bar").style.width="0";$("#mu_msg").textContent="Done.";$("#mu_file").value="";load()};
// ---- servo setup
const SVP=[["head","Head"],["tail","Tail"]];let svBuilt=false,svT={};
function svMove(part,angle){angle=Math.max(0,Math.min(180,Math.round(angle)));$("#sv_"+part+"_a").textContent=angle+"\u00B0";$("#sv_"+part+"_r").value=angle;
 clearTimeout(svT[part]);svT[part]=setTimeout(()=>api("/api/servo/move",{ch:+$("#sv_"+part+"_ch").value,angle}).catch(e=>toast(e.message)),60)}
function svCur(part){return +$("#sv_"+part+"_r").value}
function svRender(){const V=S.servo;if(!V)return;const c=V.cfg||{};
 $("#sv_status").textContent=V.ok?"Servo board found \u2714":"Servo board not found. Check SDA/SCL/3.3V/GND, the 5V on the green terminal, and that A0 is bridged (address 0x41).";
 $("#sv_addr").value=c.addr||65;$("#sv_hold").value=c.maxhold||8;
 if(!svBuilt){svBuilt=true;$("#sv_parts").innerHTML=SVP.map(([k,n])=>`<div style="border-top:1px solid var(--line);margin-top:12px;padding-top:10px">
  <div class="row"><h2 style="margin:0;flex:0 0 auto">${n}</h2><span style="flex:0 0 auto;margin-left:auto;font-size:1.8em;font-weight:700;font-variant-numeric:tabular-nums" id="sv_${k}_a">90\u00B0</span></div>
  <div class="row"><label style="flex:0 0 auto;margin:0 8px 0 0">Channel</label><select id="sv_${k}_ch" style="flex:0 0 80px">${[...Array(16).keys()].map(i=>`<option>${i}</option>`).join("")}</select><span class="hint" id="sv_${k}_lim" style="margin-left:8px"></span></div>
  <input type="range" id="sv_${k}_r" min="0" max="180" value="90" style="width:100%;margin:12px 0;height:34px">
  <div class="row"><button class="s" data-p="${k}" data-d="-5">-5</button><button class="s" data-p="${k}" data-d="-1">-1</button><button class="s" data-p="${k}" data-d="1">+1</button><button class="s" data-p="${k}" data-d="5">+5</button></div>
  <div class="row" style="margin-top:8px"><button class="b" data-p="${k}" data-go="90">Center 90&deg;</button><button class="s" data-p="${k}" data-go="0">0&deg;</button><button class="s" data-p="${k}" data-go="180">180&deg;</button><button class="d" data-p="${k}" data-limp="1">Limp</button></div>
  <div class="row" style="margin-top:8px"><button class="s" data-p="${k}" data-save="rest">Save as In</button><button class="s" data-p="${k}" data-save="out">Save as Out</button><button class="s" data-p="${k}" data-test="1">Test In &harr; Out</button></div></div>`).join("");
  SVP.forEach(([k])=>{$("#sv_"+k+"_r").oninput=e=>svMove(k,+e.target.value);$("#sv_"+k+"_ch").onchange=e=>api("/api/servo/cfg",{[k]:{ch:+e.target.value}}).then(load)});
  document.querySelectorAll("#sv_parts button").forEach(b=>b.onclick=async()=>{const k=b.dataset.p,cf=(S.servo.cfg||{})[k]||{};
   if(b.dataset.d)svMove(k,svCur(k)+ +b.dataset.d);
   else if(b.dataset.go)svMove(k,+b.dataset.go);
   else if(b.dataset.limp)api("/api/servo/move",{ch:+$("#sv_"+k+"_ch").value,off:true}).then(()=>toast("Limp"));
   else if(b.dataset.save){await api("/api/servo/cfg",{[k]:{[b.dataset.save]:svCur(k)}});toast(`${k} ${b.dataset.save=="rest"?"In":"Out"} = ${svCur(k)}\u00B0`);load()}
   else if(b.dataset.test){for(let i=0;i<2;i++){svMove(k,cf.out??90);await new Promise(r=>setTimeout(r,900));svMove(k,cf.rest??90);await new Promise(r=>setTimeout(r,900))}}});
  $("#sv_hold").onchange=e=>api("/api/servo/cfg",{maxhold:+e.target.value}).then(()=>toast("Saved"));
  $("#sv_addr").onchange=e=>api("/api/servo/cfg",{addr:+e.target.value}).then(r=>{toast(r);load()})}
 SVP.forEach(([k])=>{const p=c[k]||{};$("#sv_"+k+"_ch").value=p.ch??(k=="head"?0:1);$("#sv_"+k+"_lim").textContent=`In ${p.rest??"-"}\u00B0 \u00B7 Out ${p.out??"-"}\u00B0`})}
async function camSave(){const cls=[...document.querySelectorAll(".ccls")].filter(e=>e.checked).map(e=>e.value);
 await api("/api/cam",{trigger:$("#c_trigger").checked,snapshot:$("#c_snapshot").checked,vflip:$("#c_vflip").checked,hmirror:$("#c_hmirror").checked,score:+$("#c_score").value,match:+$("#c_match").value,cooldown:+$("#c_cooldown").value,rearm:+$("#c_rearm").value,classes:cls});toast("Camera settings saved");load()}
async function camLoop(){if(camOn)return;camOn=true;let n=0,t0=Date.now();
 while($("#camera").classList.contains("on")){try{const r=await fetch("/cam.jpg?t="+Date.now());if(r.status==503){$("#camfps").textContent="paused while chatting";await new Promise(x=>setTimeout(x,1500));continue}if(r.ok){const det=JSON.parse(r.headers.get("X-Det")||"[]");const b=await r.blob();const u=URL.createObjectURL(b);const im=$("#camimg");
   await new Promise(res=>{im.onload=res;im.onerror=res;im.src=u});URL.revokeObjectURL(u);camDraw(det);n++;if(Date.now()-t0>2000){$("#camfps").textContent=(n*1000/(Date.now()-t0)).toFixed(1)+" fps";n=0;t0=Date.now()}}}catch(e){}
  await new Promise(r=>setTimeout(r,120))}camOn=false}
function camDraw(det){const im=$("#camimg"),cv=$("#camcv");cv.style.left=im.offsetLeft+"px";cv.style.top=im.offsetTop+"px";cv.style.width=im.clientWidth+"px";cv.style.height=im.clientHeight+"px";cv.width=im.clientWidth;cv.height=im.clientHeight;const g=cv.getContext("2d");g.clearRect(0,0,cv.width,cv.height);
 const sx=cv.width/(im.naturalWidth||320),sy=cv.height/(im.naturalHeight||240);g.lineWidth=2;g.font="13px sans-serif";
 det.forEach(d=>{const[x0,y0,x1,y1]=d.b;const col={person:"#3ee07a",dog:"#ffb02e",cat:"#5ab0ff",face:"#ff6bd6"}[d.l]||"#fff";g.strokeStyle=col;g.fillStyle=col;
  g.strokeRect(x0*sx,y0*sy,(x1-x0)*sx,(y1-y0)*sy);g.fillText(`${d.l} ${d.s}%`,x0*sx+3,Math.max(12,y0*sy-4))})}
$("#pvoice").innerHTML=VOICES.map(v=>`<option value="${v[0]}">${v[0]} (${v[1]})</option>`).join("");
$("#traits").innerHTML=TRAITS.map(t=>`<div class="trait"><span>${t[0].toUpperCase()+t.slice(1)}</span><input type="range" min="0" max="100" id="t_${t}" oninput="this.nextElementSibling.textContent=this.value"><b></b></div>`).join("");
async function load(){S=await api("/api/state");camRender();svRender();muRender();wlRender();$("#status").innerHTML=`v${S.version}${S.unhinged?" \u{1F92C}":""}<br>${S.state}`;renderSel(cur||S.active);renderFacts();$("#unh").checked=!!S.unhinged;$("#tz").value=S.tz;$("#wplace").value=S.wquery||"";$("#wunits").value=S.wunits||"F";$("#whint").textContent=S.wplace?"The Captain reports weather for "+S.wplace:"No location set: the Captain guesses from his internet connection.";$("#wake").innerHTML=(S.wakes||[]).map(x=>`<option value="${x.id}">${x.name}</option>`).join("");$("#wake").value=S.wake;$("#wakehint").textContent=(S.wakes||[]).length>1?"Say this to wake the Captain up. Takes effect right away.":"Only Hi ESP is installed. Reflash once over USB from the web installer (leave Erase unchecked) to get the other wake words.";$("#clock").textContent=S.time?"The Captain thinks it is "+S.time:"Clock not synced yet";$("#vol").value=S.volume;$("#volv").textContent=S.volume;$("#sysinfo").textContent=`Firmware ${S.version} · ${S.ip} · free RAM ${S.heap} · ${S.personas.length} personas · ${S.facts.length} memories`}
let firstLoad=true;
function renderSel(id){if(firstLoad){firstLoad=false;const a=S.personas.find(p=>p.id==S.active);if(a)setGroup(ptype(a))}
 const ps=S.personas.filter(p=>ptype(p)==G);const opt=p=>`<option value="${p.id}">${p.name}${p.id==S.active?" ★ active":""}</option>`;
 $("#psel").innerHTML=ps.map(opt).join("");if(!ps.find(p=>p.id==id))id=(ps.find(p=>p.id==S.active)||ps[0]||{}).id;
 if(!id){cur=null;$("#pname").value="";return}$("#psel").value=id;show(id)}
function show(id){cur=id;const p=S.personas.find(x=>x.id==id);if(!p)return;$("#pname").value=p.name||"";$("#pvoice").value=p.voice||"Algenib";$("#pinstr").value=p.instructions||"";$("#pcamgreet").value=p.camgreet||"";$("#pcamwrap").style.display=S.cam?"":"none";const t=p.traits||{};TRAITS.forEach(k=>{const e=$("#t_"+k);e.value=t[k]??50;e.nextElementSibling.textContent=e.value});const b=p.backstory||{};BS[G].forEach(f=>$("#b_"+f[0]).value=b[f[0]]||"")}
function collect(){const t={};TRAITS.forEach(k=>t[k]=+$("#t_"+k).value);const b={};BS[G].forEach(f=>b[f[0]]=$("#b_"+f[0]).value);return{id:cur,type:G,name:$("#pname").value.trim()||GROUP_NEW[G][0],voice:$("#pvoice").value,instructions:$("#pinstr").value,camgreet:$("#pcamgreet").value,traits:t,backstory:b}}
$("#psel").onchange=e=>show(e.target.value);
$("#psave").onclick=async()=>{const r=await api("/api/persona",collect());cur=r.id;await load();toast("Saved")};
$("#mkactive").onclick=async()=>{await api("/api/persona",collect());await api("/api/active",{id:cur});await load();toast("The Captain will use this persona")};
$("#pnew").onclick=async()=>{const r=await api("/api/persona",{id:"",type:G,name:GROUP_NEW[G][0],voice:GROUP_NEW[G][1],instructions:"",traits:Object.fromEntries(TRAITS.map(t=>[t,50])),backstory:{}});cur=r.id;await load();toast("Created")};
$("#pdup").onclick=async()=>{const p=collect();p.id="";p.name+=" copy";const r=await api("/api/persona",p);cur=r.id;await load();toast("Duplicated")};
$("#pdel").onclick=async()=>{if(S.personas.length<2)return toast("Keep at least one");if(!confirm("Delete this persona?"))return;await api("/api/persona/delete",{id:cur});cur=null;await load();toast("Deleted")};
function renderFacts(){$("#facts").innerHTML=S.facts.length?S.facts.map((f,i)=>`<div class="fact"><div>${f.replace(/</g,"&lt;")}</div><button class="d" onclick="delFact(${i})">&#x2715;</button></div>`).join(""):'<div class="hint" style="padding:10px 0">Nothing yet.</div>'}
async function saveFacts(){await api("/api/memory",{facts:S.facts});await load()}
window.delFact=async i=>{S.facts.splice(i,1);await saveFacts();toast("Forgotten")};
$("#addfact").onclick=async()=>{const v=$("#newfact").value.trim();if(!v)return;S.facts.push(v);$("#newfact").value="";await saveFacts();toast("Remembered")};
$("#unh").onchange=e=>api("/api/unhinged",{on:e.target.checked}).then(()=>{S.unhinged=e.target.checked;toast(e.target.checked?"Unhinged mode ON":"Unhinged mode off")});
$("#wake").onchange=e=>api("/api/wake",{id:e.target.value}).then(()=>{toast("Wake word: "+e.target.selectedOptions[0].text);load()});
$("#wsave").onclick=()=>api("/api/weather",{place:$("#wplace").value,units:$("#wunits").value}).then(r=>{toast("Weather: "+r);load()}).catch(e=>toast(e.message));
$("#wtest").onclick=()=>{$("#whint").textContent="Checking...";api("/api/weather/test").then(r=>$("#whint").textContent=r).catch(e=>$("#whint").textContent=e.message)};
$("#tz").onchange=e=>api("/api/tz",{tz:e.target.value}).then(()=>{toast("Time zone set");load()});
$("#vol").oninput=e=>$("#volv").textContent=e.target.value;$("#vol").onchange=e=>api("/api/volume",{v:+e.target.value}).then(()=>toast("Volume set"));
document.querySelectorAll("[data-m]").forEach(b=>b.onclick=()=>fetch("/api/test?m="+b.dataset.m));
$("#export").onclick=()=>location.href="/api/export";
$("#importb").onclick=()=>$("#importf").click();
$("#importf").onchange=async e=>{const f=e.target.files[0];if(!f)return;const j=JSON.parse(await f.text());await api("/api/import",j);cur=null;await load();toast("Restored")};
$("#presets").onclick=async()=>{if(!confirm("Replace all personas with the built-in presets?"))return;await api("/api/presets",{});cur=null;await load();toast("Presets restored")};
$("#restart").onclick=async()=>{if(!confirm("Restart the Captain?"))return;await api("/api/restart",{});toast("Restarting...")};
async function loadLog(){if(!$("#logs").classList.contains("on"))return;const t=await api("/api/logs");const e=$("#log");const atEnd=e.scrollTop+e.clientHeight>=e.scrollHeight-20;e.textContent=t;if(atEnd)e.scrollTop=e.scrollHeight;setTimeout(loadLog,2000)}
load();setInterval(()=>api("/api/state").then(s=>{S.state=s.state;$("#status").innerHTML=`v${s.version}<br>${s.state}`}).catch(()=>{}),5000);
</script></body></html>)HTML";

// ---------------------------------------------------------------- API
const char *billyStateText();   // in the main sketch

static bool readBody(JsonDocument &doc) {
  if (!web.hasArg("plain")) { web.send(400, "text/plain", "no body"); return false; }
  if (deserializeJson(doc, web.arg("plain"))) { web.send(400, "text/plain", "bad json"); return false; }
  return true;
}

static void sendJson(JsonDocument &doc) {
  String out; serializeJson(doc, out);
  web.send(200, "application/json", out);
}

static String slugify(String n) {
  String s; n.toLowerCase();
  for (char c : n) if (isalnum((unsigned char)c)) s += c;
  if (s.isEmpty()) s = "fish";
  String base = s; int i = 2;
  while (!findPersona(s).isNull()) s = base + String(i++);
  return s;
}

void registerWebApi() {
  web.on("/", HTTP_GET, [] { web.send_P(200, "text/html", WEB_PAGE); });

  web.on("/api/state", HTTP_GET, [] {
    PDoc d;
    d["version"] = String(FW_VERSION) + (strlen(FW_VARIANT) ? String(" ") + FW_VARIANT : String(""));
#ifdef SASSY_CAMERA
    if (camReady) camStateJson(d["cam"].to<JsonObject>());
#endif
    d["ip"] = WiFi.localIP().toString();
    d["state"] = billyStateText();
    d["volume"] = volume;
    d["unhinged"] = personasDoc["unhinged"] | false;
    d["tz"] = currentTz();
    servoStateJson(d["servo"].to<JsonObject>());
    musicStateJson(d["music"].to<JsonObject>());
    welcomeStateJson(d["welcome"].to<JsonObject>());
    d["wquery"] = personasDoc["weather"]["query"] | "";
    d["wplace"] = personasDoc["weather"]["place"] | "";
    d["wunits"] = weatherUnits();
    d["wake"] = personasDoc["wake"] | "wn9_hiesp";
    d["wakeName"] = activeWakeName();
    wakeListJson(d["wakes"].to<JsonArray>());
    d["time"] = localTimeText();
    d["heap"] = (uint32_t)ESP.getFreeHeap();
    d["active"] = activePersona()["id"].as<String>();
    d["personas"] = personasDoc["personas"];
    d["facts"] = memoryDoc["facts"];
    sendJson(d);
  });

  web.on("/api/persona", HTTP_POST, [] {
    PDoc in; if (!readBody(in)) return;
    String id = in["id"] | "";
    JsonObject p = id.length() ? findPersona(id) : JsonObject();
    if (p.isNull()) {
      p = personasDoc["personas"].as<JsonArray>().add<JsonObject>();
      id = slugify(in["name"] | "fish");
    }
    p.clear();
    p["id"] = id;
    p["name"] = (in["name"] | "Captain Catfish");
    String ty = in["type"] | "fish";
    p["type"] = (ty == "assistant" || ty == "pilot") ? ty : String("fish");
    p["voice"] = (in["voice"] | "Algenib");
    p["instructions"] = (in["instructions"] | "");
    p["camgreet"] = (in["camgreet"] | "");
    JsonObject t = p["traits"].to<JsonObject>();
    for (int i = 0; i < NUM_TRAITS; i++) t[TRAITS[i]] = constrain((int)(in["traits"][TRAITS[i]] | 50), 0, 100);
    JsonObject b = p["backstory"].to<JsonObject>();
    for (const char *k : {"origin", "species", "caught", "purpose", "awakening", "callsign", "hometown", "aircraft", "career", "hours", "story"})
      if (in["backstory"][k].is<const char *>() && strlen(in["backstory"][k] | "")) b[k] = (in["backstory"][k] | "");
    SAVE_OR_FAIL();
    if (id == activePersona()["id"].as<String>()) personaSwitchPending = true;
    Log.println("[web] saved persona " + p["name"].as<String>());
    PDoc r; r["id"] = id; sendJson(r);
  });

  web.on("/api/persona/delete", HTTP_POST, [] {
    PDoc in; if (!readBody(in)) return;
    String id = in["id"] | "";
    JsonArray arr = personasDoc["personas"];
    if (arr.size() < 2) { web.send(400, "text/plain", "keep one"); return; }
    for (size_t i = 0; i < arr.size(); i++)
      if (id == arr[i]["id"].as<String>()) { arr.remove(i); break; }
    if (findPersona(personasDoc["active"] | "").isNull()) personasDoc["active"] = arr[0]["id"].as<String>();
    SAVE_OR_FAIL();
    web.send(200, "text/plain", "ok");
  });

  web.on("/api/active", HTTP_POST, [] {
    PDoc in; if (!readBody(in)) return;
    String id = in["id"] | "";
    if (findPersona(id).isNull()) { web.send(404, "text/plain", "no such persona"); return; }
    personasDoc["active"] = id;
    SAVE_OR_FAIL();
    personaSwitchPending = true;
    Log.println("[web] active persona: " + activeName());
    web.send(200, "text/plain", "ok");
  });

  web.on("/api/memory", HTTP_POST, [] {
    PDoc in; if (!readBody(in)) return;
    JsonArray facts = memoryDoc["facts"].to<JsonArray>();
    for (JsonVariant v : in["facts"].as<JsonArray>()) {
      String f = v.as<String>(); f.trim();
      if (f.length() && facts.size() < MAX_FACTS) facts.add(f.substring(0, 200));
    }
    saveMemory();
    web.send(200, "text/plain", "ok");
  });

  web.on("/api/unhinged", HTTP_POST, [] {
    PDoc in; if (!readBody(in)) return;
    personasDoc["unhinged"] = (bool)(in["on"] | false);
    SAVE_OR_FAIL();
    personaSwitchPending = true;     // reconnect so the new rules apply right away
    Log.printf("[web] unhinged mode %s\n", (personasDoc["unhinged"] | false) ? "ON" : "off");
    web.send(200, "text/plain", "ok");
  });

  web.on("/api/wake", HTTP_POST, [] {
    PDoc in; if (!readBody(in)) return;
    if (setWakeWord(in["id"] | "")) web.send(200, "text/plain", "ok");
    else web.send(400, "text/plain", "that wake word isn't installed");
  });

  web.on("/api/weather", HTTP_POST, [] {
    PDoc in; if (!readBody(in)) return;
    String q = in["place"] | "", u = in["units"] | "F";
    q.trim();
    if (q.isEmpty()) { personasDoc.remove("weather"); personasDoc["weather"]["units"] = u; savePersonas(); web.send(200, "text/plain", "guessing from internet"); return; }
    String name = setWeatherLocation(q, u);
    if (name.isEmpty()) { web.send(400, "text/plain", "Couldn't find " + q + ". Try 'City, ST'."); return; }
    Log.printf("[weather] location set to %s\n", name.c_str());
    web.send(200, "text/plain", name);
  });
  web.on("/api/weather/test", HTTP_GET, [] { web.send(200, "text/plain", getWeather("now", "")); });

  web.on("/api/tz", HTTP_POST, [] {
    PDoc in; if (!readBody(in)) return;
    String tz = in["tz"] | DEFAULT_TZ;
    if (tz.length() < 3 || tz.length() > 60) { web.send(400, "text/plain", "bad tz"); return; }
    personasDoc["tz"] = tz;
    SAVE_OR_FAIL();
    applyTimezone();
    personaSwitchPending = true;     // reconnect so the new time applies right away
    Log.printf("[web] time zone %s -> %s\n", tz.c_str(), localTimeText().c_str());
    web.send(200, "text/plain", "ok");
  });

  web.on("/api/volume", HTTP_POST, [] {
    PDoc in; if (!readBody(in)) return;
    setVolume(in["v"] | volume);
    web.send(200, "text/plain", "ok");
  });

  web.on("/api/test", HTTP_GET, [] { testMotor(web.arg("m")); web.send(200, "text/plain", "ok"); });
  web.on("/api/logs", HTTP_GET, [] { web.send(200, "text/plain", Log.text()); });

  web.on("/api/export", HTTP_GET, [] {
    PDoc d;
    d["sassybass_backup"] = 1;
    d["personas"] = personasDoc;
    d["memory"] = memoryDoc;
    String out; serializeJsonPretty(d, out);
    web.sendHeader("Content-Disposition", "attachment; filename=\"sassybass-backup.json\"");
    web.send(200, "application/json", out);
  });

  web.on("/api/import", HTTP_POST, [] {
    PDoc in; if (!readBody(in)) return;
    if (!in["personas"]["personas"].is<JsonArray>() || in["personas"]["personas"].size() == 0) {
      web.send(400, "text/plain", "not a SassyBass backup"); return;
    }
    PDoc backup; backup.set(personasDoc);            // keep the old one if the copy fails
    if (!personasDoc.set(in["personas"]) || personasDoc.overflowed()) {
      personasDoc.set(backup);
      web.send(500, "text/plain", "The Captain ran out of memory restoring - nothing changed"); return;
    }
    if (in["memory"]["facts"].is<JsonArray>()) memoryDoc.set(in["memory"]);
    SAVE_OR_FAIL(); saveMemory();
    personaSwitchPending = true;
    Log.println("[web] backup restored");
    web.send(200, "text/plain", "ok");
  });

  web.on("/api/presets", HTTP_POST, [] {
    resetPersonasToPresets();
    personaSwitchPending = true;
    web.send(200, "text/plain", "ok");
  });

  web.on("/api/restart", HTTP_POST, [] {
    web.send(200, "text/plain", "ok");
    delay(300);
    ESP.restart();
  });
}
