# BAHAN LAPORAN STAGE 3 — SafeSchool AIoT (400 Bad Habit)

> **Fungsi dokumen ini:** sumber fakta (source of truth) untuk menyusun laporan
> Stage 3 SIC Batch 8. Isinya diambil dari kode dan dokumen yang benar-benar ada
> di repo ini, bukan karangan. Bagian yang datanya belum tersedia ditandai
> **`[ISI: ...]`** dan **tidak boleh diisi dengan tebakan**.
>
> **Basis kode yang diverifikasi:** `src/main.cpp`, `src/mqtt_alarm.cpp`,
> `src/mqtt_alarm.h`, `camera/src/main.cpp`, `dashboard/app.py`,
> `lib/tes_inferencing` (Edge Impulse deploy v25), `platformio.ini`,
> `camera/platformio.ini`, `README.md`, `SCRIPT-VIDEO-DEMO-STAGE3.md`.
>
> **Dokumen rujukan:** PDF 1 = *Study Case Guideline Stage 3 "AI: Crafting
> Thoughts for Machines"*; PDF 2 = *Laporan Study Case Stage 2 SafeSchool AIoT*.

---

## 0. Ringkasan satu paragraf (dipakai untuk abstrak/cover)

SafeSchool AIoT adalah sistem peringatan dini kejadian darurat di lingkungan
sekolah. Pada Stage 2, tim membuat prototipe tombol darurat di Wokwi yang
mengirim notifikasi lokasi lewat MQTT ke dashboard guru piket. Pada Stage 3,
sistem dikembangkan menjadi perangkat fisik berbasis ESP32 yang tidak lagi
bergantung pada tombol saja: mikrofon I2S INMP441 merekam audio, model TinyML
hasil training Edge Impulse (3 kelas: `background`, `badword`, `help`)
dijalankan **langsung di dalam ESP32**, dan alarm lokal berupa buzzer sirene
serta LED status aktif otomatis ketika model mendeteksi kata kasar atau
teriakan minta tolong. Status alarm, sumber pemicu, dan status peredaman
dikirim ke dashboard Streamlit lewat MQTT, dan dashboard menampilkan kamera
ESP32-CAM sebagai verifikasi visual. Tombol darurat fisik tetap dipertahankan
sebagai jalur manual. Dengan demikian alur **sensor → dataset → model →
prediksi → aktuator → dashboard** berjalan penuh dan dapat diuji.

---

## 1. Latar belakang masalah

Bagian ini **melanjutkan Bab 1 Laporan Stage 2** dan tidak boleh bertentangan
angkanya.

Fakta yang dipakai (sama dengan Stage 2, jangan diubah):

- PISA 2018: **41,1%** siswa Indonesia pernah mengalami perundungan.
- Indonesia berada di **peringkat kelima dari 78 negara** untuk persentase
  siswa korban perundungan (Jayani, 2019).
- Kecelakaan di sekolah (terjatuh, cedera saat jam istirahat) juga perlu
  ditangani cepat.
- Korban/saksi sering tidak langsung melapor karena takut atau malu.
- Kejadian sering terjadi di area yang jarang dijangkau guru (koridor sepi,
  belakang gedung).
- CCTV baru diperiksa **setelah** kejadian selesai.
- Guru piket tidak selalu berada dekat lokasi kejadian.

Kesimpulan kebutuhan (dari Stage 2): siswa perlu memanggil bantuan dengan
**satu tindakan**, dan guru perlu **langsung tahu lokasinya**.

**Celah yang diselesaikan Stage 3 (inti argumen "kenapa lanjut"):**

1. Tombol hanya bisa ditekan kalau korban/saksi **masih mampu dan berani**
   mendekat. Saat panik, diancam, atau terjatuh, tombol bisa tidak terjangkau.
2. Tombol tunggal tidak memberi informasi **jenis** kejadian. Guru tidak tahu
   apakah yang terjadi perundungan verbal, teriakan minta tolong, atau suara
   lain.
3. Sistem Stage 2 belum punya **verifikasi visual** di lokasi.
4. Stage 2 masih simulasi Wokwi, belum perangkat fisik dan belum ada AI.

Maka Stage 3 menambahkan **deteksi otomatis berbasis Edge AI audio** (tetap
dengan tombol sebagai jalur manual) dan **kamera** sebagai konteks tambahan
bagi guru. Hasil AI tetap diperlakukan sebagai **indikasi**, bukan keputusan
akhir.

---

## 2. Tujuan proyek (Stage 3)

Tujuan yang bisa dipertanggungjawabkan dari implementasi nyata:

1. Membangun perangkat fisik ESP32 yang membaca audio dari mikrofon I2S
   INMP441 dan tombol darurat NC, lalu menjalankan inferensi TinyML di
   perangkat (tanpa laptop).
2. Melatih model klasifikasi audio 3 kelas (`background`, `badword`, `help`)
   di Edge Impulse dari rekaman suara nyata, mengekspor ke TensorFlow Lite
   Int8, dan memasangnya sebagai library Arduino di ESP32.
3. Memicu alarm lokal (buzzer sirene + LED status) hanya jika model
   mengonfirmasi deteksi **2 kali dengan label sama dalam 5 detik**, agar
   suara sesaat tidak memicu false alarm.
