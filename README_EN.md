# Yanlv-timer

<p align="center">
  <b>Minimalist, Lightweight & Reliable Cross-Platform Study & Break Floating Timer</b>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Platform-Windows%20%7C%20Linux-blue" alt="Platform">
  <img src="https://img.shields.io/badge/Language-C%2B%2B17-00599C" alt="Language">
  <img src="https://img.shields.io/badge/License-MIT-green" alt="License">
  <img src="https://img.shields.io/badge/Version-v1.2.0-indigo" alt="Version">
</p>

---

## 📖 Introduction

**Yanlv-timer (言律时钟)** is a lightweight desktop study clock for **Windows** and **Linux**, crafted for deep focus and healthy eye-break habits. Engineered in modern C++17 for minimal resource consumption, rock-solid monotonic time tracking, cross-machine record synchronization, and restorative 5-minute full-screen break experiences.

## ✨ Highlights

- 🕒 **Minimal Floating Countdown**: Smooth Direct2D (Windows) / GTK3 + Cairo (Linux) rendering. Freely draggable, double-click to start, click to pause/resume, and hide/restore at will.
- ⌨️ **Global Hotkeys**:
  - `Ctrl + Alt + Y`: Show or hide the floating clock from anywhere.
  - `Ctrl + Alt + P`: Pause or resume the active focus session.
- 📊 **Analytics & Cross-Machine Sync**:
  - 7-Day Focus Trend bar chart alongside overall & per-category statistics.
  - Export records/categories to `.json`, and import/merge `.json` or `.db`/`.sqlite` backups across Windows and Linux machines with automatic tuple deduplication.
  - 15-second heartbeat crash-recovery: automatically recovers unclosed sessions upon relaunch.
- 🌿 **5-Minute Full-Screen Eye Break & Desktop Notifications**:
  - Auto-break or prompt-before-break modes with native desktop notifications (`Shell_NotifyIcon` / `GNotification`).
  - Displays soothing default backgrounds or imported local images/videos (Media Foundation on Windows, `libmpv` on Linux).
- 🏷️ **Category Management**: Organize study sessions with instant category reassignment and safe deletion (transfers history to "Uncategorized").

---

## 🛠️ Build & Installation

### Windows

- Windows 10 / 11 64-bit, C++17 compiler (MSVC or MinGW-w64), CMake 3.20+

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Standalone binary: `build/bin/YanlvTimer.exe`.

### Linux (Ubuntu / Linux Mint / Debian)

```bash
sudo apt-get update
sudo apt-get install -y cmake ninja-build pkg-config \
  libgtk-3-dev libayatana-appindicator3-dev libcurl4-openssl-dev libmpv-dev libx11-dev

cmake -B build-linux-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux-release -j
```

Run `./build-linux-release/bin/YanlvTimer`, or install desktop launcher & binary locally:

```bash
./scripts/install_linux.sh          # Installs ~/.local/bin/yanlv-timer + .desktop entry
./scripts/install_linux.sh --autostart  # Also enables autostart
```

---

## 📄 License

This project is licensed under the [MIT License](LICENSE).
