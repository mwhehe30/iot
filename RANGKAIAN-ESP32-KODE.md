# Rangkaian ESP32 (dari kode project ini) — Jelas & Tidak Ambigu

Dokumen ini merangkum **rangkaian fisik** yang sesuai **100% dengan kode saat ini** di repo (`src/main.cpp`, `src/mqtt_alarm.*`, `include/secrets.h`, `platformio.ini`).  
**Target board:** ESP32 DevKit (module `esp32dev`, PlatformIO, Arduino framework).

> **Penting:** Ini rangkaian untuk **ESP32 DevKit** (bukan ESP32-CAM). Folder `camera/` adalah project terpisah.

---

## 1) Ringkasan cepat (pin yang dipakai)

| Fungsi | GPIO ESP32 (kode) | Arah sinyal | Perangkat / terminal |
|---|---|---:|---|
| I2S BCLK (bit clock) | **GPIO26** | ESP32 → mic | INMP441 **SCK** |
| I2S WS (LRCLK/word select) | **GPIO32** | ESP32 → mic | INMP441 **WS** |
| I2S DATA (serial data) | **GPIO33** | Mic → ESP32 | INMP441 **SD** |
| Buzzer aktif/drive (LEDC) | **GPIO25** | ESP32 → buzzer | Buzzer module **I/O** (signal) |
| Tombol darurat | **GPIO27** | Tombol → ESP32 (ke GND saat tertutup) | Tombol **NC**: kaki A ↔ GPIO27, kaki B ↔ **GND** |
| LED status onboard | **GPIO2** | ESP32 → LED onboard | (bawaan DevKit, tidak dirakit ulang) |

**Power utama (wajib benar):**

| Jalur | Hubungkan ke | Larangan / catatan |
|---|---|---|
| INMP441 **VDD** | **3V3** ESP32 | **JANGAN ke 5V** |
| INMP441 **GND** | **GND** ESP32 | sama ground dengan semua modul |
| INMP441 **L/R** | **GND** ESP32 | **wajib** ke GND (jangan mengambang). Firmware memilih channel aktif otomatis, tapi pin ini tidak boleh float |
| Buzzer module **VCC** | **5V / VIN** ESP32 (disarankan) | Bisa **3V3** hanya jika modul spesifiknya memang 3.3V (biasanya lebih pelan). Jika ragu, ikuti label modul |
| Buzzer module **GND** | **GND** ESP32 | |
| Buzzer module **I/O** | **GPIO25** | Ini pin sinyal dari ESP32 (bukan power) |
| Tombol NC | **GPIO27 ↔ GND** | Dua kaki saja (lihat bagian tombol) |

> **Aturan emas:** semua **GND** (ESP32, INMP441, buzzer, tombol) harus **satu titik referensi** (common ground).

---

## 2) Part list minimal (sesuai kode)

1. ESP32 DevKit (mis. 30/38-pin, `esp32dev`).
2. Mikrofon **INMP441** (I2S MEMS).
3. **Buzzer module** (lihat catatan jenis di bawah).
4. Tombol **NC (Normally Closed)**, contoh gaya seperti EWIG ZB2-BE102 (logika di kode: **tidak ditekan = tertutup → alarm**, **ditekan = terbuka → stop**).
5. Kabel jumper / titik sambung yang rapi (disolder pada INMP441 sangat disarankan).

---

## 3) Koneksi INMP441 → ESP32 DevKit (detail, tidak ambigu)

| INMP441 | ESP32 DevKit | Catatan |
|---|---|---|
| **VDD** | **3V3** | Tegangan mic **3.3V** |
| **GND** | **GND** | |
| **L/R** | **GND** | Pilih channel kiri secara fisik; **tidak boleh dibiarkan terbang** |
| **SCK** | **GPIO26** | I2S bit clock (`PIN_I2S_BCLK`) |
| **WS** | **GPIO32** | I2S word select/LRCLK (`PIN_I2S_WS`) |
| **SD** | **GPIO33** | I2S data ke ESP32 (`PIN_I2S_DIN`) |

