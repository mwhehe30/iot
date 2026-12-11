# Materi Video Penjelasan (MD)
## Wiring Hardware & Sensor: Rangkaian ESP32, Sensor, dan Aktuator di Breadboard + Penjelasan Koneksi

> Dokumen ini adalah **naskah materi + panduan visual** untuk membuat **video penjelasan** tentang perakitan rangkaian pada breadboard.  
> Berdasarkan konfigurasi kode di repo (`src/main.cpp`, `src/mqtt_alarm.*`, `include/secrets.h`) untuk **ESP32 DevKit (esp32dev)**.

---

## 0) Informasi singkat (untuk intro video)

- **Judul video (saran):** “Wiring di Breadboard: ESP32 + INMP441 + Buzzer + Tombol (Alarm Suara)”
- **Durasi saran:** 6–10 menit
- **Target board:** **ESP32 DevKit 30/38 pin** (Arduino framework, PlatformIO)
- **Yang dirakit di breadboard (di video):**
  - **Sensor:** INMP441 (mikrofon I2S MEMS)
  - **Aktuator:** buzzer module
  - **Input manual:** tombol **NC (Normally Closed)**
  - **Kendali:** ESP32 DevKit
- **Halaman referensi repo (kalau mau ditampilkan di layar):**
  - `RANGKAIAN-ESP32-KODE.md`
  - `WIRING.md`
  - `src/main.cpp`

---

## 1) Tujuan pembelajaran (baca di video / ditampilkan sebagai slide teks)

Setelah video ini, penonton bisa:
1. Menyebutkan pin ESP32 yang dipakai untuk **I2S mic (INMP441)**, **buzzer**, dan **tombol**.
2. Merakit **wiring di breadboard** dengan benar (termasuk **common ground**).
3. Menjelaskan **kenapa pin tertentu dipakai** dan **aturan penting** (VDD mic **3V3**, L/R ke GND, tombol NC).
4. Melakukan **cek cepat sebelum upload** dan memahami perilaku alarm singkat.

---

## 2) Alat dan bahan (tampilkan di meja / layar)

### Alat
- ESP32 DevKit (esp32dev)
- Breadboard + kabel jumper (male-male minimal)
- (Opsional) kabel jumper male-female jika modul butuh
- (Opsional) multimeter untuk cek sambungan GND/tegangan

### Bahan / modul
- **INMP441** (I2S MEMS microphone)
- **Buzzer module** (lihat catatan jenis di bagian 6)
- **Tombol NC** (Normally Closed), contoh gaya EWIG ZB2-BE102 (sesuai asumsi kode)
- Kabel micro-USB untuk ESP32 (power + upload + serial monitor)

### Catatan penting (sebutkan di video)
- INMP441 **VDD hanya 3V3** (jangan 5V).
- INMP441 **L/R harus ke GND** (tidak boleh mengambang).
- Semua **GND** harus **satu referensi** (ESP32, INMP441, buzzer, tombol).

---

## 3) Ringkasan pin (tabel utama — tampilkan sebagai overlay)

| Fungsi | GPIO ESP32 (kode) | Arah sinyal | Koneksi ke perangkat |
|---|---:|---|---|
| I2S BCLK / SCK | **GPIO26** | ESP32 → Mic | INMP441 **SCK** |
| I2S WS / LRCLK | **GPIO32** | ESP32 → Mic | INMP441 **WS** |
| I2S DATA / SD | **GPIO33** | Mic → ESP32 | INMP441 **SD** |
| Buzzer (LEDC) | **GPIO25** | ESP32 → Buzzer | Buzzer module **I/O** (signal) |
| Tombol darurat | **GPIO27** | Tombol ↔ GND | Tombol NC: kaki A ↔ **GPIO27**, kaki B ↔ **GND** |
| LED status | **GPIO2** | ESP32 onboard | Indikator (tanpa kabel tambahan) |

**Power:**

| Jalur | Tujuan | Hubungkan ke |
|---|---|---|
| Mic power | INMP441 **VDD** | **3V3** ESP32 |
| Mic ground | INMP441 **GND** | **GND** ESP32 |
| Mic channel select | INMP441 **L/R** | **GND** ESP32 |
| Buzzer power | Buzzer **VCC** | **5V / VIN** ESP32 (disarankan) |
| Buzzer ground | Buzzer **GND** | **GND** ESP32 |
| Buzzer signal | Buzzer **I/O** | **GPIO25** ESP32 |

---

