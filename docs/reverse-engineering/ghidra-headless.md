# Exploitation headless des archives Ghidra

Les archives `.gar` publiées par Lunii.RE (V2) et Lunii_v3.RE (V3)
contiennent les programmes déjà annotés (bootloader, firmware principal,
firmware de secours ; V3 : bootloader 3.0 et firmware 3.1.2 déchiffré).
Elles sont exploitées **localement**, hors Git (`references/_ghidra/`).
Aucun extrait de code décompilé n'est versionné dans OpenLunii.

## Outils

- Ghidra 12.2 (`brew install ghidra`) ; JDK : `openjdk@25` installé avec.
- Script d'export `references/_ghidra/scripts/OlDump.java` (local) : blocs
  mémoire et leurs octets, symboles, commentaires, liste des fonctions,
  décompilation complète.

## Procédure

```sh
cd references
# 1. Convertir l'archive (zip à chemins Windows) en projet Ghidra
python3 - <<'EOF'
import zipfile, os
for src, name in [("Lunii.RE/ghidra/Lunii_2023_03_05.gar", "v2"),
                  ("Lunii_v3.RE/ghidra/Lunii_v3_2023_12_10.gar", "v3")]:
    z = zipfile.ZipFile(src)
    gpr = [i.filename for i in z.infolist() if i.filename.endswith(".gpr")][0][:-4]
    for i in z.infolist():
        n = i.filename.replace("\\", "/")
        if n.endswith("/") or n == "JAR_FORMAT":
            continue
        dst = f"_ghidra/{name}/{n}" if n.endswith(".gpr") else f"_ghidra/{name}/{gpr}.rep/{n}"
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        open(dst, "wb").write(z.read(i))
EOF
# 2. Export (lecture seule, sans réanalyse)
export JAVA_HOME=/opt/homebrew/opt/openjdk@25/libexec/openjdk.jdk/Contents/Home
AH=/opt/homebrew/opt/ghidra/libexec/support/analyzeHeadless
$AH $PWD/_ghidra/v2 Lunii -process -noanalysis -readOnly \
    -scriptPath $PWD/_ghidra/scripts -postScript OlDump.java $PWD/_ghidra/out/v2
$AH $PWD/_ghidra/v3 Lunii_v3 -process -recursive -noanalysis -readOnly \
    -scriptPath $PWD/_ghidra/scripts -postScript OlDump.java $PWD/_ghidra/out/v3
```

## Contenu obtenu

| Projet | Programme | Base | Remarque |
|---|---|---|---|
| V2 | dump_int_flash.bin | 0x08000000 | bootloader, 235 fonctions dont ~70 nommées. **Contient le SNU de l'appareil de l'auteur** (0x0800C000) : ne jamais diffuser |
| V2 | dump_flash.bin | 0x90000000 | firmware principal v2.22 (256 Ko), 781 fonctions |
| V2 | dump_ext_flash-backup.bin | 0x90000000 | firmware de secours v2.16 |
| V3 | bootloader.bin, fa.bin.plain, lunii1*.bin | | bootloader 3.0, firmware 3.1.2 |

Les images principales V2 servent de vecteurs de test pour le modèle CRC
(`OL_LUNII_V2_IMAGES` ou détection automatique, voir
`tools/firmware-flash/test_lunii_fw_v2.py`).
