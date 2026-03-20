// ==================== UART透传 ====================
void handleUART2ToDebug() {
  // 处理UART2接收，发送到调试串口
  if (Serial2.available()) {
    String data = Serial2.readStringUntil('\n');
    data.trim();
    
    if (data.length() > 0) {
      // 发送到调试串口（带回显）
      Serial.println("[UART2] " + data);
      
      // 记录日志
      if (logToSD) {
        saveDataToSD("[UART2] " + data, client_id, false);
      }
    }
  }
}

void handleUSBSerial() {
  // 处理USB CDC串口输入
  if (Serial.available()) {
    char incoming = Serial.read();
    
    if (incoming == '\n' || incoming == '\r') {
      // 行结束，处理完整命令
      if (usbRxBuffer.length() > 0) {
        String command = usbRxBuffer;
        usbRxBuffer = "";
        
        // 处理命令
        handleCommand(command);
      }
    } else {
      // 累加字符到缓冲区
      usbRxBuffer += incoming;
      
      // 限制缓冲区大小
      if (usbRxBuffer.length() > UART_BUFFER_SIZE) {
        usbRxBuffer = "";
        Serial.println("✗ 输入缓冲区溢出");
      }
    }
  }
}

String formatClientData(String data) {
  // 格式化客户端数据，添加时间戳等信息
  unsigned long timestamp = millis();
  return "[" + String(timestamp) + "] " + data;
}

// ==================== 指令解析 ====================
void handleCommand(String command) {
  command.trim();
  
  if (command.length() == 0) return;
  
  if (command == "AT+HELP" || command == "AT+?") {
    printHelp();
  } else if (command == "AT+SWITCH") {
    switchMode();
  } else if (command == "AT+RESET") {
    resetToDefault();
  } else if (command == "AT+STATUS") {
    Serial.println("\n系统状态:");
    Serial.println("  模式: " + String(currentMode == MODE_CLIENT ? "客户端" : "服务器"));
    Serial.println("  WiFi: " + String(wifiConnected ? "已连接" : "未连接"));
    Serial.println("  TCP: " + String(tcpConnected ? "已连接" : "未连接"));
    Serial.println("  SD卡: " + String(sdCardReady ? "已就绪" : "未就绪"));
    Serial.println("  日志: " + logFileName + " (" + String(logCount) + " 条)");
    Serial.println("  电池: " + String(batteryVoltage) + "V" + (lowBattery ? " (低电量)" : ""));
  } else if (command == "AT+CLIENTS") {
    if (currentMode == MODE_SERVER) {
      int count = getConnectedClientCount();
      Serial.println("\n已连接客户端: " + String(count));
      for (int i = 0; i < MAX_CLIENTS; i++) {
        if (serverClients[i] && serverClients[i].connected()) {
          Serial.println("  客户端 " + String(i) + ": " + serverClients[i].remoteIP().toString());
        }
      }
    } else {
      Serial.println("✗ 此命令仅在服务器模式下可用");
    }
  } else if (command.startsWith("AT+LOGNAME ")) {
    String newName = command.substring(10);
    logFileName = newName;
    saveConfigToEEPROM();
    Serial.println("✓ 日志文件名已设置为: " + logFileName);
  } else if (command.startsWith("AT+BAUD ")) {
    String baudStr = command.substring(8);
    unsigned long newBaud = baudStr.toInt();
    if (newBaud >= 9600 && newBaud <= 921600) {
      uart2BaudRate = newBaud;
      Serial2.begin(uart2BaudRate, SERIAL_8N1, UART2_RX_PIN, UART2_TX_PIN);
      saveConfigToEEPROM();
      Serial.println("✓ UART2波特率已设置为: " + String(uart2BaudRate));
    } else {
      Serial.println("✗ 无效的波特率");
    }
  } else if (command == "AT+DEBUG=ON") {
    debugMode = true;
    saveConfigToEEPROM();
    Serial.println("✓ Debug模式已开启");
  } else if (command == "AT+DEBUG=OFF") {
    debugMode = false;
    saveConfigToEEPROM();
    Serial.println("✓ Debug模式已关闭");
  } else if (command == "AT+RESTART") {
    Serial.println("系统将重启...");
    ESP.restart();
  } else if (command == "AT+RAW") {
    // 进入RAW模式（透明透传，不进行命令解析）
    Serial.println("进入RAW模式（输入 'AT+EXIT' 退出）");
    while (true) {
      // 从USB读取并发送到UART2
      if (Serial.available()) {
        String data = Serial.readStringUntil('\n');
        if (data == "AT+EXIT") {
          Serial.println("退出RAW模式");
          break;
        }
        Serial2.println(data);
      }
      
      // 从UART2读取并发送到USB
      if (Serial2.available()) {
        String data = Serial2.readStringUntil('\n');
        Serial.println("[UART2] " + data);
      }
      
      delay(10);
    }
  } else if (command == "AT+POWER=ON") {
    powerOn();
  } else if (command == "AT+POWER=OFF") {
    powerOff();
  } else if (command == "AT+POWER=TRIGGER") {
    triggerShutdown();
  } else if (command == "AT+RESET=CPU") {
    resetCPU();
  } else {
    // 未知命令，发送到UART2
    Serial2.println(command);
    Serial.println("[发送] " + command);
  }
}

// ==================== 工具函数 ====================
void setLED(CRGB color) {
  leds[0] = color;
  FastLED.show();
}