## 4) Diagram rangkaian (ASCII) — tampilkan di layar saat menjelaskan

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
  VCC ─────────────►│ 5V / VIN  (atau 3V3*)     │  │
  GND ─────────────►│ GND ───────────────────────┘  │
  I/O ─────────────►│ GPIO25  (LEDC sirene)         │
                    │                              │
  Tombol NC         │                              │
  ─────────         │                              │
  Kaki A ──────────►│ GPIO27                        │
  Kaki B ──────────►│ GND                           │
                    │                              │
                    │  GPIO2 ──► LED onboard (info) │
                    │  USB ────► power + flash      │
                    └──────────────────────────────┘
```

Catatan `*`: gunakan **3V3** ke VCC buzzer hanya jika modul benar-benar mendukung 3.3V; umumnya **5V/VIN** lebih keras.

---

## 5) Penjelasan koneksi per bagian (script voiceover + aksi di kamera)

### 5.1 Ide “layout di breadboard” (jelaskan sambil tunjuk breadboard)
- Letakkan **ESP32 DevKit** menyeberang di tengah breadboard (jika pinout memungkinkan) atau letakkan di samping, lalu tarik kabel jumper ke breadboard.
- Buat **rail GND** di breadboard: sambungkan satu kabel dari **GND ESP32** ke jalur negatif (biru/hitam) breadboard, lalu distribusikan GND ke INMP441, buzzer, dan tombol.
- Buat **rail 3V3** dari **3V3 ESP32** ke jalur positif untuk INMP441.
- Buat jalur **5V/VIN** dari ESP32 ke jalur positif lain untuk **VCC buzzer** (jika menggunakan 5V/VIN).
- Hindari kabel longgar, terutama ke **INMP441** (disarankan sudah disolder header/kabel).

**Kalimat voiceover contoh:**
> “Kita mulai dengan menyiapkan common ground di breadboard: satu kabel dari pin GND ESP32 ke rail GND. Semua modul—mikrofon, buzzer, dan tombol—akan memakai rail GND yang sama agar level sinyal konsisten.”

---

### 5.2 Koneksi INMP441 (sensor mikrofon I2S)
**Aksi di kamera:** tunjuk modul INMP441 lalu pasangkan satu per satu.

1. **VDD → 3V3 ESP32**  
   - Voiceover: “VDD mikrofon masuk ke 3V3 ESP32, jangan ke 5 volt karena bisa merusak modul.”
2. **GND → GND ESP32** (via rail)  
   - Voiceover: “GND mikrofon ke rail ground yang sama.”
3. **L/R → GND**  
   - Voiceover: “Pin L/R wajib ke ground. Ini memilih channel; kalau dibiarkan mengambang data bisa kacau.”
4. **SCK → GPIO26**  
5. **WS → GPIO32**  
6. **SD → GPIO33** (data dari mic ke ESP32)

**Penekanan teknis singkat (boleh cepat):**
- Kode memakai I2S **16 kHz**, frame **32-bit stereo**, lalu memilih channel aktif berdasarkan energi (otomatis). Jadi koneksi fisik harus rapi.

---

### 5.3 Koneksi buzzer module (aktuator)
**Aksi:** tunjuk label pin modul (VCC, I/O, GND) karena beda merek bisa beda urutan.

1. **VCC → 5V/VIN ESP32** (atau 3V3 jika modul 3.3V)  
   - Voiceover: “VCC buzzer ke 5 volt atau VIN untuk suara lebih keras; kalau modul spesifik 3.3 volt, gunakan 3V3 sesuai datasheet/label.”
2. **GND → GND**  
3. **I/O → GPIO25**  
   - Voiceover: “I/O adalah pin sinyal dari ESP32, bukan power. Di kode kita pakai LEDC untuk menghasilkan sirene dua nada.”

**Catatan jenis buzzer (sebutkan agar tidak salah paham):**
- Kode mengharapkan pola nada berubah (sirene **2700 Hz ↔ 4000 Hz** tiap 250 ms). Ini cocok untuk **passive buzzer**.
- Jika hanya terdengar **klik/tik**: kemungkinan **active buzzer**.
- Jika **bunyi terus saat idle**: kemungkinan modul **active-low** atau label pin tertukar—cek lagi VCC/I/O/GND.

---

### 5.4 Koneksi tombol NC (input)
**Aksi:** tunjuk tombol dan dua kabel ke GPIO27 dan GND.

- **Kaki A → GPIO27**
- **Kaki B → GND**
- Tidak perlu resistor eksternal (firmware pakai `INPUT_PULLUP`).

**Jelaskan logika NC (penting, sering membingungkan):**
- **Tidak ditekan (normal):** kontak NC **tertutup** → GPIO27 terhubung ke GND → terbaca **LOW** di kondisi normal (sesuai perilaku kode: alarm dari mic masih bisa berjalan sesuai logika sistem).
- **Ditekan:** kontak **terbuka** → GPIO27 ditarik **HIGH** oleh pull-up internal → kode menganggap **tombol ditekan** (dapat menghentikan alarm / memblokir trigger mic sesuai implementasi di `src/main.cpp`).

**Voiceover contoh:**
> “Tombol ini tipe NC. Saat tidak ditekan, kontaknya tertutup ke ground. Saat ditekan, kontak terbuka dan pin ditarik ke 3V3 oleh pull-up internal ESP32. Jadi logikanya kebalikan dari tombol biasa NO.”

**Jika tombol NO:**
- Sebutkan: “Jika tombol Anda tipe NO biasa, logikanya terbalik; kode perlu diubah (misalnya invert atau ganti mode pull).”

---

### 5.5 Ringkasan common ground (tutup bagian koneksi)
- Tunjukkan semua jalur hitam/ground menuju satu rail yang sama.
- Voiceover: “Sebelum nyala, pastikan semua GND terhubung satu sama lain: ESP32, INMP441, buzzer, dan tombol.”

---

## 6) Urutan perakitan di breadboard (langkah demi langkah untuk video)

1. **Matikan / lepas USB** ESP32 saat merakit kabel (aman).
2. Pasang ESP32 di posisi nyaman (jangan menekan pin).
3. Buat rail **GND** di breadboard → sambung ke **GND ESP32**.
4. Buat rail **3V3** → sambung ke **3V3 ESP32** (untuk INMP441).
5. (Opsional) rail **5V/VIN** → sambung dari ESP32 untuk buzzer.
6. Pasang kabel INMP441: **VDD,GND,L/R,SCK,WS,SD** sesuai tabel.
7. Pasang buzzer: **VCC,GND,I/O** sesuai tabel.
8. Pasang tombol NC: **GPIO27 ↔ GND** (dua kaki).
9. **Cek visual**: tidak ada kabel tertukar (terutama VDD mic jangan ke 5V), L/R ke GND.
10. Sambungkan USB ke ESP32 → lanjut cek software/monitor serial.

---

## 7) Cek cepat sebelum upload / test (checklist tampil di layar)

- [ ] INMP441 sudah **disolder** (tidak hanya ditusuk jumper longgar)
- [ ] **VDD mic = 3V3**, bukan 5V
- [ ] **L/R mic = GND**
- [ ] **SCK→GPIO26, WS→GPIO32, SD→GPIO33** benar
- [ ] Buzzer: **GND** ke GND, **I/O→GPIO25**, **VCC** ke 5V/VIN (atau 3V3 sesuai modul)
- [ ] Tombol NC: **GPIO27 ↔ GND**
- [ ] **Semua GND common**
- [ ] File `include/secrets.h` terisi (WiFi/MQTT) jika fitur MQTT dipakai
- [ ] Upload: `pio run -t upload`  
- [ ] Monitor serial: `pio device monitor` (115200)

**Perilaku singkat yang bisa diuji (sebutkan di video):**
- Deteksi kata “tolong” (model Edge Impulse) dapat memicu alarm ~5 detik (sesuai kode).
- Tombol ditekan → alarm berhenti/terkendali sesuai logika; saat dilepas ada cooldown singkat.
- Saat alarm bunyi, proses inference mic di-pause agar tidak salah deteksi dari suara buzzer.

---

## 8) Troubleshooting singkat (tabel/narasi)

| Gejala | Kemungkinan penyebab | Aksi cepat |
|---|---|---|
| Mic tidak terbaca / data nol | INMP441 longgar, L/R tidak ke GND, pin salah, VDD bukan 3V3 | Periksa soldering, pastikan L/R ke GND, cek SCK/WS/SD, pastikan VDD 3V3 |
| Buzzer tidak bunyi | Salah label pin, VCC kurang, modul passive vs active beda | Cek VCC/GND/I/O, coba 5V/VIN, pastikan modul passive untuk sirene nada |
| Buzzer bunyi terus saat idle | Modul active-low atau wiring terbalik | Verifikasi label pin modul dan logika drive |
| Tombol terasa “kebalik” | Tombol tipe **NO** bukan NC | Sesuaikan ekspektasi atau ubah firmware |
| WiFi/MQTT gagal | Bukan masalah wiring pin ini | Cek `secrets.h`, sinyal WiFi, broker |

---

## 9) Naskah voiceover (contoh urutan bicara) — copy-paste ke teleprompter

**Scene 1 (0:00–0:30) — Pembuka**
> “Halo. Di video ini kita akan membuat wiring hardware dan sensor di breadboard untuk project alarm suara berbasis ESP32. Kita pakai ESP32 DevKit, mikrofon INMP441, buzzer module, dan tombol darurat tipe NC. Saya akan tunjukkan rangkaian, jelaskan setiap koneksi, lalu kasih checklist sebelum diuji.”

**Scene 2 (0:30–1:30) — Daftar komponen + aturan penting**
> “Komponen utamanya: ESP32 DevKit, INMP441, buzzer module, dan tombol NC dua kaki. Aturan paling penting: INMP441 VDD hanya 3V3, jangan 5 volt. Pin L/R harus ke ground. Dan semua ground harus satu, yaitu common ground antara ESP32, mikrofon, buzzer, dan tombol.”

**Scene 3 (1:30–3:30) — Koneksi INMP441**
> “Mulai dari mikrofon. VDD ke 3V3 ESP32. GND ke rail ground. L/R ke ground. SCK ke GPIO26. WS ke GPIO32. SD ke GPIO33, ini data dari mikrofon ke ESP32. Kode memakai I2S 16 kiloHertz stereo 32 bit, lalu memilih channel yang aktif secara otomatis. Karena itu sambungan harus rapat; kalau longgar biasanya data terbaca nol.”

**Scene 4 (3:30–5:00) — Koneksi buzzer**
> “Lanjut buzzer. VCC ke 5 volt atau VIN untuk suara lebih keras, kecuali modul Anda memang 3.3 volt. GND ke ground. I/O ke GPIO25, ini sinyal dari ESP32. Di firmware, buzzer dikendalikan dengan LEDC menghasilkan sirene dua nada sekitar 2700 dan 4000 Hertz berganti setiap 250 milidetik, jadi cocok untuk passive buzzer. Kalau hanya klik-tik, bisa jadi active buzzer. Kalau bunyi terus saat diam, cek label pin dan kemungkinan modul active-low.”

**Scene 5 (5:00–6:30) — Koneksi tombol NC**
> “Tombol ini tipe NC, Normally Closed. Kaki satu ke GPIO27, kaki dua ke ground. ESP32 memakai pull-up internal, jadi tidak perlu resistor tambahan. Saat tombol tidak ditekan, kontak tertutup ke ground, pin terbaca logika sesuai kondisi normal sistem. Saat tombol ditekan, kontak terbuka dan pin ditarik ke 3V3, lalu kode menganggap tombol ditekan dan bisa menghentikan alarm sesuai logika program. Jika tombol Anda tipe NO biasa, logikanya kebalik dan perlu penyesuaian kode.”

**Scene 6 (6:30–8:00) — Layout breadboard + cek akhir**
> “Di breadboard, buat rail ground dari GND ESP32, lalu sebarkan ke semua modul. Buat rail 3V3 untuk mikrofon dan rail 5 volt atau VIN untuk buzzer jika dipakai. Rakit satu per satu, lalu cek visual: jangan sampai VDD mikrofon ke 5 volt, L/R ke ground, dan semua ground terhubung. Setelah itu sambungkan USB, upload firmware, buka serial monitor di 115200, lalu uji deteksi suara dan tombol.”

**Scene 7 (8:00–9:00) — Penutup**
> “Itu tadi wiring lengkap di breadboard untuk ESP32, INMP441, buzzer, dan tombol NC. Pastikan ikuti tabel pin dan checklist, karena kesalahan paling sering ada di tegangan mikrofon, pin L/R, dan common ground. Terima kasih.”

---

## 10) Saran pengambilan gambar (shot list)

1. **Wide shot** meja kerja + semua komponen.
2. **Close-up** ESP32: tunjuk pin 3V3, GND, GPIO25,GPIO26,GPIO27,GPIO32,GPIO33.
3. **Close-up** INMP441: tunjuk label VDD/GND/L/R/SCK/WS/SD (jika ada).
4. **Screen recording** atau overlay diagram ASCII saat menjelaskan tabel pin.
5. **Time-lapse / step-by-step** pemasangan kabel di breadboard.
6. **Close-up** tombol NC: tunjuk dua kaki ke GPIO27 dan GND.
7. **Hasil akhir** rangkaian rapi + LED/serial monitor singkat (opsional).

---

## 11) Referensi file di repo (untuk ditampilkan di video/description)

- `RANGKAIAN-ESP32-KODE.md` — rangkaian detail sesuai kode
- `WIRING.md` — panduan wiring ringkas
- `src/main.cpp` — definisi pin dan logika alarm
- `include/secrets.h` — WiFi/MQTT (jika dipakai)

---

*Selesai. File ini bisa langsung dipakai sebagai script materi dan naskah video penjelasan.*