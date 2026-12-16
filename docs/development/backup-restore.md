# Sauvegarde et restauration — V3

Aucun outil de sauvegarde V3 n’est disponible. Sous **RDP 1**, la flash
interne est illisible par le débogueur (DOC, RM0431 et R2, voir
[matériel V3](../hardware/lunii-v3/hardware.md)). Elle contient le bootloader
et les données uniques de l’appareil. Un `fa.bin` officiel n’est **pas**
une sauvegarde intégrale.

Une sauvegarde de la QSPI, si elle est accessible, ou de la SD relève
d’une décision future distincte ([ADR 0014](../decisions/0014-v3-only-active-target.md)).
Aucune méthode de restauration OpenLunii sur V3 n’est validée.
Ne jamais modifier RDP, les option bytes, ni écrire ou effacer une flash
pendant une séance de banc : les outils ne permettent que l’identification
en lecture seule et l’exécution en RAM. RDP 1 → 0 efface la flash interne ;
RDP 2 est interdit.

La procédure V2 historique est conservée au tag `v2-final` ; voir le
[guide des cibles héritées](../hardware/legacy/README.md).
Les éventuelles données d’appareil restent hors Git et ne doivent jamais
être publiées.
