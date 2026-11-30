# Restore the v1.0.3 gameplay baseline

Type: task
Status: resolved

Implement the Rebel Citizens package identity, STAGE/LOCAL tracking,
standing calibration, aim-pose weapon alignment, holographic laser, expanded
combat hitbox, sub-stepped solid collision, and backpack-free operators.

## Acceptance criteria

- Public host seams verify calibration, muzzle alignment, hitbox bounds,
  collision response, and backpack defaults.
- OpenXR action and reference-space setup uses the corresponding runtime APIs.

## Comments

## Answer

Implemented and host-tested the Rebel Citizens identity, STAGE/LOCAL reference
space, standing recalibration, OpenXR aim poses, muzzle/laser alignment,
competitive hitbox, sub-stepped solid collision, backpack-free operators, and
live WEUR multiplayer state synchronization.
