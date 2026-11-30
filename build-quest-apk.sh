#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export ANDROID_HOME="${ANDROID_HOME:-/opt/android-sdk}"
export ANDROID_NDK_HOME="${ANDROID_NDK_HOME:-$ANDROID_HOME/ndk/26.3.11579264}"
GRADLE_BIN="${GRADLE_BIN:-/opt/gradle/gradle-8.7/bin/gradle}"
ZIPALIGN_BIN="$ANDROID_HOME/build-tools/34.0.0/zipalign"
APKSIGNER_BIN="$ANDROID_HOME/build-tools/34.0.0/apksigner"
AAPT_BIN="$ANDROID_HOME/build-tools/34.0.0/aapt"
AAPT2_BIN="$ANDROID_HOME/build-tools/34.0.0/aapt2"
APPLICATION_ID="com.rebelcitizens.vr"

cd "$SCRIPT_DIR"

echo "[1/5] Running Rebel Citizens C++20 Host Verification Suite..."
mkdir -p build-host
CC="${CC:-gcc}" CXX="${CXX:-g++}" cmake -S app/src/main/cpp -B build-host -GNinja
cmake --build build-host
./build-host/rebel_citizens_tests

echo "[2/5] Linting and building arm64-v8a Android OpenXR Release APK..."
"$GRADLE_BIN" \
    :app:lintRelease \
    assembleRelease \
    --no-daemon

UNSIGNED_APK="$SCRIPT_DIR/app/build/outputs/apk/release/app-release-unsigned.apk"
ALIGNED_APK="/tmp/rebel-citizens-v1-0-5-aligned.apk"
SIGNED_APK="${1:-$SCRIPT_DIR/build/rebel-citizens-v1-0-5.apk}"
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

echo "[3/5] Page-aligning unsigned APK (zipalign -p 4; must precede apksigner v2/v3)..."
rm -f "$ALIGNED_APK" "$SIGNED_APK"
"$ZIPALIGN_BIN" -f -p 4 "$UNSIGNED_APK" "$ALIGNED_APK"

echo "[4/5] Signing APK (apksigner v2 + v3 only; no v1 JAR signatures) and verifying..."
"$APKSIGNER_BIN" sign \
    --ks "$KEYSTORE" \
    --ks-key-alias "$KEY_ALIAS" \
    --ks-pass env:RC_KEYSTORE_PASSWORD \
    --key-pass env:RC_KEYSTORE_PASSWORD \
    --min-sdk-version 29 \
    --v1-signing-enabled false \
    --v2-signing-enabled true \
    --v3-signing-enabled true \
    --out "$SIGNED_APK" \
    "$ALIGNED_APK"

"$ZIPALIGN_BIN" -c -p 4 "$SIGNED_APK"
SIGNATURE_REPORT="$("$APKSIGNER_BIN" verify \
    --min-sdk-version 29 \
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

AAPT_BADGING="$("$AAPT_BIN" dump badging "$SIGNED_APK")"
AAPT2_BADGING="$("$AAPT2_BIN" dump badging "$SIGNED_APK")"
AAPT2_XMLTREE="$("$AAPT2_BIN" dump xmltree --file AndroidManifest.xml "$SIGNED_APK")"
printf '%s\n' "$AAPT2_BADGING"
for BADGING in "$AAPT_BADGING" "$AAPT2_BADGING"; do
    printf '%s\n' "$BADGING" | grep -Fq \
        "package: name='$APPLICATION_ID' versionCode='105' versionName='1.0.5'"
    printf '%s\n' "$BADGING" | grep -Fq "sdkVersion:'29'"
    printf '%s\n' "$BADGING" | grep -Fq "targetSdkVersion:'34'"
    printf '%s\n' "$BADGING" | grep -Fq "native-code: 'arm64-v8a'"
    printf '%s\n' "$BADGING" | grep -Fq \
        "uses-feature-not-required: name='android.hardware.faketouch'"
    printf '%s\n' "$BADGING" | grep -Fq \
        "uses-feature-not-required: name='android.hardware.touchscreen'"
done
printf '%s\n' "$AAPT2_XMLTREE" |
    grep -Fq "android:extractNativeLibs(0x010104ea)=true"
