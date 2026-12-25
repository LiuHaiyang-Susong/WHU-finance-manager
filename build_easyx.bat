@echo off
rem ================================================================
rem  个人记账与消费分析系统 · 命令行版（多文件分工版）一键编译
rem  需要 MinGW-w64 的 g++ 已加入 PATH（命令行执行 g++ --version 可检查）
rem ================================================================
cd /d "%~dp0"
echo 正在关闭可能还在运行的 cli.exe ...
taskkill /f /im cli_easyx.exe >nul 2>&1
echo 正在编译（EasyX 图形增强版：统计分析页可按 v 弹出图形窗口）...
g++ -o cli_easyx.exe core.cpp stat.cpp data.cpp ui.cpp main.cpp -DUSE_EASYX -fexec-charset=GBK -std=c++11 -Wall -leasyx -lgdi32 -lole32 -lwinmm
if errorlevel 1 goto fail
echo.
echo 编译成功：%~dp0cli_easyx.exe
echo 打开它之后进入 [5] 统计分析，按 v 键即可看到 EasyX 画的饼图和柱状图。
pause
exit /b 0
:fail
echo.
echo 编译失败：请确认 EasyX 已安装（libeasyx.a 在编译器搜索路径里）。
echo 只想要命令行版的话，直接运行 build.bat 即可，不需要 EasyX。
pause
exit /b 1
