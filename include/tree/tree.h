// libtree — prozedurale Baum-Generierung (SpeedTree-artig) fuer Games.
//
// Oeffentliche API. Der Kern ist plattformunabhaengig und datengetrieben: der
// Wuchs entsteht aus MGParams (src/core/mesh_grow.h), die pro Baumart aus
// species/*.json gefuellt werden (mg_build -> TreeMesh aus Stamm/Aesten + Laub-
// Ansatzpunkten). TreeParams (unten) traegt nur die Render-/Shading-Werte
// (Rinde, Blattfarbe, Wind). Backends (Native-Headless via EGL, oder WASM/WebGL2
// via SDL3) rendern das TreeMesh.
#ifndef TREE_H
#define TREE_H

#ifdef __cplusplus
extern "C" {
#endif

#define TREE_BARK_FLOATS 11   // pos(3) nrm(3) uv(2) tan(3) — Interleaved Vertexformat
#define TREE_LEAF_FLOATS 8    // pos(3) nrm(3) uv(2)

typedef struct { float x, y, z; } TreeV3;

// Ergebnis-Mesh. Stamm/Aeste als Dreiecksnetz, Blaetter als separates Netz.
typedef struct {
    float*    bark_v;        // TREE_BARK_FLOATS je Vertex
    int       bark_vcount;   // Anzahl Vertices
    unsigned* bark_i;        // Indizes
    int       bark_icount;

    float*    leaf_v;        // TREE_LEAF_FLOATS je Vertex (Karten-Quads / Einzelblatt)
    int       leaf_vcount;
    unsigned* leaf_i;
    int       leaf_icount;

    float*    leaf_pts;      // Blatt-Ansatzpunkte: je 6 floats pos(3) dir(3)
    int       leaf_pt_count;

    TreeV3    bb_min, bb_max; // Bounding Box (fuer Kamera-Framing)
} TreeMesh;

// Render-/Shading-Parameter eines Baums (an die Shader durchgereicht). Die
// eigentlichen Wuchsparameter liegen in MGParams (src/core/mesh_grow.h); der
// Wuchs ist datengetrieben ueber species/*.json. TreeParams traegt nur, was die
// Shader brauchen (Rinde, Blattfarbe, Wind).
typedef struct {
    // Rinde
    float bark_color[3];
    float bark_color2[3];       // Farbe in den Furchen
    float bark_freq;            // Rindenmuster-Frequenz
    float bark_ridge;           // 0..1: vertikale Furchen vs. Schuppen
    int   bark_style;           // 0 = Furchen (Eiche/Kiefer); 1 = Birke (hell + Lentizellen)
    float leaf_color[3];        // multiplikative Blatt-Toenung (1,1,1 = neutral)
    float wind_amp;             // Wind-Auslenkung der Laubkarten (0 = still)
    float wind_freq;            // Wind-Frequenz
    int   evergreen;            // 1 = immergruen (keine Herbstfaerbung)
} TreeParams;

void tree_mesh_free(TreeMesh* m);

// Normalisiert das Mesh: Basis in den Ursprung (y_min=0), in x/z zentriert, auf
// Hoehe 1 skaliert. Ausgabe ist damit artunabhaengig einheitlich.
void tree_normalize(TreeMesh* m);

#ifdef __cplusplus
}
#endif
#endif // TREE_H
