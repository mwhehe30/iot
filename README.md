# Deteksi Scream (TinyML Edge Impulse) + Buzzer — ESP32 DevKit

Project ini memakai model Edge Impulse hasil training di
`/home/dhanis/Downloads/tes_inferencing` (label: **background**, **scream**).

Cara kerja:

1. INMP441 merekam audio 1 detik (16000 Hz).
2. Edge Impulse menjalankan klasifikasi.
3. Kalau skor **scream >= threshold** (default `0.40f` saat tes), alarm
   berbunyi **5 detik**.
4. Kalau **tombol ditekan**, alarm berbunyi selama tombol ditahan.
   Tombol dilepas → alarm dan buzzer langsung berhenti, termasuk alarm
   mikrofon yang sedang berjalan.

Panduan rangkaian yang ringkas ada di **[`RANGKAIAN-IOT.md`](RANGKAIAN-IOT.md)**.
Panduan wiring lengkap tersedia di **[`WIRING.md`](WIRING.md)**.

## Suara buzzer

Firmware sekarang memakai satu pola sirene bawaan di `src/main.cpp`:

- Dua nada bergantian **2700 Hz ↔ 4000 Hz** setiap 250 ms.
- `ledcWriteTone()` otomatis memakai duty 50%, yaitu volume maksimum untuk
  sinyal kotak pada passive buzzer.
- Buzzer berbunyi penuh saat tombol fisik ditekan atau mikrofon mendeteksi
  suara keras.
- Buzzer **langsung berhenti** saat tombol fisik dilepas.
- Tidak ada lagi pilihan varian suara (`WS3000`, `HORN`, `SIRINE_*`, dll.).

Kalau buzzer tetap pelan padahal VCC sudah ke VIN/5V, kemungkinan besar itu
**active buzzer** yang butuh sinyal HIGH terus, bukan PWM 50%. Buzzer seperti
itu perlu di-drive dengan `ledcWrite(PIN_BUZZER, 255)` saat aktif.

---

## 1. Daftar komponen

- ESP32 DevKit (esp32dev)
- Microphone INMP441 (I2S)
- Buzzer module 3 pin (VCC, I/O, GND)
- Tombol **NC (normally closed)**, misalnya EWIG ZB2-BE102
- Kabel jumper

---

## 2. Skema sambungan (wiring)

### INMP441 → ESP32

| INMP441 | ESP32 DevKit | Keterangan |
|---------|--------------|------------|
| VDD     | **3V3**      | Jangan 5V |
| GND     | **GND**      | |
| L/R     | **GND**      | Memilih channel kiri (wajib) |
| SCK     | **GPIO 26**  | Bit clock / BCLK |
| WS      | **GPIO 32**  | Word select / LRCLK (pindah dari 25) |
| SD      | **GPIO 33**  | Data out mic → ESP32 |

> **Penting:** pin **L/R sebaiknya dihubungkan ke GND**. Firmware sekarang
> membaca stereo dan otomatis memilih channel yang ada sinyalnya, jadi L/R ke
> VDD juga masih bisa, tetapi **jangan dibiarkan mengambang**.
>
> WS dipindah ke **GPIO 32** karena GPIO 25 sekarang dipakai buzzer (sama
> seperti kode tim).

### Buzzer module → ESP32

| Buzzer | ESP32 DevKit | Keterangan |
|--------|--------------|------------|
| VCC    | **3V3** (atau 5V/VIN sesuai modul) | |
| GND    | **GND**      | |
| I/O    | **GPIO 25**  | Sinyal kontrol (sama seperti kode tim) |

> Gunakan **GND yang sama** untuk mic, buzzer, dan tombol.

### Tombol NC → ESP32

| Tombol | ESP32 DevKit | Keterangan |
|--------|--------------|------------|
| Salah satu kaki | **GPIO 27** | `INPUT_PULLUP` di firmware |
| Kaki lainnya    | **GND**     | |

