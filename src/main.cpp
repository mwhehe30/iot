/*
 * ============================================================
 *  DETEKSI SUARA "HELP" & "BADWORD" (Edge Impulse TinyML) + ALARM - ESP32
 * ============================================================
 *
 *  Model Edge Impulse ("tes" v25):
 *    - 16000 Hz, window 1 detik (16000 sample)
 *    - Label model: "background", "badword", "help"
 *
 *  Wiring:
 *    INMP441 VDD -> 3.3V  (JANGAN 5V)
 *    INMP441 GND -> GND
 *    INMP441 L/R -> GND   (channel kiri)
 *    INMP441 SCK -> GPIO 26
 *    INMP441 WS  -> GPIO 32
 *    INMP441 SD  -> GPIO 33
 *
 *    Buzzer VCC -> 5V/VIN
 *    Buzzer GND -> GND
 *    Buzzer I/O -> GPIO 25
 *
 *    Tombol NC  -> GPIO 27 dan GND
 */

#include <Arduino.h>
#include <cstring>
#include <tes_inferencing.h>
#include "ESP_I2S.h"
#include "mqtt_alarm.h"

/* ---------------- Konfigurasi ---------------- */
#define PIN_I2S_BCLK 26  // INMP441 SCK
#define PIN_I2S_WS   32  // INMP441 WS
#define PIN_I2S_DIN  33  // INMP441 SD
#define PIN_BUZZER     25  // Buzzer
#define PIN_BUTTON     27  // Tombol NC ke GND
#define PIN_STATUS_LED 2   // LED onboard ESP32 DevKit

#define MODEL_TARGET_LABEL_HELP    "help"
#define MODEL_TARGET_LABEL_BADWORD "badword"
#define TRIGGER_THRESHOLD          0.40f     // Ambang batas skor deteksi suara
#define REQUIRED_CONSECUTIVE_HITS  2         // Butuh 2x deteksi...
#define HIT_WINDOW_MS              5000      // ...dalam jendela 5 detik

#define ALARM_DURATION     5000      // Durasi alarm (5 detik)
#define BUTTON_DEBOUNCE_MS 30
#define MIC_SHIFT          16        // Gain 24-bit -> int16 (16 = 1x, cegah clipping)

/* ---------------- Buffer / state ---------------- */
static I2SClass i2s;
static AlarmMqtt mqttAlarm;

static int16_t audio_slice[EI_CLASSIFIER_SLICE_SIZE];
// 256 frame stereo x 2 channel x 4 byte = 2048 byte
static int32_t raw_buffer[512];

static float dc_prev_in = 0.0f;
static float dc_out = 0.0f;
static bool dc_ready = false;
static bool last_active_right = false;
static int32_t last_slice_peak = 0;
static float last_slice_rms = 0.0f;
static size_t last_slice_zeros = 0;
static int32_t recent_slice_peaks[EI_CLASSIFIER_SLICES_PER_MODEL_WINDOW] = {0};
static size_t recent_peak_idx = 0;
static uint8_t warmup_slices_remaining =
    EI_CLASSIFIER_SLICES_PER_MODEL_WINDOW - 1;

// State untuk Alarm & Tombol
static bool isAlarmActive = false;
static unsigned long alarmStartTime = 0;
static bool alarmWasActive = false;
static bool buttonPressed = false;
static bool buttonLastRaw = false;
static bool buttonInitialized = false;
static unsigned long buttonLastChangeMs = 0;
static unsigned long micTriggerBlockedUntil = 0;
static unsigned long lastWeakSignalLogMs = 0;
static unsigned long lastInvalidSignalLogMs = 0;
static uint8_t consecutiveHits = 0;
static const char *firstHitLabel = nullptr;
static unsigned long firstHitMs = 0;
static const char *activeMicSource = "mic (help)";

/* ---------------- Helper label sumber deteksi ---------------- */
static void resetDetectionStreak() {
    consecutiveHits = 0;
    firstHitLabel = nullptr;
    firstHitMs = 0;
}

