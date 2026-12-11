# Draf Teks Laporan Stage 3

## SafeSchool AIoT — Deteksi Darurat Sekolah Berbasis Edge AI Audio dan Tombol Darurat

**LAPORAN STUDY CASE STAGE 3**  
Samsung Innovation Campus Batch 8 Tahun 2026  
Tim 400 Bad Habit  
SMK Negeri 1 Banjar, Kota Banjar

**Anggota:** Zaky Mubarok, Dhanis Fathan Gunawan, Muhammad Fardi Fayzul Haq, dan Abdullah Sidiq  
**Guru pembimbing:** Pribadi Ramadhan, S. Pd.

> Status draf: narasi teknis di bawah disusun dari kode dan bahan proyek. Angka evaluasi, jumlah data, bukti, dan hasil pengujian fisik yang belum tersedia tetap ditandai. Pada saat draf ini dibuat, perangkat fisik tidak tersedia untuk pengambilan foto atau pengujian ulang.

## BAB 1. Latar Belakang Masalah

Perundungan dan kecelakaan di lingkungan sekolah memerlukan penanganan yang cepat. Laporan Stage 2 SafeSchool AIoT mencatat bahwa 41,1% siswa Indonesia pernah mengalami perundungan dan Indonesia berada pada peringkat kelima dari 78 negara berdasarkan persentase siswa korban perundungan (Jayani, 2019). Korban atau saksi dapat terlambat meminta bantuan karena takut atau malu. Kejadian juga dapat berlangsung di koridor sepi atau area yang tidak selalu dijangkau guru piket. Rekaman CCTV biasanya baru diperiksa setelah kejadian, sehingga belum tentu membantu petugas mengetahui kejadian secara langsung.

Pada Stage 2, tim membuat prototipe tombol darurat di Wokwi untuk mengirimkan informasi kejadian kepada guru melalui MQTT. Tahap tersebut menjadi dasar kebutuhan bahwa siswa perlu dapat meminta bantuan dengan satu tindakan dan guru perlu mengetahui adanya kejadian.

Stage 3 mengembangkan konsep tersebut dengan menambahkan jalur deteksi audio berbasis Edge AI dan kamera ESP32-CAM sebagai konteks visual. Penambahan ini ditujukan untuk membantu ketika korban atau saksi tidak sempat menekan tombol. Tombol manual tetap dipertahankan. Keluaran klasifikasi audio diperlakukan sebagai indikasi untuk meminta pemeriksaan petugas, bukan sebagai keputusan otomatis mengenai suatu kejadian.

Berbeda dari Stage 2 yang berupa simulasi, kode Stage 3 dirancang untuk ESP32 DevKit, INMP441, buzzer, tombol NC, dan ESP32-CAM terpisah. Namun, pada saat draf ini dibuat perangkat fisik tidak tersedia untuk diverifikasi ulang. Karena itu laporan ini menjelaskan implementasi pada kode dan rancangan, sedangkan klaim keberhasilan pengujian fisik ditunda sampai bukti pengujian tersedia.

## BAB 2. Tujuan Proyek

Tujuan SafeSchool AIoT Stage 3 adalah:

1. Mengembangkan sistem pemantauan kondisi darurat sekolah dengan tombol manual dan klasifikasi audio tiga kelas: `background`, `badword`, dan `help`.
2. Menjalankan inferensi model Edge Impulse berformat TensorFlow Lite Int8 pada ESP32, bukan pada dashboard.
3. Mengaktifkan buzzer dan LED lokal ketika tombol ditekan atau keputusan klasifikasi audio memenuhi aturan pemicu pada firmware.
4. Mengirim status perangkat dan sumber pemicu ke dashboard melalui MQTT serta menyediakan perintah peredaman dari dashboard.
5. Menampilkan status perangkat dan video ESP32-CAM melalui dashboard Streamlit.
6. Mengukur performa model dan menguji sistem pada perangkat fisik setelah perangkat serta bukti pengujian tersedia.

Indikator yang belum dapat dinyatakan sebagai hasil adalah akurasi model, jumlah data, latensi deteksi, dan tingkat false alarm. Nilai-nilai tersebut perlu diisi dari Edge Impulse dan pengujian terukur: **[ISI: accuracy dan metrik model]**, **[ISI: jumlah data per kelas]**, **[ISI: latensi]**, dan **[ISI: durasi uji kondisi negatif]**.

