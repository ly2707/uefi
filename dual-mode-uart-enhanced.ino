#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <WiFiServer.h>
#include <WiFiManager.h>  // 智能配网
#include <EEPROM.h>
#include <SD.h>
#include <SPI.h>
#include <FastLED.h>
#include <esp_sleep.h>
#include <driver/uart.h>

// ==================== 版本信息 ====================
#define FIRMWARE_VERSION "v2.2.4"  // 新增UART调试信息
#define VERSION_MAJOR 2
#define VERSION_MINOR 2
#define VERSION_PATCH 4

// 版本历史：`
// v2.2.4 - 2024-03-13 - 新增UART调试信息，修复接收问题
// v2.2.3 - 2024-03-13 - 新增UART1↔UART2双向透传
// v2.2.2 - 2024-03-13 - 修复UART收发异常、USB转发失效、调试串口显示
// v2.2.1 - 2024-03-13 - 修复switch case编译错误
// v2.2 - 2024-03-13 - 新增WiFi日志查看、自定义日志名称
// v2.1 - 2024-03-13 - 优化SD卡引脚配置（CS=GPIO10）
// v2.0 - 2024-03-13 - 新增低功耗、双向串口、智能配网
// v1.0 - 2024-03-11 - 初始版本（双模式UART透传）

// ==================== 配置参数 ====================
// 模式定义
#define MODE_CLIENT   0
#define MODE_SERVER   1

// EEPROM地址分配
#define EEPROM_SIZE   256
#define EEPROM_MODE_ADDR          0
#define EEPROM_CLIENT_ID_ADDR     10
#define EEPROM_UART2_BAUD_ADDR    46
#define EEPROM_LOWPOWER_TIMEOUT   54
#define EEPROM_WIFI_SSID_ADDR     60
#define EEPROM_WIFI_PASS_ADDR     100

// 按键配置
#define BUTTON_PIN    0
#define SHORT_PRESS   2000   // 短按阈值（毫秒）
#define LONG_PRESS    5000   // 长按阈值（毫秒）

// 配网模式触发引脚
#define CONFIG_MODE_PIN  2   // GPIO2 用于触发配网模式

// LED配置
#define LED_PIN       48
#define LED_NUM       1
#define LED_TYPE      NEOPIXEL

// ========== UART2配置 ==========
#define UART2_RX_PIN  16
#define UART2_TX_PIN  17
#define DEFAULT_UART2_BAUD  115200

// SD卡配置
#define SD_CS_PIN     10
#define SD_MOSI       11
#define SD_MISO       13
#define SD_SCK        12
#define SD_POWER_PIN  8   // 修改：避免与UART1引脚冲突

// 电池监测（ADC引脚）
#define BATTERY_ADC_PIN  1
#define BATTERY_LOW_VOLTAGE  3.3   // 低电压阈值

// 低功耗配置（已禁用）
// #define DEFAULT_LOWPOWER_TIMEOUT  30000   // 默认30秒
// #define LIGHT_SLEEP_CURRENT_LIMIT  10     // 浅睡眠目标电流(mA)
// #define DEEP_SLEEP_CURRENT_LIMIT   0.1   // 深度睡眠目标电流(mA)

// WiFi配置（服务器模式）
const char* ap_ssid = "ESP32_UART_Server";
const char* ap_password = "12345678";
const int server_listen_port = 8080;

// WiFi配置（客户端模式）
const char* client_wifi_ssid = ap_ssid;  // 使用服务器端的WiFi名称
const char* client_wifi_password = ap_password;  // 使用服务器端的WiFi密码
const char* server_ip = "192.168.1.1";  // 服务器模式的IP地址
const int server_port = 8080;

// 智能配网
const char* wifimanager_ssid = "ESP32_Config";
const char* wifimanager_password = "12345678";

// 客户端ID
String client_id = "ESP32_CLIENT_001";

// ==================== 全局变量 ====================
// 系统状态
int currentMode = MODE_CLIENT;
bool modeChanged = false;
// bool lowPowerMode = false;  // 低功耗模式已禁用
unsigned long lastActivityTime = 0;
// unsigned long lowPowerTimeout = DEFAULT_LOWPOWER_TIMEOUT;  // 低功耗超时已禁用

// 系统启动时间（用于生成唯一的日志文件名）
unsigned long systemStartTime = 0;

// ========== UART2波特率 ==========
unsigned long uart2BaudRate = DEFAULT_UART2_BAUD;

// 按键相关
unsigned long buttonPressTime = 0;
bool buttonPressed = false;

// LED相关
CRGB leds[LED_NUM];
unsigned long lastLEDToggle = 0;
int ledBlinkState = 0;
int breatheValue = 0;

// LED状态枚举
enum LEDState {
  LED_OFF,
  LED_FAST_BLINK,      // 快闪 - 客户端模式
  LED_SLOW_BLINK,      // 慢闪 - 服务器模式
  LED_BREATHE,         // 呼吸灯 - 低功耗待机
  LED_SOLID_GREEN,     // 常亮绿 - 已连接
  LED_SOLID_YELLOW,    // 常亮黄 - 部分连接
  LED_SOLID_RED,       // 常亮红 - 未连接
  LED_SINGLE_FLASH,    // 单次短闪 - 收到指令
  LED_SD_ERROR,        // SD卡错误闪烁
  LED_LOW_BATTERY      // 低电量闪烁
};

LEDState currentLEDState = LED_OFF;
LEDState previousLEDState = LED_OFF;

// 网络相关
WiFiClient tcpClient;
WiFiServer tcpServer(server_listen_port);
WiFiManager wm;
bool wifiConnected = false;
bool tcpConnected = false;
bool configMode = false;

// Web服务器（日志查看）
WiFiServer webServer(80);
bool webServerEnabled = true;

// 日志配置
String logFileName = "uart_log";  // 默认日志文件名
String logFilePath = "";          // 日志文件完整路径
bool logToSD = true;              // 是否记录到SD卡
unsigned long logFileSize = 0;    // 日志文件大小
unsigned int logCount = 0;        // 日志条数

// Debug模式控制
bool debugMode = true;             // 默认开启debug模式

// 客户端列表（服务器模式）
#define MAX_CLIENTS  5
WiFiClient serverClients[MAX_CLIENTS];
String clientSerialData[MAX_CLIENTS];  // 存储每个客户端的实时串口数据

// SD卡状态
bool sdCardReady = false;
bool sdCardError = false;

// 电池状态
float batteryVoltage = 0;
bool lowBattery = false;

// ========== UART2/USB缓冲区 ==========
String uart2RxBuffer = "";  // UART2接收缓冲区
String usbRxBuffer = "";    // USB接收缓冲区
#define UART_BUFFER_SIZE  1024  // 缓冲区大小限制

// ==================== 初始化函数 ====================
void setup() {
  // 初始化调试串口（优先）
  Serial.begin(115200);
  while (!Serial) delay(10);
  
  Serial.println("\n========================================");
  Serial.println("  ESP32-S3 UART2透传系统");
  Serial.println("  版本: " + String(FIRMWARE_VERSION));
  Serial.println("  功能: 调试串口 ↔ UART2 双向透传");
  Serial.println("========================================");
  
  // 初始化EEPROM（先加载配置，再初始化UART）
  EEPROM.begin(EEPROM_SIZE);
  loadConfigFromEEPROM();
  
  // ========== 初始化UART2 ==========
  Serial2.begin(uart2BaudRate, SERIAL_8N1, UART2_RX_PIN, UART2_TX_PIN);
  
  if (debugMode) {
    Serial.print("✓ UART2初始化完成，波特率: ");
    Serial.println(uart2BaudRate);
    Serial.print("✓ UART2引脚: RX=");
    Serial.print(UART2_RX_PIN);
    Serial.print(" TX=");
    Serial.println(UART2_TX_PIN);
    
    // 测试UART2发送
    Serial2.println("UART2 Test Message");
    Serial.println("✓ UART2测试消息已发送");
  }
  
  // 初始化LED
  FastLED.addLeds<LED_TYPE, LED_PIN>(leds, LED_NUM);
  FastLED.setBrightness(100);
  FastLED.show();
  
  // 初始化按键
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  
  // 初始化SD卡电源控制（修改引脚避免冲突）
  pinMode(SD_POWER_PIN, OUTPUT);
  digitalWrite(SD_POWER_PIN, HIGH);
  
  // 初始化电池监测
  pinMode(BATTERY_ADC_PIN, INPUT);
  
  // 初始化SD卡
  initSDCard();
  
  // 检测电池电压
  checkBattery();
  
  // 根据模式初始化网络
  if (currentMode == MODE_CLIENT) {
    initClientMode();
  } else {
    initServerMode();
  }
  
  // 使用芯片ID生成唯一客户端ID
  uint32_t chipId = 0;
  for (int i = 0; i < 17; i = i + 8) {
    chipId |= ((ESP.getEfuseMac() >> (40 - i)) & 0xff) << i;
  }
  client_id = "ESP32_CLIENT_" + String(chipId, HEX);
  saveConfigToEEPROM();  // 保存新的客户端ID
  
  // 初始化系统启动时间
  systemStartTime = millis();
  
  // 初始化Web服务器（日志查看）
  initWebServer();
  
  // 更新活动时间
  lastActivityTime = millis();
  
  if (debugMode) {
    Serial.println("========================================");
    Serial.println("系统启动完成！");
    Serial.println("当前模式: " + String(currentMode == MODE_CLIENT ? "客户端" : "服务器"));
    Serial.println("UART2波特率: " + String(uart2BaudRate));
    Serial.println("客户端ID: " + client_id);
    Serial.println("日志文件名: " + logFileName);
    Serial.println("电池电压: " + String(batteryVoltage) + "V");
    Serial.println("========================================\n");
    
    printHelp();
  }
}

