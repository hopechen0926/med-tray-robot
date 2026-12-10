/*
  DebugWeb.h —— A2 除錯網頁（開發用，正式流程不需要）
  ---------------------------------------------------------------
  手機連上 A2 的 Wi-Fi（名稱見 A2State.h 的 WIFI_NAME），打開 http://192.168.4.1
    • 手機模式：拍藥盤照片上傳，當作 A2 的影像來源
    • 按「設為基準」「驗證」= 從網頁送出 BASE / CHECK 指令（和 A3 送的一樣）
    • 滑桿即時調整門檻、最小面積、單顆面積
    • 畫出 ESP32 用的影像、三格範圍（藍框）、每塊 BLOB（黃框 = 計入，紅虛線 = 不計入）
*/
#pragma once
#include "A2State.h"

#if DEBUG_WEB
#include <WiFi.h>
#include <WebServer.h>

WebServer server(80);
static size_t uploadBytes = 0;

const char PAGE[] PROGMEM = R"rawliteral(<!doctype html>
<html lang="zh-Hant"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>A2 托盤視覺確認</title>
<style>
body{font-family:system-ui,-apple-system,"PingFang TC","Microsoft JhengHei",sans-serif;margin:0;padding:12px;background:#f2f4f7;color:#1d2733}
h1{font-size:20px;margin:2px 0}.sub{color:#5b6875;font-size:13px}
.card{background:#fff;border-radius:10px;padding:12px;margin:10px 0;box-shadow:0 1px 3px rgba(0,0,0,.08)}
.row{display:flex;flex-wrap:wrap;gap:6px;margin-bottom:8px}
button,.file{font:inherit;font-size:14px;padding:8px 11px;border-radius:8px;border:1px solid #d5dce3;background:#fff;cursor:pointer}
.file,.pri{background:#1f6feb;border-color:#1f6feb;color:#fff;font-weight:600}.file input{display:none}
canvas{display:block;width:100%;max-width:320px;border-radius:6px;background:#e3e7eb;image-rendering:pixelated}
table{border-collapse:collapse;margin-top:6px}td,th{border:1px solid #d5dce3;padding:4px 10px;text-align:center}
input[type=range]{width:100%;max-width:320px}.mute{color:#5b6875;font-size:13px;margin-top:4px}
</style></head><body>
<h1>A2 托盤視覺確認</h1>
<div class="sub" id="info">連線中…</div>
<div class="card">
 <div class="row" id="phoneRow">
  <label class="file">📷 拍藥盤<input id="cam" type="file" accept="image/*" capture="environment"></label>
  <label class="file">🖼 選照片<input id="pick" type="file" accept="image/*"></label>
 </div>
 <div class="row"><button class="pri" id="bBase">設為基準（BASE）</button><button class="pri" id="bCheck">驗證（CHECK）</button></div>
 <div class="mute" id="status">手機模式：先拍一張藥盤照片，再按「設為基準」。</div>
</div>
<div class="card">
 <canvas id="cRes" width="320" height="240"></canvas>
 <table id="tbl"><tr><th>格子</th><th>基準</th><th>目前</th><th>變化</th></tr></table>
 <div class="mute">藍框：三格範圍｜黃框：計入（數字 = 估算顆數・面積）｜紅虛線：不計入（太小或碰到格子邊）</div>
</div>
<div class="card">
 <div>門檻 <b id="tv"></b>（和底色差多少才算藥丸）</div><input id="t" type="range" min="0" max="128">
 <div>最小面積 <b id="mv"></b> 像素</div><input id="m" type="range" min="0" max="300">
 <div>單顆面積 <b id="pv"></b> 像素（0 = 一塊算一顆）</div><input id="p" type="range" min="0" max="400">
 <canvas id="cBin" width="160" height="120" style="margin-top:8px"></canvas>
 <div class="mute">二值化結果：白 = 程式認為是藥丸的像素</div>
</div>
<script>
const W=160,H=120,N=W*H,$=id=>document.getElementById(id);
let seq=-1,last='BASE',hi=true,timer=0;
const say=s=>$('status').textContent=s;
const orig=document.createElement('canvas');orig.width=W;orig.height=H;

function loadPhoto(e){
 const f=e.target.files[0]; if(!f) return;
 const img=new Image();
 img.onload=()=>{
  const x=orig.getContext('2d'),s=Math.max(W/img.width,H/img.height),w=img.width*s,h=img.height*s;
  x.imageSmoothingEnabled=true;x.imageSmoothingQuality='high';x.drawImage(img,(W-w)/2,(H-h)/2,w,h);
  URL.revokeObjectURL(img.src);upload();
 };
 img.src=URL.createObjectURL(f);e.target.value='';
}
$('cam').onchange=loadPhoto;$('pick').onchange=loadPhoto;

async function upload(){
 const p=orig.getContext('2d').getImageData(0,0,W,H).data,buf=new Uint8Array(N*2);
 for(let i=0;i<N;i++){const v=((p[4*i]>>3)<<11)|((p[4*i+1]>>2)<<5)|(p[4*i+2]>>3);buf[2*i]=v>>8;buf[2*i+1]=v&255;}
 const fd=new FormData();fd.append('img',new Blob([buf]),'frame.rgb565');
 say('上傳中…');
 try{const r=await fetch('/upload',{method:'POST',body:fd});if(!r.ok)throw new Error(await r.text());say('照片已上傳，可以按「設為基準」或「驗證」。');}
 catch(e){say('上傳失敗：'+e.message);}
}

async function cmd(c){
 last=c;say('送出 '+c+'…');
 await fetch('/cmd?c='+c);
 for(let k=0;k<30;k++){await new Promise(r=>setTimeout(r,100));const j=await (await fetch('/result',{cache:'no-store'})).json();if(j.seq!==seq){draw(j);return;}}
 say('等不到結果：確認已上傳照片，或看 Serial Monitor 的錯誤訊息。');
}
$('bBase').onclick=()=>cmd('BASE');$('bCheck').onclick=()=>cmd('CHECK');

async function draw(j){
 seq=j.seq;hi=j.hi;
 const raw=new Uint8Array(await (await fetch('/frame',{cache:'no-store'})).arrayBuffer());
 const bin=new Uint8Array(await (await fetch('/bin',{cache:'no-store'})).arrayBuffer());
 const o=orig.getContext('2d'),d=o.createImageData(W,H);
 for(let i=0;i<N;i++){const v=hi?(raw[2*i]<<8)|raw[2*i+1]:(raw[2*i+1]<<8)|raw[2*i];
  d.data[4*i]=((v>>11)&31)<<3;d.data[4*i+1]=((v>>5)&63)<<2;d.data[4*i+2]=(v&31)<<3;d.data[4*i+3]=255;}
 o.putImageData(d,0,0);
 const bc=$('cBin').getContext('2d'),bd=bc.createImageData(W,H);
 for(let i=0;i<N;i++){bd.data[4*i]=bd.data[4*i+1]=bd.data[4*i+2]=bin[i];bd.data[4*i+3]=255;}
 bc.putImageData(bd,0,0);
 const c=$('cRes').getContext('2d');c.imageSmoothingEnabled=false;c.drawImage(orig,0,0,320,240);
 c.lineWidth=2;c.strokeStyle='#1f6feb';c.setLineDash([]);
 j.rois.forEach((r,k)=>{c.strokeRect(r[0]*2,r[1]*2,(r[2]-r[0]+1)*2,(r[3]-r[1]+1)*2);c.fillStyle='#1f6feb';c.font='bold 13px sans-serif';c.fillText(k+1,r[0]*2+4,r[1]*2+14);});
 c.font='bold 11px sans-serif';
 for(const b of j.blobs){
  if(b.k){c.setLineDash([]);c.lineWidth=2;c.strokeStyle='#ffd400';c.strokeRect(b.x*2,b.y*2,b.w*2,b.h*2);
   c.fillStyle='rgba(0,0,0,.65)';const s=b.n+'・'+b.a,tw=c.measureText(s).width+6;c.fillRect(b.x*2,Math.max(0,b.y*2-14),tw,13);
   c.fillStyle='#ffd400';c.fillText(s,b.x*2+3,Math.max(10,b.y*2-4));}
  else{c.setLineDash([3,3]);c.lineWidth=1;c.strokeStyle='#ff3b30';c.strokeRect(b.x*2-1,b.y*2-1,b.w*2+2,b.h*2+2);}
 }
 let h='<tr><th>格子</th><th>基準</th><th>目前</th><th>變化</th></tr>';
 j.counts.forEach((n,k)=>{const b=j.hasBase?j.base[k]:'—',dd=j.hasBase?n-j.base[k]:'—';h+=`<tr><td>${k+1}</td><td>${b}</td><td>${n}</td><td>${dd}</td></tr>`;});
 $('tbl').innerHTML=h;
 say((j.mode==='BASE'?'已記錄基準':'驗證完成')+(j.err?'｜錯誤：'+j.err:''));
}

function lab(){$('tv').textContent=$('t').value;$('mv').textContent=$('m').value;$('pv').textContent=$('p').value;}
['t','m','p'].forEach(id=>$(id).addEventListener('input',()=>{lab();clearTimeout(timer);timer=setTimeout(async()=>{
 await fetch(`/param?t=${$('t').value}&m=${$('m').value}&p=${$('p').value}`);if(seq>=0)cmd(last);},250);}));

fetch('/result',{cache:'no-store'}).then(r=>r.json()).then(j=>{
 $('info').textContent='影像來源：'+(j.src==='phone'?'手機上傳':'OV7725')+'｜目前步驟 X'+j.step;
 if(j.src!=='phone')$('phoneRow').style.display='none',say('相機模式：直接按「設為基準」或「驗證」。');
 $('t').value=j.params.t;$('m').value=j.params.m;$('p').value=j.params.p;lab();seq=j.seq;
}).catch(()=>{$('info').textContent='連不到 A2';});
</script></body></html>
)rawliteral";

static int currentStep() {
  int xs[8] = {X0, X1, X2, X3, X4, X5, X6, X7};
  for (int k = 0; k < 8; k++)
    if (xs[k]) return k;
  return -1;
}

static void handleResult() {
  String js;
  js.reserve(400 + result.nBlobs * 64);
  js += "{\"seq\":"; js += resultSeq;
  js += ",\"step\":"; js += currentStep();
  js += ",\"src\":\""; js += IMAGE_SOURCE_PHONE ? "phone" : "camera"; js += "\"";
  js += ",\"hi\":"; js += FRAME_HIGH_BYTE_FIRST ? "true" : "false";
  js += ",\"mode\":\""; js += (mode == MODE_BASE) ? "BASE" : "CHECK"; js += "\"";
  js += ",\"hasBase\":"; js += hasBase ? "true" : "false";
  js += ",\"err\":\""; js += lastError; js += "\"";
  js += ",\"params\":{\"t\":"; js += params.threshold;
  js += ",\"m\":"; js += params.minArea;
  js += ",\"p\":"; js += params.pillArea; js += "}";
  js += ",\"base\":["; for (int k = 0; k < ROI_COUNT; k++) { if (k) js += ','; js += baseCounts[k]; } js += "]";
  js += ",\"counts\":["; for (int k = 0; k < ROI_COUNT; k++) { if (k) js += ','; js += result.counts[k]; } js += "]";
  js += ",\"rois\":[";
  for (int k = 0; k < ROI_COUNT; k++) {
    if (k) js += ',';
    js += '['; js += ROIS[k].x0; js += ','; js += ROIS[k].y0; js += ','; js += ROIS[k].x1; js += ','; js += ROIS[k].y1; js += ']';
  }
  js += "],\"blobs\":[";
  for (int i = 0; i < result.nBlobs; i++) {
    const vision::Blob &b = result.blobs[i];
    if (i) js += ',';
    js += "{\"x\":"; js += b.x0; js += ",\"y\":"; js += b.y0;
    js += ",\"w\":"; js += (b.x1 - b.x0 + 1); js += ",\"h\":"; js += (b.y1 - b.y0 + 1);
    js += ",\"a\":"; js += b.area; js += ",\"n\":"; js += b.pills; js += ",\"k\":"; js += b.keep ? 1 : 0; js += '}';
  }
  js += "]}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", js);
}

static void sendBytes(const uint8_t *buf, size_t len) {
  server.sendHeader("Cache-Control", "no-store");
  server.setContentLength(len);
  server.send(200, "application/octet-stream", "");
  server.sendContent((const char *)buf, len);
}

static void handleUploadChunk() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    uploadBytes = 0;
    hasUploadedFrame = false;
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (uploadBytes + up.currentSize <= sizeof(frame)) memcpy(frame + uploadBytes, up.buf, up.currentSize);
    uploadBytes += up.currentSize;
  }
}

static void handleUploadDone() {
  if (uploadBytes != sizeof(frame)) {
    server.send(400, "text/plain; charset=utf-8", "影像大小不對：應為 38400 Bytes");
    return;
  }
  hasUploadedFrame = true;
  Serial.println("# [web] photo uploaded (160x120 RGB565)");
  server.send(200, "text/plain", "OK");
}

static void handleCmd() {
  String c = server.arg("c");
  if (c == "BASE") webCmd = CMD_BASE;
  else if (c == "CHECK") webCmd = CMD_CHECK;
  server.send(200, "text/plain", "OK");
}

static void handleParam() {
  if (server.hasArg("t")) params.threshold = (uint8_t)constrain(server.arg("t").toInt(), 0, 255);
  if (server.hasArg("m")) { long v = server.arg("m").toInt(); params.minArea = v < 0 ? 0 : v; }
  if (server.hasArg("p")) { long v = server.arg("p").toInt(); params.pillArea = v < 0 ? 0 : v; }
  server.send(200, "text/plain", "OK");
}

void webInit() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(WIFI_NAME, WIFI_PASS);
  delay(100);
  server.on("/", HTTP_GET, []() { server.send(200, "text/html; charset=utf-8", PAGE); });
  server.on("/result", HTTP_GET, handleResult);
  server.on("/frame", HTTP_GET, []() { sendBytes(frame, sizeof(frame)); });
  server.on("/bin", HTTP_GET, []() { sendBytes(vision::bin, vision::N); });
  server.on("/upload", HTTP_POST, handleUploadDone, handleUploadChunk);
  server.on("/cmd", HTTP_GET, handleCmd);
  server.on("/param", HTTP_GET, handleParam);
  server.begin();
  Serial.printf("# [web] Wi-Fi: %s  password: %s  open http://%s\n",
                WIFI_NAME, WIFI_PASS, WiFi.softAPIP().toString().c_str());
}

void webLoop() { server.handleClient(); }

#else
void webInit() {}
void webLoop() {}
#endif