> Firmware memakai logika **NC (normally closed)**: saat tombol tidak ditekan,
> kontak tertutup ke GND → terbaca `LOW`. Saat ditekan, kontak terbuka →
> terbaca `HIGH`.
>
> Kalau kamu memakai tombol **NO (normally open)** biasa, logikanya terbalik.
> Beri tahu saya kalau tombolnya NO, nanti saya sesuaikan.

### Ringkasan pin

```
INMP441                     ESP32 DevKit
  VDD  ------------------->  3V3
  GND  ------------------->  GND
  L/R  ------------------->  GND
  SCK  ------------------->  GPIO 26
  WS   ------------------->  GPIO 32
  SD   ------------------->  GPIO 33

Buzzer module               ESP32 DevKit
  VCC  ------------------->  3V3 (atau VIN/5V)
  GND  ------------------->  GND
  I/O  ------------------->  GPIO 25

Tombol NC                   ESP32 DevKit
  kaki 1 ----------------->  GPIO 27
  kaki 2 ----------------->  GND
```

---

## 3. Struktur project

```
projectbagus/
├── platformio.ini
├── README.md
├── WIRING.md                    <- panduan sambungan pin
├── src/
│   ├── main.cpp                 <- program alarm utama
│   ├── mqtt_alarm.cpp           <- pengirim status alarm ke MQTT
│   └── mqtt_alarm.h
├── camera/
│   ├── platformio.ini           <- project terpisah untuk ESP32-CAM
│   └── src/main.cpp             <- snapshot JPEG lewat MQTT
└── lib/
    └── tes_inferencing/         <- library Edge Impulse (hasil training)
        ├── library.properties
        └── src/
```

Library Edge Impulse sudah disalin dari
`/home/dhanis/Downloads/tes_inferencing` ke `lib/tes_inferencing`.
Kalau nanti training ulang di Edge Impulse, ganti isi folder
`lib/tes_inferencing` dengan library hasil export yang baru.

---

## 4. Build & upload

### Lewat VS Code (PlatformIO)

1. Buka folder project ini di VS Code.
2. Hubungkan ESP32 dengan kabel USB.
3. Klik ikon **PlatformIO → Upload** (panah kanan), atau tekan
   `Ctrl+Alt+U`.
4. Buka **Serial Monitor** (115200 baud) untuk melihat hasil prediksi.

### Lewat terminal

```bash
cd /home/dhanis/Documents/PlatformIO/Projects/projectbagus
pio run              # build
pio run -t upload    # upload ke ESP32
pio device monitor   # lihat log serial (115200)
```

Kalau port tidak terdeteksi otomatis:

```bash
pio run -t upload --upload-port /dev/ttyUSB0
```

---

## 5. Contoh output Serial Monitor

```
==========================================
  Deteksi Scream + Alarm + Tombol - ESP32
==========================================
Model     : tes (v12)
Sample rate: 16000 Hz
Window     : 16000 sample (1000 ms)
Threshold  : 0.40
Alarm      : 5000 ms
Suara      : WS3000
------------------------------------------
[BUZZER] Tes nada 2500 Hz, 500 ms...
[BUZZER] Tes nada 1000 Hz, 500 ms...
[BUZZER] Tes selesai.
[BUZZER] Demo suara 2000 ms...
Mic siap. Mulai mendengarkan...
Tekan tombol (NC) untuk menyalakan alarm.

[Audio] min=-1834 max=2011 rms=412.6 peak=2011 nonzero=15998/16000 ch=KIRI
Prediksi (DSP 120 ms, NN 8 ms):
  background : 0.982
  scream     : 0.018
  scream score = 0.018 (threshold 0.40)

[Audio] min=-28451 max=30122 rms=7120.4 peak=30122 nonzero=16000/16000 ch=KIRI
Prediksi (DSP 121 ms, NN 8 ms):
  background : 0.043
  scream     : 0.957
  scream score = 0.957 (threshold 0.40)
>>> SCREAM terdeteksi! Alarm 5000 ms.

>>> TOMBOL DITEKAN (alarm ON)
>>> TOMBOL DILEPAS (alarm OFF)
```