// ==================== 主循环 ====================
void loop() {
  // 处理按键
  handleButton();
  
  // 检查电池
  if (millis() % 10000 == 0) {  // 每10秒检查一次
    checkBattery();
  }
  
  // 检查SD卡状态（热插拔检测）
  if (millis() % 2000 == 0) {  // 每2秒检查一次
    checkSDCardStatus();
  }
  
  // 低功耗功能已禁用
  // if (!lowPowerMode) {
  //   checkLowPowerCondition();
  // }
  
  // 处理USB CDC串口（双向通信）
  handleUSBSerial();
  
  // ========== UART2透传 ==========
  handleUART2ToDebug();  // UART2 RX → 调试串口显示
  
  // 处理Web服务器（日志查看）
  handleWebServer();
  
  // 根据模式执行不同逻辑（低功耗功能已禁用）
  // if (!lowPowerMode) {
    if (currentMode == MODE_CLIENT) {
      runClientMode();
    } else {
      runServerMode();
    }
  // } else {
  //   // 低功耗模式处理
  //   handleLowPowerMode();
  // }
  
  // 更新LED状态
  updateLEDStatus();
}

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
  
  Serial.println("\n⚠ 模式切换！");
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
  
  Serial.println("\n⚠ 恢复默认设置！");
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

// ==================== 电池监测 ====================
void checkBattery() {
  int adcValue = analogRead(BATTERY_ADC_PIN);
  batteryVoltage = (adcValue / 4095.0) * 3.3 * 2;  // 假设分压比为2
  
  if (batteryVoltage < BATTERY_LOW_VOLTAGE && batteryVoltage > 2.0) {
    if (!lowBattery) {
      lowBattery = true;
      Serial.println("⚠ 低电量警告！电压: " + String(batteryVoltage) + "V");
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
          Serial.println("⚠ SD卡已移除！");
          Serial.println("✗ 日志记录已暂停");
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
        Serial.println("✓ SD卡已重新连接！");
        Serial.println("✓ 日志记录已恢复");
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
      Serial.println("✓ SD卡初始化成功");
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
      Serial.println("✗ SD卡初始化失败 - 存储功能已禁用");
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
      Serial.println("⚠ SD卡不可用，数据未保存: " + data);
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
      Serial.println("✗ 无法写入SD卡: " + path);
      Serial.println("⚠ SD卡可能已移除");
    }
  }
}

// ==================== Web服务器（日志查看） ====================
void initWebServer() {
  if (webServerEnabled && (wifiConnected || currentMode == MODE_SERVER)) {
    webServer.begin();
    Serial.println("✓ Web服务器已启动");
    Serial.println("  访问地址: http://" + WiFi.localIP().toString());
    Serial.println("  日志查看: http://" + WiFi.localIP().toString() + "/logs");
    Serial.println("  系统状态: http://" + WiFi.localIP().toString() + "/status");
  }
}

void handleWebServer() {
  if (!webServerEnabled) return;
  
  WiFiClient client = webServer.available();
  if (client) {
    // 不需要打印Web客户端连接信息
    String request = client.readStringUntil('\r');
    client.flush();
    
    // 解析请求
    if (request.indexOf("GET / ") >= 0) {
      handleRootPage(client);
    } else if (request.indexOf("GET /logs") >= 0) {
      handleLogsPage(client, request);
    } else if (request.indexOf("GET /status ") >= 0) {
      handleStatusPage(client);
    } else if (request.indexOf("GET /client") >= 0) {
      handleClientPage(client, request);
    } else if (request.indexOf("GET /config ") >= 0) {
      handleConfigPage(client);
    } else if (request.indexOf("POST /saveconfig") >= 0) {
      handleSaveConfig(client);
    } else if (request.indexOf("GET /download") >= 0) {
      handleDownloadLog(client, request);
    } else if (request.indexOf("GET /clear ") >= 0) {
      handleClearLog(client);
    } else {
      handleNotFound(client);
    }
    
    delay(10);
    client.stop();
  }
}

void handleRootPage(WiFiClient client) {
  String html = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\n";
  html += "<!DOCTYPE html><html><head><meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0, user-scalable=yes'>";
  html += "<title>ESP32 UART 系统</title>";
  html += "<style>body{font-family:Arial;margin:10px;background:#f0f0f0;font-size:16px;}";
  html += ".container{max-width:100%;margin:0 auto;background:white;padding:15px;border-radius:10px;box-sizing:border-box;}";
  html += "h1{color:#333;border-bottom:2px solid #4CAF50;padding-bottom:10px;font-size:24px;}";
  html += "h2{font-size:20px;}";
  html += "h3{font-size:18px;}";
  html += ".menu{margin:20px 0;}";
  html += ".menu a{display:block;padding:15px 20px;margin:10px 0;background:#4CAF50;color:white;text-decoration:none;border-radius:5px;text-align:center;font-size:18px;}";
  html += ".menu a:hover{background:#45a049;}";
  html += ".info{background:#e7f3fe;border-left:4px solid #2196F3;padding:15px;margin:15px 0;font-size:16px;}";
  html += "strong{font-size:16px;}";
  html += "@media screen and (min-width: 600px) {"; 
  html += ".container{max-width:800px;padding:20px;}";
  html += ".menu a{display:inline-block;margin:5px;}";
  html += "}";
  html += "</style></head><body>";
  html += "<div class='container'>";
  html += "<h1>🔧 ESP32 UART 双模式系统</h1>";
  html += "<div class='info'>";
  html += "<strong>固件版本:</strong> " + String(FIRMWARE_VERSION) + "<br>";
  html += "<strong>当前模式:</strong> " + String(currentMode == MODE_CLIENT ? "客户端" : "服务器") + "<br>";
  html += "<strong>WiFi状态:</strong> " + String(wifiConnected ? "已连接" : "未连接") + "<br>";
  html += "<strong>SD卡状态:</strong> " + String(sdCardReady ? "正常" : "异常") + "<br>";
  html += "<strong>UART1↔UART2透传:</strong> 已启用<br>";  // 新增
  html += "</div>";
  html += "<div class='menu'>";
  html += "<a href='/logs'>📋 日志管理</a>";
  html += "<a href='/status'>📊 系统状态</a>";
  html += "<a href='/config'>⚙️ 系统配置</a>";
  html += "</div>";
  
  // 实时串口状态
  html += "<div class='info'>";
  html += "<h3>📡 实时串口状态</h3>";
  html += "<strong>UART2波特率:</strong> " + String(uart2BaudRate) + "<br>";
  html += "<strong>UART2引脚:</strong> RX=" + String(UART2_RX_PIN) + " TX=" + String(UART2_TX_PIN) + "<br>";
  html += "<strong>串口透传:</strong> 已启用<br>";
  if (currentMode == MODE_SERVER) {
    int clientCount = getConnectedClientCount();
    html += "<strong>已连接客户端:</strong> " + String(clientCount) + "<br>";
    if (clientCount > 0) {
      html += "<br><strong>客户端列表:</strong><br>";
      for (int i = 0; i < MAX_CLIENTS; i++) {
        if (serverClients[i] && serverClients[i].connected()) {
          html += "客户端 " + String(i) + ": " + serverClients[i].remoteIP().toString() + "<br>";
          html += "<a href='/client?index=" + String(i) + "'>查看实时串口信息</a><br>";
        }
      }
    }
  }
  html += "</div>";
  html += "</div></body></html>";
  
  client.println(html);
}

