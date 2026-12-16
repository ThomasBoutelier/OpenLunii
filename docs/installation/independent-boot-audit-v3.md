# Lunii V3 — independent boot and installation audit

16 December 2026 · OpenLunii `v3-install-feasibility` at `0d88a2e`, including
the local research notes available during review. Advisory report only.

## Decision

**Low feasibility for a closed, unmodified retail unit using existing public
interfaces.** Confidence is high for the archived images, moderate for the
product family and limited for the internals of 3.1.5. We have one observed
unit, three distinct signed payloads and one bootloader implementation.
There is no statistical basis for a percentage.

The strongest correction to the [first study](feasibility-study.md) concerns
**when an update is sought**. The archived loader branches on the STM32
Standby flag. A cable prerequisite remains unproven. This resolves part of
the apparent conflict with Wi-Fi delivery. It leaves the separate question
of **who may authorize code** unchanged. All three archived payloads verify
under the same public key, including recovery.

The best next question for Lunii is whether it would distribute a signed,
owner-initiated installer through its ordinary update channel. Such an
installer could accept owner-approved releases under a documented policy.
It would need a supported recovery path, explicit treatment of device data
and a compatibility policy for each board revision. This is a proposal,
with no evidence that Lunii offers it.

## Evidence and scope

[Status definitions](../hardware/README.md) apply throughout. DOC-D denotes
static findings from community archives, including the independent host
checks below. EXP refers exclusively to the project's recorded observations
on hardware. HYP denotes inference and INC marks unresolved questions.

