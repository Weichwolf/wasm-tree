// Interne Helfer: RNG + MeshBuilder (waechst dynamisch, emittiert Tubes/Blaetter).
#ifndef TREE_PRIV_H
#define TREE_PRIV_H
#include "vmath.h"
#include "tree/tree.h"

// --- Deterministischer RNG (xorshift32) -------------------------------------
typedef struct { unsigned s; } Rng;
static inline void  rng_seed(Rng* r, unsigned s){ r->s = s ? s : 0x9e3779b9u; }
static inline unsigned rng_u32(Rng* r){ unsigned x=r->s; x^=x<<13; x^=x>>17; x^=x<<5; r->s=x; return x; }
static inline float rng_f(Rng* r){ return (rng_u32(r) >> 8) * (1.0f/16777216.0f); } // [0,1)
static inline float rng_pm(Rng* r){ return rng_f(r) * 2.0f - 1.0f; }                 // [-1,1)
static inline int   rng_range(Rng* r, int lo, int hi){ return lo + (int)(rng_u32(r) % (unsigned)(hi-lo+1)); }

// --- MeshBuilder ------------------------------------------------------------
typedef struct {
    float*    bv; int bvc, bvcap;   // bark verts (floats)
    unsigned* bi; int bic, bicap;
    float*    lv; int lvc, lvcap;   // leaf verts (floats)
    unsigned* li; int lic, licap;
    V3 bbmin, bbmax;
} MeshBuilder;

void mb_init(MeshBuilder* mb);
// Generische, wasserdichte Geometrie: Vertex anlegen (gibt Index zurueck) + Tri.
unsigned mb_vert(MeshBuilder* mb, V3 p, V3 n, float u, float v, V3 tan);
void     mb_tri(MeshBuilder* mb, unsigned a, unsigned b, unsigned c);
// Blatt-Buffer (pos,nrm,uv): Vertex anlegen (gibt Index) + Dreieck.
unsigned mb_lvert(MeshBuilder* mb, V3 p, V3 n, float u, float v);
void     mb_ltri(MeshBuilder* mb, unsigned a, unsigned b, unsigned c);
// Tube-Segment (Kegelstumpf) von a(rad ra) nach b(rad rb). ref = Up-Referenz fuer
// die Ringorientierung (entlang eines Astes konstant halten -> keine Verdrehung).
// v0/v1 = Texturkoordinate entlang des Astes. sides = Ringaufloesung.
void mb_segment(MeshBuilder* mb, V3 a, float ra, V3 b, float rb, V3 ref,
                float v0, float v1, int sides);
// Blatt-Cluster an pos, ausgerichtet an dir/up. style: TREE_LEAF_BROAD/NEEDLE.
void mb_leaf(MeshBuilder* mb, Rng* rng, V3 pos, V3 dir, V3 up, float size, int style);
// Uebergibt die Buffer ans TreeMesh (Ownership wandert; MeshBuilder danach leer).
void mb_finish(MeshBuilder* mb, TreeMesh* out);

#endif
