#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_task_wdt.h>
#include "config.h"
#include "power_logic.h"
#include "espnow_proto.h"
#include "hull_pressure.h"

namespace {
HallSwitch hall;
VoltageAverage voltage;
const uint8_t broadcast_mac[6] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
bool radio_ready = false;
uint32_t tx_queued = 0;
uint32_t tx_errors = 0;
esp_err_t radio_error = ESP_OK;
uint32_t last_radio_ms = 0;
uint32_t last_sample_ms = 0;
uint32_t last_average_ms = 0;
uint32_t last_tx_ms = 0;
uint32_t last_pressure_tx_ms = 0;
uint32_t last_log_ms = 0;
uint32_t adc_mv = 0;

bool startRadio() {
    // The delayed Arduino STA_START event reapplies this cached sleep setting.
    WiFi.setSleep(false);
    if (!WiFi.mode(WIFI_STA)) {
        radio_error = ESP_FAIL;
        return false;
    }
    radio_error = esp_wifi_set_channel(config::ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE);
    if (radio_error != ESP_OK) return false;
    radio_error = esp_wifi_set_ps(WIFI_PS_NONE);
    if (radio_error != ESP_OK) return false;
    radio_error = esp_now_init();
    if (radio_error != ESP_OK) return false;
    esp_now_peer_info_t peer = {};
    memcpy(peer.peer_addr, broadcast_mac, sizeof(broadcast_mac));
    peer.channel = config::ESPNOW_CHANNEL;
    peer.ifidx = WIFI_IF_STA;
    radio_error = esp_now_add_peer(&peer);
    if (radio_error == ESP_OK) return true;
    esp_now_deinit();
    return false;
}

void printStatus(uint32_t now, int hall_level) {
    char line[224];
    const unsigned pressure = hull_pressure::current();
    char hull[16] = "--";
    if (pressure) snprintf(hull, sizeof(hull), "%u.%u", pressure / 10, pressure % 10);
    const int length = snprintf(line, sizeof(line),
        "hall=%d magnet=%s power=%s adc=%lu mV battery=%.3f V voltage=%s radio=%s queued=%lu errors=%lu err=%ld hull=%s hPa\n",
        hall_level, hall.magnet ? "YES" : "NO", hall.power_on ? "ON" : "OFF",
        static_cast<unsigned long>(adc_mv), voltage.reported(now),
        voltage.reported(now) > 0.0f ? "OK" : "INVALID",
        radio_ready ? "UP" : "DOWN", static_cast<unsigned long>(tx_queued),
        static_cast<unsigned long>(tx_errors), static_cast<long>(radio_error), hull);
    // A disconnected or slow USB monitor must never hold the power-switch loop.
    if (length > 0 && length < static_cast<int>(sizeof(line)) &&
        Serial.availableForWrite() >= length) {
        Serial.write(reinterpret_cast<const uint8_t*>(line), length);
    }
}
}

void setup() {
    digitalWrite(config::POWER_PIN, LOW);
    pinMode(config::POWER_PIN, OUTPUT);
    pinMode(config::HALL_PIN, INPUT_PULLUP);
    pinMode(config::VOLTAGE_PIN, INPUT);
    Serial.begin(115200);
    Serial.setTxTimeoutMs(0);
    analogReadResolution(12);
    analogSetPinAttenuation(config::VOLTAGE_PIN, ADC_11db);

    radio_ready = startRadio();
    // Reset a stalled loop; an external gate pulldown keeps power OFF during reset.
    ESP_ERROR_CHECK(esp_task_wdt_init(1, true));
    ESP_ERROR_CHECK(esp_task_wdt_add(nullptr));
    last_radio_ms = last_sample_ms = last_average_ms = last_tx_ms = last_log_ms = millis();
    hull_pressure::start();
}

void loop() {
    uint32_t now = millis();
    const int hall_level = digitalRead(config::HALL_PIN);
    digitalWrite(config::POWER_PIN, hall.update(hall_level == LOW, now) ? HIGH : LOW);
    ESP_ERROR_CHECK(esp_task_wdt_reset());

    // Radio recovery runs only with power cut; initialization can block.
    if (!radio_ready && !hall.power_on && now - last_radio_ms >= 2000) {
        last_radio_ms = now;
        radio_ready = startRadio();
        hall.valid = false;
        now = millis();
    }
    if (now - last_sample_ms >= config::VOLTAGE_SAMPLE_MS) {
        last_sample_ms = now;
        adc_mv = analogReadMilliVolts(config::VOLTAGE_PIN);
        voltage.add(adc_mv);
    }
    if (now - last_average_ms >= config::VOLTAGE_AVERAGE_MS) {
        last_average_ms = now;
        voltage.finish(now);
    }
    if (now - last_tx_ms >= 1000 / ESPNOW_TX_HZ) {
        last_tx_ms = now;
        if (radio_ready) {
            const espnow_from_second_t packet = {
                ESPNOW_MSG_MAGIC,
                static_cast<uint8_t>(hall.power_on ? ESPNOW_KILL_CLEAR : ESPNOW_KILL_PHYSICAL),
                voltage.reported(now)
            };
            radio_error = esp_now_send(broadcast_mac,
                reinterpret_cast<const uint8_t*>(&packet), sizeof(packet));
            if (radio_error == ESP_OK) ++tx_queued;
            else ++tx_errors;
        }
    } else if (radio_ready && now - last_pressure_tx_ms >= 1000 && now - last_tx_ms >= 100) {
        // Send optional data between power frames. The power frame always has priority.
        last_pressure_tx_ms = now;
        const uint16_t pressure = hull_pressure::current();
        if (pressure) {
            const espnow_hull_pressure_t packet = {
                ESPNOW_HULL_PRESSURE_MAGIC, ESPNOW_HULL_PRESSURE_VERSION, pressure
            };
            (void)esp_now_send(broadcast_mac, reinterpret_cast<const uint8_t*>(&packet),
                               sizeof(packet));
            // The same sample's temperature, right behind it: the two are read together.
            const espnow_hull_temp_t temp = {
                ESPNOW_HULL_TEMP_MAGIC, ESPNOW_HULL_TEMP_VERSION, hull_pressure::temperature()
            };
            (void)esp_now_send(broadcast_mac, reinterpret_cast<const uint8_t*>(&temp),
                               sizeof(temp));
        }
    }
    if (now - last_log_ms >= 250) {
        last_log_ms = now;
        printStatus(now, hall_level);
    }
    delay(1);
}
