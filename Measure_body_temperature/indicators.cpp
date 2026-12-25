#include "indicators.h"
#include "config.h"
#include <Wire.h>

void formatTempC(char *out, float tempC) {
    dtostrf(tempC, 1, 1, out);
    strcat(out, "C");
}

bool Indicators::begin() {
    pinMode(PIN_LED_GREEN, OUTPUT);
    pinMode(PIN_LED_RED,   OUTPUT);
    pinMode(PIN_BUZZER,    OUTPUT);

    Wire.beginTransmission(I2C_ADDR_SSD1306);
    bool found = (Wire.endTransmission() == 0);

    // U8x8 would switch the shared bus to 400 kHz; MLX90614 is rated 100 kHz max.
    _oled.setBusClock(100000);
    _oled.begin();
    _oled.setFont(u8x8_font_chroma48medium8_r);
    return found;
}

void Indicators::drawBle(bool bleConnected) {
    _oled.drawString(0, 6, bleConnected ? "BLE:OK  " : "BLE:--  ");
}

void Indicators::drawSanitizerRow() {
    switch (_sanState) {
        case SanitizerState::WATER_LOW:
            _oled.drawString(0, 7, "SAT KHUAN: HET! ");
            break;
        case SanitizerState::DISPENSING:
            _oled.drawString(0, 7, "DANG PHUN...    ");
            break;
        default:
            _oled.drawString(0, 7, "SAT KHUAN: OK   ");
            break;
    }
}

void Indicators::setSanitizerState(SanitizerState state) {
    if (state == _sanState) return;
    // Leaving WATER_LOW mid-beep: tick() stops driving PB2, so turn it off here.
    if (_sanState == SanitizerState::WATER_LOW && !_patternActive)
        digitalWrite(PIN_BUZZER, LOW);
    _sanState = state;
    drawSanitizerRow();
}

void Indicators::showScreen(const char *bigLine, const char *smallLine,
                             float threshold, bool bleConnected) {
    char buf[17], t[10];
    _oled.clear();
    _oled.draw2x2String(0, 0, bigLine);
    _oled.drawString(0, 3, smallLine);

    formatTempC(t, threshold);
    snprintf(buf, sizeof(buf), "Thresh:%s", t);
    _oled.drawString(0, 5, buf);
    drawBle(bleConnected);
    drawSanitizerRow();

    _patternActive = false;
    digitalWrite(PIN_LED_GREEN, LOW);
    digitalWrite(PIN_LED_RED,   LOW);
    digitalWrite(PIN_BUZZER,    LOW);
}

void Indicators::showResult(ResultClass result, float tempC, float threshold,
                             bool bleConnected, const char *errText) {
    char big[10];
    const char *small;

    switch (result) {
        case ResultClass::NORMAL:
            formatTempC(big, tempC);
            small = "BINH THUONG";
            break;
        case ResultClass::ALARM:
            formatTempC(big, tempC);
            small = "CANH BAO: SOT";
            break;
        case ResultClass::SUSPECT:
            // tempC > 0: do duoc nhung thap hon than nhiet hoac cac mau dao dong.
            if (tempC > 0) {
                formatTempC(big, tempC);
                small = errText;
            } else {
                strcpy(big, "--.-C");
                small = "Yeu cau do lai";
            }
            break;
        default:
            // tempC > 0: do duoc nhung vuot TEMP_RANGE_MAX_C, van hien so.
            if (tempC > 0) formatTempC(big, tempC);
            else           strcpy(big, "LOI");
            small = errText;
            break;
    }
    showScreen(big, small, threshold, bleConnected);

    _activePattern  = result;
    _patternStartMs = millis();
    _patternActive  = true;

    _sensorFault    = (result == ResultClass::ERROR && tempC <= 0);
    digitalWrite(PIN_BUZZER, HIGH);   // moi kieu keu deu bat dau bang tieng tit
}

// count tieng tit, moi tieng dai onMs, cach nhau gapMs.
static bool beeps(unsigned long ms, uint8_t count, uint16_t onMs, uint16_t gapMs) {
    uint16_t step = onMs + gapMs;
    return ms < (unsigned long)count * step && ms % step < onMs;
}

bool Indicators::buzzerOn(unsigned long elapsed) const {
    if (_sensorFault) return elapsed < BUZZER_ERROR_DURATION_MS;
    switch (_activePattern) {
        case ResultClass::NORMAL:
            return beeps(elapsed, 1, BEEP_SHORT_ON_MS, BEEP_SHORT_GAP_MS);
        case ResultClass::ALARM:
            return elapsed < BUZZER_ALARM_DURATION_MS
                && beeps(elapsed % BEEP_ALARM_PERIOD_MS, 3, BEEP_ALARM_ON_MS, BEEP_ALARM_GAP_MS);
        default:
            return beeps(elapsed, 2, BEEP_SHORT_ON_MS, BEEP_SHORT_GAP_MS);
    }
}

void Indicators::tick() {
    unsigned long now     = millis();
    unsigned long elapsed = now - _patternStartMs;

    if (_sanState == SanitizerState::WATER_LOW && !_patternActive) {
        unsigned long phase = now % 4000;
        if (phase < 100 || (phase >= 200 && phase < 300)) {
            digitalWrite(PIN_BUZZER, HIGH);
        } else {
            digitalWrite(PIN_BUZZER, LOW);
        }
    }

    if (!_patternActive) return;
    digitalWrite(PIN_BUZZER, buzzerOn(elapsed) ? HIGH : LOW);

    switch (_activePattern) {
        case ResultClass::NORMAL:
            digitalWrite(PIN_LED_GREEN, elapsed < LED_GREEN_ON_MS ? HIGH : LOW);
            if (elapsed >= LED_GREEN_ON_MS) _patternActive = false;
            break;

        case ResultClass::ALARM: {
            digitalWrite(PIN_LED_RED, elapsed < LED_RED_ON_MS ? HIGH : LOW);
            if (elapsed >= LED_RED_ON_MS && elapsed >= BUZZER_ALARM_DURATION_MS)
                _patternActive = false;
            break;
        }

        case ResultClass::SUSPECT:
        case ResultClass::ERROR: {
            bool blinkOn = (elapsed % LED_BLINK_PERIOD_MS) < (LED_BLINK_PERIOD_MS / 2);
            digitalWrite(PIN_LED_RED, blinkOn ? HIGH : LOW);
            break;
        }
    }
}