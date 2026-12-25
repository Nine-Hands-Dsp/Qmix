# QMix - historique des modifications

## 1.7.3 (25 déc. 2026)
- Bandes spectrales plus précises, surtout avec un Q élevé, un plateau, un Tilt Shelf ou un gain fixe en plus de la plage.
- Bandes spectrales en Linear Phase Low : réaction corrigée.
- Une bande spectrale ne change plus le mode des autres bandes : elle seule passe en phase linéaire, les autres restent en Zero Latency, Analog ou Natural Phase.
- Side chain filtré : avec un seuil automatique, la bande écoute sa propre zone. Le filtre libre et l'écoute au casque passent la bande en seuil manuel.

## 1.7.2 (25 déc. 2026)
- Une taille de fenêtre tirée au coin est gardée au pixel près quand la fenêtre est fermée puis rouverte.

## 1.7.1 (25 déc. 2026)
- Une taille de fenêtre changée à la main (menu Plugin Size ou coin tiré à la souris) vaut tant que la session est ouverte, même si la fenêtre est fermée puis rouverte. Elle n'est plus enregistrée : à la réouverture du projet, la fenêtre est à la taille par défaut.

## 1.7.0 (25 déc. 2026)
- Nouveau mode Natural Phase : la justesse du mode Analog jusqu'en haut du spectre, avec une phase plus proche de l'analogique. Latence courte : 7 ms à 48 kHz.
- Bandes dynamiques spectrales (Spectral) : la bande n'agit que sur les fréquences qui dépassent le seuil, pas sur toute sa largeur. Réglages Density et Tilt. La courbe à l'écran montre en direct ce qui est touché.
- Side chain externe : une bande dynamique peut réagir à une autre piste (canaux 3 et 4 dans REAPER).
- Side chain filtré : une bande dynamique peut écouter une autre zone de fréquences que la sienne (Side Chain Low et Side Chain High).
- Écoute du side chain (casque) : fait entendre ce que la bande écoute.
- Character : Clean, Subtle ou Warm, une couleur légère sur toute la sortie de l'égaliseur, dans tous les modes.
- Surround et immersif : du mono au 9.1.6, avec le choix des enceintes par bande (Speakers).
- Panneau de bande : une seconde rangée (flèche en bas à droite) avec Attack, Release, Spectral et side chain.
- Un projet ou un preset plus ancien garde exactement le même son.

## 1.6.1 (25 déc. 2026)
- Mode Analog : filtres recalés dans les derniers cas, surtout tout en haut du spectre : Notch, Low Cut et High Cut au-dessus de 18 kHz, cloches à pente raide, Tilt Shelf à Q élevé ou à pente raide, Band Pass à toutes les pentes.
- Low Cut : bas de la pente plus juste avec un Q entre 0,3 et 0,5.

## 1.6.0 (25 déc. 2026)
- La fenêtre s'ouvre tout de suite à la bonne taille : la taille par défaut choisie, jamais une autre avant.
- Une taille changée dans une fenêtre (menu Plugin Size ou coin tiré à la souris) est gardée, à la taille exacte, et enregistrée avec le projet.
- Default Size : une taille par défaut pour ce plugin (This Plugin) ou pour tous les plugins NINE HANDS | DSP (All My Plugins). Le dernier choix gagne : il s'applique à toutes les fenêtres, dans tous les projets.
- Un preset rappelé ou une annulation ne change jamais la taille d'une fenêtre.

## 1.5.4 (25 déc. 2026)
- Mode Analog : tous les filtres sont recalés jusqu'en haut du spectre (cloches, plateaux, Low Cut, High Cut, Notch, Band Pass, All Pass, Tilt Shelf). La différence s'entend surtout au-dessus de 5 kHz, sur les coupes, les plateaux résonants, les notchs et les cloches à pente raide.
- Bandes dynamiques dans l'aigu : profitent des mêmes filtres.
- Flat Tilt avec beaucoup de gain et une fréquence basse : pente ajustée.
- Mode Analog, réglages extrêmes : Band Pass au-dessus de 20 kHz et sections très étroites plus réguliers.

## 1.5.3 (25 déc. 2026)
- Barre de presets : les flèches ◀ ▶ restent toujours affichées, même pendant un réglage, et un clic agit aussi à ce moment-là.
- Le menu des presets s'ouvre centré sur la barre.
- L'écran des presets n'est plus jamais vide.
- Taille par défaut de la fenêtre : elle est gardée dans tous les cas (projet rouvert, chaîne ou preset rappelé), et les fenêtres déjà ouvertes la suivent.
- Un preset chargé affiche tout de suite son nom, même s'il ne change qu'une ou deux bandes.
- « * » après le nom du preset aussi quand un réglage change par automation ou en MIDI.
- Potards toujours nets en rotation (plus de flou).
- Menus communs avec une majuscule à chaque mot.

