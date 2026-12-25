#include <Arduino.h>
#include <Wire.h>
#include <avr/wdt.h>
#include "config.h"
#include "mlx90614.h"
#include "eeprom_store.h"
#include "measurement.h"
#include "indicators.h"
#include "ble_protocol.h"
#include "vl53l0x.h"
#include "sanitizer.h"

static MLX90614  sensor(I2C_ADDR_MLX90614);
static Indicators indicators;
static BleProtocol ble;
static VL53L0X   tof(I2C_ADDR_VL53L0X);
static Sanitizer  san;
static CalibrationData cal;

static volatile bool measureRequested = false;
static unsigned long buttonPressStartMs = 0;
static bool buttonWasDown  = false;
static bool holdHandled    = false;

static unsigned long lastIdlePacketMs = 0;
static float lastTemp    = 0;
static float lastAmbient = 0;
static bool  calMode     = false;
static bool  envWarn     = false;   // môi trường ngoài khoảng: vẫn đo, chỉ cảnh báo
static bool  bleShown    = false;

static unsigned long lastFaceSampleMs = 0;
static unsigned long faceHoldStartMs  = 0;
static bool          faceHolding      = false;
static bool          faceMustLeave    = false;   // đo xong phải lùi ra mới đo lượt mới
static uint8_t       faceMissCount    = 0;
static bool          tofAvailable     = false;

static bool          resultActive     = false;   // đang giữ kết quả trên màn hình
static unsigned long resultStartMs    = 0;

static SanitizerState lastSanState = SanitizerState::IDLE;

static void showIdleScreen() {
    if (calMode) {
        indicators.showScreen("CAL", "Hieu chuan", cal.threshold, ble.connected());
    } else if (envWarn) {
        char t[10], small[17];
        formatTempC(t, lastAmbient);
        snprintf(small, sizeof(small), "Moi truong %s", t);
        indicators.showScreen("SAN SANG", small, cal.threshold, ble.connected());
    } else {
        indicators.showScreen("SAN SANG", "Nhan nut / lai gan", cal.threshold, ble.connected());
    }
}

// Self-test
//   E1 — MLX90614 not found   (fatal)
//   E2 — OLED not found       (fatal)
//   E3 — EEPROM CRC mismatch  (fatal, defaults saved)
//   E4 — BLE không phản hồi  (non-fatal)
//   E5 — VL53L0X not found    (non-fatal)
static void runSelfTestAndReport(bool oledOk) {
    char codes[24] = "";

    bool e1 = !sensor.begin();
    bool e2 = !oledOk;
    bool e3 = !eeprom_store::load(cal);
    bool e4 = !ble.probe();
    bool e5 = !tof.begin();

    if (e1) strcat(codes, " E1");
    if (e2) strcat(codes, " E2");
    if (e3) { strcat(codes, " E3"); eeprom_store::save(cal); }
    if (e4) strcat(codes, " E4");
    if (e5) strcat(codes, " E5");

    tofAvailable = !e5;

    if (!codes[0]) {
        showIdleScreen();
        return;
    }

    indicators.showResult(ResultClass::ERROR, 0, cal.threshold, false, codes + 1);
}

static void setCalMode(bool on) {
    calMode      = on;
    resultActive = false;
    faceHolding  = false;
    showIdleScreen();
}

// Trả về true nếu trạng thái cảnh báo môi trường vừa thay đổi.
static bool updateAmbient(float ambient) {
    lastAmbient = ambient;
    bool outOfRange = ambient < AMBIENT_MIN_C || ambient > AMBIENT_MAX_C;
    bool changed = (outOfRange != envWarn);
    envWarn = outOfRange;
    return changed;
}

static void checkAmbient() {
    float ambient;
    if (sensor.readAmbientTempC(ambient) && updateAmbient(ambient)) showIdleScreen();
}