void handleLogsPage(WiFiClient client, String request) {
  // 解析请求参数
  String requestedFile = "";
  String clientId = "";
  int page = 1;
  int pageSize = 50;
  
  int fileParamIndex = request.indexOf("file=");
  if (fileParamIndex >= 0) {
    int endIndex = request.indexOf(" ", fileParamIndex);
    if (endIndex < 0) endIndex = request.length();
    int ampIndex = request.indexOf("&", fileParamIndex);
    if (ampIndex >= 0 && ampIndex < endIndex) endIndex = ampIndex;
    requestedFile = request.substring(fileParamIndex + 5, endIndex);
  }
  
  int clientParamIndex = request.indexOf("client=");
  if (clientParamIndex >= 0) {
    int endIndex = request.indexOf(" ", clientParamIndex);
    if (endIndex < 0) endIndex = request.length();
    int ampIndex = request.indexOf("&", clientParamIndex);
    if (ampIndex >= 0 && ampIndex < endIndex) endIndex = ampIndex;
    clientId = request.substring(clientParamIndex + 7, endIndex);
  }
  
  int pageParamIndex = request.indexOf("page=");
  if (pageParamIndex >= 0) {
    int endIndex = request.indexOf(" ", pageParamIndex);
    if (endIndex < 0) endIndex = request.length();
    int ampIndex = request.indexOf("&", pageParamIndex);
    if (ampIndex >= 0 && ampIndex < endIndex) endIndex = ampIndex;
    page = request.substring(pageParamIndex + 5, endIndex).toInt();
    if (page < 1) page = 1;
  }
  
  // 构建响应
  String html = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\n";
  html += "<!DOCTYPE html><html><head><meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0, user-scalable=yes'>";
  html += "<title>日志查看</title>";
  html += "<style>body{font-family:Arial;margin:10px;background:#f0f0f0;font-size:16px;}";
  html += ".container{max-width:100%;margin:0 auto;background:white;padding:15px;border-radius:10px;box-sizing:border-box;}";
  html += "h1{color:#333;font-size:24px;}";
  html += "h2{color:#666;font-size:20px;}";
  html += ".log{background:#f9f9f9;border:1px solid #ddd;padding:15px;margin:15px 0;font-family:monospace;white-space:pre-wrap;font-size:14px;}";
  html += ".back{display:inline-block;padding:15px 20px;background:#4CAF50;color:white;text-decoration:none;border-radius:5px;margin:10px 0;font-size:16px;}";
  html += ".file-list{margin:20px 0;}";
  html += ".client-list{margin:20px 0;}";
  html += ".client-item{padding:15px;border-bottom:1px solid #eee;font-size:16px;}";
  html += ".client-item a{text-decoration:none;color:#333;font-size:16px;}";
  html += ".client-item a:hover{color:#4CAF50;}";
  html += ".file-item{padding:15px;border-bottom:1px solid #eee;font-size:16px;}";
  html += ".file-item a{text-decoration:none;color:#333;font-size:16px;}";
  html += ".file-item a:hover{color:#4CAF50;}";
  html += ".file-size{float:right;color:#999;font-size:14px;}";
  html += ".pagination{margin:20px 0;text-align:center;}";
  html += ".pagination a{display:inline-block;padding:8px 12px;margin:0 5px;background:#f0f0f0;text-decoration:none;color:#333;border-radius:3px;font-size:14px;}";
  html += ".pagination a:hover{background:#4CAF50;color:white;}";
  html += "@media screen and (min-width: 600px) {"; 
  html += ".container{max-width:1000px;padding:20px;}";
  html += "}";
  html += "</style></head><body>";
  html += "<div class='container'>";
  html += "<h1>📋 系统日志</h1>";
  html += "<a href='/' class='back'>← 返回首页</a>";
  
  if (sdCardReady) {
    if (currentMode == MODE_SERVER) {
      // 服务器模式：显示客户端列表
      if (clientId == "") {
        html += "<h2>客户端列表</h2>";
        html += "<div class='client-list'>";
        
        // 确保服务器目录存在
        createDirectory("/server");
        
        File serverDir = SD.open("/server");
        if (serverDir && serverDir.isDirectory()) {
          File clientDir = serverDir.openNextFile();
          bool hasClients = false;
          
          while (clientDir) {
            if (clientDir.isDirectory()) {
              hasClients = true;
              String dirName = clientDir.name();
              
              // 计算客户端日志文件数量
              int fileCount = 0;
              File logFile = clientDir.openNextFile();
              while (logFile) {
                if (!logFile.isDirectory()) {
                  fileCount++;
                }
                logFile = clientDir.openNextFile();
              }
              
              html += "<div class='client-item'>";
              html += "<a href='/logs?client=" + dirName + "'>" + dirName + "</a>";
              html += "<span class='file-size'>" + String(fileCount) + " 个日志文件</span>";
              html += "</div>";
            }
            clientDir = serverDir.openNextFile();
          }
          
          if (!hasClients) {
            html += "<div class='client-item'>暂无客户端日志</div>";
          }
          
          serverDir.close();
        } else {
          html += "<div class='client-item'>无法打开服务器目录</div>";
        }
        html += "</div>";
      } else {
        // 显示指定客户端的日志文件
        String logDir = "/server/" + clientId;
        
        // 确保目录存在
        createDirectory(logDir);
        
        // 列出所有日志文件
        html += "<h2>" + clientId + " 的日志文件</h2>";
        html += "<a href='/logs' class='back'>← 返回客户端列表</a>";
        html += "<div class='file-list'>";
        
        File dir = SD.open(logDir);
        if (dir && dir.isDirectory()) {
          File file = dir.openNextFile();
          bool hasFiles = false;
          
          while (file) {
            if (!file.isDirectory()) {
              hasFiles = true;
              String fileName = file.name();
              unsigned long fileSize = file.size();
              
              html += "<div class='file-item'>";
              html += "<a href='/logs?client=" + clientId + "&file=" + fileName + "'>" + fileName + "</a>";
              html += "<a href='/download?client=" + clientId + "&file=" + fileName + "' style='margin-left:10px;color:#4CAF50;'>下载</a>";
              html += "<span class='file-size'>" + String(fileSize) + " 字节</span>";
              html += "</div>";
            }
            file = dir.openNextFile();
          }
          
          if (!hasFiles) {
            html += "<div class='file-item'>暂无日志文件</div>";
          }
          
          dir.close();
        } else {
          html += "<div class='file-item'>无法打开日志目录</div>";
        }
        
        html += "</div>";
        
        // 显示选中的日志文件内容（带分页）
        if (requestedFile.length() > 0) {
          String logPath = logDir + "/" + requestedFile;
          File file = SD.open(logPath);
          if (file) {
            html += "<h2>日志内容: " + requestedFile + "</h2>";
            
            // 计算总行数
            int totalLines = 0;
            while (file.available()) {
              file.readStringUntil('\n');
              totalLines++;
            }
            file.seek(0);
            
            // 计算总页数
            int totalPages = (totalLines + pageSize - 1) / pageSize;
            if (page > totalPages) page = totalPages;
            
            // 计算起始行
            int startLine = (page - 1) * pageSize;
            int currentLine = 0;
            
            html += "<div class='log'>";
            html += "<strong>文件大小:</strong> " + String(file.size()) + " 字节<br>";
            html += "<strong>总行数:</strong> " + String(totalLines) + " 行<br>";
            html += "<strong>当前页:</strong> " + String(page) + "/" + String(totalPages) + "<br><br>";
            
            // 读取指定页的内容
            while (file.available() && currentLine < startLine + pageSize) {
              String line = file.readStringUntil('\n');
              if (currentLine >= startLine) {
                html += line + "\n";
              }
              currentLine++;
            }
            file.close();
            html += "</div>";
            
            // 添加分页导航
            if (totalPages > 1) {
              html += "<div class='pagination'>";
              if (page > 1) {
                html += "<a href='/logs?client=" + clientId + "&file=" + requestedFile + "&page=" + String(page - 1) + "'>上一页</a>";
              }
              for (int i = 1; i <= totalPages; i++) {
                if (i == page) {
                  html += "<a href='/logs?client=" + clientId + "&file=" + requestedFile + "&page=" + String(i) + "' style='background:#4CAF50;color:white;'>" + String(i) + "</a>";
                } else {
                  html += "<a href='/logs?client=" + clientId + "&file=" + requestedFile + "&page=" + String(i) + "'>" + String(i) + "</a>";
                }
              }
              if (page < totalPages) {
                html += "<a href='/logs?client=" + clientId + "&file=" + requestedFile + "&page=" + String(page + 1) + "'>下一页</a>";
              }
              // 添加跳页功能
              html += "<form action='/logs' method='get' style='display:inline;margin-left:20px;'>";
              html += "<input type='hidden' name='client' value='" + clientId + "'>";
              html += "<input type='hidden' name='file' value='" + requestedFile + "'>";
              html += "跳转到: <input type='number' name='page' min='1' max='" + String(totalPages) + "' value='" + String(page) + "' style='width:60px;'>";
              html += "<input type='submit' value='跳转' style='margin-left:5px;'>";
              html += "</form>";
              html += "</div>";
            }
          } else {
            html += "<div class='log' style='color:red;'>无法打开日志文件: " + requestedFile + "</div>";
          }
        }
      }
    } else {
      // 客户端模式：显示当前客户端的日志
      String logDir = "/client/" + client_id;
      
      // 确保客户端目录存在
      createDirectory("/client");
      createDirectory(logDir);
      
      // 列出所有日志文件
      html += "<h2>日志文件列表</h2>";
      html += "<div class='file-list'>";
      
      File dir = SD.open(logDir);
      if (dir && dir.isDirectory()) {
        File file = dir.openNextFile();
        bool hasFiles = false;
        
        while (file) {
          if (!file.isDirectory()) {
            hasFiles = true;
            String fileName = file.name();
            unsigned long fileSize = file.size();
            
            html += "<div class='file-item'>";
            html += "<a href='/logs?file=" + fileName + "'>" + fileName + "</a>";
            html += "<a href='/download?file=" + fileName + "' style='margin-left:10px;color:#4CAF50;'>下载</a>";
            html += "<span class='file-size'>" + String(fileSize) + " 字节</span>";
            html += "</div>";
          }
          file = dir.openNextFile();
        }
        
        if (!hasFiles) {
          html += "<div class='file-item'>暂无日志文件</div>";
        }
        
        dir.close();
      } else {
        html += "<div class='file-item'>无法打开日志目录</div>";
      }
      
      html += "</div>";
      
      // 显示选中的日志文件内容（带分页）
      if (requestedFile.length() > 0) {
        String logPath = logDir + "/" + requestedFile;
        File file = SD.open(logPath);
        if (file) {
          html += "<h2>日志内容: " + requestedFile + "</h2>";
          
          // 计算总行数
          int totalLines = 0;
          while (file.available()) {
            file.readStringUntil('\n');
            totalLines++;
          }
          file.seek(0);
          
          // 计算总页数
          int totalPages = (totalLines + pageSize - 1) / pageSize;
          if (page > totalPages) page = totalPages;
          
          // 计算起始行
          int startLine = (page - 1) * pageSize;
          int currentLine = 0;
          
          html += "<div class='log'>";
          html += "<strong>文件大小:</strong> " + String(file.size()) + " 字节<br>";
          html += "<strong>总行数:</strong> " + String(totalLines) + " 行<br>";
          html += "<strong>当前页:</strong> " + String(page) + "/" + String(totalPages) + "<br><br>";
          
          // 读取指定页的内容
          while (file.available() && currentLine < startLine + pageSize) {
            String line = file.readStringUntil('\n');
            if (currentLine >= startLine) {
              html += line + "\n";
            }
            currentLine++;
          }
          file.close();
          html += "</div>";
          
          // 添加分页导航
          if (totalPages > 1) {
            html += "<div class='pagination'>";
            if (page > 1) {
              html += "<a href='/logs?file=" + requestedFile + "&page=" + String(page - 1) + "'>上一页</a>";
            }
            for (int i = 1; i <= totalPages; i++) {
              if (i == page) {
                html += "<a href='/logs?file=" + requestedFile + "&page=" + String(i) + "' style='background:#4CAF50;color:white;'>" + String(i) + "</a>";
              } else {
                html += "<a href='/logs?file=" + requestedFile + "&page=" + String(i) + "'>" + String(i) + "</a>";
              }
            }
            if (page < totalPages) {
              html += "<a href='/logs?file=" + requestedFile + "&page=" + String(page + 1) + "'>下一页</a>";
            }
            // 添加跳页功能
            html += "<form action='/logs' method='get' style='display:inline;margin-left:20px;'>";
            html += "<input type='hidden' name='file' value='" + requestedFile + "'>";
            html += "跳转到: <input type='number' name='page' min='1' max='" + String(totalPages) + "' value='" + String(page) + "' style='width:60px;'>";
            html += "<input type='submit' value='跳转' style='margin-left:5px;'>";
            html += "</form>";
            html += "</div>";
          }
        } else {
          html += "<div class='log' style='color:red;'>无法打开日志文件: " + requestedFile + "</div>";
        }
      }
    }
  } else {
    html += "<div class='log' style='color:red;'>SD卡未就绪，无法查看日志</div>";
  }
  
  html += "</div></body></html>";
  client.println(html);
}

