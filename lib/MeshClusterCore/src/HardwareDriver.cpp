#include "HardwareDriver.h"

#include <cmath>

#ifdef ARDUINO
#include <Arduino.h>
#include <Wire.h>
#endif

namespace meshcore {

#ifdef ARDUINO
void Esp32GpioBackend::setPinInput(int8_t pin, bool pullup) {
  pinMode(static_cast<uint8_t>(pin), pullup ? INPUT_PULLUP : INPUT);
}

void Esp32GpioBackend::setPinOutput(int8_t pin) {
  pinMode(static_cast<uint8_t>(pin), OUTPUT);
}

void Esp32GpioBackend::writeDigital(int8_t pin, bool high) {
  digitalWrite(static_cast<uint8_t>(pin), high ? HIGH : LOW);
}

int Esp32GpioBackend::readDigital(int8_t pin) {
  return digitalRead(static_cast<uint8_t>(pin));
}

uint16_t Esp32GpioBackend::readAnalog(int8_t pin) {
  return static_cast<uint16_t>(analogRead(static_cast<uint8_t>(pin)));
}

void Esp32GpioBackend::setupPwm(int8_t pin, uint8_t channel, uint32_t freqHz) {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  ledcAttachChannel(static_cast<uint8_t>(pin), freqHz, 8, channel);
#else
  ledcSetup(channel, freqHz, 8);
  ledcAttachPin(static_cast<uint8_t>(pin), channel);
#endif
}

void Esp32GpioBackend::writePwm(int8_t pin, uint8_t channel, uint8_t duty) {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  (void)channel;
  ledcWrite(static_cast<uint8_t>(pin), duty);
#else
  (void)pin;
  ledcWrite(channel, duty);
#endif
}
#endif

bool HardwareDriver::begin(const NodeConfig& cfg,
                           IGpioBackend& gpio,
                           ConfigValidationResult* outRes) {
  ready_ = false;
  cfg_ = &cfg;
  gpio_ = &gpio;
  validation_ = ConfigValidator::validate(cfg);
  if (outRes) *outRes = validation_;
  if (!validation_.valid) {
    return false;
  }

  if (cfg.status_led_pin >= 0) {
    gpio_->setPinOutput(cfg.status_led_pin);
    gpio_->writeDigital(cfg.status_led_pin, cfg.status_led_active_low);
  }

  for (size_t i = 0; i < cfg.sensor_count; ++i) {
    const SensorSpec& s = cfg.sensors[i];
    simulatedValues_[i] = 0.0f;
    switch (s.kind) {
      case SensorKind::Simulated:
        break;
      case SensorKind::DHT11_Temp:
      case SensorKind::DHT11_Hum:
      case SensorKind::DHT22_Temp:
      case SensorKind::DHT22_Hum:
        gpio_->setPinInput(s.pin, true);
        break;
      case SensorKind::BMP280_Temp:
      case SensorKind::BMP280_Press:
      case SensorKind::BME280_Hum:
        break;
      case SensorKind::Ultrasonic_Cm:
        gpio_->setPinOutput(s.pin);
        gpio_->writeDigital(s.pin, false);
        gpio_->setPinInput(s.pin2, false);
        break;
      default:
        gpio_->setPinInput(s.pin, s.pullup);
        break;
    }
  }

#ifdef ARDUINO
  for (auto& d : dhtCache_) d = DhtCacheEntry{};
  for (auto& b : bmpCache_) b = BmpCacheEntry{};
#endif

  for (size_t i = 0; i < cfg.control_count; ++i) {
    const ControlSpec& c = cfg.controls[i];
    if (c.capability == ControlMode::Range) {
      gpio_->setupPwm(c.pin, c.pwm_channel, c.pwm_freq_hz);
    } else {
      gpio_->setPinOutput(c.pin);
    }
    writeControlHardware(c, c.safe_boot_value);
  }

  ready_ = true;
  return true;
}

const ControlSpec* HardwareDriver::findControl(const char* key) const {
  if (!cfg_ || !key) return nullptr;
  for (size_t i = 0; i < cfg_->control_count; ++i) {
    if (strEqual(cfg_->controls[i].key, key)) {
      return &cfg_->controls[i];
    }
  }
  return nullptr;
}

const SensorSpec* HardwareDriver::findSensor(const char* key) const {
  if (!cfg_ || !key) return nullptr;
  for (size_t i = 0; i < cfg_->sensor_count; ++i) {
    if (strEqual(cfg_->sensors[i].key, key)) {
      return &cfg_->sensors[i];
    }
  }
  return nullptr;
}

float HardwareDriver::clampForControl(const ControlSpec& spec,
                                      ControlMode mode,
                                      float value) {
  if (!std::isfinite(value)) return spec.safe_boot_value;

  if (spec.capability == ControlMode::Binary) {
    return (value >= 0.5f) ? 1.0f : 0.0f;
  }

  // Range-capable actuator (accepts 0..100% or Binary 0/1 -> 0%/100%)
  if (mode == ControlMode::Binary) {
    return (value >= 0.5f) ? 100.0f : 0.0f;
  }
  if (value < 0.0f) return 0.0f;
  if (value > 100.0f) return 100.0f;
  return value;
}

void HardwareDriver::writeControlHardware(const ControlSpec& spec, float normalizedValue) {
  if (!gpio_) return;

  if (spec.capability == ControlMode::Binary) {
    const bool on = (normalizedValue >= 0.5f);
    const bool pinHigh = spec.active_low ? !on : on;
    gpio_->writeDigital(spec.pin, pinHigh);
    return;
  }

  float pct = normalizedValue;
  if (pct < 0.0f) pct = 0.0f;
  if (pct > 100.0f) pct = 100.0f;

  const float span = static_cast<float>(spec.max_duty - spec.min_duty);
  uint8_t duty = static_cast<uint8_t>(std::lround(spec.min_duty + (pct / 100.0f) * span));
  if (spec.active_low) {
    duty = static_cast<uint8_t>(255 - duty);
  }
  gpio_->writePwm(spec.pin, spec.pwm_channel, duty);
}

bool HardwareDriver::applyControl(const char* key,
                                  ControlMode mode,
                                  float value,
                                  float* outAppliedValue) {
  if (!ready_) return false;
  const ControlSpec* spec = findControl(key);
  if (!spec) return false;

  const float clamped = clampForControl(*spec, mode, value);
  writeControlHardware(*spec, clamped);
  if (outAppliedValue) *outAppliedValue = clamped;
  return true;
}

const char* HardwareDriver::defaultUnitFor(SensorKind kind) {
  switch (kind) {
    case SensorKind::AnalogPercent:
    case SensorKind::DHT11_Hum:
    case SensorKind::DHT22_Hum:
    case SensorKind::BME280_Hum:
      return "%";
    case SensorKind::DHT11_Temp:
    case SensorKind::DHT22_Temp:
    case SensorKind::BMP280_Temp:
      return "C";
    case SensorKind::BMP280_Press:
      return "hPa";
    case SensorKind::Ultrasonic_Cm:
      return "cm";
    default:
      return "";
  }
}

#ifdef ARDUINO
namespace {

bool waitPinState(uint8_t pin, int targetLevel, uint32_t timeoutUs) {
  const uint32_t start = micros();
  while (digitalRead(pin) != targetLevel) {
    if ((micros() - start) >= timeoutUs) return false;
  }
  return true;
}

uint32_t measureHighPulseUs(uint8_t pin, uint32_t timeoutUs) {
  const uint32_t start = micros();
  while (digitalRead(pin) == HIGH) {
    if ((micros() - start) >= timeoutUs) return 0;
  }
  return micros() - start;
}

uint8_t i2cRead8(uint8_t addr, uint8_t reg) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return 0;
  if (Wire.requestFrom(static_cast<int>(addr), 1) != 1) return 0;
  return static_cast<uint8_t>(Wire.read());
}

bool i2cReadBytes(uint8_t addr, uint8_t reg, uint8_t* dst, size_t len) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(static_cast<int>(addr), static_cast<int>(len)) != static_cast<int>(len)) {
    return false;
  }
  for (size_t i = 0; i < len; ++i) {
    dst[i] = static_cast<uint8_t>(Wire.read());
  }
  return true;
}

