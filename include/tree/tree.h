// libtree — prozedurale Baum-Generierung (SpeedTree-artig) fuer Games.
//
// Oeffentliche API. Der Kern ist plattformunabhaengig: Generatoren erzeugen aus
// TreeParams ein TreeMesh (Stamm/Aeste + Blaetter). Backends (Native-Headless via
// EGL, oder WASM/WebGL2 via SDL3) rendern das Mesh.
//
// Generatoren sind ein Plugin-System: jede .c in src/generators/ registriert sich
// selbst (TREE_REGISTER_GENERATOR). Jeder Generator zielt auf eine echte Baumart.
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

// Steuerparameter eines Generators. Generatoren setzen sinnvolle Defaults pro Art;
// Varianten entstehen durch Veraendern einzelner Felder (+ Seed).
typedef enum { TREE_LEAF_NONE = 0, TREE_LEAF_BROAD = 1, TREE_LEAF_NEEDLE = 2 } TreeLeafStyle;

typedef struct {
    unsigned seed;

    // Struktur
    int   levels;               // Rekursionstiefe (Verzweigungsordnungen)
    float trunk_length;         // Laenge der Stamm-/Startachse
    float trunk_radius;         // Basisradius
    float length_falloff;       // Kind-Laenge = Laenge * length_falloff
    float taper;                // Radius am Astende / Astanfang (0..1)
    float pipe_exp;             // Pipe-Model-Exponent (~2.0..2.6)
    float min_radius;           // unter diesem Radius wird abgebrochen

    int   children_min, children_max; // Verzweigungen je Astende (Endgabel)
    float lateral_density;      // 0..1: Wahrscheinlichkeit Seitentrieb je Internodium
    float lateral_ratio;        // Radius-/Laengenanteil eines Seitentriebs
    float branch_angle;         // Grad: Abspreizung der Kinder von der Elternachse
    float branch_angle_var;     // Grad: Streuung darauf
    float roll_jitter;          // Grad: azimutale Streuung
    int   segments_per_branch;  // Unterteilungen je Ast (Glaette/KrMmung)
    float wander;               // Grad je Segment: zufaelliges Schlaengeln
    float phototropism;         // 0..1: Biegung nach oben (+y)
    float gravitropism;         // 0..1: Durchhaengen (-y), wirkt staerker bei duennen Aesten
    float trunk_lean;           // Grad: anfaengliche Neigung des Stamms
    float bare_trunk_frac;      // 0..1: unterer Stammanteil ohne Seitentriebe
    float cone;                 // 0..1: Seitentriebe nach oben kuerzer (Kegelform)

    // Leittrieb (apikale Dominanz): ein Kind setzt die Achse fast gerade fort
    int   has_leader;           // 1 = Leittrieb fortsetzen (Tanne, Birke)
    float leader_angle;         // Grad: Abweichung des Leittriebs
    float leader_falloff;       // Laengenfaktor des Leittriebs

    // Blaetter
    TreeLeafStyle leaf_style;
    int   leaf_shape;           // 0 ovat 1 lanzettlich 2 gelappt 3 gezaehnt
    float leaf_size;
    float leaf_radius;          // Blaetter ab Astradius < leaf_radius
    int   foliage_along;        // 1 = Laub/Nadeln entlang der Triebe (Nadelbaeume)

    // Shading (an die Shader durchgereicht)
    float bark_color[3];
    float bark_color2[3];       // Farbe in den Furchen
    float bark_freq;            // Rindenmuster-Frequenz
    float bark_ridge;           // 0..1: vertikale Furchen vs. Schuppen
    int   bark_style;           // 0 = Furchen (Eiche/Kiefer); 1 = Birke (hell + Lentizellen)
    float leaf_color[3];
    float leaf_color2[3];       // Variation
    float wind_amp;             // Wind-Auslenkung der Laubkarten (0 = still)
    float wind_freq;            // Wind-Frequenz
} TreeParams;

typedef struct TreeGenerator {
    const char* name;           // kurzer Schluessel, z.B. "birch"
    const char* species;        // lesbar, z.B. "Betula pendula / Haengebirke"
    const char* description;    // was der Generator anstrebt
    void (*default_params)(TreeParams* out);
    void (*build)(const TreeParams* p, TreeMesh* out);
} TreeGenerator;

// --- Plugin-Registry --------------------------------------------------------
void                  tree_register_generator(const TreeGenerator* g);
int                   tree_generator_count(void);
const TreeGenerator*  tree_generator_at(int i);
const TreeGenerator*  tree_generator_find(const char* name);

// Auto-Registrierung: jede Generator-Datei nutzt dieses Makro mit dem Namen der
// TreeGenerator-Struktur (ohne &).
#define TREE_REGISTER_GENERATOR(gen)                                           \
    __attribute__((constructor)) static void tree__autoreg_##gen(void) {       \
        tree_register_generator(&gen);                                         \
    }

// --- Generischer Wuchs (von Generatoren genutzt) ----------------------------
// Baut aus TreeParams ein TreeMesh mit dem eingebauten rekursiven Grower.
void tree_build_generic(const TreeParams* p, TreeMesh* out);

void tree_mesh_free(TreeMesh* m);

// Normalisiert das Mesh: Basis in den Ursprung (y_min=0), in x/z zentriert, auf
// Hoehe 1 skaliert. Ausgabe ist damit artunabhaengig einheitlich.
void tree_normalize(TreeMesh* m);

#ifdef __cplusplus
}
#endif
#endif // TREE_H
