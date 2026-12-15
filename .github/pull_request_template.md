## What and why

## Checklist
- [ ] `make test` is green and `make firmware` builds without warnings
- [ ] New source files carry `SPDX-License-Identifier: GPL-3.0-only`; code and comments in English
- [ ] New modules in `firmware/app/` have unit tests; no dynamic allocation
- [ ] Hardware facts cite source and status (DOC / DOC-D / EXP / HYP); nothing "works" unless tested on hardware
- [ ] No flash write/erase, option-byte or RDP change added to any tool
- [ ] No Lunii firmware, dump, decompiled code, serial number, key or credential
- [ ] CHANGELOG.md / ROADMAP.md / ADR updated if relevant
