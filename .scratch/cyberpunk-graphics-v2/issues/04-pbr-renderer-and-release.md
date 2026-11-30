# Implement the PBR renderer and release build

Type: task
Status: resolved
Blocked by: 02, 03

Implement the GLES 3.2 PBR/shadow/HDR post-processing pipeline, restore the
Cloudflare Worker source and backend endpoint, run all tests, and produce a
signed v1.0.4 APK plus native debug symbols.

## Acceptance criteria

- Renderer shader contract is host-testable and contains the required PBR,
  shadow, IBL, bloom, and ACES stages.
- Worker source passes syntax validation and its health contract is tested.
- APK is zipaligned, v1/v2/v3 signed, and reports version 104 / 1.0.4.

## Comments

## Answer

Implemented the GLES 3.2 Cook-Torrance pipeline, 2048-square PCF shadows,
split-sum IBL, HDR bloom, ACES tonemapping, and 4x MSAA resolve path. Restored
and validated the Cloudflare Worker, built the signed 104/1.0.4 APK, and
archived full native symbols.