Baris `[Audio]` adalah diagnostik baru:

- `min` / `max` / `rms` / `peak` = level sinyal mic.
- Kalau `peak = 0` dan `nonzero = 0`, berarti **tidak ada audio sama sekali**
  (wiring / mic belum terpasang).
- `ch=KIRI` atau `ch=KANAN` = channel yang dipakai otomatis.

---

## 6. Pengaturan yang bisa diubah

Sebagian besar ada di bagian atas `src/main.cpp`:

| Makro | Default | Fungsi |
|-------|---------|--------|
| `PIN_I2S_BCLK` | 26 | Pin SCK INMP441 |
| `PIN_I2S_WS` | 32 | Pin WS INMP441 |
| `PIN_I2S_DIN` | 33 | Pin SD INMP441 |
| `PIN_BUZZER` | 25 | Pin I/O buzzer |
| `PIN_BUTTON` | 27 | Pin tombol NC ke GND |
| `SAMPLE_RATE` | `16000` | Sample rate I2S |
| `ALARM_THRESHOLD` | `50000` | Ambang RMS pemicu alarm mikrofon |
| `ALARM_DURATION` | `5000` | Lama alarm mikrofon (ms) |
| `BUTTON_DEBOUNCE_MS` | `30` | Debounce tombol |

---

## 7. Kalau hasilnya selalu `background 0.996` / `scream 0.000`

Angka **0.996** itu sama dengan **255/256** pada output int8 model Edge Impulse.
Artinya model sangat yakin input-nya "background". Kalau nilainya **persis sama
terus** di setiap window, biasanya bukan modelnya yang salah, tapi **audio yang
masuk ke model diam / konstan** (misalnya semua sample 0).

Karena itu firmware sekarang:

1. Membaca I2S **stereo** lalu otomatis memilih channel kiri/kanan yang ada
   sinyalnya.
2. Menampilkan baris `[Audio] ...` setiap window.
3. **Melewati inference** kalau `peak < 30`, supaya tidak muncul hasil palsu
   `background 0.996` saat mic belum terpasang.

Contoh kalau mic **tidak ada sinyal**:

```
[Audio] min=0 max=0 rms=0.0 peak=0 nonzero=0/16000 ch=KIRI
[Audio] PERINGATAN: semua sample 0 / tidak ada sinyal sama sekali.
[Audio] Cek: VDD mic=3V3, GND, L/R=GND, SCK=26, WS=32, SD=33.
[Audio] Sinyal terlalu lemah / diam. Inference dilewati.
```

Kalau muncul seperti itu, berarti masalahnya di **wiring / mic**, bukan di
model. Cek ulang:

- VDD INMP441 ke **3V3** (jangan 5V).
- GND INMP441 ke GND ESP32.
- **L/R ke GND** (paling aman; kalau ke VDD juga masih ditangani otomatis,
  tapi jangan dibiarkan mengambang).
- SCK → GPIO 26, WS → GPIO 32, SD → GPIO 33.
- Coba tukar/kencangkan kabel jumper, terutama SD dan SCK.

Kalau `[Audio]` sudah menunjukkan `rms` / `peak` yang berubah saat kamu
berbicara tetapi skor scream tetap kecil, berarti mic sudah bekerja dan
masalahnya di **gain** atau **model**:

- Coba `MIC_SHIFT` dari `14` ke `13` (gain 8x).
- Uji dengan suara scream yang keras dan dekat mic (10–30 cm).
- Kalau masih kecil, model perlu di-training ulang dengan data suara kamu
  dan posisi mic yang mirip.

---

## 8. Troubleshooting

