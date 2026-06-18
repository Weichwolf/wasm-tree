// Gemeinsamer GL-Renderer (GLES3/WebGL2). Plattformneutral: erwartet einen
// aktiven GL-Kontext. Wird von Native-Headless und WASM-App genutzt.
#ifndef TREE_RENDER_H
#define TREE_RENDER_H
#include "tree/tree.h"
#include "core/leaf_gen.h"

typedef struct {
    unsigned bark_vao, bark_vbo, bark_ibo; int bark_icount;
    unsigned leaf_vao, leaf_vbo, leaf_ibo; int leaf_icount;
} TreeGPU;

typedef struct {
    unsigned bark_prog, leaf_prog, sky_prog, ground_prog, shadow_prog;
    int u_gr_mvp, u_gr_cam, u_gr_sky, u_sh_vp;
    int u_b_mvp, u_b_model, u_b_cam, u_b_light;
    int u_b_col, u_b_col2, u_b_freq, u_b_ridge, u_b_style;
    int u_l_mvp, u_l_model, u_l_cam, u_l_light, u_l_nmap, u_l_season;
    unsigned card_inst_prog;
    int u_ci_mvp, u_ci_model, u_ci_cam, u_ci_light, u_ci_atlas, u_ci_season, u_ci_time, u_ci_tint;
    int u_ci_wamp, u_ci_wfreq, u_ci_treevar; float wind_amp, wind_freq, treevar;
    unsigned impostor_prog;
    int u_im_mvp, u_im_center, u_im_camR, u_im_camU, u_im_size, u_im_atlas, u_im_view, u_im_N;
    unsigned impostor_inst_prog;
    int u_imi_vp, u_imi_cam, u_imi_atlas, u_imi_N;
    unsigned bark_inst_prog;
    int u_bi_vp, u_bi_cam, u_bi_light, u_bi_col, u_bi_col2, u_bi_freq, u_bi_ridge, u_bi_style;
    int u_s_top, u_s_bot;
    unsigned dummy_vao;
    // Persistente Instanz-Puffer fuer die Batch-Draws (kein Gen/Delete pro Frame).
    unsigned bib_vao, bib_vbo; long bib_cap;   // Rinde-Batch
    unsigned imb_vao, imb_vbo; long imb_cap;   // Impostor-Batch
    unsigned shb_vao, shb_vbo; long shb_cap;   // Schatten-Batch
} TreeRenderer;

// GPU-Instanzen fuer Laub-Cards (ein geteilter Quad via gl_VertexID + per-Instanz-Daten).
typedef struct { unsigned vao, vbo; int count; } CardInstances;

int  tr_init(TreeRenderer* r);                       // 0 = ok
void tr_destroy(TreeRenderer* r);                    // gibt alle Renderer-Ressourcen frei
void tr_upload(TreeGPU* g, const TreeMesh* m);
void tr_free_gpu(TreeGPU* g);

// RGBA8-Textur (z.B. Blatt-Normalmap) anlegen; gibt GL-Textur-ID zurueck.
unsigned tr_make_texture(const unsigned char* rgba, int w, int h);
// Zeichnet Blatt-Mesh mit Normalmap (TBN aus Ableitungen) + saisonaler Farbe.
// season: 0=Sommer .. 1=Spaetherbst.
void tr_draw_leaf(TreeRenderer* r, const TreeGPU* g, unsigned nmap, float season,
                  const float* mvp, const float* model, const float cam[3], const float light[3]);
// Instanziertes Laub: ein drawArraysInstanced-Call fuer die ganze Krone, mit Wind.
CardInstances tr_upload_instances(const float* inst, int count);
void tr_free_instances(CardInstances* ci);
void tr_draw_cards_inst(TreeRenderer* r, const CardInstances* ci, unsigned atlas,
                        float season, float time, const float tint[3], const float* mvp, const float* model,
                        const float cam[3], const float light[3]);

// Fern-LOD: Octahedral-Impostor (N*N Ansichten im Atlas) als ein kamerafestes Quad.
void tr_draw_impostor(TreeRenderer* r, unsigned atlas, int N, const float center[3],
                      const float size[2], const float viewdir[3], const float* mvp,
                      const float camR[3], const float camU[3]);

// Zeichnet Himmel-Gradient (fullscreen). top/bot = RGB.
void tr_sky(TreeRenderer* r, const float top[3], const float bot[3]);
void tr_ground(TreeRenderer* r, const float* mvp, const float cam[3], const float sky[3]);
void tr_set_wind(TreeRenderer* r, float amp, float freq);
// Backt die Leaf-Card-Atlastextur (Laub=Bueschel, Nadel=Bottlebrush) -> GL-Textur.
// Eigenes FBO, stellt das gebundene FBO wieder her. out_rgba optional (RGBA-Kopie).
unsigned tr_bake_leaf_atlas(TreeRenderer* r, const LeafParams* lp,
                            unsigned char** out_rgba, int* out_w, int* out_h);
// Blutet Farbe in transparente Pixel (gegen Cutout-Halos). Alpha bleibt.
void tr_alpha_bleed(unsigned char* rgba, int W, int H, int passes);
void tr_draw_shadows_batch(TreeRenderer* r, const float* inst, int count, const float* vp);
void tr_draw_impostors_batch(TreeRenderer* r, unsigned atlas, int N,
                             const float* inst, int count, const float* vp, const float cam[3]);
void tr_draw_bark_batch(TreeRenderer* r, const TreeGPU* g, const TreeParams* p,
                        const float* inst, int count, const float* vp,
                        const float cam[3], const float light[3]);

// Zeichnet Stamm+Aeste und Blaetter. mvp/model column-major (16), cam/light vec3.
void tr_draw(TreeRenderer* r, const TreeGPU* g, const TreeParams* p,
             const float* mvp, const float* model,
             const float cam[3], const float light[3]);

#endif
