# Rebel Citizens v1.0.5

Rebel Citizens is a native `arm64-v8a` OpenXR 1.1 / OpenGL ES 3.2 arena
combat game for Meta Quest 2, Quest Pro, Quest 3, and Quest 3S.

## v1.0.5 highlights

- A realistic multi-story cyberpunk street district with solid buildings,
  climbable fire escapes, skybridges, rooftop services, neon storefronts,
  wet asphalt, concrete barriers, and armored police cover.
- A GLES 3.2 Cook-Torrance metallic-roughness pipeline with directional PCF
  shadows, split-sum IBL, clearcoat, HDR emissive, four-sample MSAA,
  Dual-Kawase bloom, and ACES tonemapping.
- Four GLB-backed operator profiles and five GLB-backed firearms, loaded from
  APK assets with no runtime content download.
- Five tactical grenade types: frag, zone, sticky, smoke, and electrical/EMP.
- STAGE-first standing tracking, LOCAL calibration fallback, OpenXR aim-pose
  weapons, holographic laser and grenade trajectory, and solid movement
  collision.
- Free-for-all and squad arena modes, AI combatants, climbing, gliding,
  custom maps, and the Western Europe Cloudflare room service.

## Build and install

```bash
./build-quest-apk.sh
/opt/android-sdk/platform-tools/adb install -r build/rebel-citizens-v1.apk
```

The build script runs the C++ host verification suite before producing and
verifying the signed release APK and native debug-symbol archive.
