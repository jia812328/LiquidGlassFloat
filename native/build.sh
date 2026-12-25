#!/usr/bin/env bash
# 一键 NDK 编译（Linux / macOS）：在 native/ 下找 jni/Android.mk，产物 native/libs/arm64-v8a/liquidglass_float
#   用法：  ./native/build.sh            # 增量编译
#           ./native/build.sh clean      # 清理后重编
#   环境变量：ANDROID_NDK_HOME（或 ANDROID_NDK_ROOT）指向 Android NDK r21+（推荐 r29）
set -e
ROOT="$(cd "$(dirname "$0")" && pwd)"

# ---- 找 ndk-build ----
NDK_BIN=""
if [ -n "$ANDROID_NDK_HOME" ] && [ -x "$ANDROID_NDK_HOME/ndk-build" ]; then
  NDK_BIN="$ANDROID_NDK_HOME/ndk-build"
elif [ -n "$ANDROID_NDK_ROOT" ] && [ -x "$ANDROID_NDK_ROOT/ndk-build" ]; then
  NDK_BIN="$ANDROID_NDK_ROOT/ndk-build"
elif command -v ndk-build >/dev/null 2>&1; then
  NDK_BIN="$(command -v ndk-build)"
else
  echo "找不到 ndk-build：请设置 ANDROID_NDK_HOME=/path/to/android-ndk-rXX"; exit 1
fi

# ---- 检查依赖/素材是否就绪 ----
if [ ! -f "$ROOT/jni/src/ImGui/imgui.cpp" ] || [ ! -f "$ROOT/jni/src/ytbl/TabBar.cpp" ] || [ ! -f "$ROOT/jni/include/native_surface/ANativeWindowCreator.h" ]; then
  echo "第三方源码还没拉取：先执行  python3 $ROOT/fetch_deps.py"; exit 1
fi
if [ ! -f "$ROOT/jni/include/fonts/font_data.h" ]; then
  echo "[提示] 没有字体数据（中文会显示为方块）。可执行: python3 $ROOT/gen_assets.py --font <你的.ttf>"
fi

cd "$ROOT"
if [ "$1" = "clean" ]; then
  "$NDK_BIN" clean
  shift
fi
JOBS="${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 8)}"
"$NDK_BIN" -j"$JOBS" "$@"
echo "完成: $ROOT/libs/arm64-v8a/liquidglass_float"
