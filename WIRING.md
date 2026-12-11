# Panduan Sambungan Pin — ESP32 DevKit

Project: **Deteksi Scream (Edge Impulse) + Alarm Buzzer + Tombol**

---

## 1. Ringkasan pin

| Fungsi | Pin ESP32 | Perangkat |
|---|---|---|
| I2S BCLK / SCK | **GPIO 26** | INMP441 SCK |
| I2S WS / LRCLK | **GPIO 32** | INMP441 WS |
| I2S DATA / SD | **GPIO 33** | INMP441 SD |
| Buzzer | **GPIO 25** | Buzzer I/O |
| Tombol | **GPIO 27** | Tombol NC ke GND |

Power:

| Jalur | Keterangan |
|---|---|
| INMP441 VDD | **3V3** (jangan 5V) |
| INMP441 GND | GND |
| INMP441 L/R | **GND** |
| Buzzer VCC | **5V/VIN** (lebih kencang) atau 3V3 |
| Buzzer GND | GND |
| Tombol | satu kaki ke GPIO 27, satu kaki ke GND |

> Semua GND harus tersambung ke GND ESP32 yang sama.

---

## 2. INMP441 → ESP32

| INMP441 | ESP32 DevKit | Keterangan |
|---|---|---|
| VDD | **3V3** | Jangan 5V |
| GND | **GND** | |
| L/R | **GND** | Pilih channel kiri; jangan mengambang |
| SCK | **GPIO 26** | Bit clock |
| WS | **GPIO 32** | Word select |
| SD | **GPIO 33** | Data mic → ESP32 |

> Pin **L/R wajib** ke GND (atau VDD, firmware otomatis memilih channel).
> Jangan dibiarkan mengambang.
>
> **Solder** header/kabel ke module INMP441. Kalau hanya ditempel atau
> dimasukkan jumper longgar, ESP32 akan membaca 0 semua.

---

## 3. Buzzer module → ESP32

| Buzzer | ESP32 DevKit | Keterangan |
|---|---|---|
| VCC | **5V / VIN** | Paling kencang. Bisa 3V3 kalau modul 3.3V-only |
| GND | **GND** | |
| I/O | **GPIO 25** | Sinyal kontrol |

> Urutan pin module bisa berbeda. Baca label di PCB: **VCC, I/O, GND**.
>
> Firmware memakai nada LEDC (`ledcWriteTone`, PWM 50%) dengan sirene dua nada
> 2700 Hz ↔ 4000 Hz. Ini cocok untuk **passive buzzer**.
>
> Kalau buzzer hanya berbunyi "klik/tik" dan tidak ada nada, kemungkinan itu
> **active buzzer** yang butuh sinyal HIGH terus; beri tahu saya untuk
> menyesuaikan drive-nya.
>
> Kalau buzzer malah **bunyi terus saat idle**, berarti module-nya
> **active-low**.

---

## 4. Tombol NC → ESP32

| Tombol | ESP32 DevKit | Keterangan |
|---|---|---|
| Kaki 1 | **GPIO 27** | `INPUT_PULLUP` di firmware |
| Kaki 2 | **GND** | |

Firmware memakai tombol **NC (normally closed)**, misalnya EWIG ZB2-BE102:

| Kondisi tombol | Kontak | GPIO 27 |
|---|---|---|
| Tidak ditekan | tertutup ke GND | **LOW** |
| Ditekan | terbuka | **HIGH** |

> Kalau tombol yang kamu punya **NO (normally open)** biasa, logikanya
> terbalik: diam = HIGH, ditekan = LOW. Beri tahu saya kalau tombolnya NO.

---

## 5. Diagram

```
                    ESP32 DevKit
                 ┌───────────────┐
   INMP441       │               │
   VDD  ────────►│ 3V3           │
   GND  ────────►│ GND           │
   L/R  ────────►│ GND           │
   SCK  ────────►│ GPIO 26       │
   WS   ────────►│ GPIO 32       │
   SD   ────────►│ GPIO 33       │
                 │               │
   Buzzer        │               │
   VCC  ────────►│ 5V / VIN      │
   GND  ────────►│ GND           │
   I/O  ────────►│ GPIO 25       │
                 │               │
   Tombol NC     │               │
   kaki 1 ──────►│ GPIO 27       │
   kaki 2 ──────►│ GND           │
                 └───────────────┘
```

---

## 6. Kenapa pin-nya begini?

- **GPIO 25** dipakai buzzer karena sama dengan kode tim (`sic1`).
- **GPIO 27** dipakai tombol karena sama dengan kode tim (`sic1`).
- **GPIO 32** dipakai WS mic karena GPIO 25 sudah dipakai buzzer.
- **GPIO 26** dan **GPIO 33** tetap seperti wiring mic sebelumnya.

Kalau kamu mau pindah pin, ubah bagian ini di `src/main.cpp`:

```cpp
#define PIN_I2S_BCLK 26
#define PIN_I2S_WS   32
#define PIN_I2S_DIN  33
#define PIN_BUZZER   25
#define PIN_BUTTON   27
```

---

## 7. Checklist sebelum upload

- [ ] INMP441 sudah **disolder** (bukan hanya ditempel).
- [ ] VDD mic ke **3V3**, bukan 5V.
- [ ] L/R mic ke **GND**.
- [ ] SCK → GPIO 26, WS → GPIO 32, SD → GPIO 33.
- [ ] Buzzer VCC ke **5V/VIN** (atau 3V3), GND ke GND, I/O ke GPIO 25.
- [ ] Tombol NC: GPIO 27 ↔ GND.
- [ ] Semua GND jadi satu.
- [ ] Upload: `pio run -t upload`
- [ ] Monitor: `pio device monitor` (115200)

---

## 8. Perilaku alarm

- **Suara keras ≥ `ALARM_THRESHOLD`** → alarm berbunyi **5 detik**.
- **Tombol ditahan** → alarm berbunyi selama ditahan.
- **Tombol dilepas** → alarm dan buzzer langsung berhenti, termasuk alarm
  mikrofon yang sedang berjalan.
- Saat alarm berbunyi, inference di-pause supaya suara buzzer tidak memicu
  deteksi scream palsu.

Suara alarm sekarang satu pola bawaan di `src/main.cpp`: sirene dua nada
**2700 Hz ↔ 4000 Hz** setiap 250 ms. Tidak ada lagi pilihan varian suara.

> Untuk kamera, lihat folder `camera/`. Itu project PlatformIO terpisah untuk
> **ESP32-CAM** dan tidak memakai pin ESP32 DevKit di atas.