void handleStatusPage(WiFiClient client) {
  String html = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\n";
  html += "<!DOCTYPE html><html><head><meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0, user-scalable=yes'>";
  html += "<title>系统状态</title>";
  html += "<style>body{font-family:Arial;margin:10px;background:#f0f0f0;font-size:16px;}";
  html += ".container{max-width:100%;margin:0 auto;background:white;padding:15px;border-radius:10px;box-sizing:border-box;}";
  html += "h1{color:#333;font-size:24px;}";
  html += "h2{font-size:20px;}";
  html += "h3{font-size:18px;}";
  html += ".status{background:#f9f9f9;border-left:4px solid #4CAF50;padding:15px;margin:15px 0;font-size:16px;}";
  html += ".back{display:inline-block;padding:15px 20px;background:#4CAF50;color:white;text-decoration:none;border-radius:5px;margin:10px 0;font-size:16px;}";
  html += "@media screen and (min-width: 600px) {"; 
  html += ".container{max-width:800px;padding:20px;}";
  html += "}";
  html += "</style></head><body>";
  html += "<div class='container'>";
  html += "<h1>📊 系统状态</h1>";
  html += "<a href='/' class='back'>← 返回首页</a>";
  
  html += "<div class='status'>";
  html += "<h3>系统信息</h3>";
  html += "固件版本: " + String(FIRMWARE_VERSION) + "<br>";
  html += "运行模式: " + String(currentMode == MODE_CLIENT ? "客户端" : "服务器") + "<br>";
  html += "运行时间: " + String(millis() / 1000) + " 秒<br>";
  html += "</div>";
  
  html += "<div class='status'>";
  html += "<h3>网络状态</h3>";
  html += "WiFi状态: " + String(wifiConnected ? "✅ 已连接" : "❌ 未连接") + "<br>";
  if (wifiConnected) {
    html += "IP地址: " + WiFi.localIP().toString() + "<br>";
    if (currentMode == MODE_SERVER) {
      html += "信号强度: " + String(WiFi.RSSI()) + " dBm<br>";
    }
  }
  html += "TCP状态: " + String(tcpConnected ? "✅ 已连接" : "❌ 未连接") + "<br>";
  html += "</div>";
  
  // 服务器模式下显示客户端信息
  if (currentMode == MODE_SERVER) {
    html += "<div class='status'>";
    html += "<h3>客户端信息</h3>";
    int clientCount = getConnectedClientCount();
    html += "已连接客户端数: " + String(clientCount) + "<br>";
    
    if (clientCount > 0) {
      html += "<br><strong>客户端列表:</strong><br>";
      html += "<div style='margin-top:10px;'>";
      for (int i = 0; i < MAX_CLIENTS; i++) {
        if (serverClients[i] && serverClients[i].connected()) {
          html += "<div style='background:#f0f0f0;padding:10px;margin:5px 0;border-radius:5px;'>";
          html += "<strong>客户端 " + String(i) + "</strong><br>";
          html += "IP地址: " + serverClients[i].remoteIP().toString() + "<br>";
          html += "<a href='/client?index=" + String(i) + "' style='display:inline-block;margin-top:5px;padding:5px 10px;background:#4CAF50;color:white;text-decoration:none;border-radius:3px;'>查看实时串口信息</a>";
          html += "</div>";
        }
      }
      html += "</div>";
    }
    html += "</div>";
  }
  
  html += "<div class='status'>";
  html += "<h3>存储状态</h3>";
  html += "SD卡状态: " + String(sdCardReady ? "✅ 正常" : "❌ 异常") + "<br>";
  if (sdCardReady) {
    html += "SD卡容量: " + String(SD.cardSize() / (1024 * 1024)) + " MB<br>";
    html += "日志文件: " + logFileName + "<br>";
    html += "日志大小: " + String(logFileSize) + " 字节<br>";
    html += "日志条数: " + String(logCount) + "<br>";
  }
  html += "</div>";
  
  html += "<div class='status'>";
  html += "<h3>电源状态</h3>";
  html += "电池电压: " + String(batteryVoltage) + "V<br>";
  html += "低电量: " + String(lowBattery ? "⚠️ 是" : "✅ 否") + "<br>";
  // html += "低功耗模式: " + String(lowPowerMode ? "✅ 已启用" : "❌ 未启用") + "<br>";  // 低功耗功能已禁用
  html += "</div>";
  
  html += "</div></body></html>";
  client.println(html);
}

void handleConfigPage(WiFiClient client) {
  String html = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\n";
  html += "<!DOCTYPE html><html><head><meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0, user-scalable=yes'>";
  html += "<title>系统配置</title>";
  html += "<style>body{font-family:Arial;margin:10px;background:#f0f0f0;font-size:16px;}";
  html += ".container{max-width:100%;margin:0 auto;background:white;padding:15px;border-radius:10px;box-sizing:border-box;}";
  html += "h1{color:#333;font-size:24px;}";
  html += "h2{font-size:20px;}";
  html += "h3{font-size:18px;}";
  html += ".config{background:#f9f9f9;padding:15px;margin:15px 0;border-radius:5px;font-size:16px;}";
  html += "input[type='text'],input[type='number']{width:100%;padding:12px;margin:10px 0;border:1px solid #ddd;border-radius:4px;font-size:16px;box-sizing:border-box;}";
  html += "input[type='submit']{background:#4CAF50;color:white;padding:15px 20px;border:none;border-radius:4px;cursor:pointer;font-size:16px;width:100%;margin-top:10px;}";
  html += "input[type='checkbox']{transform:scale(1.5);margin-right:10px;}";
  html += "label{font-size:16px;}";
  html += ".back{display:inline-block;padding:15px 20px;background:#4CAF50;color:white;text-decoration:none;border-radius:5px;margin:10px 0;font-size:16px;}";
  html += "@media screen and (min-width: 600px) {"; 
  html += ".container{max-width:800px;padding:20px;}";
  html += "input[type='submit']{width:auto;}";
  html += "}";
  html += "</style></head><body>";
  html += "<div class='container'>";
  html += "<h1>⚙️ 系统配置</h1>";
  html += "<a href='/' class='back'>← 返回首页</a>";
  
  html += "<form action='/saveconfig' method='post'>";
  html += "<div class='config'>";
  html += "<h3>日志配置</h3>";
  html += "日志文件名:<br>";
  html += "<input type='text' name='logname' value='" + logFileName + "'><br>";
  html += "</div>";
  
  html += "<div class='config'>";
  html += "<h3>UART2配置</h3>";
  html += "波特率:<br>";
  html += "<input type='number' name='baud2' value='" + String(uart2BaudRate) + "'><br>";
  html += "</div>";
  
  html += "<div class='config'>";
  html += "<h3>Debug模式</h3>";
  html += "<input type='checkbox' name='debug' value='1'>";
  if (debugMode) {
    html += " checked";
  }
  html += "<label>启用Debug模式</label><br>";
  html += "<small>关闭Debug模式后，串口输入输出仍正常工作，但配置信息等调试信息将被关闭</small><br>";
  html += "</div>";
  
  // 低功耗配置已禁用
  // html += "<div class='config'>";
  // html += "<h3>低功耗配置</h3>";
  // html += "待机超时(秒):<br>";
  // html += "<input type='number' name='timeout' value='" + String(lowPowerTimeout / 1000) + "'><br>";
  // html += "</div>";
  
  html += "<input type='submit' value='保存配置'>";
  html += "</form>";
  
  html += "</div></body></html>";
  client.println(html);
}

