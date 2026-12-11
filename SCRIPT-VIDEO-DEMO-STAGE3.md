# Script Video Demo — SafeSchool AIoT (Stage 3, SIC Batch 8)

**Target durasi:** 5 menit 30 detik (syarat guideline: **3–7 menit**)
**Tim:** 400 Bad Habit — SMK Negeri 1 Banjar
**Anggota:** Zaky Mubarok (Ketua), Dhanis Fathan Gunawan, Muhammad Fardi Fayzul Haq, Abdullah Sidiq
**Guru Pembimbing:** Pribadi Ramadhan, S. Pd.
**Basis kode aktual:** `src/main.cpp`, `src/mqtt_alarm.cpp`, `lib/tes_inferencing` (v21), `camera/src/main.cpp`, `dashboard/app.py`

---

## Kesesuaian dengan Syarat Video Guideline

| Syarat wajib di PDF | Scene | Status |
|---|---|---|
| Perkenalan singkat tim & judul project | Scene 1 | Ada |
| Penjelasan singkat use-case | Scene 2 | Ada (diperkuat latar belakang dari Laporan Stage 2) |
| Wiring hardware & sensor | Scene 3 | Ada |
| Alur data (sensor → model → prediksi → output) | Scene 4 | Ada |
| Model inference berjalan (dashboard / serial / Edge AI) | Scene 5B | Ada |
| Output fisik (LED, buzzer, relay, dll) merespons prediksi | Scene 5B–5C | Ada |
| Penutupan & kesimpulan | Scene 6 | Ada |
| Demo AI Assistant LLM (opsional, hanya jika diterapkan) | — | **Belum diterapkan** di project ini; disebut sebagai pengembangan lanjutan di Scene 6 |

> **Catatan keamanan saat merekam:** jangan tampilkan isi `include/secrets.h` (SSID/password WiFi) di layar. Jangan tampilkan API key apa pun.

---

## Timeline & Pembagian Scene

| Segmen | Waktu | Fokus Utama | Visual di Layar |
|---|---:|---|---|
| 1. Pembuka & Tim | 0:00 – 0:30 | Judul, tim, guru pembimbing | Kamera wajah tim / meja kerja perangkat |
| 2. Latar Belakang & Use-Case | 0:30 – 1:30 | Data bullying, akar masalah, kebutuhan, batasan Stage 2 → solusi Stage 3 | Slide ringkas (angka + bullet) / foto perangkat |
| 3. Wiring Hardware & Sensor | 1:30 – 2:30 | Pin ESP32, INMP441, buzzer, tombol NC, ESP32-CAM | Close-up breadboard + tabel pin overlay |
| 4. Dataset, Training & Alur Data | 2:30 – 3:30 | Dataset audio, MFCC, TFLite Int8, 3 kelas | Diagram alur + screenshot Edge Impulse |
| 5. Demo Live Inference & Aktuator | 3:30 – 4:55 | Uji suara, tombol NC, buzzer, Serial Monitor, dashboard, kamera, Matikan alarm | Split screen perangkat + Serial + dashboard |
| 6. Penutup & Kesimpulan | 4:55 – 5:30 | Ringkasan hasil & pengembangan lanjutan | Kamera tim + perangkat menyala |

---

## Naskah Lengkap (Voiceover + Aksi Kamera)

### Scene 1 — Perkenalan Tim & Judul Project (0:00 – 0:30)

**Visual:** Anggota tim di depan kamera bersama rangkaian fisik ESP32 + breadboard + ESP32-CAM di meja, laptop menampilkan dashboard Streamlit "Alarm Ruang Keamanan".

**Voiceover:**
> "Assalamualaikum warahmatullahi wabarakatuh. Halo, kami dari Tim **400 Bad Habit**, **SMK Negeri 1 Banjar**, dengan guru pembimbing Bapak **Pribadi Ramadhan, S. Pd.**
> Saya **[Nama Pembicara]**, bersama rekan tim saya: **Zaky Mubarok**, **Dhanis Fathan Gunawan**, **Muhammad Fardi Fayzul Haq**, dan **Abdullah Sidiq**.
> Pada video kali ini, kami akan mendemonstrasikan proyek Stage 3 kami yang berjudul **SafeSchool AIoT**: sistem deteksi kondisi darurat di lingkungan sekolah berbasis **Edge AI pada ESP32**, **mikrofon I2S**, **ESP32-CAM**, **komunikasi MQTT**, dan **dashboard pemantauan Streamlit**."

