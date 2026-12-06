// uiFramework32: what the 32 projects' settings pages share. tools/uipage.py puts it inside each page, in place of
// the page's script tag for ui.js (before its own script, which can then use all of this).
//
//   $(id), esc(text), toast(text, 'ok'|'bad'), post(url, body) -> {ok, msg}, seg(id, value)
//   the eye buttons on password boxes, and the section list that marks the one being read: set up by themselves
//   firmware({repo, device, hint, reload}): the Firmware section (<section class="card" id="s-fw"></section>)
//   wifi({...}): the Wi-Fi section (<section class="card" id="s-wifi"></section>); wifiFill(S) shows the settings
//   place({...}): the Location section (<section class="card" id="s-place" data-save></section>); placeFill(S)
const $=id=>document.getElementById(id);
function esc(t){return String(t).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]))}
const ICON_OK='<svg viewBox="0 0 20 20" fill="currentColor" class="mt-0.5 size-4 shrink-0 text-ok"><path fill-rule="evenodd" d="M16.7 5.3a1 1 0 0 1 0 1.4l-8 8a1 1 0 0 1-1.4 0l-4-4a1 1 0 1 1 1.4-1.4L8 12.6l7.3-7.3a1 1 0 0 1 1.4 0z" clip-rule="evenodd"/></svg>',
  ICON_BAD='<svg viewBox="0 0 20 20" fill="currentColor" class="mt-0.5 size-4 shrink-0 text-bad"><path fill-rule="evenodd" d="M10 18a8 8 0 1 0 0-16 8 8 0 0 0 0 16zM9 6a1 1 0 0 1 2 0v4a1 1 0 1 1-2 0V6zm1 8.5a1.2 1.2 0 1 0 0-2.4 1.2 1.2 0 0 0 0 2.4z" clip-rule="evenodd"/></svg>';
// toasts: a note in the corner that something was saved (or why not), gone after a few seconds
function toast(t,tone){const box=$('toasts'),d=document.createElement('div');d.className='toast';d.dataset.tone=tone||'ok';d.dataset.hide='';
  d.innerHTML=(tone=='bad'?ICON_BAD:ICON_OK)+'<span>'+esc(t)+'</span>';box.append(d);
  while(box.children.length>3)box.firstChild.remove();
  requestAnimationFrame(()=>requestAnimationFrame(()=>delete d.dataset.hide));  // slides in
  setTimeout(()=>{d.dataset.hide='';setTimeout(()=>d.remove(),300)},tone=='bad'?6000:3000)}
async function post(url,body){let r;
  try{r=await fetch(url,{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body||{})})}catch(e){return{ok:false,msg:'the board didn\'t answer'}}
  const t=await r.text();return{ok:r.ok,status:r.status,msg:r.ok?'':t,json:async()=>JSON.parse(t)}}  // (json: the answer, read)
// a segmented control (.seg): the button with data-v == v is the chosen one
function seg(id,v){for(const b of $(id).children)b.setAttribute('aria-pressed',b.dataset.v==v);$(id).dataset.v=v}

// the eye beside a password box (<div class="reveal"><input type="password" id="x"><button type="button" class="eye"
// data-for="x"></button></div>): shows what's typed, or hides it again
const EYE='<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M2.062 12.348a1 1 0 0 1 0-.696 10.75 10.75 0 0 1 19.876 0 1 1 0 0 1 0 .696 10.75 10.75 0 0 1-19.876 0"/><circle cx="12" cy="12" r="3"/></svg>',
  EYE_OFF='<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M10.733 5.076a10.744 10.744 0 0 1 11.205 6.575 1 1 0 0 1 0 .696 10.747 10.747 0 0 1-1.444 2.49"/><path d="M14.084 14.158a3 3 0 0 1-4.242-4.242"/><path d="M17.479 17.499a10.75 10.75 0 0 1-15.417-5.151 1 1 0 0 1 0-.696 10.75 10.75 0 0 1 4.446-5.143"/><path d="m2 2 20 20"/></svg>';
function eyes(){for(const b of document.querySelectorAll('.eye')){const box=document.getElementById(b.dataset.for);
  const show=on=>{box.type=on?'text':'password';b.innerHTML=on?EYE_OFF:EYE;const l=on?'Hide password':'Show password';
    b.setAttribute('aria-label',l);b.title=l;b.setAttribute('aria-pressed',on)};
  show(false);b.onclick=()=>{show(box.type=='password');box.focus()}}}

