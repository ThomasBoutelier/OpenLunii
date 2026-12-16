# SPDX-License-Identifier: GPL-3.0-only
"""Fault injection with ephemeral test authentication and synthetic bytes only."""

from dataclasses import replace
from hashlib import sha512
import hmac
from secrets import token_bytes
import unittest

import boot_model as m


def flipped(data, index):
    return data[:index] + bytes([data[index] ^ 1]) + data[index + 1:]


class BootTests(unittest.TestCase):
    def setUp(self):
        self.key = token_bytes(32)
        self.old = self.image(0, 10)
        self.new = self.image(1, 11)
        first = m.Record(0, 0, m.digest(self.old))
        self.base = m.Store((self.old, b""), (first.encode(), b""))
        self.pending = m.stage(self.base, self.new, 1, self.verify)

    def sign(self, header):
        return hmac.digest(self.key, header, sha512)

    def verify(self, header, signature):
        return hmac.compare_digest(self.sign(header), signature)

    def image(self, slot, version, payload=b"synthetic bytes", profile=1):
        header = m.manifest(payload, profile, slot, version)
        return header + self.sign(header) + payload

    def boot(self, store):
        return m.boot(store, 1, self.verify)

    def test_exact_capacity(self):
        largest = self.image(0, 1, bytes(m.MAX_PAYLOAD))
        self.assertEqual(len(largest), m.SLOT_BYTES)
        self.assertTrue(m.accepted(largest, 1, 0, self.verify))
        for payload in (b"", bytes(m.MAX_PAYLOAD + 1)):
            with self.assertRaises(ValueError):
                self.image(0, 1, payload)
        self.assertFalse(m.accepted(largest + b"x", 1, 0, self.verify))

    def test_damage_anywhere(self):
        for i in range(len(self.new)):
            self.assertFalse(m.accepted(flipped(self.new, i), 1, 1, self.verify), i)
        for data in (b"", self.new[:-1], self.new + b"x"):
            self.assertFalse(m.accepted(data, 1, 1, self.verify))

    def test_authenticated_but_ineligible(self):
        for data in (self.image(0, 12), self.image(1, 12, profile=2),
                     self.image(1, 10), self.image(1, 9)):
            with self.assertRaises(ValueError):
                m.stage(self.base, data, 1, self.verify)
        header = self.new[:m.HEADER.size]
        for i in (0, 4, 5, 12, 16):
            changed = flipped(header, i)
            signed = changed + self.sign(changed) + self.new[m.HEADER.size + 64:]
            self.assertFalse(m.accepted(signed, 1, 1, self.verify), i)

    def test_verifier_fails_closed(self):
        def error(*args):
            raise RuntimeError

        for verify in (None, error, lambda *_: 1, lambda *_: False):
            self.assertIsNone(m.boot(self.base, 1, verify).slot)
        self.key = token_bytes(32)
        self.assertIsNone(self.boot(self.pending).slot)

    def test_update_cuts(self):
        for i in range(len(self.new)):
            s = m.stage(self.base, self.new, 1, self.verify, image_cut=i)
            self.assertEqual(s.records, self.base.records)
            self.assertEqual(self.boot(s).slot, 0)
        for i in range(m.RECORD_BYTES):
            s = m.stage(self.base, self.new, 1, self.verify, record_cut=i)
            self.assertEqual(self.boot(s).slot, 0)

    def test_trial_and_watchdog(self):
        trial = self.boot(self.pending)
        self.assertTrue(trial.trial)
        self.assertEqual(trial.slot, 1)
        with self.assertRaises(ValueError):
            m.stage(self.pending, self.new, 1, self.verify)
        reset = self.boot(trial.store)
        self.assertEqual(reset.slot, 0)
        self.assertFalse(reset.trial)
        with self.assertRaises(ValueError):
            m.confirm(reset, 1, self.verify)
        self.assertEqual(self.boot(self.boot(reset.store).store).slot, 0)

    def test_trial_and_confirmation_cuts(self):
        trial = self.boot(self.pending)
        for i in range(m.RECORD_BYTES):
            interrupted = m.boot(self.pending, 1, self.verify, record_cut=i)
            self.assertIsNone(interrupted.slot)
            self.assertEqual(self.boot(interrupted.store).slot, 0)
            s = m.confirm(trial, 1, self.verify, record_cut=i)
            self.assertEqual(self.boot(s).slot, 0)
        done = m.confirm(trial, 1, self.verify)
        self.assertEqual(self.boot(done).slot, 1)
        self.assertFalse(self.boot(done).trial)
        again = m.stage(done, self.image(0, 12), 1, self.verify)
        self.assertEqual(self.boot(again).slot, 0)
        self.assertEqual(self.boot(self.boot(again).store).slot, 1)

    def test_images_bound_to_record(self):
        for bad in (self.new[:-1], self.image(1, 12)):
            s = replace(self.pending, images=(self.old, bad))
            self.assertEqual(self.boot(s).slot, 0)
            trial = self.boot(self.pending)
            trial = replace(trial, store=replace(trial.store, images=s.images))
            with self.assertRaises(ValueError):
                m.confirm(trial, 1, self.verify)
        for bad in (b"", self.image(0, 8)):
            s = replace(self.pending, images=(bad, self.new))
            self.assertIsNone(self.boot(s).slot)

    def test_stale_pending_release(self):
        for version in (9, 10):
            stale = self.image(1, version)
            r = replace(self.pending.latest(), candidate=m.digest(stale))
            s = replace(self.pending, images=(self.old, stale),
                        records=(self.base.records[0], r.encode()))
            self.assertEqual(self.boot(s).slot, 0)

    def test_metadata_crc_and_recovery(self):
        trial = self.boot(self.pending)
        for i in range(m.RECORD_BYTES):
            bad = flipped(trial.store.records[0], i)
            self.assertIsNone(m.Record.decode(bad), i)
            s = replace(trial.store, records=(bad, self.pending.records[1]))
            self.assertEqual(self.boot(s).slot, 0)
        damaged = replace(self.pending, records=(b"", b""))
        self.assertIsNone(self.boot(damaged).slot)
        with self.assertRaises(ValueError):
            m.stage(damaged, self.new, 1, self.verify)

    def test_metadata_semantics(self):
        r = self.pending.latest()
        for bad in (replace(r, phase=99), replace(r, active=2), replace(r, confirmed=m.EMPTY),
                    replace(r, phase=m.STABLE), replace(r, candidate=m.EMPTY)):
            self.assertIsNone(m.Record.decode(bad.encode()))
        good, pending = self.pending.records
        for pair in ((pending, good), (good, good), (good, replace(r, seq=3).encode())):
            self.assertIsNone(self.boot(replace(self.pending, records=pair)).slot)
        exhausted = m.Record(m.MAX_SEQ, 0, m.digest(self.old))
        with self.assertRaises(ValueError):
            m.stage(replace(self.base, records=(b"", exhausted.encode())), self.new, 1, self.verify)


if __name__ == "__main__":
    unittest.main()
