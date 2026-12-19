# HARFANG Splat Viewer — Feuille de route de développement

**Objectif de la v1** — Ouvrir une capture 3D Gaussian Splatting, l’examiner en temps réel, réduire son poids, comparer le résultat à l’original et réexporter la variante choisie. Une seule fenêtre, un seul document, aucun projet HARFANG à créer.

**Décision d’architecture** — Le viewer est une application C++14 autonome. HARFANG est d’abord compilé et installé comme **SDK C++**. Un second projet CMake consomme exclusivement les cibles installées `hg::`. Les outils de conversion sont des exécutables séparés. HARFANG Studio sert de référence visuelle.

Le [guide d’intégration du SDK](INTEGRATION_SDK.md) donne les commandes de construction, le contrat entre les deux projets et les essais réalisés sur macOS ARM64. Les jalons ci-dessous décrivent le travail à réaliser dans le dépôt du viewer.

## Parcours utilisateur

1. **Open…** ouvre un fichier local. Le viewer cadre la capture et indique son format, son nombre de splats et son degré d’harmoniques sphériques (SH).
2. **Optimize** lance le calcul demandé. Par exemple, saisir `50000` dans **Max splats** pour une plante de 113 648 splats. Le degré SH d’origine est conservé par défaut.
3. **Original / Optimized** alterne entre les deux versions sans déplacer la caméra. Le nombre réel de splats, le poids et le temps de rendu permettent de juger le gain. Vérifier notamment les contours et les détails fins en mouvement.
4. **Export As…** indique la variante à écrire, le format et les pertes éventuelles. Le nom proposé est par exemple `plant-50000.ply`. Après export, **Open Exported File** permet de contrôler le fichier.

L’utilisateur peut aussi convertir l’original sans l’optimiser. Un nouvel essai repart toujours de la source. Une opération échouée ou annulée conserve la dernière version valide.

## Jalons et critères de passage

| Jalon | Livraison attendue | Démonstration de fin de jalon |
| --- | --- | --- |
| **M0 · SDK et outils** | Deux constructions indépendantes, paquet de shaders, test C++14 automatisé. | Dans un environnement sans les dépôts HARFANG, Studio ni FABGen, configurer, lier et lancer le test avec le seul SDK installé. Compiler les shaders avec les outils distribués. |
| **M1 · Premier affichage** | Fenêtre, Dear ImGui, pipeline Forward classique, caméra orbitale et chargement HGS2. | Un `plant.hgs` est visible. Orbite, zoom, recadrage, redimensionnement, HiDPI et fermeture fonctionnent. Une erreur de shader est lisible. |
| **M2 · Ouverture des sources** | Sélecteur natif, import asynchrone PLY/SPLAT/SPZ, statistiques et diagnostics. | Ouvrir successivement les trois formats, puis un fichier tronqué. La dernière capture valide reste visible et aucun fichier voisin de la source n’est créé. |
| **M3 · Optimisation** | Budget, plafond SH, GaussSimplify, annulation et comparaison à caméra fixe. | Passer de 113 648 à 50 000 splats sur Houseplant. Relancer avec un autre budget depuis l’original. Vérifier SH3 et anticrénelage sur Saari. |
| **M4 · Première version utilisable** | Export de l’original ou du résultat en PLY et HGS2. | Rouvrir les deux fichiers. Contrôler effectif, repère, couleur, SH et anticrénelage. Un échec d’écriture laisse la destination intacte. |
| **M5 · Formats d’échange** | Export SPLAT et SPZ v3, avertissements de perte et validation croisée. | Relire chaque sortie dans HARFANG et dans un lecteur indépendant. Confirmer la perte de SH du SPLAT et la conservation du drapeau d’anticrénelage du SPZ. |
| **M6 · Version 1.0** | Paquets autonomes, tests de régression et guide utilisateur en anglais. | Sur chaque plateforme annoncée, installer hors de l’arborescence de développement, ouvrir, optimiser, exporter et rouvrir sans SDK ni connexion réseau. |

**Ordre proposé** — M0 à M4 forment le premier parcours complet. Dès M2, tester l’encodage SPZ sur un petit jeu connu pour lever le risque de M5. Valider d’abord macOS Apple Silicon / Metal, puis Windows x64 / Direct3D 11. Ces plateformes suivent les références locales du moteur.

## Formats de la v1