Catatan implementasi (dari `src/main.cpp`):
- I2S: `I2S_MODE_STD`, sample rate **16000 Hz**, **32-bit** frame, **stereo** (kode membaca kedua channel lalu memilih channel aktif berdasarkan energi).
- Jika mic hanya “menempel/jumper longgar”, data sering **0/invalid** → cek soldering & koneksi.

---

## 4) Koneksi Buzzer module → ESP32 DevKit (detail)

| Buzzer module | ESP32 DevKit | Catatan |
|---|---|---|
| **VCC** | **5V** atau **VIN** (utama) | Lebih keras. Gunakan **3V3** hanya jika modul dinyatakan 3.3V saja |
| **GND** | **GND** | |
| **I/O** (signal) | **GPIO25** | Output PWM/LEDC dari ESP32 (`PIN_BUZZER`) |

Perilaku firmware (`src/main.cpp`):
- Menggunakan `ledcAttach` + `ledcWriteTone` (nada), pola sirene **2700 Hz ↔ 4000 Hz** berganti tiap **250 ms** saat alarm/bunyi aktif.
- Cocok untuk **passive buzzer** (bisa menghasilkan nada berubah-ubah).
- Jika buzzer hanya **“klik/tik”** terus tanpa nada naik-turun khas sirene: kemungkinan **active buzzer** → perilaku beda dari asumsi kode; perlu ubah firmware (drive ON/OFF) jika terjadi.
- Jika saat **idle malah bunyi terus**: kemungkinan modul **active-low** atau wiring salah label pin → verifikasi label **VCC/I/O/GND** di PCB modul.

---

## 5) Koneksi Tombol NC → ESP32 DevKit (detail, tidak ambigu)

Konfigurasi kode:
- `pinMode(PIN_BUTTON, INPUT_PULLUP);` → GPIO27 memakai **pull-up internal**.
- Logika dibaca: **tekan = `digitalRead(PIN_BUTTON) == HIGH`** di kode (`updateButton`).  
  Artinya state **“tertekan” (pressed)** terjadi saat pin **HIGH**.

**Jenis tombol yang diasumsikan: NC (Normally Closed)** seperti contoh EWIG ZB2-BE102:

| Kondisi | Kontak internal | Tegangan efektif di GPIO27 | Arti di sistem |
|---|---|---|---|
| **Tidak ditekan** (normal) | **Tertutup** (NC menyambung ke jalur GND) | **LOW** (tersambung ke GND melalui kontak) | **Alarm boleh aktif** dari mic / kondisi lain sesuai kode |
| **Ditekan** | **Terbuka** (NC terputus) | **HIGH** (ditarik pull-up internal ke 3V3) | Dianggap **tombol ditekan** → di kode: memblok trigger mic sesaat dan **menghentikan alarm** (termasuk alarm dari mic) saat dilepas ada cooldown 1 detik |

**Cara pasang (wajib jelas):**
- **Kaki 1 tombol** → **GPIO27**
- **Kaki 2 tombol** → **GND**
- Tidak perlu resistor eksternal (sudah `INPUT_PULLUP`).
- Jika kabel panjang/berisik, pastikan sambungan mekanis kuat (kontak NC stabil saat tidak ditekan).

**Jika tombol Anda tipe NO (Normally Open) biasa:**
- Logika akan **terbalik** (diam = HIGH, ditekan = LOW) → tidak sesuai kode. Beri tahu untuk menyesuaikan firmware (`INPUT_PULLDOWN` atau invert logika). Dokumen ini mengasumsikan **NC** seperti di atas.

---

## 6) LED status (informasi)

- **GPIO2** (`PIN_STATUS_LED`), output.  
- Berkedip pola tertentu saat idle/alarm sesuai `serviceSystem()` di kode (indikasi visual). Tidak butuh komponen eksternal jika memakai LED onboard DevKit.

---

## 7) Diagram koneksi (ASCII, satu sumber kebenaran)

