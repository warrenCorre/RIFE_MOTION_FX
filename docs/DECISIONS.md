# Decisions

Newest last. Do not rewrite history: supersede an entry with a new one.

## D-001: Resolve owns time, the plugin fills in frames

2027-01-01. Proposed; confirm at the Phase 1 gate.

A filter cannot change clip duration and the Retimer context appears unavailable. Resolve's speed tools already
provide duration, ramps and curves. Alternative: speed controls inside the plugin (kept as Mode 2), which leaves
the user to fix the clip's length by hand.

## D-002: Write our own plugin; do not fork rife-ofx

2027-01-01. Accepted.

It solves frame-rate conversion, and its calibration stops on repeated drawings, which is our main use case. Its
findings, and small MIT-licensed parts with attribution, remain useful.

## D-003: Run inference in a separate worker process

2027-01-01. Proposed; confirm with probe P10.

Protects Resolve from driver and engine crashes and returns memory on exit. Costs a small protocol. Alternative:
in-process, as rife-ofx does.

## D-004: ncnn with Vulkan, CPU as fallback

2027-01-01. Accepted.

Measured working on the target GPU with FP16. CUDA is not available on this hardware.

## D-005: rife-v4.6 is the reference model

2027-01-01. Proposed; the user must confirm it produced the results they liked.

It is the model in the user's CLI script, supports arbitrary timesteps, and was the fastest tested. rife-anime
is rejected for retiming: midpoint only, and about three times slower here.

## D-006: No dependency on Resolve scripting

2027-01-01. Accepted.

Blackmagic lists the Scripting API as Studio-only from 21.1, and the target is Free.

## D-007: Use the OpenFX kit installed with Resolve

2027-01-01. Accepted.

It matches the host version and includes Blackmagic's private properties. Phase 1 copies the needed BSD-licensed
files into `third_party/` so that a Resolve update cannot break the build.

## D-008: Do not copy Gyroflow code

2027-01-01. Accepted.

GPL-3.0. It is used only as evidence of host behaviour.

## D-009: Build with Visual Studio Build Tools 2022

2027-01-01. Accepted; the user approved the install.

MSVC v143 is widely used by the libraries we expect to need, such as ncnn. Only the compiler, Windows SDK and CMake
tools were selected. Alternative: the newer Visual Studio release, with less proven library support.

## D-010: Use the OpenFX kit in place; do not copy it

2027-01-01. Accepted. Supersedes the copying part of D-007.

This repository is public, and two kit headers (`ofxImageEffectExt.h`, `ofxParamExt.h`) carry no licence notice. CMake
reads the kit from the Resolve installation and warns if its date differs from the tested one. Cost: building needs
Resolve installed, and a Resolve update can change the kit.

## D-011: Test the built plugin in a small fake host

2027-01-01. Accepted.

`tests/mini_host.cpp` drives the real plugin file through load, describe, create, render and unload. It catches
crashes and wrong pixels quickly, and can later simulate repeated frames. It does not replace checks in Resolve.

## D-012: Read Resolve's raw arguments in our own entry point

2027-01-01. Accepted.

Resolve's source frame number and current page arrive only as raw action arguments, and the kit's C++ wrapper drops
them. The plugin factory returns its own entry point, which notes the arguments and calls the wrapper's. This needs no
change to the kit, and Phase 2 can use it to read the source frame.
