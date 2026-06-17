#include "treepriv.h"
#include <stdlib.h>
#include <string.h>

static void ensure_f(float** a, int* cap, int need) {
    if (need <= *cap) return;
    int nc = *cap ? *cap : 1024;
    while (nc < need) nc *= 2;
    *a = (float*)realloc(*a, (size_t)nc * sizeof(float));
    *cap = nc;
}
static void ensure_u(unsigned** a, int* cap, int need) {
    if (need <= *cap) return;
    int nc = *cap ? *cap : 1024;
    while (nc < need) nc *= 2;
    *a = (unsigned*)realloc(*a, (size_t)nc * sizeof(unsigned));
    *cap = nc;
}

void mb_init(MeshBuilder* mb) {
    memset(mb, 0, sizeof(*mb));
    mb->bbmin = v3( 1e30f,  1e30f,  1e30f);
    mb->bbmax = v3(-1e30f, -1e30f, -1e30f);
}

static void bark_vert(MeshBuilder* mb, V3 p, V3 n, float u, float v, V3 tan) {
    ensure_f(&mb->bv, &mb->bvcap, mb->bvc + TREE_BARK_FLOATS);
    float* o = &mb->bv[mb->bvc]; mb->bvc += TREE_BARK_FLOATS;
    o[0]=p.x; o[1]=p.y; o[2]=p.z; o[3]=n.x; o[4]=n.y; o[5]=n.z;
    o[6]=u; o[7]=v; o[8]=tan.x; o[9]=tan.y; o[10]=tan.z;
    mb->bbmin = v3min(mb->bbmin, p); mb->bbmax = v3max(mb->bbmax, p);
}
static void bark_idx(MeshBuilder* mb, unsigned a, unsigned b, unsigned c) {
    ensure_u(&mb->bi, &mb->bicap, mb->bic + 3);
    mb->bi[mb->bic++]=a; mb->bi[mb->bic++]=b; mb->bi[mb->bic++]=c;
}

unsigned mb_vert(MeshBuilder* mb, V3 p, V3 n, float u, float v, V3 tan) {
    unsigned idx = (unsigned)(mb->bvc / TREE_BARK_FLOATS);
    bark_vert(mb, p, n, u, v, tan);
    return idx;
}
void mb_tri(MeshBuilder* mb, unsigned a, unsigned b, unsigned c) {
    bark_idx(mb, a, b, c);
}

void mb_segment(MeshBuilder* mb, V3 a, float ra, V3 b, float rb, V3 ref,
                float v0, float v1, int sides) {
    if (sides < 3) sides = 3;
    V3 axis = v3sub(b, a);
    float len = v3len(axis);
    if (len < 1e-6f) return;
    V3 t = v3scale(axis, 1.0f/len);
    V3 N, B; frame_from(t, ref, &N, &B);
    float slope = (ra - rb);                 // fuer Kegel-Normale
    unsigned base = (unsigned)(mb->bvc / TREE_BARK_FLOATS);
    for (int k = 0; k <= sides; ++k) {
        float ang = (float)k / sides * 6.2831853f;
        float ca = cosf(ang), sa = sinf(ang);
        V3 dir = v3add(v3scale(N, ca), v3scale(B, sa));
        // Normale des Kegelstumpfs: radial + leichte Achskomponente durch Taper.
        V3 nrm = v3norm(v3add(v3scale(dir, len), v3scale(t, slope)));
        bark_vert(mb, v3add(a, v3scale(dir, ra)), nrm, (float)k/sides, v0, t);
        bark_vert(mb, v3add(b, v3scale(dir, rb)), nrm, (float)k/sides, v1, t);
    }
    int stride = 2;                          // a,b je k
    for (int k = 0; k < sides; ++k) {
        unsigned i0 = base + (unsigned)(k*stride);
        unsigned a0 = i0, b0 = i0+1, a1 = i0+2, b1 = i0+3;
        bark_idx(mb, a0, b0, a1);
        bark_idx(mb, a1, b0, b1);
    }
}