// the section being read is marked in the list of sections (.nav-link): the last one whose top is in the upper third
function navMarks(){const links=[...document.querySelectorAll('.nav-link')];if(!links.length)return;
  const mark=()=>{let cur=links[0];for(const a of links){const s=$(a.hash.slice(1));if(s&&s.getBoundingClientRect().top<innerHeight/3)cur=a}
    if(innerHeight+scrollY>=document.body.scrollHeight-4)cur=links[links.length-1];
    for(const a of links)a.setAttribute('aria-current',a==cur)};
  addEventListener('scroll',mark,{passive:true});addEventListener('resize',mark);mark()}

// ---- the Firmware section: the installed version, checking and installing, and what's new in the last 3 releases
// repo: where the releases are (for the phone to ask GitHub itself if the board can't); device: 'board' or 'screen';
// hint: a line under it; reload: come back by itself after installing (false if the page won't be there then)
function firmware(o){
  o=Object.assign({device:'board',hint:'',reload:true},o);
  const sec=$('s-fw');
  sec.innerHTML='<div class="card-head"><h2>Firmware</h2><p>Updates come from the '+esc(o.name||'')+' releases on GitHub. Your settings are kept.</p></div>'+
    '<div class="card-body"><div class="flex flex-wrap items-center justify-between gap-4">'+
    '<div><div class="text-sm text-dim">Installed version</div><div class="text-lg font-semibold tabular-nums" id="fwNow"></div></div>'+
    '<div class="flex gap-2"><button class="btn-secondary" id="fwCheck" type="button">Check for updates</button><button class="btn-primary" id="fwInstall" type="button" hidden>Install</button></div></div>'+
    '<div id="fwMsg" class="status"></div>'+(o.hint?'<p class="hint">'+esc(o.hint)+'</p>':'')+
    '<div id="fwNotes" class="mt-5 border-t border-line pt-4" hidden><h3 class="text-sm font-semibold text-fg">What\'s new</h3><div id="fwNotesList" class="mt-3 space-y-4"></div></div></div>';
  let poll=null,notesAsked=false;
  async function fw(check){
    let r;try{r=await(await fetch('/api/update'+(check?'?check=1':''))).json()}catch(e){poll=setTimeout(()=>fw(false),2000);return}
    const m=$('fwMsg');
    $('fwNow').textContent='v'+r.version;if($('verPill'))$('verPill').textContent='v'+r.version;$('fwInstall').hidden=r.state!='available';
    notes(r.version);
    m.dataset.tone=r.state=='available'||r.state=='done'?'ok':/failed/.test(r.state)?'bad':'';
    m.textContent={checking:'Checking...',up_to_date:'Up to date (latest is v'+r.latest+')',available:'v'+r.latest+' is available',
      no_release:'No releases on GitHub yet',offline:'Checking needs the internet: connect the '+o.device+' to Wi-Fi first',
      check_failed:'Couldn\'t check: '+r.error,installing:'Installing v'+r.latest+'... '+r.progress+'% (keep it plugged in)',
      install_failed:'Install failed: '+r.error+'. Nothing changed',done:'Installed. The '+o.device+' is restarting'}[r.state]||'';
    $('fwCheck').disabled=r.state=='installing'||r.state=='checking';
    clearTimeout(poll);if(r.state=='checking'||r.state=='installing'||check)poll=setTimeout(()=>fw(false),r.state=='checking'||check?800:1000);
    if(r.state=='done'&&o.reload)setTimeout(()=>location.reload(),15000)}
  // what's new: the board fetches it (the phone may be on its setup network, with no internet); failing that, the phone tries
  async function notes(now){
    if(notesAsked)return;notesAsked=true;
    let rel=null;
    for(let i=0;i<30&&!rel;i++){let r;try{r=await(await fetch('/api/notes'+(i?'':'?again=1'))).json()}catch(e){break}
      if(r.state=='ready')rel=r.releases;else if(r.state=='failed')break;else await new Promise(k=>setTimeout(k,1000))}
    if(!rel&&o.repo){try{const r=await fetch('https://api.github.com/repos/'+o.repo+'/releases?per_page=3',{headers:{Accept:'application/vnd.github+json'}});if(!r.ok)return;rel=await r.json()}catch(e){return}}
    if(!rel)return;
    const L=$('fwNotesList');L.replaceChildren();
    for(const x of rel){
      const v=String(x.tag_name||'').replace(/^v/i,''),d=new Date(x.published_at);
      const items=String(x.body||'').split('\n').map(s=>s.trim()).filter(s=>/^[-*] /.test(s)).map(s=>s.slice(2).replace(/;\s*v\d+(\.\d+)+$/,'').trim()).filter(Boolean);
      const box=document.createElement('div'),h=document.createElement('div'),ul=document.createElement('ul');
      h.className='text-sm font-semibold text-fg';
      h.textContent='v'+v+(isNaN(d)?'':'  ·  '+d.toLocaleDateString(undefined,{day:'numeric',month:'short',year:'numeric'}))+(v==now?'  ·  installed':'');
      ul.className='mt-1 list-disc space-y-1 pl-5 text-sm text-dim';
      for(const t of items.length?items:['No notes for this one']){const li=document.createElement('li');li.textContent=t;ul.append(li)}
      box.append(h,ul);L.append(box)}
    $('fwNotes').hidden=!rel.length}
  $('fwCheck').onclick=()=>fw(true);
  $('fwInstall').onclick=async()=>{const r=await post('/api/update');if(!r.ok){toast('Not installed: '+r.msg,'bad');return}$('fwInstall').hidden=true;fw(false)};
  fw(true)}

