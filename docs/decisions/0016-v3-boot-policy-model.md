# 0016 — Evaluate owner-signed releases and trial boot offline

Status: proposed, 2026-12-16. No amendment of accepted ADRs. This proposal
authorizes no device operation and selects no permanent installation method.

## Problem

The [audit](../installation/independent-boot-audit-v3.md) found no public
owner handoff. A future independently prepared unit still needs a first
stage that survives reset and can recover without a working application.
The [host model](../../tools/boot_model/README.md) starts *after* hypothetical
owner provisioning. It cannot perform that transition.

## Memory evidence and alternatives

DOC, [board record](../hardware/lunii-v3/hardware.md) and
[ST DS12536](https://www.st.com/resource/en/datasheet/stm32f730z8.pdf).
The internal 64 KiB would have to hold startup, a verifier, trust data,
recovery and any required configuration. No fit claim until linked with
the actual libraries and a measured stack. Existing device-specific
storage is unavailable for experiments under the current phase.

DOC-D, raw R3 files from audit §6. To reproduce the vector comparison,
decode the first 480 bytes per image as 120 little-endian words. Separate
the initial stack pointer, count nonzero vectors and compare distinct
targets with their Thumb bit excluded. Each initial stack is 0x20040000.
Each sample has 94 nonzero handler entries, all odd. BL 3.0 has 14
distinct targets, and all three applications have 24. Both 3.1.2 images
and 3.1.3 point into the primary QSPI window even though the backup
occupies the second half of storage. This agrees with copy and reset.
It gives no assurance that one binary can execute at both slot bases.

The existing [RAM size check](../architecture/memory-budget.md) is a
scale reference. GNU Arm 14.3.rel1 readelf -lW on the local default
sizecheck ELF gives two LOAD file sizes 0x754 and 0xB5CC (48,416 bytes
combined) and memory extents 39,104 in DTCM and 170,464 in SRAM1.
SRAM2 has no LOAD in that build. The gaps, BSS and stacks matter for
execution. File sizes alone understate RAM and omit future services.
This ELF is measurement-only and must never be loaded.

| Candidate | Space and execution | Failure and decision criterion |
|---|---|---|
| Two direct XIP slots | For 2 MiB and two independent 4 KiB metadata areas, each slot is 1,044,480 bytes. Subtract 112 model header and signature bytes for 1,044,368 bytes of logical payload. | Prefer for simulation because staging leaves the confirmed image intact. Requires two linked variants or proven relocation, valid vector alignment and verified QSPI mapping. |
| Fixed XIP base with staged copy | A staging area as large as the live image still consumes about half the flash. | Simplifies linking but interrupted copies require a resumable journal and a separate good copy to retain rollback. |
| One XIP image plus recovery on SD | Almost 2 MiB less metadata if recovery logic fits internally. | Reconsider if a complete app exceeds the slot. Corrupt or missing SD must lead to a bounded recovery state. No autonomous rollback without a trusted old image. |
| RAM execution | Entire code and working set share 256 KiB. No persistent first stage in current builds. | Keep for current diagnostics. Loading a new app from removable media would still need trusted startup and verification. |

Assuming an example 512-byte vector boundary and a reserved aligned
prefix, physical payload would fall to 1,043,968 bytes per slot.
The 112-byte model prefix is not an executable vector layout. A release
must fit both linked variants, alignment, erase geometry and measured
growth. Re-evaluate the choice if either build exceeds that bound.
The current file-backed bytes are only about 4.6% of that estimate.
No fixed QSPI partition is adopted.

## Proposed separation of duties

1. A minimal independent first stage initializes a conservative clock,
   checks reset cause and supply readiness, and brings up only essential
   storage. It owns validation, bounded boot attempts and recovery.
   A failed verifier or unavailable media never transfers control.
2. Keep the owner signing key offline. Provision only a verification
   anchor via an authorized process. Keep a separately protected owner
   recovery credential. Rotation would require authenticated continuity,
   a tested recovery path and explicit owner approval. Losing the private
   key affects future releases. Losing the trusted verification anchor
   affects boot. Neither key enrollment nor rotation is implemented.
3. Authenticate the exact release, format, ABI, hardware profile, slot,
   length and payload digest at staging and on reset. Use independent
   signature verification and bounds checks. Unknown boards stop.
   Confidentiality is a separate choice. No device secrets are needed
   for this model. CRC detects accidental metadata corruption only.
4. Stage while executing entirely from internal memory or SRAM where
   required. Assume no read-while-write on the same QSPI chip. Interrupt
   handlers, constants and verification code must also be available.
   Validate the read-back before marking a candidate pending.
5. Persist the attempt before transferring control. A watchdog reset or
   power loss before explicit health confirmation returns to the last
   confirmed image. The real application must prove basic scheduling,
   memory and storage health before confirmation. Bound every wait and
   measure startup latency before selecting a watchdog timeout. A hardware
   watchdog is not simulated by elapsed time here.
6. If neither metadata nor a confirmed image is trustworthy, remain in
   recovery. A future independent recovery path must accept only verified
   owner releases and require a human for destructive steps. No automatic
   erase, fallback to arbitrary images or change of protection is in scope.

The monotonic version check controls normal updates. Restoring a working
confirmed slot after a failed trial is intentional. Replaying all storage,
revoking compromised credentials, recovering from a corrupt confirmed
image or a repeatedly crashing confirmed application, and physically
independent erase domains require further design. An invalid confirmed
image currently selects recovery even if another image is signed.

## Validation before acceptance

The executable model and fault matrix are in [tools/boot_model](../../tools/boot_model/README.md).
Keep this proposal open until exact board capacity, sector independence,
vector relocation, watchdog mode, brownout behavior, stack bounds,
internal loader fit and a supported first provisioning and recovery method
are verified. Physical interruption tests require a separately reviewed
procedure and explicit consent. No milestone is completed by simulation.