// Cảm biến đọc được bao nhiêu độ cũng gửi kèm số; phần chữ sau dấu gạch cho web biết cần đo lại.
static void sendResultToApp(ResultClass res, float bodyTemp, MeasureStatus status) {
    char t[8], th[8], line[72];
    dtostrf(bodyTemp, 1, 1, t);
    dtostrf(cal.threshold, 1, 1, th);
    switch (res) {
        case ResultClass::ALARM:
            snprintf_P(line, sizeof(line), PSTR("!!! CANH BAO SOT: %s C (nguong %s C) !!!"), t, th);
            break;
        case ResultClass::NORMAL:
            snprintf_P(line, sizeof(line), PSTR("Nhiet do: %s C - Binh thuong"), t);
            break;
        case ResultClass::SUSPECT:
            if (status == MeasureStatus::SUSPECT_SPREAD)
                snprintf_P(line, sizeof(line), PSTR("Nhiet do: %s C - Chua on dinh, do lai"), t);
            else
                snprintf_P(line, sizeof(line), PSTR("Nhiet do: %s C - Thap, do lai"), t);
            break;
        default:
            if (status == MeasureStatus::OK)
                snprintf_P(line, sizeof(line), PSTR("Nhiet do: %s C - Cao, do lai"), t);
            else
                snprintf_P(line, sizeof(line), PSTR("Loi do nhiet do"));
            break;
    }
    if (envWarn && status != MeasureStatus::SENSOR_ERROR)
        strncat_P(line, PSTR(" [Moi truong]"), sizeof(line) - strlen(line) - 1);
    ble.sendLine(line);
}

static bool faceInRange() {
    uint16_t distMm;
    return tof.readDistanceMm(distMm)
        && distMm >= FACE_DIST_MIN_MM && distMm <= FACE_DIST_MAX_MM;
}

// autoTriggered: chờ đủ FACE_HOLD_MS rồi kiểm tra người đo còn đứng trong tầm;
// nếu đã rời đi thì bỏ kết quả.
static void measureAndReport(bool autoTriggered) {
    float skin, ambient;
    MeasureStatus status;
    takeMeasurement(sensor, skin, ambient, status);

    if (autoTriggered) {
        while (millis() - faceHoldStartMs < FACE_HOLD_MS) delay(1);
        bool present = false;
        for (uint8_t i = 0; i < FACE_MISS_LIMIT && !present; i++) present = faceInRange();
        if (!present) return;
        faceMustLeave = true;
    }

    if (status != MeasureStatus::SENSOR_ERROR) updateAmbient(ambient);

    if (calMode && status == MeasureStatus::OK) {
        char big[10], t[10], small[17];
        formatTempC(big, skin);
        formatTempC(t, ambient);
        snprintf(small, sizeof(small), "CAL Ta:%s", t);
        indicators.showScreen(big, small, cal.threshold, ble.connected());
        ble.sendTelemetry(skin, ambient, "RAW");
        return;
    }

    float bodyTemp  = (status == MeasureStatus::SENSOR_ERROR) ? 0 : compensate(skin, ambient, cal);
    ResultClass res = classify(bodyTemp, cal.threshold, status);
    const char *err = "CAO - DO LAI";
    if (status == MeasureStatus::SENSOR_ERROR)        err = "E1 CAM BIEN";
    else if (status == MeasureStatus::SUSPECT_SPREAD) err = "CHUA ON DINH";
    else if (res == ResultClass::SUSPECT)             err = "THAP - DO LAI";
    resultActive  = true;
    resultStartMs = millis();
    indicators.showResult(res, bodyTemp, cal.threshold, ble.connected(), err);
    sendResultToApp(res, bodyTemp, status);
    lastTemp = bodyTemp;
}

