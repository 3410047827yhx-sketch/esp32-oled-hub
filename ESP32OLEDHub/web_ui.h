#pragma once

const char HUB_WEB_UI[] PROGMEM = R"OLEDHUBHTML(
<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
  <meta name="theme-color" content="#10120e">
  <title>OLED HUB CONTROL</title>
  <style>
    :root{--ink:#10120e;--paper:#ece8dc;--card:#faf6e9;--acid:#c9ff36;--signal:#ff6a4d;--muted:#71736a;--line:#30332c;--shadow:4px 4px 0 var(--ink)}
    *{box-sizing:border-box}
    html{background:var(--ink);scroll-behavior:smooth}
    body{margin:0;min-height:100vh;color:var(--ink);background-color:var(--paper);background-image:linear-gradient(90deg,rgba(16,18,14,.045) 1px,transparent 1px),linear-gradient(rgba(16,18,14,.045) 1px,transparent 1px);background-size:18px 18px;font-family:"Bahnschrift Condensed","Aptos Narrow",sans-serif}
    button,input,select{font:inherit}
    button{cursor:pointer}
    .shell{max-width:820px;margin:auto;padding:18px 16px 112px}
    header{display:grid;grid-template-columns:1fr auto;gap:12px;align-items:start;padding-bottom:15px;border-bottom:4px solid var(--ink)}
    .eyebrow,.hint,.kicker{font:800 10px/1.2 ui-monospace,monospace;letter-spacing:.14em;text-transform:uppercase}
    .eyebrow{color:#4e5048}
    h1{margin:7px 0 0;font-size:clamp(38px,10vw,70px);line-height:.8;letter-spacing:-.055em;text-transform:uppercase}
    .version{border:2px solid var(--ink);padding:7px 9px;background:var(--acid);font:900 11px/1 ui-monospace,monospace;box-shadow:3px 3px 0 var(--ink)}
    .status-strip{display:flex;justify-content:space-between;gap:12px;margin:13px 0 20px;font:800 10px/1.3 ui-monospace,monospace;text-transform:uppercase}
    .status-dot::before{content:"";display:inline-block;width:8px;height:8px;margin-right:7px;border-radius:50%;background:var(--acid);border:1px solid var(--ink)}
    .preview-block{position:relative;margin:0 0 26px;padding:19px;background:var(--ink);color:var(--paper);box-shadow:var(--shadow);overflow:hidden}
    .preview-block::after{content:"128 × 64";position:absolute;right:-13px;top:17px;padding:4px 18px;background:var(--acid);color:var(--ink);transform:rotate(8deg);font:900 10px ui-monospace,monospace}
    .section-label{margin:0 0 13px;font:900 12px/1 ui-monospace,monospace;letter-spacing:.13em;text-transform:uppercase}
    .oled-frame{width:min(100%,512px);aspect-ratio:2/1;margin:auto;padding:10px;border:2px solid #51554a;border-radius:7px;background:#070807;box-shadow:inset 0 0 25px #000,0 0 34px rgba(201,255,54,.08)}
    canvas{display:block;width:100%;height:100%;image-rendering:pixelated;background:#020302}
    .preview-tip{display:flex;justify-content:space-between;margin-top:11px;color:#a8aa9e;font:700 10px/1.2 ui-monospace,monospace}
    .panel{margin-top:26px}
    .panel-head{display:flex;align-items:end;justify-content:space-between;gap:12px;margin-bottom:10px;padding-bottom:7px;border-bottom:2px solid var(--ink)}
    h2{margin:0;font-size:27px;line-height:1;text-transform:uppercase;letter-spacing:-.025em}
    .hint{color:var(--muted);text-align:right}
    .field-grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:10px}
    .field-grid.three{grid-template-columns:repeat(3,minmax(0,1fr))}
    label.field,.readout{display:block;min-width:0;padding:11px;border:2px solid var(--ink);background:var(--card);box-shadow:3px 3px 0 var(--ink)}
    .field.wide,.readout.wide{grid-column:1/-1}
    .field span,.readout span{display:block;margin-bottom:7px;color:#5d5e56;font:800 9px ui-monospace,monospace;text-transform:uppercase;letter-spacing:.09em}
    input,select{width:100%;min-width:0;border:0;border-bottom:2px solid var(--ink);border-radius:0;outline:0;background:transparent;color:var(--ink);font-size:17px;font-weight:800}
    input:focus,select:focus{border-color:#719400;box-shadow:0 2px 0 #719400}
    input[type=checkbox]{width:19px;height:19px;margin:0;accent-color:#719400}
    .check{display:flex!important;align-items:center;justify-content:space-between;gap:12px;min-height:63px}
    .check span{margin:0}
    .mono{font-family:ui-monospace,monospace;font-size:14px}
    .secret-note{margin-top:7px;color:var(--muted);font:700 9px ui-monospace,monospace;text-transform:uppercase}
    .readout strong{display:block;font:950 23px/1 ui-monospace,monospace}
    .action{min-height:42px;border:2px solid var(--ink);background:var(--ink);color:var(--acid);font-weight:900;text-transform:uppercase;letter-spacing:.08em;box-shadow:3px 3px 0 #6c6f65}
    .action.secondary{background:transparent;color:var(--ink);box-shadow:3px 3px 0 var(--ink)}
    .action:active{transform:translate(2px,2px);box-shadow:1px 1px 0 var(--ink)}
    .inline-actions{display:grid;grid-template-columns:1fr 1fr;gap:10px;margin-top:10px}
    .ota-card{padding:13px;border:2px solid var(--ink);background:var(--card);box-shadow:3px 3px 0 var(--ink)}
    .ota-meter{height:18px;margin:10px 0 12px;border:2px solid var(--ink);background:#d5d2c9;overflow:hidden}
    .ota-meter div{width:0;height:100%;background:var(--acid);transition:width .18s}
    .ota-note{margin:10px 0 0;color:var(--muted);font:800 10px/1.5 ui-monospace,monospace}
    .ota-file{margin-top:10px}
    .ota-file input{padding-bottom:6px;font-size:14px}
    .apps{display:grid;gap:10px}
    .app-card{display:grid;grid-template-columns:38px minmax(0,1fr) auto;gap:10px;align-items:center;padding:11px;border:2px solid var(--ink);background:var(--card);box-shadow:3px 3px 0 var(--ink);transition:transform .16s,opacity .16s}
    .app-card.off{opacity:.46;box-shadow:none}
    .app-card.dragging{transform:scale(1.02) rotate(-.5deg);box-shadow:7px 8px 0 var(--ink);z-index:4}
    .grab{height:44px;border:0;background:var(--ink);color:var(--acid);font:900 14px ui-monospace,monospace;touch-action:none;cursor:grab}
    .app-id{font:900 9px/1 ui-monospace,monospace;color:var(--muted);text-transform:uppercase;letter-spacing:.14em}
    .app-name{margin-top:5px;text-transform:uppercase}
    .controls{display:grid;grid-template-columns:31px 31px;gap:4px}
    .mini{width:31px;height:28px;border:1px solid var(--ink);background:transparent;font:900 9px ui-monospace,monospace}
    .toggle{grid-column:1/3;position:relative;width:66px;height:28px;border:2px solid var(--ink);background:#bbb9af;padding:0}
    .toggle::after{content:"OFF";position:absolute;inset:2px auto 2px 2px;display:grid;place-items:center;width:30px;background:var(--ink);color:var(--paper);font:900 8px ui-monospace,monospace;transition:left .15s,transform .15s}
    .toggle.on{background:var(--acid)}
    .toggle.on::after{content:"ON";left:100%;transform:translateX(-34px)}
    .savebar{position:fixed;z-index:10;left:0;right:0;bottom:0;padding:12px max(16px,calc((100vw - 788px)/2));padding-bottom:max(12px,env(safe-area-inset-bottom));background:rgba(16,18,14,.95);backdrop-filter:blur(8px);border-top:1px solid #44483e}
    .save{width:100%;height:53px;border:2px solid var(--acid);background:var(--acid);color:var(--ink);font-size:17px;font-weight:950;text-transform:uppercase;letter-spacing:.1em;box-shadow:4px 4px 0 #5e741f}
    .save.busy{background:#d5d2c9;border-color:#d5d2c9;color:#777;box-shadow:none}
    .toast{position:fixed;z-index:30;left:50%;bottom:84px;transform:translate(-50%,18px);min-width:240px;max-width:calc(100vw - 32px);padding:12px 16px;border:2px solid var(--ink);background:var(--acid);box-shadow:4px 4px 0 var(--ink);font:900 11px ui-monospace,monospace;text-align:center;text-transform:uppercase;opacity:0;pointer-events:none;transition:.2s}
    .toast.show{opacity:1;transform:translate(-50%,0)}
    .toast.bad{background:var(--signal)}
    @media(max-width:600px){.field-grid,.field-grid.three{grid-template-columns:1fr}.field.wide,.readout.wide{grid-column:auto}.shell{padding-top:14px}.preview-block{margin-left:-16px;margin-right:-16px;box-shadow:none}.status-strip{font-size:9px}.panel-head{align-items:start}.app-card{grid-template-columns:34px minmax(0,1fr) auto}}
    @media(prefers-reduced-motion:reduce){*{transition:none!important;scroll-behavior:auto!important}}
  </style>
</head>
<body>
  <main class="shell">
    <header><div><div class="eyebrow">ESP32-S3 / DEVICE CONTROL</div><h1>OLED<br>HUB</h1></div><div class="version">FW 0.4.0</div></header>
    <div class="status-strip"><span class="status-dot" id="connection">DEVICE ONLINE</span><span id="network_summary">AP / 192.168.4.1</span></div>

    <section class="preview-block">
      <p class="section-label">Live menu preview</p>
      <div class="oled-frame"><canvas id="oled" width="128" height="64" aria-label="OLED menu preview"></canvas></div>
      <div class="preview-tip"><span>BOOT: NEXT</span><span>HOLD: OPEN</span></div>
    </section>

    <section class="panel">
      <div class="panel-head"><h2>Hub appearance</h2><span class="hint">Stored in NVS</span></div>
      <div class="field-grid">
        <label class="field"><span>Device title</span><input id="title" type="text" maxlength="12" value="OLED HUB" autocomplete="off"></label>
        <label class="field"><span>Menu style</span><select id="theme"><option value="outline">Outline / clean</option><option value="solid">Solid / loud</option></select></label>
      </div>
    </section>

    <section class="panel">
      <div class="panel-head"><h2>Network</h2><span class="hint" id="wifi_status">Home Wi-Fi not set</span></div>
      <div class="field-grid">
        <label class="field"><span>Home Wi-Fi SSID</span><input id="wifi_ssid" type="text" maxlength="32" autocomplete="off"></label>
        <label class="field"><span>Wi-Fi password</span><input id="wifi_password" type="password" maxlength="63" autocomplete="new-password"><div class="secret-note" id="wifi_secret">Blank keeps existing</div></label>
        <label class="field check"><span>Clear stored Wi-Fi password</span><input id="clear_wifi_password" type="checkbox"></label>
        <div class="readout"><span>Connection</span><strong id="wifi_readout">OFFLINE</strong></div>
      </div>
    </section>

    <section class="panel">
      <div class="panel-head"><h2>MQTT / Home Assistant</h2><span class="hint">LAN broker / auto discovery</span></div>
      <div class="field-grid three">
        <label class="field check"><span>Enable MQTT</span><input id="mqtt_enabled" type="checkbox"></label>
        <label class="field"><span>Broker host</span><input id="mqtt_host" class="mono" type="text" maxlength="63" placeholder="192.168.1.10"></label>
        <label class="field"><span>Port</span><input id="mqtt_port" class="mono" type="number" min="1" max="65535" value="1883"></label>
        <label class="field"><span>Username</span><input id="mqtt_user" class="mono" type="text" maxlength="32" autocomplete="off"></label>
        <label class="field"><span>Password</span><input id="mqtt_password" type="password" maxlength="64" autocomplete="new-password"><div class="secret-note" id="mqtt_secret">Blank keeps existing</div></label>
        <label class="field"><span>Base topic</span><input id="mqtt_topic" class="mono" type="text" maxlength="48" placeholder="oledhub/8428"></label>
        <label class="field check"><span>Clear MQTT password</span><input id="clear_mqtt_password" type="checkbox"></label>
        <div class="readout"><span>Broker state</span><strong id="mqtt_readout">OFFLINE</strong></div>
      </div>
    </section>

    <section class="panel">
      <div class="panel-head"><h2>Utility Apps</h2><span class="hint">Fixed integrations only</span></div>
      <div class="field-grid three">
        <label class="field check"><span>Enable weather</span><input id="weather_enabled" type="checkbox"></label>
        <label class="field"><span>Latitude</span><input id="weather_lat" class="mono" type="number" min="-90" max="90" step="0.00001" value="31.2304"></label>
        <label class="field"><span>Longitude</span><input id="weather_lon" class="mono" type="number" min="-180" max="180" step="0.00001" value="121.4737"></label>
        <label class="field wide"><span>QR text (32 ASCII max)</span><input id="qr_text" class="mono" type="text" maxlength="32" value="http://192.168.4.1"></label>
        <label class="field"><span>Next event title</span><input id="calendar_title" type="text" maxlength="20" value="NO EVENT"></label>
        <label class="field"><span>Next event date / time</span><input id="calendar_datetime" class="mono" type="datetime-local"><input id="calendar_epoch" type="hidden" value="0"></label>
        <label class="field check"><span>Enable server monitor</span><input id="monitor_enabled" type="checkbox"></label>
        <label class="field wide"><span>HTTP / HTTPS health URL</span><input id="monitor_url" class="mono" type="url" maxlength="160" placeholder="http://192.168.1.20/health"></label>
      </div>
      <div class="field-grid three" style="margin-top:10px">
        <div class="readout"><span>Focus today</span><strong id="focus_today">0</strong></div>
        <div class="readout"><span>Total sessions</span><strong id="focus_sessions">0</strong></div>
        <div class="readout"><span>Total minutes</span><strong id="focus_minutes">0</strong></div>
      </div>
      <div class="inline-actions"><button class="action secondary" id="reset_focus" type="button">Reset focus stats</button><button class="action" id="test_notification" type="button">Send test notification</button></div>
    </section>

    <section class="panel" id="ota_panel">
      <div class="panel-head"><h2>无线烧录</h2><span class="hint">手机 / 电脑 OTA</span></div>
      <div class="ota-card">
        <div class="field-grid three">
          <div class="readout"><span>当前固件</span><strong id="ota_version">0.4.0</strong></div>
          <div class="readout"><span>芯片</span><strong id="ota_chip">ESP32-S3</strong></div>
          <div class="readout"><span>可用空间</span><strong id="ota_space">--</strong></div>
        </div>
        <div class="ota-meter" aria-label="Firmware upload progress"><div id="ota_bar"></div></div>
        <div class="readout wide"><span>烧录状态</span><strong id="ota_state">等待选择固件</strong></div>
        <label class="field wide ota-file"><span>选择 Arduino 编译生成的 .bin 固件</span><input id="firmware_file" type="file" accept=".bin,application/octet-stream"></label>
        <div class="inline-actions"><button class="action secondary" id="refresh_ota" type="button">刷新状态</button><button class="action" id="upload_fw" type="button">上传并烧录</button></div>
        <p class="ota-note">首次安装仍然需要 Type-C。之后连接 OLED-Hub 热点并打开 192.168.4.1，就能在这里无线更新；烧录时不要断电。</p>
      </div>
    </section>

    <section class="panel">
      <div class="panel-head"><h2>Installed apps</h2><span class="hint">Drag or use arrows</span></div>
      <div class="apps" id="apps"></div>
    </section>
  </main>

  <div class="savebar"><button class="save" id="save">Save & apply to OLED</button></div>
  <div class="toast" id="toast" role="status"></div>

  <script>
    const defaults=[
      {id:'dino',name:'DINO RUN',enabled:true},{id:'codex',name:'CODEX',enabled:true},{id:'timer',name:'FOCUS',enabled:true},
      {id:'home',name:'HOME',enabled:true},{id:'notify',name:'NOTIFY',enabled:true},{id:'shortcut',name:'SHORTCUT',enabled:true},
      {id:'qr',name:'QR CODE',enabled:true},{id:'calendar',name:'CALENDAR',enabled:true},{id:'weather',name:'WEATHER',enabled:true},
      {id:'server',name:'SERVER',enabled:true},{id:'wifi',name:'WI-FI',enabled:true},{id:'clock',name:'CLOCK',enabled:true},
      {id:'pet',name:'PIXEL PET',enabled:true},{id:'reaction',name:'REACTION',enabled:true},{id:'system',name:'SYSTEM',enabled:true}
    ];
    const fallbackSettings={wifi_ssid:'',has_wifi_password:false,wifi_connected:false,wifi_ip:'',mqtt_enabled:false,mqtt_host:'',mqtt_port:1883,mqtt_user:'',mqtt_topic:'',has_mqtt_password:false,mqtt_connected:false,weather_enabled:false,weather_lat:31.2304,weather_lon:121.4737,qr_text:'http://192.168.4.1',calendar_title:'NO EVENT',calendar_epoch:0,monitor_enabled:false,monitor_url:'',focus_sessions:0,focus_minutes:0,focus_today:0};
    let state={title:'OLED HUB',theme:'outline',apps:defaults.map(x=>({...x}))};
    let settings={...fallbackSettings};
    let selected=0;
    const $=selector=>document.querySelector(selector);
    const appsEl=$('#apps'),titleEl=$('#title'),themeEl=$('#theme');
    const headers={'Content-Type':'application/x-www-form-urlencoded','X-OLED-Hub':'1'};

    function safeAscii(value,max){return value.replace(/[^\x20-\x7e]/g,'').trim().slice(0,max)}
    function escapeHtml(value){const d=document.createElement('div');d.textContent=value;return d.innerHTML.replace(/"/g,'&quot;')}
    function renderApps(){
      appsEl.innerHTML='';
      state.apps.forEach((app,index)=>{
        const card=document.createElement('article');
        card.className='app-card'+(app.enabled?'':' off');card.dataset.id=app.id;
        card.innerHTML=`<button class="grab" aria-label="Drag ${escapeHtml(app.name)}">::</button><div><div class="app-id">APP // ${app.id}</div><input class="app-name" type="text" maxlength="10" value="${escapeHtml(app.name)}" aria-label="${app.id} display name"></div><div class="controls"><button class="mini up" aria-label="Move up">UP</button><button class="mini down" aria-label="Move down">DN</button><button class="toggle ${app.enabled?'on':''}" aria-label="Enable or disable"></button></div>`;
        card.querySelector('.app-name').addEventListener('input',event=>{app.name=safeAscii(event.target.value,10)||app.id.toUpperCase();drawPreview()});
        card.querySelector('.toggle').addEventListener('click',event=>{app.enabled=!app.enabled;event.currentTarget.classList.toggle('on',app.enabled);card.classList.toggle('off',!app.enabled);drawPreview()});
        card.querySelector('.up').addEventListener('click',()=>move(index,-1));card.querySelector('.down').addEventListener('click',()=>move(index,1));
        enableDrag(card,card.querySelector('.grab'));appsEl.append(card);
      });
      drawPreview();
    }
    function move(index,delta){const target=index+delta;if(target<0||target>=state.apps.length)return;[state.apps[index],state.apps[target]]=[state.apps[target],state.apps[index]];selected=target;renderApps()}
    function syncOrderFromDom(){const ids=[...appsEl.children].map(card=>card.dataset.id);state.apps=ids.map(id=>state.apps.find(app=>app.id===id));selected=Math.min(selected,state.apps.length-1);drawPreview()}
    function enableDrag(card,handle){let active=false;handle.addEventListener('pointerdown',event=>{active=true;card.classList.add('dragging');handle.setPointerCapture(event.pointerId);event.preventDefault()});handle.addEventListener('pointermove',event=>{if(!active)return;const target=document.elementFromPoint(event.clientX,event.clientY)?.closest('.app-card');if(target&&target!==card){const box=target.getBoundingClientRect();appsEl.insertBefore(card,event.clientY<box.top+box.height/2?target:target.nextSibling);syncOrderFromDom()}});const stop=()=>{if(!active)return;active=false;card.classList.remove('dragging');syncOrderFromDom()};handle.addEventListener('pointerup',stop);handle.addEventListener('pointercancel',stop)}
    function drawPreview(){const c=$('#oled'),x=c.getContext('2d');x.imageSmoothingEnabled=false;x.fillStyle='#020302';x.fillRect(0,0,128,64);x.fillStyle='#eaffb4';x.strokeStyle='#eaffb4';x.lineWidth=1;x.font='7px monospace';const title=safeAscii(titleEl.value,12)||'OLED HUB';const active=state.apps.filter(app=>app.enabled);const app=active[Math.min(selected,Math.max(0,active.length-1))];if(themeEl.value==='solid'){x.fillRect(0,0,128,13);x.fillStyle='#020302';x.fillText(title,4,9);x.fillStyle='#eaffb4'}else{x.fillText(title,3,9);x.strokeRect(0,13,127,1)}if(!app){x.font='10px monospace';x.fillText('NO APPS',40,38)}else{x.font='bold 15px monospace';const name=app.name.slice(0,10);x.fillText(name,Math.max(3,(128-x.measureText(name).width)/2),37);x.font='6px monospace';x.fillText('HOLD TO OPEN',43,50)}const dots=active.length,spacing=Math.min(7,Math.floor(118/Math.max(1,dots))),start=(128-(dots*spacing-3))/2;for(let i=0;i<dots;i++){if(i===Math.min(selected,dots-1))x.fillRect(start+i*spacing,58,4,4);else x.strokeRect(start+i*spacing,58,3,3)}x.font='6px monospace';x.fillText('AP',113,9)}
    function showToast(message,bad=false){const el=$('#toast');el.textContent=message;el.classList.toggle('bad',bad);el.classList.add('show');setTimeout(()=>el.classList.remove('show'),2400)}
    function localDateTime(epoch){if(!epoch)return '';const date=new Date(Number(epoch)*1000);const pad=value=>String(value).padStart(2,'0');return `${date.getFullYear()}-${pad(date.getMonth()+1)}-${pad(date.getDate())}T${pad(date.getHours())}:${pad(date.getMinutes())}`}
    function applySettings(data){settings={...fallbackSettings,...data};for(const id of ['wifi_ssid','mqtt_host','mqtt_port','mqtt_user','mqtt_topic','weather_lat','weather_lon','qr_text','calendar_title','monitor_url'])$('#'+id).value=settings[id]??'';for(const id of ['mqtt_enabled','weather_enabled','monitor_enabled'])$('#'+id).checked=Boolean(settings[id]);$('#calendar_epoch').value=String(settings.calendar_epoch||0);$('#calendar_datetime').value=localDateTime(settings.calendar_epoch);$('#wifi_secret').textContent=settings.has_wifi_password?'Password stored — blank keeps it':'No password stored';$('#mqtt_secret').textContent=settings.has_mqtt_password?'Password stored — blank keeps it':'No password stored';$('#wifi_readout').textContent=settings.wifi_connected?'ONLINE':'OFFLINE';$('#wifi_status').textContent=settings.wifi_connected?`STA ${settings.wifi_ip}`:'Home Wi-Fi offline';$('#mqtt_readout').textContent=settings.mqtt_connected?'ONLINE':(settings.mqtt_enabled?'OFFLINE':'DISABLED');$('#focus_today').textContent=settings.focus_today;$('#focus_sessions').textContent=settings.focus_sessions;$('#focus_minutes').textContent=settings.focus_minutes;$('#network_summary').textContent=settings.wifi_connected?`STA / ${settings.wifi_ip}`:'AP / 192.168.4.1'}
    async function load(){try{const [configResponse,settingsResponse]=await Promise.all([fetch('/api/config',{cache:'no-store'}),fetch('/api/settings',{cache:'no-store'})]);if(!configResponse.ok||!settingsResponse.ok)throw new Error();const config=await configResponse.json();state={title:config.title||'OLED HUB',theme:config.theme==='solid'?'solid':'outline',apps:Array.isArray(config.apps)?config.apps:defaults.map(x=>({...x}))};applySettings(await settingsResponse.json());$('#connection').textContent='DEVICE ONLINE'}catch{$('#connection').textContent=location.hostname==='localhost'?'PREVIEW MODE':'DEVICE OFFLINE';state={title:'OLED HUB',theme:'outline',apps:defaults.map(x=>({...x}))};applySettings(fallbackSettings)}titleEl.value=state.title;themeEl.value=state.theme;renderApps();syncTime()}
    async function syncTime(){const body=new URLSearchParams({epoch:String(Math.floor(Date.now()/1000)),offset:String(-new Date().getTimezoneOffset())});try{await fetch('/api/time',{method:'POST',headers,body})}catch{}}
    function configBody(){state.title=safeAscii(titleEl.value,12)||'OLED HUB';state.theme=themeEl.value;titleEl.value=state.title;const body=new URLSearchParams({title:state.title,theme:state.theme,order:state.apps.map(app=>app.id).join(','),enabled:state.apps.filter(app=>app.enabled).map(app=>app.id).join(',')});state.apps.forEach(app=>body.set('label_'+app.id,safeAscii(app.name,10)||app.id.toUpperCase()));return body}
    function settingsBody(){const dateValue=$('#calendar_datetime').value;const epoch=dateValue?Math.floor(new Date(dateValue).getTime()/1000):0;$('#calendar_epoch').value=String(epoch);return new URLSearchParams({wifi_ssid:$('#wifi_ssid').value.trim(),wifi_password:$('#wifi_password').value,clear_wifi_password:$('#clear_wifi_password').checked?'1':'0',mqtt_enabled:$('#mqtt_enabled').checked?'1':'0',mqtt_host:$('#mqtt_host').value.trim(),mqtt_port:$('#mqtt_port').value,mqtt_user:$('#mqtt_user').value.trim(),mqtt_password:$('#mqtt_password').value,clear_mqtt_password:$('#clear_mqtt_password').checked?'1':'0',mqtt_topic:$('#mqtt_topic').value.trim(),weather_enabled:$('#weather_enabled').checked?'1':'0',weather_lat:$('#weather_lat').value,weather_lon:$('#weather_lon').value,qr_text:safeAscii($('#qr_text').value,32),calendar_title:safeAscii($('#calendar_title').value,20)||'NO EVENT',calendar_epoch:String(epoch),monitor_enabled:$('#monitor_enabled').checked?'1':'0',monitor_url:$('#monitor_url').value.trim()})}
    async function save(){const button=$('#save');button.classList.add('busy');button.disabled=true;button.textContent='Applying...';try{const configResponse=await fetch('/api/config',{method:'POST',headers,body:configBody()});if(!configResponse.ok)throw new Error('App configuration rejected');const settingsResponse=await fetch('/api/settings',{method:'POST',headers,body:settingsBody()});if(!settingsResponse.ok){const error=await settingsResponse.json().catch(()=>({error:'Settings rejected'}));throw new Error(error.error)}applySettings(await settingsResponse.json());$('#wifi_password').value='';$('#mqtt_password').value='';$('#clear_wifi_password').checked=false;$('#clear_mqtt_password').checked=false;showToast('Saved to OLED Hub')}catch(error){showToast(location.hostname==='localhost'?'Preview only — no device':error.message||'Save failed',true)}finally{button.classList.remove('busy');button.disabled=false;button.textContent='Save & apply to OLED'}}
    async function resetFocus(){if(!confirm('Reset all focus statistics?'))return;try{const response=await fetch('/api/focus/reset',{method:'POST',headers,body:new URLSearchParams()});if(!response.ok)throw new Error();settings.focus_today=settings.focus_sessions=settings.focus_minutes=0;applySettings(settings);showToast('Focus statistics reset')}catch{showToast('Reset failed',true)}}
    async function sendTestNotification(){try{const response=await fetch('/api/notification',{method:'POST',headers,body:new URLSearchParams({title:'OLED HUB',message:'Notification center is working'})});if(!response.ok)throw new Error();showToast('Test notification sent')}catch{showToast('Notification failed',true)}}
    function sizeLabel(bytes){if(!bytes)return'--';if(bytes>1048576)return(bytes/1048576).toFixed(1)+' MB';return Math.round(bytes/1024)+' KB'}
    function otaText(state){return{idle:'等待选择固件',starting:'准备烧录',writing:'正在写入固件',complete:'烧录完成，正在重启',forbidden:'请连接设备热点后重试'}[state]||state||'未知状态'}
    function applyOtaStatus(data){$('#ota_version').textContent=data.version||'0.4.0';$('#ota_chip').textContent=data.chip||'ESP32-S3';$('#ota_space').textContent=sizeLabel(data.free_sketch);$('#ota_state').textContent=otaText(data.state);if(data.expected&&data.written)$('#ota_bar').style.width=Math.min(100,Math.round(data.written*100/data.expected))+'%'}
    async function refreshOta(){try{const response=await fetch('/api/ota/status',{cache:'no-store'});if(!response.ok)throw new Error();applyOtaStatus(await response.json())}catch{$('#ota_state').textContent=location.hostname==='localhost'?'本地预览模式':'无法读取烧录状态'}}
    function uploadFirmware(){const file=$('#firmware_file').files[0];if(!file){showToast('请先选择 .bin 固件',true);return}if(!file.name.toLowerCase().endsWith('.bin')){showToast('只能上传 .bin 固件',true);return}if(!confirm('确认开始无线烧录？烧录期间不要断电。'))return;const form=new FormData();form.append('firmware',file,file.name);const button=$('#upload_fw');button.disabled=true;button.classList.add('busy');$('#ota_state').textContent='正在上传固件';$('#ota_bar').style.width='0%';const request=new XMLHttpRequest();request.open('POST','/api/ota');request.setRequestHeader('X-OLED-Hub','1');request.upload.onprogress=event=>{if(event.lengthComputable)$('#ota_bar').style.width=Math.min(99,Math.round(event.loaded*100/event.total))+'%'};request.onload=()=>{button.disabled=false;button.classList.remove('busy');let data={};try{data=JSON.parse(request.responseText||'{}')}catch{}applyOtaStatus(data);if(request.status>=200&&request.status<300){$('#ota_bar').style.width='100%';showToast('烧录完成，设备正在重启')}else showToast(otaText(data.state)||'烧录失败',true)};request.onerror=()=>{button.disabled=false;button.classList.remove('busy');$('#ota_state').textContent='上传中断';showToast('上传中断',true)};request.send(form)}
    titleEl.addEventListener('input',drawPreview);themeEl.addEventListener('change',drawPreview);$('#save').addEventListener('click',save);$('#reset_focus').addEventListener('click',resetFocus);$('#test_notification').addEventListener('click',sendTestNotification);$('#refresh_ota').addEventListener('click',refreshOta);$('#upload_fw').addEventListener('click',uploadFirmware);load();refreshOta();
  </script>
</body>
</html>

)OLEDHUBHTML";
