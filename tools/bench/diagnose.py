# SPDX-License-Identifier: GPL-3.0-only
"""Interpret saved bench evidence and export observed GPIO transitions."""
import argparse
import csv
import json
from pathlib import Path
import re

import lunii_probe
import uart_log


QSPI_MESSAGE = "QSPI non mappée : laisser démarrer le firmware d’origine puis refaire l’identification sans reset."

RULES = (
    (r"open failed|no device found", "Sonde non détectée : vérifier le câble USB, le pilote et les permissions."),
    (r"init mode failed|unable to connect to the target", "Connexion impossible : vérifier SWDIO, SWCLK, GND et l’alimentation, puis baisser adapter speed."),
    (r"DAP transaction stalled", "Transaction DAP bloquée : vérifier les contacts SWD et réduire la vitesse."),
    (r"timed out while waiting for target halted", "Arrêt du cœur expiré : vérifier l’alimentation et la stabilité des liaisons SWD."),
    (r"Previous state query failed", "Cible peut-être en veille : réveiller la Lunii avant de réessayer."),
    (r"lunii bootloader|start lunii firmware", "Démarrage Lunii observé : comparer son horodatage au lancement en RAM."),
    (r"QSPI (?:non mappée|not mapped|unmapped|non lisible en mémoire)", QSPI_MESSAGE),
    (r"\bINCOMPL[EÈ]TE\b", "Sauvegarde incomplète : examiner les deux passes et le manifeste avant toute utilisation."),
)
PIN = re.compile(r"\b(P[A-G](?:1[0-5]|[0-9]))\s+([01])\s*->\s*([01])\s*$")
STAMP = re.compile(r"^\[\d{4}-\d\d-\d\dT[^\]]+\] ")


def transitions(console):
    for line in console.splitlines():
        match = PIN.search(line)
        if match:
            yield match.groups()


def write_csv(path, rows):
    with path.open("w", newline="", encoding="utf-8") as out:
        writer = csv.writer(out)
        writer.writerow(("pin", "from", "to"))
        writer.writerows(rows)


def diagnostics(log="", console=None, identity=None, ran=False):
    payload = "\n".join(STAMP.sub("", line) for line in (console or "").split("\n"))
    evidence = log + "\n" + payload
    messages = [message for pattern, message in RULES if re.search(pattern, evidence, re.I)]
    volts = re.findall(r"(?:target\s+)?voltage\s*[:=]?\s*(\d+(?:\.\d+)?)\s*V\b", log, re.I)
    if "target voltage may be too low" in log.lower() or any(float(v) < 2.7 for v in volts):
        messages.append("Tension cible faible : vérifier la batterie et mesurer entre 3V3 et GND.")
    probe = lunii_probe.parse_log(log)
    identity = identity or {}
    dev_ids = [identity.get("dev_id"), probe.dev_id]
    rdps = [identity.get("rdp"), probe.rdp]
    for value in re.findall(r"\b(?:DBGMCU[_ ]IDCODE|IDCODE|DEV_ID)\s*[:=]?\s*0x([\da-f]+)", evidence, re.I):
        dev_ids.append(int(value, 16) & 0xFFF)
    for value in re.findall(r"\bRDP\s*[:=]?\s*0x([\da-f]+)", evidence, re.I):
        rdps.append(int(value, 16))
    if any(v is not None and v != 0x452 for v in dev_ids):
        messages.append("IDCODE inattendu : arrêter et vérifier le modèle de carte.")
    if any(v is not None and v != 0xAA for v in rdps):
        messages.append("RDP protégé : arrêter. Ne jamais modifier la protection en lecture.")
    if (any("QSPI non lisible" in n for n in probe.notes + identity.get("notes", []))
            or (identity.get("qspi_mapped") is False
                and all(reg in identity.get("regs", {}) for reg in ("QUADSPI_CR", "QUADSPI_DCR", "QUADSPI_CCR")))):
        if QSPI_MESSAGE not in messages:
            messages.append(QSPI_MESSAGE)
    if console is not None:
        if not payload.strip():
            messages.append("Console vide : vérifier TX/RX croisés, GND commun et le débit.")
        elif uart_log.score(payload.encode()) < 0.85:
            messages.append("Caractères parasites : vérifier le débit ou essayer --autobaud.")
        if ran and "OpenLunii bring-up" not in payload:
            messages.append("Bannière OpenLunii absente : vérifier le lancement de l’ELF, l’IWDG et la console PA0/PA1.")
    return messages


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--log", type=Path, action="append", default=[])
    parser.add_argument("--console", type=Path)
    parser.add_argument("--probe", type=Path, help="identity JSON")
    parser.add_argument("--after-run", action="store_true")
    parser.add_argument("--csv", type=Path)
    args = parser.parse_args()
    log = "\n".join(p.read_text(errors="replace") for p in args.log)
    console = args.console.read_text(errors="replace") if args.console else None
    identity = json.loads(args.probe.read_text()) if args.probe else None
    for message in diagnostics(log, console, identity, args.after_run):
        print(message)
    if args.csv:
        write_csv(args.csv, transitions(console or ""))


if __name__ == "__main__":
    main()
