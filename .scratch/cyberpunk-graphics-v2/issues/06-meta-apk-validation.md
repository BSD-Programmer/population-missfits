# Repair Meta Horizon Store APK validation

Type: task
Status: resolved

Diagnose the rejected v1.0.4 and v1.0.5 APKs against commit `97b825d` and Meta's
Quest packaging rules. Produce v1.0.5 with the existing Rebel Citizens Meta App
package ID, compliant manifest flags, deterministic signing identity checks,
legacy-compatible native packaging, and automated post-signing validation.

## Acceptance criteria

- APK reports package `com.rebelcitizens.vr`, version code `105`, version name
  `1.0.5`, minimum SDK 29, and target SDK 32.
- Release manifest has required head-tracking, VR category, supported-device,
  activity export, recents, resize, hand-tracking, and native-loading settings.
- Native libraries use the accepted pipeline's compressed legacy packaging and
  are extracted during installation without excessive local-header padding.
- Build fails if the release keystore is absent or the certificate fingerprint
  differs from the expected persistent signing identity.
- Both legacy `aapt` and `aapt2` parse the final APK; ZIP64, data descriptors,
  unsafe paths, split archives, and malformed local headers are rejected.

## Comments

## Answer

The Project Store copy was complete and uncorrupted: `file`, `unzip`, `aapt`,
`aapt2`, `zipinfo`, and `apksigner` all parsed it after `sync`. The rejected
v1.0.5 APK instead used Android 15's 16 KiB alignment mode, producing up to
13,620 bytes of local-header padding. The accepted Quest pipeline used Android
12L-compatible 4 KiB alignment. v1.0.4 used 4 KiB alignment but targeted SDK 34
and lacked required Meta activity flags.

Built `rebel-citizens-v1-0-5.apk` exclusively as `com.rebelcitizens.vr`,
105 / 1.0.5, min SDK 29 and target SDK 32. The final manifest, v1/v2/v3
signatures, compressed native libraries, standard non-ZIP64 directory, and both
Android asset parsers pass automated checks. Population Misfits artifacts and
build paths were removed.
