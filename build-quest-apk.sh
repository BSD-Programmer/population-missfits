#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export ANDROID_HOME="${ANDROID_HOME:-/opt/android-sdk}"
export ANDROID_NDK_HOME="${ANDROID_NDK_HOME:-$ANDROID_HOME/ndk/26.3.11579264}"
GRADLE_BIN="${GRADLE_BIN:-/opt/gradle/gradle-8.7/bin/gradle}"
ZIPALIGN_BIN="$ANDROID_HOME/build-tools/34.0.0/zipalign"
APKSIGNER_BIN="$ANDROID_HOME/build-tools/34.0.0/apksigner"

cd "$SCRIPT_DIR"

echo "[1/5] Running Rebel Citizens C++20 Host Verification Suite..."
mkdir -p build-host
CC="${CC:-gcc}" CXX="${CXX:-g++}" cmake -S app/src/main/cpp -B build-host -GNinja
cmake --build build-host
./build-host/rebel_citizens_tests

echo "[2/5] Linting and building arm64-v8a Android OpenXR Release APK..."
"$GRADLE_BIN" :app:lintRelease assembleRelease --no-daemon

UNSIGNED_APK="$SCRIPT_DIR/app/build/outputs/apk/release/app-release-unsigned.apk"
ALIGNED_APK="/tmp/rebel-citizens-v104-aligned.apk"
SIGNED_APK="${1:-$SCRIPT_DIR/build/rebel-citizens-v1.apk}"
KEYSTORE="${RC_KEYSTORE:-/cursor/stores/self/internal/rebel-citizens-release.keystore}"
KEYSTORE_PASSWORD_FILE="${RC_KEYSTORE_PASSWORD_FILE:-/cursor/stores/self/internal/rebel-citizens-release-keystore-password.txt}"

mkdir -p "$(dirname "$SIGNED_APK")"
mkdir -p "$(dirname "$KEYSTORE")"

if [ -z "${RC_KEYSTORE_PASSWORD:-}" ]; then
    if [ ! -f "$KEYSTORE_PASSWORD_FILE" ]; then
        umask 077
        openssl rand -base64 36 > "$KEYSTORE_PASSWORD_FILE"
    fi
    export RC_KEYSTORE_PASSWORD
    RC_KEYSTORE_PASSWORD="$(tr -d '\r\n' < "$KEYSTORE_PASSWORD_FILE")"
fi

if [ ! -f "$KEYSTORE" ]; then
    keytool -genkeypair -v \
        -keystore "$KEYSTORE" \
        -alias rebel_citizens \
        -keyalg RSA -keysize 4096 -validity 10000 \
        -storepass:env RC_KEYSTORE_PASSWORD \
        -keypass:env RC_KEYSTORE_PASSWORD \
        -dname "CN=Rebel Citizens VR, OU=Release Engineering, O=Rebel Citizens, C=US"
    chmod 600 "$KEYSTORE"
fi

echo "[3/5] Running zipalign (4-byte alignment)..."
rm -f "$ALIGNED_APK" "$SIGNED_APK"
"$ZIPALIGN_BIN" -p 4 "$UNSIGNED_APK" "$ALIGNED_APK"

echo "[4/5] Signing APK (v1 + v2 + v3 schemes) and verifying..."
"$APKSIGNER_BIN" sign \
    --ks "$KEYSTORE" \
    --ks-key-alias rebel_citizens \
    --ks-pass env:RC_KEYSTORE_PASSWORD \
    --key-pass env:RC_KEYSTORE_PASSWORD \
    --min-sdk-version 29 \
    --v1-signing-enabled true \
    --v2-signing-enabled true \
    --v3-signing-enabled true \
    --out "$SIGNED_APK" \
    "$ALIGNED_APK"

"$ZIPALIGN_BIN" -c -p 4 "$SIGNED_APK"
"$APKSIGNER_BIN" verify --min-sdk-version 21 --verbose --print-certs "$SIGNED_APK"

echo "[5/5] Archiving full native debug symbols..."
SYMBOL_DIR="$SCRIPT_DIR/app/build/outputs/native-debug-symbols/release"
SYMBOL_ARCHIVE="$SCRIPT_DIR/build/rebel-citizens-v1-symbols.zip"
rm -f "$SYMBOL_ARCHIVE"
if [ -d "$SYMBOL_DIR" ]; then
    if [ -f "$SYMBOL_DIR/native-debug-symbols.zip" ]; then
        cp "$SYMBOL_DIR/native-debug-symbols.zip" "$SYMBOL_ARCHIVE"
    else
        (
            cd "$SYMBOL_DIR"
            zip -qr "$SYMBOL_ARCHIVE" .
        )
    fi
else
    UNSTRIPPED_SO="$(find "$SCRIPT_DIR/app/build/intermediates/cxx/Release" \
        -path '*/obj/arm64-v8a/librebel_citizens.so' -print -quit)"
    if [ -z "$UNSTRIPPED_SO" ]; then
        echo "Unable to locate unstripped librebel_citizens.so" >&2
        exit 1
    fi
    zip -qj "$SYMBOL_ARCHIVE" "$UNSTRIPPED_SO"
fi
echo "Built and verified APK at: $SIGNED_APK"
echo "Native debug symbols: $SYMBOL_ARCHIVE"
