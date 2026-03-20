// ==================== Web服务器（日志查看） ====================
void initWebServer() {
  if (webServerEnabled && (wifiConnected || currentMode == MODE_SERVER)) {
    webServer.begin();
    Serial.println("? Web服务器已启动");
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
    } else if (request.indexOf("POST /power") >= 0) {
      handlePowerControl(client, request);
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
  html += "<h1>? ESP32 UART 双模式系统</h1>";
  html += "<div class='info'>";
  html += "<strong>固件版本:</strong> " + String(FIRMWARE_VERSION) + "<br>";
  html += "<strong>当前模式:</strong> " + String(currentMode == MODE_CLIENT ? "客户端" : "服务器") + "<br>";
  html += "<strong>WiFi状态:</strong> " + String(wifiConnected ? "已连接" : "未连接") + "<br>";
  html += "<strong>SD卡状态:</strong> " + String(sdCardReady ? "正常" : "异常") + "<br>";
  html += "<strong>UART1?UART2透传:</strong> 已启用<br>";  // 新增
  html += "</div>";
  html += "<div class='menu'>";
  html += "<a href='/logs'>? 日志管理</a>";
  html += "<a href='/status'>? 系统状态</a>";
  html += "<a href='/config'>?? 系统配置</a>";
  html += "</div>";
  
  // 电源控制
  html += "<div class='info'>";
  html += "<h3>? 电源控制</h3>";
  html += "<form action='/power' method='post'>";
  html += "<input type='hidden' name='action' value='on'>";
  html += "<input type='submit' value='开机' style='width:30%;margin:5px;'>";
  html += "</form>";
  html += "<form action='/power' method='post'>";
  html += "<input type='hidden' name='action' value='off'>";
  html += "<input type='submit' value='关机' style='width:30%;margin:5px;'>";
  html += "</form>";
  html += "<form action='/power' method='post'>";
  html += "<input type='hidden' name='action' value='trigger'>";
  html += "<input type='submit' value='触发关机提示' style='width:30%;margin:5px;'>";
  html += "</form>";
  html += "<form action='/power' method='post'>";
  html += "<input type='hidden' name='action' value='reset'>";
  html += "<input type='submit' value='复位CPU' style='width:30%;margin:5px;'>";
  html += "</form>";
  html += "</div>";
  
  // 实时串口状态
  html += "<div class='info'>";
  html += "<h3>? 实时串口状态</h3>";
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
  html += ".log{background:#f9f9f9;border:1px solid #ddd;padding:15px;margin:15px 0;font-family:monospace;white-space:pre-wrap;word-wrap:break-word;font-size:14px;}";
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
  html += "<h1>? 系统日志</h1>";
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
  html += "<h1>? 系统状态</h1>";
  html += "<a href='/' class='back'>← 返回首页</a>";
  
  html += "<div class='status'>";
  html += "<h3>系统信息</h3>";
  html += "固件版本: " + String(FIRMWARE_VERSION) + "<br>";
  html += "运行模式: " + String(currentMode == MODE_CLIENT ? "客户端" : "服务器") + "<br>";
  html += "运行时间: " + String(millis() / 1000) + " 秒<br>";
  html += "</div>";
  
  html += "<div class='status'>";
  html += "<h3>网络状态</h3>";
  html += "WiFi状态: " + String(wifiConnected ? "? 已连接" : "? 未连接") + "<br>";
  if (wifiConnected) {
    html += "IP地址: " + WiFi.localIP().toString() + "<br>";
    if (currentMode == MODE_SERVER) {
      html += "信号强度: " + String(WiFi.RSSI()) + " dBm<br>";
    }
  }
  html += "TCP状态: " + String(tcpConnected ? "? 已连接" : "? 未连接") + "<br>";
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
  html += "SD卡状态: " + String(sdCardReady ? "? 正常" : "? 异常") + "<br>";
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
  html += "低电量: " + String(lowBattery ? "?? 是" : "? 否") + "<br>";
  // html += "低功耗模式: " + String(lowPowerMode ? "? 已启用" : "? 未启用") + "<br>";  // 低功耗功能已禁用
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
  html += "<h1>?? 系统配置</h1>";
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
    logPath = logDir + "/" + logFileName + "_" + client_id + "_" + getDateString() + ".txt";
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
  String fileName = requestedFile.length() > 0 ? requestedFile : (logFileName + "_" + client_id + "_" + getDateString() + ".txt");
  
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
      "/client/" + client_id + "/" + logFileName + "_" + client_id + "_" + getDateString() + ".txt" :
      "/server/" + client_id + "/" + logFileName + "_" + client_id + "_" + getDateString() + ".txt";
    
    if (SD.remove(logPath)) {
      logCount = 0;
      logFileSize = 0;
      html += "<h2>? 日志已清空</h2>";
    } else {
      html += "<h2>? 清空失败</h2>";
    }
  } else {
    html += "<h2>? SD卡未就绪</h2>";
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
  html += "<h2>? 配置已保存</h2>";
  html += "<a href='/config'>返回配置页面</a>";
  html += "<br><a href='/'>返回首页</a>";
  html += "</body></html>";
  client.println(html);
  
  if (debugMode) {
    Serial.println("? 配置已保存");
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
  html += "<h1>? 客户端串口信息</h1>";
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

void handlePowerControl(WiFiClient client, String request) {
  // 读取POST数据
  String postData = client.readStringUntil('\r');
  client.flush();
  
  // 解析POST数据
  String action = "";
  int actionIndex = postData.indexOf("action=");
  if (actionIndex >= 0) {
    int endIndex = postData.indexOf("&", actionIndex);
    if (endIndex < 0) endIndex = postData.length();
    action = postData.substring(actionIndex + 7, endIndex);
  }
  
  // 执行对应操作
  if (action == "on") {
    powerOn();
  } else if (action == "off") {
    powerOff();
  } else if (action == "trigger") {
    triggerShutdown();
  } else if (action == "reset") {
    resetCPU();
  }
  
  // 构建响应
  String html = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\n";
  html += "<!DOCTYPE html><html><head><meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0, user-scalable=yes'>";
  html += "<title>电源控制</title>";
  html += "<style>body{font-family:Arial;margin:10px;background:#f0f0f0;font-size:16px;}";
  html += ".container{max-width:100%;margin:0 auto;background:white;padding:15px;border-radius:10px;box-sizing:border-box;}";
  html += "h1{color:#333;font-size:24px;}";
  html += ".back{display:inline-block;padding:15px 20px;background:#4CAF50;color:white;text-decoration:none;border-radius:5px;margin:10px 0;font-size:16px;}";
  html += "</style></head><body>";
  html += "<div class='container'>";
  html += "<h1>? 电源控制</h1>";
  html += "<h2>操作已执行</h2>";
  html += "<a href='/' class='back'>← 返回首页</a>";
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