4. Mengirim status alarm, sumber pemicu (`mic (help)`, `mic (badword)`,
   `mic (help/badword)`, atau `button`), dan status peredaman ke dashboard
   lewat MQTT.
5. Menyediakan dashboard Streamlit untuk memantau perangkat, menerima alarm
   secara *latching*, membunyikan sirine di komputer guru, menampilkan kamera
   ESP32-CAM saat alarm aktif, dan mengirim perintah `silence` balik ke
   perangkat.
6. Menguji sistem pada skenario normal, deteksi suara, tombol, peredaman,
   kamera, dan pemutusan jaringan, lalu mendokumentasikan hasilnya.
7. **(Opsional, belum diterapkan)** Menambahkan AI Assistant berbasis LLM untuk
   menjelaskan prediksi dan memberi rekomendasi. Status saat ini: **belum ada
   di kode**, hanya direncanakan.

Indikator keberhasilan yang terukur:

- Alarm lokal aktif < `[ISI: hasil ukur latensi, mis. ... detik]` setelah
  deteksi valid.
- Dashboard menampilkan status alarm dan sumber pemicu dalam
  `[ISI: hasil ukur, mis. ... detik]`.
- Model mencapai accuracy `[ISI: ...]` pada data uji.
- Tidak ada false alarm saat kondisi `background` diuji
  `[ISI: durasi uji negatif]`.

---

## 3. Perubahan dari Stage 2 ke Stage 3

Tabel ini penting untuk menunjukkan kesinambungan, bukan proyek baru.

| Aspek | Stage 2 (Wokwi) | Stage 3 (perangkat fisik) |
|---|---|---|
| Platform | Simulasi Wokwi | ESP32 DevKit fisik + breadboard |
| Pemicu | Tombol darurat saja | Tombol NC **+ Edge AI audio 3 kelas** |
| Sensor | Pushbutton | INMP441 (I2S) + tombol NC |
| AI | Belum ada | Edge Impulse TinyML (TFLite Int8) di ESP32 |
| Kamera | Belum ada | ESP32-CAM (stream MJPEG + snapshot) |
| Broker MQTT | `broker.hivemq.com:1883`, topik `safeschool/dhanis/...` | `broker.hivemq.com:1883`, topik `pb-a8d2f6c4917e/alarm/v1/<ID>/...` |
| Dashboard | Flask + paho-mqtt, riwayat JSON | Streamlit + paho-mqtt, SQLite, multi-perangkat, kamera |
| Output lokal | Buzzer + LED merah/hijau | Buzzer sirene 2 nada + LED status onboard |
| Identitas perangkat | 1 titik (DAB/Ruang AB) | ID otomatis dari MAC ESP32, label lokasi di dashboard |
| Pengujian | 5 skenario PASS (TC-1..TC-5) | `[ISI: jumlah skenario Stage 3]` |

Catatan: topik MQTT Stage 2 dan Stage 3 **berbeda**. Jangan menuliskan topik
Stage 2 sebagai topik sistem final.

---

## 4. Komponen yang digunakan

### 4.1 Hardware

| No | Komponen | Qty | Fungsi | Alasan pemilihan |
|---|---|---:|---|---|
| 1 | ESP32 DevKit V1 (`esp32dev`) | 1 | Pengendali utama + inferensi Edge AI + WiFi | WiFi bawaan, RAM cukup untuk TFLite Int8, didukung PlatformIO/Arduino |
| 2 | Mikrofon I2S INMP441 | 1 | Sensor audio 16 kHz | Output digital I2S, tidak perlu ADC eksternal, kualitas lebih stabil daripada mic analog |
| 3 | Buzzer module 3 pin | 1 | Alarm suara lokal | Berbunyi tanpa internet; pola sirene 2 nada lebih menonjol daripada nada tunggal |
| 4 | Tombol NC (Normally Closed), mis. EWIG ZB2-BE102 | 1 | Jalur manual | Kontak tertutup saat idle sehingga kabel putus terbaca sebagai kondisi alarm (fail-safe) |
| 5 | LED onboard ESP32 (GPIO2) | 1 | Indikator status | Tanpa komponen tambahan |
| 6 | ESP32-CAM AI-Thinker | 1 | Verifikasi visual | Modul kamera + WiFi dalam satu board, tidak perlu kabel data ke unit tombol |
| 7 | Breadboard + kabel jumper | 1 set | Perakitan | Prototipe cepat, mudah diubah |
| 8 | Kabel USB + laptop | 1 set | Daya, upload, Serial Monitor, menjalankan dashboard | — |
| 9 | Jaringan WiFi + broker publik HiveMQ | 1 | Transport MQTT | Publik, tanpa akun, cukup untuk prototipe |

### 4.2 Software

| Perangkat lunak | Versi/konfigurasi | Fungsi |
|---|---|---|
| PlatformIO + framework Arduino | `platform = espressif32`, board `esp32dev` | Build & upload firmware |
| PubSubClient | `^2.8` | Klien MQTT firmware |
| `ESP_I2S` (ESP32 Arduino core) | — | Membaca INMP441 stereo 32-bit |
| Edge Impulse SDK | project `tes`, deploy **v25** | Inferensi TinyML di perangkat |
| `esp32-camera` | `^2.0.4` | Kamera ESP32-CAM |
| Python + Streamlit + paho-mqtt + SQLite | `uv` | Dashboard |
| Edge Impulse Studio | — | Dataset, training, evaluasi, ekspor library |
| Wokwi | — | Prototipe Stage 2 (dipakai sebagai rujukan) |

