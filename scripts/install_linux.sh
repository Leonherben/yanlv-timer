#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

BIN_SRC="$REPO_ROOT/build-linux-release/bin/YanlvTimer"
ASSETS_SRC="$REPO_ROOT/assets"

# Support running from an extracted release tarball
if [[ ! -x "$BIN_SRC" && -x "$REPO_ROOT/YanlvTimer" ]]; then
    BIN_SRC="$REPO_ROOT/YanlvTimer"
fi

if [[ ! -x "$BIN_SRC" ]]; then
    echo "未找到编译后的可执行文件 YanlvTimer，请先构建 Linux Release 版本："
    echo "  cmake -B build-linux-release -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build-linux-release"
    exit 1
fi

PREFIX_BIN="$HOME/.local/bin"
SHARE_DIR="$HOME/.local/share/yanlv-timer"
APP_DIR="$HOME/.local/share/applications"
ICON_DIR="$HOME/.local/share/icons/hicolor/256x256/apps"
AUTOSTART_DIR="$HOME/.config/autostart"

mkdir -p "$PREFIX_BIN" "$SHARE_DIR" "$APP_DIR" "$ICON_DIR"

cp -f "$BIN_SRC" "$PREFIX_BIN/yanlv-timer"
chmod +x "$PREFIX_BIN/yanlv-timer"

if [[ -d "$ASSETS_SRC" ]]; then
    rm -rf "$SHARE_DIR/assets"
    cp -r "$ASSETS_SRC" "$SHARE_DIR/assets"
    if [[ -f "$ASSETS_SRC/app_icon.png" ]]; then
        cp -f "$ASSETS_SRC/app_icon.png" "$ICON_DIR/yanlv-timer.png"
    fi
fi

DESKTOP_FILE="$APP_DIR/yanlv-timer.desktop"
cat > "$DESKTOP_FILE" <<EOF
[Desktop Entry]
Type=Application
Name=言律时钟
Name[en]=Yanlv Timer
Comment=极简轻量的桌面学习专注与护眼休息悬浮时钟
Exec=$PREFIX_BIN/yanlv-timer
Icon=yanlv-timer
Terminal=false
Categories=Utility;Education;
StartupNotify=false
EOF

if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "$APP_DIR" 2>/dev/null || true
fi

if [[ "${1:-}" == "--autostart" ]]; then
    mkdir -p "$AUTOSTART_DIR"
    cp -f "$DESKTOP_FILE" "$AUTOSTART_DIR/yanlv-timer.desktop"
    echo "已启用开机自启：$AUTOSTART_DIR/yanlv-timer.desktop"
fi

echo "安装完成："
echo "  可执行文件：$PREFIX_BIN/yanlv-timer"
echo "  桌面快捷方式：$DESKTOP_FILE"
echo "现在可以在应用菜单搜索“言律时钟”启动，或终端运行：yanlv-timer"
