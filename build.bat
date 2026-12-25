@echo off
rem ================================================================
rem  个人记账与消费分析系统 · 命令行版（多文件分工版）一键编译
rem  需要 MinGW-w64 的 g++ 已加入 PATH（命令行执行 g++ --version 可检查）
rem ================================================================
cd /d "%~dp0"
echo 正在关闭可能还在运行的 cli.exe ...
taskkill /f /im cli.exe >nul 2>&1
echo 正在编译（默认版：不依赖 EasyX，只用控制台）...
g++ -o cli.exe core.cpp stat.cpp data.cpp ui.cpp main.cpp -fexec-charset=GBK -std=c++11 -Wall
if errorlevel 1 goto fail
echo.
echo 编译成功：%~dp0cli.exe
echo 双击 cli.exe 运行；首次运行会自动建 data\finance.db 并写入演示数据。
pause
exit /b 0
:fail
echo.
echo 编译失败：请确认 g++ -fexec-charset=GBK 可用（MinGW-w64 需要支持该参数）。
pause
exit /b 1