Catatan biaya: seluruh komponen di atas adalah kit yang disediakan/dimiliki tim.
Biaya tools tambahan **Rp0** (batas guideline: Rp1.000.000).

---

## 5. Dataset & labeling (wajib, khusus Stage 3)

### 5.1 Sumber dan cara pengambilan data

- Data berupa **rekaman suara nyata** dari mikrofon, **bukan data dummy**.
- Format: mono, **16.000 Hz**, panjang per sampel **1 detik** (16.000 sample),
  sesuai window model.
- Pengambilan dilakukan di lingkungan sekolah/kamar dengan variasi jarak dan
  volume. `[ISI: jelaskan alat perekam yang dipakai — INMP441 langsung, HP,
  atau upload ke Edge Impulse; sebutkan berapa sesi perekaman dan lokasinya]`
- Data diunggah ke Edge Impulse Studio, dibersihkan (buang rekaman rusak/
  clipping), diberi label, lalu dibagi menjadi data training dan testing.

### 5.2 Kelas/label

| Label | Definisi operasional | Contoh isi |
|---|---|---|
| `background` | Suara latar normal, bukan panggilan bantuan dan bukan kata kasar | percakapan biasa, langkah kaki, kursi, kelas kosong |
| `help` | Teriakan/panggilan minta tolong | "tolong", "help", teriakan panik |
| `badword` | Kata kasar/ancaman yang sering muncul saat perundungan | `[ISI: daftar kata yang direkam — cukup kategori, jangan tulis kata kasar lengkap di laporan jika tidak perlu]` |

Jumlah kelas = **3** (memenuhi syarat minimal 3 label).

### 5.3 Jumlah data

| Kelas | Sampel training | Sampel testing | Total |
|---|---:|---:|---:|
| `background` | `[ISI]` | `[ISI]` | `[ISI]` |
| `badword` | `[ISI]` | `[ISI]` | `[ISI]` |
| `help` | `[ISI]` | `[ISI]` | `[ISI]` |
| **Total** | `[ISI]` | `[ISI]` | `[ISI]` |

Syarat guideline: **minimal 150 baris data**. Untuk data audio, satu baris =
satu segmen 1 detik. Pastikan total pada tabel di atas **≥150** dan tulis
angka aslinya dari Edge Impulse (menu *Data acquisition* / *Dashboard*).

### 5.4 Tahapan pengolahan data

Tulis sebagai alur: **Collect → Clean → Label → Split → Train/Test →
Modeling → Evaluation**. Jelaskan singkat apa yang dilakukan pada tiap tahap,
termasuk:

- Pembersihan: membuang rekaman yang terlalu pelan, clipping, atau berisi
  suara lain yang dominan.
- Augmentasi: `[ISI: apakah memakai augmentation Edge Impulse — mis. noise,
  time shift, gain — dan berapa persen]`
- Pembagian data: `[ISI: persentase train/test, mis. 80/20]`
- Catatan: dataset audio **tidak disimpan di repo**; bukti berupa tangkapan
  layar Edge Impulse. Sebutkan ini secara jujur di laporan.

### 5.5 Contoh dataset

Tampilkan **satu tabel kecil** berisi metadata segmen (bukan waveform), mis.:

| File | Kelas | Durasi | Sample rate | Catatan |
|---|---|---:|---:|---|
| `[ISI]` | `background` | 1,0 s | 16 kHz | ruang kelas |
| `[ISI]` | `help` | 1,0 s | 16 kHz | jarak 30 cm |
| `[ISI]` | `badword` | 1,0 s | 16 kHz | jarak 50 cm |

Lalu tempel satu tangkapan layar *Data acquisition* Edge Impulse sebagai
**Gambar**. Jangan mengarang nama file.

---

## 6. Skema rangkaian

### 6.1 Tabel koneksi (dari kode, jangan diubah)

| Dari ESP32 | Ke komponen | Keterangan |
|---|---|---|
| 3V3 | INMP441 VDD | **Wajib 3,3 V**, jangan 5 V |
| GND | INMP441 GND | Ground bersama |
| GND | INMP441 L/R | Memilih channel kiri; **tidak boleh mengambang** |
| GPIO26 | INMP441 SCK | I2S bit clock (BCLK) |
| GPIO32 | INMP441 WS | I2S word select (LRCLK) |
| GPIO33 | INMP441 SD | Data audio mic → ESP32 |
| GPIO25 | Buzzer I/O | Sinyal sirene (LEDC/PWM) |
| 5V/VIN | Buzzer VCC | 3V3 hanya jika modul mendukung |
| GND | Buzzer GND | Ground bersama |
| GPIO27 | Tombol NC kaki A | `INPUT_PULLUP` |
| GND | Tombol NC kaki B | — |
| GPIO2 | LED onboard | Indikator status |

### 6.2 Logika tombol NC (penting, sering salah tulis)

- Tombol **NC**: saat **tidak ditekan**, kontak tertutup ke GND → pin terbaca
  **LOW**. Saat **ditekan**, kontak terbuka → pin terbaca **HIGH**.
