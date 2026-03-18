# ESP32-S3 自动编译烧录脚本
# 用法: 右键 -> 使用PowerShell运行

Write-Host "========================================" -ForegroundColor Cyan
Write-Host "  ESP32-S3 自动编译烧录工具" -ForegroundColor Cyan
Write-Host "  版本: v2.2" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host ""

# 设置路径
$projectPath = $PSScriptRoot
$sourceFile = Join-Path $projectPath "dual-mode-uart-enhanced.ino"
$tempDir = Join-Path $projectPath ".temp\sketch"
$targetFile = Join-Path $tempDir "sketch.ino"

# 检查源文件
if (-not (Test-Path $sourceFile)) {
    Write-Host "❌ 错误: 找不到增强版固件文件" -ForegroundColor Red
    Write-Host "   路径: $sourceFile" -ForegroundColor Gray
    pause
    exit 1
}

# 步骤1: 复制文件
Write-Host "[1/3] 复制增强版固件到编译目录..." -ForegroundColor Yellow
try {
    # 创建临时目录（如果不存在）
    if (-not (Test-Path $tempDir)) {
        New-Item -ItemType Directory -Path $tempDir -Force | Out-Null
    }
    
    # 复制文件
    Copy-Item $sourceFile $targetFile -Force
    Write-Host "✅ 文件复制成功" -ForegroundColor Green
} catch {
    Write-Host "❌ 文件复制失败: $_" -ForegroundColor Red
    pause
    exit 1
}

# 步骤2: 编译项目
Write-Host ""
Write-Host "[2/3] 编译项目..." -ForegroundColor Yellow
Write-Host "   这可能需要15-30秒，请耐心等待..." -ForegroundColor Gray

# 调用aily-builder编译
$buildTool = Join-Path $env:LOCALAPPDATA "aily-builder\aily-builder.exe"
if (Test-Path $buildTool) {
    & $buildTool build --project $projectPath
    if ($LASTEXITCODE -eq 0) {
        Write-Host "✅ 编译成功" -ForegroundColor Green
    } else {
        Write-Host "❌ 编译失败" -ForegroundColor Red
        pause
        exit 1
    }
} else {
    Write-Host "⚠ 未找到aily-builder，跳过编译步骤" -ForegroundColor Yellow
}

# 步骤3: 烧录到设备
Write-Host ""
Write-Host "[3/3] 烧录到ESP32-S3..." -ForegroundColor Yellow

# 查找COM端口
$ports = Get-WMIObject Win32_SerialPort | Where-Object { $_.Description -like "*ESP32*" -or $_.Description -like "*USB*Serial*" }
$comPort = $null

if ($ports) {
    $comPort = $ports[0].DeviceID
    Write-Host "✓ 检测到设备: $comPort" -ForegroundColor Green
} else {
    Write-Host "⚠ 未自动检测到ESP32设备" -ForegroundColor Yellow
    Write-Host "  可用端口:" -ForegroundColor Gray
    Get-WMIObject Win32_SerialPort | ForEach-Object { Write-Host "    - $($_.DeviceID): $($_.Description)" -ForegroundColor Gray }
    Write-Host ""
    $comPort = Read-Host "  请输入COM端口号 (例如: COM3)"
}

if (-not $comPort) {
    Write-Host "❌ 未指定COM端口" -ForegroundColor Red
    pause
    exit 1
}

# 使用esptool烧录
$esptool = Join-Path $env:LOCALAPPDATA "aily-project\tools\esp32-arduino-libs@5.4.1\esp32s3\tools\esptool.exe"
$firmware = Join-Path $projectPath ".temp\build\sketch.bin"

if (-not (Test-Path $esptool)) {
    Write-Host "❌ 未找到esptool工具" -ForegroundColor Red
    pause
    exit 1
}

if (-not (Test-Path $firmware)) {
    Write-Host "❌ 未找到固件文件: $firmware" -ForegroundColor Red
    pause
    exit 1
}

Write-Host "  正在烧录到 $comPort ..." -ForegroundColor Gray
& $esptool --chip esp32s3 --port $comPort --baud 921600 --before default_reset --after hard_reset write_flash -z 0x0 $firmware

if ($LASTEXITCODE -eq 0) {
    Write-Host ""
    Write-Host "========================================" -ForegroundColor Green
    Write-Host "✅ 烧录成功！" -ForegroundColor Green
    Write-Host "========================================" -ForegroundColor Green
    Write-Host ""
    Write-Host "现在可以查看日志和测试功能：" -ForegroundColor Cyan
    Write-Host "  1. 打开串口监视器 (波特率: 115200)" -ForegroundColor White
    Write-Host "  2. 查看SD卡初始化信息" -ForegroundColor White
    Write-Host "  3. 访问Web界面: http://设备IP/" -ForegroundColor White
    Write-Host "  4. 测试命令: STATUS, HELP, LOG" -ForegroundColor White
    Write-Host ""
} else {
    Write-Host ""
    Write-Host "❌ 烧录失败" -ForegroundColor Red
    Write-Host "  请检查:" -ForegroundColor Yellow
    Write-Host "    - 设备是否已连接" -ForegroundColor White
    Write-Host "    - COM端口是否正确" -ForegroundColor White
    Write-Host "    - 是否按住BOOT按键" -ForegroundColor White
}

Write-Host ""
pause