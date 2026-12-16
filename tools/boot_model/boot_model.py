# SPDX-License-Identifier: GPL-3.0-only
"""Pure host model of an OpenLunii trial boot. No device or storage access."""

from dataclasses import dataclass, replace
from hashlib import sha256
from struct import Struct
from zlib import crc32


SLOT_BYTES = 1024 * 1024 - 4096
HEADER = Struct("<4sBBBBII32s")  # magic, format, ABI, profile, slot, release, size, hash
SIGNATURE_BYTES = 64
MAX_PAYLOAD = SLOT_BYTES - HEADER.size - SIGNATURE_BYTES
META = Struct("<4sQBB32s32s")  # magic, sequence, confirmed slot, phase, two image IDs
CRC = Struct("<I")
RECORD_BYTES = META.size + CRC.size
MAX_SEQ = (1 << 64) - 1
STABLE, PENDING, ATTEMPTED = range(3)
EMPTY = bytes(32)


def digest(data):
    return sha256(data).digest()


def manifest(payload, profile, slot, version):
    """Build the signed header of a synthetic, slot-linked application."""
    if not (1 <= len(payload) <= MAX_PAYLOAD and profile in range(1, 5)
            and slot in (0, 1) and 1 <= version <= 0xffffffff):
        raise ValueError("invalid application")
    return HEADER.pack(b"OLAB", 1, 1, profile, slot, version, len(payload), digest(payload))


def accepted(image, profile, slot, verify):
    """The owner verifier must return literal True, including on every reset."""
    prefix = HEADER.size + SIGNATURE_BYTES
    if not prefix < len(image) <= SLOT_BYTES:
        return False
    header = image[:HEADER.size]
    version = HEADER.unpack(header)[5]
    try:
        if header != manifest(image[prefix:], profile, slot, version):
            return False
        return verify(header, image[HEADER.size:prefix]) is True
    except Exception:
        # A verifier error, missing provider or invalid manifest denies execution.
        return False


@dataclass(frozen=True)
class Record:
    seq: int
    active: int
    confirmed: bytes
    phase: int = STABLE
    candidate: bytes = EMPTY

    def encode(self):
        body = META.pack(b"OLM1", self.seq, self.active, self.phase,
                         self.confirmed, self.candidate)
        return body + CRC.pack(crc32(body))

    @staticmethod
    def decode(raw):
        if len(raw) != RECORD_BYTES:
            return None
        body = raw[:META.size]
        if CRC.pack(crc32(body)) != raw[META.size:]:
            return None
        magic, seq, slot, phase, good, trial = META.unpack(body)
        if (magic != b"OLM1" or slot > 1 or phase > ATTEMPTED or good == EMPTY
                or (phase == STABLE) != (trial == EMPTY)):
            return None
        return Record(seq, slot, good, phase, trial)


@dataclass(frozen=True)
class Store:
    images: tuple
    records: tuple

    def latest(self):
        pair = [Record.decode(raw) for raw in self.records]
        valid = [r for r in pair if r is not None]
        if not valid:
            return None
        newest = max(valid, key=lambda r: r.seq)
        if len(valid) == 2 and abs(valid[0].seq - valid[1].seq) != 1:
            return None
        if pair[newest.seq % 2] != newest:
            return None
        return newest

    def commit(self, record, cut):
        """Simulate an independently erased sector and a prefix of one record."""
        copies = list(self.records)
        copies[record.seq % 2] = record.encode()[:cut]
        return replace(self, records=tuple(copies))


@dataclass(frozen=True)
class Decision:
    store: Store
    slot: int = None  # None means recovery with no application selected
    trial: bool = False


def matches(image, identity, profile, slot, verify):
    return accepted(image, profile, slot, verify) and digest(image) == identity


def newer(candidate, active):
    return HEADER.unpack_from(candidate)[5] > HEADER.unpack_from(active)[5]


def stage(store, image, profile, verify, image_cut=None, record_cut=None):
    """Validate before replacing the inactive slot. Return simulated persistent state."""
    r = store.latest()
    if r is None or r.phase == PENDING or r.seq > MAX_SEQ - 3:
        raise ValueError("no safe transition")
    target = 1 - r.active
    old = store.images[r.active]
    if not (matches(old, r.confirmed, profile, r.active, verify)
            and accepted(image, profile, target, verify)
            and newer(image, old)):
        raise ValueError("ineligible update")
    slots = list(store.images)
    slots[target] = image[:image_cut]
    staged = replace(store, images=tuple(slots))
    if not matches(slots[target], digest(image), profile, target, verify):
        return staged
    pending = replace(r, seq=r.seq + 1, phase=PENDING, candidate=digest(image))
    return staged.commit(pending, record_cut)


def boot(store, profile, verify, record_cut=None):
    """A reset after the one permitted trial always prefers the confirmed slot."""
    r = store.latest()
    if r is None:
        return Decision(store)
    if not matches(store.images[r.active], r.confirmed, profile, r.active, verify):
        return Decision(store)
    if r.phase != PENDING:
        return Decision(store, r.active)
    if r.seq >= MAX_SEQ - 1:
        return Decision(store, r.active)
    # A lone pending record may be stale after loss of the attempted marker.
    previous = Record.decode(store.records[1 - r.seq % 2])
    attempted = replace(r, seq=r.seq + 1, phase=ATTEMPTED)
    consumed = store.commit(attempted, record_cut)
    if consumed.latest() != attempted:
        return Decision(consumed)  # interrupted before the jump
    target = 1 - r.active
    if (previous is not None and previous.active == r.active
            and previous.confirmed == r.confirmed and previous.phase != PENDING
            and matches(store.images[target], r.candidate, profile, target, verify)
            and newer(store.images[target], store.images[r.active])):
        return Decision(consumed, target, True)
    return Decision(consumed, r.active)


def confirm(decision, profile, verify, record_cut=None):
    """Only call after a successful self-test in the current trial session."""
    store = decision.store
    r = store.latest()
    if (not decision.trial or r is None or r.phase != ATTEMPTED or r.seq == MAX_SEQ
            or decision.slot != 1 - r.active
            or not matches(store.images[decision.slot], r.candidate, profile, decision.slot, verify)):
        raise ValueError("no valid trial")
    return store.commit(Record(r.seq + 1, decision.slot, r.candidate), record_cut)