---

### Scene 2 — Latar Belakang & Penjelasan Use-Case (0:30 – 1:30)

**Visual:** Slide ringkas berisi angka dan bullet latar belakang, lalu potongan singkat koridor sepi / belakang gedung, lalu tunjuk perangkat fisik di meja kerja.

**Overlay Teks di Layar (slide 1 — masalah):**
```text
Latar Belakang
• PISA 2018: 41,1% siswa Indonesia pernah mengalami perundungan
• Indonesia peringkat 5 dari 78 negara (Jayani, 2019)
• Kecelakaan saat jam istirahat juga butuh penanganan cepat
```

**Overlay Teks di Layar (slide 2 — kenapa bantuan terlambat):**
```text
Bantuan sering terlambat karena:
• Korban/saksi takut atau malu melapor
• Kejadian di koridor sepi / belakang gedung
• CCTV baru diperiksa setelah kejadian selesai
• Guru piket tidak selalu dekat lokasi

Kebutuhan: 1 tindakan memanggil bantuan + guru tahu lokasinya
```

**Overlay Teks di Layar (slide 3 — evolusi Stage 2 → Stage 3):**
```text
Stage 2 (Wokwi)              →   Stage 3 (perangkat fisik)
1 titik: tombol Ruang AB     →   tombol NC + Edge AI audio
buzzer + LED merah/hijau     →   buzzer sirene + LED status
MQTT HiveMQ + dashboard Flask→   MQTT + dashboard Streamlit
belum ada kamera/mic/AI      →   INMP441 + ESP32-CAM
TC-1 s.d. TC-5 PASS          →   deteksi otomatis 3 kelas
```

**Voiceover:**
> "Latar belakang proyek ini adalah masalah yang masih sering terjadi di sekolah. Data **PISA 2018** mencatat **41,1 persen** siswa Indonesia pernah mengalami perundungan, dan Indonesia berada di **peringkat kelima dari 78 negara**. Selain perundungan, kecelakaan seperti siswa terjatuh atau cedera saat jam istirahat juga perlu ditangani guru dengan cepat.
> Masalahnya, bantuan sering terlambat. Korban atau saksi takut dan malu melapor, kejadian berlangsung di **koridor sepi atau belakang gedung**, rekaman **CCTV baru diperiksa setelah kejadian selesai**, dan **guru piket tidak selalu berada dekat lokasi**.
> Kebutuhan dasarnya sederhana: siswa bisa memanggil bantuan dengan **satu tindakan**, dan guru **langsung tahu lokasi** kejadian.
> Di **Stage 2** kami membuat prototipe tombol darurat di Wokwi, dan **kelima skenario pengujian fungsional berhasil**. Namun prototipe itu baru **satu titik**, dan **belum memiliki kamera, mikrofon, maupun AI**. Karena itu di **Stage 3** kami membangun **perangkat fisiknya** dan menambahkan **Edge AI audio**, agar alarm juga terpicu **otomatis** dari suara minta tolong atau kata kasar, dengan **kamera sebagai verifikasi visual**. **Tombol fisik tetap kami pertahankan** sebagai jalur manual, karena tidak semua siswa berani bersuara atau berada dekat mikrofon. Status tombol dan status deteksi suara sama-sama dikirim ke dashboard lewat **MQTT**, jadi guru melihat satu sumber informasi yang konsisten."

> **Catatan:** angka PISA dan alasan "bantuan terlambat" diambil langsung dari Bab 1 Laporan Stage 2, jadi laporan dan video tidak saling bertentangan. Sebut sumbernya secara lisan atau tampilkan di slide agar terlihat kredibel.

---

### Scene 3 — Wiring Hardware & Sensor (1:30 – 2:30)

**Visual:** Close-up breadboard. Tunjuk tiap modul sambil menampilkan overlay tabel pin.

**Overlay Teks di Layar:**
- **ESP32 DevKit** + **INMP441**: `VDD→3V3`, `GND→GND`, `L/R→GND`, `SCK→GPIO26`, `WS→GPIO32`, `SD→GPIO33`
- **Buzzer Module**: `VCC→5V/VIN`, `GND→GND`, `I/O→GPIO25`
- **Tombol NC**: `Kaki A→GPIO27`, `Kaki B→GND` (`INPUT_PULLUP`)
- **LED Status**: `GPIO2` (onboard)
- **Unit Kamera**: `ESP32-CAM` AI Thinker, live stream MJPEG `http://esp32cam.local:82/stream`

