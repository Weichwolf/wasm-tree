// WASM/WebGL2-Frontend: laedt eine Art (datengetrieben aus species/*.json), baut
// das wasserdichte Stamm/Ast-Mesh + die instanzierte Laub-Karten-Krone und zeigt
// den Baum rotierend mit Wind. Nutzt denselben Kern + Renderer wie das native
// Screenshot-Tool. SDL3 liefert den GL-Kontext, Emscripten die Main-Loop.
// Leertaste/N: naechste Art.
#include <SDL3/SDL.h>
#include <GLES3/gl3.h>
#include <emscripten.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>

#include "tree/tree.h"
#include "render/render.h"
#include "core/mesh_grow.h"
#include "core/leaf_gen.h"
#include "core/species.h"
#include "core/vmath.h"

#define CANVAS_W 900
#define CANVAS_H 1000

EM_JS(int, canvas_px_w, (), { return GLctx.drawingBufferWidth;  });
EM_JS(int, canvas_px_h, (), { return GLctx.drawingBufferHeight; });

static const char* SPECIES[] = {
    "eiche","buche","birke","ahorn","linde","fichte","kiefer","tanne",
    "trauerweide","kastanie","esche","saeulenpappel","eibe","hainbuche","ulme","eberesche"
};
static const int N_SPECIES = sizeof(SPECIES)/sizeof(SPECIES[0]);

static SDL_Window*  g_win;
static TreeRenderer g_r;
static TreeGPU      g_gpu;
static CardInstances g_cards;
static unsigned     g_card_tex;
static TreeParams   g_bp;
static V3           g_center;
static float        g_dist, g_angle = 2.0f, g_time = 0.0f, g_season = 0.10f;
static int          g_sp = 0;

static void build_tree(int spi) {
    MGParams mp; LeafParams lp; TreeParams bp;
    char path[128]; snprintf(path,sizeof(path),"species/%s.json", SPECIES[spi]);
    if (species_load(path,&mp,&lp,&bp,0,0,0,0)) {     // Fallback, falls Datei fehlt
        mg_default(&mp); leaf_default(&lp); species_neutral_params(&bp);
    }
    TreeMesh m; mg_build(&mp,&m); tree_normalize(&m);

    if (g_gpu.bark_vao) tr_free_gpu(&g_gpu);
    memset(&g_gpu, 0, sizeof(g_gpu)); tr_upload(&g_gpu, &m);
    if (g_cards.vao) tr_free_instances(&g_cards);
    if (g_card_tex) glDeleteTextures(1,&g_card_tex);

    float* inst; int n;
    canopy_build_instances(m.leaf_pts, m.leaf_pt_count, lp.card_w, lp.card_h,
                           lp.cards_per_point, lp.card_budget, lp.kind, lp.droop,
                           mp.seed, &inst, &n);
    g_cards = tr_upload_instances(inst, n); free(inst);
    g_card_tex = tr_bake_leaf_atlas(&g_r, &lp, 0,0,0);
    g_bp = bp;
    g_season = bp.evergreen ? 0.0f : 0.10f;
    tr_set_wind(&g_r, bp.wind_amp, bp.wind_freq);

    V3 mn = {m.bb_min.x,m.bb_min.y,m.bb_min.z}, mx = {m.bb_max.x,m.bb_max.y,m.bb_max.z};
    g_center = v3scale(v3add(mn,mx), 0.5f);
    g_dist   = v3len(v3sub(mx,mn)) * 0.5f / 0.42f;
    tree_mesh_free(&m);
}

static void frame(void) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_EVENT_KEY_DOWN &&
            (e.key.scancode == SDL_SCANCODE_SPACE || e.key.scancode == SDL_SCANCODE_N)) {
            g_sp = (g_sp+1) % N_SPECIES; build_tree(g_sp);   // naechste Art
        }
    }
    g_angle += 0.004f; g_time += 0.016f;

    int dw = canvas_px_w(), dh = canvas_px_h();
    if (dw < 1) dw = CANVAS_W; if (dh < 1) dh = CANVAS_H;
    glViewport(0, 0, dw, dh);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    float el = 0.14f;
    V3 eye = v3add(g_center, v3(cosf(el)*sinf(g_angle)*g_dist,
                                sinf(el)*g_dist, cosf(el)*cosf(g_angle)*g_dist));
    float proj[16], view[16], mvp[16], model[16];
    m4_identity(model);
    m4_perspective(proj, 0.62f, (float)dw/(float)dh, 0.05f, g_dist*5.0f);
    m4_lookat(view, eye, g_center, v3(0,1,0));
    m4_mul(mvp, proj, view);

    float sky_top[3] = {0.45f,0.62f,0.88f}, sky_bot[3] = {0.85f,0.89f,0.92f};
    tr_sky(&g_r, sky_top, sky_bot);
    float cam[3] = {eye.x,eye.y,eye.z};
    V3 ld = v3norm(v3(0.5f,0.85f,0.45f)); float light[3] = {ld.x,ld.y,ld.z};
    tr_draw(&g_r, &g_gpu, &g_bp, mvp, model, cam, light);                          // Rinde
    tr_draw_cards_inst(&g_r, &g_cards, g_card_tex, g_season, g_time, g_bp.leaf_color,
                       mvp, model, cam, light);                                    // Krone + Wind

    SDL_GL_SwapWindow(g_win);
}

int main(void) {
    if (!SDL_Init(SDL_INIT_VIDEO)) { SDL_Log("SDL_Init: %s", SDL_GetError()); return 1; }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    g_win = SDL_CreateWindow("wasm-tree", CANVAS_W, CANVAS_H, SDL_WINDOW_OPENGL);
    if (!g_win) { SDL_Log("CreateWindow: %s", SDL_GetError()); return 1; }
    if (!SDL_GL_CreateContext(g_win)) { SDL_Log("GL ctx: %s", SDL_GetError()); return 1; }

    tr_init(&g_r);
    glEnable(GL_DEPTH_TEST);
    glClearColor(0.55f, 0.68f, 0.85f, 1.0f);
    build_tree(g_sp);

    emscripten_set_main_loop(frame, 0, 1);
    return 0;
}
