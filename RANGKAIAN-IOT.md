# Rangkaian Alarm IoT

Panduan ini untuk ESP32 DevKit, mikrofon INMP441, buzzer 3-pin, dan tombol NC.

## Komponen

- ESP32 DevKit
- Mikrofon INMP441
- Buzzer module 3-pin: VCC, I/O, GND
- Tombol NC (normally closed)
- Kabel jumper
- Kabel USB untuk daya dan upload program

## Sambungan kabel

| Dari | Ke | Catatan |
|---|---|---|
| INMP441 VDD | ESP32 3V3 | Jangan sambungkan ke 5V |
| INMP441 GND | ESP32 GND | Ground bersama |
| INMP441 L/R | ESP32 GND | Memilih channel kiri; jangan dibiarkan lepas |
| INMP441 SCK | ESP32 GPIO 26 | Clock mikrofon |
| INMP441 WS | ESP32 GPIO 32 | Word select mikrofon |
| INMP441 SD | ESP32 GPIO 33 | Data audio ke ESP32 |
| Buzzer I/O | ESP32 GPIO 25 | Sinyal pengendali buzzer |
| Buzzer GND | ESP32 GND | Ground bersama |
| Buzzer VCC | ESP32 3V3 atau VIN/5V | Ikuti tegangan yang tertulis pada modul buzzer |
| Tombol NC | ESP32 GPIO 27 | Satu terminal tombol ke GPIO ini |
| COM tombol | ESP32 GND | Gunakan terminal COM dan NC, bukan NO |

Semua sambungan GND harus bertemu ke GND ESP32 yang sama.

## Diagram sederhana

```text
MIKROFON INMP441                 ESP32 DevKit
----------------                 ------------
VDD  --------------------------> 3V3
GND  --------------------------> GND
L/R  --------------------------> GND
SCK  --------------------------> GPIO 26
WS   --------------------------> GPIO 32
SD   --------------------------> GPIO 33

BUZZER 3-PIN                    ESP32 DevKit
------------                    ------------
I/O  --------------------------> GPIO 25
GND  --------------------------> GND
VCC  --------------------------> 3V3 atau VIN/5V sesuai label modul

TOMBOL NC                       ESP32 DevKit
----------                      ------------
NC   --------------------------> GPIO 27
COM  --------------------------> GND
```

## Cara kerja tombol

Firmware memakai `INPUT_PULLUP` dan tombol NC:

- Tombol dilepas: kontak NC tersambung ke GND, terbaca LOW.
- Tombol ditekan: kontak NC terbuka, terbaca HIGH, alarm aktif.
- Dashboard dapat mengirim perintah **Matikan alarm** khusus ke modul tersebut.

Kalau tombolmu bertipe NO (normally open), rangkaian dan logika program ini
tidak cocok tanpa perubahan.

## Koneksi IoT

Wi-Fi dan MQTT tidak memakai kabel tambahan. ESP32 tersambung ke Wi-Fi, lalu
mengirim status alarm melalui broker MQTT ke dashboard. Dashboard harus dibuka
di komputer yang memiliki koneksi internet. Kredensial Wi-Fi diatur di
`include/secrets.h`.

## Kamera ESP32-CAM (perangkat terpisah)

ESP32-CAM **tidak disambungkan dengan kabel** ke modul tombol. Kamera cukup
diberi daya dan dihubungkan ke Wi-Fi yang sama. Pasangan kamera dengan modul
tombol dibuat di dashboard, lalu snapshot JPEG dikirim lewat MQTT saat alarm
modul tersebut aktif.

## Periksa sebelum menyalakan

1. Pastikan VDD INMP441 hanya ke 3V3.
2. Pastikan GND mic, buzzer, tombol, dan ESP32 tersambung bersama.
3. Pastikan VCC buzzer sesuai spesifikasi modulnya.
4. Pastikan tombol menggunakan terminal NC dan COM.
5. Upload firmware, lalu buka dashboard untuk melihat status modul.

## Pin firmware

| Fungsi | GPIO |
|---|---:|
| INMP441 SCK | 26 |
| INMP441 WS | 32 |
| INMP441 SD | 33 |
| Buzzer I/O | 25 |
| Tombol NC | 27 |