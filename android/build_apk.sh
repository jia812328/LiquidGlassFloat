#!/usr/bin/env bash
# 把 native 侧编译出的 ELF（liquidglass_float）套进极简 APK
#   依赖：Android SDK build-tools（aapt2 / d8 / zipalign / apksigner）+ platform android.jar
#   可用环境变量覆盖：
#     ANDROID_BUILD_TOOLS  build-tools 目录（默认 $ANDROID_HOME/build-tools/34.0.0）
#     ANDROID_JAR          android.jar（默认 $ANDROID_HOME/platforms/android-35/android.jar）
#     ECJ_JAR              无 javac 时使用 ecj.jar 编译（可选）
set -e
ROOT="$(cd "$(dirname "$0")" && pwd)"
MAIN="$ROOT/app/src/main"
BUILD="${BUILD_DIR:-/tmp/liquidglass_apk}"
ELF_SRC="${ELF_PATH:-$ROOT/../native/libs/arm64-v8a/liquidglass_float}"

BT="${ANDROID_BUILD_TOOLS:-$ANDROID_HOME/build-tools/34.0.0}"
JAR="${ANDROID_JAR:-$ANDROID_HOME/platforms/android-35/android.jar}"
for p in "$BT/aapt2" "$BT/d8" "$BT/zipalign" "$BT/apksigner" "$BT/aapt" "$JAR"; do
  [ -e "$p" ] || { echo "缺少: $p"; exit 1; }
done

# ---- 把 native 编出的 ELF 放进 assets ----
if [ -f "$ELF_SRC" ]; then
  cp "$ELF_SRC" "$MAIN/assets/liquidglass_float"
elif [ ! -f "$MAIN/assets/liquidglass_float" ]; then
  echo "缺少悬浮窗 ELF：先执行 native/build.sh，或设置 ELF_PATH=.../路径"; exit 1
fi

rm -rf "$BUILD"; mkdir -p "$BUILD"/{flats,gen,classes,dex,pkg/lib/arm64-v8a}

echo "=== 1/5 aapt2 资源 + assets ==="
"$BT/aapt2" compile --dir "$MAIN/res" -o "$BUILD/flats"
FLATS=""; while IFS= read -r f; do FLATS="$FLATS -R $f"; done < <(find "$BUILD/flats" -name '*.flat')
"$BT/aapt2" link -o "$BUILD/base.apk" -I "$JAR" \
  --manifest "$MAIN/AndroidManifest.xml" $FLATS -A "$MAIN/assets" \
  --java "$BUILD/gen" --auto-add-overlay \
  --min-sdk-version 21 --target-sdk-version 26 --version-code 60 --version-name 6.0

echo "=== 2/5 编译 Java ==="
JAVA_SRCS=$(find "$MAIN/java" "$BUILD/gen" -name '*.java')
if command -v javac >/dev/null 2>&1; then
  javac -source 8 -target 8 -bootclasspath "$JAR" -encoding UTF-8 -d "$BUILD/classes" $JAVA_SRCS
elif [ -n "$ECJ_JAR" ] && [ -f "$ECJ_JAR" ]; then
  java -jar "$ECJ_JAR" -1.8 -bootclasspath "$JAR" -encoding UTF-8 -nowarn -d "$BUILD/classes" $JAVA_SRCS
else
  echo "没有 javac，也没有设置 ECJ_JAR，无法编译 Java"; exit 1
fi

echo "=== 3/5 d8 ==="
"$BT/d8" --lib "$JAR" --min-api 21 --output "$BUILD/dex" $(find "$BUILD/classes" -name '*.class')
cp "$BUILD/dex/classes.dex" "$BUILD/pkg/"

echo "=== 4/5 组装 + zipalign ==="
(cd "$BUILD/pkg" && zip -q -r "$BUILD/base.apk" classes.dex)
"$BT/zipalign" -p -f 4 "$BUILD/base.apk" "$BUILD/aligned.apk"

echo "=== 5/5 签名（在稳定临时盘完成）==="
# 固定 keystore：保证每次重打包签名一致，才能直接覆盖安装（签名变了会 INSTALL_FAILED_UPDATE_INCOMPATIBLE）
KS="$ROOT/tools/debug.keystore"
if [ ! -f "$KS" ]; then
  mkdir -p "$ROOT/tools"
  keytool -genkeypair -keystore "$KS" -storepass android -keypass android \
    -alias androiddebugkey -keyalg RSA -keysize 2048 -validity 10000 \
    -dname "CN=LiquidGlassFloat, OU=Dev, O=Dev, L=Wuxi, S=JS, C=CN" >/dev/null 2>&1
fi
SIGN_TMP="$(mktemp -d "${TMPDIR:-/tmp}/lgfloat_sign_XXXXXX")"
cp "$BUILD/aligned.apk" "$SIGN_TMP/aligned.apk"
cp "$KS" "$SIGN_TMP/debug.keystore"
"$BT/apksigner" sign --ks "$SIGN_TMP/debug.keystore" --ks-pass pass:android \
  --key-pass pass:android --out "$SIGN_TMP/signed.apk" "$SIGN_TMP/aligned.apk"
"$BT/apksigner" verify "$SIGN_TMP/signed.apk" >/dev/null
cp "$SIGN_TMP/signed.apk" "$ROOT/LiquidGlassFloat.apk"
rm -rf "$SIGN_TMP"
echo "完成: $ROOT/LiquidGlassFloat.apk ($(stat -c%s "$ROOT/LiquidGlassFloat.apk") bytes)"