static const char *resolveMicSource(const char *firstLabel,
                                    const char *secondLabel) {
    bool hasHelp =
        (firstLabel != nullptr &&
         strcmp(firstLabel, MODEL_TARGET_LABEL_HELP) == 0) ||
        (secondLabel != nullptr &&
         strcmp(secondLabel, MODEL_TARGET_LABEL_HELP) == 0);
    bool hasBadword =
        (firstLabel != nullptr &&
         strcmp(firstLabel, MODEL_TARGET_LABEL_BADWORD) == 0) ||
        (secondLabel != nullptr &&
         strcmp(secondLabel, MODEL_TARGET_LABEL_BADWORD) == 0);

    if (hasHelp && hasBadword) {
        return "mic (help/badword)";
    }
    if (hasBadword) {
        return "mic (badword)";
    }
    return "mic (help)";
}

static void restartClassifierWindow() {
    run_classifier_init();
    warmup_slices_remaining = EI_CLASSIFIER_SLICES_PER_MODEL_WINDOW - 1;
    for (size_t i = 0; i < EI_CLASSIFIER_SLICES_PER_MODEL_WINDOW; i++) {
        recent_slice_peaks[i] = 0;
    }
    recent_peak_idx = 0;
}

static void resetContinuousState() {
    resetDetectionStreak();
    restartClassifierWindow();
}

static int32_t rollingWindowPeak() {
    int32_t max_peak = 0;
    for (size_t i = 0; i < EI_CLASSIFIER_SLICES_PER_MODEL_WINDOW; i++) {
        if (recent_slice_peaks[i] > max_peak) {
            max_peak = recent_slice_peaks[i];
        }
    }
    return max_peak;
}

/* ---------------- Callback Edge Impulse ---------------- */
static int audioGetData(size_t offset, size_t length, float *out_ptr) {
    numpy::int16_to_float(&audio_slice[offset], out_ptr, length);
    return 0;
}

/* ---------------- Tombol NC ---------------- */
static void updateButton(unsigned long now) {
    bool rawPressed = digitalRead(PIN_BUTTON) == HIGH;

    if (!buttonInitialized) {
        buttonInitialized = true;
        buttonLastRaw = rawPressed;
        buttonLastChangeMs = now;
    }

    if (rawPressed != buttonLastRaw) {
        buttonLastRaw = rawPressed;
        buttonLastChangeMs = now;
    }

    if (now - buttonLastChangeMs >= BUTTON_DEBOUNCE_MS &&
        buttonPressed != buttonLastRaw) {
        buttonPressed = buttonLastRaw;
        if (!buttonPressed) {
            micTriggerBlockedUntil = now + 1000;
            // Tombol dilepas: hentikan juga alarm mikrofon yang sedang berjalan.
            isAlarmActive = false;
            resetDetectionStreak();
        }
        Serial.println(buttonPressed ? ">>> TOMBOL DITEKAN <<<"
                                     : ">>> TOMBOL DILEPAS <<<");
    }
}

/* ---------------- Update tombol, alarm, MQTT, dan buzzer ---------------- */
static unsigned long serviceSystem(bool allowNetwork = true) {
    unsigned long now = millis();
    updateButton(now);

    if (isAlarmActive && (now - alarmStartTime >= ALARM_DURATION)) {
        isAlarmActive = false;
        Serial.println(">>> ALARM SELESAI <<<");
    }

    bool alarmActive = isAlarmActive || buttonPressed;
    unsigned long networkDurationMs = 0;
    if (allowNetwork) {
        const char *source =
            buttonPressed ? "button" : (isAlarmActive ? activeMicSource : "none");
        unsigned long t0 = millis();
        mqttAlarm.loop(alarmActive, source);
        networkDurationMs = millis() - t0;
    }

    digitalWrite(PIN_STATUS_LED,
                 (alarmActive || (now % 2000) < 60) ? HIGH : LOW);

    bool buzzerEnabled = alarmActive && !mqttAlarm.isSilenced();
    if (buzzerEnabled) {
        int freq = ((now / 250) % 2 == 0) ? 2700 : 4000;
        ledcWriteTone(PIN_BUZZER, freq);
    } else {
        ledcWrite(PIN_BUZZER, 0);
    }
    return networkDurationMs;
}

