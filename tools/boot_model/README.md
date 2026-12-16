# OpenLunii V3 boot policy model

Host experiment only. No target code, device commands, file-based image
import or persistent writes. The model accepts synthetic application bytes
and returns immutable snapshots of two logical slots and two records.
It does not produce installable images or implement a physical watchdog.

From the repository root, run

```sh
python3 -m unittest discover -s tools/boot_model -p 'test_*.py'
python3 tools/boot_model/mutation_check.py
```

The mutation runner first checks the baseline. Each mutation changes one
guard in a fresh temporary copy and must produce an assertion failure in
its designated test. A syntax or import error does not count.

## Modeling assumptions

The [board evidence](../../docs/hardware/lunii-v3/hardware.md) reports
2 MiB QSPI (DOC). Two 4 KiB metadata reservations are hypothetical and
must be checked against the actual erase geometry. Equal slots each have
1,044,480 bytes. Subtracting a 48-byte header and a 64-byte signature
leaves 1,044,368 bytes per payload. Separate slot-linked builds are
assumed. Actual alignment, vectors, executable addresses, caches, flash
wear, XIP and linker fit are untested. This is a feasibility comparison,
with no assigned flash addresses or adopted external image format.

The header signs a model domain tag, format, ABI, explicit profile,
intended slot, release, byte length and SHA-256 payload digest. Profile
numbers 1–4 are placeholders, without a correspondence to GPIO values.
Only a literal positive response from a supplied verifier authorizes the
exact header. Verification errors deny execution. The core tests use an
ephemeral HMAC-SHA-512 stand-in for deterministic policy checks. This
symmetric test adapter must never be used for production signing.
When Python `cryptography` is available, the owner integration tests also
exercise ephemeral P-256 signatures and reject a mismatched public key.
Without that dependency those two tests are reported as skipped.

Each 82-byte logical record holds a format tag, a non-wrapping 64-bit
sequence, confirmed slot, phase, confirmed and candidate image digests,
and CRC-32. Sequence parity selects the copy. A valid pair must have
adjacent sequence numbers. CRC addresses accidental corruption only.
Owner provisioning, trust-root replacement, rollback protection against
replay of both records and deliberate storage tampering are out of scope.

## Transitions and fault boundaries

- Start from one provisioned, confirmed image and matching record. Missing
  metadata or an invalid confirmed image leads to recovery (no execution).
- Stage an eligible, newer application for the opposite slot, check the
  staged bytes and publish a pending record. The previous good slot stays
  intact. No write can be staged over a pending trial.
- On reset, recheck both identities and eligibility. Persist the attempted
  state before selecting the trial. A lone pending record cannot authorize
  a trial because its peer may have held a subsequently lost attempt.
- A watchdog reset, power loss or failed self-test before confirmation
  returns to the previous confirmed image. A healthy trial explicitly
  confirms itself, advancing the sequence and swapping roles. The caller
  must discard prior snapshots and decisions on every transition or reset.
  The Python object is a modeling convenience, not a session credential.
- Only a fully verified confirmed application runs unattended. Recovery
  never scans slots for the numerically newest release. An interrupted
  attempt marker returns no selection until the next simulated reset.

Prefix cuts model a torn write after erasure in one independent area.
Every shorter prefix of the small synthetic candidate and of each metadata
transition is tested. The model assumes a cut cannot disturb an adjacent
area. It does not simulate analog faults, arbitrary bit programming order
or real erase timing. No timing or electrical safety claim follows from
these tests. An independent recovery implementation and explicit owner
approval are separate prerequisites for any future persistent deployment.
