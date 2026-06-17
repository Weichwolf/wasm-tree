// Separater Blatt-/Nadel-Generator. 2D-Silhouette per subdivide+extrude entlang
// der Mittelrippe (wie beim Ast: Station fuer Station vorwaerts, Breite = Profil),
// danach Faltung + Laengskruemmung. Vorerst nur Form/Silhouette; Adern spaeter im
// Shader. Parameter kommen aus dem Species-JSON (Schluessel mit Praefix "leaf_").
#ifndef TREE_LEAF_GEN_H
#define TREE_LEAF_GEN_H
#include "tree/tree.h"

typedef enum { LEAF_BROAD=0, LEAF_NEEDLE=1, LEAF_PALMATE=2,
               LEAF_PINNATE=3,           // gefiedert (Esche, Eberesche): Blaettchen an Rachis
               LEAF_PALMATE_COMPOUND=4   // handfoermig gefingert (Rosskastanie)
             } LeafKind;

typedef struct {
    int   kind;           // LeafKind
    int   segments;       // Stationen entlang der Mittelrippe (subdivide)
    float length;         // Blattlaenge
    float width;          // max Halbbreite als Anteil der Laenge
    float widest;         // 0..1 Position der breitesten Stelle (Eiform/Ellipse)
    float base_fill;      // 0 spitze .. >0 geohrte/herzfoermige Basis
    float base_skew;      // 0..1 asymmetrische Blattbasis (Ulme: eine Seite hoeher/voller)
    float tip;            // 0 rund .. 1 lang ausgezogen (zugespitzt)
    int   lobes;          // fiederlappig (Eiche); 0 = ganzrandig
    float lobe_depth;     // 0..1 Lappentiefe
    float serration;      // 0..1 Saegezahn am Rand
    float fold;           // V-Faltung entlang der Mittelrippe
    float curve;          // Laengskruemmung
    int   leaflets;       // Anzahl Fiederpaare (PINNATE) bzw. Finger (PALMATE_COMPOUND)
    int   palmate_lobes;  // bei LEAF_PALMATE (Ahorn)
    float palmate_spread; // Grad: halber Faecherwinkel
    float needle_width;   // Halbbreite der Nadel (Anteil der Laenge)
    float needle_len;     // Nadellaenge als Anteil der Trieblaenge (Pinus lang, Picea kurz)
    float needle_fwd;     // 0..1: Vorwaertsneigung (hoch=buschig vorwaerts; niedrig=flacher Kamm)
    // Aderung (fuer Normalmap-Bake)
    float midrib;         // Staerke der Mittelrippe
    int   vein_count;     // Anzahl Seitenadern je Seite
    float vein_angle;     // Grad: Abzweigwinkel der Seitenadern von der Mittelrippe
    float vein_strength;  // Staerke der Seitenadern
    // Krone (Leaf-Cards), relativ zur normalisierten Baumhoehe (=1)
    float card_w, card_h; // Kartengroesse
    int   cards_per_point;// Karten je Blatt-Ansatzpunkt
    int   card_budget;    // LOD0-Obergrenze Karten/Baum
} LeafParams;

void leaf_default(LeafParams* p);
void leaf_build(const LeafParams* p, TreeMesh* out);   // fuellt leaf_v / leaf_i

// Backt die Blattstruktur/Aderung als Tangent-Space-Normalmap (RGBA: xyz=Normale,
// a=Adern-Maske) in den UV-Raum des Blattmeshes. rgba muss W*H*4 Bytes haben.
void leaf_bake_normalmap(const LeafParams* p, unsigned char* rgba, int W, int H);

// Baut aus den Blatt-Ansatzpunkten (je 6 floats pos+dir) eine Krone aus
// Karten-Quads (Leaf-Cards) ins leaf_v/leaf_i von out. Jede Karte traegt die
// Blatt-Atlastextur; uv=(0,0)..(1,1), Normale = Auswaertsrichtung (Blob).
void canopy_build(const float* leaf_pts, int npts, float card_w, float card_h,
                  int cards_per_point, unsigned seed, TreeMesh* out);

// Wie canopy_build, aber als Instanz-Daten fuer GPU-Instancing: je Karte 12 floats
// pos(3) fwd(3) right(3) size(2=w,h) phase(1). *out_inst per malloc, *out_count=Anzahl.
#define TREE_CARD_FLOATS 12
void canopy_build_instances(const float* leaf_pts, int npts, float card_w, float card_h,
                            int cards_per_point, int card_budget, int leaf_kind, unsigned seed,
                            float** out_inst, int* out_count);

#endif
