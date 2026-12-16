# SPDX-License-Identifier: GPL-3.0-only
"""Exercise the host-only policy with ephemeral owner keys and synthetic images."""
import unittest

import boot_model as model

try:
    from cryptography.exceptions import InvalidSignature
    from cryptography.hazmat.primitives import hashes
    from cryptography.hazmat.primitives.asymmetric import ec, utils
except ModuleNotFoundError as error:
    if error.name != "cryptography":
        raise
    ec = None


@unittest.skipIf(ec is None, "optional cryptography package unavailable")
class OwnerSignatureTests(unittest.TestCase):
    def setUp(self):
        self.signer = ec.generate_private_key(ec.SECP256R1())
        self.owner = self.signer.public_key()

    def verify(self, message, signature):
        if len(signature) != 64:
            return False
        r = int.from_bytes(signature[:32], "big")
        s = int.from_bytes(signature[32:], "big")
        try:
            self.owner.verify(utils.encode_dss_signature(r, s), message,
                              ec.ECDSA(hashes.SHA256()))
        except InvalidSignature:
            return False
        return True

    def sign(self, header):
        der = self.signer.sign(header, ec.ECDSA(hashes.SHA256()))
        return b"".join(n.to_bytes(32, "big") for n in utils.decode_dss_signature(der))

    def image(self, slot, version):
        payload = b"OpenLunii synthetic image"
        header = model.manifest(payload, 1, slot, version)
        return header + self.sign(header) + payload

    def test_owner_trial_and_trust_anchor_mismatch(self):
        original = self.image(0, 1)
        record = model.Record(0, 0, model.digest(original))
        store = model.Store((original, b""), (record.encode(), b""))
        staged = model.stage(store, self.image(1, 2), 1, self.verify)
        trial = model.boot(staged, 1, self.verify)
        self.assertTrue(trial.trial)
        self.assertEqual(model.boot(trial.store, 1, self.verify).slot, 0)
        confirmed = model.confirm(trial, 1, self.verify)
        self.assertEqual(model.boot(confirmed, 1, self.verify).slot, 1)
        self.owner = ec.generate_private_key(ec.SECP256R1()).public_key()
        self.assertIsNone(model.boot(confirmed, 1, self.verify).slot)

    def test_signed_context(self):
        payload = b"identical payload"
        header = model.manifest(payload, 1, 0, 1)
        signature = self.sign(header)
        for profile, slot, release in ((2, 0, 1), (1, 1, 1), (1, 0, 2)):
            other = model.manifest(payload, profile, slot, release)
            self.assertFalse(model.accepted(other + signature + payload,
                                             profile, slot, self.verify))
            self.assertTrue(model.accepted(other + self.sign(other) + payload,
                                            profile, slot, self.verify))