| Format | Ouverture | Réexport prévu | Limites à présenter dans l’interface |
| --- | --- | --- | --- |
| `.ply` gaussien | M2 · Graphdeco/Postshot, binaire little-endian 1.0, propriétés `float`, SH0 à SH3 | M4 · PLY gaussien float32 | Refuser un maillage, un PLY ASCII ou des bandes SH incomplètes. Préserver les attributs gaussiens et le commentaire d’anticrénelage. Les propriétés arbitraires du fichier source ne sont pas garanties. |
| `.splat` | M2 · 32 octets par splat, sans en-tête | M5 · même disposition | Couleur de base uniquement (SH0), RGBA et rotation sur octets. Pas de drapeau d’anticrénelage. Avertir avant toute perte. |
| `.spz` | M2 · gzip v2/v3 sans extensions, SH0 à SH3 | M5 · gzip v3 | Format quantifié. Préserver axes, degré SH choisi et anticrénelage. Refuser explicitement v1, v4, extensions et SH4 avec ce SDK. |
| `.hgs` | M1 · HGS2 natif | M4 · HGS2 float32 ou quantifié | Les versions HGS0/HGS1 nécessitent une reconversion depuis la source. Un HGS déjà réduit ou quantifié ne permet pas de retrouver les données perdues. |

Le SDK fournit les lecteurs et l’écriture HGS2. **L’écriture des trois formats d’échange reste un chantier du viewer.** Un changement d’extension de la sortie de `gsplatc` produirait toujours un HGS2.

## Interface Dear ImGui

Tous les libellés, infobulles, raccourcis affichés, messages et dialogues propres à l’application sont en anglais. Les dialogues système suivent la langue de l’OS.

```text
 File    View    Help                                    plant.splat
 ────────────────────────────────────────────────────────────────────
 [Original] [Optimized]   [Frame All]  [Reset View]  │ Inspector
                                                    │
                                                    │ Source
                                                    │   SPLAT · SH 0
                                                    │   113,648 splats
                  3D viewport                       │
                                                    │ Optimize
                                                    │   Max splats   50000
                                                    │   Method       GaussSimplify
                                                    │   SH degree    Original
                                                    │   [Optimize]  [Reset]
                                                    │
                                                    │ Result
                                                    │   50,000 splats  −56%
                                                    │   [Export As…]
 ────────────────────────────────────────────────────────────────────
 Ready      Original 113,648      Optimized 50,000       Frame  — ms
```

- **Aspect Studio** — Fond graphite `#1D2024`, champs `#2B2F35`, texte `#E8EBEF`, accent bleu `#19A3F4`, angles quasi droits et séparateurs fins. Recalculer les tailles depuis les dimensions logiques au changement de densité. Utiliser uniquement le Dear ImGui livré par le SDK.
- **Navigation** — Glisser à gauche pour orbiter, au milieu ou à droite pour déplacer la vue, molette pour zoomer, `F` pour cadrer et `R` pour rétablir la vue. Suspendre les commandes 3D quand ImGui capture les entrées. `Ctrl/Cmd+O` ouvre un fichier.
- **États** — À vide, afficher **Open Gaussian Splat…**. Pendant un traitement, montrer l’étape, le temps écoulé et **Cancel**. Si les paramètres changent, identifier le dernier résultat par ses valeurs effectives. Une prévisualisation en points éventuelle reste explicitement identifiée **Points (debug)**.
- **Comparaison** — Conserver cadrage, champ de vision, fond, orientation et réglages de rendu communs. Afficher une seule variante à la fois. Distinguer taille du fichier source, taille de l’export réel et mémoire GPU estimée. Un fichier plus petit ne garantit pas une meilleure cadence.

## Choix techniques par étape

### M0–M1 · Isoler le moteur et afficher une capture

- Fournir au projet trois entrées versionnées séparément du code du viewer, à savoir le paquet `cppsdk`, la distribution `assetc` avec sa chaîne d’outils et les shaders du paquet `core` correspondant. Ne référencer ni les répertoires sources ni les bibliothèques internes de Studio ou du moteur.
- Créer une scène minimale, une caméra perspective pilotée par `hg::TrackballController`, un nœud `GaussianSplat` et un `hg::SceneGaussianSplatRenderContext` persistant. Utiliser `hg::CreateForwardPipeline()` et la surcharge de `hg::SubmitSceneToPipeline` qui reçoit ce contexte.
- Charger le HGS2 par `hg::LoadGaussianSplatAssetFromFile`. Conserver son fichier tant que la ressource peut le relire. Cadrer sur les bornes, sans modifier les coordonnées exportées. Afficher les diagnostics de rendu, notamment si le GPU ne prend pas en charge les shaders de calcul.
- Après la passe Forward, soumettre ImGui avec l’identifiant de vue libre puis appeler `bgfx::frame()` une seule fois. À la fermeture, libérer contexte, ressources, pipeline et ImGui avant l’arrêt du rendu.

### M2–M3 · Conserver l’original et produire une variante

```text
 PLY / SPLAT / SPZ ── gsplatc ───────────────────────► original.hgs (float32)
 Source inchangée  ── gsplatc + gauss_simplify ─────► optimized.hgs (float32)
 HGS2 existant     ── lecture directe ───────────────► original
 Variante choisie  ── lecture CPU par le SDK ────────► export vérifié
```

