# Repair Meta Horizon Store APK validation

Type: task
Status: resolved

Diagnose the rejected v1.0.4 APK against commit `65ba863` and Meta's current
immersive-app packaging rules. Produce v1.0.5 with the existing Meta App
package ID, compliant manifest flags, deterministic signing identity checks,
uncompressed page-aligned native libraries, and automated post-signing
validation.

## Acceptance criteria

- Primary APK reports package `com.rebelcitizens.vr`; compatibility APK reports
  `com.populationmisfits.vr`. Both report version code `105`, version name
  `1.0.5`, minimum SDK 29, and target SDK 32.
- Release manifest has required head-tracking, VR category, supported-device,
  activity export, recents, resize, hand-tracking, and native-loading settings.
- Native libraries are stored uncompressed and pass 16 KiB zip page alignment.
- Build fails if the release keystore is absent or the certificate fingerprint
  differs from the expected persistent signing identity.
- Exact v1.0.0 certificate continuity is reported honestly.

## Comments

## Answer

The Rebel Citizens Meta App created during v1.0.1–v1.0.3 uses package
`com.rebelcitizens.vr`, so that remains the primary release identity. The older
v1.0.0 Population Misfits app used `com.populationmisfits.vr` and an ephemeral
key that was not preserved in Git.

Built and verified both v1.0.5 package variants at 105 / 1.0.5, min SDK 29 and
target SDK 32. Both final manifests, v1/v2/v3 signatures, uncompressed native
libraries, and 16 KiB page alignment pass automated checks. The build defaults
to Rebel Citizens, allows only the two known package IDs, and refuses to replace
a missing or unexpected release key.