void i2cWrite8(uint8_t addr, uint8_t reg, uint8_t val) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(val);
  Wire.endTransmission();
}

uint16_t le16u(const uint8_t* b) {
  return static_cast<uint16_t>(b[0]) | (static_cast<uint16_t>(b[1]) << 8);
}

int16_t le16s(const uint8_t* b) {
  return static_cast<int16_t>(le16u(b));
}

}  // namespace

bool HardwareDriver::readDhtCached(int8_t pin,
                                   bool isDht22,
                                   float* outTemp,
                                   float* outHum) const {
  if (pin < 0) return false;
  DhtCacheEntry* slot = nullptr;
  for (auto& e : dhtCache_) {
    if (e.pin == pin && e.is_dht22 == isDht22) {
      slot = &e;
      break;
    }
    if (e.pin < 0 && !slot) slot = &e;
  }
  if (!slot) slot = &dhtCache_[0];

  const uint32_t nowMs = millis();
  if (slot->pin == pin && slot->valid && (nowMs - slot->last_read_ms) < 2000UL) {
    if (outTemp) *outTemp = slot->temp_c;
    if (outHum) *outHum = slot->hum_pct;
    return true;
  }

  slot->pin = pin;
  slot->is_dht22 = isDht22;

  const uint8_t gpioPin = static_cast<uint8_t>(pin);
  uint8_t data[5] = {0, 0, 0, 0, 0};

  pinMode(gpioPin, OUTPUT);
  digitalWrite(gpioPin, LOW);
  delay(isDht22 ? 2 : 20);

  portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
  portENTER_CRITICAL(&mux);
  digitalWrite(gpioPin, HIGH);
  delayMicroseconds(30);
  pinMode(gpioPin, INPUT_PULLUP);

  bool ok = waitPinState(gpioPin, LOW, 250) &&
            waitPinState(gpioPin, HIGH, 250) &&
            waitPinState(gpioPin, LOW, 250);

  if (ok) {
    for (int i = 0; i < 40; ++i) {
      if (!waitPinState(gpioPin, HIGH, 150)) {
        ok = false;
        break;
      }
      const uint32_t highUs = measureHighPulseUs(gpioPin, 150);
      if (highUs == 0) {
        ok = false;
        break;
      }
      data[i / 8] <<= 1;
      if (highUs > 45) {
        data[i / 8] |= 1;
      }
    }
  }
  portEXIT_CRITICAL(&mux);

  if (!ok) return slot->valid ? ((*outTemp = slot->temp_c), (*outHum = slot->hum_pct), true) : false;

  const uint8_t sum = static_cast<uint8_t>(data[0] + data[1] + data[2] + data[3]);
  if (data[4] != sum) {
    return slot->valid ? ((*outTemp = slot->temp_c), (*outHum = slot->hum_pct), true) : false;
  }

  float tempC = 0.0f;
  float humPct = 0.0f;
  if (isDht22) {
    humPct = static_cast<float>((static_cast<uint16_t>(data[0]) << 8) | data[1]) * 0.1f;
    const uint16_t rawT = (static_cast<uint16_t>(data[2] & 0x7F) << 8) | data[3];
    tempC = static_cast<float>(rawT) * 0.1f;
    if (data[2] & 0x80) tempC = -tempC;
  } else {
    humPct = static_cast<float>(data[0]) + static_cast<float>(data[1]) * 0.1f;
    tempC = static_cast<float>(data[2] & 0x7F) + static_cast<float>(data[3] & 0x0F) * 0.1f;
    if (data[2] & 0x80) tempC = -tempC;
  }

  slot->temp_c = tempC;
  slot->hum_pct = humPct;
  slot->last_read_ms = nowMs;
  slot->valid = true;
  if (outTemp) *outTemp = tempC;
  if (outHum) *outHum = humPct;
  return true;
}

