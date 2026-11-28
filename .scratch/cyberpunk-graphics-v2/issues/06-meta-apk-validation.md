# Repair Meta Horizon Store APK validation

Type: task
Status: claimed

Diagnose the rejected v1.0.4 and v1.0.5 APKs against commit `97b825d` and Meta's
Quest packaging rules. Produce v1.0.5 with the existing Rebel Citizens Meta App
package ID, compliant manifest flags, deterministic signing identity checks,
legacy-compatible native packaging, and automated post-signing validation.

## Acceptance criteria

- APK reports package `com.rebelcitizens.vr`, version code `105`, version name
  `1.0.5`, minimum SDK 29, and target SDK 34.
- Release manifest has required head-tracking, VR category, supported-device,
  activity export, recents, resize, hand-tracking, and native-loading settings.
- Native libraries use the accepted pipeline's compressed legacy packaging and
  are extracted during installation without excessive local-header padding.
- APK is signed with the same certificate as the accepted v1.0.1–v1.0.3 build.
- Both legacy `aapt` and `aapt2` parse the final APK; ZIP64, data descriptors,
  unsafe paths, split archives, and malformed local headers are rejected.

## Comments

## Answer

The Project Store copy is complete and uncorrupted: `file`, `unzip`, `aapt`,
`aapt2`, `apkanalyzer`, `zipinfo`, and `apksigner` all parse it after `sync`.
The 16 KiB padding hypothesis is disproven; removing it did not change Meta's
error.

Meta's current manifest specification requires target SDK 34 for apps created
on or after March 1, 2026, explicit release debuggability, required Quest
metadata, and no unsupported required hardware. The source now targets 34,
sets `debuggable=false`, and marks touchscreen/faketouch optional.

The confirmed blocking cause is signing continuity. Meta requires every update
to use the same certificate. The available RSA-4096 certificate became valid on
November 26 after the reboot that lost v1.0.1–v1.0.3, so it cannot be that
accepted build's signing identity. The original key is not in the Project or
user stores; the project audit points to the user's Windows archive. A valid
update requires that original keystore or a Meta signing-key reset.
