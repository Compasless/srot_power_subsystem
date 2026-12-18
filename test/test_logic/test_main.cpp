#ifdef ARDUINO
#include <Arduino.h>
#endif
#include <unity.h>
#include "power_logic.h"
#include "espnow_proto.h"
#include "bme280_compensation.h"

void setUp() {}
void tearDown() {}

static void holdMagnet(HallSwitch& hall, uint32_t start) {
    for (uint32_t elapsed = 0; elapsed <= config::HALL_ON_MS; ++elapsed)
        hall.update(true, start + elapsed);
}

void test_boot_and_enable_delay() {
    HallSwitch hall;
    TEST_ASSERT_FALSE(hall.power_on);
    TEST_ASSERT_FALSE(hall.update(false, 0));
    for (uint32_t now = 1; now <= config::HALL_ON_MS; ++now)
        TEST_ASSERT_FALSE(hall.update(true, now));
    TEST_ASSERT_TRUE(hall.update(true, config::HALL_ON_MS + 1));
}

void test_removal_cuts_immediately_and_recovery_is_filtered() {
    HallSwitch hall;
    holdMagnet(hall, 0);
    TEST_ASSERT_TRUE(hall.power_on);
    TEST_ASSERT_FALSE(hall.update(false, 51));
    for (uint32_t now = 52; now < 102; ++now)
        TEST_ASSERT_FALSE(hall.update(true, now));
    TEST_ASSERT_TRUE(hall.update(true, 102));
}

void test_chatter_never_enables() {
    HallSwitch hall;
    for (uint32_t now = 0; now < 500; ++now)
        TEST_ASSERT_FALSE(hall.update(now % 40 != 0, now));
}

void test_stale_hall_restarts_enable_delay() {
    HallSwitch hall;
    holdMagnet(hall, 0);
    TEST_ASSERT_TRUE(hall.power_on);
    TEST_ASSERT_FALSE(hall.update(true, 50 + config::HALL_STALE_MS));
    holdMagnet(hall, 70);
    TEST_ASSERT_TRUE(hall.power_on);
}

void test_hall_clock_wrap() {
    HallSwitch hall;
    holdMagnet(hall, UINT32_MAX - 20);
    TEST_ASSERT_TRUE(hall.power_on);
    TEST_ASSERT_FALSE(hall.update(false, 30));
}

void test_voltage_average_and_expiry() {
    VoltageAverage voltage;
    TEST_ASSERT_EQUAL_FLOAT(0.0f, voltage.reported(0));
    voltage.add(1500);
    voltage.add(1700);
    voltage.finish(UINT32_MAX - 10);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.6f * config::VOLTAGE_DIVIDER_RATIO,
                           voltage.reported(10));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, voltage.reported(989));
}

void test_bad_voltage_withdraws_until_clean_window() {
    VoltageAverage voltage;
    voltage.add(1600);
    voltage.finish(500);
    TEST_ASSERT_TRUE(voltage.valid);
    voltage.add(2450);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, voltage.reported(510));
    voltage.add(1600);
    voltage.finish(1000);
    TEST_ASSERT_FALSE(voltage.valid);
    voltage.add(1600);
    voltage.finish(1500);
    TEST_ASSERT_TRUE(voltage.valid);
    voltage.add(0);
    voltage.finish(2000);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, voltage.reported(2000));
    voltage.finish(2500);
    TEST_ASSERT_FALSE(voltage.valid);
}

void test_packet_layout_matches_receiver() {
    const espnow_from_second_t packet = {ESPNOW_MSG_MAGIC, ESPNOW_KILL_PHYSICAL, 16.0f};
    const uint8_t expected[] = {0x53, 0x01, 0x00, 0x00, 0x80, 0x41};
    TEST_ASSERT_EQUAL_MEMORY(expected, &packet, sizeof(expected));
    TEST_ASSERT_EQUAL_UINT32(6, sizeof(packet));
}

void test_hull_pressure_packet_is_distinct_from_power() {
    const espnow_hull_pressure_t packet = {
        ESPNOW_HULL_PRESSURE_MAGIC, ESPNOW_HULL_PRESSURE_VERSION, 10132
    };
    const uint8_t expected[] = {0x48, 0x01, 0x94, 0x27};
    TEST_ASSERT_EQUAL_UINT32(sizeof(expected), sizeof(packet));
    TEST_ASSERT_EQUAL_MEMORY(expected, &packet, sizeof(expected));
}

void test_bme280_compensates_and_rejects_invalid_readings() {
    const hull_pressure::Calibration reference = {
        27504, 26435, -1000, 36477, -10685, 3024, 2855, 140, -7, 15500, -14600, 6000
    };
    // Bosch's example pressure is about 100653 Pa.
    TEST_ASSERT_EQUAL_UINT16(10065, hull_pressure::compensate(reference, 415148, 519888));
    // Bosch's worked example: 25.08 C.
    int16_t temp_cdeg = -1;
    TEST_ASSERT_EQUAL_UINT16(10065, hull_pressure::compensate(reference, 415148, 519888, &temp_cdeg));
    TEST_ASSERT_EQUAL_INT16(2508, temp_cdeg);
    int16_t untouched = -1;
    TEST_ASSERT_EQUAL_UINT16(0, hull_pressure::compensate(reference, 0x80000, 519888, &untouched));
    TEST_ASSERT_EQUAL_INT16(-1, untouched);
    TEST_ASSERT_EQUAL_UINT16(0, hull_pressure::compensate(reference, 0x80000, 519888));
    TEST_ASSERT_EQUAL_UINT16(0, hull_pressure::compensate(reference, 415148, 0x80000));
    TEST_ASSERT_EQUAL_UINT16(0, hull_pressure::compensate(reference, 100000, 519888));
    TEST_ASSERT_EQUAL_UINT16(0, hull_pressure::compensate({}, 415148, 519888));
}

static int runTests() {
    UNITY_BEGIN();
    RUN_TEST(test_boot_and_enable_delay);
    RUN_TEST(test_removal_cuts_immediately_and_recovery_is_filtered);
    RUN_TEST(test_chatter_never_enables);
    RUN_TEST(test_stale_hall_restarts_enable_delay);
    RUN_TEST(test_hall_clock_wrap);
    RUN_TEST(test_voltage_average_and_expiry);
    RUN_TEST(test_bad_voltage_withdraws_until_clean_window);
    RUN_TEST(test_packet_layout_matches_receiver);
    RUN_TEST(test_hull_pressure_packet_is_distinct_from_power);
    RUN_TEST(test_bme280_compensates_and_rejects_invalid_readings);
    return UNITY_END();
}

#ifdef ARDUINO
void setup() {
    digitalWrite(config::POWER_PIN, LOW);
    pinMode(config::POWER_PIN, OUTPUT);
    Serial.begin(115200);
    delay(2000);
    runTests();
}

void loop() { delay(1000); }
#else
int main() { return runTests(); }
#endif
