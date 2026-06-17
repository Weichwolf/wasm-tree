# SpeedTree-Referenz — Messlatte für wasm-tree

Recherchierter Funktions-/Architekturumfang von SpeedTree (Industriestandard).
Dies ist der **Benchmark**: wasm-tree gilt erst dann als "gut genug", wenn es in
jeder Dimension SpeedTree-Niveau erreicht (oder bewusst, begründet, kleiner ist).
Quellen unten. Bewertungs-Agents müssen gegen diese Liste prüfen.

## 1. SDK-Architektur (3 Laufzeit-Bibliotheken)
- **Core**: liest das SRT-Laufzeitformat → Positionen, Texcoords, **Tangenten**,
  **Billboard-Daten**, **LOD-Daten**, Material-/Textur-Referenzen, **Collision-
  Objekte**; Laufzeit-**Wind-Management**, Koordinatensystem-Konvertierung,
  Allocator-Interface, Fehlerberichte, Lizenzierung.
- **Forest**: verwaltet dynamische Wälder mit **Millionen Bäumen**, hoch
  optimiertes **Culling & LOD**, dazu dynamisches Gras + Terrain.
- **Render Interface**: abstrakte Grafikaufrufe — Shader-Loads, State-Changes,
  effizientes VBO-Rendering, **Schatten**, Beleuchtung; **Instancing-Manager**
  für Bäume, Billboards und Gras (mit Fallback ohne Instancing).
- **SRT** = vollständige Modelldefinition: Geometrie, LOD, Material/Texturen,
  Winddaten, Collision.

## 2. LOD (kontinuierlich, nicht stufig!)
SpeedTree nutzt einen **kontinuierlichen** LOD-Wert 1.0 → -1.0:
- 1.0→0.0: nahes 3D, volle Geometrie/Wind/Effekte, werden zur 0 hin **glatt
  herunterskaliert** (nicht hart umgeschaltet).
- 0.0: niedrigstes 3D.
- 0.0→-1.0: **Crossfade** 3D ↔ Billboard (3D blendet aus, Billboard ein).
- -1.0: nur noch Billboard.
- **Branch/Frond-LOD**: Polygonreduktion **plus** "outlying geometry wird zur
  Mittellinie herunterskaliert" → glatter Schwund. Vertex trägt 3D-Pos + 3D-LOD-
  Werte, interpoliert per CPU-LOD-Wert.
- **Leaf-LOD**: progressives Instancing — ein Prozentsatz der Blatt-Instanzen
  wird **glatt weggeschrumpft**, die übrigen **hochskaliert** (kein hartes
  Karten-Tauschen). LOD-Scale pro Vertex steuert das Timing.
- **Billboards**: *vertikale* Billboards (Shader wählt aus einem Array das Bild
  passend zu Azimut + Instanz-Rotation) **und** ein *Overhead/horizontal*-
  Billboard (für Aufsicht, dynamische Beleuchtung, bessere Schatten), das per
  Kamerawinkel mit den vertikalen kreuzblendet. **Alpha-to-Coverage** für glatte
  Übergänge.

## 3. Wind (hierarchisch, rein Vertex-Shader, keine Bones)
Modulare Wind-Effekte, jeder fügt Instruktionen zum Vertex-Shader hinzu; getrieben
von **per-Vertex-Daten** (Vektoren, Gewichte, Frequenzen) + Wind-State-Variablen:
- **Global Sway** (ganzer Baum)
- **Branch-Wind Level 1 + Level 2** (Hauptäste, Unteräste)
- **Leaf-Wind**: Ripple, Tumble, Twitch (Einzelblatt-Flattern/Drehen)
- **Frond-Ripple**
- **Gusts** (Böen, wandern durch den Baum) + **Rolling Wind** (zuschaltbar)
- **Per-Instanz-Wind-Signatur**: zwei Instanzen derselben Art nebeneinander wehen
  sichtbar unterschiedlich.
