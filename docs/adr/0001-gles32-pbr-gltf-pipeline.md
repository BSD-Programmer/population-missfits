# ADR-0001: GLES 3.2 PBR and glTF asset pipeline

Status: Accepted

## Context

Rebel Citizens targets standalone Meta Quest hardware. The original renderer
rebuilt untextured procedural meshes every frame and used a GLES 3.0
directional-light shader. The v1.0.4 district and operators need richer
materials without making gameplay depend on remote content.

## Decision

- Use a GLES `#version 320 es` forward Cook-Torrance metallic-roughness path.
- Keep one authoritative CPU `MeshData` contract for procedural gameplay
  geometry, while loading static glTF 2.0 binary meshes into immutable GPU
  buffers.
- Parse bounded `.glb` containers locally and reject unsupported or malformed
  accessors instead of partially loading them.
- Package approved meshes under Android assets. No model or texture is fetched
  while the game is running.
- Keep operator visuals separate from the standard combatant hitbox.
- Use one 2048-square directional shadow map per frame, analytical contact AO,
  split-sum IBL, a four-sample MSAA HDR target when supported, Dual-Kawase
  bloom, and ACES tonemapping.
- Fall back to direct LDR rendering and single-sample swapchains when the
  required mobile extensions or sample count are unavailable.

## Consequences

- Device startup has deterministic asset validation and GPU upload work.
- Visual assets must meet explicit triangle and texture budgets before release.
- Host tests can validate GLB parsing, gameplay contracts, map semantics, and
  shader source contracts; an actual Quest remains required for final GPU and
  headset verification.