## BAB 3. Komponen yang Digunakan

**Tabel 1. Komponen perangkat keras**

| Komponen | Fungsi dalam rancangan |
|---|---|
| ESP32 DevKit V1 | Membaca sensor, menjalankan inferensi Edge Impulse, mengendalikan keluaran, dan berkomunikasi melalui Wi-Fi. |
| INMP441 | Mikrofon digital I2S untuk masukan audio 16 kHz. |
| Buzzer module 3 pin | Keluaran alarm lokal dengan pola sirene dua nada. Tegangan VCC mengikuti spesifikasi modul. |
| Tombol NC | Jalur pemicu manual yang dibaca melalui GPIO27 dan `INPUT_PULLUP`. |
| LED onboard GPIO2 | Indikator status lokal. |
| ESP32-CAM AI-Thinker | Kamera terpisah yang melayani status, foto, dan stream melalui HTTP. |
| Breadboard, kabel jumper, kabel USB | Perakitan prototipe, koneksi, dan pemrograman. |

**Tabel 2. Perangkat lunak dan konfigurasi**

| Perangkat lunak | Konfigurasi yang tercatat |
|---|---|
| PlatformIO dan Arduino framework | Board `esp32dev`; monitor serial 115200 baud. |
| PubSubClient | Library MQTT firmware, versi `^2.8`. |
| Edge Impulse SDK | Library inferensi tersimpan di `lib/tes_inferencing`; deploy yang dirujuk kode aktif adalah v25. |
| ESP32-CAM library | `esp32-camera ^2.0.4`. |
| Python, Streamlit, Paho MQTT, SQLite | Dashboard monitoring dan penyimpanan lokal. |
| Edge Impulse Studio | Pengelolaan data, training, dan evaluasi model. |

## BAB 4. Dataset dan Labeling

Menurut catatan teknis proyek, model menggunakan tiga label audio: `background`, `badword`, dan `help`. `background` mewakili suara normal yang bukan panggilan bantuan atau kata kasar; `help` mewakili panggilan atau teriakan minta tolong; sedangkan `badword` mewakili kategori kata kasar yang menjadi target deteksi. Audio masukan model memiliki sample rate 16.000 Hz, mono, dengan window satu detik.

Jumlah sampel, sumber perekaman, pembagian data, dan augmentasi belum dapat dipastikan dari berkas proyek yang tersedia. Dataset tidak tersimpan di repository. Informasi berikut wajib dilengkapi dari Edge Impulse, bukan diperkirakan.

**Tabel 3. Jumlah sampel dataset**

| Kelas | Training | Testing | Total |
|---|---:|---:|---:|
| `background` | [ISI: angka dari Edge Impulse] | [ISI: angka] | [ISI: angka] |
| `badword` | [ISI: angka dari Edge Impulse] | [ISI: angka] | [ISI: angka] |
| `help` | [ISI: angka dari Edge Impulse] | [ISI: angka] | [ISI: angka] |
| **Total** | [ISI] | [ISI] | [ISI: pastikan memenuhi ketentuan minimal] |

> [ISI: jelaskan alat perekam, jumlah dan lokasi sesi, cara pembersihan data, rasio train/test, serta augmentasi yang benar-benar digunakan.]

> [SISIPKAN GAMBAR: tangkapan layar Data acquisition Edge Impulse yang menampilkan label dan jumlah sampel.]

Contoh metadata segmen dan nama berkas belum dicantumkan karena berkas dataset tidak tersedia: **[ISI: tiga nama berkas asli dan kondisi perekamannya]**.

## BAB 5. Skema Rangkaian

**Tabel 4. Koneksi perangkat**