void handleDownloadLog(WiFiClient client, String request) {
  if (!sdCardReady) {
    client.println("HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\n\r\nSD卡未就绪");
    return;
  }
  
  // 解析请求参数
  String requestedFile = "";
  String clientId = "";
  
  int fileParamIndex = request.indexOf("file=");
  if (fileParamIndex >= 0) {
    int endIndex = request.indexOf(" ", fileParamIndex);
    if (endIndex < 0) endIndex = request.length();
    int ampIndex = request.indexOf("&", fileParamIndex);
    if (ampIndex >= 0 && ampIndex < endIndex) endIndex = ampIndex;
    requestedFile = request.substring(fileParamIndex + 5, endIndex);
  }
  
  int clientParamIndex = request.indexOf("client=");
  if (clientParamIndex >= 0) {
    int endIndex = request.indexOf(" ", clientParamIndex);
    if (endIndex < 0) endIndex = request.length();
    int ampIndex = request.indexOf("&", clientParamIndex);
    if (ampIndex >= 0 && ampIndex < endIndex) endIndex = ampIndex;
    clientId = request.substring(clientParamIndex + 7, endIndex);
  }
  
  String logDir;
  if (currentMode == MODE_CLIENT) {
    logDir = "/client/" + client_id;
  } else {
    // 服务器模式下，使用URL参数中的clientId
    if (clientId.length() > 0) {
      logDir = "/server/" + clientId;
    } else {
      logDir = "/server/" + client_id;
    }
  }
  
  String logPath;
  if (requestedFile.length() > 0) {
    // 下载指定文件
    logPath = logDir + "/" + requestedFile;
  } else {
    // 下载当前日志文件
    logPath = logDir + "/" + logFileName + "_" + getDateString() + ".txt";
  }
  
  // 确保目录存在
  if (currentMode == MODE_CLIENT) {
    createDirectory("/client");
  } else {
    createDirectory("/server");
  }
  createDirectory(logDir);
  
  File file = SD.open(logPath);
  if (!file) {
    client.println("HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\n\r\n日志文件不存在");
    return;
  }
  
  // 获取文件名用于下载
  String fileName = requestedFile.length() > 0 ? requestedFile : (logFileName + "_" + getDateString() + ".txt");
  
  client.println("HTTP/1.1 200 OK");
  client.println("Content-Type: text/plain");
  client.println("Content-Disposition: attachment; filename=\"" + fileName + "\"");
  client.println("Connection: close");
  client.println();
  
  while (file.available()) {
    client.write(file.read());
  }
  file.close();
}

void handleClearLog(WiFiClient client) {
  String html = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\n";
  html += "<!DOCTYPE html><html><head><meta charset='UTF-8'>";
  html += "<title>清空日志</title></head><body>";
  
  if (sdCardReady) {
    String logPath = (currentMode == MODE_CLIENT) ? 
      "/client/" + client_id + "/" + logFileName + "_" + getDateString() + ".txt" :
      "/server/" + client_id + "/" + logFileName + "_" + getDateString() + ".txt";
    
    if (SD.remove(logPath)) {
      logCount = 0;
      logFileSize = 0;
      html += "<h2>✅ 日志已清空</h2>";
    } else {
      html += "<h2>❌ 清空失败</h2>";
    }
  } else {
    html += "<h2>❌ SD卡未就绪</h2>";
  }
  
  html += "<a href='/logs'>返回日志页面</a>";
  html += "</body></html>";
  client.println(html);
}

void handleSaveConfig(WiFiClient client) {
  // 读取POST数据
  String postData = client.readStringUntil('\r');
  client.flush();
  
  // 解析POST数据
  if (postData.indexOf("logname=") >= 0) {
    int start = postData.indexOf("logname=") + 8;
    int end = postData.indexOf("&", start);
    if (end < 0) end = postData.length();
    String newLogName = postData.substring(start, end);
    newLogName.replace("+", " ");
    logFileName = newLogName;
  }
  
  if (postData.indexOf("baud2=") >= 0) {
    int start = postData.indexOf("baud2=") + 6;
    int end = postData.indexOf("&", start);
    if (end < 0) end = postData.length();
    unsigned long newBaud = postData.substring(start, end).toInt();
    if (newBaud >= 9600 && newBaud <= 921600) {
      uart2BaudRate = newBaud;
      Serial2.begin(uart2BaudRate, SERIAL_8N1, UART2_RX_PIN, UART2_TX_PIN);
    }
  }
  
  // 处理debug模式
  if (postData.indexOf("debug=1") >= 0) {
    debugMode = true;
  } else {
    debugMode = false;
  }
  
  // 保存配置到EEPROM
  saveConfigToEEPROM();
  
  // 构建响应
  String html = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\n";
  html += "<!DOCTYPE html><html><head><meta charset='UTF-8'>";
  html += "<title>保存配置</title></head><body>";
  html += "<h2>✅ 配置已保存</h2>";
  html += "<a href='/config'>返回配置页面</a>";
  html += "<br><a href='/'>返回首页</a>";
  html += "</body></html>";
  client.println(html);
  
  if (debugMode) {
    Serial.println("✅ 配置已保存");
    Serial.println("  日志文件名: " + logFileName);
    Serial.println("  UART2波特率: " + String(uart2BaudRate));
    Serial.println("  Debug模式: " + String(debugMode ? "开启" : "关闭"));
  }
}

void handleClientPage(WiFiClient client, String request) {
  // 解析客户端索引
  String clientIndexStr = "";
  int indexParamIndex = request.indexOf("index=");
  if (indexParamIndex >= 0) {
    int endIndex = request.indexOf(" ", indexParamIndex);
    if (endIndex < 0) endIndex = request.length();
    int ampIndex = request.indexOf("&", indexParamIndex);
    if (ampIndex >= 0 && ampIndex < endIndex) endIndex = ampIndex;
    clientIndexStr = request.substring(indexParamIndex + 6, endIndex);
  }
  
  int clientIndex = clientIndexStr.toInt();
  
  // 检查是否是刷新请求
  bool isRefresh = request.indexOf("refresh=true") >= 0;
  
  // 如果是刷新请求，只返回串口数据部分
  if (isRefresh && clientIndex >= 0 && clientIndex < MAX_CLIENTS && serverClients[clientIndex] && serverClients[clientIndex].connected()) {
    String response = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\n";
    response += "<div class='serial-data'>";
    if (clientSerialData[clientIndex].length() > 0) {
      response += clientSerialData[clientIndex];
    } else {
      response += "// 等待串口数据...<br>";
    }
    response += "</div>";
    client.println(response);
    return;
  }
  
  // 构建完整响应
  String html = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\n";
  html += "<!DOCTYPE html><html><head><meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0, user-scalable=yes'>";
  html += "<title>客户端串口信息</title>";
  html += "<style>body{font-family:Arial;margin:10px;background:#f0f0f0;font-size:16px;}";
  html += ".container{max-width:100%;margin:0 auto;background:white;padding:15px;border-radius:10px;box-sizing:border-box;}";
  html += "h1{color:#333;font-size:24px;}";
  html += "h2{color:#666;font-size:20px;}";
  html += ".status{background:#f9f9f9;border-left:4px solid #4CAF50;padding:15px;margin:15px 0;font-size:16px;}";
  html += ".back{display:inline-block;padding:15px 20px;background:#4CAF50;color:white;text-decoration:none;border-radius:5px;margin:10px 0;font-size:16px;}";
  html += ".serial-data{background:#f0f0f0;border:1px solid #ddd;padding:15px;margin:15px 0;font-family:monospace;white-space:pre-wrap;height:300px;overflow:auto;font-size:14px;}";
  html += "input[type='text']{width:100%;padding:12px;margin:10px 0;border:1px solid #ddd;border-radius:4px;font-size:16px;box-sizing:border-box;}";
  html += "input[type='submit']{background:#4CAF50;color:white;padding:12px 20px;border:none;border-radius:4px;cursor:pointer;font-size:16px;width:100%;margin-top:10px;}";
  html += "small{font-size:14px;}";
  html += "@media screen and (min-width: 600px) {"; 
  html += ".container{max-width:1000px;padding:20px;}";
  html += ".serial-data{height:400px;}";
  html += "input[type='submit']{width:auto;}";
  html += "}";
  html += "</style></head><body>";
  html += "<div class='container'>";
  html += "<h1>📱 客户端串口信息</h1>";
  html += "<a href='/' class='back'>← 返回主页</a>";
  
  if (clientIndex >= 0 && clientIndex < MAX_CLIENTS && serverClients[clientIndex] && serverClients[clientIndex].connected()) {
    html += "<div class='status'>";
    html += "<h2>客户端 " + String(clientIndex) + "</h2>";
    html += "IP地址: " + serverClients[clientIndex].remoteIP().toString() + "<br>";
    html += "状态: 已连接<br>";
    html += "</div>";
    
    html += "<div class='status'>";
    html += "<h2>实时串口信息</h2>";
    html += "<div class='serial-data'>";
    if (clientSerialData[clientIndex].length() > 0) {
      html += clientSerialData[clientIndex];
    } else {
      html += "// 等待串口数据...<br>";
    }
    html += "</div>";
    html += "</div>";
    
    // 添加命令输入表单
    html += "<div class='status'>";
    html += "<h2>发送命令</h2>";
    html += "<form action='/client' method='get'>";
    html += "<input type='hidden' name='index' value='" + String(clientIndex) + "'>";
    html += "<input type='text' name='cmd' placeholder='输入命令...'>";
    html += "<input type='submit' value='发送'>";
    html += "</form>";
    html += "<small>输入命令后点击发送，将向客户端发送数据</small><br>";
    html += "</div>";
    
    // 处理命令发送
    int cmdParamIndex = request.indexOf("cmd=");
    if (cmdParamIndex >= 0) {
      int endIndex = request.indexOf(" ", cmdParamIndex);
      if (endIndex < 0) endIndex = request.length();
      String cmd = request.substring(cmdParamIndex + 4, endIndex);
      if (cmd.length() > 0) {
        serverClients[clientIndex].println(cmd);
        // 保存到客户端串口数据
        clientSerialData[clientIndex] += "[发送] " + cmd + "\n";
        if (clientSerialData[clientIndex].length() > 2000) {
          int lines = 0;
          int pos = 0;
          while (lines < 50 && (pos = clientSerialData[clientIndex].indexOf('\n', pos)) != -1) {
            lines++;
            pos++;
          }
          if (pos != -1) {
            clientSerialData[clientIndex] = clientSerialData[clientIndex].substring(pos);
          }
        }
      }
    }
    
    // 添加JavaScript实现串口数据实时刷新，不影响命令输入
    html += "<script>";
    html += "function refreshSerialData() {";
    html += "  var xhr = new XMLHttpRequest();";
    html += "  xhr.open('GET', '/client?index=" + String(clientIndex) + "&refresh=true', true);";
    html += "  xhr.onreadystatechange = function() {";
    html += "    if (xhr.readyState == 4 && xhr.status == 200) {";
    html += "      var response = xhr.responseText;";
    html += "      var serialDataDiv = document.querySelector('.serial-data');";
    html += "      if (serialDataDiv) {";
    html += "        var start = response.indexOf('<div class=\"serial-data\">');";
    html += "        var end = response.indexOf('</div>', start);";
    html += "        if (start != -1 && end != -1) {";
    html += "          var newContent = response.substring(start + 22, end);";
    html += "          serialDataDiv.innerHTML = newContent;";
    html += "        }";
    html += "      }";
    html += "    }";
    html += "  }";
    html += "  xhr.send();";
    html += "}";
    html += "// 每1秒刷新一次串口数据";
    html += "setInterval(refreshSerialData, 1000);";
    html += "</script>";
  } else {
    html += "<div class='status' style='border-left-color: #f44336;'>";
    html += "<h2>错误</h2>";
    html += "客户端不存在或未连接<br>";
    html += "</div>";
  }
  
  html += "</div></body></html>";
  client.println(html);
}