**Voiceover:**
> "Berikut susunan hardware yang kami rakit pada breadboard:
> Pertama, **ESP32 DevKit** sebagai pengendali utama dan pemroses Edge AI.
> Kedua, sensor suara **mikrofon I2S INMP441**. Pin `VDD` dihubungkan ke **3,3 volt** — wajib 3V3, tidak boleh 5V — `GND` dan `L/R` ke **ground** bersama, lalu `SCK` ke **GPIO 26**, `WS` ke **GPIO 32**, dan `SD` ke **GPIO 33**.
> Ketiga, aktuator **buzzer module** dengan pin sinyal `I/O` ke **GPIO 25**, `VCC` ke **VIN/5V**, dan `GND` ke ground bersama.
> Keempat, **tombol darurat tipe NC (Normally Closed)** yang terhubung antara **GPIO 27** dan **GND** menggunakan `INPUT_PULLUP` internal. Saat tidak ditekan kontak tertutup ke ground sehingga terbaca `LOW`, dan saat ditekan kontak terbuka menjadi `HIGH`.
> Untuk indikator status lokal digunakan LED onboard pada **GPIO 2**.
> Selain itu, kami menambahkan unit **ESP32-CAM** terpisah yang terhubung ke jaringan WiFi yang sama. Kamera ini menyajikan **live stream MJPEG** ke dashboard guru piket, jadi tidak perlu kabel data ke modul tombol."

---

### Scene 4 — Dataset, Training & Alur Data (2:30 – 3:30)

**Visual:** Tampilkan diagram alur data, lalu screenshot Edge Impulse: daftar label, grafik training/accuracy, dan confusion matrix.

**Overlay Teks di Layar (isi angka dari Edge Impulse sebelum merekam):**
```text
Dataset audio (rekaman nyata, 16 kHz)
  background  : ____ sampel
  badword     : ____ sampel
  help        : ____ sampel
  total       : ____ sampel (train ____ / test ____)

Evaluasi model (Edge Impulse v21)
  Accuracy   : ____ %
  Precision  : ____ %
  Recall/F1  : ____ %
  Confusion matrix: [tempel screenshot]
```

**Overlay Diagram Alur:**
```text
[INMP441 Mic 16 kHz / Tombol NC]
        ↓
[DSP MFCC + Edge Impulse TFLite Int8 (v21) di ESP32]
  Kelas: "background" | "badword" | "help"
  (Slice 250 ms, window 1 detik, konfirmasi 2x dalam 5 detik)
        ↓
  ┌─────────────────────────────────────────┐
  ▼                                         ▼
[Output Lokal]                    [Komunikasi MQTT (HiveMQ)]
Buzzer 2700↔4000 Hz (5 dtk)       Topik: pb-a8d2f6c4917e/alarm/v1/<ID>/state
+ LED GPIO2                       + Perintah silence lewat topik /command
                                            ↓
                                  [Dashboard Streamlit]
                                  Status Alarm + Audio Sirine +
                                  Live Stream ESP32-CAM + Log Aktivitas
```

**Voiceover:**
> "Sebelum masuk ke demo, ini alur data dan model yang kami pakai.
> Dataset kami adalah **rekaman suara nyata** dari mikrofon, bukan data dummy. Kami mengumpulkan tiga kelas: `background` untuk suara ruangan sehari-hari, `badword` untuk kata kasar, dan `help` untuk teriakan minta tolong. Data dibersihkan, diberi label, lalu dibagi menjadi data training dan testing di Edge Impulse.
> Dari data itu diekstraksi fitur **MFCC**, kemudian model dilatih dan diekspor menjadi **TensorFlow Lite Int8** agar ringan dijalankan langsung di ESP32. Hasil evaluasinya kami tampilkan di layar: **accuracy, precision, recall/F1, dan confusion matrix**.
> Saat berjalan, mikrofon INMP441 merekam audio **16 kilohertz** per potongan **250 milidetik** pada window geser **1 detik**. Sinyal dihilangkan DC offset-nya, diekstraksi MFCC, lalu diklasifikasikan di dalam ESP32.
> Sistem hanya memicu alarm jika skor `help` atau `badword` melewati ambang **0,40** sebanyak **2 kali dalam 5 detik**, supaya suara sesaat tidak langsung memicu false alarm.
> Saat terpicu, ESP32 membunyikan **buzzer sirene dua nada 2700 dan 4000 Hertz selama 5 detik**, menyalakan LED status, dan mempublikasikan status JSON lewat **MQTT** ke dashboard, termasuk sumber pemicunya: `mic (help)`, `mic (badword)`, atau `button`."