void updateLEDStatus() {
  // 根据系统状态更新LED
  LEDState newState = LED_OFF;
  
  if (lowBattery) {
    newState = LED_LOW_BATTERY;
  } else if (sdCardError) {
    newState = LED_SD_ERROR;
  } else if (currentMode == MODE_CLIENT) {
    if (tcpConnected) {
      newState = LED_SOLID_GREEN;
    } else if (wifiConnected) {
      newState = LED_SOLID_YELLOW;
    } else {
      newState = LED_FAST_BLINK;
    }
  } else { // 服务器模式
    if (getConnectedClientCount() > 0) {
      newState = LED_SOLID_GREEN;
    } else {
      newState = LED_SLOW_BLINK;
    }
  }
  
  if (newState != currentLEDState) {
    currentLEDState = newState;
    lastLEDToggle = millis();
    breatheValue = 0;
  }
  
  switch (currentLEDState) {
    case LED_OFF:
      setLED(CRGB(0, 0, 0));
      break;
    case LED_FAST_BLINK:
      if (millis() - lastLEDToggle > 200) {
        ledBlinkState = !ledBlinkState;
        setLED(ledBlinkState ? CRGB(0, 0, 255) : CRGB(0, 0, 0));
        lastLEDToggle = millis();
      }
      break;
    case LED_SLOW_BLINK:
      if (millis() - lastLEDToggle > 1000) {
        ledBlinkState = !ledBlinkState;
        setLED(ledBlinkState ? CRGB(0, 255, 0) : CRGB(0, 0, 0));
        lastLEDToggle = millis();
      }
      break;
    case LED_BREATHE:
      if (millis() - lastLEDToggle > 20) {
        breatheValue += 5;
        if (breatheValue > 255) breatheValue = 0;
        setLED(CRGB(0, breatheValue, 0));
        lastLEDToggle = millis();
      }
      break;
    case LED_SOLID_GREEN:
      setLED(CRGB(0, 255, 0));
      break;
    case LED_SOLID_YELLOW:
      setLED(CRGB(255, 255, 0));
      break;
    case LED_SOLID_RED:
      setLED(CRGB(255, 0, 0));
      break;
    case LED_SINGLE_FLASH:
      setLED(CRGB(255, 255, 255));
      delay(100);
      setLED(CRGB(0, 0, 0));
      currentLEDState = previousLEDState;
      break;
    case LED_SD_ERROR:
      if (millis() - lastLEDToggle > 300) {
        ledBlinkState = !ledBlinkState;
        setLED(ledBlinkState ? CRGB(255, 0, 0) : CRGB(0, 0, 0));
        lastLEDToggle = millis();
      }
      break;
    case LED_LOW_BATTERY:
      if (millis() - lastLEDToggle > 500) {
        ledBlinkState = !ledBlinkState;
        setLED(ledBlinkState ? CRGB(255, 0, 0) : CRGB(0, 0, 0));
        lastLEDToggle = millis();
      }
      break;
  }
}

void flashLED() {
  previousLEDState = currentLEDState;
  currentLEDState = LED_SINGLE_FLASH;
}

String getDateString() {
  // 返回系统启动时间，用于生成唯一的日志文件名
  return String(systemStartTime / 1000);
}

// ==================== 电源控制函数 ====================
void powerOn() {
  Serial.println("→ 开机操作...");
  // 关机模式下拉低gpio1秒
  digitalWrite(POWER_CONTROL_PIN, LOW);
  delay(1000);
  digitalWrite(POWER_CONTROL_PIN, HIGH);
  Serial.println("✓ 开机操作完成");
}

void powerOff() {
  Serial.println("→ 关机操作...");
  // 开机状态下拉低gpio5秒，强制关机
  Serial.println("⚠ 正在执行关机操作，拉低GPIO 5秒...");
  digitalWrite(POWER_CONTROL_PIN, LOW);
  delay(5000);
  digitalWrite(POWER_CONTROL_PIN, HIGH);
  Serial.println("✓ 关机操作完成");
}

void triggerShutdown() {
  Serial.println("→ 触发关机提示...");
  // 拉低一秒，按键提示关机
  digitalWrite(POWER_CONTROL_PIN, LOW);
  delay(1000);
  digitalWrite(POWER_CONTROL_PIN, HIGH);
  Serial.println("✓ 关机提示已触发");
}

void resetCPU() {
  Serial.println("→ 复位操作...");
  // 拉低就复位
  digitalWrite(RESET_CONTROL_PIN, LOW);
  delay(100);
  digitalWrite(RESET_CONTROL_PIN, HIGH);
  Serial.println("✓ 复位操作完成");
}

void printHelp() {
  Serial.println("\nAT指令帮助:");
  Serial.println("  AT+HELP/AT+?    - 显示此帮助");
  Serial.println("  AT+SWITCH       - 切换工作模式");
  Serial.println("  AT+RESET        - 恢复默认设置");
  Serial.println("  AT+STATUS       - 显示系统状态");
  Serial.println("  AT+CLIENTS      - 显示已连接客户端（服务器模式）");
  Serial.println("  AT+LOGNAME <name> - 设置日志文件名");
  Serial.println("  AT+BAUD <rate>  - 设置UART2波特率");
  Serial.println("  AT+DEBUG=ON/OFF - 开启/关闭Debug模式");
  Serial.println("  AT+RESTART      - 重启系统");
  Serial.println("  AT+RAW          - 进入透明透传模式（输入 'AT+EXIT' 退出）");
  Serial.println("  AT+POWER=ON     - 开机操作");
  Serial.println("  AT+POWER=OFF    - 关机操作");
  Serial.println("  AT+POWER=TRIGGER - 触发关机提示");
  Serial.println("  AT+RESET=CPU    - 复位CPU");
  Serial.println("  其他命令        - 发送到UART2");
  Serial.println("\n长按按键5秒恢复默认设置");
  Serial.println("短按按键2秒切换工作模式");
}
