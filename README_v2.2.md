# ESP32-S3 增强版双模式串口数据处理系统

**版本**: v2.2  
**更新日期**: 2024-03-13

---

## 📋 功能特性

### ✅ 核心功能
- **单固件双模式** - 客户端/服务器模式自由切换
- **低功耗待机** - Light Sleep + Deep Sleep
- **串口双向通信** - UART + USB CDC
- **智能配网** - WiFiManager Web配置
- **SD卡存储** - 数据持久化保存
- **锂电池支持** - 电池电压监测

### 🆕 v2.2 新增功能
- **WiFi Web服务器** - 通过浏览器查看日志
- **自定义日志名称** - 可配置日志文件名
- **Web界面** - 系统状态查看与配置
- **日志下载** - 通过浏览器下载日志文件
- **日志统计** - 实时显示日志大小和条数

---

## 🌐 Web服务器功能

### 访问地址
连接WiFi后，通过浏览器访问：
- **主页**: `http://设备IP/`
- **日志查看**: `http://设备IP/logs`
- **系统状态**: `http://设备IP/status`
- **系统配置**: `http://设备IP/config`
- **下载日志**: `http://设备IP/download`

### Web界面功能

#### 📋 日志查看页面
- 实时显示日志内容（最后100行）
- 显示日志文件大小
- 显示日志条数统计
- 支持清空日志

#### 📊 系统状态页面
- 固件版本信息
- 运行模式（客户端/服务器）
- WiFi连接状态
- TCP连接状态
- SD卡状态
- 电池电压
- 低功耗模式状态

#### ⚙️ 系统配置页面
- 日志文件名配置
- 串口波特率配置
- 低功耗超时配置

---

## 📝 日志功能

### 日志文件命名
**默认格式**: `uart_log_时间戳.txt`

**自定义名称**:
```
串口发送: CMD:CONFIG|LOGNAME:my_log
响应: RESP:CONFIG|RESULT:成功|LOGNAME:my_log
```

### 日志存储路径
- **客户端模式**: `/client/[客户端ID]/[日志名]_[日期].txt`
- **服务器模式**: `/server/[客户端ID]/[日志名]_[日期].txt`

### 日志格式
```
CLIENT_ID:ESP32_CLIENT_001|TIMESTAMP:2024-03-13 15:30:45|DATA:Hello World
```

### 查询日志信息
```
串口发送: CMD:QUERY|TYPE:LOG
响应: RESP:LOG|FILENAME:uart_log|SIZE:12345|COUNT:100
```

---

## 🔧 配置指令

### USB串口指令（普通文本）
```
STATUS     - 显示系统状态
MODE       - 显示当前模式
SWITCH     - 切换模式
RESET      - 恢复默认设置
CONFIG     - 进入智能配网
CLIENTS    - 显示客户端列表（服务器模式）
LOG        - 显示日志信息
HELP       - 显示帮助信息
```

### 电脑指令（格式化）
```
CMD:QUERY|TYPE:STATUS              - 查询系统状态
CMD:QUERY|TYPE:LOG                 - 查询日志信息
CMD:SWITCH|MODE:服务器             - 切换模式
CMD:CLEAR|PATH:客户端ID            - 清空日志
CMD:CONFIG|BAUD:115200             - 配置波特率
CMD:CONFIG|TIMEOUT:30              - 配置超时时间
CMD:CONFIG|LOGNAME:自定义日志名    - 配置日志名称
```

---

## 📡 网络配置

### 客户端模式
1. 连接服务器WiFi热点
2. 自动连接TCP服务器
3. 实时上传串口数据
4. 断线自动重连

### 服务器模式
1. 创建WiFi热点（默认：ESP32_UART_Server）
2. 监听TCP端口（默认：8080）
3. 接收多客户端数据
4. 按客户端ID分类存储

### 智能配网
```
串口发送: CONFIG
连接热点: ESP32_Config
密码: 12345678
访问: 192.168.4.1
```

---

