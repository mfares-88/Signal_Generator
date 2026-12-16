static bool isValidEsp32S3OutputPin(int pin) {
  if (pin < 0 || pin > 48) {
    Serial.printf("[gen] pin %d out of range (0..48)\n", pin);
    return false;
  }
  // GPIO 22..25 do not exist on ESP32-S3.
  if (pin >= 22 && pin <= 25) {
    Serial.printf("[gen] pin %d not present on ESP32-S3\n", pin);
    return false;
  }
  // GPIO 26..32 are reserved for SPI flash / PSRAM on N4R8 modules.
  if (pin >= 26 && pin <= 32) {
    Serial.printf("[gen] pin %d reserved for flash/PSRAM on N4R8\n", pin);
    return false;
  }
  // Strapping pins — reject to avoid boot mode / JTAG conflicts.
  if (pin == 0 || pin == 3 || pin == 45 || pin == 46) {
    Serial.printf("[gen] pin %d is a strapping pin (reject)\n", pin);
    return false;
  }
  // Board-reserved set for JC4827W543:
  //   LCD QSPI: 45, 47, 21, 48, 40, 39
  //   Backlight: 1
  //   Touch (GT911): 8, 4, 3, 38
  //   SD card: 10, 11, 12, 13
  //   I2S audio: 42, 2, 41
  switch (pin) {
  case 45:
  case 47:
  case 21:
  case 48:
  case 40:
  case 39:
    Serial.printf("[gen] pin %d reserved for LCD QSPI\n", pin);
    return false;
  case 1:
    Serial.printf("[gen] pin %d reserved for LCD backlight\n", pin);
    return false;
  case 8:
  case 4:
  case 38:
    Serial.printf("[gen] pin %d reserved for GT911 touch\n", pin);
    return false;
  case 10:
  case 11:
  case 12:
  case 13:
    Serial.printf("[gen] pin %d reserved for SD card\n", pin);
    return false;
  case 42:
  case 2:
  case 41:
    Serial.printf("[gen] pin %d reserved for I2S audio\n", pin);
    return false;
  default:
    break;
  }
  return true;
}