void setup() {
    MCUSR = 0;
    wdt_disable();

    Wire.begin();
    bool oledOk = indicators.begin();
    ble.begin();
    san.begin();

    // Chờ BLE module và VL53L0X ổn định nguồn/UART
    delay(600);

    pinMode(PIN_BUTTON_FUNCTION, INPUT_PULLUP);
    pinMode(PIN_BUTTON_RESET,    INPUT_PULLUP);

    runSelfTestAndReport(oledOk);

    wdt_enable(WDTO_2S);
}

void loop() {
    wdt_reset();

    if (digitalRead(PIN_BUTTON_RESET) == LOW) {
        wdt_enable(WDTO_15MS);
        for (;;) {}
    }

    bool buttonDown  = (digitalRead(PIN_BUTTON_FUNCTION) == LOW);
    unsigned long heldMs = millis() - buttonPressStartMs;

    if (buttonDown && !buttonWasDown) {
        buttonPressStartMs = millis();
        holdHandled = false;
    } else if (!buttonDown && buttonWasDown) {
        if (!holdHandled && heldMs >= BUTTON_DEBOUNCE_MS)
            measureRequested = true;
    } else if (buttonDown && !holdHandled && heldMs >= BUTTON_HOLD_CALIBRATION_MS) {
        holdHandled = true;
        setCalMode(!calMode);
    }
    buttonWasDown = buttonDown;

    // reprobe() có thể chặn 300 ms: không gọi khi đang bơm, đang canh 1 s giữ yên
    // hoặc đang báo kết quả (tiếng còi sẽ bị kéo dài).
    if (san.state() != SanitizerState::DISPENSING && !faceHolding && !resultActive) ble.reprobe();
    bool wantCal = calMode;
    float oldThreshold = cal.threshold;
    ble.poll(cal, wantCal);
    if (wantCal != calMode) setCalMode(wantCal);
    else if (cal.threshold != oldThreshold && !resultActive) showIdleScreen();

    if (tofAvailable && !calMode
        && millis() - lastFaceSampleMs >= FACE_SAMPLE_INTERVAL_MS) {

        lastFaceSampleMs = millis();

        if (faceInRange()) {
            faceMissCount = 0;
            if (!faceHolding && !faceMustLeave && !resultActive
                && san.state() != SanitizerState::DISPENSING) {
                faceHolding     = true;
                faceHoldStartMs = lastFaceSampleMs;
            }
        } else if (faceMissCount < FACE_MISS_LIMIT && ++faceMissCount == FACE_MISS_LIMIT) {
            faceHolding   = false;
            faceMustLeave = false;
        }
    }

    san.tick();
    indicators.setSanitizerState(san.state());

    if (san.state() != lastSanState) {
        const char *sanStatus =
            san.state() == SanitizerState::WATER_LOW  ? "LOW"        :
            san.state() == SanitizerState::DISPENSING  ? "DISPENSING" : "OK";
        ble.sendSanitizerStatus(sanStatus);
        lastSanState = san.state();
    }

    // Phép đo chặn loop khoảng 0,4 s nên không đo khi bơm đang chạy (bơm sẽ tắt trễ).
    bool pumping = (san.state() == SanitizerState::DISPENSING);
    bool holdReady = faceHolding && faceMissCount == 0
                     && millis() - faceHoldStartMs >= FACE_SAMPLING_START_MS;

    if (!pumping && (measureRequested || holdReady)) {
        bool autoTriggered = !measureRequested;
        measureRequested = false;
        measureAndReport(autoTriggered);
        faceHolding      = false;
        lastIdlePacketMs = millis();
    } else if (resultActive) {
        if (!pumping && millis() - resultStartMs >= RESULT_HOLD_MS) {
            resultActive = false;
            showIdleScreen();
        }
    } else if (!faceHolding && millis() - lastIdlePacketMs >= BLE_IDLE_PACKET_MS) {
        checkAmbient();
        lastIdlePacketMs = millis();
    }

    if (ble.connected() != bleShown) {
        bleShown = ble.connected();
        indicators.drawBle(bleShown);
    }

    indicators.tick();
}