- **Semua sample 0 (`peak=0`, `nonzero=0/16000`)**
  - Berarti ESP32 tidak menerima data dari SD mic sama sekali.
  - **Paling sering karena pin mic belum disolder** dan hanya ditempel/
    dimasukkan jumper. Jalur I2S (SCK/WS/SD) butuh kontak yang benar-benar
    tersambung; kalau longgar, ESP32 hanya membaca 0.
  - Solder header pin ke module INMP441, atau solder kabel langsung ke lubang
    PCB-nya.
  - Ukur dengan multimeter mode continuity: VDD–3V3, GND–GND, SCK–GPIO26,
    WS–GPIO32, SD–GPIO33, L/R–GND. Pastikan beep-nya stabil saat kabel
    digoyang.
  - Ukur tegangan VDD mic: harus sekitar **3.3V**.
  - Pastikan pin **L/R ke GND**, jangan mengambang.
  - Cek lagi urutan pin pada module (kadang urutannya tidak sama dengan
    gambar).

- **Serial menampilkan “I2S tidak mengirim data”**
  - Cek pin SCK/WS/SD.
  - Pastikan **L/R mic ke GND**.
  - Pastikan VDD mic di **3V3**, bukan 5V.
  - Cek GND mic dan ESP32 tersambung.

- **Buzzer tidak berbunyi / cuma klik**
  - Cek VCC/GND buzzer dan pastikan I/O ke **GPIO 25**.
  - Untuk suara paling kencang, sambungkan **VCC buzzer ke 5V/VIN**, bukan 3V3
    (kalau module mendukung 5V). Ukur VIN saat buzzer berbunyi; harus tetap
    sekitar 4.7–5V.
  - Firmware memakai PWM 50% (`ledcWriteTone`). Ini cocok untuk **passive
    buzzer**. Kalau buzzer kamu **active** dan hanya berkedip/klik, buzzer itu
    butuh sinyal HIGH terus.
  - Beberapa modul 3 pin adalah **low-level trigger** (bunyi saat I/O LOW).

- **Buzzer pelan walaupun VCC sudah VIN/5V**
  - Pastikan kabel pendek dan GND benar-benar solid.
  - Passive buzzer bisa punya frekuensi resonansi di luar 2700–4000 Hz. Coba
    `ledcWriteTone()` dengan nada tetap di 2500, 3500, atau 4000 Hz.
  - Kalau module punya jumper/trimpot volume, cek juga.
  - Kalau tetap pelan, kemungkinan module tidak punya driver yang kuat; perlu
    tambahan transistor/module driver.

- **Buzzer berbunyi terus saat idle**
  - Modul kemungkinan low-level trigger. Logika perlu dibalik.

- **Dashboard berhenti di “MQTT: Menghubungkan” dan perangkat tidak muncul**
  - Firmware tetap mengirim status, tetapi dashboard gagal masuk ke broker.
  - Penyebab umum: jaringan punya alamat IPv6, tetapi broker MQTT hanya
    melayani IPv4 dengan benar. Koneksi IPv6 tersambung sebentar lalu
    di-reset, dan Paho (library MQTT dashboard) terus mencoba alamat itu.
  - Dashboard sekarang memaksa koneksi lewat IPv4 (`Ipv4MqttClient` di
    `dashboard/app.py`). Pastikan dashboard **di-restart** (Ctrl+C lalu
    `uv run streamlit run dashboard/app.py`) setelah perubahan ini, karena
    koneksi MQTT lama masih tersimpan di cache Streamlit.
  - Cek cepat: `ss -tnp | grep 1883` harus menunjukkan koneksi dari proses
    Streamlit ke broker.
  - Kalau tetap tidak muncul, ganti `MQTT_HOST` di `include/secrets.h` dan
    environment dashboard ke broker yang sama-sama mendukung IPv4/IPv6.

- **Tombol ditekan, buzzer berbunyi, tetapi dashboard tidak bereaksi**
  - Pastikan dashboard menunjukkan `MQTT: Terhubung` (bukan
    “Menghubungkan”).
  - Buka Serial Monitor 115200 baud; saat tombol ditekan harus muncul
    `>>> TOMBOL DITEKAN <<<` dan dashboard menerima `"source":"button"`.
  - Alarm dashboard bersifat *latching*: setelah aktif, status tetap menyala
    sampai ditekan **Matikan alarm** di dashboard.

