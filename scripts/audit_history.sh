#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Pre-publication audit of the whole Git history (all branches).
# Fails (exit 1) on anything that must never be published: device dumps,
# Lunii firmware, decompiled code, keys/secrets, unexpected binaries.
# Usage: scripts/audit_history.sh [--allow-email]
set -uo pipefail
cd "$(dirname "$0")/.."
status=0
fail() { echo "FAIL: $*"; status=1; }

echo "== Authors (will be public)"
git log --all --format='%an <%ae>' | sort | uniq -c

echo "== Forbidden paths"
bad=$(git log --all --name-only --format= | sort -u |
      grep -E '^(references|backups|bench-results)/|(^|/)fa\.bin$|\.(dump|gar|gbf|hex|elf|img)$|lunii[^/]*_(main|backup)\.bin$' || true)
[ -n "$bad" ] && fail "forbidden paths in history:"$'\n'"$bad"

echo "== Binary blobs (must be in the allow-list)"
allow='^(tests/fixtures/audio/[a-z0-9_]+\.mp3|tests/fixtures/sdcard/audiobooks/[a-z0-9-]+/cover\.bmp)$'
bins=$(git log --all --name-only --format= | sort -u | grep -E '\.(bin|mp3|bmp|png|jpg|jpeg|pdf|zip|wav|m4a|m4b)$' | grep -vE "$allow" || true)
[ -n "$bins" ] && fail "unexpected binaries:"$'\n'"$bins"

echo "== Decompiled code / secrets patterns in diffs"
pat='undefined[1248] |FUN_[0-9a-f]{8}|LAB_[0-9a-f]{8}|DAT_[0-9a-f]{8}|PTR_[a-zA-Z]+_[0-9a-f]{8}|BEGIN [A-Z ]*PRIVATE KEY|AKIA[0-9A-Z]{16}|ghp_[A-Za-z0-9]{30,}|xox[bp]-'
hits=$(git log --all -p | grep -nE "$pat" | head -20 || true)
[ -n "$hits" ] && fail "suspicious patterns:"$'\n'"$hits"

echo "== Large blobs (> 512 KiB)"
large=$(git rev-list --objects --all | git cat-file --batch-check='%(objecttype) %(objectsize) %(rest)' |
        awk '$1=="blob" && $2>524288 && $3 !~ /^firmware\/third_party\// {print $2, $3}')
[ -n "$large" ] && fail "large blobs:"$'\n'"$large"

[ $status -eq 0 ] && echo "AUDIT OK" || echo "AUDIT FAILED"
exit $status