- **Wind-LOD**: nah voll, fern reduziert. `CWindStateMgr` treibt den Wind-State.
- Konsolidiert in `SpeedWindTree.h`, kompiliert in C++ **und** HLSL/GLSL.

## 4. Modeler / prozedurale Generierung (prozedural + manuell)
- **Generator-Hierarchie**: ein **Tree Generator** (Wurzel) → **Branch / Frond /
  Cap / Leaf / Batched-Leaf**-Generatoren. Jeder Generator = Regelwerk, das viele
  Nodes erzeugt, per Seed/Varianz variiert. "Spine" = Mittellinie eines Astes/
  Fronds.
- **Forces** (Gravitation u. a.) + Eigenschaften formen Äste: positiv = nach unten
  ziehen, negativ = nach oben; "Ancestor" = in/gegen Elternrichtung wachsen.
- **Pruning**: Freihand-Trim **und Shade-Pruning** (entfernt automatisch innen
  liegende, verschattete Äste → keine toten Innenäste).
- **Variance/Seeds** pro Generator.

## 5. Feature-Umfang (zum Vergleich des Scopes)
- **Seasons**: Frühling/Sommer/Herbst/Winter mit Blatt-**Deformation** + Material-
  Übergängen, **Material Sets**, plus **heruntergefallenes Laub am Boden**.
- **Projectors**: ray-cast prozedurale Details — Moos nur auf einer Seite, Schnee
  von oben auf Ästen (richtungsabhängig).
- **Vines**: prozedurale/physikbasierte Kletter-/Hängepflanzen.
- **Cutout Editor**: 2D-Atlas-Assemblierung; einzelne **Leaflets in
  zusammengesetzten Blättern** maskieren.
- **PBR-Materialien**, 8k-Texturen, **Fronds** (Palmen), **Batched Leaves**.
- **Collision-Objekte** pro Baum.

## 6. Gap-Analyse: wasm-tree HEUTE vs. SpeedTree (Stand fortlaufend pflegen)
| Dimension | SpeedTree | wasm-tree heute | Lücke |
|---|---|---|---|
| LOD-Übergang | kontinuierlich + AtoC-Crossfade + Instanz-Schrumpf | harte Distanzstufen 8/16 m, separate Kartensätze | **hart statt glatt; kein Fizzle/AtoC** |
| Leaf-LOD | Instanzen glatt wegschrumpfen | LOD1 = anderer, kleinerer Satz | **kein smooth shrink** |
| Billboard | vertikales Array **+ Overhead** + AtoC | nur Hemi-Octahedral, harte Zelle | **kein Overhead, kein Zell-Blend, kein AtoC** |
| Wind | hierarchisch (sway+branch1/2+leaf ripple/tumble+gust+rolling+Signatur) | ein sin()-Sway pro Karte | **flach; keine Hierarchie/Böen/Signatur** |
| Instancing | Bäume/Billboards/Gras instanziert, Culling | Karten je Baum instanziert; Rinde+Impostor baumübergreifend instanziert; **kein Frustum-Culling** | **Karten-LOD noch je Baum; kein Culling** |
| Schatten | ja | nein | **fehlt** |
| Pruning | Shade-Pruning (Innenäste weg) | nein | **fehlt → sichtbares Innenskelett** |
| Seasons | Deformation+Material-Sets+Bodenlaub | Farb-Ramp im Shader | **nur Farbe** |
| Collision | ja | nein | out of scope? |
| Fronds/Vines/Projectors | ja | nein | Scope-Lücken |

## Quellen
- https://docs.speedtree.com/doku.php?id=sdk_organization
- https://docs.unity3d.com/speedtree-runtime-sdk/manual/level-of-detail.html
- https://docs.speedtree.com/doku.php?id=wind_overview
- https://docs.speedtree.com/doku.php?id=generators
- https://docs9.speedtree.com/modeler/doku.php?id=branch_generator
- https://blog.unity.com/engine-platform/speedtree-9-5 (Projectors, Seasons, Vines)
- https://unity.com/products/speedtree
