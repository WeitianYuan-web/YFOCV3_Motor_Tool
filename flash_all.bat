@echo off
chcp 65001 > nul
echo =======================================================
echo 正在烧录 Bootloader (Release) 和 Main App (Release)
echo =======================================================

set BOOTLOADER_ELF=Bootloader/build/Release/BXI_Hand_Motor_Bootloader.elf
set APP_ELF=build/Release/BXI_Hand_Motor.elf

if not exist "%BOOTLOADER_ELF%" (
    echo [错误] 找不到 Bootloader 固件: %BOOTLOADER_ELF%
    echo 请先编译 Bootloader!
    pause
    exit /b 1
)

if not exist "%APP_ELF%" (
    echo [错误] 找不到主程序固件: %APP_ELF%
    echo 请先编译主程序!
    pause
    exit /b 1
)

echo [1/2] 正在烧录 Bootloader...
echo [2/2] 正在烧录 Main App...
echo.

openocd -f st_nucleo_g4.cfg ^
  -c "tcl_port disabled" ^
  -c "gdb_port disabled" ^
  -c "program \"%BOOTLOADER_ELF%\"" ^
  -c "program \"%APP_ELF%\"" ^
  -c "reset" ^
  -c "shutdown"

if %errorlevel% neq 0 (
    echo.
    echo [错误] 烧录失败，请检查 DAP_LINK 连接！
    pause
    exit /b 1
)

echo.
echo =======================================================
echo 烧录完成，板子已复位运行！
echo =======================================================
pause