// ---- the Wi-Fi section: the saved network, finding one and joining it, and the setup network's password
// name: the board's name; about: the line under the heading; host: its .local name (for after joining);
// joined(r): what to say once joined (default: it restarts, and where the page is then);
// apPass: the setup network's password can be set here (POST /api/appass); setupNote: HTML about the setup network
// instead; apHint: a line about it; pill: show the Wi-Fi state in the header's #netPill (default true)
let wifiS={};
function wifi(o){
  o=Object.assign({pill:true,about:'The home network the board uses (2.4 GHz).'},o);
  const sec=$('s-wifi');
  sec.innerHTML='<div class="card-head"><h2>Wi-Fi</h2><p>'+esc(o.about)+'</p></div><div class="card-body">'+
    '<div class="flex flex-wrap items-center justify-between gap-3"><div id="wifiNow" class="text-sm text-dim"></div><button class="btn-secondary" id="scanBtn" type="button">Find networks</button></div>'+
    '<div id="nets" class="pick-list" hidden></div>'+
    '<div class="grid gap-5 sm:grid-cols-2"><div><label class="field-label" for="ssid">Network</label><input type="text" id="ssid" autocomplete="off" autocapitalize="none"></div>'+
    '<div><label class="field-label" for="pass">Password</label><div class="reveal"><input type="password" id="pass" autocomplete="off" placeholder="Type it again to change it"><button type="button" class="eye" data-for="pass"></button></div>'+
    '<p class="hint">A saved password is never shown.</p></div></div>'+
    '<div class="flex flex-wrap items-center gap-4"><button class="btn-primary" id="joinBtn" type="button">Save and connect</button><div id="joinMsg" class="status"></div></div>'+
    (o.apPass?'<div class="border-t border-line pt-5"><label class="toggle-row pb-0"><span class="font-medium">Require a password to join '+esc(o.name)+'</span><input type="checkbox" class="switch" id="apOn"></label>'+
      '<p class="hint">'+esc(o.apHint||'')+'</p></div>'+
      '<div id="apSet" class="grid gap-5 sm:grid-cols-2" hidden><div><label class="field-label" for="apPass">Password</label><div class="reveal"><input type="password" id="apPass" autocomplete="off" autocapitalize="none" spellcheck="false" maxlength="63" placeholder="8 to 63 characters, no spaces"><button type="button" class="eye" data-for="apPass"></button></div>'+
      '<p class="hint" id="apNow"></p></div></div>'+
      '<div class="flex flex-wrap items-center gap-4"><button class="btn-secondary" id="apSetBtn" type="button" hidden>Save password</button><div id="apMsg" class="status"></div></div>'
    :o.setupNote?'<div class="border-t border-line pt-5"><p class="hint">'+o.setupNote+'</p></div>':'')+'</div>';
  $('scanBtn').onclick=async()=>{
    $('scanBtn').textContent='Looking...';$('scanBtn').disabled=true;$('nets').hidden=true;
    for(let i=0;i<20;i++){let r;try{r=await(await fetch('/api/scan')).json()}catch(e){break}
      if(!r.scanning){$('nets').innerHTML='';
        for(const n of r.networks){const d=document.createElement('div');d.innerHTML='<span class="font-medium">'+esc(n.ssid)+'</span><span class="text-xs text-dim">'+(n.rssi>-60?'strong':n.rssi>-72?'good':'weak')+(n.open?'':' · locked')+'</span>';
          d.onclick=()=>{$('ssid').value=n.ssid;$('pass').focus();$('nets').hidden=true};$('nets').append(d)}
        $('nets').hidden=!r.networks.length;if(!r.networks.length)$('joinMsg').textContent='No networks found';break}
      await new Promise(z=>setTimeout(z,700))}
    $('scanBtn').textContent='Find networks';$('scanBtn').disabled=false};
  $('joinBtn').onclick=async()=>{
    const ssid=$('ssid').value.trim();if(!ssid){$('joinMsg').textContent='Choose a network first';return}
    const r=await post('/api/wifi',{ssid,pass:$('pass').value});
    if(!r.ok){toast('Wi-Fi not saved: '+r.msg,'bad');return}
    toast('Wi-Fi saved: connecting to '+ssid);$('pass').value='';wifiS.ssid=ssid;wifiS.passSaved=true;wifiFill(wifiS);wifiStatus(true)};
  const joined=o.joined||(r=>'Connected to '+r.ssid+'. '+o.name+' restarts now; then this page is at http://'+r.ip+'/'+(o.host?' and http://'+o.host+'/':''));
  let polling=false;
  window.wifiStatus=async watch=>{let r;try{r=await(await fetch('/api/status')).json()}catch(e){if(o.pill&&$('netPill')){$('netPill').dataset.tone='bad';$('netText').textContent='No answer'}return}
    const m=$('joinMsg');m.dataset.tone=r.state=='connected'?'ok':r.state=='failed'?'bad':'';
    m.textContent=r.state=='connected'?(r.restarting?joined(r):'Connected to '+r.ssid):r.state=='connecting'?'Connecting to '+r.ssid+'...':r.state=='failed'?'Couldn\'t join '+r.ssid+': check the name and password':'';
    if(o.pill&&$('netPill')){$('netPill').dataset.tone=r.ip?'ok':r.state=='connecting'?'busy':r.ap?'busy':'bad';
      $('netText').textContent=r.ip||(r.state=='connecting'?'Connecting':r.ap?'Setup network':'Offline')}
    if((watch||r.state=='connecting')&&!polling&&r.state!='connected'&&r.state!='failed'){polling=true;setTimeout(()=>{polling=false;wifiStatus(true)},1500)}};
  if(o.apPass){
    const setAp=async pass=>{const m=$('apMsg');
      if(pass&&!/^[\x21-\x7e]{8,63}$/.test(pass)){m.dataset.tone='bad';m.textContent='8 to 63 letters, digits or symbols, no spaces';return}
      const r=await post('/api/appass',{pass});
      if(!r.ok){toast('Password not saved: '+r.msg,'bad');return}
      $('apPass').value='';m.textContent='';wifiS.apPassSet=!!pass;wifiFill(wifiS);
      toast((pass?'Password saved.':'Password removed: the network is open.')+' If you\'re on the '+o.name+' network, join it again'+(pass?' with the new password':'')+', then reload this page')};
    window.showAp=()=>{const on=$('apOn').checked;$('apSet').hidden=$('apSetBtn').hidden=!on;
      $('apNow').textContent=wifiS.apPassSet?'A password is set. Type a new one to change it.':'Not set yet: the network stays open until you save one.';
      $('apSetBtn').textContent=wifiS.apPassSet?'Change password':'Save password'};
    $('apOn').onchange=()=>{$('apMsg').textContent='';if(!$('apOn').checked&&wifiS.apPassSet)setAp('');else showAp()};
    $('apSetBtn').onclick=()=>{const p=$('apPass').value;if(!p){$('apMsg').dataset.tone='bad';$('apMsg').textContent='Type a password first';return}setAp(p)}}
  eyes();wifiStatus()}