| Pin ESP32 | Komponen | Keterangan |
|---|---|---|
| 3V3 | INMP441 VDD | Mikrofon hanya menggunakan 3,3 V. |
| GND | INMP441 GND dan L/R | Ground bersama; L/R diikat ke GND untuk memilih kanal kiri. |
| GPIO26 | INMP441 SCK | I2S bit clock. |
| GPIO32 | INMP441 WS | I2S word select. |
| GPIO33 | INMP441 SD | Data audio dari mikrofon. |
| GPIO25 | Buzzer I/O | Sinyal PWM buzzer. |
| VIN/5V atau 3V3 sesuai modul | Buzzer VCC | Tegangan harus mengikuti label/spesifikasi modul. |
| GND | Buzzer GND | Ground bersama. |
| GPIO27 | Salah satu terminal tombol NC | Dibaca sebagai input dengan pull-up internal. |
| GND | Terminal tombol lainnya | Kontak NC tertutup ke ground saat tombol tidak ditekan. |
| GPIO2 | LED onboard | Indikator status. |

Tombol NC terbaca LOW ketika tidak ditekan dan HIGH ketika ditekan. Firmware menerapkan debounce 30 ms. Ketika kontak terputus, input dapat terbaca HIGH seperti kondisi tombol ditekan; konsekuensi ini perlu dinyatakan sebagai karakteristik rangkaian, bukan diklaim sebagai fitur fail-safe yang telah diuji.

> [SISIPKAN GAMBAR: diagram rangkaian berlabel pin berdasarkan Tabel 4.]
>
> [SISIPKAN GAMBAR: foto perakitan nyata dan foto ESP32-CAM. Belum tersedia pada draf ini karena perangkat fisik sedang tidak ada. Jangan mengganti foto bukti dengan gambar hasil AI.]

## BAB 6. Alur Sistem

```text
INMP441 (audio I2S) atau tombol NC
              |
              v
ESP32 membaca audio 16 kHz dan tombol
              |
              +--> pemeriksaan kualitas sinyal
              |    dan pengolahan window audio
              v
Edge Impulse: MFCC + model TFLite Int8
kelas background / badword / help
              |
      skor target >= 0,40
      dua hit label sama dalam 5 detik
              |
       +------+------+
       v             v
Buzzer + LED      Status melalui MQTT
lokal              ke Streamlit
                         |
                         +--> status, aktivitas, kontrol alarm
                         +--> ESP32-CAM melalui HTTP/MJPEG
```

Kode aktif menggunakan pembacaan I2S stereo 32-bit, pemilihan kanal dengan level sinyal lebih tinggi, filter DC, dan slice 250 ms sebagai bagian dari window model satu detik. Model inferensi berjalan pada ESP32. Dashboard menerima status lewat MQTT. Kamera tidak mengirim gambar melalui MQTT: status dan capture dilayani pada port 80, sedangkan stream MJPEG dashboard menggunakan port 82.

## BAB 7. Penjelasan Logika Program

Firmware memproses tombol, alarm, jaringan, dan audio dalam loop yang dirancang non-blocking. Tombol dibaca dengan debounce 30 ms. Saat alarm atau tombol aktif, proses inferensi dilewati agar suara buzzer tidak diproses kembali sebagai pemicu. Kode memeriksa kualitas sinyal; sinyal clipping, data yang didominasi nol, dan level yang terlalu lemah tidak diperlakukan sebagai kandidat normal.

**Tabel 5. Aturan keputusan firmware**

| Aturan | Kondisi | Tindakan yang ditetapkan kode |
|---|---|---|
| R1 | Skor `help` atau `badword` mencapai 0,40 | Mencatat kandidat deteksi. |
| R2 | Dua hit dengan label sama terjadi dalam 5 detik | Mengaktifkan alarm mikrofon selama 5 detik. |
| R3 | Label berubah atau jendela 5 detik terlewati | Rangkaian hit kandidat direset. |
| R4 | Sinyal clipping atau lebih dari separuh sampel nol | Slice ditolak dan kandidat direset. |
| R5 | Peak window di bawah 30 | Inferensi dilewati sebagai sinyal lemah. |
| R6 | Tombol NC terbaca HIGH stabil melewati debounce | Alarm manual aktif selama tombol ditekan. |
| R7 | Tombol dilepas | Alarm tombol berhenti dan state deteksi direset. |
| R8 | Perintah `silence` diterima ketika alarm aktif | Buzzer diredam; status peredaman dilaporkan. |

Alarm lokal menggunakan buzzer dua nada 2.700 Hz dan 4.000 Hz yang bergantian setiap 250 ms. LED onboard menyala selama alarm dan berkedip singkat saat siaga. Dashboard menerapkan status *latching*: alarm yang sudah diterima tetap tampil sampai dimatikan melalui dashboard.