void handleNotFound(WiFiClient client) {
  String html = "HTTP/1.1 404 Not Found\r\nContent-Type: text/html\r\n\r\n";
  html += "<!DOCTYPE html><html><head><meta charset='UTF-8'>";
  html += "<title>404 - 页面未找到</title></head><body>";
  html += "<h1>404 - 页面未找到</h1>";
  html += "<a href='/'>返回首页</a>";
  html += "</body></html>";
  client.println(html);
}

String getDateString() {
  if (systemStartTime == 0) {
    systemStartTime = millis();
  }
  return String(systemStartTime / 1000);
}

// ==================== 智能配网 ====================
void startConfigMode() {
  Serial.println("\n→ 进入智能配网模式...");
  configMode = true;
  
  wm.setConfigPortalTimeout(300);  // 5分钟超时
  wm.setAPCallback(configModeCallback);
  
  if (!wm.startConfigPortal(wifimanager_ssid, wifimanager_password)) {
    Serial.println("✗ 配网失败或超时");
    configMode = false;
    ESP.restart();
  } else {
    Serial.println("✓ 配网成功！");
    configMode = false;
  }
}

void configModeCallback(WiFiManager *myWiFiManager) {
  Serial.println("→ 配网模式已启动");
  Serial.println("  连接热点: " + String(wifimanager_ssid));
  Serial.println("  密码: " + String(wifimanager_password));
  Serial.println("  配网地址: 192.168.4.1");
}

// ==================== 客户端模式 ====================
void initClientMode() {
  if (debugMode) Serial.println("\n→ 初始化客户端模式...");
  
  // 初始化配网模式触发引脚
  pinMode(CONFIG_MODE_PIN, INPUT_PULLDOWN);
  
  // 检查是否需要进入配网模式
  bool needConfigMode = false;
  
  // 检查GPIO状态：如果引脚被拉高，进入配网模式
  if (digitalRead(CONFIG_MODE_PIN) == HIGH) {
    if (debugMode) Serial.println("检测到配网模式触发信号，启动智能配网...");
    needConfigMode = true;
  } else if (WiFi.SSID() == "") {
    // 如果没有保存的WiFi配置，使用默认WiFi
    if (debugMode) Serial.println("未检测到WiFi配置，使用默认WiFi连接...");
    needConfigMode = false;
  }
  
  // 如果需要进入配网模式
  if (needConfigMode) {
    startConfigMode();
  }
  
  // 连接WiFi
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  
  // 如果没有保存的WiFi配置，使用默认WiFi
  if (WiFi.SSID() == "") {
    if (debugMode) Serial.println("  连接默认WiFi: " + String(client_wifi_ssid));
    WiFi.begin(client_wifi_ssid, client_wifi_password);
  } else {
    if (debugMode) Serial.println("  连接WiFi: " + WiFi.SSID());
  }
  
  if (debugMode) Serial.print("  等待连接");
  
  int retry = 0;
  while (WiFi.status() != WL_CONNECTED && retry < 20) {
    delay(500);
    if (debugMode) Serial.print(".");
    retry++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    wifiConnected = true;
    if (debugMode) {
      Serial.println("\n✓ WiFi连接成功");
      Serial.println("  IP地址: " + WiFi.localIP().toString());
    }
    
    // 连接TCP服务器
    connectToServer();
  } else {
    if (debugMode) Serial.println("\n✗ WiFi连接失败");
  }
}

void connectToServer() {
  if (debugMode) Serial.println("  连接TCP服务器: " + String(server_ip) + ":" + String(server_port));
  
  if (tcpClient.connect(server_ip, server_port)) {
    tcpConnected = true;
    if (debugMode) Serial.println("✓ TCP连接成功");
    lastActivityTime = millis();
  } else {
    if (debugMode) Serial.println("✗ TCP连接失败");
  }
}

void runClientMode() {
  // 检查WiFi连接
  if (WiFi.status() != WL_CONNECTED) {
    wifiConnected = false;
    tcpConnected = false;
    
    if (millis() - lastActivityTime > 5000) {
      if (debugMode) Serial.println("⚠ WiFi断开，尝试重连...");
      WiFi.reconnect();
      lastActivityTime = millis();
    }
    return;
  }
  
  // 检查TCP连接
  if (!tcpClient.connected()) {
    tcpConnected = false;
    if (millis() - lastActivityTime > 10000) {
      connectToServer();
    }
  }
  
  // 接收TCP数据
  if (tcpClient.available() > 0) {
    String response = tcpClient.readStringUntil('\n');
    response.trim();
    
    if (response.length() > 0) {
      if (debugMode) Serial.println("[TCP RX] " + response);
      Serial2.println(response);  // 转发到UART2
      lastActivityTime = millis();
    }
  }
}

// ==================== 服务器模式 ====================
void initServerMode() {
  if (debugMode) Serial.println("\n→ 初始化服务器模式...");
  
  // 创建WiFi热点
  WiFi.mode(WIFI_AP);
  
  // 设置自定义IP地址为192.168.1.1
  IPAddress localIP(192, 168, 1, 1);
  IPAddress gateway(192, 168, 1, 1);
  IPAddress subnet(255, 255, 255, 0);
  WiFi.softAPConfig(localIP, gateway, subnet);
  
  WiFi.softAP(ap_ssid, ap_password);
  
  if (debugMode) {
    Serial.println("✓ WiFi热点已创建");
    Serial.println("  SSID: " + String(ap_ssid));
    Serial.println("  密码: " + String(ap_password));
    Serial.println("  IP地址: " + WiFi.softAPIP().toString());
  }
  
  // 启动TCP服务器
  tcpServer.begin();
  if (debugMode) {
    Serial.println("✓ TCP服务器已启动");
    Serial.println("  监听端口: " + String(server_listen_port));
  }
  
  wifiConnected = true;
}