```text
                         ESP32 DevKit (esp32dev)
                    ┌──────────────────────────────┐
                    │                              │
  INMP441           │                              │
  ─────────         │                              │
  VDD ─────────────►│ 3V3                          │
  GND ─────────────►│ GND ◄──────────────────────┐  │
  L/R ─────────────►│ GND (WAJIB, jangan float) │  │
  SCK ─────────────►│ GPIO26  (I2S BCLK)        │  │
  WS  ─────────────►│ GPIO32  (I2S WS/LRCLK)    │  │
  SD  ─────────────►│ GPIO33  (I2S SD, mic→ESP) │  │
                    │                              │  │
  Buzzer module     │                              │  │
  ─────────────     │                              │  │
  VCC ─────────────►│ 5V / VIN  (atau 3V3* )   │  │
  GND ─────────────►│ GND ───────────────────────┘  │
  I/O ─────────────►│ GPIO25  (LEDC sirene)         │
                    │                              │
  Tombol NC         │                              │
  ─────────         │                              │
  Kaki A ──────────►│ GPIO27                        │
  Kaki B ──────────►│ GND                           │
                    │                              │
                    │  GPIO2 ──► LED onboard (info) │
                    │  USB ────► power+flash monitor│
                    └──────────────────────────────┘

  * Hanya jika modul buzzer memang mendukung 3.3V; jika tidak, pakai 5V/VIN.
```

**Catatan jalur suara/alarm (software, bukan kabel):** alarm bisa nyala dari **deteksi kata “tolong” (model Edge Impulse, label model `scream` dipetakan ke kata `tolong`)** atau dari **tombol**. MQTT dipakai untuk status/komando (lihat `include/secrets.h`), tidak menambah pin.

---

## 8) Ringkasan nilai penting di kode (biar tidak salah harap)

- `PIN_I2S_BCLK=26`, `PIN_I2S_WS=32`, `PIN_I2S_DIN=33`
- `PIN_BUZZER=25`, `PIN_BUTTON=27`, `PIN_STATUS_LED=2`
- Threshold deteksi: `TOLONG_THRESHOLD=0.40` (label model target `scream`)
- Durasi alarm otomatis dari mic: **5000 ms** (`ALARM_DURATION`)
- Tombol: **NC**, `INPUT_PULLUP`, debounce **30 ms**; saat **dilepas** alarm langsung dimatikan + blok trigger mic **1 detik**

---

## 9) Checklist sebelum upload / uji

- [ ] INMP441 sudah **disolder** (bukan ditusuk jumper longgar).
- [ ] **VDD mic = 3V3**, **bukan 5V**.
- [ ] **L/R mic = GND** (tidak mengambang).
- [ ] SCK→GPIO26, WS→GPIO32, SD→GPIO33 terpasang benar.
- [ ] Buzzer: **GND** ke GND, **I/O** ke GPIO25, **VCC** ke 5V/VIN (atau 3V3 sesuai modul).
- [ ] Tombol NC: **GPIO27 ↔ GND** (dua kaki).
- [ ] **Semua GND common**.
- [ ] `include/secrets.h` berisi WiFi/MQTT yang valid (jika pakai fitur MQTT).
- [ ] Build/upload contoh: `pio run -t upload`, monitor `pio device monitor` (115200).

---

## 10) Troubleshooting singkat (berdasarkan gejala)

- **Mic tidak terbaca / selalu diam:** cek solder INMP441, pastikan L/R ke GND, cek urutan SCK/WS/SD, pastikan VDD 3V3.
- **Alarm tidak bunyi:** cek VCC/I/O/GND buzzer, pastikan modul passive jika mengharap nada berubah; coba beda supply 5V/VIN.
- **Tombol seolah “kebalik”:** kemungkinan tombol Anda **NO**, bukan NC → perlu ubah logika firmware.
- **WiFi/MQTT tidak jalan:** bukan masalah rangkaian pin audio/tombol; cek `secrets.h`, sinyal WiFi, dan broker.