- Debounce **30 ms**.
- Konsekuensi desain: kabel tombol putus juga terbaca HIGH. `[ISI: konfirmasi
  apakah perilaku ini disengaja sebagai fail-safe, lalu jelaskan di laporan]`

### 6.3 Gambar yang harus ada

1. Foto wiring nyata di breadboard (tampak semua modul).
2. Sketsa/diagram rangkaian (boleh Fritzing atau diagram blok berlabel pin).
3. Foto unit ESP32-CAM terpisah.

Semua gambar diberi caption **"Gambar N. ..."** dan dirujuk di teks
("perhatikan Gambar 3").

---

## 7. Alur sistem (sensor → dataset → model → prediksi → output)

### 7.1 Diagram alur (teks, bisa dijadikan gambar)

```text
[INMP441 16 kHz]        [Tombol NC GPIO27]
        |                       |
        v                       |
[I2S stereo 32-bit, 256 frame per baca]
        |
[Filter DC + pilih channel L/R otomatis]
        |
[Slice 250 ms x 4 = window 1 detik]
        |
[Gerbang kualitas sinyal]
  - peak >= 32000  -> clipping, tolak
  - >50% sample nol -> audio rusak, tolak
  - peak window < 30 -> sinyal lemah, lewati inferensi
        |
[Edge Impulse: MFCC + TFLite Int8 di ESP32]
  kelas: background | badword | help
        |
[Aturan keputusan]
  - skor help/badword >= 0,40
  - label sama, 2x dalam 5 detik
        |
        +----------------------------+
        v                            v
[Output lokal]                 [MQTT]
 Buzzer sirene 5 detik          state / availability / command
 LED GPIO2                      ke broker publik
        |                            |
        |                            v
        |                    [Dashboard Streamlit]
        |                     status, sirine, kamera,
        |                     aktivitas, perintah silence
        v
[Kamera ESP32-CAM] -> stream MJPEG + snapshot saat alarm
```

### 7.2 Penjelasan singkat tiap tahap

| Tahap | Implementasi nyata |
|---|---|
| Sensing | I2S stereo 32-bit @16 kHz, buffer 256 frame per pembacaan, mic INMP441 |
| Preprocessing | Filter DC satu-pole, pemilihan channel otomatis (kiri/kanan) berdasarkan level sinyal, buffer 4 slice × 250 ms |
| Inference | `run_classifier_continuous()` Edge Impulse di ESP32; DSP + NN berjalan di perangkat |
| Decision | Ambang 0,40; konfirmasi 2 hit label sama dalam 5.000 ms; hit diulang jika label berubah atau window habis |
| Actuation | Buzzer sirene 2.700 ↔ 4.000 Hz bergantian tiap 250 ms, alarm 5 detik; LED status |
| Communication | MQTT publish state saat berubah atau tiap 15 detik; subscribe topik command |
| Visualization | Streamlit refresh tiap 1 detik, kartu perangkat, panel kamera, log aktivitas |
| Manual override | Tombol NC: alarm selama ditahan, dilepas → alarm berhenti |

---

## 8. Penjelasan logika program (bukan paste kode)

### 8.1 Struktur firmware

`loop()` bersifat **non-blocking**. Setiap putaran:

1. `serviceSystem()` melayani WiFi/MQTT dan mengembalikan lama waktu yang
   dipakai jaringan.
2. Jika alarm aktif atau tombol ditekan → inferensi **dilewati** agar suara
   sirene tidak memicu deteksi ulang.
3. Setelah alarm selesai → buffer I2S di-flush dan window classifier
   di-reset (hit yang sedang menunggu tidak dihapus).
4. Jika jaringan sempat lambat (>50 ms) → window classifier di-reset, tetapi
   hit dalam jendela 5 detik dipertahankan.
5. Rekam satu slice 250 ms → cek gerbang kualitas → inferensi → aturan
   keputusan.

### 8.2 State dan output

| Kondisi | Buzzer | LED GPIO2 | MQTT |
|---|---|---|---|
| Siaga | Diam | Kedip singkat 60 ms tiap 2 detik (*heartbeat*) | `active:false`, `source:"none"` |
| Alarm suara | Sirene 2.700 ↔ 4.000 Hz, 5 detik | Menyala terus selama alarm | `active:true`, `source:"mic (...)"` |
| Tombol ditahan | Sirene selama tombol ditahan | Menyala terus selama alarm | `active:true`, `source:"button"` |
| Diredam dari dashboard | Diam (PWM = 0) | Tetap menyala selama alarm | `silenced:true` |

Catatan: LED hanya indikator status, bukan aktuator utama. Aktuator utama adalah
buzzer. Pola LED berasal dari `serviceSystem()`:

### 8.3 Aturan keputusan (tulis sebagai tabel R1..R8)

| Rule | Kondisi | Hasil |
|---|---|---|
| R1 | Skor `help` atau `badword` ≥ 0,40 | Kandidat hit dicatat (belum alarm) |
| R2 | Dua hit **label sama** dalam 5 detik | Alarm aktif 5 detik, publish MQTT |
| R3 | Label berubah atau >5 detik | Hit di-reset, tidak ada alarm |
| R4 | Slice clipping (peak ≥ 32.000) atau >50% nol | Slice ditolak, hit di-reset, log peringatan |
| R5 | Peak window < 30 | Inferensi dilewati (mic diam/lepas) |
| R6 | Tombol NC ditekan (HIGH stabil >30 ms) | Alarm aktif selama tombol ditahan |
| R7 | Tombol dilepas | Alarm berhenti, hit & window di-reset |
| R8 | Menerima `silence` saat alarm aktif | Buzzer diredam, status `silenced:true` |