void runServerMode() {
  // 接受新客户端
  if (tcpServer.hasClient()) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
      if (!serverClients[i] || !serverClients[i].connected()) {
        if (serverClients[i]) serverClients[i].stop();
        serverClients[i] = tcpServer.available();
        
        if (debugMode) {
          Serial.println("✓ 新客户端连接 [" + String(i) + "]");
          Serial.println("  IP: " + serverClients[i].remoteIP().toString());
        }
        lastActivityTime = millis();
        break;
      }
    }
  }
  
  // 处理客户端数据
  for (int i = 0; i < MAX_CLIENTS; i++) {
    if (serverClients[i] && serverClients[i].connected()) {
      if (serverClients[i].available() > 0) {
        String data = serverClients[i].readStringUntil('\n');
        data.trim();
        
        if (data.length() > 0) {
          String clientId = parseClientId(data);
          saveDataToSD(data, clientId, true);
          // 无论debugMode是否开启，服务端接收到的串口数据都要打印出来
          Serial.println("[CLIENT " + String(i) + "] " + data);
          
          // 存储实时串口数据（最多保存50行）
          clientSerialData[i] += "[" + String(millis() / 1000) + "] " + data + "\n";
          if (clientSerialData[i].length() > 2000) {  // 限制数据大小
            int lines = 0;
            int pos = 0;
            while (lines < 50 && (pos = clientSerialData[i].indexOf('\n', pos)) != -1) {
              lines++;
              pos++;
            }
            if (pos != -1) {
              clientSerialData[i] = clientSerialData[i].substring(pos);
            }
          }
          
          // 转发到UART2
          Serial2.println(data);
          
          // 发送确认
          serverClients[i].println("ACK:" + data);
          lastActivityTime = millis();
        }
      }
    }
  }
}

String parseClientId(String data) {
  int start = data.indexOf("CLIENT_ID:");
  if (start >= 0) {
    int end = data.indexOf("|", start);
    if (end > start) {
      return data.substring(start + 10, end);
    }
  }
  return "UNKNOWN";
}

int getConnectedClientCount() {
  int count = 0;
  for (int i = 0; i < MAX_CLIENTS; i++) {
    if (serverClients[i] && serverClients[i].connected()) {
      count++;
    }
  }
  return count;
}

// ==================== 核心功能：UART2透传 ====================
/**
 * UART2 RX → 调试串口显示
 * 接收UART2数据并在调试串口显示
 */
void handleUART2ToDebug() {
  static unsigned long lastReceiveTime = 0;
  static String receiveBuffer = "";  // 独立缓冲区
  
  while (Serial2.available() > 0) {
    char c = Serial2.read();
    lastActivityTime = millis();
    lastReceiveTime = millis();
    
    // 检测换行符（数据包结束）
    if (c == '\n' || c == '\r') {
      // 处理完整的数据包
      if (receiveBuffer.length() > 0) {
        String data = receiveBuffer;
        receiveBuffer = "";  // 清空缓冲区
        
        data.trim();
        
        if (data.length() > 0) {
          // 正常数据，显示
          if (debugMode) {
            Serial.println("[UART2 RX] " + data);
          }
          // 在服务器模式下，UART2数据属于服务器本身，使用服务器的ID
          if (currentMode == MODE_SERVER) {
            saveDataToSD("[UART2 RX] " + data, "SERVER", true);
          } else {
            saveDataToSD("[UART2 RX] " + data, client_id, false);
          }
          flashLED();
        }
      }
    } else {
      // 普通字符，添加到缓冲区
      receiveBuffer += c;
    }
  }
  
  // 超时处理：500ms没有新数据就处理缓冲区
  if (receiveBuffer.length() > 0 && (millis() - lastReceiveTime > 500)) {
    String data = receiveBuffer;
    receiveBuffer = "";
    
    data.trim();
    
    if (data.length() > 0) {
        // 正常数据，显示
        if (debugMode) {
          Serial.println("[UART2 RX] " + data);
        }
        // 在服务器模式下，UART2数据属于服务器本身，使用服务器的ID
        if (currentMode == MODE_SERVER) {
          saveDataToSD("[UART2 RX] " + data, "SERVER", true);
        } else {
          saveDataToSD("[UART2 RX] " + data, client_id, false);
        }
        flashLED();
      }
  }
}

// ==================== 串口双向通信 ====================
void handleUSBSerial() {
  // 逐字符读取USB数据，避免丢失
  while (Serial.available() > 0) {
    char c = Serial.read();
    
    usbRxBuffer += c;
    lastActivityTime = millis();
    
    // 检测换行符（指令结束）
    if (c == '\n' || usbRxBuffer.length() >= UART_BUFFER_SIZE) {
      String command = usbRxBuffer;
      command.trim();
      usbRxBuffer = "";  // 清空缓冲区
      
      if (command.length() > 0) {
        // 回显完整命令，在新的一行显示（无论debug模式是否开启）
        Serial.println(command);
        // 调试串口显示接收的USB数据，在新的一行显示
        if (debugMode) {
          Serial.println("[USB RX] " + command);
        }
        
        // 指令闪烁提示
        flashLED();
        
        // 处理格式化指令（CMD:开头）
        if (command.startsWith("CMD:")) {
          handleCommand(command);
        } 
        // 处理快捷指令
        else if (command == "TEST") {
          Serial2.println("TEST MESSAGE FROM ESP32");
          if (debugMode) {
            Serial.println("✓ 测试消息已发送到UART2");
          }
        } else if (command == "STATUS") {
          handleCommand("CMD:QUERY|TYPE:STATUS");
        } else if (command == "MODE") {
          if (debugMode) {
            Serial.println("当前模式: " + String(currentMode == MODE_CLIENT ? "客户端" : "服务器"));
          }
        } else if (command == "SWITCH") {
          switchMode();
        } else if (command == "RESET") {
          resetToDefault();
        } else if (command == "CONFIG") {
          startConfigMode();
        } else if (command == "CLIENTS" && currentMode == MODE_SERVER) {
          if (debugMode) {
            Serial.println("已连接客户端数: " + String(getConnectedClientCount()));
          }
        } else if (command == "LOG") {
          handleCommand("CMD:QUERY|TYPE:LOG");
        } else if (command == "HELP") {
          if (debugMode) {
            printHelp();
          }
        } 
        // 普通数据：转发到UART2
        else {
          // 检查是否以RAW:开头，如果是则发送原始数据（不添加换行符）
          if (command.startsWith("RAW:")) {
            String rawData = command.substring(4);
            Serial2.print(rawData);  // 使用print发送（不添加换行符）
            if (debugMode) {
              Serial.println("[USB → UART2 RAW] " + rawData);
            }
          } else {
            Serial2.println(command);  // 使用println发送（自动添加换行符）
            if (debugMode) {
              Serial.println("[USB → UART2] " + command);
            }
          }
          
          // 如果是客户端模式且TCP已连接，同时转发到TCP服务器
          if (currentMode == MODE_CLIENT && tcpConnected) {
            String formattedData = formatClientData(command);
            tcpClient.println(formattedData);
            saveDataToSD(formattedData, client_id, false);
          }
        }
      }
    }
  }
}

String formatClientData(String data) {
  String timestamp = String(millis());
  return "CLIENT_ID:" + client_id + "|TIMESTAMP:" + timestamp + "|DATA:" + data;
}

// ==================== 指令解析与响应 ====================
void handleCommand(String command) {
  if (debugMode) {
    Serial.println("[CMD] " + command);
  }
  
  // 查询状态指令
  if (command.startsWith("CMD:QUERY|TYPE:STATUS")) {
    String response = "RESP:STATUS|";
    response += "MODE:" + String(currentMode == MODE_CLIENT ? "客户端" : "服务器") + "|";
    response += "SD:" + String(sdCardReady ? "正常" : (sdCardError ? "异常" : "无卡")) + "|";
    response += "WIFI:" + String(wifiConnected ? "已连接" : "未连接") + "|";
    response += "POWER:" + String(lowBattery ? "低电量" : "正常") + "|";
    response += "BATTERY:" + String(batteryVoltage) + "V|";
    response += "UART2_BAUD:" + String(uart2BaudRate);
    if (debugMode) {
      Serial.println(response);
    }
    return;
  }
  
  // 切换模式指令
  if (command.startsWith("CMD:SWITCH|MODE:")) {
    String targetMode = command.substring(16);
    int newMode = (targetMode == "服务器") ? MODE_SERVER : MODE_CLIENT;
    
    if (newMode != currentMode) {
      currentMode = newMode;
      saveModeToEEPROM();
      if (debugMode) {
        Serial.println("RESP:SWITCH|RESULT:成功|REBOOT:YES");
      }
      delay(100);
      ESP.restart();
    } else {
      if (debugMode) {
        Serial.println("RESP:SWITCH|RESULT:已是当前模式|REBOOT:NO");
      }
    }
    return;
  }
  
  // 清空SD数据指令
  if (command.startsWith("CMD:CLEAR|PATH:")) {
    String path = command.substring(15);
    
    if (sdCardReady) {
      if (deleteDirectory(path)) {
        if (debugMode) {
          Serial.println("RESP:CLEAR|RESULT:成功");
        }
      } else {
        if (debugMode) {
          Serial.println("RESP:CLEAR|RESULT:失败|REASON:删除失败");
        }
      }
    } else {
      if (debugMode) {
        Serial.println("RESP:CLEAR|RESULT:失败|REASON:SD卡未就绪");
      }
    }
    return;
  }
  
  // 配置UART2波特率
  if (command.startsWith("CMD:CONFIG|BAUD2:")) {
    String baudStr = command.substring(17);
    unsigned long newBaud = baudStr.toInt();
    
    if (newBaud >= 9600 && newBaud <= 921600) {
      uart2BaudRate = newBaud;
      Serial2.updateBaudRate(uart2BaudRate);
      saveConfigToEEPROM();
      if (debugMode) {
        Serial.println("RESP:CONFIG|RESULT:成功|BAUD2:" + String(uart2BaudRate));
      }
    } else {
      if (debugMode) {
        Serial.println("RESP:CONFIG|RESULT:失败|REASON:波特率无效");
      }
    }
    return;
  }
  
  // 配置低功耗超时（已禁用）
  // if (command.startsWith("CMD:CONFIG|TIMEOUT:")) {
  //   String timeoutStr = command.substring(19);
  //   unsigned long newTimeout = timeoutStr.toInt() * 1000;  // 秒转毫秒
  //   
  //   if (newTimeout >= 10000 && newTimeout <= 300000) {
  //     lowPowerTimeout = newTimeout;
  //     saveConfigToEEPROM();
  //     Serial.println("RESP:CONFIG|RESULT:成功|TIMEOUT:" + String(lowPowerTimeout / 1000) + "秒");
  //   } else {
  //     Serial.println("RESP:CONFIG|RESULT:失败|REASON:超时值无效");
  //   }
  //   return;
  // }
  
  // 配置日志文件名
  if (command.startsWith("CMD:CONFIG|LOGNAME:")) {
    String newLogName = command.substring(19);
    newLogName.trim();
    
    if (newLogName.length() > 0 && newLogName.length() < 50) {
      logFileName = newLogName;
      saveConfigToEEPROM();
      if (debugMode) {
        Serial.println("RESP:CONFIG|RESULT:成功|LOGNAME:" + logFileName);
      }
    } else {
      if (debugMode) {
        Serial.println("RESP:CONFIG|RESULT:失败|REASON:日志名称无效");
      }
    }
    return;
  }
  
  // 查询日志信息
  if (command.startsWith("CMD:QUERY|TYPE:LOG")) {
    if (debugMode) {
      Serial.println("RESP:LOG|FILENAME:" + logFileName + "|SIZE:" + String(logFileSize) + "|COUNT:" + String(logCount));
    }
    return;
  }
  
  // 未知指令
  if (debugMode) {
    Serial.println("RESP:ERROR|REASON:指令格式错误");
  }
}