bool HardwareDriver::readBmpCached(int8_t sda,
                                   int8_t scl,
                                   uint8_t addrParam,
                                   float* outTemp,
                                   float* outPress,
                                   float* outHum) const {
  if (sda < 0 || scl < 0) return false;
  BmpCacheEntry* slot = nullptr;
  for (auto& e : bmpCache_) {
    if (e.sda == sda && e.scl == scl &&
        (addrParam == 0 || e.addr == addrParam)) {
      slot = &e;
      break;
    }
    if (e.sda < 0 && !slot) slot = &e;
  }
  if (!slot) slot = &bmpCache_[0];

  const uint32_t nowMs = millis();
  if (slot->initialized && slot->valid && (nowMs - slot->last_read_ms) < 500UL) {
    if (outTemp) *outTemp = slot->temp_c;
    if (outPress) *outPress = slot->press_hpa;
    if (outHum) *outHum = slot->hum_pct;
    return true;
  }

  if (!slot->initialized || slot->sda != sda || slot->scl != scl) {
    Wire.begin(sda, scl);
    uint8_t addr = (addrParam == 0x76 || addrParam == 0x77) ? addrParam : 0x76;
    uint8_t chipId = i2cRead8(addr, 0xD0);
    if (chipId != 0x58 && chipId != 0x60 && addrParam == 0) {
      addr = 0x77;
      chipId = i2cRead8(addr, 0xD0);
    }
    if (chipId != 0x58 && chipId != 0x60) {
      return false;
    }

    uint8_t cal[24] = {0};
    if (!i2cReadBytes(addr, 0x88, cal, sizeof(cal))) return false;
    slot->addr = addr;
    slot->sda = sda;
    slot->scl = scl;
    slot->is_bme280 = (chipId == 0x60);
    slot->dig_T1 = le16u(&cal[0]);
    slot->dig_T2 = le16s(&cal[2]);
    slot->dig_T3 = le16s(&cal[4]);
    slot->dig_P1 = le16u(&cal[6]);
    slot->dig_P2 = le16s(&cal[8]);
    slot->dig_P3 = le16s(&cal[10]);
    slot->dig_P4 = le16s(&cal[12]);
    slot->dig_P5 = le16s(&cal[14]);
    slot->dig_P6 = le16s(&cal[16]);
    slot->dig_P7 = le16s(&cal[18]);
    slot->dig_P8 = le16s(&cal[20]);
    slot->dig_P9 = le16s(&cal[22]);

    if (slot->is_bme280) {
      slot->dig_H1 = i2cRead8(addr, 0xA1);
      uint8_t hcal[7] = {0};
      if (i2cReadBytes(addr, 0xE1, hcal, sizeof(hcal))) {
        slot->dig_H2 = le16s(&hcal[0]);
        slot->dig_H3 = hcal[2];
        slot->dig_H4 = static_cast<int16_t>((static_cast<int16_t>(hcal[3]) << 4) | (hcal[4] & 0x0F));
        slot->dig_H5 = static_cast<int16_t>((static_cast<int16_t>(hcal[5]) << 4) | (hcal[4] >> 4));
        slot->dig_H6 = static_cast<int8_t>(hcal[6]);
      }
      i2cWrite8(addr, 0xF2, 0x01);  // ctrl_hum osrs_h x1
    }
    i2cWrite8(addr, 0xF5, 0xA0);  // standby 1000ms
    i2cWrite8(addr, 0xF4, 0x27);  // temp x1, press x1, normal mode
    delay(20);
    slot->initialized = true;
  }

  uint8_t raw[8] = {0};
  const size_t nbytes = slot->is_bme280 ? 8 : 6;
  if (!i2cReadBytes(slot->addr, 0xF7, raw, nbytes)) {
    return false;
  }

  const int32_t adcP = (static_cast<int32_t>(raw[0]) << 12) |
                       (static_cast<int32_t>(raw[1]) << 4) |
                       (static_cast<int32_t>(raw[2]) >> 4);
  const int32_t adcT = (static_cast<int32_t>(raw[3]) << 12) |
                       (static_cast<int32_t>(raw[4]) << 4) |
                       (static_cast<int32_t>(raw[5]) >> 4);

  // Bosch BMP280/BME280 float compensation
  double var1 = (static_cast<double>(adcT) / 16384.0 - static_cast<double>(slot->dig_T1) / 1024.0) *
                static_cast<double>(slot->dig_T2);
  double var2 = ((static_cast<double>(adcT) / 131072.0 - static_cast<double>(slot->dig_T1) / 8192.0) *
                 (static_cast<double>(adcT) / 131072.0 - static_cast<double>(slot->dig_T1) / 8192.0)) *
                static_cast<double>(slot->dig_T3);
  const double tFine = var1 + var2;
  const float tempC = static_cast<float>(tFine / 5120.0);

  var1 = (tFine / 2.0) - 64000.0;
  var2 = var1 * var1 * static_cast<double>(slot->dig_P6) / 32768.0;
  var2 = var2 + var1 * static_cast<double>(slot->dig_P5) * 2.0;
  var2 = (var2 / 4.0) + (static_cast<double>(slot->dig_P4) * 65536.0);
  var1 = (static_cast<double>(slot->dig_P3) * var1 * var1 / 524288.0 +
          static_cast<double>(slot->dig_P2) * var1) / 524288.0;
  var1 = (1.0 + var1 / 32768.0) * static_cast<double>(slot->dig_P1);
  float pressHpa = 0.0f;
  if (var1 > 0.0) {
    double p = 1048576.0 - static_cast<double>(adcP);
    p = (p - (var2 / 4096.0)) * 6250.0 / var1;
    var1 = static_cast<double>(slot->dig_P9) * p * p / 2147483648.0;
    var2 = p * static_cast<double>(slot->dig_P8) / 32768.0;
    p = p + (var1 + var2 + static_cast<double>(slot->dig_P7)) / 16.0;
    pressHpa = static_cast<float>(p / 100.0);
  }

  float humPct = 0.0f;
  if (slot->is_bme280) {
    const int32_t adcH = (static_cast<int32_t>(raw[6]) << 8) | static_cast<int32_t>(raw[7]);
    double h = tFine - 76800.0;
    h = (adcH - (static_cast<double>(slot->dig_H4) * 64.0 +
                 static_cast<double>(slot->dig_H5) / 16384.0 * h)) *
        (static_cast<double>(slot->dig_H2) / 65536.0 *
         (1.0 + static_cast<double>(slot->dig_H6) / 67108864.0 * h *
                    (1.0 + static_cast<double>(slot->dig_H3) / 67108864.0 * h)));
    h = h * (1.0 - static_cast<double>(slot->dig_H1) * h / 524288.0);
    if (h > 100.0) h = 100.0;
    if (h < 0.0) h = 0.0;
    humPct = static_cast<float>(h);
  }

  slot->temp_c = tempC;
  slot->press_hpa = pressHpa;
  slot->hum_pct = humPct;
  slot->last_read_ms = nowMs;
  slot->valid = true;
  if (outTemp) *outTemp = tempC;
  if (outPress) *outPress = pressHpa;
  if (outHum) *outHum = humPct;
  return true;
}