### 8.4 Anti-false-alarm (poin yang dinilai)

Sebutkan lima lapis pertahanan:

1. Ambang skor 0,40 (bukan sekadar kelas tertinggi).
2. Konfirmasi 2 hit label sama dalam 5 detik.
3. Gerbang clipping dan rasio nol (mendeteksi kabel mic longgar).
4. Inferensi dimatikan saat alarm/tombol aktif (mencegah sirene memicu diri
   sendiri).
5. Gerbang sinyal lemah (<30) agar hasil `background 0,996` palsu tidak
   dilaporkan.

### 8.5 Penanganan jaringan

- WiFi: reconnect otomatis; percobaan ulang tiap 30 detik.
- MQTT: reconnect tiap 5 detik; publish `online` (retained) saat terhubung.
- Alam lokal **tidak bergantung** pada jaringan: buzzer dan LED tetap bekerja
  walau WiFi/MQTT putus.
- State MQTT dikirim ulang minimal tiap 15 detik walau tidak berubah
  (heartbeat).

### 8.6 Data yang dikirim (payload asli)

```json
{"device_id":"A8D2F6C4917E","active":true,"silenced":false,"source":"mic (help)","uptime_ms":14820}
```

- `uptime_ms` = lama board menyala; **bukan** jam dinding. Waktu kejadian
  dicatat oleh dashboard memakai jam komputer.
- `source`: `mic (help)` | `mic (badword)` | `mic (help/badword)` | `button`.

---

## 9. Hasil training model (wajib)

### 9.1 Konfigurasi model

| Parameter | Nilai (dari `model_metadata.h` / kode) |
|---|---|
| Project Edge Impulse | `tes`, owner `Dhanis` |
| Deploy version | **25** |
| Label | `background`, `badword`, `help` (3 kelas) |
| Sample rate | 16.000 Hz |
| Window | 16.000 sample = **1.000 ms** |
| Slice | 4.000 sample = **250 ms** (4 slice per window) |
| Input | mono, 1 sumbu |
| Kuantisasi | Int8 (`EI_CLASSIFIER_QUANTIZATION_ENABLED 1`) |
| Block | MFCC + klasifikasi (TFLite) — `[ISI: konfirmasi arsitektur block dari Edge Impulse]` |
| Target board | ESP32 DevKit, partisi `huge_app.csv` |

### 9.2 Metrik evaluasi (WAJIB diisi dari Edge Impulse)

| Metrik | Nilai |
|---|---:|
| Accuracy | `[ISI]` % |
| Precision (macro) | `[ISI]` % |
| Recall (macro) | `[ISI]` % |
| F1-Score (macro) | `[ISI]` % |
| Loss (validation) | `[ISI]` |

Tabel per kelas:

| Kelas | Precision | Recall | F1 | Support |
|---|---:|---:|---:|---:|
| `background` | `[ISI]` | `[ISI]` | `[ISI]` | `[ISI]` |
| `badword` | `[ISI]` | `[ISI]` | `[ISI]` | `[ISI]` |
| `help` | `[ISI]` | `[ISI]` | `[ISI]` | `[ISI]` |

Cara mengisi tanpa mengarang: ambil **confusion matrix** dari Edge Impulse,
lalu hitung manual

- Precision kelas *i* = TP / (TP + FP)
- Recall kelas *i* = TP / (TP + FN)
- F1 = 2 × (P × R) / (P + R)
- Macro = rata-rata semua kelas

Jika Edge Impulse hanya menampilkan accuracy dan confusion matrix, tulis
metrik lain sebagai hasil perhitungan dari matriks tersebut dan sebutkan
metodenya.

### 9.3 Confusion matrix

Tempel tangkapan layar confusion matrix sebagai **Gambar**. Kalau ingin
tabel teks:

| Aktual \ Prediksi | background | badword | help |
|---|---:|---:|---:|
| background | `[ISI]` | `[ISI]` | `[ISI]` |
| badword | `[ISI]` | `[ISI]` | `[ISI]` |
| help | `[ISI]` | `[ISI]` | `[ISI]` |

### 9.4 Insight (contoh kerangka, isi setelah angka ada)

- Kelas yang paling sering salah dikenali: `[ISI]`, biasanya karena
  `[ISI: mis. kemiripan akustik / data sedikit]`.
- Kelas `[ISI]` punya recall tertinggi karena `[ISI]`.
- Konsekuensi untuk sistem: `[ISI: mis. menaikkan threshold / menambah data]`.
- Keterbatasan: model dilatih pada kondisi akustik terbatas, belum diuji pada
  kebisingan lorong sekolah yang ramai.

---

## 10. Hasil pengujian (wajib)

### 10.1 Metode

- Pengujian dilakukan pada perangkat fisik dengan dashboard berjalan di
  laptop, terhubung WiFi yang sama, broker `broker.hivemq.com:1883`.
