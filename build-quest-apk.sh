#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export ANDROID_HOME="${ANDROID_HOME:-/opt/android-sdk}"
export ANDROID_NDK_HOME="${ANDROID_NDK_HOME:-$ANDROID_HOME/ndk/26.3.11579264}"
GRADLE_BIN="${GRADLE_BIN:-/opt/gradle/gradle-8.7/bin/gradle}"
ZIPALIGN_BIN="$ANDROID_HOME/build-tools/35.0.0/zipalign"
APKSIGNER_BIN="$ANDROID_HOME/build-tools/34.0.0/apksigner"
AAPT2_BIN="$ANDROID_HOME/build-tools/34.0.0/aapt2"
APPLICATION_ID="${RC_APPLICATION_ID:-com.rebelcitizens.vr}"

case "$APPLICATION_ID" in
    com.rebelcitizens.vr|com.populationmisfits.vr) ;;
    *)
        echo "Unsupported release application ID: $APPLICATION_ID" >&2
        exit 1
        ;;
esac

cd "$SCRIPT_DIR"

echo "[1/5] Running Rebel Citizens C++20 Host Verification Suite..."
mkdir -p build-host
CC="${CC:-gcc}" CXX="${CXX:-g++}" cmake -S app/src/main/cpp -B build-host -GNinja
cmake --build build-host
./build-host/rebel_citizens_tests

echo "[2/5] Linting and building arm64-v8a Android OpenXR Release APK..."
"$GRADLE_BIN" \
    -PrcApplicationId="$APPLICATION_ID" \
    :app:lintRelease \
    assembleRelease \
    --no-daemon

UNSIGNED_APK="$SCRIPT_DIR/app/build/outputs/apk/release/app-release-unsigned.apk"
ALIGNED_APK="/tmp/rebel-citizens-v105-${APPLICATION_ID//./-}-aligned.apk"
SIGNED_APK="${1:-$SCRIPT_DIR/build/rebel-citizens-v1.apk}"
PROJECT_STORE="/cursor/stores/bc-0427ec80-c89d-45d4-812d-444fc1e94740"
KEYSTORE="${RC_KEYSTORE:-$PROJECT_STORE/internal/rebel-citizens-release.keystore}"
KEYSTORE_PASSWORD_FILE="${RC_KEYSTORE_PASSWORD_FILE:-$PROJECT_STORE/internal/rebel-citizens-release-keystore-password.txt}"
KEY_ALIAS="${RC_KEY_ALIAS:-rebel_citizens}"
EXPECTED_CERT_SHA256="${RC_EXPECTED_CERT_SHA256:-32f626ce3916c5b6aa9631f07c4f6fd0e1b3473a9e6f78ec918d18f8ee78d206}"

mkdir -p "$(dirname "$SIGNED_APK")"

if [ -z "${RC_KEYSTORE_PASSWORD:-}" ]; then
    [ -f "$KEYSTORE_PASSWORD_FILE" ] || {
        echo "Release keystore password file is missing: $KEYSTORE_PASSWORD_FILE" >&2
        exit 1
    }
    export RC_KEYSTORE_PASSWORD
    RC_KEYSTORE_PASSWORD="$(tr -d '\r\n' < "$KEYSTORE_PASSWORD_FILE")"
fi

[ -f "$KEYSTORE" ] || {
    echo "Release keystore is missing: $KEYSTORE" >&2
    echo "Refusing to generate a replacement signing identity." >&2
    exit 1
}

echo "[3/5] Running zipalign (4-byte and 16 KiB native page alignment)..."
rm -f "$ALIGNED_APK" "$SIGNED_APK"
"$ZIPALIGN_BIN" -f -P 16 4 "$UNSIGNED_APK" "$ALIGNED_APK"

echo "[4/5] Signing APK (v1 + v2 + v3 schemes) and verifying..."
"$APKSIGNER_BIN" sign \
    --ks "$KEYSTORE" \
    --ks-key-alias "$KEY_ALIAS" \
    --ks-pass env:RC_KEYSTORE_PASSWORD \
    --key-pass env:RC_KEYSTORE_PASSWORD \
    --min-sdk-version 29 \
    --v1-signing-enabled true \
    --v2-signing-enabled true \
    --v3-signing-enabled true \
    --out "$SIGNED_APK" \
    "$ALIGNED_APK"

"$ZIPALIGN_BIN" -c -P 16 -v 4 "$SIGNED_APK"
SIGNATURE_REPORT="$("$APKSIGNER_BIN" verify \
    --min-sdk-version 21 \
    --verbose \
    --print-certs \
    "$SIGNED_APK")"
printf '%s\n' "$SIGNATURE_REPORT"
ACTUAL_CERT_SHA256="$(printf '%s\n' "$SIGNATURE_REPORT" |
    awk -F': ' '/Signer #1 certificate SHA-256 digest:/ { print $2; exit }')"
[ "$ACTUAL_CERT_SHA256" = "$EXPECTED_CERT_SHA256" ] || {
    echo "Unexpected release certificate: $ACTUAL_CERT_SHA256" >&2
    echo "Expected release certificate:   $EXPECTED_CERT_SHA256" >&2
    exit 1
}

BADGING="$("$AAPT2_BIN" dump badging "$SIGNED_APK")"
printf '%s\n' "$BADGING"
printf '%s\n' "$BADGING" | grep -Fq \
    "package: name='$APPLICATION_ID' versionCode='105' versionName='1.0.5'"
printf '%s\n' "$BADGING" | grep -Fq "sdkVersion:'29'"
printf '%s\n' "$BADGING" | grep -Fq "targetSdkVersion:'32'"
printf '%s\n' "$BADGING" | grep -Fq "native-code: 'arm64-v8a'"

if unzip -lv "$SIGNED_APK" |
    awk '$8 ~ /^lib\/arm64-v8a\/.*\.so$/ && $2 != "Stored" { bad = 1 }
         END { exit bad ? 0 : 1 }'; then
    echo "Native libraries must be stored uncompressed for direct loading." >&2
    exit 1
fi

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