/* ---------------- Filter DC offset INMP441 ---------------- */
static int16_t filterDcSample(int32_t raw) {
    // raw = 24-bit yang di-align ke kiri pada slot 32-bit
    float x = static_cast<float>(raw >> 8);

    if (!dc_ready) {
        dc_prev_in = x;
        dc_out = 0.0f;
        dc_ready = true;
    }
    dc_out = x - dc_prev_in + 0.995f * dc_out;
    dc_prev_in = x;

    constexpr float scale = static_cast<float>(1 << (MIC_SHIFT - 8));
    long sample = lroundf(dc_out / scale);
    if (sample > 32767) {
        sample = 32767;
    } else if (sample < -32768) {
        sample = -32768;
    }
    return static_cast<int16_t>(sample);
}

/* ---------------- Pilih channel stereo aktif & konversi ---------------- */
static bool detectActiveChannel(size_t frames) {
    int64_t sum_l = 0;
    int64_t sum_r = 0;
    for (size_t i = 0; i < frames; i++) {
        int32_t l = raw_buffer[2 * i];
        int32_t r = raw_buffer[2 * i + 1];
        sum_l += (l < 0) ? -static_cast<int64_t>(l) : static_cast<int64_t>(l);
        sum_r += (r < 0) ? -static_cast<int64_t>(r) : static_cast<int64_t>(r);
    }
    bool use_right = (sum_r > sum_l);
    if (use_right != last_active_right) {
        last_active_right = use_right;
        dc_ready = false;
    }
    return use_right;
}

/* ---------------- Buang data lama di buffer I2S ---------------- */
static void flushI2s() {
    size_t frames_to_drop = EI_CLASSIFIER_FREQUENCY / 2;
    const size_t max_frames =
        sizeof(raw_buffer) / (2 * sizeof(raw_buffer[0]));

    while (frames_to_drop > 0) {
        size_t frames = (frames_to_drop < max_frames) ? frames_to_drop
                                                      : max_frames;
        size_t got = i2s.readBytes(reinterpret_cast<char *>(raw_buffer),
                                   frames * 2 * sizeof(int32_t));
        size_t got_frames = got / (2 * sizeof(int32_t));
        if (got_frames == 0) {
            break;
        }

        bool use_right = detectActiveChannel(got_frames);
        for (size_t i = 0; i < got_frames; i++) {
            // Hangatkan filter DC selama flush supaya awal window bersih.
            filterDcSample(raw_buffer[2 * i + (use_right ? 1 : 0)]);
        }

        frames_to_drop = (got_frames < frames_to_drop)
                             ? (frames_to_drop - got_frames)
                             : 0;
        serviceSystem(false);
    }
}

