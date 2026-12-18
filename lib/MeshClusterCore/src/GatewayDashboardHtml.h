#pragma once

namespace meshcore {

static const char kGatewayDashboardHtml[] = R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>MeshCluster Control</title>
<style>
  :root{--bg:#09090b;--card:#0f0f13;--muted-bg:#18181b;--border:#27272a;--border-s:#3f3f46;--text:#fafafa;--muted:#a1a1aa;--ok:#22c55e;--bad:#ef4444;--warn:#f59e0b;--info:#3b82f6;--radius:12px}
  *{box-sizing:border-box;font-family:ui-sans-serif,system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
  body{margin:0;background:var(--bg);color:var(--text);padding:18px 14px;max-width:1020px;margin-inline:auto;-webkit-font-smoothing:antialiased}
  .ic{width:14px;height:14px;fill:none;stroke:currentColor;stroke-width:1.9;stroke-linecap:round;stroke-linejoin:round;flex-shrink:0}
  header{display:flex;flex-wrap:wrap;justify-content:space-between;align-items:center;gap:12px;border-bottom:1px solid var(--border);padding-bottom:14px;margin-bottom:18px}
  .brand{display:flex;align-items:center;gap:10px}
  .brand-ic{width:34px;height:34px;border-radius:9px;background:var(--muted-bg);border:1px solid var(--border-s);display:grid;place-items:center}
  h1{font-size:1.1rem;font-weight:700;letter-spacing:-0.02em;margin:0}
  .sub{font-size:.79rem;color:var(--muted);margin-top:3px;display:flex;flex-wrap:wrap;gap:6px;align-items:center}
  .badge{display:inline-flex;align-items:center;gap:5px;padding:3px 9px;border-radius:999px;font-size:.72rem;font-weight:600;border:1px solid var(--border);background:var(--muted-bg);color:var(--muted)}
  .badge.on{background:rgba(34,197,94,.14);color:#4ade80;border-color:rgba(34,197,94,.32)}
  .badge.off{background:rgba(239,68,68,.14);color:#f87171;border-color:rgba(239,68,68,.32)}
  .badge.stale{background:rgba(245,158,11,.14);color:#fbbf24;border-color:rgba(245,158,11,.32)}
  .badge.pend{background:rgba(59,130,246,.16);color:#60a5fa;border-color:rgba(59,130,246,.38)}
  .grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(310px,1fr));gap:15px}
  .card{background:var(--card);border:1px solid var(--border);border-radius:var(--radius);padding:16px;display:flex;flex-direction:column;gap:13px}
  .row{display:flex;justify-content:space-between;align-items:center;gap:10px}
  .node-title{font-size:1rem;font-weight:650;letter-spacing:-0.01em}
  .sec{border-top:1px solid var(--border);padding-top:11px;display:flex;flex-direction:column;gap:8px}
  .sec-lbl{display:flex;align-items:center;gap:6px;font-size:.72rem;text-transform:uppercase;letter-spacing:.06em;color:var(--muted);font-weight:650}
  .sensors{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:8px}
  .metric{background:var(--muted-bg);border:1px solid var(--border);border-radius:9px;padding:9px 11px}
  .metric-k{font-size:.74rem;color:var(--muted);white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
  .metric-v{font-size:1.14rem;font-weight:650;font-variant-numeric:tabular-nums;margin-top:2px}
  .metric-u{font-size:.78rem;font-weight:500;color:var(--muted);margin-left:2px}
  .ctrl{background:var(--muted-bg);border:1px solid var(--border);border-radius:10px;padding:12px;display:flex;flex-direction:column;gap:10px}
  .ctrl-name{font-size:.95rem;font-weight:600}
  .ctrl-meta{display:flex;align-items:center;gap:6px;flex-wrap:wrap;margin-top:3px}
  .sw{position:relative;width:52px;height:28px;border-radius:999px;background:#27272a;border:1px solid var(--border-s);cursor:pointer;padding:0;transition:background .15s,border-color .15s;flex-shrink:0}
  .sw[aria-checked="true"]{background:#22c55e;border-color:#22c55e}
  .sw::after{content:"";position:absolute;top:2px;left:2px;width:22px;height:22px;border-radius:50%;background:#fafafa;transition:transform .15s;box-shadow:0 1px 3px rgba(0,0,0,.45)}
  .sw[aria-checked="true"]::after{transform:translateX(24px)}
  .timer-bar{display:flex;align-items:center;gap:6px;flex-wrap:wrap;padding-top:8px;border-top:1px dashed var(--border);font-size:.77rem;color:var(--muted)}
  .timer-bar input,.timer-bar select{background:var(--bg);color:var(--text);border:1px solid var(--border);border-radius:6px;padding:4px 6px;font-size:.8rem;font-variant-numeric:tabular-nums}
  .timer-bar input{width:60px}
  .timer-bar select{width:auto;cursor:pointer}
  .range-wrap{display:flex;align-items:center;gap:10px}
  input[type=range]{-webkit-appearance:none;appearance:none;flex:1;height:7px;border-radius:999px;background:#27272a;outline:none;cursor:pointer}
  input[type=range]::-webkit-slider-thumb{-webkit-appearance:none;appearance:none;width:20px;height:20px;border-radius:50%;background:#fafafa;border:2px solid #09090b;cursor:pointer}
  input[type=range]::-moz-range-thumb{width:20px;height:20px;border-radius:50%;background:#fafafa;border:2px solid #09090b;cursor:pointer}
  .pct{min-width:42px;text-align:right;font-size:.9rem;font-weight:650;font-variant-numeric:tabular-nums}
  .btn{display:inline-flex;align-items:center;justify-content:center;gap:5px;background:var(--text);color:var(--bg);border:none;border-radius:7px;padding:6px 11px;font-size:.77rem;font-weight:600;cursor:pointer}
  .btn:hover{opacity:.9}
  .btn-ghost{background:transparent;color:var(--text);border:1px solid var(--border)}
  .btn-ghost:hover{background:#27272a}
  .btn-danger{background:rgba(239,68,68,.12);color:#f87171;border:1px solid rgba(239,68,68,.3)}
  .empty{border:1px dashed var(--border);border-radius:var(--radius);padding:24px;text-align:center;color:var(--muted);font-size:.86rem}
  #toast{position:fixed;bottom:16px;right:16px;background:#18181b;color:var(--text);border:1px solid var(--border-s);padding:10px 14px;border-radius:9px;font-size:.82rem;box-shadow:0 8px 24px rgba(0,0,0,.5);display:none;z-index:20}
</style>
</head>
<body>
<header>
  <div class="brand">
    <div class="brand-ic"><svg class="ic" style="width:18px;height:18px" viewBox="0 0 24 24"><circle cx="12" cy="5" r="2.5"/><circle cx="5" cy="18" r="2.5"/><circle cx="19" cy="18" r="2.5"/><path d="M10.8 7.2 6.2 15.8M13.2 7.2l4.6 8.6M7.5 18h9"/></svg></div>
    <div>
      <h1>MeshCluster Control</h1>
      <div class="sub" id="hdr-meta">Connecting to ESP32...</div>
    </div>
  </div>
  <div class="sub">
    <span class="badge">mesh.local</span>
    <span class="badge">192.168.4.1</span>
  </div>
</header>
<div class="grid" id="nodes"></div>
<div id="toast"></div>
<script>
const busyKeys=new Set();
const timerVals={};
const IC_TEMP='<svg class="ic" viewBox="0 0 24 24"><path d="M14 4v10.54a4 4 0 1 1-4 0V4a2 2 0 0 1 4 0Z"/></svg>';
const IC_SW='<svg class="ic" viewBox="0 0 24 24"><rect x="2" y="6" width="20" height="12" rx="6"/><circle cx="16" cy="12" r="3"/></svg>';
const IC_CLK='<svg class="ic" viewBox="0 0 24 24"><circle cx="12" cy="12" r="9"/><polyline points="12 7 12 12 15 14"/></svg>';
const IC_TRASH='<svg class="ic" viewBox="0 0 24 24"><path d="M3 6h18"/><path d="M8 6V4h8v2"/><path d="M19 6v14a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2V6"/></svg>';

const toast=(m)=>{const t=document.getElementById('toast');t.textContent=m;t.style.display='block';clearTimeout(t._tid);t._tid=setTimeout(()=>t.style.display='none',2400);};
const esc=(s)=>String(s).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));

async function sendCmd(nodeId,key,mode,value,dur=0){
  const kid=nodeId+':'+key;
  busyKeys.add(kid);
  try{
    const r=await fetch('/api/command',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({node_id:nodeId,key,mode,value:Number(value),duration_ms:Number(dur)})});
    const j=await r.json();
    toast(r.ok?(j.status==='pending'?'Saved — will apply when board reconnects':(key+' updated')):('Rejected: '+(j.status||j.error)));
  }catch(e){toast('Could not reach board');}
  busyKeys.delete(kid);
  refresh();
}
async function forgetNode(nodeId){
  const r=await fetch('/api/forget',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({node_id:nodeId})});
  const j=await r.json();
  toast(r.ok?'Board removed':('Error: '+j.error));
  refresh();
}
function toggleSwitch(el,nodeId,key){
  const next=el.getAttribute('aria-checked')==='true'?0:1;
  el.setAttribute('aria-checked',next?'true':'false');
  sendCmd(nodeId,key,'binary',next);
}
function unitLabel(u){return u==='h'?'hr':(u==='m'?'min':'sec');}
function fmtLeft(ms){
  const s=Math.max(1,Math.ceil(ms/1000));
  if(s>=3600){const h=Math.floor(s/3600),m=Math.floor((s%3600)/60);return m?`${h}h ${m}m left`:`${h}h left`;}
  if(s>=60){const m=Math.floor(s/60),r=s%60;return r?`${m}m ${r}s left`:`${m}m left`;}
  return `${s}s left`;
}
function timerBtnText(isOn,val,unit){
  return (isOn?'Turn Off after ':'Turn On for ')+val+' '+unitLabel(unit);
}
function updateTimerBtn(tid,isOn){
  const inp=document.getElementById(tid);
  const sel=document.getElementById(tid+'_u');
  const btn=document.getElementById(tid+'_b');
  const val=Math.max(1,Math.floor(Number(inp?inp.value:10)||10));
  const unit=sel?sel.value:'s';
  timerVals[tid]={val,unit};
  if(btn)btn.textContent=timerBtnText(isOn,val,unit);
}
function startTimer(nodeId,key,maxMs){
  const tid='t_'+nodeId+'_'+key;
  const inp=document.getElementById(tid);
  const sel=document.getElementById(tid+'_u');
  const val=Math.max(1,Math.floor(Number(inp?inp.value:10)||10));
  const unit=sel?sel.value:'s';
  timerVals[tid]={val,unit};
  const mult=unit==='h'?3600000:(unit==='m'?60000:1000);
  const durMs=val*mult;
  const limit=maxMs>0?maxMs:86400000;
  if(durMs>limit){
    const hrs=Math.floor(limit/3600000),mins=Math.floor(limit/60000);
    toast('Max timer is '+(hrs>=1?hrs+' hr':(mins>=1?mins+' min':Math.floor(limit/1000)+' sec')));
    return;
  }
  sendCmd(nodeId,key,'timed',1,durMs);
}
function onRangeInput(el,lblId,keyId){
  busyKeys.add(keyId);
  const lbl=document.getElementById(lblId);
  if(lbl)lbl.textContent=el.value+'%';
}
function onRangeCommit(el,nodeId,key,keyId){
  busyKeys.delete(keyId);
  sendCmd(nodeId,key,'range',el.value);
}

async function refresh(){
  if(busyKeys.size>0)return;
  const active=document.activeElement;
  if(active&&((active.tagName==='INPUT'&&active.type==='number')||active.tagName==='SELECT'))return;
  try{
    const r=await fetch('/api/state');
    const d=await r.json();
    const loraBadge=d.lora.enabled?(d.lora.connected?'<span class="badge on">LoRa Connected</span>':'<span class="badge off">LoRa Disconnected</span>'):'';
    document.getElementById('hdr-meta').innerHTML=
      `<span>Hub: <b>${esc(d.gateway_id)}</b> · Group: ${esc(d.cluster_id)}</span>`+
      loraBadge+
      (d.pending_count?`<span class="badge pend">${d.pending_count} waiting</span>`:'');

    const root=document.getElementById('nodes');
    const nodes=d.nodes||[];
    if(!nodes.length){root.innerHTML='<div class="empty">No boards found yet.</div>';return;}

    let out='';
    nodes.forEach(n=>{
      const reach=n.online?'<span class="badge on">Online</span>':'<span class="badge off">Offline</span>';
      const stale=n.stale?'<span class="badge stale">Stale</span>':'';
      const sync=n.is_local?'This Hub':`${esc(n.source)}${n.hops>0?' · '+n.hops+' hop':''} · ${(n.age_ms/1000).toFixed(1)}s ago`;
      out+=`<div class="card"><div class="row"><div><div class="node-title">${esc(n.node_id)}</div><div class="sub"><span>${esc(n.cluster_id)}</span><span>·</span><span>${sync}</span></div></div><div class="ctrl-meta">${reach}${stale}</div></div>`;

      if(n.sensors&&n.sensors.length){
        out+=`<div class="sec"><div class="sec-lbl">${IC_TEMP}<span>Sensors</span></div><div class="sensors">`;
        n.sensors.forEach(s=>{
          const val=Number(s.value);
          const txt=Number.isInteger(val)?String(val):val.toFixed(1);
          const unit=s.unit?`<span class="metric-u">${esc(s.unit)}</span>`:'';
          out+=`<div class="metric"><div class="metric-k">${esc(s.key)}</div><div class="metric-v">${txt}${unit}</div></div>`;
        });
        out+='</div></div>';
      }

      if(n.controls&&n.controls.length){
        out+=`<div class="sec"><div class="sec-lbl">${IC_SW}<span>Switches &amp; Controls</span></div>`;
        n.controls.forEach(c=>{
          const kid=`${n.node_id}:${c.key}`;
          const rem=c.remaining_ms>0?`<span class="badge pend">${fmtLeft(c.remaining_ms)}</span>`:'';
          const pend=c.has_pending?`<span class="badge pend">Pending: ${c.capability==='range'?Math.round(c.pending_value)+'%':(c.pending_value>=0.5?'ON':'OFF')}</span>`:'';
          if(c.capability==='binary'){
            const isOn=c.reported_value>=0.5;
            const tid='t_'+n.node_id+'_'+c.key;
            const tv=timerVals[tid]||{val:10,unit:'s'};
            const btnTxt=timerBtnText(isOn,tv.val,tv.unit);
            out+=`<div class="ctrl"><div class="row"><div><div class="ctrl-name">${esc(c.key)}</div><div class="ctrl-meta"><span class="badge ${isOn?'on':''}">${isOn?'ON':'OFF'}</span>${rem}${pend}</div></div>`+
              `<button type="button" role="switch" aria-checked="${isOn?'true':'false'}" class="sw" aria-label="${esc(c.key)}" onclick="toggleSwitch(this,'${esc(n.node_id)}','${esc(c.key)}')"></button></div>`+
              `<div class="timer-bar">${IC_CLK}<input type="number" min="1" max="86400" value="${tv.val}" id="${esc(tid)}" oninput="updateTimerBtn('${esc(tid)}',${isOn})">`+
              `<select id="${esc(tid)}_u" onchange="updateTimerBtn('${esc(tid)}',${isOn})"><option value="s"${tv.unit==='s'?' selected':''}>sec</option><option value="m"${tv.unit==='m'?' selected':''}>min</option><option value="h"${tv.unit==='h'?' selected':''}>hr</option></select>`+
              `<button type="button" class="btn btn-ghost" id="${esc(tid)}_b" onclick="startTimer('${esc(n.node_id)}','${esc(c.key)}',${Number(c.max_duration_ms||0)})">${btnTxt}</button>`+
              (c.remaining_ms>0?`<button type="button" class="btn btn-ghost" onclick="sendCmd('${esc(n.node_id)}','${esc(c.key)}','binary',${isOn?1:0})">Cancel Timer</button>`:'')+
              `</div></div>`;
          }else{
            const val=Math.round(c.reported_value);
            const rid='r_'+n.node_id+'_'+c.key;
            const lid='l_'+n.node_id+'_'+c.key;
            const pctBg=`linear-gradient(90deg,#fafafa ${val}%,#27272a ${val}%)`;
            out+=`<div class="ctrl"><div class="row"><div class="ctrl-name">${esc(c.key)}</div><div class="ctrl-meta">${pend}<span class="pct" id="${esc(lid)}">${val}%</span></div></div>`+
              `<div class="range-wrap"><input type="range" min="0" max="100" value="${val}" id="${esc(rid)}" style="background:${pctBg}" oninput="this.style.background='linear-gradient(90deg,#fafafa '+this.value+'%,#27272a '+this.value+'%)';onRangeInput(this,'${esc(lid)}','${esc(kid)}')" onchange="onRangeCommit(this,'${esc(n.node_id)}','${esc(c.key)}','${esc(kid)}')"></div></div>`;
          }
        });
        out+='</div>';
      }

      if((!n.sensors||!n.sensors.length)&&(!n.controls||!n.controls.length)){
        out+='<div class="empty" style="padding:12px;font-size:.78rem">No switches or sensors on this board yet.</div>';
      }

      if(!n.is_local&&!n.online){
        out+=`<div class="sec"><button type="button" class="btn btn-danger" onclick="forgetNode('${esc(n.node_id)}')">${IC_TRASH}<span>Forget Node</span></button></div>`;
      }
      out+='</div>';
    });
    root.innerHTML=out;
  }catch(e){
    document.getElementById('hdr-meta').innerHTML='<span class="badge off">Reconnecting to hub...</span>';
  }
}
refresh();
setInterval(refresh,2000);
</script>
</body>
</html>
)HTML";

}  // namespace meshcore
