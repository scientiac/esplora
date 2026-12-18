#pragma once

namespace meshcore {

static const char kGatewayDashboardHtml[] = R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>MeshCluster Control</title>
<style>
  :root{--bg:#0f172a;--card:#1e293b;--border:#334155;--text:#e2e8f0;--muted:#94a3b8;--ok:#22c55e;--warn:#f59e0b;--bad:#ef4444;--accent:#38bdf8;}
  *{box-sizing:border-box;font-family:system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
  body{margin:0;background:var(--bg);color:var(--text);padding:16px}
  header{display:flex;flex-wrap:wrap;justify-content:space-between;align-items:center;gap:12px;border-bottom:1px solid var(--border);padding-bottom:12px;margin-bottom:16px}
  h1{font-size:1.25rem;margin:0}
  .meta{display:flex;flex-wrap:wrap;gap:8px;font-size:.82rem;color:var(--muted)}
  .pill{display:inline-block;padding:2px 8px;border-radius:999px;font-size:.75rem;font-weight:600;border:1px solid var(--border)}
  .on{background:#14532d;color:#86efac;border-color:#166534}
  .off{background:#450a0a;color:#fca5a5;border-color:#7f1d1d}
  .stale{background:#451a03;color:#fcd34d;border-color:#78350f}
  .pend{background:#1e3a8a;color:#93c5fd;border-color:#1d4ed8}
  .grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(310px,1fr));gap:14px}
  .card{background:var(--card);border:1px solid var(--border);border-radius:10px;padding:14px;display:flex;flex-direction:column;gap:10px}
  .row{display:flex;justify-content:space-between;align-items:center;gap:8px;flex-wrap:wrap}
  .sec{border-top:1px solid var(--border);padding-top:8px}
  .kv{display:flex;justify-content:space-between;padding:4px 0;font-size:.9rem}
  .ctrl{background:#0f172a;border:1px solid var(--border);border-radius:8px;padding:8px;margin-top:6px}
  .btns{display:flex;gap:6px;flex-wrap:wrap;margin-top:6px;align-items:center}
  button{background:var(--accent);color:#0f172a;border:none;border-radius:6px;padding:5px 10px;font-weight:600;cursor:pointer;font-size:.82rem}
  button.sec-btn{background:#334155;color:var(--text)}
  button.danger{background:#991b1b;color:#fecaca}
  input[type=number]{width:68px;background:#1e293b;color:var(--text);border:1px solid var(--border);border-radius:4px;padding:4px}
  input[type=range]{flex:1;min-width:110px}
  #toast{position:fixed;bottom:14px;right:14px;background:#0284c7;color:#fff;padding:8px 14px;border-radius:8px;font-size:.85rem;display:none}
</style>
</head>
<body>
<header>
  <div>
    <h1>MeshCluster Multi-Cluster Console</h1>
    <div class="meta" id="hdr-meta">Loading...</div>
  </div>
  <div class="meta">
    <span>Access: <b>mesh.local</b> / <b>192.168.4.1</b></span>
  </div>
</header>
<div class="grid" id="nodes"></div>
<div id="toast"></div>
<script>
const toast=(m)=>{const t=document.getElementById('toast');t.textContent=m;t.style.display='block';setTimeout(()=>t.style.display='none',2600);};
async function sendCmd(nodeId,key,mode,value,dur=0){
  const r=await fetch('/api/command',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({node_id:nodeId,key,mode,value:Number(value),duration_ms:Number(dur)})});
  const j=await r.json();
  toast(r.ok?(j.status==='pending'?'Queued pending (offline)':'Sent: '+j.status):('Rejected: '+(j.status||j.error)));
  refresh();
}
async function forgetNode(nodeId){
  const r=await fetch('/api/forget',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({node_id:nodeId})});
  const j=await r.json();
  toast(r.ok?'Node forgotten':('Error: '+j.error));
  refresh();
}
function esc(s){return String(s).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));}
async function refresh(){
  try{
    const r=await fetch('/api/state');
    const d=await r.json();
    const loraPill=d.lora.enabled?(d.lora.connected?'<span class="pill on">LoRa UP</span>':'<span class="pill off">LoRa DOWN</span>'):'<span class="pill">LoRa OFF</span>';
    document.getElementById('hdr-meta').innerHTML=
      `<span>GW: <b>${esc(d.gateway_id)}</b> (${esc(d.cluster_id)})</span>`+
      loraPill+
      `<span>Clk: ${d.clock}</span><span>Pending: ${d.pending_count}</span><span>Heap: ${Math.round(d.free_heap/1024)} KB</span>`;
    const root=document.getElementById('nodes');
    root.innerHTML='';
    (d.nodes||[]).forEach(n=>{
      const card=document.createElement('div');
      card.className='card';
      const reach=n.online?'<span class="pill on">ONLINE</span>':'<span class="pill off">OFFLINE</span>';
      const stale=n.stale?' <span class="pill stale">STALE</span>':'';
      const age=n.is_local?'local':`${esc(n.source)} · ${n.hops}h · ${(n.age_ms/1000).toFixed(1)}s`;
      let html=`<div class="row"><div><b>${esc(n.node_id)}</b> <span class="pill">${esc(n.cluster_id)} · ${esc(n.role)}</span></div><div>${reach}${stale}</div></div>`;
      html+=`<div class="meta"><span>Sync: ${age}</span><span>Clk: ${n.clock}</span></div>`;
      if(n.sensors&&n.sensors.length){
        html+='<div class="sec"><small>Sensors</small>';
        n.sensors.forEach(s=>{html+=`<div class="kv"><span>${esc(s.key)}</span><b>${Number(s.value).toFixed(2)}</b></div>`;});
        html+='</div>';
      }
      if(n.controls&&n.controls.length){
        html+='<div class="sec"><small>Controls</small>';
        n.controls.forEach(c=>{
          const rem=c.remaining_ms>0?` (${(c.remaining_ms/1000).toFixed(1)}s)`:'';
          const repLabel=c.capability==='range'?`${Number(c.reported_value).toFixed(0)}%`:(c.reported_value>=0.5?'ON':'OFF');
          const pendHtml=c.has_pending?`<span class="pill pend">PENDING: ${esc(c.pending_mode)} ${c.pending_value}${c.pending_duration_ms?(' / '+Math.round(c.pending_duration_ms/1000)+'s'):''}</span>`:'';
          html+=`<div class="ctrl"><div class="row"><b>${esc(c.key)}</b><div><span class="pill">Reported: ${repLabel}${rem}</span> ${pendHtml}</div></div><div class="btns">`;
          if(c.capability==='binary'){
            html+=`<button onclick="sendCmd('${esc(n.node_id)}','${esc(c.key)}','binary',1)">ON</button>`;
            html+=`<button class="sec-btn" onclick="sendCmd('${esc(n.node_id)}','${esc(c.key)}','binary',0)">OFF</button>`;
            html+=`<input type="number" min="1" max="3600" value="10" id="t_${esc(n.node_id)}_${esc(c.key)}">s `;
            html+=`<button onclick="sendCmd('${esc(n.node_id)}','${esc(c.key)}','timed',1,document.getElementById('t_${esc(n.node_id)}_${esc(c.key)}').value*1000)">Timed</button>`;
          }else{
            const sid=`r_${esc(n.node_id)}_${esc(c.key)}`;
            html+=`<input type="range" min="0" max="100" value="${Math.round(c.reported_value)}" id="${sid}" oninput="this.nextElementSibling.textContent=this.value+'%'"><span>${Math.round(c.reported_value)}%</span>`;
            html+=`<button onclick="sendCmd('${esc(n.node_id)}','${esc(c.key)}','range',document.getElementById('${sid}').value)">Set</button>`;
          }
          html+='</div></div>';
        });
        html+='</div>';
      }
      if(!n.is_local&&!n.online){
        html+=`<div class="sec"><button class="danger" onclick="forgetNode('${esc(n.node_id)}')">Forget Decommissioned Node</button></div>`;
      }
      card.innerHTML=html;
      root.appendChild(card);
    });
  }catch(e){}
}
refresh();
setInterval(refresh,2000);
</script>
</body>
</html>
)HTML";

}  // namespace meshcore