> **Tips:** angka pada overlay harus diisi dari halaman Edge Impulse project kalian. Jangan mengarang angka — kalau metrik belum tersedia, cukup tampilkan confusion matrix dan jelaskan secara lisan bahwa evaluasi dilakukan di Edge Impulse.

---

### Scene 5 — Demo Sistem Berjalan (3:30 – 4:55)

**Visual:** **Split screen / Picture-in-Picture** agar juri melihat sinkronisasi:
- Kiri: perangkat fisik (ESP32, mic, buzzer, tombol, ESP32-CAM).
- Kanan atas: Serial Monitor (`115200` baud).
- Kanan bawah: dashboard Streamlit "Alarm Ruang Keamanan".

#### 5A. Kondisi Normal / Siaga (3:30 – 3:45)

**Aksi:** Jangan ucapkan kata pemicu. Tunjukkan Serial Monitor dan dashboard.

**Voiceover:**
> "Sekarang kita uji secara live. Pada kondisi normal, Serial Monitor menampilkan skor `background` mendekati `1,00` dengan sinyal mic aktif. Di dashboard Streamlit, status perangkat terbaca **Siaga**, dan bagian **Kamera terdeteksi** menampilkan live stream dari ESP32-CAM."

#### 5B. Uji Deteksi Suara Edge AI + Output Fisik (3:45 – 4:20)

**Aksi:** Ucapkan kata pemicu yang paling konsisten pada model (`help` atau `badword`) dengan jelas ke arah INMP441 sampai terdeteksi 2x dalam 5 detik.

**Tunjukkan di layar:**
1. Serial Monitor mencetak `[SUARA] Kandidat 1/2`, lalu `>>> TERDETEKSI 2x (mic ...)! ALARM 5 DETIK <<<`.
2. Buzzer berbunyi sirene + LED GPIO2 menyala.
3. Dashboard berubah menjadi **`ALARM AKTIF`**, kartu perangkat menampilkan **ALARM** dengan sumber `mic (help)` / `mic (badword)`, panel **Kamera alarm** muncul, suara peringatan berbunyi, dan kejadian tercatat di daftar **Aktivitas**.

**Voiceover:**
> "Sekarang kita ucapkan kata pemicu ke mikrofon... Terlihat di Serial Monitor model mendeteksi kandidat pertama, lalu mengonfirmasi pada deteksi kedua. Buzzer langsung berbunyi sirene selama 5 detik, LED status menyala, dan dashboard Streamlit seketika menampilkan **ALARM AKTIF** lengkap dengan sumber pemicu dan tampilan kamera lokasi.
> Perhatikan bahwa inferensi berjalan **di dalam ESP32**, bukan di laptop. Laptop hanya menerima status dan menampilkan dashboard."

#### 5C. Uji Tombol Fisik NC & Kontrol Dashboard (4:20 – 4:55)

**Aksi 1:** Tekan tombol fisik NC → tunjukkan `>>> TOMBOL DITEKAN <<<`, buzzer bunyi, dashboard berubah `ALARM AKTIF` dengan sumber `button`. Lepas tombol → `>>> TOMBOL DILEPAS <<<`; buzzer lokal berhenti, tetapi status dashboard tetap *latching* sampai petugas mematikannya.

**Aksi 2:** Klik **Matikan alarm** di dashboard → tunjukkan perintah balik MQTT `/command` → `silence` dan status dashboard kembali **Siaga**.

**Voiceover:**
> "Selain suara, jika tombol darurat fisik ditekan, sistem juga langsung memicu alarm lokal dan mengirim sumber `button` ke dashboard. Saat tombol dilepas, buzzer lokal berhenti, tetapi status di dashboard sengaja tetap aktif supaya petugas tidak melewatkan kejadian.
> Petugas di ruang guru dapat menekan **Matikan alarm** untuk mengirim perintah *silence* lewat MQTT, meredam buzzer, dan mereset status dashboard.
> Jadi seluruh rantai **sensor → model → prediksi → aktuator → dashboard** bekerja dalam satu alur, baik pemicunya suara maupun tombol fisik."