/* ---------------- Rekam 1 slice audio (250 ms) ---------------- */
static size_t recordAudioSlice() {
    size_t total = 0;
    size_t zeros = 0;
    int32_t peak = 0;
    int64_t sum_sq = 0;
    unsigned long last_data_ms = millis();
    const size_t max_frames =
        sizeof(raw_buffer) / (2 * sizeof(raw_buffer[0]));

    while (total < EI_CLASSIFIER_SLICE_SIZE) {
        size_t remaining = EI_CLASSIFIER_SLICE_SIZE - total;
        size_t frames = (remaining < max_frames) ? remaining : max_frames;

        size_t got = i2s.readBytes(reinterpret_cast<char *>(raw_buffer),
                                   frames * 2 * sizeof(int32_t));
        size_t got_frames = got / (2 * sizeof(int32_t));

        if (got_frames == 0) {
            if (millis() - last_data_ms > 2000) {
                Serial.println("ERROR: I2S tidak mengirim data. Cek wiring mic!");
                return 0;
            }
            delay(1);
            serviceSystem(false);
            continue;
        }

        last_data_ms = millis();
        bool use_right = detectActiveChannel(got_frames);

        for (size_t i = 0; i < got_frames; i++) {
            int32_t raw_sample = raw_buffer[2 * i + (use_right ? 1 : 0)];
            if (raw_sample == 0) {
                zeros++;
            }
            int16_t sample = filterDcSample(raw_sample);
            audio_slice[total + i] = sample;

            int32_t abs_s = (sample < 0) ? -static_cast<int32_t>(sample)
                                         : static_cast<int32_t>(sample);
            if (abs_s > peak) {
                peak = abs_s;
            }
            sum_sq += static_cast<int64_t>(sample) * sample;
        }

        total += got_frames;
        serviceSystem(false);

        if (isAlarmActive || buttonPressed) {
            return 0;
        }
    }

    last_slice_peak = peak;
    last_slice_zeros = zeros;
    last_slice_rms = sqrtf(static_cast<float>(sum_sq) /
                           static_cast<float>(EI_CLASSIFIER_SLICE_SIZE));
    recent_slice_peaks[recent_peak_idx] = peak;
    recent_peak_idx =
        (recent_peak_idx + 1) % EI_CLASSIFIER_SLICES_PER_MODEL_WINDOW;
    return total;
}

/* ---------------- Setup ---------------- */
void setup() {
    Serial.begin(115200);
    delay(500);

    pinMode(PIN_BUTTON, INPUT_PULLUP);
    pinMode(PIN_STATUS_LED, OUTPUT);
    digitalWrite(PIN_STATUS_LED, LOW);
    mqttAlarm.begin();

    ledcAttach(PIN_BUZZER, 2000, 8);
    ledcWrite(PIN_BUZZER, 0);

    Serial.println();
    Serial.println("==========================================");
    Serial.printf("   DETEKSI \"%s\" / \"%s\" (Edge Impulse)\n",
                  MODEL_TARGET_LABEL_HELP, MODEL_TARGET_LABEL_BADWORD);
    Serial.println("==========================================");
    Serial.printf("Model      : %s (v%d)\n", EI_CLASSIFIER_PROJECT_NAME,
                  EI_CLASSIFIER_PROJECT_DEPLOY_VERSION);
    Serial.printf("Target     : \"%s\", \"%s\" (%dx dalam %d detik)\n",
                  MODEL_TARGET_LABEL_HELP, MODEL_TARGET_LABEL_BADWORD,
                  REQUIRED_CONSECUTIVE_HITS, HIT_WINDOW_MS / 1000);
    Serial.printf("Sample rate: %d Hz (%d ms/window, slice %d ms)\n",
                  EI_CLASSIFIER_FREQUENCY,
                  EI_CLASSIFIER_RAW_SAMPLE_COUNT * 1000 / EI_CLASSIFIER_FREQUENCY,
                  EI_CLASSIFIER_SLICE_SIZE * 1000 / EI_CLASSIFIER_FREQUENCY);
    Serial.printf("Threshold  : %.2f\n", TRIGGER_THRESHOLD);
    Serial.println("------------------------------------------");

    i2s.setPins(PIN_I2S_BCLK, PIN_I2S_WS, -1, PIN_I2S_DIN);
    while (!i2s.begin(I2S_MODE_STD, EI_CLASSIFIER_FREQUENCY,
                      I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO,
                      I2S_STD_SLOT_BOTH)) {
        Serial.println("ERROR: I2S gagal dimulai, mencoba ulang 1 detik lagi...");
        i2s.end();
        for (int i = 0; i < 10; i++) {
            digitalWrite(PIN_STATUS_LED, (i % 2 == 0) ? HIGH : LOW);
            serviceSystem();
            delay(100);
        }
        i2s.setPins(PIN_I2S_BCLK, PIN_I2S_WS, -1, PIN_I2S_DIN);
    }

    flushI2s();
    resetContinuousState();

    Serial.printf(
        "Mic siap. Ucapkan \"%s\" atau \"%s\" %dx dalam %d detik untuk memicu deteksi...\n\n",
        MODEL_TARGET_LABEL_HELP, MODEL_TARGET_LABEL_BADWORD,
        REQUIRED_CONSECUTIVE_HITS, HIT_WINDOW_MS / 1000);
}

