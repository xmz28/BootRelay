#include <Arduino.h>
#include <driver/gpio.h>
#include <cstring>

constexpr auto TARGET_BOOT = GPIO_NUM_13;
constexpr auto CUT = GPIO_NUM_14;
constexpr int KEY = 0;
enum Phase { Idle, Discharge, SetupBoot, HoldBoot };
Phase phase = Idle;
uint32_t since, changed;
bool download, raw, stable, armed;

void reportPins() {
    Serial.printf("GPIO13=%d GPIO14=%d\n", gpio_get_level(TARGET_BOOT), gpio_get_level(CUT));
}

void startCycle(bool boot) {
    if (phase != Idle) {
        Serial.println("BUSY");
        return;
    }
    download = boot;
    gpio_set_pull_mode(TARGET_BOOT, GPIO_FLOATING);
    gpio_set_level(CUT, 1);
    phase = Discharge;
    since = millis();
    Serial.println(boot ? "OFF ENTER" : "OFF RESET");
}

void advanceCycle(uint32_t now) {
    uint32_t elapsed = now - since;
    if (phase == Discharge && elapsed >= 1900) {
        reportPins();
        if (download) gpio_set_level(TARGET_BOOT, 0);
        phase = SetupBoot;
        since = now;
        Serial.println(download ? "BOOT LOW" : "BOOT FREE");
    } else if (phase == SetupBoot && elapsed >= 100) {
        reportPins();
        gpio_set_level(CUT, 0);
        if (!download) gpio_set_pull_mode(TARGET_BOOT, GPIO_PULLUP_ONLY);
        since = now;
        phase = HoldBoot;
        Serial.println("POWER ON");
    } else if (phase == HoldBoot && elapsed >= 1000) {
        gpio_set_level(TARGET_BOOT, 1); // open drain: release
        gpio_set_pull_mode(TARGET_BOOT, GPIO_PULLUP_ONLY);
        phase = Idle;
        Serial.println(download ? "DONE ENTER" : "DONE RESET");
    }
}

#include "relay_net.h"

void setup() {
    gpio_set_level(TARGET_BOOT, 1);
    gpio_set_direction(TARGET_BOOT, GPIO_MODE_INPUT_OUTPUT_OD);
    gpio_set_level(CUT, 0);
    gpio_set_direction(CUT, GPIO_MODE_INPUT_OUTPUT);
    gpio_set_pull_mode(TARGET_BOOT, GPIO_PULLUP_ONLY);
    pinMode(KEY, INPUT_PULLUP);
    Serial.begin(115200);
    initNetwork();
    changed = millis();
    Serial.println("BRCTRL/1 READY BootRelay v1.0.0");
}

void loop() {
    uint32_t now = millis();
    advanceCycle(now);
    bool down = digitalRead(KEY) == LOW;
    if (down != raw) { raw = down; changed = now; }
    static uint32_t pressed;
    static bool tracking;
    if (phase != Idle) armed = tracking = false;
    if (now - changed >= 40) {
        if (down && !stable && armed) {
            armed = false;
            tracking = true;
            pressed = changed;
        }
        if (!down && stable && tracking) {
            tracking = false;
            startCycle(changed - pressed < 1500);
        }
        if (!down && phase == Idle) armed = true;
        stable = down;
    }
    if (tracking && down && now - pressed >= 1500) {
        tracking = false;
        startCycle(false);
    }
    static char line[220];
    static size_t n;
    static bool invalid;
    for (int i = 0; i < 32 && Serial.available(); ++i) {
        int c = Serial.read();
        if (c == '\r' || c == '\n') {
            line[n] = 0;
            if (invalid) Serial.println("ERR");
            else if (!strcmp(line,"KEY") || !strncmp(line,"KEY ",4)) serialKey(line);
            else if (!strncmp(line, "WIFI ", 5)) configure(line);
            else if (!strcmp(line,"INFO")) Serial.println("INFO "+deviceId+" "+WiFi.localIP().toString());
            else if (!strcmp(line, "STATUS")) {
                reportPins();
                Serial.println(phase == Idle ? "BRCTRL/1 IDLE" : "BRCTRL/1 BUSY");
            }
            else if (!strcmp(line, "ENTER")) startCycle(true);
            else if (!strcmp(line, "RESET")) startCycle(false);
            else if (n) Serial.println("ERR");
            invalid = false;
            n = 0;
        } else if (c < 32 || c > 126 || n >= sizeof(line)-1) invalid = true;
        else line[n++] = char(c);
    }
    networkLoop();
    delay(1);
}