// the settings as loaded (ssid, passSaved, apPassSet)
function wifiFill(S){wifiS=S;
  $('wifiNow').innerHTML=S.ssid?('Saved: <b class="text-fg">'+esc(S.ssid)+'</b>'+(S.passSaved?' (password saved)':'')):'No network saved yet';
  if(!$('ssid').value)$('ssid').value=S.ssid||'';
  if($('apOn')){$('apOn').checked=!!S.apPassSet;showAp()}}

// ---- the Location section: a town search (GET /api/places), and its latitude and longitude
// about: the line under the heading; picked(p): a town was chosen ({name, lat, lon, timezone}); the page saves it;
// coords:false leaves out the latitude and longitude (a board that only wants the time zone)
function place(o){
  const sec=$('s-place');
  sec.innerHTML='<div class="card-head"><h2>Location</h2><p>'+esc(o.about||'')+'</p></div><div class="card-body">'+
    '<div class="flex items-start gap-3 rounded-lg border border-line bg-field px-4 py-3"><svg class="mt-0.5 size-5 shrink-0 text-acc" viewBox="0 0 20 20" fill="currentColor" aria-hidden="true"><path fill-rule="evenodd" d="M10 18s6-5.2 6-10A6 6 0 0 0 4 8c0 4.8 6 10 6 10zm0-7.5a2.5 2.5 0 1 0 0-5 2.5 2.5 0 0 0 0 5z" clip-rule="evenodd"/></svg>'+
    '<div><div id="placeNow" class="font-medium"></div><div id="tzNow" class="text-sm text-dim"></div></div></div>'+
    '<div><label class="field-label" for="q">Find a town</label><div class="flex gap-2"><input type="text" id="q" placeholder="e.g. Christchurch"><button class="btn-secondary" id="findBtn" type="button">Search</button></div><div id="placeMsg" class="status mt-2"></div></div>'+
    '<div id="places" class="pick-list" hidden></div>'+
    (o.coords===false?'':'<details class="group"><summary class="flex cursor-pointer list-none items-center gap-1.5 text-sm font-medium text-dim hover:text-fg"><svg class="size-4 transition group-open:rotate-90" viewBox="0 0 20 20" fill="currentColor" aria-hidden="true"><path d="M7 4l6 6-6 6z"/></svg>Latitude and longitude</summary>'+
    '<div class="mt-4 grid gap-5 sm:grid-cols-2"><div><label class="field-label" for="lat">Latitude</label><input type="text" id="lat" inputmode="decimal"></div><div><label class="field-label" for="lon">Longitude</label><input type="text" id="lon" inputmode="decimal"></div></div></details>')+'</div>';
  $('findBtn').onclick=async()=>{
    const q=$('q').value.trim();if(!q)return;$('placeMsg').dataset.tone='';$('placeMsg').textContent='Searching...';$('places').hidden=true;
    let r;try{r=await fetch('/api/places?q='+encodeURIComponent(q))}catch(e){}
    if(!r||!r.ok){$('placeMsg').dataset.tone='bad';$('placeMsg').textContent=r&&r.status==503?'Searching needs the internet: connect the board to Wi-Fi first (or type the latitude and longitude)':'Search failed';return}
    const list=await r.json();$('placeMsg').textContent=list.length?'Choose one:':'Nothing found';$('places').innerHTML='';
    for(const p of list){const d=document.createElement('div');d.innerHTML='<span class="font-medium">'+esc(p.name)+'</span><span class="text-xs text-dim">'+esc(p.timezone)+'</span>';
      d.onclick=()=>{$('placeNow').textContent=p.name;$('tzNow').textContent=p.timezone;if($('lat')){$('lat').value=p.lat;$('lon').value=p.lon}$('places').hidden=true;$('placeMsg').textContent='';if(o.picked)o.picked(p,d)};$('places').append(d)}
    $('places').hidden=!list.length};
  $('q').onkeydown=e=>{if(e.key=='Enter')$('findBtn').onclick()}}
function placeFill(S){$('placeNow').textContent=S.place||'No place set';$('tzNow').textContent=S.tzName||'';if($('lat')){$('lat').value=S.lat;$('lon').value=S.lon}}

addEventListener('DOMContentLoaded',()=>{eyes();navMarks()});