- Setiap skenario dijalankan `[ISI: berapa kali ulangan]` kali.
- Bukti: foto/video, tangkapan Serial Monitor 115200 baud, tangkapan
  dashboard.

### 10.2 Tabel skenario (kerangka siap diisi)

| ID | Skenario | Hasil yang diharapkan | Hasil aktual | Status | Bukti |
|---|---|---|---|---|---|
| TC-1 | Siaga, tidak ada kata pemicu | Skor `background` tinggi, buzzer diam, dashboard "Sistem siaga" | `[ISI]` | `[ISI]` | Gambar `[ISI]` |
| TC-2 | Ucapkan `help` 2× dalam 5 detik | Serial: kandidat 1/2 lalu "TERDETEKSI"; buzzer 5 detik; dashboard ALARM AKTIF, sumber `mic (help)` | `[ISI]` | `[ISI]` | Gambar `[ISI]` |
| TC-3 | Ucapkan `badword` 2× | Sama seperti TC-2 dengan sumber `mic (badword)` | `[ISI]` | `[ISI]` | Gambar `[ISI]` |
| TC-4 | Ucapkan kata pemicu hanya 1× lalu diam | **Tidak** ada alarm (konfirmasi 2 hit gagal) | `[ISI]` | `[ISI]` | Gambar `[ISI]` |
| TC-5 | Suara keras non-kata (tepuk, TV, tawa) | Tidak ada alarm; skor `background` tetap dominan | `[ISI]` | `[ISI]` | Gambar `[ISI]` |
| TC-6 | Tekan tombol NC, lalu lepas | Alarm selama ditahan; lepas → buzzer berhenti; dashboard *latching* tetap ALARM | `[ISI]` | `[ISI]` | Gambar `[ISI]` |
| TC-7 | Klik "Matikan alarm" di dashboard | Perintah `silence` diterima; buzzer berhenti; status `silenced:true` | `[ISI]` | `[ISI]` | Gambar `[ISI]` |
| TC-8 | Alarm aktif, kamera terpasang | Panel "Kamera alarm" muncul, snapshot tersimpan di `dashboard/captures/` | `[ISI]` | `[ISI]` | Gambar `[ISI]` |
| TC-9 | Matikan WiFi/router saat alarm | Alarm lokal tetap berbunyi; setelah WiFi kembali, perangkat reconnect dan state terkirim | `[ISI]` | `[ISI]` | Gambar `[ISI]` |
| TC-10 | Lepas kabel SD mic (audio nol) | Gerbang kualitas menolak slice, log peringatan, **tidak** alarm palsu | `[ISI]` | `[ISI]` | Gambar `[ISI]` |

### 10.3 Ringkasan hasil

- Jumlah skenario: `[ISI]`
- Lulus: `[ISI]`
- Gagal/perlu perbaikan: `[ISI]` — jelaskan penyebab dan tindak lanjutnya.
- Temuan penting: `[ISI]`
- Catatan kejujuran: jika ada skenario yang belum diuji, tulis "belum diuji",
  jangan diberi status PASS.

---

## 11. Integrasi IoT + AI

| Komponen wajib | Implementasi nyata |
|---|---|
| IoT Communication | MQTT via `PubSubClient` ke `broker.hivemq.com:1883` (tanpa akun, tanpa TLS) |
| AI Inference | Edge Impulse TFLite Int8, dijalankan **di ESP32** |
| Output | Buzzer sirene (GPIO25) + LED status (GPIO2) |
| Monitoring | Dashboard Streamlit di laptop (`http://localhost:8501`) |

### 11.1 Topik MQTT (dari `MQTT_TOPIC_PREFIX`)

Prefix: `pb-a8d2f6c4917e/alarm/v1`

| Topik | Arah | Isi |
|---|---|---|
| `<prefix>/<device_id>/state` | ESP32 → dashboard | JSON state alarm (retained, QoS 0) |
| `<prefix>/<device_id>/availability` | ESP32 → dashboard | `online` / `offline` (retained, LWT) |
| `<prefix>/<device_id>/command` | Dashboard → ESP32 | teks `silence` |

`device_id` = 12 karakter hex dari MAC ESP32 (contoh format:
`A8D2F6C4917E`). Sistem **tidak memakai pairing manual** untuk perangkat;
perangkat dikenali otomatis saat mengirim state. Label lokasi disimpan di
dashboard (SQLite) dan tidak dikirim ke perangkat.

### 11.2 Kamera (bukan MQTT)

Kamera memakai **HTTP**, bukan MQTT:

- Port **80**: `/status` (JSON), `/capture` (JPEG), halaman kontrol.
- Port **82**: `/stream` (MJPEG untuk dashboard).
- Penemuan: mDNS `esp32cam.local`, atau URL/IP yang diisi manual di
  dashboard.
- Kamera dipasangkan ke perangkat lewat dashboard (tabel `camera_links` di
  SQLite). Saat alarm aktif, dashboard mengambil snapshot tiap ±2 detik dan
  menampilkannya dengan border merah + label ALARM; setelah alarm berhenti,
  snapshot melambat ±10 detik.

### 11.3 Keamanan (tulis apa adanya)

- Broker publik tanpa autentikasi: siapa pun yang tahu topik bisa membaca
  status dan mengirim `silence`. Snapshot kamera juga bisa diakses siapa pun
  di jaringan yang sama.