Data status mencakup identitas perangkat, status aktif, status peredaman, sumber pemicu, dan uptime. Waktu kejadian pada dashboard menggunakan waktu komputer, bukan jam dinding dari ESP32.

## BAB 8. Hasil Training Model

Konfigurasi yang dapat diverifikasi dari kode dan metadata library adalah project Edge Impulse `tes`, deploy v25, tiga kelas (`background`, `badword`, `help`), input audio 16 kHz, window 16.000 sampel atau satu detik, dan kuantisasi Int8. Kode menggunakan alur MFCC dan inferensi berkelanjutan. Nilai evaluasi tidak tersedia di repository.

**Tabel 6. Metrik evaluasi model**

| Metrik | Hasil |
|---|---:|
| Accuracy | [ISI: dari hasil testing Edge Impulse] |
| Precision macro | [ISI: hasil atau perhitungan dari confusion matrix] |
| Recall macro | [ISI: hasil atau perhitungan dari confusion matrix] |
| F1-score macro | [ISI: hasil atau perhitungan dari confusion matrix] |
| Validation loss | [ISI: dari Edge Impulse] |

**Tabel 7. Confusion matrix**

| Aktual / Prediksi | `background` | `badword` | `help` |
|---|---:|---:|---:|
| `background` | [ISI] | [ISI] | [ISI] |
| `badword` | [ISI] | [ISI] | [ISI] |
| `help` | [ISI] | [ISI] | [ISI] |

> [SISIPKAN GAMBAR: confusion matrix asli dari Edge Impulse.]
>
> [ISI: bahas kelas yang paling sering tertukar, kemungkinan penyebab berdasarkan data, dan dampaknya terhadap penggunaan. Jangan mengisi analisis sebelum melihat matriks.]

## BAB 9. Hasil Pengujian

Rancangan pengujian mencakup kondisi siaga, pemicu `help`, pemicu `badword`, satu pemicu saja, suara non-kata, tombol NC, perintah peredaman, tampilan kamera, pemutusan jaringan, dan kegagalan input audio. Karena perangkat fisik saat ini tidak tersedia, hasil aktual setiap skenario di bawah berstatus **belum diuji ulang secara fisik**. Status ini tidak sama dengan gagal, tetapi juga tidak boleh dilaporkan sebagai lulus.

**Tabel 8. Rencana pengujian dan status bukti**

| ID | Skenario | Hasil yang diharapkan | Status saat draf |
|---|---|---|---|
| TC-1 | Kondisi siaga tanpa kata pemicu | Tidak ada alarm dan dashboard siaga. | Belum diuji ulang secara fisik. |
| TC-2 | Ucapkan `help` dua kali dalam 5 detik | Alarm aktif setelah dua hit dengan label sesuai. | Belum diuji ulang secara fisik. |
| TC-3 | Ucapkan `badword` dua kali dalam 5 detik | Alarm aktif setelah dua hit dengan label sesuai. | Belum diuji ulang secara fisik. |
| TC-4 | Satu ucapan pemicu saja | Tidak ada alarm sebelum konfirmasi kedua. | Belum diuji ulang secara fisik. |
| TC-5 | Suara keras non-kata | Tidak ada alarm jika model tidak memenuhi aturan pemicu. | Belum diuji ulang secara fisik. |
| TC-6 | Tekan lalu lepaskan tombol NC | Alarm lokal aktif saat ditekan; status dashboard mengikuti perilaku *latching*. | Belum diuji ulang secara fisik. |
| TC-7 | Matikan alarm melalui dashboard | Dashboard mengirim perintah peredaman ke perangkat. | Belum diuji ulang secara fisik. |
| TC-8 | Kamera tersedia | Dashboard menampilkan stream kamera dan fungsi capture. | Belum diuji ulang secara fisik. |
| TC-9 | Jaringan terputus ketika alarm | Alarm lokal tetap berjalan; komunikasi pulih setelah jaringan tersedia. | Belum diuji ulang secara fisik. |
| TC-10 | Data mikrofon tidak valid | Gerbang kualitas menolak data yang tidak valid. | Belum diuji ulang secara fisik. |