## 🔌 硬件接线

### ESP32-S3 Dev开发板

| 功能 | 引脚 | 说明 |
|------|------|------|
| RGB LED | GPIO48 | 板载WS2812 |
| BOOT按键 | GPIO0 | 板载按键 |
| UART2 RX | GPIO16 | 串口接收 |
| UART2 TX | GPIO17 | 串口发送 |
| SD卡 CS | GPIO10 | SPI片选 |
| SD卡 MOSI | GPIO11 | SPI数据输出 |
| SD卡 MISO | GPIO13 | SPI数据输入 |
| SD卡 SCK | GPIO12 | SPI时钟 |
| SD卡电源 | GPIO4 | 电源控制 |
| 电池ADC | GPIO1 | 电压监测 |

### SD卡模块接线
```
SD卡模块        ESP32-S3
  CS    -->    GPIO10
  MOSI  -->    GPIO11
  MISO  -->    GPIO13
  SCK   -->    GPIO12
  VCC   -->    3.3V
  GND   -->    GND
```

---

## 🚀 快速开始

### 1. 烧录固件
```
打开: dual-mode-uart-enhanced.ino
开发板: ESP32S3 Dev Module
上传
```

### 2. 配网WiFi
```
串口发送: CONFIG
连接热点: ESP32_Config
访问: 192.168.4.1
配置WiFi信息
```

### 3. 查看日志
```
浏览器访问: http://设备IP/logs
或串口发送: CMD:QUERY|TYPE:LOG
```

### 4. 自定义日志名称
```
串口发送: CMD:CONFIG|LOGNAME:my_project_log
```

---

## 📊 系统状态LED指示

| LED状态 | 颜色 | 说明 |
|---------|------|------|
| 快闪 | 🔵 蓝色 | 客户端模式 |
| 慢闪 | 🟦 青色 | 服务器模式 |
| 常亮 | 🟢 绿色 | 已连接 |
| 常亮 | 🟡 黄色 | 部分连接 |
| 呼吸灯 | 🔵 蓝色 | 低功耗待机 |
| 短闪 | ⚪ 白色 | 收到指令 |
| 慢闪 | 🔴 红色 | 低电量 |

---

## 📈 性能参数

| 参数 | 数值 |
|------|------|
| 正常工作电流 | 80-120mA |
| Light Sleep电流 | 5-10mA |
| Deep Sleep电流 | 0.01-0.1mA |
| 最大客户端数 | 5个 |
| 日志文件大小限制 | SD卡容量 |
| Web服务器端口 | 80 |
| TCP服务器端口 | 8080 |

---

## 🔍 故障排查

### SD卡问题
```
问题: SD卡初始化失败
检查:
1. SD卡引脚接线是否正确
2. SD卡是否格式化为FAT32
3. SD卡电源是否正常
解决: 检查接线，重新格式化SD卡
```

### WiFi连接问题
```
问题: WiFi连接失败
检查:
1. WiFi密码是否正确
2. WiFi信号是否足够强
解决: 使用智能配网重新配置
```

### Web服务器无法访问
```
问题: 浏览器无法打开Web界面
检查:
1. 设备是否已连接WiFi
2. IP地址是否正确
3. 是否在同一局域网
解决: 检查WiFi连接，确认IP地址
```

---

## 📚 版本历史

### v2.2 (2024-03-13)
- 新增WiFi Web服务器
- 新增自定义日志名称
- 新增Web界面配置
- 新增日志下载功能

### v2.1 (2024-03-13)
- 优化SD卡引脚配置

### v2.0 (2024-03-13)
- 新增低功耗待机
- 新增串口双向通信
- 新增智能配网

### v1.0 (2024-03-11)
- 初始版本

---

## 📞 技术支持

**项目路径**: `C:\Users\liuyong\Documents\aily-project\esp32s3-uart-transmissible`  
**固件文件**: `dual-mode-uart-enhanced.ino`  
**版本记录**: `VERSION_CONTROL.md`