## 1.5.2 (25 déc. 2026)
- Fréquences affichées dans le DAW sans chiffres inutiles sous 1 kHz (« 547.7 Hz » au lieu de « 547.7225 Hz »).
- Q affiché dans le DAW avec trois chiffres après la virgule (« 0.398 » au lieu de « 0.3976354 »).
- Menu Linear Phase : latences affichées en millisecondes entières pour Very High et Maximum.

## 1.5.1 (25 déc. 2026)
- Bandes dynamiques : attaque, retour et genou recalés à toutes les fréquences, tous les Q, toutes les formes et toutes les vitesses (différence audible surtout avec un Q très large, une attaque lente ou un plateau loin de 1 kHz).
- Bandes dynamiques dans l'aigu : largeur d'écoute plus juste jusqu'en haut du spectre.
- Mode Analog : cloches, plateaux et tilt classiques (12 dB/oct) plus justes au-dessus de 5 kHz.
- Flat Tilt : pente et phase plus régulières sur tout le spectre ; la pente est limitée pour ne jamais pousser 20 Hz ou 20 kHz de plus de 30 dB.
- Low Cut / High Cut en Brickwall : raideur de la coupure ajustée.
- Plateaux et Tilt Shelf : résonance légèrement ajustée aux Q extrêmes.

## 1.5.0 (25 déc. 2026)
- Bandes dynamiques : moteur entièrement refait (détection, genou, attaque, retour, gain). Le comportement est maintenant juste sur du bruit et de la musique, plus seulement sur un son tenu.
- Dynamics Auto : vrai seuil automatique, qui suit le niveau de la bande ; attaque et retour automatiques. C'est le réglage par défaut des nouvelles bandes (avant : un seuil fixe à −20,5 dB).
- THRESHOLD réglé à la main : la valeur affichée est le niveau de crête réel dans la bande. Tourner le potard quitte AUTO, un double-clic y revient.
- Les bandes dynamiques écoutent l'entrée du plugin : les autres bandes n'agissent plus sur leur déclenchement.
- Tilt Shelf et Flat Tilt dynamiques : déclenchement autour de leur fréquence.
- GAIN + RANGE : gain total limité à ±30 dB.
- Linear Phase : les bandes dynamiques sont elles aussi à phase linéaire (Low, Medium et High).
- Linear Phase : deux nouvelles résolutions, Very High et Maximum (bandes dynamiques fixes dans ces deux modes).
- Linear Phase : précision conservée à 88,2 / 96 kHz et au-delà ; plus de blanc au début d'un rendu ; un réglage qui bouge passe en fondu court, sans clic. Latences : 64 ms (Low), 107 ms (Medium), 192 ms (High), 363 ms (Very High) et 1,39 s (Maximum) à 48 kHz.
- Nouveaux réglages dans la liste du DAW : Processing Mode et Processing Resolution (sans automation, car ils changent la latence).
- MIDI Learn : fonctionne aussi sur tous les réglages des bandes 23 et 24.
- Au premier bloc audio, l'égaliseur est tout de suite à ses réglages (avant : montée de quelques millisecondes).
- Projets et presets des versions précédentes : les bandes dynamiques gardent leur seuil (celles en AUTO passent en manuel à −20,5 dB) ; leur réponse change un peu avec le nouveau moteur.

## 1.4.1 (25 déc. 2026)
- Cloches, plateaux, Tilt Shelf, coupes et Band Pass : pentes intermédiaires recalculées, justes à toutes les valeurs et avec tous les Q, de 0 dB/oct à Brickwall (avant : jusqu'à 1,3 dB d'écart sur les cloches raides, plus sur les plateaux résonants à fort gain).
- Low Cut / High Cut entre 6 et 12 dB/oct : le Q agit enfin sur toute sa course.
- Low Cut / High Cut en Brickwall : coupure beaucoup plus franche (−26 dB à 5 % de la fréquence de coupure, −72 dB à 11 %, plancher à −90 dB), bande utile plate à 0,02 dB près. Le Q n'a plus d'effet en Brickwall.
- Flat Tilt : la pente négative s'arrête à −26,5 dB de réglage.
- Mode Analog : coupe-bas à Q très bas ou réglés au-dessus de 15 kHz plus justes.
- Plus de claquement quand la pente passe d'une valeur classique à l'autre, ou quand plusieurs réglages sautent d'un coup (automation, preset).
- Band Pass et coupes à pente très douce : plus de poussée dans l'infra-grave quand un réglage bouge.
- Moins de charge processeur avec les cloches raides.