- **Live stream kamera kadang hitam / tidak menampilkan gambar**
  - Ini bukan masalah pencahayaan. Server HTTP kamera memproses satu request
    per task; stream MJPEG tanpa akhir bisa menahan task itu, sehingga
    koneksi stream berikutnya hanya mengantre dan tidak pernah mendapat
    frame (kotak hitam).
  - Cek dari komputer: `ss -tinp | grep ':82'`. Koneksi yang `bytes_received`
    kecil/0 sementara koneksi lain besar adalah stream yang tidak terlayani.
  - Firmware kamera sekarang memakai async request
    (`httpd_req_async_handler_begin`) sehingga tiap klien stream dilayani
    task sendiri, dan `esp_camera_fb_get()` yang gagal sesaat dicoba ulang
    (tidak langsung menutup stream). Upload ulang firmware kamera:
    `pio run -d camera -t upload`.
  - Fallback snapshot di dashboard juga tidak lagi memakai `setInterval`,
    jadi request `/capture` yang lambat tidak saling membatalkan.

- **Tombol tidak bereaksi**
  - Pastikan tombol yang dipakai **NC (normally closed)**, bukan NO.
  - Wiring: satu kaki ke **GPIO 27**, kaki lain ke **GND**.
  - Cek dengan multimeter: saat tombol tidak ditekan, GPIO 27–GND harus
    terhubung (beep). Saat ditekan, harus terbuka (tidak beep).
  - Kalau tombolnya NO, logika di firmware perlu dibalik. Beri tahu saya.

- **Alarm berbunyi saat tombol dilepas / berhenti saat ditekan**
  - Berarti tombol yang dipakai NO, bukan NC. Logika perlu dibalik.

- **Scream tidak pernah terdeteksi (skor selalu kecil)**
  - Naikkan gain: ubah `MIC_SHIFT` dari `14` ke `13`.
  - Pastikan saat training dan saat alat dipakai, jarak/volume mic mirip.
  - Turunkan threshold sedikit (misal `0.80f`) untuk uji coba.

- **Scream malah sering false positive**
  - Naikkan threshold, misal `0.95f`.
  - Turunkan gain (`MIC_SHIFT` ke `15`).

- **Upload gagal / port tidak muncul**
  - Install driver USB CH340/CP210x sesuai board.
  - Coba `upload_speed = 460800` di `platformio.ini`.
  - Tahan tombol **BOOT** saat mulai upload bila perlu.

---

## 9. Dashboard alarm MQTT

Firmware saat ini mengirim status alarm saat tombol NC GPIO 27 ditekan atau
level audio melewati `ALARM_THRESHOLD`. ID perangkat dibuat otomatis dari MAC
ESP32. Dashboard akan mengenali perangkat tanpa proses pairing; label lokasi
opsional disimpan lokal di SQLite.

### Siapkan dan jalankan

1. Pastikan `include/secrets.h` berisi SSID dan password Wi-Fi. Jika belum ada,
  salin `include/secrets.example.h` menjadi `include/secrets.h`, lalu isi
  konfigurasi Wi-Fi. File `secrets.h` dikecualikan dari file proyek.
2. Upload firmware ke ESP32 dengan PlatformIO. Tombol NC tetap menggunakan
  wiring GPIO 27 ke GND seperti bagian wiring di atas.
3. Dari root project, jalankan dashboard:

  ```bash
  uv run streamlit run dashboard/app.py
  ```

4. Buka URL yang ditampilkan Streamlit, lalu klik **Aktifkan suara alarm**
  satu kali. Dashboard akan menyuarakan alarm saat status perangkat berubah
  menjadi aktif.

Alarm dashboard bersifat **latching**: setelah perangkat melaporkan alarm aktif,
status alarm dan suaranya di dashboard **tetap menyala** walaupun tombol fisik
di rangkaian sudah dilepas atau perangkat melaporkan alarm berhenti. Alarm
dashboard hanya bisa dimatikan lewat tombol **Matikan alarm dashboard** (atau
tombol **Matikan alarm** pada kartu perangkat). Setelah dimatikan, kejadian
alarm berikutnya tetap berbunyi lagi seperti biasa.

