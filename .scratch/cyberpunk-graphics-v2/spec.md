# Rebel Citizens v1.0.4: Realistic Cyberpunk Urban Graphics

Status: ready-for-agent

## Goal

Ship a self-contained Meta Quest 3 OpenXR build of Rebel Citizens with the
v1.0.3 gameplay corrections restored and a Quest-budgeted realistic cyberpunk
visual pipeline.

## Acceptance criteria

- Android package is `com.rebelcitizens.vr`, display name is `Rebel Citizens`,
  native library is `librebel_citizens.so`, and the release reports version
  code `104` / version name `1.0.4`.
- OpenXR prefers a floor-origin `STAGE` reference space and falls back to
  `LOCAL`, with 1.68 m automatic eye-height calibration and A / A+X
  recalibration.
- The controller aim pose drives the muzzle, zero-spread first shot, and
  visible holographic laser. Combatant hit registration spans a 0.62 m radius
  and 1.97 m vertical range.
- Player and bot movement uses sub-stepped solid obstacle collision with a
  0.42 m player radius.
- Five tactical ordnance types support VR trajectory previews and throws:
  frag, zone, sticky, smoke, and electrical/EMP grenades. Their physics,
  damage, durations, AI visibility effects, and movement debuffs are
  deterministic and host-tested.
- Commercially distributable local `.glb` assets load from APK assets without
  a network dependency. Restricted sample files are excluded.
- The default map is a multi-story cyberpunk street district with solid
  buildings, fire escapes, skybridges, rooftop services, neon storefronts,
  Jersey barriers, and armored police cover.
- GLES 3.2 uses a Cook-Torrance metallic-roughness shader with GGX, Smith-GGX,
  Schlick Fresnel, normal/ORM inputs, clearcoat, HDR emissive, IBL, PCF shadow
  sampling, contact AO, bloom, ACES tonemapping, and a four-sample MSAA path.
- All host verification tests pass before the signed APK and native debug
  symbols are published.

## Constraints

- Preserve climbing, gliding, weapons, customs, standing calibration, aim pose,
  collision, and the live Cloudflare WEUR multiplayer endpoint.
- Keep the operator combat collider independent of visual meshes.
- Do not package `cyber_visor_helmet.glb` or
  `operator_urban_citizen.glb`.
- Do not modify the Project Store Cloudflare token file.
