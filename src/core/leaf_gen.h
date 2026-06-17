// Separater Blatt-/Nadel-Generator. 2D-Silhouette per subdivide+extrude entlang
// der Mittelrippe (wie beim Ast: Station fuer Station vorwaerts, Breite = Profil),
// danach Faltung + Laengskruemmung. Vorerst nur Form/Silhouette; Adern spaeter im
// Shader. Parameter kommen aus dem Species-JSON (Schluessel mit Praefix "leaf_").
#ifndef TREE_LEAF_GEN_H
#define TREE_LEAF_GEN_H
#include "tree/tree.h"

typedef enum { LEAF_BROAD=0, LEAF_NEEDLE=1, LEAF_PALMATE=2 } LeafKind;

typedef struct {
    int   kind;           // LeafKind
    int   segments;       // Stationen entlang der Mittelrippe (subdivide)
    float length;         // Blattlaenge
    float width;          // max Halbbreite als Anteil der Laenge
    float widest;         // 0..1 Position der breitesten Stelle (Eiform/Ellipse)
    float base_fill;      // 0 spitze .. >0 geohrte/herzfoermige Basis
    float tip;            // 0 rund .. 1 lang ausgezogen (zugespitzt)
    int   lobes;          // fiederlappig (Eiche); 0 = ganzrandig
    float lobe_depth;     // 0..1 Lappentiefe
    float serration;      // 0..1 Saegezahn am Rand
    float fold;           // V-Faltung entlang der Mittelrippe
    float curve;          // Laengskruemmung
    int   palmate_lobes;  // bei LEAF_PALMATE (Ahorn)
    float palmate_spread; // Grad: halber Faecherwinkel
    float needle_width;   // Halbbreite der Nadel (Anteil der Laenge)
    // Aderung (fuer Normalmap-Bake)
    float midrib;         // Staerke der Mittelrippe
    int   vein_count;     // Anzahl Seitenadern je Seite
    float vein_angle;     // Grad: Abzweigwinkel der Seitenadern von der Mittelrippe
    float vein_strength;  // Staerke der Seitenadern
} LeafParams;

void leaf_default(LeafParams* p);
void leaf_build(const LeafParams* p, TreeMesh* out);   // fuellt leaf_v / leaf_i

// Backt die Blattstruktur/Aderung als Tangent-Space-Normalmap (RGBA: xyz=Normale,
// a=Adern-Maske) in den UV-Raum des Blattmeshes. rgba muss W*H*4 Bytes haben.
void leaf_bake_normalmap(const LeafParams* p, unsigned char* rgba, int W, int H);

#endif
