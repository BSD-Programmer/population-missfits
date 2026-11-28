# Repair Meta Horizon Store APK validation

Type: task
Status: resolved

Diagnose the rejected v1.0.4 APK against commit `65ba863` and Meta's current
immersive-app packaging rules. Produce v1.0.5 with the existing Meta App
package ID, compliant manifest flags, deterministic signing identity checks,
uncompressed page-aligned native libraries, and automated post-signing
validation.

## Acceptance criteria

- APK reports package `com.populationmisfits.vr`, version code `105`, version
  name `1.0.5`, minimum SDK 29, and target SDK 32.
- Release manifest has required head-tracking, VR category, supported-device,
  activity export, recents, resize, hand-tracking, and native-loading settings.
- Native libraries are stored uncompressed and pass 16 KiB zip page alignment.
- Build fails if the release keystore is absent or the certificate fingerprint
  differs from the expected persistent signing identity.
- Exact v1.0.0 certificate continuity is reported honestly.

## Comments

## Answer

The rejected v1.0.4 changed both the package ID and release certificate from
v1.0.0. Its source manifest also kept the activity in recents and omitted the
non-resizable activity declaration. Target SDK 34 was within Meta's current
immersive-app range and was not the hard rejection cause.

Built v1.0.5 as `com.populationmisfits.vr`, 105 / 1.0.5, min SDK 29 and target
SDK 32. The final manifest, v1/v2/v3 signatures, uncompressed native libraries,
and 16 KiB page alignment all pass automated checks. The build now refuses to
replace a missing or unexpected release key.

The original v1.0.0 build script generated `/tmp/misfits-release.keystore`
ephemerally and did not preserve it in Git. The available v1.0.4/v1.0.5
certificate therefore does not match v1.0.0. Updating the existing Meta App
still requires recovery of that original key, a Meta signing-key reset, or a
new Meta App ID.