Perangkat muncul otomatis setelah terhubung ke Wi-Fi dan mengirim status MQTT.
Isi label, misalnya `Pintu depan`, pada perangkat yang ingin dikenali berdasarkan
lokasi. Label disimpan di `dashboard/alarm_devices.sqlite`.

Perangkat ditampilkan dalam grid kartu. Tombol **Matikan alarm** pada kartu
mematikan alarm perangkat tersebut di dashboard dan, jika perangkat masih
aktif, mengirim perintah silence ke buzzernya. Buzzer modul diredam sampai
tombol fisik dilepas atau alarm mikrofon selesai; dashboard tetap menunjukkan
status **Diredam** selama sumber alarm masih aktif. Log peristiwa tetap berada
di bagian **Aktivitas** di bawah grid. Firmware ESP32 perlu di-upload ulang agar
bisa menerima perintah silence.

Tombol **Unpair** pada kartu menghapus label dan status pasangan modul dari
dashboard. Modul tetap mengirim MQTT dan tetap dipantau sebagai **Belum
dipasangkan**; gunakan **Pasangkan** untuk menghubungkannya kembali. Status
pasangan disimpan lokal di SQLite dan label lama tetap dipertahankan saat
aplikasi melakukan migrasi database.

### Kamera ESP32-CAM

Dashboard bisa menampilkan snapshot kamera saat alarm aktif. Kamera dan modul
tombol **tidak perlu terhubung kabel**; pasangan kamera–modul dibuat di
dashboard dan datanya lewat MQTT.

1. Upload firmware kamera dari folder `camera/` (project PlatformIO terpisah):

   ```bash
   pio run -d camera -t upload
   ```

   Firmware kamera memakai `include/secrets.h` yang sama dengan firmware alarm.
2. Setelah ESP32-CAM terhubung Wi-Fi, ID kamera muncul di bagian **Kamera
   terdeteksi** pada dashboard, formatnya `CAM-XXXXXX`.
3. Pada kartu modul tombol, buka bagian **Kamera**, pilih ID kamera, lalu klik
   **Simpan kamera**.
4. Saat alarm modul tersebut aktif, dashboard otomatis meminta snapshot tiap
   sekitar 2 detik dan menampilkannya dengan border merah, label **ALARM**,
   nama lokasi, dan peringatan. Setelah sumber alarm berhenti, gambar terakhir
   tetap tampil dengan overlay sampai alarm dashboard dimatikan; permintaan
   snapshot melambat menjadi sekitar 10 detik sekali.

Topik MQTT kamera (prefix sama dengan firmware alarm):

| Topik | Isi |
|---|---|
| `<prefix>/camera/<camera_id>/availability` | `online` / `offline` (retained) |
| `<prefix>/camera/<camera_id>/info` | JSON info kamera (retained) |
| `<prefix>/camera/<camera_id>/snapshot` | JPEG mentah (bukan base64) |
| `<prefix>/camera/<camera_id>/command` | `snapshot` dari dashboard |

Catatan:

- Snapshot dikirim sebagai JPEG mentah supaya tidak membengkak ±33% seperti
  base64.
- Resolusi VGA (640×480) dipakai kalau PSRAM terdeteksi; tanpa PSRAM otomatis
  QVGA (320×240).
- Kalau broker publik menolak payload besar, turunkan resolusi atau kualitas
  JPEG di `camera/src/main.cpp`.

### Broker prototipe

Prototipe menggunakan `broker.hivemq.com:1883` tanpa akun atau enkripsi. Status
alarm, ID perangkat, topik MQTT, dan **snapshot kamera** dapat terlihat atau
dipalsukan oleh pengguna lain broker publik. Jangan gunakan broker ini untuk
operasi keamanan nyata atau mengirim informasi pribadi. Untuk penggunaan nyata,
pindah ke broker privat dengan autentikasi dan TLS. Prefix topic firmware,
firmware kamera, dan dashboard harus sama jika diubah dari nilai bawaan.