- Topik memakai prefix khusus tim agar tidak bentrok.
- Tidak ada data pribadi yang dikirim. Kamera tidak melakukan pengenalan
  wajah.
- Rencana produksi: broker privat + TLS + akun per perangkat, kredensial di
  environment variable, login dashboard.

---

## 12. Dashboard (fitur nyata)

| Fitur | Perilaku |
|---|---|
| Status koneksi | Menampilkan `MQTT: Terhubung` / `Menghubungkan` |
| Banner kondisi | "Sistem siaga" (hijau) atau "ALARM AKTIF – <label>" (merah) |
| Kartu perangkat | ID, label lokasi, status, sumber alarm, terakhir terlihat |
| Alarm *latching* | Status tetap aktif walau tombol dilepas, sampai dimatikan dari dashboard |
| Sirine dashboard | Web Audio, harus diaktifkan sekali lewat dialog browser |
| Matikan alarm | Kirim `silence` ke perangkat + reset status dashboard |
| Kamera alarm | Live stream/snapshot ESP32-CAM saat alarm |
| Pairing kamera | Pilih kamera untuk tiap perangkat, disimpan di SQLite |
| Label lokasi | Nama ruangan per perangkat, disimpan di SQLite |
| Aktivitas | 8 kejadian terakhir: waktu, aksi, perangkat, sumber |
| Refresh | Fragment Streamlit tiap 1 detik |
| Reset semua | Hapus status, label, pairing, cache kamera, riwayat |

Penyimpanan: `dashboard/alarm_devices.sqlite` (tabel `devices`,
`camera_links`, `app_settings`). Snapshot: `dashboard/captures/`.

### 12.1 Kepatuhan guideline bagian G (jujur)

| Syarat | Status |
|---|---|
| Data sensor real-time | Sebagian: status alarm + sumber pemicu; **level audio mentah tidak ditampilkan** |
| Hasil prediksi model | Ya (label sumber + status) |
| Grafik historis min. 1 chart | **Belum ada** |
| Jalan dengan/tanpa MQTT (mode simulasi) | **Belum ada** mode simulasi eksplisit |

Tindakan yang disarankan **sebelum** membuat laporan final: tambahkan satu
grafik (mis. jumlah alarm per jam dari daftar aktivitas, atau tren level audio)
dan satu mode simulasi. Setelah ditambahkan, perbarui tabel ini dan bagian
fitur. Jika tidak ditambahkan, laporan harus menyebutnya sebagai keterbatasan
dan rencana perbaikan — jangan diklaim ada.

---

## 13. Pembagian peran anggota

Peran Stage 2 (bisa dilanjutkan, **konfirmasi ke tim**):

| Nama | Peran | Kontribusi Stage 3 (usulan, sesuaikan) |
|---|---|---|
| Zaky Mubarok | Ketua | Koordinasi, penyusunan laporan, penyuntingan akhir |
| Dhanis Fathan Gunawan | Anggota | Firmware ESP32, integrasi Edge Impulse, MQTT |
| Muhammad Fardi Fayzul Haq | Anggota | Dataset & training model, evaluasi metrik |
| Abdullah Sidiq | Anggota | Dashboard Streamlit, kamera, pengujian & dokumentasi |