bool deleteDirectory(String path) {
  if (!sdCardReady) return false;
  
  File dir = SD.open(path);
  if (!dir || !dir.isDirectory()) {
    return false;
  }
  
  File file = dir.openNextFile();
  while (file) {
    if (file.isDirectory()) {
      deleteDirectory(file.path());
    } else {
      SD.remove(file.path());
    }
    file = dir.openNextFile();
  }
  
  return SD.rmdir(path);
}

// ==================== 低功耗管理（已禁用） ====================
/*
void checkLowPowerCondition() {
  if (lowPowerMode) return;
  
  unsigned long inactiveTime = millis() - lastActivityTime;
  
  // 检查是否满足低功耗条件
  if (inactiveTime > lowPowerTimeout) {
    bool canEnterLowPower = true;
    
    // 客户端模式：无串口数据、无网络数据、TCP断开
    if (currentMode == MODE_CLIENT) {
      if (tcpConnected || Serial1.available() || Serial2.available() || Serial.available()) {
        canEnterLowPower = false;
      }
    }
    
    // 服务器模式：无客户端、无数据
    if (currentMode == MODE_SERVER) {
      if (getConnectedClientCount() > 0 || Serial1.available() || Serial2.available() || Serial.available()) {
        canEnterLowPower = false;
      }
    }
    
    if (canEnterLowPower) {
      enterLowPowerMode();
    }
  }
}

void enterLowPowerMode() {
  Serial.println("\n→ 进入低功耗模式...");
  lowPowerMode = true;
  
  // 关闭SD卡电源
  powerOffSDCard();
  
  // 降低WiFi功耗
  if (currentMode == MODE_CLIENT) {
    // 客户端模式：断开WiFi
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    wifiConnected = false;
    tcpConnected = false;
  } else {
    // 服务器模式：WiFi省电模式
    WiFi.setSleep(true);
  }
  
  // 降低CPU频率
  setCpuFrequencyMhz(80);
  
  // 设置唤醒源
  // 1. 串口唤醒（UART1和UART2）
  uart_enable_pattern_det_baud_intr(UART_NUM_1, '+', 1, 9, 0, 0);
  uart_enable_pattern_det_baud_intr(UART_NUM_2, '+', 1, 9, 0, 0);
  
  // 2. GPIO唤醒（按键）
  esp_sleep_enable_ext0_wakeup(GPIO_NUM_0, LOW);
  
  Serial.println("✓ 低功耗模式已启用");
  Serial.println("  唤醒方式: UART1/UART2数据 / 按键");
  currentLEDState = LED_BREATHE;
}

void exitLowPowerMode() {
  Serial.println("\n← 退出低功耗模式...");
  lowPowerMode = false;
  
  // 恢复CPU频率
  setCpuFrequencyMhz(240);
  
  // 恢复SD卡电源
  powerOnSDCard();
  
  // 恢复WiFi
  if (currentMode == MODE_CLIENT) {
    WiFi.mode(WIFI_STA);
    WiFi.reconnect();
  } else {
    WiFi.setSleep(false);
  }
  
  Serial.println("✓ 已恢复正常模式");
  lastActivityTime = millis();
}

void handleLowPowerMode() {
  // 检查唤醒条件（新增UART1唤醒）
  if (Serial1.available() || Serial2.available() || Serial.available() || buttonPressed) {
    exitLowPowerMode();
    return;
  }
  
  // Light Sleep（1秒）
  esp_sleep_enable_timer_wakeup(1000000);  // 1秒
  esp_light_sleep_start();
  
  // 检查客户端接入（服务器模式）
  if (currentMode == MODE_SERVER && tcpServer.hasClient()) {
    exitLowPowerMode();
  }
}
*/

// ==================== USB CDC命令 ====================
void printHelp() {
  Serial.println("\n============ 可用命令 ============");
  Serial.println("UART透传测试：");
  Serial.println("  任意文本 → 通过UART2发送到对端（自动添加换行符）");
  Serial.println("  RAW:数据 → 发送原始数据（不添加换行符）");
  Serial.println("  UART2接收的数据会自动显示");
  Serial.println("\n测试命令：");
  Serial.println("  TEST    - 发送测试消息到UART2");
  Serial.println("  STATUS  - 显示系统状态");
  Serial.println("  HELP    - 显示帮助信息");
  Serial.println("\nUART2配置：");
  Serial.println("  RX引脚: GPIO16 (接对端TX)");
  Serial.println("  TX引脚: GPIO17 (接对端RX)");
  Serial.println("  波特率: " + String(uart2BaudRate));
  Serial.println("==================================\n");
}

// ==================== LED状态管理 ====================
void setLED(CRGB color) {
  fill_solid(leds, LED_NUM, color);
  FastLED.show();
}

void flashLED() {
  // 单次短闪 - 收到指令
  CRGB previousColor = leds[0];
  setLED(CRGB(255, 255, 255));
  delay(50);
  setLED(previousColor);
}

void updateLEDStatus() {
  // 确定LED状态（低功耗功能已禁用）
  if (lowBattery) {
    currentLEDState = LED_LOW_BATTERY;
  } else if (sdCardError && sdCardReady) {
    currentLEDState = LED_SD_ERROR;
  } else if (currentMode == MODE_CLIENT) {
    if (wifiConnected && tcpConnected) {
      currentLEDState = LED_SOLID_GREEN;
    } else if (wifiConnected) {
      currentLEDState = LED_SOLID_YELLOW;
    } else {
      currentLEDState = LED_FAST_BLINK;
    }
  } else {
    if (getConnectedClientCount() > 0) {
      currentLEDState = LED_SOLID_GREEN;
    } else {
      currentLEDState = LED_SLOW_BLINK;
    }
  }
  
  // 执行LED显示
  unsigned long currentTime = millis();
  
  switch (currentLEDState) {
    case LED_OFF:
      setLED(CRGB(0, 0, 0));
      break;
      
    case LED_FAST_BLINK:  // 快闪 - 客户端
      if (currentTime - lastLEDToggle > 200) {
        ledBlinkState = !ledBlinkState;
        setLED(ledBlinkState ? CRGB(0, 0, 255) : CRGB(0, 0, 0));
        lastLEDToggle = currentTime;
      }
      break;
      
    case LED_SLOW_BLINK:  // 慢闪 - 服务器
      if (currentTime - lastLEDToggle > 1000) {
        ledBlinkState = !ledBlinkState;
        setLED(ledBlinkState ? CRGB(0, 255, 255) : CRGB(0, 0, 0));
        lastLEDToggle = currentTime;
      }
      break;
      
    case LED_SOLID_GREEN:  // 常亮绿 - 已连接
      setLED(CRGB(0, 255, 0));
      break;
      
    case LED_SOLID_YELLOW:  // 常亮黄 - 部分连接
      setLED(CRGB(255, 255, 0));
      break;
      
    case LED_SOLID_RED:  // 常亮红 - 未连接
      setLED(CRGB(255, 0, 0));
      break;
      
    case LED_LOW_BATTERY:  // 低电量
      if (currentTime - lastLEDToggle > 500) {
        ledBlinkState = !ledBlinkState;
        setLED(ledBlinkState ? CRGB(255, 0, 0) : CRGB(0, 0, 0));
        lastLEDToggle = currentTime;
      }
      break;
      
    case LED_SD_ERROR:  // SD卡错误
      if (currentTime - lastLEDToggle > 100) {
        ledBlinkState = !ledBlinkState;
        setLED(ledBlinkState ? CRGB(255, 255, 255) : CRGB(0, 0, 0));
        lastLEDToggle = currentTime;
      }
      break;
  }
}