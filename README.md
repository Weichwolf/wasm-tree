# wasm-tree — prozedurale, SpeedTree-artige Baum-Bibliothek

Wiederverwendbare, datengetriebene Vegetations-Bibliothek für High-Performance-
Games (WebGL2 / GLES3, plattformneutraler C-Kern). Jede Baumart wächst biologisch
aus JSON-Parametern: Stamm, Äste und Zweige entstehen durch mesh-natives
Extrusionswachstum als ein einziges wasserdichtes, zusammenhängendes Mesh. Das
Laub ist keine Einzelblatt-Geometrie, sondern instanzierte, atlas-texturierte
**Leaf-Cards** (Blatt-Cluster) mit gewachsener Aderung (2D-Venation → Normalmap),
Alpha-Cutout und saisonaler Färbung aus dem Shader — LOD-fähig bis zum
Octahedral-Impostor.

## Architektur (Schichten)

- `src/core/` — **plattformneutraler Kern, GL-frei.**
  - `mesh_grow.{c,h}` — Wachstum: aus `MGParams` (datengetrieben aus JSON) ein
    wasserdichtes Stamm/Ast-Mesh + Blatt-/Nadel-**Ansatzpunkte** (eigene feinste
    Zweigebene, `emit_leaf_twigs`: Punkte auf der Trieboberfläche + Auswärts-
    Vektor). Kronenbasis/Shade-Prune, Quirle, Leittrieb, Tropismen.
  - `leaf_gen.{c,h}` — Blatt-/Nadelform (`LeafParams`): einfach, gelappt,
    handförmig, **gefiedert/gefingert** (compound), Nadeltrieb; 2D-Venation →
    Tangent-Space-Normalmap; `canopy_build_instances` erzeugt die Karten-Instanzen.
  - `mesh.c` — MeshBuilder (wasserdichte Tubes), Normalisierung, BBox.
- `src/render/` — `render.{c,h}`: GLES3-Renderer. Rinde, Leaf-Cards (instanziert,
  hierarchischer Wind im Vertex-Shader), Octahedral-Impostor, Boden/Himmel.
  Baumübergreifendes Instancing aller LOD-Stufen, MSAA + Alpha-to-Coverage.
- `src/platform/` — Backends.
  - `native_shots.c` — Headless-Renderer (EGL surfaceless + Mesa/llvmpipe) für die
    Bewertungs-Screenshots (Bake der Atlanten/Impostoren, LOD-Wald).
  - `wasm_app.c` — interaktiver WebGL2-Viewer (SDL3/Emscripten): lädt eine Art aus
    `species/*.json`, rendert Rinde + instanzierte Laub-Karten-Krone mit Wind;
    Leertaste/N schaltet durch die Arten. Nutzt denselben Kern + `tr_bake_leaf_atlas`
    wie das native Tool.
- `species/*.json` — Artparameter (Wuchs, Blatt, Material/Rinde, Wind), datengetrieben.
- `include/tree/tree.h` — öffentliche API (TreeMesh, TreeParams, normalize/free).
- `docs/speedtree_reference.md` — SpeedTree-Funktions-/Architekturumfang als Messlatte.

## Bauen & Rendern

```bash
./shot.sh species [art]     # Baum-/Blattdetail je Art -> assets/shots/sp_*.png
./shot.sh canopy  [art]     # Krone aus Leaf-Cards (Sommer/Herbst) + Impostor
./shot.sh forest  [art]     # LOD-Wald (154 Baeume) in ~7 Draw Calls
./shot.sh four | wire       # Wuchs-Varianten / Wireframe-Studie
./build.sh                  # WebAssembly-Build (Emscripten) -> build/index.html
./serve.sh                  # lokaler Webserver
```

`shot.sh` baut das native Headless-Tool (EGL + GLES3, Mesa-Software) und rendert
nach `assets/shots/`. Die Galerie liegt unter `web/species.html`.

## Qualitäts-Loop

Vier Bewertungs-Agents in `.claude/agents/` (Botanik, Kunst, Performance, Design)
prüfen die Ergebnisse gegen SpeedTree-Niveau (`docs/speedtree_reference.md`) und
liefern priorisierte Mängellisten, bis alle Perspektiven zufrieden sind.