// --- Blaetter ---------------------------------------------------------------
static void leaf_vert(MeshBuilder* mb, V3 p, V3 n, float u, float v) {
    ensure_f(&mb->lv, &mb->lvcap, mb->lvc + TREE_LEAF_FLOATS);
    float* o = &mb->lv[mb->lvc]; mb->lvc += TREE_LEAF_FLOATS;
    o[0]=p.x;o[1]=p.y;o[2]=p.z;o[3]=n.x;o[4]=n.y;o[5]=n.z;o[6]=u;o[7]=v;
    mb->bbmin = v3min(mb->bbmin, p); mb->bbmax = v3max(mb->bbmax, p);
}
unsigned mb_lvert(MeshBuilder* mb, V3 p, V3 n, float u, float v) {
    unsigned idx = (unsigned)(mb->lvc / TREE_LEAF_FLOATS);
    leaf_vert(mb, p, n, u, v);
    return idx;
}
void mb_ltri(MeshBuilder* mb, unsigned a, unsigned b, unsigned c) {
    ensure_u(&mb->li, &mb->licap, mb->lic + 3);
    mb->li[mb->lic++]=a; mb->li[mb->lic++]=b; mb->li[mb->lic++]=c;
}

void mb_finish(MeshBuilder* mb, TreeMesh* out) {
    memset(out, 0, sizeof(*out));
    out->bark_v = mb->bv; out->bark_vcount = mb->bvc / TREE_BARK_FLOATS;
    out->bark_i = mb->bi; out->bark_icount = mb->bic;
    out->leaf_v = mb->lv; out->leaf_vcount = mb->lvc / TREE_LEAF_FLOATS;
    out->leaf_i = mb->li; out->leaf_icount = mb->lic;
    out->bb_min = (TreeV3){mb->bbmin.x, mb->bbmin.y, mb->bbmin.z};
    out->bb_max = (TreeV3){mb->bbmax.x, mb->bbmax.y, mb->bbmax.z};
    memset(mb, 0, sizeof(*mb));
}

void tree_normalize(TreeMesh* m) {
    if (m->bark_vcount == 0) return;
    V3 mn = v3( 1e30f, 1e30f, 1e30f), mx = v3(-1e30f,-1e30f,-1e30f);
    for (int i=0;i<m->bark_vcount;++i){
        float* v=&m->bark_v[i*TREE_BARK_FLOATS];
        V3 p=v3(v[0],v[1],v[2]); mn=v3min(mn,p); mx=v3max(mx,p);
    }
    for (int i=0;i<m->leaf_vcount;++i){
        float* v=&m->leaf_v[i*TREE_LEAF_FLOATS];
        V3 p=v3(v[0],v[1],v[2]); mn=v3min(mn,p); mx=v3max(mx,p);
    }
    float h = mx.y - mn.y; if (h < 1e-6f) h = 1.0f;
    float s = 1.0f / h;
    float cx = (mn.x+mx.x)*0.5f, cz = (mn.z+mx.z)*0.5f, y0 = mn.y;
    for (int i=0;i<m->bark_vcount;++i){
        float* v=&m->bark_v[i*TREE_BARK_FLOATS];
        v[0]=(v[0]-cx)*s; v[1]=(v[1]-y0)*s; v[2]=(v[2]-cz)*s;
    }
    for (int i=0;i<m->leaf_vcount;++i){
        float* v=&m->leaf_v[i*TREE_LEAF_FLOATS];
        v[0]=(v[0]-cx)*s; v[1]=(v[1]-y0)*s; v[2]=(v[2]-cz)*s;
    }
    for (int i=0;i<m->leaf_pt_count;++i){       // Blatt-Ansatzpunkte mitskalieren
        float* v=&m->leaf_pts[i*6];
        v[0]=(v[0]-cx)*s; v[1]=(v[1]-y0)*s; v[2]=(v[2]-cz)*s;   // dir (v[3..5]) bleibt
    }
    m->bb_min=(TreeV3){(mn.x-cx)*s,0.0f,(mn.z-cz)*s};
    m->bb_max=(TreeV3){(mx.x-cx)*s,(mx.y-y0)*s,(mx.z-cz)*s};
}

void tree_mesh_free(TreeMesh* m) {
    free(m->bark_v); free(m->bark_i); free(m->leaf_v); free(m->leaf_i); free(m->leaf_pts);
    memset(m, 0, sizeof(*m));
}
