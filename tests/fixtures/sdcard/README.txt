Alice possède une mire qui permet de vérifier le sens des lignes et les
couleurs du rendu. Depuis la racine du dépôt, régénérer sa première image
avec la même conversion de pixels que l’importateur :

ffmpeg -v error -f lavfi -i testsrc2=size=320x240 -frames:v 1 -pix_fmt rgb565le -y tests/fixtures/sdcard/audiobooks/alice-merveilles/cover.bmp

Le Petit Prince permet de tester le repli en l’absence de couverture.
Les chapitres MP3 sont absents de cette carte. « make demo-sd » construit
une carte écoutable dans build/demo-sd à partir de sons synthétiques.