Pengujian dapat dilengkapi ketika board tersedia. Catat jumlah ulangan, waktu mulai deteksi, waktu buzzer aktif, waktu status muncul pada dashboard, serta bukti Serial Monitor dan dashboard. **[ISI: hasil ukur, jumlah ulangan, dan tautan/lokasi bukti setelah pengujian nyata.]**

## BAB 10. Integrasi IoT dan AI

Inferensi audio dilakukan pada ESP32 menggunakan model Edge Impulse, sedangkan status alarm dikirim melalui MQTT ke dashboard Streamlit. Firmware menggunakan broker `broker.hivemq.com:1883` dan prefix topik `pb-a8d2f6c4917e/alarm/v1`. Topik status dan availability berjalan dari perangkat ke dashboard; topik command digunakan dashboard untuk mengirim teks `silence` ke perangkat. ID perangkat dibentuk dari 12 karakter heksadesimal alamat MAC.

ESP32-CAM merupakan unit terpisah dan berkomunikasi menggunakan HTTP, bukan MQTT. Port 80 menyediakan `/status` dan `/capture`; port 82 menyediakan `/stream` berformat MJPEG. Dashboard menemukan kamera melalui mDNS atau URL yang dikonfigurasi. Tombol capture pada dashboard menyimpan satu JPEG ke folder captures.

Broker yang digunakan bersifat publik dan tidak memakai autentikasi maupun TLS. Karena itu rancangan ini hanya sesuai untuk prototipe. Pihak yang mengetahui topik dapat berpotensi membaca status atau mengirim perintah. Pengembangan untuk penggunaan nyata memerlukan broker privat, TLS, autentikasi per perangkat, dan akses dashboard yang dibatasi. Jangan memasukkan SSID, kata sandi, token, atau kredensial ke laporan.

## BAB 11. Dashboard dan Visualisasi

Dashboard Streamlit menampilkan koneksi MQTT, status siaga atau alarm, kartu perangkat, sumber pemicu, waktu terakhir terlihat, daftar aktivitas, kontrol peredaman, pengaturan label lokasi, pairing kamera, dan stream ESP32-CAM. Tampilan diperbarui melalui fragment Streamlit setiap satu detik. Suara alarm browser memerlukan aktivasi pengguna terlebih dahulu.

Dashboard saat ini belum menyediakan grafik historis dan belum memiliki mode simulasi tanpa MQTT. Selain itu, status dan label prediksi ditampilkan, tetapi gelombang audio mentah tidak ditampilkan. Kekurangan tersebut perlu ditulis sebagai keterbatasan; jangan menyatakan dashboard memenuhi persyaratan grafik historis sebelum fitur tersebut benar-benar ditambahkan dan dibuktikan.

> [SISIPKAN GAMBAR: screenshot dashboard siaga.]
>
> [SISIPKAN GAMBAR: screenshot dashboard alarm aktif dan sumber pemicu.]
>
> [SISIPKAN GAMBAR: screenshot stream ESP32-CAM, jika tersedia.]

## BAB 12. Pembagian Peran Anggota

Peran berikut masih berupa usulan berdasarkan catatan proyek dan perlu dikonfirmasi oleh masing-masing anggota sebelum dijadikan pernyataan final.

**Tabel 9. Usulan pembagian peran**

| Nama | Kontribusi yang perlu dikonfirmasi |
|---|---|
| Zaky Mubarok | Koordinasi tim, penyusunan laporan, dan penyuntingan akhir. |
| Dhanis Fathan Gunawan | Firmware ESP32, integrasi Edge Impulse, dan MQTT. |
| Muhammad Fardi Fayzul Haq | Dataset audio, training model, dan evaluasi. |
| Abdullah Sidiq | Dashboard Streamlit, kamera, pengujian, dan dokumentasi. |

**[ISI: koreksi kontribusi aktual setiap anggota dan konfirmasi tanggung jawab Stage 3.]**

## BAB 13. Kendala dan Solusi