## 1.4.0 (24 déc. 2026)
- Low Shelf, High Shelf et Tilt Shelf : la pente est maintenant réglable, de 6 dB/oct à Brickwall (avant : toujours 12 dB/oct).
- Band Pass : pente réglable de chaque côté, de 0 (sans effet) à Brickwall.
- Q des plateaux et du Tilt Shelf : action plus progressive sur toute la course.
- Low Cut / High Cut : pentes intermédiaires (entre deux valeurs classiques) recalées, vraies pentes douces entre 0 et 6 dB/oct (à 0, la bande ne fait rien), Q très bas (sous 0,15) pris en compte, résonance presque absente en Brickwall.
- Flat Tilt : pente parfaitement droite d'un bout à l'autre du spectre (avant : limitée à cinq octaves autour de la fréquence).
- Mode Analog : plateaux et tilt résonants dans l'aigu, notch larges et passe-bande très larges nettement plus fidèles près de 20 kHz.
- Projets et presets des versions précédentes : Q et pente des plateaux, du Tilt Shelf et du Band Pass convertis à l'ouverture, le son reste le même. Le son change en revanche pour les coupes à pente intermédiaire (de 1 à 10 dB dans la partie coupée), les coupes en Brickwall avec un Q différent de 1, les coupes à Q très bas et le Flat Tilt loin de sa fréquence.

## 1.3.4 (24 déc. 2026)
- Dynamique : détecteur plus rapide ; attaque de 0,4 ms à 50 %.
- Dynamique : retour progressif en deux étages (250 et 53 ms à 50 %), qui commence dès que le niveau baisse (avant : le retour attendait que le détecteur redescende).
- Seuil Auto : −20,5 dB.

## 1.3.3 (24 déc. 2026)
- Dynamique : attaque de 2,4 ms à 50 % (1,8 ms en 1.3.2).

## 1.3.2 (24 déc. 2026)
- Dynamique : au-dessus du seuil, la bande suit le dépassement dB pour dB jusqu'à RANGE, avec un genou doux de 27 dB (avant : 1 dB pour 2 dB, genou de 6 dB).
- Seuil Auto : fixé à −20 dB dans la bande, quel que soit le niveau moyen (avant : il suivait le niveau moyen de la bande).
- Attaque plus rapide : 1,8 ms à 50 % (avant : 4 ms) ; le retour reste à 120 ms.

## 1.3.1 (24 déc. 2026)
- Pente continue : de 0 à 96 dB/oct puis Brickwall, réglable finement (molette sur la puce de pente, Maj pour un réglage fin) ; le menu garde les valeurs classiques. Les cloches suivent la pente pas à pas, les coupes aussi.
- Dynamique : seuil de −90 dB à 0 dB avec position Auto tout en haut (seuil par défaut : −20 dB), nouveaux réglages Dynamics Auto, Attack et Release (automatisables), et menu Dynamics dans le clic droit d'une bande (seuil automatique, attaque et relâchement rapides / auto / lents).
- Projets et presets des versions précédentes : pente et seuil convertis à l'ouverture.

## 1.3.0 (24 déc. 2026)
- Q : nouvelle échelle. Q = 1 donne une cloche d'une octave, une coupe sans bosse (Butterworth) et un plateau sans dépassement ; les valeurs de Q d'une cloche, d'un plateau, d'une coupe, d'un notch et d'un passe-bande ont maintenant le même sens que sur les égaliseurs de mixage courants.
- Tilt Shelf : le gain s'applique entièrement de chaque côté (−gain dans le grave, +gain dans l'aigu), avec une bascule plus douce.
- Deux nouvelles formes : Flat Tilt (pente régulière sur tout le spectre, gain / 5 dB par octave) et All Pass (ne change que la phase), avec leurs icônes.
- Cloches : réglage de pente. Jusqu'à 12 dB/oct, cloche classique ; au-delà, flancs de plus en plus raides et fond plat, jusqu'à 96 dB/oct.
- Pente par défaut des nouvelles bandes : 12 dB/oct.
- Dynamique : chaque nouvelle bande a sa dynamique prête, sans effet tant que RANGE vaut 0 dB ; DYN active la dynamique avec une plage de −6 dB si RANGE était à 0.
- Q désactivé visuellement sur Flat Tilt (sans effet).
- Projets et presets enregistrés avec une version précédente : convertis à l'ouverture, le son reste le même.

## 1.2.9 (20 déc. 2026)
- Nom de fabricant « Nine Hands DSP » au lieu de « NINE HANDS | DSP » : REAPER range désormais le plugin dans le dossier « Nine Hands DSP » (il coupait l'ancien nom au « | » et affichait « NINE HANDS »). Les projets existants retrouvent le plugin normalement.

## 1.2.8 (6 déc. 2026)
- Changement de preset : plus de ligne d'état d'une bande ni de OUTPUT (plus de 2 bandes qui bougent dans la même image).

## 1.2.7 (30 nov. 2026)
- Taille de la fenetre : a chaque ouverture d'un projet, d'une chaine ou d'un preset, la fenetre s'ouvre a la taille par defaut choisie (clic droit > Plugin size > Default size). Une taille choisie pour une seule fenetre reste valable jusqu'a la fermeture de REAPER.

