// Gemeinsamer GL-Renderer (GLES3/WebGL2). Plattformneutral: erwartet einen
// aktiven GL-Kontext. Wird von Native-Headless und WASM-App genutzt.
#ifndef TREE_RENDER_H
#define TREE_RENDER_H
#include "tree/tree.h"

typedef struct {
    unsigned bark_vao, bark_vbo, bark_ibo; int bark_icount;
    unsigned leaf_vao, leaf_vbo, leaf_ibo; int leaf_icount;
} TreeGPU;

typedef struct {
    unsigned bark_prog, leaf_prog, sky_prog;
    int u_b_mvp, u_b_model, u_b_cam, u_b_light;
    int u_b_col, u_b_col2, u_b_freq, u_b_ridge;
    int u_l_mvp, u_l_model, u_l_cam, u_l_light, u_l_nmap, u_l_season;
    unsigned card_prog;
    int u_c_mvp, u_c_model, u_c_cam, u_c_light, u_c_atlas, u_c_season;
    int u_s_top, u_s_bot;
    unsigned dummy_vao;
} TreeRenderer;

int  tr_init(TreeRenderer* r);                       // 0 = ok
void tr_upload(TreeGPU* g, const TreeMesh* m);
void tr_free_gpu(TreeGPU* g);

// RGBA8-Textur (z.B. Blatt-Normalmap) anlegen; gibt GL-Textur-ID zurueck.
unsigned tr_make_texture(const unsigned char* rgba, int w, int h);
// Zeichnet Blatt-Mesh mit Normalmap (TBN aus Ableitungen) + saisonaler Farbe.
// season: 0=Sommer .. 1=Spaetherbst.
void tr_draw_leaf(TreeRenderer* r, const TreeGPU* g, unsigned nmap, float season,
                  const float* mvp, const float* model, const float cam[3], const float light[3]);
// Zeichnet Laub-Karten (leaf_* Buffer) mit Atlastextur: Alpha-Test (Cutout),
// Blob-Normale, saisonale Faerbung, Gegenlicht-Transluzenz.
void tr_draw_cards(TreeRenderer* r, const TreeGPU* g, unsigned atlas, float season,
                   const float* mvp, const float* model, const float cam[3], const float light[3]);

// Zeichnet Himmel-Gradient (fullscreen). top/bot = RGB.
void tr_sky(TreeRenderer* r, const float top[3], const float bot[3]);

// Zeichnet Stamm+Aeste und Blaetter. mvp/model column-major (16), cam/light vec3.
void tr_draw(TreeRenderer* r, const TreeGPU* g, const TreeParams* p,
             const float* mvp, const float* model,
             const float cam[3], const float light[3]);

#endif
