#pragma once
const char CONTROL_PAGE[] = R"CARPAGE(<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>V0.8 小车控制台</title>
<meta name="theme-color" content="#0b1420">
<style>
  :root{color-scheme:dark;--bg:#0b1420;--card:#111e2c;--edge:#283b4c;--ink:#f0f7fb;--mute:#aabbc9;--mint:#73e8ce;--warn:#ffd28a}
  *{box-sizing:border-box}
  body{margin:0;color:var(--ink);background:radial-gradient(ellipse at 82% 0%,#153741 0%,transparent 42%),var(--bg);font:15px/1.5 system-ui,-apple-system,"Microsoft YaHei",sans-serif}
  main{max-width:850px;margin:auto;padding:26px 18px 34px}
  .header{display:flex;align-items:flex-start;justify-content:space-between;gap:12px;margin-bottom:16px}
  .kicker{color:var(--mint);letter-spacing:.18em;font-size:12px;font-weight:700}
  h1,h2,p{margin:0}
  h1{font-size:clamp(24px,6vw,35px);line-height:1.2;margin:.2em 0}
  h2{font-size:18px;line-height:1.2}
  .tag,.label{color:var(--mute);font-size:12px;font-weight:600;letter-spacing:.08em}
  .tag{white-space:nowrap;padding:6px 9px;border:1px solid var(--edge);border-radius:8px;margin-top:3px}
  .card{border:1px solid var(--edge);border-radius:16px;background:var(--card);padding:16px;box-shadow:0 12px 28px #0002}
  .state{position:sticky;top:8px;z-index:2;display:grid;grid-template-columns:9px 1fr auto;gap:12px;align-items:center;margin-bottom:14px;padding-block:12px}
  .led{width:9px;height:9px;border-radius:50%;background:#7d8f9e;box-shadow:0 0 0 4px #7d8f9e20}
  .state[data-kind=ready] .led,.state[data-kind=active] .led{background:var(--mint);box-shadow:0 0 0 4px #73e8ce20}
  .state[data-kind=warn] .led{background:var(--warn);box-shadow:0 0 0 4px #ffd28a20}
  #status{min-height:1.5em;font-weight:650;overflow-wrap:anywhere}
  .layout{display:grid;grid-template-columns:1fr .95fr;gap:14px;align-items:start}
  .side{display:grid;gap:14px}
  .head{margin-bottom:12px}
  .muted,small{color:var(--mute);font-size:13px;font-weight:400}
  button{font-family:inherit;line-height:1.25;font-size:15px;font-weight:650;min-height:48px;color:var(--ink);border:1px solid #365064;border-radius:11px;background:#1a2e3e;padding:9px 10px;touch-action:none;user-select:none;-webkit-touch-callout:none;cursor:pointer}
  button:focus-visible,input:focus-visible{outline:2px solid var(--mint);outline-offset:3px}
  button:disabled{opacity:.43;cursor:default}
  button:not(:disabled):active,button[data-held="1"]{background:var(--mint);color:#082628;border-color:var(--mint)}
  .pad{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:7px;max-width:350px;margin:auto}
  .drive{display:grid;place-content:center;gap:1px;min-height:54px}
  .drive span{font-size:15px;line-height:1;color:#9bebd9}
  .drive[data-held="1"] span{color:#082628}
  #stop,#stopQuick{background:#562630;border-color:#a04754;color:#ffe9ed;align-self:stretch}
  #stop:active,#stopQuick:active{background:#dc6877;color:#201016}
  #auto{width:100%;margin-top:12px;background:var(--mint);border-color:var(--mint);color:#092726}
  #auto:not(:disabled):active{background:#b3f5e6}
  select{font:inherit;width:100%;margin-top:5px;min-height:44px;padding:8px 10px;color:var(--ink);background:#1a2e3e;border:1px solid #365064;border-radius:10px}
  .speed-label{display:flex;justify-content:space-between;margin-top:8px;align-items:center}
  .pan-actions{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:7px;margin:9px 0}
  .fire-actions,.marker-options{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:8px}
  .fire-actions{grid-template-columns:repeat(3,minmax(0,1fr))}
  .fire-actions button{background:#204b48;border-color:#427f73}
  #markerSettings{margin:12px 0 0;padding:10px;border:1px solid var(--edge);border-radius:11px}
  .marker-options section{padding:7px;background:#172634;border-radius:8px}
  .marker-options strong{display:block;color:var(--mint);margin-bottom:5px}
  .marker-options label{display:block;font-size:12px;color:var(--mute);margin:3px 0 8px}
  .marker-options input{width:100%;font:inherit;font-size:16px;margin-top:4px;padding:8px 6px;border:1px solid #365064;border-radius:8px;color:var(--ink);background:#1a2e3e}
  .marker-options select{font-size:15px;min-height:39px}
  #markerSettings small{display:block;margin-top:7px}
  .front-shot{display:flex;align-items:center;gap:8px;min-height:44px;margin-top:6px;cursor:pointer}
  .front-shot input{width:20px;height:20px;accent-color:var(--mint)}
  #panFeedback{min-height:1.5em;margin-top:5px}
  .steer-actions{display:grid;grid-template-columns:1fr .65fr;gap:8px;margin:12px 0}
  output{font-variant-numeric:tabular-nums;color:var(--mint);font-weight:650}
  input[type=range]{width:100%;margin:12px 0 5px;accent-color:var(--mint);touch-action:none}
  .rail{display:flex;justify-content:space-between;margin-bottom:6px;color:var(--mute);font-size:12px}
  @media(max-width:620px){main{padding:18px 12px 26px}.layout{grid-template-columns:1fr;gap:10px}.side{gap:10px}.card{padding:13px 15px}.state{margin-bottom:10px}.header{margin-bottom:13px}.head{margin-bottom:7px}.pad{gap:6px}.drive{min-height:45px;padding:4px}#auto{min-height:42px;margin-top:8px}}
</style>
</head>
<body>
<main>
<header class="header">
  <div><p class="kicker">V0.8 · 车载面板</p><h1>小车控制台</h1></div>
  <span class="tag">手机热点</span>
</header>
<section class="card state" id="state" data-kind="wait">
  <span class="led" aria-hidden="true"></span>
  <div><span class="label">车辆状态</span><p id="status" role="status">正在连接…</p></div>
  <button id="stopQuick" disabled>立即停车</button>
</section>
<div class="layout">
  <div class="side">
    <section class="card">
      <div class="head"><h2>自动循迹</h2><p class="muted">弯道减速不低于 61%。运行时保持网页在前台。</p></div>
      <label class="muted" for="mode">循迹模式</label>
      <select id="mode" disabled><option value="5">模式 1 · 普通循迹</option><option value="7">模式 2 · 标志识别 + 红外</option></select>
      <label class="speed-label" for="speed"><span id="speedModeLabel">普通循迹直线油门</span> <output id="speedRead">72%</output></label>
      <input id="speed" type="range" min="61" max="95" step="1" value="72" disabled aria-label="循迹直线油门">
      <fieldset id="tuneSettings" style="margin:12px 0 0;padding:10px;border:1px solid var(--edge);border-radius:11px">
        <legend>循迹微调 · 按模式独立设置</legend>
        <label class="speed-label" for="gapGain">空白补舵强度 <output id="gapRead">100%</output></label>
        <input id="gapGain" type="range" min="0" max="200" step="5" value="100" disabled>
        <label class="speed-label" for="bendGain">弯道舵量 <output id="bendRead">75%</output></label>
        <input id="bendGain" type="range" min="40" max="100" step="5" value="75" disabled>
        <small>空白补舵设 0% 就直接回正。弯道防抖默认开启；弯道舵量只调拐多大。</small>
        <p class="muted" id="liveSteer">当前前轮指令：等循迹启动</p>
        <p class="muted" id="lastGap">上次空白：尚未记录</p>
      </fieldset>
      <fieldset id="pdSettings" style="margin:12px 0 0;padding:10px;border:1px solid var(--edge);border-radius:11px">
        <legend id="pdTitle">普通循迹 · PD 调节</legend>
        <label class="speed-label" for="pGain">P · 纠偏力度 <output id="pRead">25</output></label>
        <input id="pGain" type="range" min="0" max="60" step="1" value="25" disabled>
        <label class="speed-label" for="dGain">D · 抑制来回摆 <output id="dRead">8</output></label>
        <input id="dGain" type="range" min="0" max="30" step="1" value="8" disabled>
        <small>先用 68% 油门、P 25、D 0。P 每次改 3，D 每次改 2。单次只改一项。急弯保护独立，不随 PD 改变。</small>
      </fieldset>
      <fieldset id="irCornerSettings" hidden style="margin:12px 0 0;padding:10px;border:1px solid var(--edge);border-radius:11px">
        <legend>红外循迹 · 急弯油门</legend>
        <label class="speed-label" for="irCorner">急弯油门设定 <output id="irCornerRead">61%</output></label>
        <input id="irCorner" type="range" min="61" max="95" step="1" value="61" disabled>
        <small id="irCornerHint">实际目标不超过红外直线油门；不改标志动作速度。</small>
      </fieldset>
      <fieldset id="markerSettings" hidden>
        <legend>模式 2 · 标志动作</legend>
        <div class="marker-options">
          <section><strong>十字 → 右靶</strong>
            <label>红外码<select id="crossCode"><option value="1">01</option><option value="2">02</option><option value="3">03</option></select></label>
            <label>发射前移动方向<select id="crossDir"><option value="1">前进</option><option value="-1">后退</option></select></label>
            <label>移动时间（秒）<input id="crossSec" type="number" min="0" max="5" step="0.1" value="0" inputmode="decimal"></label>
          </section>
          <section><strong>电容 → 左靶</strong>
            <label>红外码<select id="capCode"><option value="1">01</option><option value="2" selected>02</option><option value="3">03</option></select></label>
            <label>发射前移动方向<select id="capDir"><option value="1">前进</option><option value="-1">后退</option></select></label>
            <label>移动时间（秒）<input id="capSec" type="number" min="0" max="5" step="0.1" value="0" inputmode="decimal"></label>
          </section>
        </div>
        <label class="front-shot"><input id="frontShot" type="checkbox">额外朝正前方先发一次</label>
        <small>默认只朝侧靶发射；勾选后先朝正前方发一次，再发侧靶。</small>
        <small>0 秒＝识别后原地发射。选前进或后退后，先直行指定时间，再停车 2 秒发射。后退前请确认车后净空。</small>
      </fieldset>
      <button id="auto" disabled>开始循迹</button>
    </section>
    <section class="card">
      <div class="head"><h2>手动驾驶</h2><p class="muted">按住方向键行驶，松开就停。</p></div>
      <div class="pad">
        <span></span><button class="drive" data-m="1" disabled><span aria-hidden="true">↑</span>前进</button><span></span>
        <button class="drive" data-m="2" disabled><span aria-hidden="true">←</span>左转</button><button id="stop" disabled>停车</button><button class="drive" data-m="3" disabled><span aria-hidden="true">→</span>右转</button>
        <span></span><button class="drive" data-m="4" disabled><span aria-hidden="true">↓</span>后退</button><span></span>
      </div>
    </section>
  </div>
  <div class="side">
  <section class="card">
    <h2>红外云台</h2><p class="muted">独立于前轮。手动转动和发射只在停车时开放。</p>
    <div class="pan-actions"><button data-pan="0" disabled>左 90°</button><button data-pan="90" disabled>回中</button><button data-pan="180" disabled>右 90°</button></div>
    <label for="panSlider">云台指令 <output id="panRead">中位</output></label>
    <input id="panSlider" type="range" min="0" max="180" step="5" value="90" disabled aria-label="云台转向指令">
    <div class="fire-actions"><button data-fire="1" disabled>发红外 01</button><button data-fire="2" disabled>发红外 02</button><button data-fire="3" disabled>发红外 03</button></div>
    <small id="panFeedback" role="status">手动发射不会改自动模式的红外码。</small>
  </section>
  <section class="card">
    <h2>前轮舵机测试</h2><p class="muted">仅停车时可用，调舵时锁定后轮驱动。</p>
    <div class="steer-actions"><button id="test" disabled>开始调舵</button><button id="center" disabled>回正</button></div>
    <label for="steerSlider"><output id="pulse">中位 · 1500 µs</output></label>
    <input id="steerSlider" type="range" min="-250" max="500" step="10" value="0" disabled aria-label="前轮转向指令">
    <div class="rail" aria-hidden="true"><span>左限 1250 µs</span><span>右限 2000 µs</span></div>
    <small>滑条显示舵机指令，不代表实测车轮角度。</small>
  </section>
  </div>
</div>
</main>
<script>
  const statusBox = document.querySelector('#status');
  function setStatus(message, kind = 'wait') {
    if (statusBox.textContent !== message) statusBox.textContent = message;
    document.querySelector('#state').dataset.kind = kind;
  }
  const headers = {'X-Car-Panel':'1'};
  const directions = document.querySelectorAll('[data-m]');
  const autoButton = document.querySelector('#auto');
  const stopButton = document.querySelector('#stop');
  const stopQuick = document.querySelector('#stopQuick');
  const testButton = document.querySelector('#test');
  const centerButton = document.querySelector('#center');
  const slider = document.querySelector('#steerSlider');
  const pulse = document.querySelector('#pulse');
  const AUTO = 5, STEER_TEST = 6, MARKER_AUTO = 7;
  const mode = document.querySelector('#mode');
  const speed = document.querySelector('#speed');
  const speedRead = document.querySelector('#speedRead');
  const panSlider = document.querySelector('#panSlider');
  const panRead = document.querySelector('#panRead');
  const panFeedback = document.querySelector('#panFeedback');
  const fireButtons = document.querySelectorAll('[data-fire]');
  const markerSettings = document.querySelector('#markerSettings');
  const crossCode = document.querySelector('#crossCode');
  const capCode = document.querySelector('#capCode');
  const crossSec = document.querySelector('#crossSec');
  const capSec = document.querySelector('#capSec');
  const frontShot = document.querySelector('#frontShot');
  const crossDir = document.querySelector('#crossDir');
  const capDir = document.querySelector('#capDir');
  const gapGain = document.querySelector('#gapGain');
  const bendGain = document.querySelector('#bendGain');
  const pdSettings = document.querySelector('#pdSettings');
  const pGain = document.querySelector('#pGain');
  const dGain = document.querySelector('#dGain');
  const pRead = document.querySelector('#pRead');
  const dRead = document.querySelector('#dRead');
  const pdTitle = document.querySelector('#pdTitle');
  const irCornerSettings = document.querySelector('#irCornerSettings');
  const irCorner = document.querySelector('#irCorner');
  const irCornerRead = document.querySelector('#irCornerRead');
  const irCornerHint = document.querySelector('#irCornerHint');
  const gapRead = document.querySelector('#gapRead');
  const bendRead = document.querySelector('#bendRead');
  const liveSteer = document.querySelector('#liveSteer');
  const lastGap = document.querySelector('#lastGap');
  const infraredTuneKey = 'v08-steering-tune'; // 保留原红外循迹的微调参数
  const normalTuneKey = 'v08-normal-steering-tune';
  const tuneKey = () => Number(mode.value) === MARKER_AUTO ? infraredTuneKey : normalTuneKey;
  const speedByMode = {[AUTO]: '72', [MARKER_AUTO]: '70'};
  function showTune() {
    gapRead.textContent = gapGain.value + '%';
    bendRead.textContent = bendGain.value + '%';
    pRead.textContent = pGain.value;
    dRead.textContent = dGain.value;
    irCornerRead.textContent = irCorner.value + '%';
    irCornerHint.textContent = '当前急弯目标 ' + Math.min(Number(speed.value), Number(irCorner.value))
      + '%，不超过红外直线油门；不改标志动作速度。';
  }
  function loadModeTune() {
    const infrared = Number(mode.value) === MARKER_AUTO;
    speed.value = speedByMode[Number(mode.value)];
    speedRead.textContent = speed.value + '%';
    document.querySelector('#speedModeLabel').textContent = infrared ? '红外循迹直线油门' : '普通循迹直线油门';
    gapGain.value = '100';
    bendGain.value = '75';
    pdTitle.textContent = infrared ? '红外循迹 · PD 调节' : '普通循迹 · PD 调节';
    irCornerSettings.hidden = !infrared;
    irCorner.value = '61';
    pGain.value = '25';
    dGain.value = '8';
    try {
      const tune = JSON.parse(localStorage.getItem(tuneKey()) || 'null');
      if (tune && Number.isFinite(tune.g)) gapGain.value = tune.g;
      if (tune && Number.isFinite(tune.b)) bendGain.value = tune.b;
      if (tune && Number.isFinite(tune.p)) pGain.value = tune.p;
      if (tune && Number.isFinite(tune.d)) dGain.value = tune.d;
      if (infrared && tune && Number.isFinite(tune.k)) irCorner.value = tune.k;
    } catch (_) {}
    showTune();
  }
  loadModeTune();
  for (const input of [gapGain,bendGain,pGain,dGain,irCorner]) input.addEventListener('input', () => {
    showTune();
    const tune = {g:Number(gapGain.value),b:Number(bendGain.value)};
    tune.p = Number(pGain.value); tune.d = Number(dGain.value);
    if (Number(mode.value) === MARKER_AUTO) tune.k = Number(irCorner.value);
    try { localStorage.setItem(tuneKey(), JSON.stringify(tune)); } catch (_) {}
  });

  function showReadout(fields) {
    if (!fields || !/^[0-9]+,[01],-?[0-9]+,-?[0-9]+$/.test(fields)) return;
    const [pulse, recorded, mask, offset] = fields.split(',').map(Number);
    liveSteer.textContent = '当前前轮指令：' + pulse + ' µs';
    if (!recorded) return;
    const lights = mask < 0 ? [] : Array.from({length:8},(_,i) => i+1).filter(n => mask & (1 << (n-1)));
    const from = mask === 255 ? '全黑' : lights.length ? lights.join('、')+' 号' : '未读到线';
    const result = offset === 0 ? '直接回正' : (offset < 0 ? '左补 ' : '右补 ') + Math.abs(offset)+' µs';
    lastGap.textContent = '上次空白：' + from + ' → ' + result;
  }
  const settingKey = 'v08-marker-actions';
  const boundedMs = input => Math.round(Math.min(5, Math.max(0, Number(input.value) || 0)) * 10) * 100;
  const markerConfig = () => ({
    x: Number(crossCode.value), c: Number(capCode.value), xf: boundedMs(crossSec)*Number(crossDir.value), cf: boundedMs(capSec)*Number(capDir.value), f: frontShot.checked ? 1 : 0
  });
  function saveSettings() {
    const cfg = markerConfig();
    crossSec.value = Math.abs(cfg.xf) / 1000;
    capSec.value = Math.abs(cfg.cf) / 1000;
    cfg.xd = Number(crossDir.value);
    cfg.cd = Number(capDir.value);
    try { localStorage.setItem(settingKey, JSON.stringify(cfg)); } catch (_) {}
  }
  try {
    const cfg = JSON.parse(localStorage.getItem(settingKey) || 'null');
    if (cfg) {
      crossCode.value = [1, 2, 3].includes(cfg.x) ? String(cfg.x) : '1';
      capCode.value = [1, 2, 3].includes(cfg.c) ? String(cfg.c) : '2';
      crossSec.value = Number.isFinite(cfg.xf) ? Math.abs(cfg.xf) / 1000 : 0;
      crossDir.value = cfg.xd === -1 || cfg.xf < 0 ? '-1' : '1';
      capSec.value = Number.isFinite(cfg.cf) ? Math.abs(cfg.cf) / 1000 : 0;
      capDir.value = cfg.cd === -1 || cfg.cf < 0 ? '-1' : '1';
      frontShot.checked = cfg.f === 1;
      saveSettings();
    }
  } catch (_) {}
  const panButtons = document.querySelectorAll('[data-pan]');
  let accessoryPending = false;
  const isAuto = value => value === AUTO || value === MARKER_AUTO;
  let id = 0, seq = 0, run = null;

  function showPulse() {
    const n = Number(slider.value);
    pulse.textContent = (n < 0 ? '左转' : n > 0 ? '右转' : '中位') +
      ' · ' + (1500 + n) + ' µs';
  }
  function showControls() {
    const testing = run && run.m === STEER_TEST;
    for (const button of directions) button.disabled = !id || !!testing || accessoryPending;
    autoButton.disabled = !id || !!run || accessoryPending;
    mode.disabled = !id || !!run || accessoryPending;
    markerSettings.hidden = Number(mode.value) !== MARKER_AUTO;
    markerSettings.disabled = !id || !!run || accessoryPending;
    speed.disabled = !id || !!testing;
    gapGain.disabled = bendGain.disabled = !id || !!testing || (!!run && !isAuto(run.m));
    pdSettings.disabled = pGain.disabled = dGain.disabled = gapGain.disabled;
    irCorner.disabled = irCornerSettings.disabled = gapGain.disabled || irCornerSettings.hidden;
    const lockPan = !id || !!run || accessoryPending;
    for (const button of panButtons) button.disabled = lockPan;
    panSlider.disabled = lockPan;
    for (const button of fireButtons) button.disabled = lockPan;
    stopQuick.disabled = stopButton.disabled = !id;
    testButton.disabled = !id || !!run || accessoryPending;
    slider.disabled = centerButton.disabled = !(testing && run.started);
  }
  let heartbeatPending = false;
  const request = (url, keepalive = false, signal) =>
    fetch(url, {method:'POST', headers, keepalive, signal});
  async function send(a, m, keepalive = false, timeout = 0, accessory = 0) {
    const controller = timeout ? new AbortController() : null;
    const timer = controller && setTimeout(() => controller.abort(), timeout);
    try {
      const cfg = markerConfig();
      const query = '/move?id='+id+'&seq='+(++seq)+'&a='+a+'&m='+m+'&u='+(m === STEER_TEST ? slider.value : accessory)
        +'&v='+speed.value+'&x='+cfg.x+'&c='+cfg.c+'&xf='+cfg.xf+'&cf='+cfg.cf+'&f='+cfg.f+'&g='+gapGain.value+'&b='+bendGain.value
        +(isAuto(m) && (a === 1 || a === 2) ? '&p='+pGain.value+'&d='+dGain.value
          +(m === MARKER_AUTO ? '&k='+irCorner.value : '') : '');
      const activeRun = run;
      const response = await request(query, keepalive, controller?.signal);
      const [body, readout] = (await response.text()).split('\n', 2);
      if (a === 2 && isAuto(m) && run === activeRun) showReadout(readout);
      if (!response.ok) {
        const error = new Error(body);
        error.terminal = response.status < 500;
        throw error;
      }
      return body;
    } finally { if (timer) clearTimeout(timer); }
  }
  function forget() {
    if (run && run.button) delete run.button.dataset.held;
    run = null;
    slider.value = 0;
    liveSteer.textContent = "当前前轮指令：循迹未运行";
    showPulse();
    showControls();
  }
  function stop(reason = '已手动停车') {
    forget();
    if (!id) return;
    setStatus('正在停车…');
    const stopSeq = seq + 1;
    send(0, 0, true).then(() => {
      if (seq === stopSeq && !run) setStatus(reason, 'ready');
    }).catch(() => {
      if (seq === stopSeq && !run) setStatus('连接中断，车端会保护停车；重连后请刷新网页', 'warn');
    });
  }
  async function start(m, pointer = null, button = null) {
    if (!id || accessoryPending || document.hidden || (run && (run.m === STEER_TEST || m === STEER_TEST))) return;
    if (m === MARKER_AUTO) { panSlider.value = 90; showPan(); }
    forget();
    const current = run = {m, pointer, button, started:false};
    if (isAuto(m)) lastGap.textContent = '上次空白：尚未记录';
    if (button) button.dataset.held = '1';
    showControls();
    setStatus(m === STEER_TEST ? '正在进入调舵…' : isAuto(m) ? '开始循迹…' : '手动驾驶…');
    try {
      await send(1, m);
      if (run === current) {
        current.started = true;
        showControls();
        current.lastAck = performance.now();
        setStatus(m === STEER_TEST ? '调舵中，后轮驱动已锁定' : m === MARKER_AUTO ? '模式 2 · 正在循迹' : m === AUTO ? '正在循迹' : '手动驾驶', 'active');
      }
    } catch (error) {
      if (run === current) { forget(); setStatus(error.terminal ? error.message : '指令未确认，车端会保护停车', 'warn'); }
    }
  }
  setInterval(async () => {
    const current = run;
    if (!current || !current.started || heartbeatPending) return;
    heartbeatPending = true;
    try {
      const state = await send(2, current.m, false, isAuto(current.m) ? 220 : 0);
      if (run === current && isAuto(current.m)) {
        current.lastAck = performance.now();
        setStatus(state === 'OK' ? '正在循迹' : state, 'active');
      }
    } catch (error) {
      if (run === current) {
        const sinceAck = performance.now() - current.lastAck;
        if (isAuto(current.m) && !error.terminal && sinceAck < 1400) {
          if (current.m !== AUTO) setStatus('信号短暂波动，正在重试…', 'warn');
          else if (sinceAck >= 550) setStatus('网页通讯延迟，正在重试…', 'warn');
        } else if (isAuto(current.m) && !error.terminal) {
          stop('连接不稳，已保护停车');
        } else {
          forget();
          setStatus(error.terminal ? error.message : '连接中断，车端会保护停车', 'warn');
        }
      }
    } finally { heartbeatPending = false; }
  }, 100);

  directions.forEach(button => {
    button.addEventListener('contextmenu', event => event.preventDefault());
    button.addEventListener('pointerdown', event => {
      if (event.button !== 0 || (run && run.pointer !== null)) return;
      event.preventDefault();
      button.setPointerCapture(event.pointerId);
      start(Number(button.dataset.m), event.pointerId, button);
    });
    function release(event) {
      if (run && run.button === button && run.pointer === event.pointerId) stop('方向键已释放，停车');
    }
    for (const event of ['pointerup', 'pointercancel', 'lostpointercapture']) {
      button.addEventListener(event, release);
    }
    button.addEventListener('pointermove', event => {
      const r = button.getBoundingClientRect();
      if (event.clientX < r.left || event.clientX > r.right ||
          event.clientY < r.top || event.clientY > r.bottom) release(event);
    });
  });
  function showPan() {
    const n = Number(panSlider.value) - 90;
    panRead.textContent = n === 0 ? '中位' : (n < 0 ? '左 ' : '右 ') + Math.abs(n) + '°';
  }
  async function panCommand(action, degrees = 0) {
    if (!id || run || accessoryPending) return;
    accessoryPending = true;
    showControls();
    try {
      await send(action, 0, false, 450, degrees);
      panFeedback.textContent = action === 3 ? '云台转动指令已接收' : '已请求发红外 0' + degrees;
    } catch (error) {
      panFeedback.textContent = error.terminal ? error.message : '指令未确认，请检查连接';
    } finally { accessoryPending = false; showControls(); }
  }
  for (const button of panButtons) button.addEventListener('click', () => {
    panSlider.value = button.dataset.pan;
    showPan();
    panCommand(3, Number(panSlider.value));
  });
  panSlider.addEventListener('input', showPan);
  panSlider.addEventListener('change', () => panCommand(3, Number(panSlider.value)));
  for (const button of fireButtons) button.addEventListener('click', () => panCommand(4, Number(button.dataset.fire)));
  mode.addEventListener('change', () => { loadModeTune(); showControls(); });
  markerSettings.addEventListener('change', saveSettings);
  speed.addEventListener('input', () => {
    speedByMode[Number(mode.value)] = speed.value;
    speedRead.textContent = speed.value + '%';
    showTune();
  });
  autoButton.addEventListener('click', () => start(Number(mode.value)));
  stopButton.addEventListener('click', () => stop());
  stopQuick.addEventListener('click', () => stop());
  testButton.addEventListener('click', () => start(STEER_TEST));
  slider.addEventListener('input', showPulse);
  centerButton.addEventListener('click', () => { slider.value = 0; showPulse(); });
  window.addEventListener('blur', () => { if (run && !isAuto(run.m)) stop('网页失焦，已停车'); });
  window.addEventListener('pagehide', () => { if (run) stop('已离开控制页，停车'); });
  document.addEventListener('visibilitychange', () => { if (document.hidden && run) stop('网页切到后台，已停车'); });
  request('/session').then(async response => {
    if (!response.ok) throw Error();
    id = Number(await response.text());
    if (!id) throw Error();
    showControls();
    setStatus('就绪', 'ready');
  }).catch(() => setStatus('未连接，请刷新网页', 'warn'));
</script>
</body>
</html>)CARPAGE";