1. Utiliser `assetc` pour les ressources de l’application au moment de la construction. Pour un fichier utilisateur isolé, invoquer directement son convertisseur `gsplatc` dans un espace temporaire privé. Aucun balayage du dossier utilisateur, aucune écriture de `.meta` à côté de la capture.
2. Conserver un original et au plus un résultat actif. Donner à chaque calcul son propre chemin et un numéro de génération. Ignorer un résultat périmé après annulation ou changement de document. Lancer les processus hors du fil de rendu, transmettre les arguments sans interpréteur de commandes, capturer leurs erreurs et nettoyer les temporaires. Réserver la manipulation de la scène et du GPU au fil principal.
3. **Max splats** vaut `0` par défaut, soit tous les splats. Une cible au moins égale à l’effectif courant ne demande aucune fusion. Pour une réduction effective, sélectionner par défaut le fork HARFANG de GaussSimplify. **Uniform** est une option rapide explicite. Un réducteur absent ou en échec ne doit jamais provoquer un changement de méthode silencieux.
4. **SH degree** limite les bandes conservées, de 0 au degré source. Ne pas inventer de coefficients. Réserver la quantification HGS à l’export final. Pour isoler l’effet de la réduction, conserver le degré initial lors de la première comparaison.
5. Pour optimiser un HGS2 ouvert directement, lire les attributs disponibles et passer par le PLY float32 de M4, car `gsplatc` n’accepte pas le HGS en entrée. Réappliquer au résultat HGS la provenance, l’état de normalisation et l’anticrénelage du modèle importé. Le budget porte sur son effectif disponible.

**Limites à anticiper** — Au plus 2 097 152 splats retenus et 512 Mio de données canoniques déployées par modèle. À SH3, les 304 octets par splat ramènent ce dernier plafond à 1 766 022 splats. La fusion externe doit pouvoir importer la source complète au degré demandé. En cas de dépassement, proposer explicitement un degré inférieur ou un échantillonnage uniforme plafonné. Identifier cet aperçu comme réduit et ne jamais le présenter comme l’original intégral.

### M4–M5 · Réexporter ce qui a été choisi

Lire la variante validée via `hg::ReadGaussianSplatDataFromFile`. L’export utilise les attributs de `hg::GaussianSplatData`, indépendamment de la caméra et des réglages d’affichage.

- **PLY** — Écrire les centres, les couleurs de base, les coefficients `f_rest_*` ordonnés par canal, les échelles logarithmiques, l’opacité en logit borné, les quaternions WXYZ et `comment postshot.anti_aliasing=0|1`. Reproduire ce contrat avec les types publics du SDK. La fonction interne `WriteInterchange` de `gsplatc` n’est pas une API installée.
- **HGS2** — Utiliser `hg::WriteGaussianSplatDataToFile`. Proposer **Compact** (quantifié) et **Float32**. Présenter le poids effectivement obtenu et les erreurs de quantification disponibles.
- **SPLAT** — Écrire les positions et échelles linéaires float32 little-endian, le RGBA dérivé de la couleur de base et de l’opacité, puis la rotation WXYZ compactée. Contrôler une taille de `32 × N` octets et signaler les couleurs hors plage.
- **SPZ** — Qualifier en priorité la sortie gzip v3 du fork installé, à effectif inchangé et sans élagage. L’essai local révèle une perte du drapeau d’anticrénelage. Le restaurer depuis la variante et contrôler les attributs après relecture. Si la conversion modifie la géométrie au-delà de la quantification attendue, utiliser un encodeur v3 isolé. Ne jamais relancer une réduction lors d’un export.

Écrire dans un fichier temporaire voisin de la destination, le relire avec le lecteur correspondant puis le publier par remplacement atomique confirmé. Refuser une destination identique à la source, y compris via un alias de fichier. En cas d’échec, conserver le fichier précédent et afficher une erreur exploitable.

## Recette de la v1

- [ ] Installer le viewer sur une machine dépourvue des sources et du SDK de développement. Tester un chemin avec espaces et caractères accentués.
- [ ] Parcourir chaque format d’entrée, avec et sans optimisation. Vérifier `0 = all`, une réduction effective, une cible excessive, une annulation et un réducteur manquant.
- [ ] Rouvrir chaque format exporté. Sur un jeu asymétrique connu, vérifier l’effectif, les axes, l’opacité, les rotations équivalentes au signe près, les bandes SH et l’anticrénelage selon les capacités du format.
- [ ] Comparer des vues fixes et une orbite sur Houseplant (SH0) et Saari (SH3). Mesurer temps d’ouverture et de réduction, taille finale, mémoire et temps par image sur la même machine. Examiner les silhouettes, les trous et les changements de couleur selon l’angle.
- [ ] Vérifier les échecs de lecture, la saturation du disque, une destination protégée et la fermeture pendant un calcul. Contrôler que les originaux restent inchangés.

**Après la v1** — Évaluer le traitement par lots, le recadrage spatial et les transformations à appliquer à l’export. L’édition de scènes, l’entraînement de captures et le pipeline Forward AAA restent hors du parcours initial.