- [OpenLunii](https://github.com/ThomasBoutelier/OpenLunii) — local main
  snapshot 2659239, migration history e9bdf34 and study commits ea7e1cf
  through 0d88a2e. [ADR index](../decisions/README.md), especially 0006,
  0009 and 0012–0015. The V2 boot and recovery decisions are historical.
- [V3 archive](https://github.com/o-daneel/Lunii_v3.RE/tree/3894015c1eb82818c9a9ff400b68729f27565ade)
  (R3) — v3_hw, ANALYSIS_v3, HARDWARE_v3, CIPHERING_v3 and README.
  Used existing local Ghidra exports of Lunii_v3_2023_12_10.gar under
  `references/_ghidra/out/v3`, plus independent Thumb disassembly of
  the exported boot block. Symbol names are analyst annotations.
  No fresh import or independent chain of custody for the original dumps.
- [Lunii.RE](https://github.com/o-daneel/Lunii.RE/tree/95ac487)
  (main, archive history e3bcc5d) is legacy context. CRC-based V2
  installation assumptions do not establish V3 acceptance.
  [Lunii.QT](https://github.com/o-daneel/Lunii.QT/blob/c8afe43/pkg/api/firmware.py)
  (main, history bb689df and 32aedfd, also compared story_lib_mgmt)
  saves the V3 response body directly. Its installed-version query uses
  a literal 3.1.2. That value cannot date the response or identify a
  connected device's version. No backend requests were made.
- [X1–X8](experiments-v3.md) and [board evidence](../hardware/lunii-v3/hardware.md)
  supply the physical observations. No device action during this review.
  Branches and revisions refer to local snapshots, without a freshness claim.

**Scope clarification proposed for future reviews.** The first study and
[installation index](README.md) exclude vulnerability research, specifically
parser abuse. [ADR 0015](../decisions/0015-permanent-rules-and-phase-restrictions.md)
allows firmware analysis and prohibits exploitation and cryptographic
bypass. Explicitly include independent verification of documented properties,
review of discrepancies and defensive risk assessment in the audit scope.
Keep device actions separate. No operational vulnerability discovery,
factory mode, TLS interception, secret collection or protection change was
performed. No ADR amendment is needed for the checks reported here.

## 1. Trust boundaries and boot states

| Region or component | Role and evidence |
|---|---|
| STM32F730x8 system memory | DOC, [ST DS12536 Rev 3 §3.13](https://www.st.com/resource/en/datasheet/stm32f730z8.pdf#page=25). BOOT and configured boot addresses select startup memory. ST documents a serial programming loader. Its use on this board is INC. |
| Internal flash 0x08000000–0x0800FFFF | DOC/DOC-D, R3 memory map and bootloader export. Loader starts at the base. R3 places per-unit data from 0x0800BE00. The loader contains the observed firmware verification anchor. No earlier authentication of this loader established. RDP 1 is community-reported, unmeasured on v3-a. It restricts debug access independently of application signature policy. |
| SRAM 0x20000000–0x2003FFFF | DOC, DS12536 and project RAM layout. Volatile execution target for development. No consumer loading interface established. |
| QSPI 0x90000000–0x900FFFFF | DOC-D, primary 1 MiB window, memory mapped for execution. |
| QSPI 0x90100000–0x901FFFFF | DOC-D, recovery source at flash offset 1 MiB. R3's first range table overlaps by one byte. The actual second verification call resolves the boundary. |
| SD via SDMMC2 | DOC-D, file staging and media. The loader reads an encrypted file and uses a plaintext intermediate. USB mass storage exposes a filesystem, with no demonstrated direct mapping of internal flash or QSPI. |
| ESP32 local SPI flash | DOC, R3 ESP boot log. Separate loader and application partitions, outside the STM32 image check described below. |

### State transitions reconstructed from the loader (DOC-D)

1. Normal startup enters the internal loader. Peripheral, power and storage
   checks precede update selection. Low battery can stop progress.
2. At the update decision, Standby flag set → clear flag and proceed to
   primary verification. Flag clear → call the SD update routine, then
   proceed to primary verification on return. A missing file leaves the
   installed image available. A rejected candidate does not itself select
   recovery.
3. For an accepted update the loader programs the primary area. The common
   primary check authenticates the stored image. On success it configures
   QSPI memory mapping and transfers control using the main vector table.
4. Primary authentication failure → authenticate the second slot with the
   same routine. A valid, appropriately sized backup is copied to primary,
   followed by reset and a fresh primary check. This explains why the backup
   export is linked for the primary address. There is no direct jump to
   the second slot in this path.
5. The double-failure and copy-error branches call the routine labelled
   HAL_enterSleep. An indefinite loop, USB rescue prompt or precise wake
   behaviour cannot be inferred from that name. R3 describes the recovered
   application as providing mass storage. Its live descriptors remain INC.

**Why the USB claim changes.** In bootloader.bin, main at 0x08007EF8,
the Thumb instructions at 0x0800815E–0x08008174 load the peripheral base
0x40007000, test bit 1 at offset 4 and either clear the flag via bit 3
at offset 0 or branch to the block calling FW_checkUpdate at 0x080082CA.
The [STM32F730 CMSIS header](../../firmware/third_party/cmsis_device_f7/Include/stm32f730xx.h)
identifies PWR_CSR1_SBF and PWR_CR1_CSBF. The earlier PA10 read conditions
a battery check. The board notes separately identify PB13 as USB presence.
FW_checkUpdate proceeds to SD mounting without an explicit cable test at
entry. Earlier power conditions and the application's choice of reset or
Standby may correlate with cable state. A Wi-Fi download followed by a
restart is plausible (HYP). Actual scheduling and the 3.1.5 loader are INC.

## 2. Cryptographic audit and independent checks

R3 reports AES-128-CBC for update confidentiality (DOC). The archived
update path calls the hardware decryptor before hashing (DOC-D). AES mode,
provisioning and per-device variation were not independently tested.
The signature authenticates plaintext. A transport receipt, decryption
success or a SHA-256 digest alone cannot authorize an image.

| Path in bootloader.bin | Bytes authenticated and decision (DOC-D) |
|---|---|
| FW_checkUpdate, 0x08007B38 | SHA-256 over decrypted bytes up to file length minus 64. Read the final 64 plaintext bytes as signature. Verify before primary erase. |
| FW_checkHash, 0x08007A18 | Derive the number of 4096-byte blocks from the image end field at relative 0x400. Include the block containing that position. Hash the entire prefix, including vectors, end field and block padding. Read the following 64 bytes as signature. |
| Recovery | Same stored-image calculation relative to the second slot. Copy the authenticated extent plus signature. Unused slot capacity lies outside that digest. |
| check_hash_signature, 0x0800792C | Shared reference to a public verification point, a 32-byte digest and the signature. The name “hash” in annotations understates the ECDSA operation. |

**Reproduction record, host only.** Python cryptography 46.0.5, P-256,
ECDSA with SHA-256. Use the public verification point referenced by the
archived verifier in memory only. Read each exported QSPI view in address
order, joining the two contiguous blocks for lunii1.bin. Interpret the
little-endian end word's low 24 bits as the relative position. Compute
the signed length as 4096 times one plus the integer quotient of that
position by 4096, i.e. `4096 * (1 + floor(position / 4096))`. Decode the
next two 32-byte big-endian integers as ECDSA r and s and DER-encode for
the independent library. Compare payloads byte for byte before counting.
No firmware, keys or signature values accompany this report.

| Export | Embedded version string | Signed bytes | Valid | One byte shorter | Include signature in message |
|---|---|---:|---|---|---|
| bootloader.bin, external view | 3.1.2 | 598016 | yes | rejected | rejected |
| lunii1.bin | 3.1.2 | 598016 | yes | rejected | rejected |
| lunii1_backup.bin | 3.1.2 | 598016 | yes | rejected | rejected |
| fa.bin.plain | 3.1.3 | 614400 | yes | rejected | rejected |

The first two payloads are identical. Backup differs despite equal size
and version text. The standalone plaintext file is 614464 bytes, so both
length calculations agree for that sample. Full-slot dumps do not give
the original update file lengths. The negative controls exercised only
the host library. No claim about malformed input handling on the MCU follows.

**Version caveat.** Local export notes label fa.bin.plain 3.1.2, whereas
the signed bytes contain 3.1.3. Treat the latter as a string, pending a
release manifest. The R3 README reports 3.1.4 work, but the Git diff from
b15eba8 to 3894015 changes only Markdown. No corresponding new archive
in that diff. X3 and X7 agree on 3.1.5 for v3-a. Neither that version
nor its loader was verified cryptographically here.

**Assurance limits and impact.** Different length sources create a
compatibility requirement for the packaging process. A disagreement could
lead to rejection or recovery. None was shown on the standalone sample.
Recovery depends on a working primary write and reset, so storage failure
can prevent restoration even with a valid backup. A common verification
point establishes shared trust for these samples. Key rotation, revocation,
version floors and role separation on current devices remain INC. A signed
older image can be authentic without being current. No downgrade experiment
or confirmed security vulnerability is reported.

## 3. Two processors, two update decisions

DOC/DOC-D, R3 HARDWARE_v3 UART log, board evidence and fa.bin.plain.
The STM32 owns the SD filesystem and QSPI boot decision. SDMMC1 carries
SDIO traffic to the ESP32-MINI-1. UART8 is documented as a console.
The main export includes a SoftAP configuration function at 0x90024864,
an ESP receive queue, send mutex, HTTP-related logging and parsing of
CIPDOMAIN responses. Main and backup contain CWSTATE and CIPSTATE strings.
These support AT-style networking. Strings alone establish neither a
reachable command set nor the exact ESP-AT build. Bluetooth capability of
the module does not establish a BLE maintenance service.

The published 4 MiB ESP boot trace identifies an ESP-IDF v5.0-beta1-derived
second stage, otadata (8 KiB), at_customize (896 KiB) and two 1536 KiB app
slots. That boot selected ota_0. The table shows no separate factory app.
[Espressif's OTA model](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/system/ota.html)
uses selection metadata and can optionally require application confirmation
for rollback. The log establishes partition capacity only. OTA service,
image authentication, rollback configuration, Secure Boot, flash encryption,
download policy and eFuse state on v3-a are INC.

**Consequence.** A radio could deliver a vendor-authorized STM32 package.
An ESP application update selects code for the ESP. Full-system maintenance
would additionally require a supported STM32 receiver, authority to replace
the intended regions, compatibility ordering and recovery if either side
fails. No such cross-processor contract was found. The SDIO relationship
alone supplies no evidence of STM32 programming authority.

## 4. External evidence and strategy matrix

EXP, X1–X8 on 3.1.5. One high-speed configuration, interface 0 alternate 0,
MSC/SCSI/Bulk-Only (08/06/50), control EP0 64 bytes, bulk IN 0x81 and OUT
0x01 at 512 bytes. The entire 32-byte configuration is accounted for by
9 + 9 + 7 + 7 descriptor bytes. There is no space for an additional declared
interface in that configuration. This says nothing about another boot state
or BOS. X5 observed charging only. X6 observed enumeration after application
screens, once about 14 seconds after switch-on. Polling can miss brief
states. X8 read resets make bulk inventories unreliable and do not establish
a maintenance mode. X5–X6 supersede the original observation limits.

**ST qualification.** [AN2606](https://www.st.com/resource/en/application_note/cd00167594-stm32-microcontroller-system-memory-boot-mode-stmicroelectronics.pdf)
lists specific F722/723/732/733 parts under F72xxx/73xxx in the edition
reviewed. The F730x8 datasheet confirms system memory boot but does not
specify USB DFU in §3.13. Do not infer the available ROM protocols, board
routing or external boot selection from the family heading. Each needs
separate evidence. The [revised study](feasibility-study.md) cites official firmware
reinstallation as one effect of factory reset. It supplies no evidence of a change in trust.

| Strategy | Closed case | Required evidence or authority | Assessment and risk |
|---|---|---|---|
| USB/SD or Wi-Fi delivery | yes | Vendor-authorized STM32 package | Good transport candidate, fails independent signing requirement today |
| Official recovery or older signed release | conditional | Supported recovery entry and accepted version | Restores vendor code only in evidence. Risk of losing working installation |
| ESP OTA | INC | Enabled service plus authorized STM32 maintenance contract | No demonstrated full-system path. Version mismatch risk |
| ST system loader | INC | Exact part support, accessible board routing and documented entry | No external procedure established. Potential permanent loss of internal data |
| Lunii signs each release | plausible | Vendor review, distribution and version support | Technically compatible in principle, continuing dependency |
| Vendor-signed owner installer | plausible | Explicit delegation, consent, recovery and update policy | Preferred research proposal. Availability unknown |
| Vendor-supported erase and reprovision | INC | Documented closed-case handoff and working replacement loader | Meets loss tolerance only with explicit consent. No procedure found |
| SWD RAM / internal replacement | no | Open device and development equipment | Separate development work. RAM execution unconfirmed here. RDP regression destroys internal contents under ADR 0015 |

### Transferable comparisons (DOC, project sources)

- [Rockbox on Sansa AMS](https://github.com/Rockbox/rockbox/blob/master/manual/getting_started/sansaAMS_install.tex)
  uses a model-specific installer with original firmware. Reuse its explicit
  compatibility checks and recovery documentation. Modifying a signed V3
  payload changes the authenticated message.
- [MicroPython pyboard](https://docs.micropython.org/en/latest/pyboard/general.html)
  documents DFU for its STM32 board. The relevant requirement is a documented
  board-level entry and transport. A common MCU vendor is insufficient.
- [ESPHome OTA](https://esphome.io/components/ota/esphome/)
  provides recovery through software already deployed on the device.
  This is a useful design precedent for a future authorized installer.
  An OTA slot table alone does not provide that initial installation.

## 5. Hypotheses, tests and decision criteria

Confidence rates the proposition within the stated sample. Open questions
remain INC even if a related mechanism is well established.

| Hypothesis and source | Confidence and current result | Prerequisite and discriminating experiment | Impact, risk and conclusion |
|---|---|---|---|
| H1. Cable is mandatory for update search (R3 Upgrade steps) | Low. Direct branch tests Standby, §1 | Matching vendor boot traces with power and reset state documented, compare search events by cable state | Confounding by power state. Withdraw the categorical prerequisite pending traces |
| H2. Recovery uses a separate signing authority (R3 backup section) | Low. Shared verifier and three valid payloads, §2 | Repeat offline on provenance-confirmed newer release pairs | Different revisions may rotate keys. No independent authority needed for archived backup |
| H3. Packaging and boot agree on coverage (§2) | High for one standalone sample | Compare both lengths on additional vendor-provided plaintext samples offline | Rejection risk if inconsistent. No mismatch observed |
| H4. ESP OTA provides whole-device maintenance (R3 log, §3) | Low. Only local slots demonstrated | Obtain supported component manifest, target list and recovery specification | Partial updates could leave incompatible versions. Exclude from planning until documented |
| H5. Normal 3.1.5 USB offers DFU (X1) | Very low on v3-a. Descriptor budget exhausted | Compare cached descriptors on another owned V3 using X1 | Revision bias and host writes. Reject for observed configuration only |
| H6. 3.1.5 retains archived boot policy (X3/X7) | INC. Application version confirmed only | Obtain vendor loader revision mapping and signed release documentation | Incorrect generalization affects all paths. Keep current-device conclusion conditional |
| H7. A sanctioned owner transition exists (study §7) | INC. No procedure identified | Written vendor confirmation covering exact SKU, consent, recovery and signed targets | Potential irreversible loss. Seek documentation before any device trial |

### Work order

1. **Immediate, offline.** Repeat the signature checks with independent
   release provenance when available. Ask for the version manifest before
   labelling the Ghidra export. Review existing boot logs for explicit
   reset cause, cable state and update search together. A missing field
   leaves H1 open. No need to stage an update.
2. **Highest decision value.** Request a vendor statement about a signed
   owner installer, exact F730 boot support, board routing and whether a
   Wi-Fi update uses restart or Standby. Request a component version matrix
   including ESP security and recovery policy. No messages sent.
3. **Hardware confirmation.** For a second owned V3, record the displayed
   version first. Prepare the read-only host setup from [X1–X2](experiments-v3.md)
   before connecting. Repeat the documented normal observation, compare
   cached descriptors and timings, then eject cleanly. Stop on unexpected
   writes or resets. Keep logs local. Do not force a recovery failure.
   Recovery descriptors, loader identity, actual RDP and ESP configuration
   require separate trusted evidence. USB inventory cannot settle them.
4. **Stop criterion.** If the only new evidence is another transport with
   the same acceptance policy, retain the low feasibility assessment.
   Reopen the installation decision when a documented external entry
   *and* authority to install owner code are established.

If a credible security issue later emerges, retain minimal redacted evidence
locally, separate impact from conjecture, obtain maintainer approval for
private vendor contact, agree on coordinated disclosure and verify a fix
before publishing a sanitized advisory. No device identifiers, firmware,
keys or decompiled source belong in the report.

## 6. Follow-up — direct checks against the distributed binaries

DOC-D, offline, 16 December 2026. Used R3 revision 3894015,
`dump/_v3/fw`, separately from the Ghidra exports. The two 1 MiB
3.1.2 slot files concatenate exactly to the 2 MiB dump. The 3.1.2
plaintext package is the exact prefix of the main slot including its
signature. The 3.1.3 package matches the entire Ghidra fa.bin.plain
external block byte for byte. This resolves the export label **against
the repository version directories**, without vendor attestation.
The backup matches its exported slot. The §2 host check passed for both
packages and both slots using the public point referenced by the raw
BL 3.0 binary. Both package lengths agree with signed extent plus 64.

**Provenance qualification.** Four bytes differ in the first 0xBE00
bytes between raw BL 3.0 and the Ghidra export, within the routine
labelled FLASH_read. Origin and effect INC. The signature wrapper,
stored-length calculation, update routine and main decision code are
outside those differences. Treat the two artifacts as distinct for
any future implementation review.

### USB evidence inside signed payloads

For each signed extent, walk candidate USB configuration and other-speed
configuration records by descriptor length. Retain complete chains ending
at the declared total length and inspect their interface class triples.
Offsets below are decimal bytes from each image start.

| Image | MSC configuration | CDC configurations | CDC other-speed |
|---|---:|---:|---:|
| 3.1.2 main | 592788 | 593532, 593600 | 593680 |
| 3.1.2 backup | 594012 | 594756, 594824 | 594904 |
| 3.1.3 main | 609480 | 610252, 610320 | 610400 |

Each has the same 32-byte MSC template (08/06/50) and 67-byte CDC
templates pairing ACM control (02/02/01) with data (0A/00/00). The
3.1.2 main export contains separate USBD_RegisterClass calls for MSC
and CDC, including USBD_CDC_Init. The static MSC endpoint sizes are
64 bytes. USBD_MSC_GetHSCfgDesc in that export sets both to 512 bytes
at high speed, consistent with X1. No equivalent complete configuration
was identified in the raw loader by this check. Dynamically assembled
descriptors remain outside this method.

**New hypothesis H8.** An ordinary supported V3 state may expose CDC
instead of MSC (low confidence). Presence in the signed image is well
supported. Public availability, protocol and programming authority are
all INC. Multiple templates do not imply simultaneous interfaces. X1
observed only MSC on 3.1.5. Compare cached descriptors during documented
normal startup and official synchronization if available, recording
version and state. No serial commands or factory mode. Even a positive
observation would establish transport only. A vendor-supported programming
protocol and authorization policy would still be needed.

## 7. Offline comparison — from Wi-Fi synchronization to reset

16 December 2026. DOC-D unless otherwise marked. This follow-up connects
the application side of the update to the loader decision in §1. It also
explains why a storage snapshot can miss an entire update.

### What the applications do

| Observation | 3.1.2 main | 3.1.2 backup | 3.1.3 main |
|---|---|---|---|
| Version argument to firmware request builder | 3.1.2 | 3.1.2 | 3.1.3 |
| Synchronization task / backend routine | 0x90022194 / 0x9001D7D0 | 0x900221A0 / 0x9001D7DE | 0x9002231C / 0x9001D744 |
| Call to reset wrapper in common completion path | 0x90022DA8 | 0x90022DB4 | 0x90022F48 |
| Reset primitive | 0x90001EFE | 0x90001EFE | 0x90001E74 |

Evidence comes from the three local Ghidra exports in §2. Cross-checked
the task calls to the backend and reset wrappers with GNU Arm objdump
14.3 toolchain in Thumb mode on the signed payloads from §6. Addresses
use the primary execution base, including for the backup after restoration.

1. The synchronization response contains an `isUpdateAvailable` decision.
   When set, the application builds a firmware request using its version.
   This differs from the fixed version argument in the reviewed Qt client.
   Neither argument directly chooses the version returned by the service.
2. The download branch requests removal of prior staging files. For a
   positive announced size, it allocates `fa.bin.tmp` on SD and receives
   the data. The observed rename to `fa.bin` follows a successful close
   and equality of received and expected lengths. This checks transfer
   completeness. The loader separately authenticates the candidate.
3. Synchronization continues after a successful rename. The common task
   exit displays a result, signs out, waits approximately three seconds
   and requests a Cortex-M system reset through SCB AIRCR. The same exit
   serves several outcomes, including errors. A reboot alone is weak
   evidence of an update. Early exits such as critical battery can differ.
4. On the archived loader, a clear Standby flag leads to the SD search
   (§1). The software reset provides a credible handoff without a USB
   event. The flag at that exact boot and compatibility of every archived
   application with this loader remain unmeasured.

**Conclusion for H1.** There is now evidence on both sides of the handoff.
The application requests a reset after synchronization and the loader has
a path to inspect the SD on a non-Standby start. Cable-free application
of an update is a supported inference for these archives, pending a
matched trace. The update still requires a valid signature.

**Recovery qualification.** The backup contains the download logic and a
task that calls it. This is stronger evidence than AT strings alone.
Whether the recovery UI schedules that task is INC. Describing recovery
as USB-only would go beyond the evidence.

### What a storage inventory can establish

In raw BL 3.0, the file references used by FW_checkUpdate resolve to
`fa.bin` and **`fa_d.bin`**. The second spelling differs from `fad.bin`
in R3 and the original diagnostic tool at 0d88a2e. The intermediate
is distinct from the application's `fa.bin.tmp`. The loader requests
deletion of its intermediate and of the input on normal cleanup paths,
including after some unsuccessful checks. Deletion success is unverified.

| Name observed at the SD root | Narrow interpretation if present |
|---|---|
| `fa.bin.tmp` | Consistent with application download staging. Completeness unknown. |
| `fa.bin` | Candidate file. Origin, signature status and installation result unknown. |
| `fa_d.bin` | Consistent with loader processing. Treat as sensitive and leave unread. |
| None of the three | Compatible with no offer, completed cleanup or other outcomes. |

**EXP reanalysis, no new device access.** Both existing read-only 3.1.5
snapshot files were checked case-insensitively for all three names and
the alternate spelling. No matches. One inventory is marked complete
(9,188 file entries), the other incomplete (10,111). Only the former
supports absence within its recorded scope. Neither establishes that no
update was previously downloaded. These are separate observations,
without a controlled update between them.

**Revised interpretation of X10.** Preserve 3.1.5 on v3-a. Do not start a
sync to obtain a copy of the running firmware. On a future authorized
update of a different unit, record the displayed versions before and
after, power state, cable state, result screen and restart timing. Use
read-only file inventories as secondary evidence. A changed displayed
version would support an application transition, while the loader version
and exact verification policy would remain unknown.

### USB comparison and limits of H8

The USB event handlers select alternative class initializers in all three
payloads. For the main 3.1.2 image these are named MSC and CDC in the
export. The corresponding pairs in the other images have matching branch
structure and class descriptors. Each initializer spans 106 bytes with
30 decoded instructions. Comparing mnemonic sequences across versions
gave a match within each class. This comparison ignores operands and
cannot establish identical behavior or independently identify a class.

| Image | MSC initializer | CDC initializer |
|---|---|---|
| 3.1.2 main | 0x9001C43E | 0x90025AC8 |
| 3.1.2 backup | 0x9001C44C | 0x90025AD4 |
| 3.1.3 main | 0x9001C3B2 | 0x90025DB0 |

This supports selection of one class at a time in the archived handlers.
It explains how a single MSC configuration can coexist with compiled
CDC support. No documented owner-facing CDC state or programming service
has been established. H8 remains open. No factory-mode investigation
or USB interaction was performed.

## 8. Independent checks of image identity and persistent installation

16 December 2026. No device, service or update interaction. The checks
below use archived material and existing local builds.

### Does the signature distinguish primary and recovery content?

DOC-D. In §2 the two distinct 3.1.2 payloads have the same version
string and signed length. Using the three original messages and three
original signatures from §6, the host P-256 verifier produced this
matrix under the public point referenced by raw BL 3.0. Rows identify
the signed bytes and columns identify the source of the signature.

| Message | 3.1.2 main | 3.1.2 backup | 3.1.3 main |
|---|---|---|---|
| 3.1.2 main | valid | rejected | rejected |
| 3.1.2 backup | rejected | valid | rejected |
| 3.1.3 main | rejected | rejected | valid |

All nine results matched expectations. Equal length and version text do
not establish interchangeability. Each signature authenticates its own
content. These checks say nothing about whether the device enforces a
separate role or minimum version. The host verifier receives neither a
physical slot nor an installed version. No package was assembled or
submitted to a loader.

**Independent policy model, synthetic data only.** A separate in-memory
P-256 signer signed eight distinct ASCII records using ECDSA/SHA-256.
Each record had form `demo|product|role|revision|sample` with product
player or reader, role normal or recovery, and revision 1 or 2. A
fictional release policy required player, normal and revision at least 2.
All eight originals verified, all 56 mismatched pairs failed, and exactly
one valid record passed policy. This illustrates why authenticity and
release eligibility need separate evidence. The policy is illustrative
and makes no claim about Lunii. No signing material was retained.

**H9 (INC).** Does the current product separately authorize a release
for its board, role and minimum version? A vendor compatibility manifest
or documented release policy would discriminate these cases without a
downgrade or recovery trial. Misclassifying an authentic but incompatible
image could cause boot failure. Until then, record eligibility as unknown.

### What would a documented owner release need to provide?

| Requirement | Evidence | Consequence for a closed V3 |
|---|---|---|
| Reach a supported programming interface | DOC, [DS12536 §3.13](https://www.st.com/resource/en/datasheet/stm32f730z8.pdf#page=25) and §4 here. The ROM has a serial loader. Its specific protocols and a user-accessible entry on this board remain INC. | Seeing USB in the application proves only that application path. |
| Connect the correct peripheral | DOC, DS12536 [p. 58](https://www.st.com/resource/en/datasheet/stm32f730z8.pdf#page=58) and [p. 60](https://www.st.com/resource/en/datasheet/stm32f730z8.pdf#page=60). On LQFP144 the HS pair is PB14/PB15, pins 77/78. The separate FS pair is PA11/PA12, pins 103/104. [Board matrix](../hardware/gpio-matrix.md) attributes USB to HS (DOC-D). X1 observed 480 Mb/s (EXP). | A ROM example using the FS peripheral on a related part would still need evidence of physical routing. USB speed alone cannot establish that routing. |
| Authorize internal flash changes | DOC, [DS12536 §3.3](https://www.st.com/resource/en/datasheet/stm32f730z8.pdf#page=21). At RDP 1, internal flash read, program and erase are restricted during debug or boot from RAM or system memory. This statement concerns internal flash and backup SRAM. | Even confirmed ROM communication would leave a separate authorization question. RDP on v3-a remains unmeasured. |
| Establish persistent execution and recovery | DOC, [ST AN5188 Rev 4](https://www.st.com/resource/en/application_note/an5188-how-to-execute-code-from-external-memory-on-stm32f7-and-stm32h750h7b0h730-mcus-stmicroelectronics.pdf#page=9). The example starts from internal flash to initialize external memory. Section 3.4 explicitly uses 32F723EDISCOVERY to emulate the F730. | The example is an architectural precedent. It cannot certify the F730 ROM or Lunii wiring. A complete replacement must account for startup after power loss and interrupted installation. |

**Build check, host only.** Parsed the ELF32 program headers of all eight
existing files under `build/firmware`. The seven RAM targets each have one
loadable segment. The measurement-only sizecheck has two and must never
be loaded. All nine segments, including their memory extents at both
physical and virtual addresses, lie inside [0x20000000, 0x20040000).
Each entry point is in a loaded region. This agrees with the
[RAM linker layout](../../firmware/linker/stm32f730_ram.ld) and
[sizecheck layout](../../firmware/linker/stm32f730_ram_app.ld).
No image in this build supplies persistent startup after erasure.
No hardware execution was attempted.

**H10 (low confidence).** A documented erase alone would suffice for
installation. Reject this as a project readiness assumption. Even with
consent to lose all official data, the owner needs a supported way to
provision the first persistent boot image and recover from interruption.
The current artifacts cannot do this. The highest-value vendor question
is whether a signed installer could retain the working startup and
recovery components while delegating authorization of owner applications.
A second option would require a documented end-to-end reprovisioning
procedure. Neither option has been confirmed. No reason to erase v3-a
or change the RAM-only phase follows from these results.
