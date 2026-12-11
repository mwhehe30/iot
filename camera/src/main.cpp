#include <Arduino.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <esp_camera.h>
#include <esp_http_server.h>
#include <esp_sleep.h>
#include <Preferences.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "secrets.h"

// ======================= KONFIGURASI =======================
// WIFI_SSID / WIFI_PASSWORD diambil dari ../include/secrets.h, file yang sama
// dengan firmware alarm, jadi kredensial cukup diubah di satu tempat.

#define HOSTNAME "esp32cam"          // buka http://esp32cam.local
#define AP_SSID  "ESP32-CAM-Setup"   // fallback kalau WiFi gagal
#define AP_PASS  "mieayam09"

#define FLASH_GPIO 4                 // LED flash bawaan AI Thinker

// Tuning kamera (hasil uji referensi esp32-camera + AI Thinker)
#define CAM_XCLK_HZ     16000000     // 16 MHz: lebih stabil, hindari FB-OVF
#define CAM_FB_COUNT    3            // 3 buffer + PSRAM = jarang frame-drop
#define CAM_QUALITY     14           // 14 = ringan untuk stream WiFi lancar tapi tetap tajam
// ==========================================================

enum CamPreset : uint8_t { PRESET_NORMAL = 0, PRESET_NIGHT = 1, PRESET_SMOOTH = 2 };

// Pin kamera AI Thinker ESP32-CAM
#define PWDN_GPIO_NUM  32
#define RESET_GPIO_NUM -1
#define XCLK_GPIO_NUM   0
#define SIOD_GPIO_NUM  26
#define SIOC_GPIO_NUM  27
#define Y9_GPIO_NUM    35
#define Y8_GPIO_NUM    34
#define Y7_GPIO_NUM    39
#define Y6_GPIO_NUM    36
#define Y5_GPIO_NUM    21
#define Y4_GPIO_NUM    19
#define Y3_GPIO_NUM    18
#define Y2_GPIO_NUM     5
#define VSYNC_GPIO_NUM 25
#define HREF_GPIO_NUM  23
#define PCLK_GPIO_NUM  22

#define PART_BOUNDARY "frameboundary"
static const char *STREAM_CONTENT_TYPE = "multipart/x-mixed-replace;boundary=" PART_BOUNDARY;
static const char *STREAM_BOUNDARY = "\r\n--" PART_BOUNDARY "\r\n";
static const char *STREAM_PART = "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n";

static httpd_handle_t server = NULL;
static httpd_handle_t stream_server = NULL;
static httpd_handle_t stream_server2 = NULL;
static bool ap_mode = false;
static unsigned long lastWifiCheck = 0;
static unsigned long lastApRetry = 0;

// Statistik stream (dipakai UI)
static volatile uint16_t streamFps = 0;
static volatile uint16_t streamKbps = 0;
static volatile uint32_t fpsFrames = 0;
static volatile uint32_t fpsBytes = 0;
static volatile unsigned long fpsWindowStart = 0;
static volatile unsigned long fpsLastUpdate = 0;
static uint8_t currentPreset = PRESET_NORMAL;
static uint8_t bootPreset = PRESET_NORMAL;
static String cameraId = "CAM";

static Preferences prefs;

static void apply_preset(uint8_t mode);

