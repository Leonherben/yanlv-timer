# Yanlv-timer (言律时钟)

<p align="center">
  <b>极简、轻量、可靠的跨平台桌面学习专注与护眼休息悬浮时钟</b>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Platform-Windows%20%7C%20Linux-blue" alt="Platform">
  <img src="https://img.shields.io/badge/Language-C%2B%2B17-00599C" alt="Language">
  <img src="https://img.shields.io/badge/License-MIT-green" alt="License">
  <img src="https://img.shields.io/badge/Version-v1.3.0-indigo" alt="Version">
</p>

[English](README_EN.md) | 简体中文

---

## 📖 项目简介

**言律时钟 (Yanlv-timer)** 是一款专为深度学习专注和健康用眼休息打造的跨平台原生桌面工具（支持 **Windows** 与 **Linux**）。采用现代 C++17 编写，Windows 端基于 Win32 + Direct2D + Media Foundation（Per-Monitor DPI v2 清晰适配 + RAII 资源托管），Linux 端基于 GTK3 + Cairo + Ayatana AppIndicator + libmpv + X11/Wayland Portal，内置 SQLite 引擎，追求极低内存占用、智能待机降频、毫秒级单调计时与跨设备自动同步体验。

---

## ✨ 核心特性

- 🕒 **极简透明桌面悬浮胶囊**：平滑字体渲染、自定义透明度/字号/配色，支持自由拖拽、左键单击暂停/恢复、左键双击快速开启专注、置顶与托盘隐藏；待机自动降频减少后台唤醒。
- ⌨️ **可配置全局快捷键（X11 & Wayland Portal）**：
  - 支持在控制中心自定义热键组合（默认 `Ctrl + Alt + Y` 显隐时钟，`Ctrl + Alt + P` 暂停/恢复专注）。
  - Windows 原生 `RegisterHotKey`，Linux 支持 X11 `XGrabKey` 与 Wayland `XDG GlobalShortcuts` Portal。
- 📊 **近 7 日专注趋势看板与分类统计**：
  - 学习看板内置近 7 日每日专注时长柱状图，结合今日/累计统计与类别分布明细。
  - 基于高精度硬件单调时钟（免疫系统时间跳变），严格扣除暂停与挂起耗时。
  - **15 秒心跳崩溃恢复**：程序异常退出或断电后，下次启动自动安全清算未完成会话。
- 🔄 **跨设备导出合并 & 目录自动同步**：
  - 支持手动导出 `.json` 或导入合并 `.json`/`.db`/`.sqlite`；也支持配置 **跨机同步目录**（配合 Syncthing / OneDrive / Nextcloud），启动与退出自动去重合并多机快照。
- 🔔 **可配置休息时长、番茄钟连播 & 多屏全屏护眼**：
  - 支持在设置页自选休息时长（3~20 分钟）、开启**番茄钟自动连播**及**多显示器全屏遮罩**。
  - 专注/休息节点触发原生桌面通知（Windows `NIF_INFO` / Linux `GNotification`），支持自定义图片与视频背景播放。

---

## 🛠️ 编译与安装

### Windows 端

- 环境要求：Windows 10 / 11 (x64)，C++17 编译器（MSVC 或 MinGW-w64），CMake 3.20+

```bash
git clone https://github.com/Leonherben/yanlv-timer.git
cd yanlv-timer
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

编译产物位于 `build/bin/YanlvTimer.exe`。

### Linux 端 (Ubuntu / Linux Mint / Debian)

```bash
sudo apt-get update
sudo apt-get install -y cmake ninja-build pkg-config \
  libgtk-3-dev libayatana-appindicator3-dev libcurl4-openssl-dev libmpv-dev libx11-dev

cmake -B build-linux-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux-release -j
```

运行 `./build-linux-release/bin/YanlvTimer`，或使用脚本一键安装到桌面菜单（`~/.local/bin/yanlv-timer`）：

```bash
./scripts/install_linux.sh              # 安装程序与桌面图标快捷方式
./scripts/install_linux.sh --autostart  # 同时配置开机自动启动
```

---

## 📁 目录结构

```text
yanlv-timer/
├── src/
│   ├── core/       # 跨平台计时引擎、状态机、AppController、系统电源休眠监听
│   ├── db/         # SQLite 数据持久化、统计查询、JSON/DB 跨机导入导出合并
│   ├── ui/         # Windows 原生 Direct2D 悬浮窗、控制中心与 RAII 封装
│   ├── app/        # Windows 程序入口、托盘与全局热键
│   ├── linux/      # Linux GTK3/Cairo/libmpv 原生桌面端、X11 热键与桌面通知
│   └── utils/      # RAII 句柄工具、Win32 GDI/COM 包装、GitHub 更新器
├── tests/          # 跨平台核心逻辑单元测试 (test_core)
├── assets/         # 应用图标与默认休息壁纸资源
└── scripts/        # Linux 本地安装脚本与辅助工具
```

---

## 📄 开源协议

本项目基于 [MIT License](LICENSE) 开源。
