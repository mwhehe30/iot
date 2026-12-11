#include "mqtt_alarm.h"

#include <esp_system.h>

#include "secrets.h"

void AlarmMqtt::begin() {
    char mac[13];
    snprintf(mac, sizeof(mac), "%012llX",
             static_cast<unsigned long long>(ESP.getEfuseMac()));
    deviceId_ = mac;
    stateTopic_ = String(MQTT_TOPIC_PREFIX) + "/" + deviceId_ + "/state";
    availabilityTopic_ =
        String(MQTT_TOPIC_PREFIX) + "/" + deviceId_ + "/availability";
    commandTopic_ = String(MQTT_TOPIC_PREFIX) + "/" + deviceId_ + "/command";

    client_.setServer(MQTT_HOST, MQTT_PORT);
    client_.setBufferSize(256);
    client_.setSocketTimeout(1);
    client_.setCallback([this](char *topic, uint8_t *payload,
                               unsigned int length) {
        handleMessage(topic, payload, length);
    });

    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    lastWifiAttemptMs_ = millis();

    Serial.printf("[WiFi] Menghubungkan ke jaringan tersimpan; ID perangkat %s\n",
                  deviceId_.c_str());
}

void AlarmMqtt::loop(bool alarmActive, const char *source) {
    unsigned long now = millis();

    if (WiFi.status() != WL_CONNECTED) {
        if (now - lastWifiAttemptMs_ >= 30000) {
            lastWifiAttemptMs_ = now;
            // Putuskan percobaan lama yang mungkin masih menggantung sebelum
            // memulai ulang koneksi agar tidak memicu error "sta is connecting".
            WiFi.disconnect(false);
            WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
        }
        return;
    }

    if (!client_.connected() && now - lastMqttAttemptMs_ >= 5000) {
        lastMqttAttemptMs_ = now;
        connectMqtt();
    }

    if (!client_.connected()) {
        return;
    }

    client_.loop();

    if (silenceRequested_ && alarmActive) {
        silenced_ = true;
        silenceRequested_ = false;
    }
    if (!alarmActive) {
        silenced_ = false;
        silenceRequested_ = false;
    }

    String currentSource(source);
    if (!hasPublishedState_ || alarmActive != lastAlarmActive_ ||
        currentSource != lastSource_ || silenced_ != lastSilenced_ ||
        now - lastStatePublishMs_ >= 15000) {
        publishState(alarmActive, source);
    }
}

void AlarmMqtt::handleMessage(char *topic, uint8_t *payload,
                              unsigned int length) {
    if (commandTopic_ != topic || length != 6 ||
        memcmp(payload, "silence", 6) != 0) {
        return;
    }
    silenceRequested_ = true;
}

void AlarmMqtt::connectMqtt() {
    String clientId = "alarm-" + deviceId_;
    Serial.printf("[MQTT] Menghubungkan ke %s:%d...\n", MQTT_HOST, MQTT_PORT);

    if (!client_.connect(clientId.c_str(), availabilityTopic_.c_str(), 1, true,
                         "offline")) {
        Serial.printf("[MQTT] Gagal, status %d\n", client_.state());
        return;
    }

    client_.subscribe(commandTopic_.c_str(), 1);
    client_.publish(availabilityTopic_.c_str(), "online", true);
    Serial.println("[MQTT] Terhubung ke broker publik.");
    hasPublishedState_ = false;
}

void AlarmMqtt::publishState(bool alarmActive, const char *source) {
    char payload[160];
    snprintf(payload, sizeof(payload),
             "{\"device_id\":\"%s\",\"active\":%s,\"silenced\":%s,\"source\":\"%s\",\"uptime_ms\":%lu}",
             deviceId_.c_str(), alarmActive ? "true" : "false",
             silenced_ ? "true" : "false", source, millis());

    if (client_.publish(stateTopic_.c_str(), payload, true)) {
        lastAlarmActive_ = alarmActive;
        lastSilenced_ = silenced_;
        lastSource_ = source;
        lastStatePublishMs_ = millis();
        hasPublishedState_ = true;
    }
}