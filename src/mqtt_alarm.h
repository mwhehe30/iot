#pragma once

#include <Arduino.h>
#include <PubSubClient.h>
#include <WiFi.h>

class AlarmMqtt {
public:
    void begin();
    void loop(bool alarmActive, const char *source);

    const String &deviceId() const { return deviceId_; }
    bool isSilenced() const { return silenced_; }

private:
    void connectMqtt();
    void publishState(bool alarmActive, const char *source);
    void handleMessage(char *topic, uint8_t *payload, unsigned int length);

    WiFiClient network_;
    PubSubClient client_{network_};
    String deviceId_;
    String stateTopic_;
    String availabilityTopic_;
    String commandTopic_;
    String lastSource_;
    unsigned long lastWifiAttemptMs_ = 0;
    unsigned long lastMqttAttemptMs_ = 0;
    unsigned long lastStatePublishMs_ = 0;
    bool lastAlarmActive_ = false;
    bool lastSilenced_ = false;
    bool silenced_ = false;
    bool silenceRequested_ = false;
    bool hasPublishedState_ = false;
};