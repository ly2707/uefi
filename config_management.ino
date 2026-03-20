// ==================== 配置管理 ====================
void loadConfigFromEEPROM() {
  // 加载模式
  int savedMode = EEPROM.read(EEPROM_MODE_ADDR);
  if (savedMode == MODE_CLIENT || savedMode == MODE_SERVER) {
    currentMode = savedMode;
  } else {
    currentMode = MODE_CLIENT;
    saveModeToEEPROM();
  }
  
  // 加载UART2波特率
  EEPROM.get(EEPROM_UART2_BAUD_ADDR, uart2BaudRate);
  if (uart2BaudRate < 9600 || uart2BaudRate > 921600) {
    uart2BaudRate = DEFAULT_UART2_BAUD;
  }
  
  // 加载低功耗超时（已禁用）
  // EEPROM.get(EEPROM_LOWPOWER_TIMEOUT, lowPowerTimeout);
  // if (lowPowerTimeout < 10000 || lowPowerTimeout > 300000) {
  //   lowPowerTimeout = DEFAULT_LOWPOWER_TIMEOUT;
  // }
  
  // 加载客户端ID（但会被基于芯片ID的ID覆盖）
  char idBuffer[32];
  memset(idBuffer, 0, sizeof(idBuffer));  // 清空缓冲区
  for (int i = 0; i < 31; i++) {
    idBuffer[i] = EEPROM.read(EEPROM_CLIENT_ID_ADDR + i);
    if (idBuffer[i] == 0 || idBuffer[i] == 255) break;  // 遇到结束符或未写入的EEPROM(0xFF)停止
  }
  // 注意：客户端ID将在setup函数中被基于芯片ID的唯一ID覆盖
  
  Serial.println("配置已从EEPROM加载");
}

void saveModeToEEPROM() {
  EEPROM.write(EEPROM_MODE_ADDR, currentMode);
  EEPROM.commit();
}

void saveConfigToEEPROM() {
  // 保存UART2波特率
  EEPROM.put(EEPROM_UART2_BAUD_ADDR, uart2BaudRate);
  
  // EEPROM.put(EEPROM_LOWPOWER_TIMEOUT, lowPowerTimeout);  // 低功耗超时已禁用
  
  // 保存客户端ID
  for (int i = 0; i < client_id.length() && i < 32; i++) {
    EEPROM.write(EEPROM_CLIENT_ID_ADDR + i, client_id[i]);
  }
  EEPROM.write(EEPROM_CLIENT_ID_ADDR + client_id.length(), 0);
  
  EEPROM.commit();
  Serial.println("配置已保存到EEPROM");
}

// ==================== 模式切换 ====================
void switchMode() {
  currentMode = (currentMode == MODE_CLIENT) ? MODE_SERVER : MODE_CLIENT;
  saveModeToEEPROM();
  
  Serial.println("\n🔄 模式切换！");
  Serial.println("新模式: " + String(currentMode == MODE_CLIENT ? "客户端" : "服务器"));
  Serial.println("系统将重启...");
  
  // LED闪烁提示
  for (int i = 0; i < 5; i++) {
    setLED(CRGB(255, 255, 255));
    delay(100);
    setLED(CRGB(0, 0, 0));
    delay(100);
  }
  
  delay(500);
  ESP.restart();
}

void resetToDefault() {
  currentMode = MODE_CLIENT;
  uart2BaudRate = DEFAULT_UART2_BAUD;
  // lowPowerTimeout = DEFAULT_LOWPOWER_TIMEOUT;  // 低功耗超时已禁用
  saveModeToEEPROM();
  saveConfigToEEPROM();
  
  Serial.println("\n🔧 恢复默认设置！");
  Serial.println("系统将重启...");
  
  // LED闪烁提示
  for (int i = 0; i < 10; i++) {
    setLED(CRGB(255, 0, 0));
    delay(100);
    setLED(CRGB(0, 0, 0));
    delay(100);
  }
  
  delay(500);
  ESP.restart();
}

// ==================== 按键处理 ====================
void handleButton() {
  int buttonState = digitalRead(BUTTON_PIN);
  
  if (buttonState == LOW) {
    if (!buttonPressed) {
      buttonPressed = true;
      buttonPressTime = millis();
    }
  } else {
    if (buttonPressed) {
      unsigned long pressDuration = millis() - buttonPressTime;
      
      if (pressDuration >= LONG_PRESS) {
        Serial.println("检测到长按（" + String(pressDuration) + "ms）- 恢复默认");
        resetToDefault();
      } else if (pressDuration >= 50) {
        Serial.println("检测到短按（" + String(pressDuration) + "ms）- 切换模式");
        switchMode();
      }
      
      buttonPressed = false;
    }
  }
}