/* ---------------- Loop ---------------- */
void loop() {
    unsigned long networkMs = serviceSystem(true);

    // Saat alarm aktif, jangan jalankan inference agar suara sirene tidak
    // memicu deteksi ulang.
    if (isAlarmActive || buttonPressed) {
        alarmWasActive = true;
        resetDetectionStreak();
        delay(10);
        return;
    }

    if (alarmWasActive) {
        alarmWasActive = false;
        flushI2s();
        resetContinuousState();
    } else if (networkMs > 50) {
        // Jaringan sempat lambat: reset window classifier saja, jangan
        // hapus hit yang sedang menunggu pasangan dalam jendela 5 detik.
        flushI2s();
        restartClassifierWindow();
    }

    size_t recorded = recordAudioSlice();
    if (recorded < EI_CLASSIFIER_SLICE_SIZE) {
        if (isAlarmActive || buttonPressed) {
            alarmWasActive = true;
        }
        resetDetectionStreak();
        delay(10);
        return;
    }

    // Gate kualitas sinyal: data yang clipping atau didominasi nol adalah
    // audio rusak (kabel longgar / L-R floating) dan tidak boleh
    // diklasifikasikan karena bisa memicu false alarm.
    const bool sliceClipped = last_slice_peak >= 32000;
    const bool sliceTooManyZeros =
        last_slice_zeros > (EI_CLASSIFIER_SLICE_SIZE / 2);
    if (sliceClipped || sliceTooManyZeros) {
        resetDetectionStreak();
        unsigned long now = millis();
        if (now - lastInvalidSignalLogMs >= 1000) {
            lastInvalidSignalLogMs = now;
            Serial.printf(
                "[MIC] Sinyal tidak valid (%s%s%s): peak=%ld rms=%.0f "
                "zeros=%lu ch=%s. Cek wiring mic / pin L-R.\n",
                sliceClipped ? "clipping" : "",
                (sliceClipped && sliceTooManyZeros) ? " + " : "",
                sliceTooManyZeros ? "banyak nol" : "",
                static_cast<long>(last_slice_peak), last_slice_rms,
                static_cast<unsigned long>(last_slice_zeros),
                last_active_right ? "R" : "L");
        }
        return;
    }

    signal_t signal;
    signal.total_length = EI_CLASSIFIER_SLICE_SIZE;
    signal.get_data = &audioGetData;

    ei_impulse_result_t result = {0};
    EI_IMPULSE_ERROR err = run_classifier_continuous(&signal, &result, false);
    if (err != EI_IMPULSE_OK) {
        resetContinuousState();
        Serial.printf("ERROR: Gagal menjalankan classifier (%d)\n", err);
        delay(100);
        return;
    }

    if (warmup_slices_remaining > 0) {
        warmup_slices_remaining--;
        return;
    }

    const char *ch_name = last_active_right ? "R" : "L";
    int32_t window_peak = rollingWindowPeak();
    if (window_peak < 30) {
        // Jangan reset hit di sini; biarkan jendela 5 detik yang
        // menentukan supaya jeda diam singkat tidak membatalkan hit.
        unsigned long now = millis();
        if (now - lastWeakSignalLogMs >= 5000) {
            lastWeakSignalLogMs = now;
            Serial.printf(
                "[SUARA] Sinyal mic terlalu lemah / diam (peak=%ld ch=%s).\n",
                static_cast<long>(window_peak), ch_name);
        }
        return;
    }

    float help_score = 0.0f;
    float badword_score = 0.0f;
    float background_score = 0.0f;
    for (size_t i = 0; i < EI_CLASSIFIER_LABEL_COUNT; i++) {
        if (strcmp(result.classification[i].label, MODEL_TARGET_LABEL_HELP) == 0) {
            help_score = result.classification[i].value;
        } else if (strcmp(result.classification[i].label,
                          MODEL_TARGET_LABEL_BADWORD) == 0) {
            badword_score = result.classification[i].value;
        } else if (strcmp(result.classification[i].label, "background") == 0) {
            background_score = result.classification[i].value;
        }
    }

    const char *detected_label = nullptr;
    float detected_score = 0.0f;
    if (help_score >= TRIGGER_THRESHOLD || badword_score >= TRIGGER_THRESHOLD) {
        if (help_score >= badword_score) {
            detected_label = MODEL_TARGET_LABEL_HELP;
            detected_score = help_score;
        } else {
            detected_label = MODEL_TARGET_LABEL_BADWORD;
            detected_score = badword_score;
        }
    }

    unsigned long now = millis();
    bool micDetectionEnabled =
        !buttonPressed && static_cast<long>(now - micTriggerBlockedUntil) >= 0;

    if (detected_label != nullptr && micDetectionEnabled) {
        // Hit harus label yang sama dan masih di dalam jendela waktu.
        const bool windowExpired =
            (consecutiveHits == 0) || (firstHitLabel == nullptr) ||
            (now - firstHitMs > HIT_WINDOW_MS);
        const bool labelChanged =
            (firstHitLabel != nullptr) &&
            (strcmp(firstHitLabel, detected_label) != 0);

        if (windowExpired || labelChanged) {
            consecutiveHits = 0;
            firstHitLabel = nullptr;
        }

        if (consecutiveHits == 0) {
            firstHitLabel = detected_label;
            firstHitMs = now;
        }

        consecutiveHits++;
        if (consecutiveHits < REQUIRED_CONSECUTIVE_HITS) {
            Serial.printf(
                "[SUARA] Kandidat %d/%d: %s (skor: %.2f | help: %.2f | badword: %.2f | bg: %.2f) | jendela %lu/%lu ms | peak=%ld rms=%.0f ch=%s\n",
                consecutiveHits, REQUIRED_CONSECUTIVE_HITS, detected_label,
                detected_score, help_score, badword_score, background_score,
                now - firstHitMs, static_cast<unsigned long>(HIT_WINDOW_MS),
                static_cast<long>(last_slice_peak), last_slice_rms, ch_name);
        } else {
            const unsigned long hitElapsed = now - firstHitMs;
            activeMicSource = resolveMicSource(firstHitLabel, detected_label);
            resetDetectionStreak();
            isAlarmActive = true;
            alarmStartTime = now;
            Serial.printf(
                ">>> TERDETEKSI %dx (%s) dalam %lu ms! ALARM %d DETIK <<<\n",
                REQUIRED_CONSECUTIVE_HITS, activeMicSource, hitElapsed,
                ALARM_DURATION / 1000);
            serviceSystem();
        }
    } else {
        // Background tidak langsung membatalkan hit pertama; biarkan
        // jendela waktu yang menentukan. Ini memungkinkan ucapan kedua
        // sampai 5 detik setelah ucapan pertama.
        if (consecutiveHits > 0 && (now - firstHitMs > HIT_WINDOW_MS)) {
            resetDetectionStreak();
        }
        Serial.printf(
            "[SUARA] background (%.2f) | help (%.2f) | badword (%.2f) | peak=%ld rms=%.0f zeros=%lu ch=%s\n",
            background_score, help_score, badword_score,
            static_cast<long>(last_slice_peak), last_slice_rms,
            static_cast<unsigned long>(last_slice_zeros), ch_name);
    }
}