static const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="id">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>ESP32-CAM</title>
<style>
  :root{
    --bg:#0d1110; --panel:#141a18; --line:#24302c; --text:#e8efec;
    --muted:#8ba197; --accent:#a3e635; --accent-dim:#3f6212; --danger:#f87171;
  }
  *{box-sizing:border-box}
  body{margin:0;background:var(--bg);color:var(--text);
    font:15px/1.5 ui-sans-serif,system-ui,-apple-system,"Segoe UI",Roboto,sans-serif}
  .wrap{max-width:1180px;margin:0 auto;padding:24px 20px 48px}
  header{display:flex;align-items:center;justify-content:space-between;gap:16px;
    flex-wrap:wrap;margin-bottom:20px}
  .brand{display:flex;align-items:center;gap:12px}
  .brand .logo{width:38px;height:38px;border-radius:10px;display:grid;place-items:center;
    background:linear-gradient(145deg,#1f2b26,#101613);border:1px solid var(--line);
    color:var(--accent);font-size:19px}
  h1{font-size:18px;margin:0;font-weight:650;letter-spacing:-.2px}
  .sub{font-size:12.5px;color:var(--muted);margin-top:2px}
  .status{display:flex;align-items:center;gap:8px;font-size:13px;color:var(--muted);
    background:var(--panel);border:1px solid var(--line);border-radius:999px;padding:7px 14px}
  .dot{width:8px;height:8px;border-radius:50%;background:var(--accent);
    box-shadow:0 0 0 3px rgba(163,230,53,.14)}
  .dot.off{background:var(--danger);box-shadow:0 0 0 3px rgba(248,113,113,.14)}
  .grid{display:grid;grid-template-columns:minmax(0,1fr) 300px;gap:18px;align-items:start}
  @media(max-width:880px){.grid{grid-template-columns:1fr}}
  .panel{background:var(--panel);border:1px solid var(--line);border-radius:16px;overflow:hidden}
  .viewer{position:relative;background:#050807;min-height:220px;display:grid;place-items:center}
  .viewer img{display:block;width:100%;height:auto}
  .viewer .hint{position:absolute;bottom:10px;left:12px;font-size:11.5px;color:var(--muted);
    background:rgba(5,8,7,.7);padding:3px 8px;border-radius:6px;backdrop-filter:blur(4px)}
  .viewer:fullscreen{background:#000}
  .viewer:fullscreen img{height:100vh;width:100vw;object-fit:contain}
  .toolbar{display:flex;flex-wrap:wrap;gap:8px;padding:12px;border-top:1px solid var(--line)}
  button,select{font:inherit;color:var(--text);background:#1b2420;border:1px solid var(--line);
    border-radius:9px;padding:8px 13px;cursor:pointer;transition:border-color .15s,background .15s}
  button:hover,select:hover{border-color:#3a4b44;background:#202b26}
  button.primary{background:var(--accent);border-color:var(--accent);color:#101605;font-weight:650}
  button.primary:hover{background:#b6ef5a}
  button.active{background:var(--accent-dim);border-color:#4d7a16;color:#eaffc4}
  .presets{display:flex;gap:6px}
  .presets button{flex:1;padding:7px 4px;font-size:12px}
  .side{display:flex;flex-direction:column;gap:14px}
  .card{background:var(--panel);border:1px solid var(--line);border-radius:16px;padding:16px}
  .card h2{font-size:11.5px;text-transform:uppercase;letter-spacing:.9px;color:var(--muted);
    margin:0 0 14px;font-weight:600}
  .field{margin-bottom:14px}
  .field:last-child{margin-bottom:0}
  .field .row{display:flex;justify-content:space-between;align-items:baseline;margin-bottom:6px}
  label{font-size:13px;color:#c3d2cb}
  .val{font-size:12px;color:var(--accent);font-variant-numeric:tabular-nums}
  input[type=range]{width:100%;accent-color:var(--accent);height:20px;cursor:pointer}
  select{width:100%;padding:9px 10px}
  .meta{display:grid;grid-template-columns:1fr auto;gap:6px 12px;font-size:12.5px;color:var(--muted)}
  .meta b{color:var(--text);font-weight:500;font-variant-numeric:tabular-nums}
  .foot{margin-top:18px;text-align:center;font-size:12px;color:#61756c}
  .toast{position:fixed;left:50%;bottom:22px;transform:translateX(-50%) translateY(80px);
    background:#1d2a24;border:1px solid #3a4b44;color:var(--text);padding:9px 16px;
    border-radius:10px;font-size:13px;opacity:0;transition:.25s;pointer-events:none}
  .toast.show{transform:translateX(-50%) translateY(0);opacity:1}
</style>
</head>
<body>
<div class="wrap">
  <header>
    <div class="brand">
      <div class="logo">&#9678;</div>
      <div>
        <h1>ESP32-CAM</h1>
        <div class="sub" id="hostline">menghubungkan&hellip;</div>
      </div>
    </div>
    <div class="status"><span class="dot" id="dot"></span><span id="conn">Online</span></div>
  </header>

  <div class="grid">
    <div class="panel">
      <div class="viewer">
        <img id="stream" alt="Live stream ESP32-CAM">
        <span class="hint" id="resHint">live &middot; 320&times;240</span>
      </div>
      <div class="toolbar">
        <button class="primary" onclick="snap()">Ambil foto</button>
        <button id="flashBtn" onclick="toggleFlash()">Flash LED</button>
        <button onclick="fullscreen()">Layar penuh</button>
        <button onclick="reloadStream()">Muat ulang stream</button>
      </div>
    </div>

    <div class="side">
      <div class="card">
        <h2>Kamera</h2>
        <div class="field">
          <div class="row"><label>Mode gambar</label></div>
          <div class="presets">
            <button class="active" data-mode="normal" onclick="setPreset('normal', this)">Normal</button>
            <button data-mode="night" onclick="setPreset('night', this)">Malam</button>
            <button data-mode="smooth" onclick="setPreset('smooth', this)">Lancar</button>
          </div>
        </div>
        <div class="field">
          <div class="row"><label for="res">Resolusi</label><span class="val" id="resVal">QVGA</span></div>
          <select id="res" onchange="changeRes(this.value)">
            <option value="4">240&times;240</option>
            <option value="5" selected>QVGA 320&times;240</option>
            <option value="6">CIF 400&times;296</option>
            <option value="7">HVGA 480&times;320</option>
            <option value="8">VGA 640&times;480</option>
            <option value="9">SVGA 800&times;600</option>
            <option value="10">XGA 1024&times;768</option>
            <option value="11">HD 1280&times;720</option>
            <option value="13">UXGA 1600&times;1200</option>
          </select>
          <div style="font-size:11.5px;color:var(--muted);margin-top:6px">
            Resolusi kecil = gerakan lebih lancar.
          </div>
        </div>
        <div class="field">
          <div class="row"><label>Kualitas JPEG</label><span class="val" id="qVal">14</span></div>
          <input type="range" id="quality" min="4" max="40" step="1" value="14"
                 oninput="qVal.textContent=this.value" onchange="setControl('quality', this.value)">
        </div>
        <div class="field">
          <div class="row"><label>Kecerahan</label><span class="val" id="bVal">1</span></div>
          <input type="range" id="brightness" min="-2" max="2" step="1" value="1"
                 oninput="bVal.textContent=this.value" onchange="setControl('brightness', this.value)">
        </div>
        <div class="field">
          <div class="row"><label>Kontras</label><span class="val" id="cVal">1</span></div>
          <input type="range" id="contrast" min="-2" max="2" step="1" value="1"
                 oninput="cVal.textContent=this.value" onchange="setControl('contrast', this.value)">
        </div>
        <div class="field">
          <div class="row"><label>Ketajaman</label><span class="val" id="shVal">1</span></div>
          <input type="range" id="sharpness" min="-2" max="2" step="1" value="1"
                 oninput="shVal.textContent=this.value" onchange="setControl('sharpness', this.value)">
        </div>
      </div>

      <div class="card">
        <h2>Perangkat</h2>
        <div class="meta">
          <span>Alamat IP</span><b id="ip">-</b>
          <span>Sinyal WiFi</span><b id="rssi">-</b>
          <span>FPS stream</span><b id="fps">-</b>
          <span>Bitrate</span><b id="kbps">-</b>
          <span>RAM bebas</span><b id="heap">-</b>
          <span>Uptime</span><b id="uptime">-</b>
        </div>
      </div>
    </div>
  </div>

  <div class="foot">ESP32-CAM &middot; stream lokal, tidak keluar dari jaringan rumah</div>
</div>
<div class="toast" id="toast"></div>
<script>
const $ = id => document.getElementById(id);
let flashOn = false;
const STREAM_URL = location.protocol + '//' + location.hostname + ':81/stream';
$('stream').src = STREAM_URL + '?ts=' + Date.now();
$('stream').addEventListener('error', () => setTimeout(reloadStream, 2000));

function toast(msg){
  const t = $('toast'); t.textContent = msg; t.classList.add('show');
  clearTimeout(t._h); t._h = setTimeout(()=>t.classList.remove('show'), 1800);
}
function setControl(name, value){
  fetch(`/control?var=${encodeURIComponent(name)}&val=${encodeURIComponent(value)}`)
    .then(r=>{ if(!r.ok) throw 0; })
    .catch(()=>toast('Gagal mengubah pengaturan'));
}
const RES_NAMES = {4:'240×240',5:'320×240',6:'400×296',7:'480×320',
                   8:'640×480',9:'800×600',10:'1024×768',11:'1280×720',13:'1600×1200'};
const PRESETS = {
  normal:{frame:7,q:14,b:1,c:1,sh:1},
  night:{frame:7,q:14,b:2,c:1,sh:0},
  smooth:{frame:5,q:15,b:1,c:1,sh:0}
};
let currentRes = '320×240';
let lastFps = 0;

function updateHint(){
  $('resHint').textContent = 'live · ' + currentRes +
    (lastFps ? ' · ' + lastFps + ' fps' : '');
}
function changeRes(v){
  setControl('framesize', v);
  currentRes = RES_NAMES[v] || v;
  $('resVal').textContent = currentRes;
  document.querySelectorAll('.presets button').forEach(b=>b.classList.remove('active'));
  updateHint();
}
function setPreset(mode, el){
  fetch('/preset?mode=' + mode)
    .then(r=>{ if(!r.ok) throw 0; return r.json(); })
    .then(()=>{
      const p = PRESETS[mode];
      $('res').value = p.frame;
      $('quality').value = p.q; $('qVal').textContent = p.q;
      $('brightness').value = p.b; $('bVal').textContent = p.b;
      $('contrast').value = p.c; $('cVal').textContent = p.c;
      $('sharpness').value = p.sh; $('shVal').textContent = p.sh;
      currentRes = RES_NAMES[p.frame];
      $('resVal').textContent = currentRes;
      document.querySelectorAll('.presets button').forEach(
        b=>b.classList.toggle('active', b.dataset.mode === mode));
      updateHint();
      toast('Mode ' + (mode==='night'?'malam':mode==='smooth'?'lancar':'normal') + ' aktif');
    })
    .catch(()=>toast('Gagal mengganti mode'));
}
function toggleFlash(){
  flashOn = !flashOn;
  fetch('/flash?on=' + (flashOn ? 1 : 0)).then(()=>{});
  $('flashBtn').classList.toggle('active', flashOn);
}
function snap(){
  const a = document.createElement('a');
  const now = new Date();
  const stamp = now.toISOString().slice(0,19).replace(/[:T]/g, '-');
  a.href = '/capture?ts=' + Date.now();
  a.download = 'esp32cam-' + stamp + '.jpg';
  document.body.appendChild(a);
  a.click();
  a.remove();
  toast('Foto diunduh');
}
function fullscreen(){
  const v = document.querySelector('.viewer');
  if (!document.fullscreenElement) v.requestFullscreen && v.requestFullscreen();
  else document.exitFullscreen && document.exitFullscreen();
}
function reloadStream(){
  $('stream').src = STREAM_URL + '?ts=' + Date.now();
}
function fmtBytes(n){
  if(n > 1048576) return (n/1048576).toFixed(1) + ' MB';
  return Math.round(n/1024) + ' KB';
}
function fmtTime(s){
  const h = Math.floor(s/3600), m = Math.floor(s%3600/60), x = s%60;
  return (h? h+'j ':'') + (h||m? m+'m ':'') + x+'d';
}
let presetSynced = false;
function syncPreset(mode){
  if (presetSynced || !PRESETS[mode]) return;
  presetSynced = true;
  const p = PRESETS[mode];
  document.querySelectorAll('.presets button').forEach(
    b=>b.classList.toggle('active', b.dataset.mode === mode));
  $('res').value = p.frame;
  currentRes = RES_NAMES[p.frame] || currentRes;
  $('resVal').textContent = currentRes;
  $('quality').value = p.q; $('qVal').textContent = p.q;
  $('brightness').value = p.b; $('bVal').textContent = p.b;
  $('contrast').value = p.c; $('cVal').textContent = p.c;
  $('sharpness').value = p.sh; $('shVal').textContent = p.sh;
  updateHint();
}
function poll(){
  fetch('/status').then(r=>r.json()).then(s=>{
    $('dot').classList.toggle('off', !s.wifi);
    $('conn').textContent = s.wifi ? 'Online' : 'WiFi terputus';
    $('ip').textContent = s.ip || '-';
    $('hostline').textContent = s.mode === 'AP'
      ? 'mode hotspot: buka 192.168.4.1'
      : 'http://' + (s.host || location.hostname);
    $('rssi').textContent = s.wifi ? s.rssi + ' dBm' : '-';
    $('fps').textContent = s.fps ? s.fps + ' fps' : '-';
    $('kbps').textContent = s.kbps ? s.kbps + ' KB/s' : '-';
    lastFps = s.fps || 0;
    updateHint();
    $('heap').textContent = fmtBytes(s.heap);
    $('uptime').textContent = fmtTime(s.uptime);
    if(!flashOn && s.flash) $('flashBtn').classList.remove('active');
    syncPreset(s.preset);
  }).catch(()=>{
    $('dot').classList.add('off'); $('conn').textContent = 'Terputus';
  });
}
setInterval(poll, 2000);
poll();
</script>
</body>
</html>
)rawliteral";

static esp_err_t send_json(httpd_req_t *req, const char *json) {
  httpd_resp_set_type(req, "application/json");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_send(req, json, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t index_handler(httpd_req_t *req) {
  httpd_resp_set_type(req, "text/html");
  httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
  return httpd_resp_send(req, INDEX_HTML, HTTPD_RESP_USE_STRLEN);
}

// Kirim frame JPEG ke satu klien MJPEG sampai koneksi putus.
static void stream_send_loop(httpd_req_t *req) {
  camera_fb_t *fb = NULL;
  char part[96];
  uint8_t failures = 0;

  fpsFrames = 0;
  fpsBytes = 0;
  fpsWindowStart = millis();

  while (true) {
    fb = esp_camera_fb_get();
    if (!fb) {
      // Jangan langsung matikan stream: frame bisa sesaat tidak tersedia
      // karena framebuffer sedang dipakai /capture atau klien stream lain.
      if (++failures >= 3) {
        Serial.println("Stream: gagal ambil frame, tutup koneksi");
        break;
      }
      vTaskDelay(pdMS_TO_TICKS(50));
      continue;
    }
    failures = 0;

    if (fb->format != PIXFORMAT_JPEG) {
      esp_camera_fb_return(fb);
      break;
    }

    size_t hlen = snprintf(part, sizeof(part), STREAM_PART, fb->len);

    esp_err_t res =
        httpd_resp_send_chunk(req, STREAM_BOUNDARY, strlen(STREAM_BOUNDARY));
    if (res == ESP_OK) res = httpd_resp_send_chunk(req, part, hlen);
    if (res == ESP_OK) {
      res = httpd_resp_send_chunk(req, (const char *)fb->buf, fb->len);
    }
    if (res == ESP_OK) {
      fpsFrames++;
      fpsBytes += fb->len;
      unsigned long now = millis();
      if (now - fpsWindowStart >= 1000) {
        unsigned long dt = now - fpsWindowStart;
        streamFps = (uint16_t)(fpsFrames * 1000UL / dt);
        streamKbps = (uint16_t)((fpsBytes * 1000UL / dt) / 1024UL);
        fpsLastUpdate = now;
        fpsFrames = 0;
        fpsBytes = 0;
        fpsWindowStart = now;
      }
    }
    esp_camera_fb_return(fb);
    fb = NULL;

    if (res != ESP_OK) break;  // klien menutup koneksi
  }
}

typedef struct {
  httpd_req_t *req;
} StreamTaskArg;

// Satu task per klien stream. Wajib async: handler httpd biasa berjalan di
// satu task server, jadi stream tanpa akhir akan memblokir klien berikutnya
// (gejala: koneksi baru ESTAB tapi tidak pernah menerima frame -> gambar
// hitam). httpd_req_async_handler_begin melepas request dari task server.
static void stream_task(void *arg) {
  StreamTaskArg *job = (StreamTaskArg *)arg;
  httpd_req_t *req = job->req;
  free(job);

  httpd_resp_set_type(req, STREAM_CONTENT_TYPE);
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");

  stream_send_loop(req);

  httpd_req_async_handler_complete(req);
  vTaskDelete(NULL);
}

static esp_err_t stream_handler(httpd_req_t *req) {
  httpd_req_t *async_req = NULL;
  if (httpd_req_async_handler_begin(req, &async_req) == ESP_OK) {
    StreamTaskArg *job = (StreamTaskArg *)malloc(sizeof(StreamTaskArg));
    if (job != NULL) {
      job->req = async_req;
      if (xTaskCreate(stream_task, "cam-stream", 4096, job, 5, NULL) == pdPASS) {
        return ESP_OK;
      }
      free(job);
    }
    httpd_req_async_handler_complete(async_req);
    return ESP_FAIL;
  }

  // Fallback kalau async request tidak didukung: perilaku lama (satu klien).
  httpd_resp_set_type(req, STREAM_CONTENT_TYPE);
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
  stream_send_loop(req);
  return ESP_OK;
}

static esp_err_t capture_handler(httpd_req_t *req) {
  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) {
    httpd_resp_send_500(req);
    return ESP_FAIL;
  }
  httpd_resp_set_type(req, "image/jpeg");
  httpd_resp_set_hdr(req, "Content-Disposition", "inline; filename=esp32cam.jpg");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
  esp_err_t res = httpd_resp_send(req, (const char *)fb->buf, fb->len);
  esp_camera_fb_return(fb);
  return res;
}

static esp_err_t flash_handler(httpd_req_t *req) {
  char query[32], val[8];
  bool on = false;
  if (httpd_req_get_url_query_str(req, query, sizeof(query)) == ESP_OK &&
      httpd_query_key_value(query, "on", val, sizeof(val)) == ESP_OK) {
    on = atoi(val) != 0;
  } else {
    on = !digitalRead(FLASH_GPIO);
  }
  digitalWrite(FLASH_GPIO, on ? HIGH : LOW);
  return send_json(req, on ? "{\"flash\":true}" : "{\"flash\":false}");
}

static esp_err_t control_handler(httpd_req_t *req) {
  char query[80], var[16], val[16];
  if (httpd_req_get_url_query_str(req, query, sizeof(query)) != ESP_OK ||
      httpd_query_key_value(query, "var", var, sizeof(var)) != ESP_OK ||
      httpd_query_key_value(query, "val", val, sizeof(val)) != ESP_OK) {
    httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Parameter tidak valid");
    return ESP_FAIL;
  }

  int v = atoi(val);
  sensor_t *s = esp_camera_sensor_get();
  if (s == NULL) {
    httpd_resp_send_500(req);
    return ESP_FAIL;
  }

  if (!strcmp(var, "framesize")) {
    if (v >= 0 && v <= 14) s->set_framesize(s, (framesize_t)v);
  } else if (!strcmp(var, "quality")) {
    s->set_quality(s, constrain(v, 0, 63));
  } else if (!strcmp(var, "brightness")) {
    s->set_brightness(s, constrain(v, -2, 2));
  } else if (!strcmp(var, "contrast")) {
    s->set_contrast(s, constrain(v, -2, 2));
  } else if (!strcmp(var, "saturation")) {
    s->set_saturation(s, constrain(v, -2, 2));
  } else if (!strcmp(var, "sharpness")) {
    s->set_sharpness(s, constrain(v, -2, 2));
  } else if (!strcmp(var, "hmirror")) {
    s->set_hmirror(s, v != 0);
  } else if (!strcmp(var, "vflip")) {
    s->set_vflip(s, v != 0);
  } else if (!strcmp(var, "awb")) {
    s->set_whitebal(s, v != 0);
  } else if (!strcmp(var, "exposure")) {
    s->set_exposure_ctrl(s, v != 0);
  } else if (!strcmp(var, "gain")) {
    s->set_gain_ctrl(s, v != 0);
  } else {
    httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Parameter tidak valid");
    return ESP_FAIL;
  }

  Serial.printf("Kontrol: %s = %d\n", var, v);
  return send_json(req, "{\"ok\":true}");
}

static esp_err_t preset_handler(httpd_req_t *req) {
  char query[48], mode[16] = "";
  uint8_t preset = PRESET_NORMAL;
  if (httpd_req_get_url_query_str(req, query, sizeof(query)) == ESP_OK &&
      httpd_query_key_value(query, "mode", mode, sizeof(mode)) == ESP_OK) {
    if (!strcmp(mode, "night")) preset = PRESET_NIGHT;
    else if (!strcmp(mode, "smooth")) preset = PRESET_SMOOTH;
  }
  apply_preset(preset);
  char json[40];
  snprintf(json, sizeof(json), "{\"preset\":\"%s\"}",
           preset == PRESET_NIGHT ? "night" : preset == PRESET_SMOOTH ? "smooth" : "normal");
  return send_json(req, json);
}

static esp_err_t status_handler(httpd_req_t *req) {
  sensor_t *s = esp_camera_sensor_get();
  char json[512];
  IPAddress ip = ap_mode ? WiFi.softAPIP() : WiFi.localIP();
  uint16_t fps = (millis() - fpsLastUpdate < 3000) ? streamFps : 0;
  uint16_t kbps = (millis() - fpsLastUpdate < 3000) ? streamKbps : 0;
  snprintf(json, sizeof(json),
           "{\"camera_id\":\"%s\",\"wifi\":%s,\"mode\":\"%s\",\"ip\":\"%s\","
           "\"host\":\"%s.local\","
           "\"rssi\":%d,\"heap\":%u,\"psram\":%u,\"uptime\":%lu,"
           "\"framesize\":%d,\"quality\":%d,\"flash\":%s,"
           "\"fps\":%u,\"kbps\":%u,\"preset\":\"%s\"}",
           cameraId.c_str(),
           WiFi.status() == WL_CONNECTED || ap_mode ? "true" : "false",
           ap_mode ? "AP" : "STA",
           ip.toString().c_str(), HOSTNAME,
           WiFi.RSSI(),
           (unsigned)ESP.getFreeHeap(),
           (unsigned)ESP.getFreePsram(),
           (unsigned long)(millis() / 1000),
           s ? (int)s->status.framesize : -1,
           s ? (int)s->status.quality : -1,
           digitalRead(FLASH_GPIO) ? "true" : "false",
           fps, kbps,
           currentPreset == PRESET_NIGHT ? "night" :
           currentPreset == PRESET_SMOOTH ? "smooth" : "normal");
  return send_json(req, json);
}

// Matikan kamera dari jarak jauh: WiFi diputus lalu masuk deep sleep.
// Untuk menyalakan lagi: tekan tombol RST atau cabut-pasang daya.
static esp_err_t shutdown_handler(httpd_req_t *req) {
  Serial.println("Perintah /shutdown: mematikan WiFi dan masuk deep sleep");
  httpd_resp_set_type(req, "application/json");
  httpd_resp_sendstr(req, "{\"shutdown\":true}");
  delay(400);                     // beri waktu respons terkirim ke klien
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  delay(200);
  esp_deep_sleep_start();
  return ESP_OK;
}

static esp_err_t not_found_handler(httpd_req_t *req, httpd_err_code_t) {
  httpd_resp_set_status(req, "302 Found");
  httpd_resp_set_hdr(req, "Location", "/");
  return httpd_resp_send(req, NULL, 0);
}

static void apply_base_tuning() {
  sensor_t *s = esp_camera_sensor_get();
  if (!s) return;
  s->set_whitebal(s, 1);
  s->set_awb_gain(s, 1);
  s->set_wb_mode(s, 0);
  s->set_exposure_ctrl(s, 1);
  s->set_gain_ctrl(s, 1);
  s->set_aec2(s, 1);
  s->set_ae_level(s, 1);
  s->set_bpc(s, 1);
  s->set_wpc(s, 1);
  s->set_raw_gma(s, 1);
  s->set_lenc(s, 1);
  s->set_dcw(s, 1);
  s->set_colorbar(s, 0);
  s->set_hmirror(s, 0);
  s->set_vflip(s, 0);
}

// Preset gambar: Normal (HVGA 480x320), Malam (HVGA + gain), Lancar (QVGA 320x240).
static uint8_t load_saved_preset() {
  if (!prefs.begin("cam", true)) return PRESET_SMOOTH;
  uint8_t v = prefs.getUChar("preset", PRESET_SMOOTH);
  prefs.end();
  return v <= PRESET_SMOOTH ? v : PRESET_SMOOTH;
}

static void apply_preset(uint8_t mode) {
  sensor_t *s = esp_camera_sensor_get();
  if (!s) return;

  currentPreset = mode;
  if (prefs.begin("cam", false)) {
    prefs.putUChar("preset", mode);
    prefs.end();
  }
  apply_base_tuning();
  s->set_gainceiling(s, GAINCEILING_4X);

  if (mode == PRESET_NIGHT) {
    s->set_framesize(s, FRAMESIZE_HVGA);
    s->set_quality(s, 14);
    s->set_brightness(s, 2);
    s->set_contrast(s, 1);
    s->set_saturation(s, -2);
    s->set_sharpness(s, 0);
    s->set_ae_level(s, 1);
    s->set_gainceiling(s, GAINCEILING_4X);
  } else if (mode == PRESET_SMOOTH) {
    s->set_framesize(s, FRAMESIZE_QVGA);
    s->set_quality(s, 15);
    s->set_brightness(s, 1);
    s->set_contrast(s, 1);
    s->set_saturation(s, 0);
    s->set_sharpness(s, 0);
    s->set_gainceiling(s, GAINCEILING_4X);
  } else {
    s->set_framesize(s, FRAMESIZE_HVGA);
    s->set_quality(s, CAM_QUALITY);
    s->set_brightness(s, 1);
    s->set_contrast(s, 1);
    s->set_saturation(s, -1);
    s->set_sharpness(s, 1);
    s->set_gainceiling(s, GAINCEILING_4X);
  }

  Serial.printf("Preset gambar: %s\n",
                mode == PRESET_NIGHT ? "Malam" : mode == PRESET_SMOOTH ? "Lancar" : "Normal");
}

static bool start_camera() {
  camera_config_t config;
  memset(&config, 0, sizeof(config));
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = CAM_XCLK_HZ;
  config.pixel_format = PIXFORMAT_JPEG;
  config.grab_mode = CAMERA_GRAB_LATEST;

  if (psramFound()) {
    config.frame_size = FRAMESIZE_QVGA;
    config.jpeg_quality = CAM_QUALITY;
    config.fb_count = CAM_FB_COUNT;
    config.fb_location = CAMERA_FB_IN_PSRAM;
    Serial.println("PSRAM ditemukan, buffer kamera di PSRAM");
  } else {
    config.frame_size = FRAMESIZE_QVGA;
    config.jpeg_quality = 14;
    config.fb_count = 1;
    config.fb_location = CAMERA_FB_IN_DRAM;
    Serial.println("PSRAM TIDAK ditemukan, memakai QVGA + DRAM");
  }

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Kamera gagal init, error 0x%x\n", err);
    return false;
  }
  // Setelah init, paksa setting supaya tidak kembali ke default sensor.
  apply_preset(bootPreset);
  Serial.println("Kamera siap");
  return true;
}

static void start_webserver() {
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.max_uri_handlers = 12;
  config.lru_purge_enable = true;
  // LWIP punya 16 socket. Batasi tiap server supaya koneksi setengah mati
  // dari browser/dashboard tidak menghabiskan socket dan membuat SYN baru
  // diabaikan (gejala: semua port timeout).
  config.max_open_sockets = 3;
  config.send_wait_timeout = 5;
  config.recv_wait_timeout = 5;

  if (httpd_start(&server, &config) != ESP_OK) {
    Serial.println("Gagal menjalankan web server");
    return;
  }

  const httpd_uri_t uris[] = {
      {.uri = "/",         .method = HTTP_GET, .handler = index_handler,   .user_ctx = NULL},
      {.uri = "/capture",  .method = HTTP_GET, .handler = capture_handler, .user_ctx = NULL},
      {.uri = "/control",  .method = HTTP_GET, .handler = control_handler, .user_ctx = NULL},
      {.uri = "/flash",    .method = HTTP_GET, .handler = flash_handler,   .user_ctx = NULL},
      {.uri = "/preset",   .method = HTTP_GET, .handler = preset_handler,  .user_ctx = NULL},
      {.uri = "/status",   .method = HTTP_GET, .handler = status_handler,  .user_ctx = NULL},
      {.uri = "/shutdown", .method = HTTP_GET, .handler = shutdown_handler, .user_ctx = NULL},
  };
  for (const auto &u : uris) httpd_register_uri_handler(server, &u);
  httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, not_found_handler);
  Serial.println("Web server berjalan di port 80");
}

// Stream MJPEG dipisah ke port 81 supaya UI/kontrol tetap responsif.
static void start_stream_server() {
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.server_port = 81;
  config.ctrl_port = 32769;
  config.max_uri_handlers = 2;
  config.lru_purge_enable = true;
  // 2 slot: stream aktif + koneksi baru saat halaman di-reload.
  config.max_open_sockets = 2;
  config.send_wait_timeout = 3;
  config.recv_wait_timeout = 3;

  if (httpd_start(&stream_server, &config) != ESP_OK) {
    Serial.println("Gagal menjalankan stream server");
    return;
  }
  const httpd_uri_t stream_uri = {
      .uri = "/stream", .method = HTTP_GET, .handler = stream_handler, .user_ctx = NULL};
  httpd_register_uri_handler(stream_server, &stream_uri);
  Serial.println("Stream server berjalan di port 81");
}

// Stream kedua untuk dashboard Streamlit, supaya tidak bentrok dengan port 81.
static void start_stream_server2() {
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.server_port = 82;
  config.ctrl_port = 32770;
  config.max_uri_handlers = 2;
  config.lru_purge_enable = true;
  // 3 slot: beberapa tab dashboard + koneksi lama yang belum terdeteksi
  // putus. Masing-masing dilayani task async sendiri.
  config.max_open_sockets = 3;
  config.send_wait_timeout = 3;
  config.recv_wait_timeout = 3;

  if (httpd_start(&stream_server2, &config) != ESP_OK) {
    Serial.println("Gagal menjalankan stream server port 82");
    return;
  }
  const httpd_uri_t stream_uri = {
      .uri = "/stream", .method = HTTP_GET, .handler = stream_handler, .user_ctx = NULL};
  httpd_register_uri_handler(stream_server2, &stream_uri);
  Serial.println("Stream server berjalan di port 82");
}

static bool connect_wifi() {
  WiFi.mode(WIFI_STA);
  // Modem sleep dimatikan: dengan sleep aktif, handshake TCP bisa tertunda
  // 1-3 detik di sinyal lemah sehingga poll /status dashboard selalu timeout.
  WiFi.setSleep(false);
  // TX power dibiarkan maksimum: sinyal di lokasi ini marginal, dan batas
  // 15 dBm membuat asosiasi gagal. Kalau catu daya kurang, perbaiki di sisi
  // hardware (adaptor/kapasitor), jangan dipaksa lewat TX power.
  WiFi.setHostname(HOSTNAME);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  Serial.printf("Menghubungkan ke WiFi \"%s\"", WIFI_SSID);
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) {
    delay(500);
    Serial.print('.');
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    ap_mode = false;
    Serial.print("Terhubung! IP: ");
    Serial.println(WiFi.localIP());
    Serial.printf("Buka di browser: http://%s atau http://%s.local\n",
                  WiFi.localIP().toString().c_str(), HOSTNAME);
    if (MDNS.begin(HOSTNAME)) {
      MDNS.addService("http", "tcp", 80);
      Serial.printf("mDNS aktif: http://%s.local\n", HOSTNAME);
    }
    return true;
  }

  Serial.println("WiFi gagal. Menyalakan hotspot cadangan...");
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  ap_mode = true;
  Serial.printf("Hotspot: %s / %s\n", AP_SSID, AP_PASS);
  Serial.print("Buka: http://");
  Serial.println(WiFi.softAPIP());
  return true;
}

// Kamera yang sempat jatuh ke hotspot cadangan (karena asosiasi gagal sekali)
// tetap dicoba disambungkan ke WiFi utama. Kalau berhasil, hotspot dimatikan
// supaya dashboard bisa memanggil IP stasiun seperti biasa.
static void retry_sta_from_ap() {
  Serial.println("Mencoba pindah dari hotspot ke WiFi utama...");
  WiFi.mode(WIFI_AP_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 12000) {
    delay(500);
  }

  if (WiFi.status() != WL_CONNECTED) {
    WiFi.mode(WIFI_AP);
    Serial.println("WiFi utama belum terjangkau, hotspot tetap aktif.");
    return;
  }

  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  ap_mode = false;
  Serial.print("Terhubung! IP: ");
  Serial.println(WiFi.localIP());
  if (MDNS.begin(HOSTNAME)) {
    MDNS.addService("http", "tcp", 80);
    Serial.printf("mDNS aktif: http://%s.local\n", HOSTNAME);
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n=== ESP32-CAM Web Stream ===");

  pinMode(FLASH_GPIO, OUTPUT);
  digitalWrite(FLASH_GPIO, LOW);

  char mac[13];
  snprintf(mac, sizeof(mac), "%012llX",
           static_cast<unsigned long long>(ESP.getEfuseMac()));
  cameraId = String("CAM-") + String(mac).substring(6);
  Serial.printf("Camera ID: %s\n", cameraId.c_str());

  bootPreset = load_saved_preset();

  // WiFi disambungkan sebelum kamera diinisialisasi: init kamera menarik arus
  // cukup besar, dan arus yang drop saat asosiasi membuat WiFi gagal masuk.
  connect_wifi();

  if (!start_camera()) {
    Serial.println("Cek koneksi kamera / kabel, lalu reset board.");
    return;
  }

  start_webserver();
  start_stream_server();
  start_stream_server2();
}

void loop() {
  // Coba sambung ulang WiFi kalau koneksi putus (mode STA saja).
  if (!ap_mode && WiFi.status() != WL_CONNECTED && millis() - lastWifiCheck > 10000) {
    lastWifiCheck = millis();
    Serial.println("WiFi terputus, mencoba menyambung ulang...");
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  }
  if (ap_mode && millis() - lastApRetry > 15000) {
    lastApRetry = millis();
    retry_sta_from_ap();
  }
  delay(50);
}