Selama pengembangan, catatan proyek mengidentifikasi beberapa kendala teknis. Masalah pembacaan audio nol dapat berasal dari pemasangan INMP441 atau pin L/R yang tidak terhubung dengan benar. Firmware kemudian dilengkapi pembacaan stereo, pemilihan kanal dengan sinyal lebih tinggi, dan diagnostik level audio. Keluaran yang terus didominasi `background` dapat terjadi ketika masukan audio terlalu lemah; firmware melewati inferensi jika peak window berada di bawah ambang kualitas.

Buzzer yang terdengar lemah perlu diperiksa terhadap jenis buzzer dan tegangan modul. Pola PWM dua nada menggunakan `ledcWriteTone`. Koneksi dashboard yang berhenti pada status menghubungkan ditangani dengan upaya koneksi IPv4. Untuk mengurangi pemicu sesaat, aturan keputusan mensyaratkan skor minimum dan dua hit dengan label yang sama dalam lima detik.

Kendala yang masih tersisa adalah keterbatasan data dan belum tersedianya perangkat untuk pengujian ulang saat laporan ini disusun. **[ISI: tindakan dataset yang benar-benar dilakukan, misalnya perekaman tambahan atau augmentasi.]**

## BAB 14. Pengembangan Lanjutan

Dashboard dapat dikembangkan dengan grafik historis dan mode simulasi untuk memantau data tanpa koneksi perangkat. Model perlu dievaluasi dengan dataset yang lebih beragam, termasuk variasi jarak, tingkat kebisingan, dan karakteristik suara. Sistem juga dapat dikembangkan dengan broker privat dan TLS, autentikasi perangkat, catu daya permanen, enclosure, serta notifikasi kepada guru piket.

AI Assistant berbasis LLM belum diterapkan. Sebagai rencana, dashboard dapat mengirim ringkasan terstruktur berisi status perangkat, label sumber, waktu, dan riwayat alarm kepada model LLM untuk menghasilkan penjelasan dan saran pemeriksaan. LLM tidak boleh menggantikan keputusan petugas atau mengarang data yang tidak tersedia. Sistem alarm inti harus tetap berfungsi tanpa LLM maupun koneksi layanan tersebut.

## BAB 15. Kesimpulan

SafeSchool AIoT Stage 3 mengembangkan konsep tombol darurat Stage 2 menjadi rancangan sistem yang menggabungkan tombol NC, klasifikasi audio tiga kelas di ESP32, buzzer dan LED lokal, MQTT, dashboard Streamlit, serta kamera ESP32-CAM melalui HTTP. Kode proyek memuat aturan konfirmasi deteksi, diagnostik kualitas audio, kontrol peredaman, dan tampilan status perangkat.

Kesimpulan mengenai keberhasilan operasi fisik, akurasi model, dan performa end-to-end belum dapat ditetapkan dari bahan yang tersedia pada saat draf ini dibuat. Perangkat fisik, angka evaluasi Edge Impulse, serta hasil pengujian dan bukti visual perlu dilengkapi sebelum laporan dinyatakan final. Dashboard juga belum memiliki grafik historis, dan AI Assistant LLM masih merupakan rencana.

## Referensi

Jayani, D. H. (2019). *PISA: Indonesia ranks fifth highest in the world for students who are victims of bullying*. Databoks Katadata. **[ISI: URL yang tercantum di laporan Stage 2.]**

Saeed, F. S., Al Bashit, A., Viswanathan, V., & Valles, D. (2021). An initial machine learning-based victim's scream detection analysis for burning sites. *Applied Sciences, 11*(18), 8425. https://doi.org/10.3390/app11188425

Edge Impulse. (n.d.). *Edge Impulse documentation*. **[ISI: URL dokumentasi yang benar-benar digunakan.]**

Streamlit. (n.d.). *Streamlit documentation*. **[ISI: URL dokumentasi yang benar-benar digunakan.]**

## Lampiran yang Perlu Dilengkapi

- Screenshot Edge Impulse: kelas dan jumlah sampel, hasil evaluasi, serta confusion matrix.
- Screenshot dashboard siaga, alarm aktif, dan kamera bila tersedia.
- Foto perangkat asli atau diagram rangkaian yang diberi label jelas sebagai diagram.
- Log Serial Monitor dan hasil uji fisik dengan tanggal, jumlah ulangan, serta status aktual.
- Link video demo dan repository bila memang tersedia.
- Konfirmasi pembagian peran anggota.