Tulis kontribusi yang benar-benar terjadi. Rubrik memberi 5% untuk
"Kontribusi anggota team", jadi buat spesifik (mis. "melatih ulang model v25
dengan 3 kelas", bukan "membantu").

---

## 14. Kendala & solusi (nyata, dari riwayat pengembangan)

| Kendala | Penyebab | Solusi yang diterapkan |
|---|---|---|
| Semua sample audio nol (`peak=0`) | Pin modul INMP441 belum disolder/mengambang, L/R tidak ke GND | Solder header, L/R ke GND, pembacaan stereo + pemilihan channel otomatis, log `[Audio]` untuk diagnosa |
| Hasil selalu `background 0,996` | Audio masuk konstan/diam, bukan model salah | Gerbang `peak < 30` → inferensi dilewati; tampilkan level sinyal |
| Buzzer hanya klik / pelan | Buzzer aktif vs pasif, VCC 3V3 | VCC ke 5V/VIN, `ledcWriteTone` duty 50%, pola sirene 2 nada |
| Dashboard berhenti di "Menghubungkan" | Jaringan IPv6, broker hanya IPv4 | Paksa socket IPv4 di dashboard |
| Stream kamera hitam | Handler HTTP blocking, satu task menahan stream | Async request handler + retry `esp_camera_fb_get()` |
| False positive dari suara keras | Deteksi satu window langsung memicu | Konfirmasi 2 hit label sama dalam 5 detik + ambang 0,40 + gate kualitas |
| Tombol bereaksi terbalik | Tombol NO, bukan NC | Ganti ke NC / balik logika, debounce 30 ms |
| Dataset terbatas | Perekrutan sampel butuh waktu | `[ISI: augmentasi / rekaman tambahan / penyesuaian threshold]` |

---

## 15. Pengembangan lanjutan

### 15.1 AI Assistant berbasis LLM (opsional — **belum diterapkan**)

Tulis sebagai rencana, bukan fitur yang sudah ada. Isi yang perlu dijelaskan
(jika nanti diterapkan):

- **Penyedia/model:** Google Gemini API (free tier) atau Ollama lokal.
- **Alur data:** dashboard mengirim konteks terstruktur (status perangkat,
  label prediksi, skor keyakinan, waktu, riwayat kejadian) → LLM → penjelasan
  + rekomendasi → ditampilkan di panel chat dashboard.
- **Batas:** LLM tidak boleh mengarang nilai sensor/skor; jika data tidak ada,
  sistem menyatakan tidak tersedia. API key dibaca dari environment variable,
  tidak ditulis di kode/laporan. Sistem inti tetap berjalan tanpa internet.
- **Contoh interaksi:** "Mengapa alarm aktif di Koridor Lantai 2?" → LLM
  merangkum sumber `mic (help)`, waktu, dan saran pemeriksaan.
- **Peran:** hanya penjelas dan pemberi saran; keputusan tetap pada guru.

### 15.2 Peningkatan teknis lain

- Grafik historis dan mode simulasi di dashboard (menutup gap guideline G).
- Multi-titik: beberapa perangkat dengan label ruangan berbeda.
- Notifikasi ke ponsel guru piket.
- Broker privat + TLS + autentikasi per perangkat; login dashboard.
- Dataset lebih besar dan beragam (lorong ramai, jarak jauh, aksen berbeda).
- Uji privasi: proses audio di perangkat, kirim label saja, tanpa rekaman
  mentah.
- Perbandingan dengan pendekatan scikit-learn (mis. MFCC + SVM) sebagai
  pembanding akademik.
- Catu daya permanen dan enclosure untuk pemasangan nyata.

---

## 16. Referensi

Gunakan format APA 7 dan **hanya** referensi yang benar-benar dipakai:

1. Jayani, D. H. (2019). *PISA: Indonesia ranks fifth highest in the world for
   students who are victims of bullying*. Databoks Katadata. (URL dari
   Laporan Stage 2)
2. Saeed, F. S., Al Bashit, A., Viswanathan, V., & Valles, D. (2021). An
   initial machine learning-based victim's scream detection analysis for
   burning sites. *Applied Sciences, 11*(18), 8425.
   https://doi.org/10.3390/app11188425
3. Edge Impulse. (n.d.). *Edge Impulse documentation*.
   `[ISI: URL halaman yang dipakai, mis. docs.edgeimpulse.com]`
4. Streamlit. (n.d.). *Streamlit documentation*. `[ISI: URL]`
5. `[ISI: tambahkan referensi lain yang benar-benar dipakai — mis. dokumentasi
   ESP32 I2S, MQTT, PubSubClient]`

---

## 17. Ceklis kepatuhan terhadap Guideline Stage 3 (PDF 1)

| Butir guideline | Status di project | Bukti/bagian laporan |
|---|---|---|
| A. Tema AI + IoT dari data sensor | Terpenuhi (audio + tombol) | Bab 1, 2 |
| B. Tujuan: masalah, data, output, komponen, ≥3 kelas | Terpenuhi | Bab 2, 5 |
| C. Dataset nyata, ≥150 baris, ≥3 label, CSV berlabel | `[ISI: konfirmasi jumlah]` | Bab 5 |
| D. Hardware minimal ESP32 + sensor + output | Terpenuhi (+ kamera) | Bab 4, 6 |
| E. Training + testing + evaluasi, ≥3 metrik + confusion matrix | Metrik harus diisi dari Edge Impulse | Bab 9 |
| F. Integrasi IoT + AI: komunikasi, inference, output, monitoring | Terpenuhi | Bab 11, 12 |
| G. Dashboard: real-time, prediksi, ≥1 grafik historis | **Grafik historis belum ada** | Bab 12.1 |
| H. Testing & validasi + bukti | `[ISI: hasil pengujian]` | Bab 10 |
| I. LLM (opsional) | Belum diterapkan, ditulis sebagai rencana | Bab 15.1 |
| Dokumentasi .docx (bukan slide) | Akan dibuat | — |
| Video .mp4 3–7 menit | Script siap (`SCRIPT-VIDEO-DEMO-STAGE3.md`) | — |

---

## 18. Daftar placeholder yang harus diisi manusia

Cari semua `[ISI:` sebelum menyerahkan laporan:

1. Jumlah sampel per kelas dan total (≥150).
2. Persentase split train/test dan apakah memakai augmentasi.
3. Alat/cara perekaman dataset dan lokasi sesi.
4. Metrik: accuracy, precision, recall, F1, loss.
5. Confusion matrix (angka atau gambar).
6. Insight hasil model.
7. Hasil aktual dan status tiap TC di Bab 10.
8. Latensi deteksi → alarm → dashboard.
9. Jumlah ulangan tiap skenario uji.
10. Nama file contoh dataset.
11. Pembagian peran Stage 3 yang final.
12. Link video demo, link repo GitHub, link Edge Impulse project.
13. Apakah grafik historis/mode simulasi ditambahkan sebelum submit.
14. Referensi tambahan yang benar-benar dipakai.

**Aturan:** semua placeholder harus tetap terlihat di draf. Jangan diganti
angka karangan. Lebih baik laporan terlihat "kurang lengkap" daripada berisi
data palsu yang bisa ditanyakan juri.
