#pragma once

#include <Arduino.h>
#include <Wire.h>

class TouchDrvSPD2010 {
public:
  bool begin(TwoWire &wire, uint8_t address, int sda, int scl) {
    _wire = &wire;
    _address = address;
    _wire->begin(sda, scl);
    reset();
    return initTouchProtocol();
  }

  void setPins(int, int) {}
  void setMaxCoordinates(uint16_t, uint16_t) {}
  void setMirrorXY(bool, bool) {}
  void setSwapXY(bool) {}

  void reset() {
    if (!_wire) return;

    _wire->beginTransmission(TCA9554_ADDR);
    _wire->write(TCA9554_CONFIG_REG);
    _wire->write(0x00);
    if (_wire->endTransmission() != 0) return;

    uint8_t outputs = 0;
    if (!readTcaRegister(TCA9554_OUTPUT_REG, &outputs)) return;
    if (!writeTcaRegister(TCA9554_OUTPUT_REG, outputs & ~TOUCH_RESET_BIT))
      return;
    delay(50);
    if (writeTcaRegister(TCA9554_OUTPUT_REG, outputs | TOUCH_RESET_BIT))
      delay(50);
  }

  bool initTouchProtocol() {
    if (!_wire) return false;
    _wire->beginTransmission(_address);
    return _wire->endTransmission() == 0;
  }

  int getPoint(int16_t *x, int16_t *y, uint8_t count) {
    if (!_wire || !x || !y || count == 0) return 0;

    uint8_t status[4] = {};
    if (!readReg16(REG_TOUCH_STATUS, status, sizeof(status))) return 0;
    const uint8_t statusLow = status[0];
    const uint8_t statusHigh = status[1];
    const uint16_t readLength =
        (static_cast<uint16_t>(status[3]) << 8) | status[2];

    if (statusHigh & STATUS_TIC_IN_BIOS) {
      clearInterrupt();
      writeReg16(REG_CPU_START, 1);
      return 0;
    }

    if (statusHigh & STATUS_TIC_IN_CPU) {
      writeReg16(REG_POINT_MODE, 0);
      writeReg16(REG_TOUCH_START, 0);
      clearInterrupt();
      return 0;
    }

    if ((statusHigh & STATUS_CPU_RUN) && readLength == 0) {
      clearInterrupt();
      return 0;
    }

    if (!(statusLow & (STATUS_POINT_EXIST | STATUS_GESTURE))) {
      if ((statusHigh & STATUS_CPU_RUN) && (statusLow & STATUS_AUX))
        clearInterrupt();
      return 0;
    }

    uint8_t packet[64] = {};
    bool hasPoint = (statusLow & STATUS_POINT_EXIST) != 0;
    if (readLength < 4 || readLength > sizeof(packet) ||
        !readReg16(REG_HDP, packet, readLength)) {
      clearInterrupt();
      return 0;
    }

    const bool packetsDrained = drainRemainingPackets();
    if (!packetsDrained || !hasPoint || readLength < 10 ||
        (readLength - 4) % 6 != 0) {
      return 0;
    }

    const uint16_t pointCount = (readLength - 4) / 6;
    for (uint16_t i = 0; i < pointCount; ++i) {
      const uint16_t offset = 4 + i * 6;
      if (packet[offset] > 0x0A || packet[offset + 4] == 0) continue;

      *x = static_cast<int16_t>(
          ((static_cast<uint16_t>(packet[offset + 3] & 0xF0)) << 4) |
          packet[offset + 1]);
      *y = static_cast<int16_t>(
          ((static_cast<uint16_t>(packet[offset + 3] & 0x0F)) << 8) |
          packet[offset + 2]);
      return 1;
    }
    return 0;
  }

private:
  static constexpr uint8_t TCA9554_ADDR = 0x20;
  static constexpr uint8_t TCA9554_CONFIG_REG = 0x03;
  static constexpr uint8_t TCA9554_OUTPUT_REG = 0x01;
  static constexpr uint8_t TOUCH_RESET_BIT = 1 << 0;

  static constexpr uint16_t REG_HDP = 0x0003;
  static constexpr uint16_t REG_TOUCH_STATUS = 0x2000;
  static constexpr uint16_t REG_TOUCH_START = 0x4600;
  static constexpr uint16_t REG_POINT_MODE = 0x5000;
  static constexpr uint16_t REG_CPU_START = 0x0400;
  static constexpr uint16_t REG_CLEAR_INTERRUPT = 0x0200;
  static constexpr uint16_t REG_HDP_STATUS = 0xFC02;

  static constexpr uint8_t STATUS_POINT_EXIST = 0x01;
  static constexpr uint8_t STATUS_GESTURE = 0x02;
  static constexpr uint8_t STATUS_AUX = 0x08;
  static constexpr uint8_t STATUS_TIC_IN_BIOS = 0x40;
  static constexpr uint8_t STATUS_TIC_IN_CPU = 0x20;
  static constexpr uint8_t STATUS_CPU_RUN = 0x08;

  bool readTcaRegister(uint8_t reg, uint8_t *value) {
    _wire->beginTransmission(TCA9554_ADDR);
    _wire->write(reg);
    if (_wire->endTransmission(false) != 0 ||
        _wire->requestFrom(TCA9554_ADDR, static_cast<uint8_t>(1)) != 1)
      return false;
    *value = static_cast<uint8_t>(_wire->read());
    return true;
  }

  bool writeTcaRegister(uint8_t reg, uint8_t value) {
    _wire->beginTransmission(TCA9554_ADDR);
    _wire->write(reg);
    _wire->write(value);
    return _wire->endTransmission() == 0;
  }

  bool writeReg16(uint16_t reg, uint16_t value) {
    _wire->beginTransmission(_address);
    _wire->write(static_cast<uint8_t>(reg >> 8));
    _wire->write(static_cast<uint8_t>(reg));
    _wire->write(static_cast<uint8_t>(value));
    _wire->write(static_cast<uint8_t>(value >> 8));
    return _wire->endTransmission() == 0;
  }

  bool clearInterrupt() {
    return writeReg16(REG_CLEAR_INTERRUPT, 1);
  }

  bool readReg16(uint16_t reg, uint8_t *data, uint16_t length) {
    if (length == 0 || length > 255) return false;

    _wire->beginTransmission(_address);
    _wire->write(static_cast<uint8_t>(reg >> 8));
    _wire->write(static_cast<uint8_t>(reg));
    if (_wire->endTransmission(true) != 0 ||
        _wire->requestFrom(_address, static_cast<uint8_t>(length)) != length)
      return false;

    for (uint16_t i = 0; i < length; ++i) {
      if (!_wire->available()) return false;
      data[i] = static_cast<uint8_t>(_wire->read());
    }
    return true;
  }

  bool drainRemainingPackets() {
    uint8_t status[8] = {};
    uint8_t packet[64] = {};
    for (uint8_t attempt = 0; attempt < 8; ++attempt) {
      if (!readReg16(REG_HDP_STATUS, status, sizeof(status))) return false;
      if (status[5] == 0x82) return clearInterrupt();
      if (status[5] != 0x00) return false;

      const uint16_t remaining =
          static_cast<uint16_t>(status[2]) |
          (static_cast<uint16_t>(status[3]) << 8);
      if (remaining == 0 || remaining > sizeof(packet) ||
          !readReg16(REG_HDP, packet, remaining))
        return false;
    }

    clearInterrupt();
    return false;
  }

  TwoWire *_wire = nullptr;
  uint8_t _address = 0;
};