if printf '%s\n' "$AAPT2_XMLTREE" |
    grep -Fq "android:debuggable(0x0101000f)=true"; then
    echo "Release APK must not be debuggable." >&2
    exit 1
fi
"$AAPT_BIN" dump xmltree "$SIGNED_APK" AndroidManifest.xml >/dev/null
"$AAPT_BIN" list -v "$SIGNED_APK" >/dev/null
unzip -t "$SIGNED_APK" >/dev/null

python3 - "$SIGNED_APK" <<'PY'
import struct
import sys
import zipfile
from pathlib import Path, PurePosixPath

apk = Path(sys.argv[1])
raw = apk.read_bytes()
eocd_offset = raw.rfind(b"PK\x05\x06", max(0, len(raw) - 65_557))
if eocd_offset < 0:
    raise SystemExit("APK has no standard ZIP end-of-central-directory record")

(
    _signature,
    disk_number,
    central_directory_disk,
    disk_entries,
    total_entries,
    central_directory_size,
    central_directory_offset,
    comment_length,
) = struct.unpack_from("<4s4H2LH", raw, eocd_offset)
if eocd_offset + 22 + comment_length != len(raw):
    raise SystemExit("APK has trailing or truncated ZIP data")
if raw[max(0, eocd_offset - 20):eocd_offset - 16] == b"PK\x06\x07":
    raise SystemExit("ZIP64 APKs are not accepted by the Quest release pipeline")
if (
    disk_number != 0
    or central_directory_disk != 0
    or disk_entries != total_entries
    or disk_entries == 0xFFFF
    or central_directory_size == 0xFFFFFFFF
    or central_directory_offset == 0xFFFFFFFF
):
    raise SystemExit("APK uses unsupported split or ZIP64 directory metadata")

with apk.open("rb") as source, zipfile.ZipFile(apk) as archive:
    for entry in archive.infolist():
        path = PurePosixPath(entry.filename)
        if path.is_absolute() or ".." in path.parts:
            raise SystemExit(f"Unsafe APK entry path: {entry.filename}")
        if entry.flag_bits & 0x08:
            raise SystemExit(f"APK entry uses a data descriptor: {entry.filename}")

        source.seek(entry.header_offset)
        local_header = source.read(30)
        if len(local_header) != 30 or local_header[:4] != b"PK\x03\x04":
            raise SystemExit(f"Invalid local ZIP header: {entry.filename}")
        name_length, extra_length = struct.unpack_from("<HH", local_header, 26)
        if extra_length > 4096:
            raise SystemExit(
                f"Excessive local-header padding ({extra_length} bytes): "
                f"{entry.filename}"
            )
        data_offset = entry.header_offset + 30 + name_length + extra_length
        if entry.filename.startswith("lib/arm64-v8a/") and entry.filename.endswith(".so"):
            if entry.compress_type != zipfile.ZIP_DEFLATED:
                raise SystemExit(f"Native library is not compressed: {entry.filename}")
PY

echo "[5/5] Archiving full native debug symbols..."
SYMBOL_DIR="$SCRIPT_DIR/app/build/outputs/native-debug-symbols/release"
SYMBOL_ARCHIVE="$SCRIPT_DIR/build/rebel-citizens-v1-0-5-symbols.zip"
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
echo "Release certificate SHA-256: $ACTUAL_CERT_SHA256"
sha256sum "$SIGNED_APK" | awk '{ print "APK SHA-256:", $1 }'

STORE_RELEASE_APK="$PROJECT_STORE/docs/rebel-citizens-v1-0-5.apk"
STORE_SYMBOLS="$PROJECT_STORE/docs/rebel-citizens-v1-0-5-symbols.zip"
if [ "${RC_PUBLISH_TO_PROJECT_STORE:-1}" = 1 ]; then
    cp -f "$SIGNED_APK" "$STORE_RELEASE_APK"
    cp -f "$SYMBOL_ARCHIVE" "$STORE_SYMBOLS"
    echo "Published to Project Store:"
    echo "  $STORE_RELEASE_APK"
    echo "  $STORE_SYMBOLS"
fi
