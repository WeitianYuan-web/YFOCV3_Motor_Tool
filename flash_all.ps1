$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

Write-Host "======================================================="
Write-Host "正在烧录 Bootloader (Release) 和 Main App (Release)"
Write-Host "======================================================="

$BOOTLOADER_ELF = "Bootloader/build/Release/BXI_Hand_Motor_Bootloader.elf"
$APP_ELF = "build/Release/BXI_Hand_Motor.elf"

if (-Not (Test-Path $BOOTLOADER_ELF)) {
    Write-Host "[错误] 找不到 Bootloader 固件: $BOOTLOADER_ELF" -ForegroundColor Red
    Write-Host "请先编译 Bootloader!"
    pause
    exit 1
}

if (-Not (Test-Path $APP_ELF)) {
    Write-Host "[错误] 找不到主程序固件: $APP_ELF" -ForegroundColor Red
    Write-Host "请先编译主程序!"
    pause
    exit 1
}

Write-Host "[1/2] 正在烧录 Bootloader..."
Write-Host "[2/2] 正在烧录 Main App..."
Write-Host ""

# Run openocd command
$openocdArgs = @(
    "-f", "st_nucleo_g4.cfg",
    "-c", "tcl_port disabled",
    "-c", "gdb_port disabled",
    "-c", "program ""$BOOTLOADER_ELF""",
    "-c", "program ""$APP_ELF""",
    "-c", "reset",
    "-c", "shutdown"
)

& openocd $openocdArgs

if ($LASTEXITCODE -ne 0) {
    Write-Host "`n[错误] 烧录失败，请检查 DAP_LINK 连接！" -ForegroundColor Red
    pause
    exit 1
}

Write-Host "`n======================================================="
Write-Host "烧录完成，板子已复位运行！" -ForegroundColor Green
Write-Host "======================================================="
pause