bool HardwareDriver::readUltrasonicCm(int8_t trigPin, int8_t echoPin, float* outCm) const {
  if (trigPin < 0 || echoPin < 0 || !outCm) return false;
  digitalWrite(static_cast<uint8_t>(trigPin), LOW);
  delayMicroseconds(2);
  digitalWrite(static_cast<uint8_t>(trigPin), HIGH);
  delayMicroseconds(10);
  digitalWrite(static_cast<uint8_t>(trigPin), LOW);
  const unsigned long dur = pulseIn(static_cast<uint8_t>(echoPin), HIGH, 25000UL);
  if (dur == 0) return false;
  *outCm = (static_cast<float>(dur) * 0.0343f) * 0.5f;
  return true;
}
#endif

bool HardwareDriver::readSensor(const char* key, float* outValue) const {
  if (!ready_ || !outValue) return false;
  for (size_t i = 0; i < cfg_->sensor_count; ++i) {
    const SensorSpec& s = cfg_->sensors[i];
    if (!strEqual(s.key, key)) continue;

    float raw = 0.0f;
    switch (s.kind) {
      case SensorKind::DigitalInput:
        raw = static_cast<float>(gpio_->readDigital(s.pin));
        break;
      case SensorKind::AnalogRaw:
        raw = static_cast<float>(gpio_->readAnalog(s.pin));
        break;
      case SensorKind::AnalogPercent:
        raw = (static_cast<float>(gpio_->readAnalog(s.pin)) / 4095.0f) * 100.0f;
        break;
      case SensorKind::Simulated:
        raw = simulatedValues_[i];
        break;
      case SensorKind::DHT11_Temp:
      case SensorKind::DHT11_Hum: {
#ifdef ARDUINO
        float t = 0.0f, h = 0.0f;
        if (!readDhtCached(s.pin, false, &t, &h)) return false;
        raw = (s.kind == SensorKind::DHT11_Temp) ? t : h;
#else
        raw = simulatedValues_[i];
#endif
        break;
      }
      case SensorKind::DHT22_Temp:
      case SensorKind::DHT22_Hum: {
#ifdef ARDUINO
        float t = 0.0f, h = 0.0f;
        if (!readDhtCached(s.pin, true, &t, &h)) return false;
        raw = (s.kind == SensorKind::DHT22_Temp) ? t : h;
#else
        raw = simulatedValues_[i];
#endif
        break;
      }
      case SensorKind::BMP280_Temp:
      case SensorKind::BMP280_Press:
      case SensorKind::BME280_Hum: {
#ifdef ARDUINO
        float t = 0.0f, p = 0.0f, h = 0.0f;
        if (!readBmpCached(s.pin, s.pin2, s.param, &t, &p, &h)) return false;
        if (s.kind == SensorKind::BMP280_Temp) raw = t;
        else if (s.kind == SensorKind::BMP280_Press) raw = p;
        else raw = h;
#else
        raw = simulatedValues_[i];
#endif
        break;
      }
      case SensorKind::Ultrasonic_Cm: {
#ifdef ARDUINO
        if (!readUltrasonicCm(s.pin, s.pin2, &raw)) return false;
#else
        raw = simulatedValues_[i];
#endif
        break;
      }
    }
    *outValue = raw * s.scale + s.offset;
    return true;
  }
  return false;
}

void HardwareDriver::setSimulatedSensor(const char* key, float value) {
  if (!cfg_ || !key) return;
  for (size_t i = 0; i < cfg_->sensor_count; ++i) {
    if (strEqual(cfg_->sensors[i].key, key)) {
      simulatedValues_[i] = value;
      return;
    }
  }
}

void HardwareDriver::updateStatusLed(uint32_t nowMs, bool fault, uint8_t connectedPeers) {
  if (!ready_ || !gpio_ || cfg_->status_led_pin < 0) return;

  const uint32_t intervalMs = fault ? 150UL : (connectedPeers > 0 ? 1500UL : 500UL);
  if ((nowMs - ledLastToggleMs_) >= intervalMs) {
    ledLastToggleMs_ = nowMs;
    ledState_ = !ledState_;
    const bool pinHigh = cfg_->status_led_active_low ? !ledState_ : ledState_;
    gpio_->writeDigital(cfg_->status_led_pin, pinHigh);
  }
}

}  // namespace meshcore