---

### Scene 6 — Penutupan & Kesimpulan (4:55 – 5:30)

**Visual:** Kembali ke tim & perangkat di meja kerja.

**Voiceover:**
> "Kesimpulannya, **SafeSchool AIoT** berhasil mengintegrasikan sensor suara I2S INMP441, inferensi **Edge AI TinyML 3 kelas** langsung di ESP32, aktuator buzzer dan LED, kamera **ESP32-CAM**, komunikasi **MQTT**, serta **dashboard pemantauan Streamlit** secara real-time.
> Untuk pengembangan selanjutnya, kami berencana menambahkan **grafik tren historis** pada dashboard, memperkaya dataset suara lokal seperti kata *tolong* dari berbagai kondisi ruangan sekolah, serta mengembangkan **AI Assistant berbasis LLM** yang dapat merangkum riwayat kejadian dan memberi rekomendasi penanganan. Integrasi LLM ini bersifat opsional dan tidak menggantikan model Edge AI yang sudah berjalan.
> Sekian demo dari Tim **400 Bad Habit**, SMK Negeri 1 Banjar. Terima kasih, wassalamualaikum warahmatullahi wabarakatuh."

---

## Hal yang Perlu Disiapkan Sebelum Merekam

1. **Slide latar belakang** untuk Scene 2 (tiga slide di atas): angka PISA 2018, alasan bantuan terlambat, dan tabel evolusi Stage 2 → Stage 3. Pakai angka yang sama dengan Bab 1 Laporan Stage 2.
2. **Screenshot Edge Impulse** untuk Scene 4: daftar label, jumlah sampel per kelas, grafik accuracy/loss, dan confusion matrix. Isi placeholder `____` dengan angka asli.
3. **Cek konsistensi deteksi** lewat Serial Monitor (`pio device monitor -p /dev/ttyUSB1`, 115200). Pastikan kata pemicu yang dipakai di video memang melewati threshold `0.40` sebanyak 2x dalam 5 detik.
4. **Aktifkan suara browser** di Streamlit: klik dialog "Aktifkan suara alarm" sebelum merekam agar sirine dashboard ikut terdengar.
5. **Siapkan label lokasi perangkat** di dashboard (misalnya "Koridor Lantai 2") supaya kartu perangkat tidak tampil sebagai ID mentah.
6. **Pastikan ESP32-CAM online** dan sudah dipasangkan ke perangkat tombol di dashboard, agar panel kamera muncul saat alarm aktif.
7. **Jangan tampilkan `include/secrets.h`**, SSID, password WiFi, atau kredensial apa pun.

## Tips Produksi Agar Nilai Rubrik Maksimal

1. **Sinkronkan narasi dengan laporan:** scene 2 (latar belakang, PISA 2018), scene 3 (wiring), dan scene 4 (dataset/metrik) harus memakai angka dan tabel yang sama dengan laporan Stage 2/Stage 3 `.docx`.
2. **Tunjukkan runtime nyata:** jangan potong bagian inferensi sampai buzzer berbunyi; juri menilai "runtime sistem" dan sinkronisasi audio/visual.
3. **Jaga durasi di 5:05–5:50:** masuk aman di rentang wajib **3–7 menit** tanpa bertele-tele.
4. **Rekam Serial Monitor dan dashboard dalam satu take** jika memungkinkan, agar timestamp alarm terlihat sinkron.
5. **Sebutkan pembagian peran singkat** di Scene 1 atau 6 (misalnya: firmware, dashboard, kamera, dokumentasi) untuk memperkuat penilaian teamwork.

## Catatan Kesesuaian Project (jujur untuk tim)

- **LLM belum ada di kode.** `dashboard/app.py` belum memiliki integrasi Gemini/OpenAI/Ollama, sehingga tidak ada demo AI Assistant di video ini. Itu disebut sebagai pengembangan lanjutan.
- **Dashboard belum punya grafik historis.** Guideline bagian G meminta minimal satu chart historis. Di video, dashboard hanya menampilkan status real-time, kartu perangkat, kamera, dan log Aktivitas. Kalau ingin menutup gap ini, tambahkan chart dulu sebelum merekam, lalu tambahkan satu kalimat di Scene 5A.
- **Dataset audio tidak tersimpan di repo.** File CSV/dataset dan metrik evaluasi ada di Edge Impulse. Siapkan screenshot-nya untuk Scene 4.
