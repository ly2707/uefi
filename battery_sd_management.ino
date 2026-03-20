// ==================== 电池监测 ====================
void checkBattery() {
  int adcValue = analogRead(BATTERY_ADC_PIN);
  batteryVoltage = (adcValue / 4095.0) * 3.3 * 2;  // 假设分压比为2
  
  if (batteryVoltage < BATTERY_LOW_VOLTAGE && batteryVoltage > 2.0) {
    if (!lowBattery) {
      lowBattery = true;
      Serial.println("? 低电量警告！电压: " + String(batteryVoltage) + "V");
      // 低电量LED报警
      for (int i = 0; i < 5; i++) {
        setLED(CRGB(255, 0, 0));
        delay(200);
        setLED(CRGB(0, 0, 0));
        delay(200);
      }
    }
  } else {
    lowBattery = false;
  }
}

// ==================== SD卡状态检测 ====================
void checkSDCardStatus() {
  static bool lastSDCardReady = sdCardReady;
  
  // 检查SD卡状态
  if (sdCardReady) {
    // 尝试读取SD卡根目录，检查是否仍然可用
    File root = SD.open("/");
    if (!root) {
      // SD卡丢失
      sdCardReady = false;
      sdCardError = true;
      if (lastSDCardReady) {
        // 服务器模式下提示，客户端模式下静默
          if (currentMode == MODE_SERVER) {
            Serial.println("? SD卡已移除！");
            Serial.println("? 日志记录已暂停");
          }
        // LED闪烁报警
        for (int i = 0; i < 3; i++) {
          setLED(CRGB(255, 0, 0));
          delay(200);
          setLED(CRGB(0, 0, 0));
          delay(200);
        }
      }
    } else {
      root.close();
    }
  } else {
    // SD卡已丢失，尝试重新初始化
    initSDCard();
    if (sdCardReady && !lastSDCardReady) {
        // 服务器模式下提示，客户端模式下静默
        if (currentMode == MODE_SERVER) {
          Serial.println("? SD卡已重新连接！");
          Serial.println("? 日志记录已恢复");
        }
      // LED闪烁提示
      for (int i = 0; i < 3; i++) {
        setLED(CRGB(0, 255, 0));
        delay(200);
        setLED(CRGB(0, 0, 0));
        delay(200);
      }
    }
  }
  
  lastSDCardReady = sdCardReady;
}

// ==================== SD卡管理 ====================
void initSDCard() {
  // 开启SD卡电源
  digitalWrite(SD_POWER_PIN, HIGH);
  delay(100);
  
  // 初始化SPI（SCK=12, MISO=13, MOSI=11, CS=10）
  SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS_PIN);
  
  if (SD.begin(SD_CS_PIN)) {
    sdCardReady = true;
    sdCardError = false;
    // 服务器模式下提示，客户端模式下静默
    if (currentMode == MODE_SERVER && debugMode) {
      Serial.println("? SD卡初始化成功");
      Serial.println("  容量: " + String(SD.cardSize() / (1024 * 1024)) + " MB");
      Serial.println("  SPI引脚: SCK=" + String(SD_SCK) + " MISO=" + String(SD_MISO) + " MOSI=" + String(SD_MOSI) + " CS=" + String(SD_CS_PIN));
    }
    
    // 创建必要的目录
    if (currentMode == MODE_CLIENT) {
      createDirectory("/client");
      createDirectory("/client/" + client_id);
    } else {
      createDirectory("/server");
    }
  } else {
    sdCardReady = false;
    sdCardError = true;
    // 服务器模式下提示，客户端模式下静默
    if (currentMode == MODE_SERVER && debugMode) {
      Serial.println("? SD卡初始化失败 - 存储功能已禁用");
      Serial.println("  请检查SD卡引脚接线: SCK=" + String(SD_SCK) + " MISO=" + String(SD_MISO) + " MOSI=" + String(SD_MOSI) + " CS=" + String(SD_CS_PIN));
    }
  }
}

void powerOffSDCard() {
  if (sdCardReady) {
    SD.end();
    digitalWrite(SD_POWER_PIN, LOW);
    sdCardReady = false;
    Serial.println("SD卡已断电");
  }
}

void powerOnSDCard() {
  if (!sdCardReady) {
    digitalWrite(SD_POWER_PIN, HIGH);
    delay(100);
    initSDCard();
  }
}

void createDirectory(String path) {
  if (sdCardReady && !SD.exists(path)) {
    SD.mkdir(path);
    Serial.println("  创建目录: " + path);
  }
}

void saveDataToSD(String data, String clientId, bool isServer) {
  if (!sdCardReady) {
    // 服务器模式下提示，客户端模式下静默
    if (isServer) {
      Serial.println("? SD卡不可用，数据未保存: " + data);
    }
    return;
  }
  
  String path;
  if (isServer) {
    path = "/server/" + clientId + "/" + logFileName + "_" + clientId + "_" + getDateString() + ".txt";
    createDirectory("/server/" + clientId);
  } else {
    path = "/client/" + clientId + "/" + logFileName + "_" + clientId + "_" + getDateString() + ".txt";
    createDirectory("/client/" + clientId);
  }
  
  File file = SD.open(path, FILE_APPEND);
  if (file) {
    file.println(data);
    logFileSize = file.size();
    logCount++;
    file.close();
  } else {
    sdCardError = true;
    sdCardReady = false;  // 标记SD卡为不可用
    // 服务器模式下提示，客户端模式下静默
    if (isServer) {
      Serial.println("? 无法写入SD卡: " + path);
      Serial.println("? SD卡可能已移除");
    }
  }
}
