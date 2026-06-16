# Generator: `birch` — Betula pendula (Hängebirke)

## Zielbild
Schlanker, heller Stamm mit klarem astfreien unteren Bereich; ein durchgehender
Leittrieb; lockere, leicht **überhängende** feine Zweige; kleines, helles Laub.
Charakteristisch: weißliche Rinde mit dunklen Querbändern (Lentizellen) — noch nicht
im Shader umgesetzt.

## Parameter-Kern (siehe `src/generators/gen_birch.c`)
- `levels 7`, `trunk_length 4.2`, `trunk_radius 0.15`
- `lateral_density 0.72`, `lateral_ratio 0.55` (monopodial: Seitentriebe entlang der Achse)
- `branch_angle 48°`, `phototropism 0.55`, `gravitropism 0.85` (überhängende Spitzen)
- `bare_trunk_frac 0.38` (klarer unterer Stamm)
- `min_radius 0.012` (feinste Triebe werden durch Laubkarten ersetzt, nicht modelliert)
- Laub: `TREE_LEAF_BROAD`, `leaf_size 0.16`

## Iterationen (was probiert wurde)
1. **v1 — naive Rekursion, Verzweigung nur am Astende.** Ergebnis: viel zu licht,
   "Lutscher"-Blätter, Krone hing unter die erste Gabel. → verworfen.
2. **v2 — monopodialer Wuchs + Phyllotaxis (137,5° golden angle).** Seitentriebe
   entstehen an jedem Internodium statt im Büschel an der Spitze. Sofort deutlich
   dichter und natürlicher, aber Form wie ein runder Strauch (~490k Tris).
3. **v3 — `bare_trunk_frac`.** Erster Versuch wirkungslos: Stamm hatte zu wenige
   Segmente, um einen astfreien Abschnitt auszuschneiden.
4. **v4 — tiefenabhängige Segmentzahl** (`segments_per_branch - depth`): Stamm fein,
   Zweige grob. Jetzt klarer Stamm + volle Krone — aber ~900k Tris, untragbar.
5. **v5 (aktuell) — Polycount-Kontrolle nach SpeedTree-Prinzip.** Feinste Triebe
   (`radius < min_radius`) werden nicht mehr als Tubes modelliert, sondern durch
   dichtere **Laub-Büschel** (6 gekreuzte Karten je Cluster) an den Astspitzen
   ersetzt; Blätter nur noch an Spitzen statt an jedem Internodium; Ring-Seiten
   min. 4. Ergebnis: **~37k Tris Geometrie + ~7k Tris Laub** bei vergleichbarer
   Optik.

## Offen / nächste Schritte
- Birken-**Rinden-Shader**: weiß + dunkle horizontale Lentizellen-Bänder.
- Bessere **Blattform** (ovat/gezähnt statt Kreis) und feinere Verteilung.
- LOD-Stufen (Tube→Karte→Billboard) für den Games-Einsatz.
