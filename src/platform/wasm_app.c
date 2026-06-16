// WASM/WebGL2-Frontend: baut den Baum (mesh-natives Extrusionswachstum) und zeigt
// ihn rotierend. Nutzt denselben Kern (mesh_grow + render) wie das native
// Screenshot-Tool. SDL3 liefert den GL-Kontext, Emscripten die Main-Loop.
#include <SDL3/SDL.h>
#include <GLES3/gl3.h>
#include <emscripten.h>
#include <string.h>
#include <math.h>

#include "tree/tree.h"
#include "render/render.h"
#include "core/mesh_grow.h"
#include "core/vmath.h"

#define CANVAS_W 900
#define CANVAS_H 1000

// Echte Backbuffer-Groesse in Geraete-Pixeln (devicePixelRatio-sicher).
EM_JS(int, canvas_px_w, (), { return GLctx.drawingBufferWidth;  });
EM_JS(int, canvas_px_h, (), { return GLctx.drawingBufferHeight; });

static SDL_Window*  g_win;
static TreeRenderer g_r;
static TreeGPU      g_gpu;
static TreeParams   g_p;
static V3           g_center;
static float        g_dist;
static float        g_angle = 2.0f;

static void build_tree(unsigned seed) {
    MGParams mp; mg_default(&mp); mp.seed = seed;
    TreeMesh m; mg_build(&mp, &m);
    if (g_gpu.bark_vao) tr_free_gpu(&g_gpu);
    memset(&g_gpu, 0, sizeof(g_gpu));
    tr_upload(&g_gpu, &m);
    V3 mn = {m.bb_min.x,m.bb_min.y,m.bb_min.z}, mx = {m.bb_max.x,m.bb_max.y,m.bb_max.z};
    g_center = v3scale(v3add(mn,mx), 0.5f);
    g_dist   = v3len(v3sub(mx,mn)) * 0.5f / 0.42f;
    tree_mesh_free(&m);
}

static void frame(void) {
    SDL_Event e;
    static unsigned seed = 1;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_EVENT_KEY_DOWN &&
            (e.key.scancode == SDL_SCANCODE_SPACE || e.key.scancode == SDL_SCANCODE_N)) {
            seed++; build_tree(seed);      // Leertaste/N: neuer Baum
        }
    }
    g_angle += 0.006f;

    int dw = canvas_px_w(), dh = canvas_px_h();
    if (dw < 1) dw = CANVAS_W; if (dh < 1) dh = CANVAS_H;
    glViewport(0, 0, dw, dh);
    glClearColor(0.55f, 0.68f, 0.85f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    float el = 0.14f;
    V3 eye = v3add(g_center, v3(cosf(el)*sinf(g_angle)*g_dist,
                                sinf(el)*g_dist,
                                cosf(el)*cosf(g_angle)*g_dist));
    float proj[16], view[16], mvp[16], model[16];
    m4_identity(model);
    m4_perspective(proj, 0.62f, (float)dw/(float)dh, 0.05f, g_dist*5.0f);
    m4_lookat(view, eye, g_center, v3(0,1,0));
    m4_mul(mvp, proj, view);

    float sky_top[3] = {0.45f,0.62f,0.88f}, sky_bot[3] = {0.85f,0.89f,0.92f};
    tr_sky(&g_r, sky_top, sky_bot);
    float cam[3] = {eye.x,eye.y,eye.z};
    V3 ld = v3norm(v3(0.5f,0.85f,0.45f)); float light[3] = {ld.x,ld.y,ld.z};
    tr_draw(&g_r, &g_gpu, &g_p, mvp, model, cam, light);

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
    // Neutrale Rinden-Farben (ruhig, Struktur-Fokus).
    memset(&g_p, 0, sizeof(g_p));
    g_p.bark_color[0]=0.40f; g_p.bark_color[1]=0.31f; g_p.bark_color[2]=0.23f;
    g_p.bark_color2[0]=0.24f;g_p.bark_color2[1]=0.18f;g_p.bark_color2[2]=0.13f;
    g_p.bark_freq = 4.0f; g_p.bark_ridge = 0.25f;

    build_tree(1);
    glEnable(GL_DEPTH_TEST);

    emscripten_set_main_loop(frame, 0, 1);   // 0 = an Bildwiederholrate koppeln
    return 0;
}
