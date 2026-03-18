# ESP32-S3 Auto Build and Upload Script
# Usage: Right-click -> Run with PowerShell

Write-Host "========================================" -ForegroundColor Cyan
Write-Host "  ESP32-S3 Auto Build & Upload Tool" -ForegroundColor Cyan
Write-Host "  Version: v2.2" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host ""

$projectPath = $PSScriptRoot
$sourceFile = Join-Path $projectPath "dual-mode-uart-enhanced.ino"
$tempDir = Join-Path $projectPath ".temp\sketch"
$targetFile = Join-Path $tempDir "sketch.ino"

# Check source file
if (-not (Test-Path $sourceFile)) {
    Write-Host "Error: Source file not found" -ForegroundColor Red
    Write-Host "Path: $sourceFile" -ForegroundColor Gray
    pause
    exit 1
}

# Step 1: Copy file
Write-Host "[1/3] Copying enhanced firmware..." -ForegroundColor Yellow
try {
    if (-not (Test-Path $tempDir)) {
        New-Item -ItemType Directory -Path $tempDir -Force | Out-Null
    }
    Copy-Item $sourceFile $targetFile -Force
    Write-Host "Success: File copied" -ForegroundColor Green
} catch {
    Write-Host "Error: Copy failed - $_" -ForegroundColor Red
    pause
    exit 1
}

# Step 2: Build project
Write-Host ""
Write-Host "[2/3] Building project..." -ForegroundColor Yellow
Write-Host "This may take 15-30 seconds..." -ForegroundColor Gray

$buildTool = Join-Path $env:LOCALAPPDATA "aily-builder\aily-builder.exe"
if (Test-Path $buildTool) {
    & $buildTool build --project $projectPath
    if ($LASTEXITCODE -eq 0) {
        Write-Host "Success: Build completed" -ForegroundColor Green
    } else {
        Write-Host "Error: Build failed" -ForegroundColor Red
        pause
        exit 1
    }
} else {
    Write-Host "Warning: aily-builder not found, skipping build" -ForegroundColor Yellow
}

# Step 3: Upload to device
Write-Host ""
Write-Host "[3/3] Uploading to ESP32-S3..." -ForegroundColor Yellow

$ports = Get-WMIObject Win32_SerialPort | Where-Object { $_.Description -like "*ESP32*" -or $_.Description -like "*USB*Serial*" }
$comPort = $null

if ($ports) {
    $comPort = $ports[0].DeviceID
    Write-Host "Detected device: $comPort" -ForegroundColor Green
} else {
    Write-Host "Warning: ESP32 device not detected" -ForegroundColor Yellow
    Write-Host "Available ports:" -ForegroundColor Gray
    Get-WMIObject Win32_SerialPort | ForEach-Object { Write-Host "  - $($_.DeviceID): $($_.Description)" -ForegroundColor Gray }
    Write-Host ""
    $comPort = Read-Host "Enter COM port (e.g. COM3)"
}

if (-not $comPort) {
    Write-Host "Error: No COM port specified" -ForegroundColor Red
    pause
    exit 1
}

$esptool = Join-Path $env:LOCALAPPDATA "aily-project\tools\esp32-arduino-libs@5.4.1\esp32s3\tools\esptool.exe"
$firmware = Join-Path $projectPath ".temp\build\sketch.bin"

if (-not (Test-Path $esptool)) {
    Write-Host "Error: esptool not found" -ForegroundColor Red
    pause
    exit 1
}

if (-not (Test-Path $firmware)) {
    Write-Host "Error: Firmware not found: $firmware" -ForegroundColor Red
    pause
    exit 1
}

Write-Host "Uploading to $comPort ..." -ForegroundColor Gray
& $esptool --chip esp32s3 --port $comPort --baud 921600 --before default_reset --after hard_reset write_flash -z 0x0 $firmware

if ($LASTEXITCODE -eq 0) {
    Write-Host ""
    Write-Host "========================================" -ForegroundColor Green
    Write-Host "Success: Upload completed!" -ForegroundColor Green
    Write-Host "========================================" -ForegroundColor Green
    Write-Host ""
    Write-Host "Next steps:" -ForegroundColor Cyan
    Write-Host "  1. Open Serial Monitor (115200 baud)" -ForegroundColor White
    Write-Host "  2. Check SD card initialization" -ForegroundColor White
    Write-Host "  3. Access Web UI: http://device-ip/" -ForegroundColor White
    Write-Host "  4. Test commands: STATUS, HELP, LOG" -ForegroundColor White
    Write-Host ""
} else {
    Write-Host ""
    Write-Host "Error: Upload failed" -ForegroundColor Red
    Write-Host "Please check:" -ForegroundColor Yellow
    Write-Host "  - Device connection" -ForegroundColor White
    Write-Host "  - COM port" -ForegroundColor White
    Write-Host "  - BOOT button" -ForegroundColor White
}

Write-Host ""
pause