# Add glTF assets, operators, and firearms

Type: task
Status: resolved
Blocked by: 01

Add a bounded binary glTF 2.0 loader and package the approved local assets.
Create four operator profiles and five named firearm profiles, adding
procedural armor, visors, optics, and emissive details without changing the
competitive collider.

## Acceptance criteria

- Loader rejects malformed/truncated GLB files and parses mesh/material metadata
  from valid version 2 GLB containers.
- APK contains no restricted sample assets and needs no network access.
- Quest asset budgets are explicit and host-tested.

## Comments

## Answer

Implemented the bounded C++20 GLB 2.0 loader, packaged the approved operator,
firearm, and environment assets, added the four operator and five firearm
profiles, and excluded the restricted helmet and Ready Player Me sample.
Host tests validate every packaged GLB and the explicit Quest budgets.
