// Native Headless-Renderer: EGL surfaceless + GLES3 (Mesa). Rendert jeden (oder
// einen gewaehlten) Generator aus mehreren Kamerawinkeln in PNGs unter
// assets/shots/. Dient der Selbst-Begutachtung vor dem User-Voting.
//
// Aufruf:  tree_shots [generator_name] [seed]
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tree/tree.h"
#include "render/render.h"
#include "core/vmath.h"
#include "core/mesh_grow.h"
#include "core/leaf_gen.h"
#include "core/json.h"
#include "png.h"
#include <dirent.h>

#define IMG_W 640
#define IMG_H 800
#define THUMB_W 400
#define THUMB_H 533
#define HD_W 1080
#define HD_H 1440
#define FBO_W HD_W
#define FBO_H HD_H
#define NMAP 512
#define SEASON_SUMMER 0.10f
#define SEASON_AUTUMN 0.82f

static EGLDisplay g_dpy; static EGLContext g_ctx;
static GLuint g_main_fbo;       // Haupt-FBO (HD, multisample); Impostor-Bake nutzt eigenes
static GLuint g_resolve_fbo;    // Single-Sample-Aufloesungsziel fuer glReadPixels
static int    g_msaa = 4;       // Sample-Zahl (0/1 = kein MSAA)

static int egl_up(void) {
    g_dpy = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, 0);
    if (g_dpy == EGL_NO_DISPLAY) { fprintf(stderr,"no egl display\n"); return 1; }
    if (!eglInitialize(g_dpy, 0, 0)) { fprintf(stderr,"egl init fail\n"); return 1; }
    EGLint ca[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
                    EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,
                    EGL_DEPTH_SIZE,24, EGL_NONE };
    EGLConfig cfg; EGLint n;
    if (!eglChooseConfig(g_dpy, ca, &cfg, 1, &n) || n<1) { fprintf(stderr,"choose fail\n"); return 1; }
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLint cx[] = { EGL_CONTEXT_MAJOR_VERSION,3, EGL_CONTEXT_MINOR_VERSION,0, EGL_NONE };
    g_ctx = eglCreateContext(g_dpy, cfg, EGL_NO_CONTEXT, cx);
    if (g_ctx == EGL_NO_CONTEXT) { fprintf(stderr,"ctx fail\n"); return 1; }
    if (!eglMakeCurrent(g_dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, g_ctx)) { fprintf(stderr,"makecurrent fail\n"); return 1; }
    return 0;
}

static GLuint make_fbo(int w, int h, GLuint* col, GLuint* dep) {
    GLuint fbo; glGenFramebuffers(1,&fbo); glBindFramebuffer(GL_FRAMEBUFFER,fbo);
    glGenTextures(1,col); glBindTexture(GL_TEXTURE_2D,*col);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,0);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,*col,0);
    glGenRenderbuffers(1,dep); glBindRenderbuffer(GL_RENDERBUFFER,*dep);
    glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,w,h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,*dep);
    return fbo;
}

// Multisample-FBO (Farbe+Tiefe als MSAA-Renderbuffer, kein Textur-Attachment).
static GLuint make_msaa_fbo(int w, int h, int samples, GLuint* col, GLuint* dep) {
    GLuint fbo; glGenFramebuffers(1,&fbo); glBindFramebuffer(GL_FRAMEBUFFER,fbo);
    glGenRenderbuffers(1,col); glBindRenderbuffer(GL_RENDERBUFFER,*col);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER,samples,GL_RGBA8,w,h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,*col);
    glGenRenderbuffers(1,dep); glBindRenderbuffer(GL_RENDERBUFFER,*dep);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER,samples,GL_DEPTH_COMPONENT24,w,h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,*dep);
    return fbo;
}

static void save_png(const char* path, int w, int h) {
    if (g_resolve_fbo){                                  // MSAA -> Single-Sample aufloesen
        glBindFramebuffer(GL_READ_FRAMEBUFFER, g_main_fbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_resolve_fbo);
        glBlitFramebuffer(0,0,w,h, 0,0,w,h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, g_resolve_fbo);
    }
    unsigned char* px = malloc((size_t)w*h*4);
    glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,px);
    for (size_t i=0;i<(size_t)w*h;++i) px[i*4+3]=255;   // Szene ist opak (Himmel-Hintergrund)
    unsigned char* fl = malloc((size_t)w*h*4);
    for (int y=0;y<h;++y) memcpy(&fl[(size_t)y*w*4], &px[(size_t)(h-1-y)*w*4], (size_t)w*4);
    png_write_rgba(path, fl, w, h);
    free(px); free(fl);
    if (g_resolve_fbo) glBindFramebuffer(GL_FRAMEBUFFER, g_main_fbo);  // weiter ins MSAA-Ziel
    printf("  -> %s\n", path);
}

// Farbe in transparente Pixel ausbluten (gegen schwarze Halos / Konfetti an den
// Cutout-Kanten beim bilinearen Sampling). Alpha bleibt unveraendert.
static void alpha_bleed(unsigned char* rgba, int W, int H, int passes){
    unsigned char* col=(unsigned char*)malloc((size_t)W*H*3);
    char* has=(char*)malloc((size_t)W*H);
    for (int i=0;i<W*H;++i){ has[i]=rgba[i*4+3]>=64; col[i*3]=rgba[i*4];col[i*3+1]=rgba[i*4+1];col[i*3+2]=rgba[i*4+2]; }
    for (int pass=0; pass<passes; ++pass){
        for (int y=0;y<H;++y) for(int x=0;x<W;++x){
            int idx=y*W+x; if(has[idx]) continue;
            int rs=0,gs=0,bs=0,n=0;
            for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx){
                int xx=x+dx,yy=y+dy; if(xx<0||yy<0||xx>=W||yy>=H)continue;
                int j=yy*W+xx; if(has[j]){ rs+=col[j*3];gs+=col[j*3+1];bs+=col[j*3+2];n++; }
            }
            if(n){ rgba[idx*4]=rs/n;rgba[idx*4+1]=gs/n;rgba[idx*4+2]=bs/n; }
        }
        for (int i=0;i<W*H;++i) if(!has[i] && (rgba[i*4]|rgba[i*4+1]|rgba[i*4+2])){
            has[i]=2; col[i*3]=rgba[i*4];col[i*3+1]=rgba[i*4+1];col[i*3+2]=rgba[i*4+2]; }
        for (int i=0;i<W*H;++i) if(has[i]==2) has[i]=1;
    }
    free(col); free(has);
}

// --- Mesh-Validierung: zaehlt Rand- und Nicht-Mannigfaltigkeits-Kanten. -------
// Wasserdicht <=> jede Kante wird von genau 2 Dreiecken geteilt (0 Randkanten).
static int cmp_u64(const void* a, const void* b) {
    uint64_t x=*(const uint64_t*)a, y=*(const uint64_t*)b;
    return (x>y)-(x<y);
}
static int validate_mesh(const TreeMesh* m, const char* tag) {
    int ne = m->bark_icount;                       // 3 Kanten je Dreieck
    if (ne == 0) { printf("  [validate %s] leeres Mesh\n", tag); return 0; }
    uint64_t* ed = (uint64_t*)malloc(sizeof(uint64_t)*ne);
    int t = 0;
    for (int i=0; i+2 < m->bark_icount; i+=3) {
        unsigned v[3]={m->bark_i[i],m->bark_i[i+1],m->bark_i[i+2]};
        for (int e=0;e<3;++e){
            unsigned a=v[e], b=v[(e+1)%3];
            if (a>b){unsigned s=a;a=b;b=s;}
            ed[t++] = ((uint64_t)a<<32)|b;
        }
    }
    qsort(ed, t, sizeof(uint64_t), cmp_u64);
    int boundary=0, nonman=0, i=0;
    while (i<t){ int j=i+1; while(j<t && ed[j]==ed[i]) j++;
        int c=j-i; if(c==1)boundary++; else if(c>2)nonman++; i=j; }
    free(ed);
    printf("  [validate %s] tris=%d  Randkanten=%d  nicht-mannigfaltig=%d  -> %s\n",
           tag, m->bark_icount/3, boundary, nonman,
           (boundary==0 && nonman==0) ? "WASSERDICHT" : "FEHLER");
    return boundary;
}

// Framing aus Bounding Box + Zeichnen + Speichern. Geteilt von Generator- und
// Wachstums-Pfad.
// Zeichnet ein bereits hochgeladenes Mesh in Aufloesung W x H und speichert PNG.
static void draw_view(TreeRenderer* r, const TreeGPU* gpu, const TreeParams* p,
                      V3 ctr, float ext, float az_deg, const char* outpath, int W, int H) {
    float dist = ext / 0.45f;
    float az = az_deg*0.01745f, el = 0.18f;
    V3 eye = v3add(ctr, v3(cosf(el)*sinf(az)*dist, sinf(el)*dist, cosf(el)*cosf(az)*dist));
    float proj[16], view[16], mvp[16], model[16];
    m4_identity(model);
    m4_perspective(proj, 0.7f, (float)W/(float)H, 0.05f, dist*4.0f);
    m4_lookat(view, eye, ctr, v3(0,1,0));
    m4_mul(mvp, proj, view);
    glViewport(0,0,W,H);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    float sky_top[3]={0.45f,0.62f,0.85f}, sky_bot[3]={0.82f,0.86f,0.84f};
    tr_sky(r, sky_top, sky_bot);
    float cam[3]={eye.x,eye.y,eye.z};
    V3 ld = v3norm(v3(0.5f,0.8f,0.4f)); float light[3]={ld.x,ld.y,ld.z};
    tr_draw(r,gpu,p,mvp,model,cam,light);
    glFinish();
    save_png(outpath, W, H);
}

// Wie draw_view, aber Blatt mit Normalmap + Saison (tr_draw_leaf).
static void draw_leaf_view(TreeRenderer* r, const TreeGPU* gpu, unsigned nmap, float season,
                           V3 ctr, float ext, float az_deg, const char* outpath, int W, int H) {
    float dist = ext / 0.45f;
    float az = az_deg*0.01745f, el = 0.14f;
    V3 eye = v3add(ctr, v3(cosf(el)*sinf(az)*dist, sinf(el)*dist, cosf(el)*cosf(az)*dist));
    float proj[16], view[16], mvp[16], model[16];
    m4_identity(model);
    m4_perspective(proj, 0.7f, (float)W/(float)H, 0.02f, dist*4.0f);
    m4_lookat(view, eye, ctr, v3(0,1,0));
    m4_mul(mvp, proj, view);
    glViewport(0,0,W,H);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    float sky_top[3]={0.45f,0.62f,0.85f}, sky_bot[3]={0.82f,0.86f,0.84f};
    tr_sky(r, sky_top, sky_bot);
    float cam[3]={eye.x,eye.y,eye.z};
    V3 ld = v3norm(v3(0.4f,0.7f,0.6f)); float light[3]={ld.x,ld.y,ld.z};
    tr_draw_leaf(r, gpu, nmap, season, mvp, model, cam, light);
    glFinish();
    save_png(outpath, W, H);
}

static void render_mesh(TreeRenderer* r, const TreeMesh* m, const TreeParams* p,
                        float az_deg, const char* outpath) {
    validate_mesh(m, outpath);
    TreeGPU gpu; memset(&gpu,0,sizeof(gpu)); tr_upload(&gpu, m);
    V3 mn = {m->bb_min.x,m->bb_min.y,m->bb_min.z}, mx = {m->bb_max.x,m->bb_max.y,m->bb_max.z};
    V3 ctr = v3scale(v3add(mn,mx),0.5f);
    float ext = v3len(v3sub(mx,mn))*0.5f;
    draw_view(r, &gpu, p, ctr, ext, az_deg, outpath, IMG_W, IMG_H);
    printf("  bark %d tris, leaves %d tris\n", m->bark_icount/3, m->leaf_icount/3);
    tr_free_gpu(&gpu);
}

// Neutrale Render-Parameter (nur Farben) fuer den Wachstums-Pfad.
static void neutral_params(TreeParams* p) {
    memset(p, 0, sizeof(*p));
    p->bark_color[0]=0.40f; p->bark_color[1]=0.31f; p->bark_color[2]=0.23f;
    p->bark_color2[0]=0.26f;p->bark_color2[1]=0.20f;p->bark_color2[2]=0.14f;
    p->bark_freq = 4.0f; p->bark_ridge = 0.2f;        // ruhige Rinde (Struktur-Fokus)
    p->bark_style = 0;
    // leaf_color = multiplikative Blatt-Toenung auf die Saisonfarbe; 1,1,1 = neutral.
    // Arten verschieben damit den Grundton (z.B. Koniferen tiefer/blaugruen).
    p->leaf_color[0]=1.0f; p->leaf_color[1]=1.0f; p->leaf_color[2]=1.0f;
    p->wind_amp=0.012f; p->wind_freq=1.6f;
}

// Zeigt mehrere Wachstumsstadien der Space-Colonization-Simulation.
// Vier Wachstums-Varianten (eine Variable: der Wuchscharakter der Space-
// Colonization) -> assets/shots/v0..v3.png fuer das 2x2-Voting.
static void render_four(TreeRenderer* r, unsigned seed) {
    TreeParams p; neutral_params(&p);
    // Runde 3: mesh-natives Extrusionswachstum -> ein zusammenhaengendes,
    // wasserdichtes Gewaechs (Aeste extrudieren aus dem Stamm). Klarer Stamm,
    // dann Krone. Variable: Kronencharakter.
    MGParams V[4];
    for (int i=0;i<4;++i){ mg_default(&V[i]); V[i].seed = seed?seed:1; }
    // A: Standard-Baum (klarer Stamm, mittlere Krone)
    // B: hoeher, schlanker Stamm
    V[1].trunk_steps=34; V[1].bare_steps=14; V[1].base_radius=0.06f; V[1].branch_angle=42.0f;
    // C: breiter ausladende Krone
    V[2].branch_angle=72.0f; V[2].order_len=0.70f; V[2].branch_up_bias=0.06f;
    // D: dichter verzweigt
    V[3].branch_chance=1.0f; V[3].max_order=4; V[3].order_len=0.66f;

    char path[256];
    for (int i=0;i<4;++i){
        TreeMesh m; mg_build(&V[i], &m);
        snprintf(path,sizeof(path),"assets/shots/v%d.png", i);
        printf("[four] v%d\n", i);
        render_mesh(r, &m, &p, 35.0f, path);
        tree_mesh_free(&m);
    }
}

// --- Wireframe-Nahaufnahme zur Topologie-Diagnose ---------------------------
static GLuint mini_prog(const char* vs, const char* fs){
    GLuint v=glCreateShader(GL_VERTEX_SHADER); glShaderSource(v,1,&vs,0); glCompileShader(v);
    GLuint f=glCreateShader(GL_FRAGMENT_SHADER); glShaderSource(f,1,&fs,0); glCompileShader(f);
    GLuint p=glCreateProgram(); glAttachShader(p,v); glAttachShader(p,f); glLinkProgram(p);
    glDeleteShader(v); glDeleteShader(f); return p;
}
static void render_wire(const TreeMesh* m, V3 center, float dist, float az_deg,
                        const char* path){
    static GLuint fillP=0, lineP=0;
    if(!fillP){
        fillP=mini_prog(
          "#version 300 es\nlayout(location=0) in vec3 p;layout(location=1) in vec3 n;"
          "uniform mat4 mvp;uniform mat4 model;out vec3 vn;"
          "void main(){vn=mat3(model)*n;gl_Position=mvp*vec4(p,1.);}",
          "#version 300 es\nprecision mediump float;in vec3 vn;out vec4 o;"
          "void main(){float d=max(dot(normalize(vn),normalize(vec3(0.4,0.8,0.5))),0.0);"
          "o=vec4(vec3(0.80)*(0.45+0.55*d),1.);}");
        lineP=mini_prog(
          "#version 300 es\nlayout(location=0) in vec3 p;uniform mat4 mvp;"
          "void main(){gl_Position=mvp*vec4(p,1.);}",
          "#version 300 es\nprecision mediump float;out vec4 o;void main(){o=vec4(0.04,0.05,0.09,1.);}");
    }
    GLuint vao,vbo,tibo,libo;
    glGenVertexArrays(1,&vao); glBindVertexArray(vao);
    glGenBuffers(1,&vbo); glBindBuffer(GL_ARRAY_BUFFER,vbo);
    glBufferData(GL_ARRAY_BUFFER,(long)m->bark_vcount*TREE_BARK_FLOATS*sizeof(float),m->bark_v,GL_STATIC_DRAW);
    int st=TREE_BARK_FLOATS*sizeof(float);
    glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,st,(void*)0); glEnableVertexAttribArray(0);
    glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,st,(void*)(3*sizeof(float))); glEnableVertexAttribArray(1);
    glGenBuffers(1,&tibo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,tibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,(long)m->bark_icount*sizeof(unsigned),m->bark_i,GL_STATIC_DRAW);
    // Kantenliste
    int ne=m->bark_icount*2; unsigned* el=malloc(sizeof(unsigned)*ne); int t=0;
    for(int i=0;i+2<m->bark_icount;i+=3){
        unsigned a=m->bark_i[i],b=m->bark_i[i+1],c=m->bark_i[i+2];
        el[t++]=a;el[t++]=b; el[t++]=b;el[t++]=c; el[t++]=c;el[t++]=a;
    }
    glGenBuffers(1,&libo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,libo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,(long)ne*sizeof(unsigned),el,GL_STATIC_DRAW);

    float az=az_deg*0.01745f, el2=0.12f;
    V3 eye=v3add(center, v3(cosf(el2)*sinf(az)*dist, sinf(el2)*dist, cosf(el2)*cosf(az)*dist));
    float proj[16],view[16],mvp[16],model[16]; m4_identity(model);
    m4_perspective(proj,0.7f,(float)IMG_W/IMG_H,0.01f,dist*6.0f);
    m4_lookat(view,eye,center,v3(0,1,0)); m4_mul(mvp,proj,view);

    glViewport(0,0,IMG_W,IMG_H); glEnable(GL_DEPTH_TEST);
    glClearColor(0.93f,0.94f,0.96f,1.0f); glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glUseProgram(fillP);
    glUniformMatrix4fv(glGetUniformLocation(fillP,"mvp"),1,GL_FALSE,mvp);
    glUniformMatrix4fv(glGetUniformLocation(fillP,"model"),1,GL_FALSE,model);
    glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(1.0f,1.0f);
    glBindVertexArray(vao); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,tibo);
    glDrawElements(GL_TRIANGLES,m->bark_icount,GL_UNSIGNED_INT,0);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glUseProgram(lineP);
    glUniformMatrix4fv(glGetUniformLocation(lineP,"mvp"),1,GL_FALSE,mvp);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,libo);
    glDrawElements(GL_LINES,ne,GL_UNSIGNED_INT,0);
    glFinish();
    save_png(path,IMG_W,IMG_H);
    glDeleteVertexArrays(1,&vao); glDeleteBuffers(1,&vbo);
    glDeleteBuffers(1,&tibo); glDeleteBuffers(1,&libo); free(el);
}

static void render_wireframe_study(unsigned seed){
    MGParams mp; mg_default(&mp); if(seed)mp.seed=seed;
    TreeMesh m; mg_build(&mp,&m);
    float jy = mp.bare_steps*mp.step_len + 0.25f;     // erste Astansaetze
    render_wire(&m, v3(0,jy,0), 0.8f, 30.0f, "assets/shots/wire_junction.png");
    render_wire(&m, v3(0,jy+0.5f,0), 1.4f, 70.0f, "assets/shots/wire_crown.png");
    tree_mesh_free(&m);
}

// --- Arten aus JSON laden + rendern -----------------------------------------
static int species_load(const char* path, MGParams* mp, LeafParams* lp, TreeParams* tp,
                        char* common, int csz, char* botan, int bsz){
    FILE* f=fopen(path,"rb"); if(!f) return 1;
    fseek(f,0,SEEK_END); long sz=ftell(f); fseek(f,0,SEEK_SET);
    if(sz<=0){ fclose(f); return 1; }
    char* buf=malloc(sz+1); if(fread(buf,1,sz,f)!=(size_t)sz){} buf[sz]=0; fclose(f);
    JDoc d; json_parse(buf,&d); free(buf);
    mg_default(mp);
    mp->seed        =(unsigned)json_num(&d,"seed",mp->seed);
    mp->trunk_sides =(int)json_num(&d,"trunk_sides",mp->trunk_sides);
    mp->base_radius =json_num(&d,"base_radius",mp->base_radius);
    mp->step_len    =json_num(&d,"step_len",mp->step_len);
    mp->trunk_steps =(int)json_num(&d,"trunk_steps",mp->trunk_steps);
    mp->bare_steps  =(int)json_num(&d,"bare_steps",mp->bare_steps);
    mp->taper       =json_num(&d,"taper",mp->taper);
    mp->min_radius  =json_num(&d,"min_radius",mp->min_radius);
    mp->twig_radius =json_num(&d,"twig_radius",mp->twig_radius);
    mp->branch_chance=json_num(&d,"branch_chance",mp->branch_chance);
    mp->max_order   =(int)json_num(&d,"max_order",mp->max_order);
    mp->terminal_fork=(int)json_num(&d,"terminal_fork",mp->terminal_fork);
    mp->branch_angle=json_num(&d,"branch_angle",mp->branch_angle);
    mp->branch_angle_var=json_num(&d,"branch_angle_var",mp->branch_angle_var);
    mp->order_len   =json_num(&d,"order_len",mp->order_len);
    mp->order_radius=json_num(&d,"order_radius",mp->order_radius);
    mp->wander      =json_num(&d,"wander",mp->wander);
    mp->leader_bias =json_num(&d,"leader_bias",mp->leader_bias);
    mp->branch_up_bias=json_num(&d,"branch_up_bias",mp->branch_up_bias);
    mp->conical     =json_num(&d,"conical",mp->conical);
    mp->whorl_count =(int)json_num(&d,"whorl_count",mp->whorl_count);
    mp->whorl_spacing=(int)json_num(&d,"whorl_spacing",mp->whorl_spacing);
    mp->foliage_factor=json_num(&d,"foliage_factor",mp->foliage_factor);
    mp->foliage_on_leader=(int)json_num(&d,"foliage_on_leader",mp->foliage_on_leader);
    mp->crown_base=json_num(&d,"crown_base",mp->crown_base);
    if(common){ const char* c=json_str(&d,"common",""); strncpy(common,c,csz-1); common[csz-1]=0; }
    if(botan){ const char* b=json_str(&d,"botanical",""); strncpy(botan,b,bsz-1); botan[bsz-1]=0; }
    if(lp){
        leaf_default(lp);
        const char* k=json_str(&d,"leaf_kind","broad");
        lp->kind = !strcmp(k,"needle")?LEAF_NEEDLE
                 : !strcmp(k,"palmate")?LEAF_PALMATE
                 : !strcmp(k,"pinnate")?LEAF_PINNATE
                 : !strcmp(k,"palmate_compound")?LEAF_PALMATE_COMPOUND
                 : LEAF_BROAD;
        lp->leaflets     =(int)json_num(&d,"leaf_leaflets",lp->leaflets);
        lp->segments     =(int)json_num(&d,"leaf_segments",lp->segments);
        lp->length       =json_num(&d,"leaf_length",lp->length);
        lp->width        =json_num(&d,"leaf_width",lp->width);
        lp->widest       =json_num(&d,"leaf_widest",lp->widest);
        lp->base_fill    =json_num(&d,"leaf_base_fill",lp->base_fill);
        lp->base_skew    =json_num(&d,"leaf_base_skew",lp->base_skew);
        lp->tip          =json_num(&d,"leaf_tip",lp->tip);
        lp->lobes        =(int)json_num(&d,"leaf_lobes",lp->lobes);
        lp->lobe_depth   =json_num(&d,"leaf_lobe_depth",lp->lobe_depth);
        lp->serration    =json_num(&d,"leaf_serration",lp->serration);
        lp->fold         =json_num(&d,"leaf_fold",lp->fold);
        lp->curve        =json_num(&d,"leaf_curve",lp->curve);
        lp->palmate_lobes=(int)json_num(&d,"leaf_palmate_lobes",lp->palmate_lobes);
        lp->palmate_spread=json_num(&d,"leaf_palmate_spread",lp->palmate_spread);
        lp->needle_width =json_num(&d,"leaf_needle_width",lp->needle_width);
        lp->needle_len   =json_num(&d,"leaf_needle_len",lp->needle_len);
        lp->needle_fwd   =json_num(&d,"leaf_needle_fwd",lp->needle_fwd);
        lp->droop        =(int)json_num(&d,"leaf_droop",lp->droop);
        lp->card_w       =json_num(&d,"leaf_card_w",lp->card_w);
        lp->card_h       =json_num(&d,"leaf_card_h",lp->card_h);
        lp->cards_per_point=(int)json_num(&d,"leaf_cards",lp->cards_per_point);
        lp->card_budget  =(int)json_num(&d,"leaf_card_budget",lp->card_budget);
    }
    if(tp){
        neutral_params(tp);
        // Rinde artspezifisch: Hauptfarbe + Furchenfarbe(=dunkler) + Muster
        tp->bark_color[0]=json_num(&d,"bark_r",tp->bark_color[0]);
        tp->bark_color[1]=json_num(&d,"bark_g",tp->bark_color[1]);
        tp->bark_color[2]=json_num(&d,"bark_b",tp->bark_color[2]);
        float d2=json_num(&d,"bark_dark",0.62f);   // Furchenfarbe = Hauptfarbe * d2
        tp->bark_color2[0]=tp->bark_color[0]*d2;
        tp->bark_color2[1]=tp->bark_color[1]*d2;
        tp->bark_color2[2]=tp->bark_color[2]*d2;
        tp->bark_freq =json_num(&d,"bark_freq",tp->bark_freq);
        tp->bark_ridge=json_num(&d,"bark_ridge",tp->bark_ridge);
        tp->bark_style=(int)json_num(&d,"bark_style",0);
        // Blattgrundfarbe (Sommer) artspezifisch
        tp->leaf_color[0]=json_num(&d,"leaf_r",tp->leaf_color[0]);
        tp->leaf_color[1]=json_num(&d,"leaf_g",tp->leaf_color[1]);
        tp->leaf_color[2]=json_num(&d,"leaf_b",tp->leaf_color[2]);
        tp->wind_amp =json_num(&d,"wind_amp",tp->wind_amp);
        tp->wind_freq=json_num(&d,"wind_freq",tp->wind_freq);
    }
    return 0;
}

// Rendert jede Art normalisiert: je zwei Ansichten als Thumbnail + HD (1080p).
// Schreibt ausserdem ein Manifest (species_index.json) fuer die Galerie.
typedef struct { char key[64], common[96], botan[96]; } SpInfo;

static void render_species(TreeRenderer* r, const char* only){
    DIR* dir=opendir("species");
    if(!dir){ printf("kein species/-Ordner gefunden\n"); return; }
    TreeParams col; neutral_params(&col);
    SpInfo list[160]; int nlist=0;
    struct dirent* e; char path[320];
    const float angles[2]={25.0f,115.0f}; const char* tag[2]={"a","b"};
    while((e=readdir(dir))){
        const char* nm=e->d_name; int L=(int)strlen(nm);
        if(L<6 || strcmp(nm+L-5,".json")) continue;
        char base[64]; int bl=L-5; if(bl>63)bl=63; memcpy(base,nm,bl); base[bl]=0;
        if(only && strcmp(only,base)) continue;
        snprintf(path,sizeof(path),"species/%s",nm);
        MGParams mp; LeafParams lp; char common[96], botan[96];
        if(species_load(path,&mp,&lp,&col,common,sizeof(common),botan,sizeof(botan))){ printf("  Fehler: %s\n",path); continue; }
        TreeMesh m; mg_build(&mp,&m); tree_normalize(&m);
        validate_mesh(&m, base);
        printf("[species] %-16s %s\n", base, common); fflush(stdout);

        TreeGPU gpu; memset(&gpu,0,sizeof(gpu)); tr_upload(&gpu,&m);
        V3 mn={m.bb_min.x,m.bb_min.y,m.bb_min.z}, mx={m.bb_max.x,m.bb_max.y,m.bb_max.z};
        V3 ctr=v3scale(v3add(mn,mx),0.5f); float ext=v3len(v3sub(mx,mn))*0.5f;
        char out[360];
        for(int k=0;k<2;++k){
            snprintf(out,sizeof(out),"assets/shots/sp_%s_%s.png",base,tag[k]);
            draw_view(r,&gpu,&col,ctr,ext,angles[k],out,THUMB_W,THUMB_H);
            snprintf(out,sizeof(out),"assets/shots/sp_%s_%s_hd.png",base,tag[k]);
            draw_view(r,&gpu,&col,ctr,ext,angles[k],out,HD_W,HD_H);
        }
        tr_free_gpu(&gpu); tree_mesh_free(&m);

        // Blatt/Nadel: Silhouette+Woelbung = Geometrie, Aderung = gebackene Normalmap,
        // Farbe saisonal aus dem Shader. Sommer + Herbst + die Map.
        TreeMesh lm; leaf_build(&lp,&lm);
        TreeGPU lg; memset(&lg,0,sizeof(lg)); tr_upload(&lg,&lm);
        unsigned char* nbuf=(unsigned char*)malloc((size_t)NMAP*NMAP*4);
        leaf_bake_normalmap(&lp, nbuf, NMAP, NMAP);
        snprintf(out,sizeof(out),"assets/shots/sp_%s_nmap.png",base);
        png_write_rgba(out, nbuf, NMAP, NMAP);
        unsigned ntex = tr_make_texture(nbuf, NMAP, NMAP);
        V3 lmn={lm.bb_min.x,lm.bb_min.y,lm.bb_min.z}, lmx={lm.bb_max.x,lm.bb_max.y,lm.bb_max.z};
        V3 lc=v3scale(v3add(lmn,lmx),0.5f); float lext=v3len(v3sub(lmx,lmn))*0.5f;
        snprintf(out,sizeof(out),"assets/shots/sp_%s_leaf.png",base);      // Sommer
        draw_leaf_view(r,&lg,ntex,0.08f,lc,lext,10.0f,out,THUMB_W,THUMB_H);
        snprintf(out,sizeof(out),"assets/shots/sp_%s_leaf_hd.png",base);
        draw_leaf_view(r,&lg,ntex,0.08f,lc,lext,10.0f,out,HD_W,HD_H);
        snprintf(out,sizeof(out),"assets/shots/sp_%s_leaf_autumn.png",base); // Herbst
        draw_leaf_view(r,&lg,ntex,0.82f,lc,lext,10.0f,out,THUMB_W,THUMB_H);
        snprintf(out,sizeof(out),"assets/shots/sp_%s_leaf_autumn_hd.png",base);
        draw_leaf_view(r,&lg,ntex,0.82f,lc,lext,10.0f,out,HD_W,HD_H);
        glDeleteTextures(1,&ntex); free(nbuf);
        tr_free_gpu(&lg); tree_mesh_free(&lm);
        if(nlist<160){ strncpy(list[nlist].key,base,63); list[nlist].key[63]=0;
            strncpy(list[nlist].common,common,95); list[nlist].common[95]=0;
            strncpy(list[nlist].botan,botan,95); list[nlist].botan[95]=0; nlist++; }
    }
    closedir(dir);

    if(!only){                                   // Manifest fuer die Galerie schreiben
        FILE* f=fopen("assets/shots/species_index.json","wb");
        if(f){ fprintf(f,"[\n");
            for(int i=0;i<nlist;++i)
                fprintf(f,"  {\"key\":\"%s\",\"common\":\"%s\",\"botanical\":\"%s\"}%s\n",
                        list[i].key,list[i].common,list[i].botan, i<nlist-1?",":"");
            fprintf(f,"]\n"); fclose(f);
            printf("Manifest: %d Arten\n", nlist);
        }
    }
}

// Backt eine Blatt-Atlaskarte: Blatt frontal-orthografisch -> RGBA (Albedo+Alpha),
// als PNG (sp_<base>_card.png) gespeichert und als GL-Textur zurueckgegeben.
// 2D-Modellmatrix (XY): Translation(tx,ty) * RotZ(a) * Scale(s).
static void leaf_m2d(float* m, float tx, float ty, float a, float s){
    float c=cosf(a)*s, sn=sinf(a)*s;
    m[0]=c; m[1]=sn; m[2]=0; m[3]=0;
    m[4]=-sn; m[5]=c; m[6]=0; m[7]=0;
    m[8]=0; m[9]=0; m[10]=s; m[11]=0;
    m[12]=tx; m[13]=ty; m[14]=0; m[15]=1;
}

static unsigned bake_leaf_card(TreeRenderer* r, const LeafParams* lp, const char* base){
    TreeMesh lm; leaf_build(lp,&lm);
    unsigned char* nbuf=(unsigned char*)malloc((size_t)NMAP*NMAP*4);
    leaf_bake_normalmap(lp,nbuf,NMAP,NMAP);
    unsigned ntex=tr_make_texture(nbuf,NMAP,NMAP); free(nbuf);
    TreeGPU lg; memset(&lg,0,sizeof(lg)); tr_upload(&lg,&lm);
    int CW=256, CH=384;
    int needle = (lp->kind==LEAF_NEEDLE);
    glBindFramebuffer(GL_FRAMEBUFFER, g_resolve_fbo);       // Single-Sample (kein MSAA-Readback)
    glViewport(0,0,CW,CH); glClearColor(0,0,0,0);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    V3 ld=v3norm(v3(0.15f,0.4f,0.9f)); float light[3]={ld.x,ld.y,ld.z};
    if (needle){
        // Nadeltrieb: ein dicht benadelter Kurztrieb fuellt die Karte (bereits ein Cluster).
        float h=lm.bb_max.y-lm.bb_min.y, mxx=fmaxf(fabsf(lm.bb_min.x),fabsf(lm.bb_max.x));
        float cy=(lm.bb_min.y+lm.bb_max.y)*0.5f, hh=h*0.56f, hw=mxx*1.15f;
        float asp=(float)CW/CH; if(hw/hh<asp) hw=hh*asp; else hh=hw/asp;
        float proj[16],view[16],mvp[16],model[16]; m4_identity(model);
        m4_ortho(proj,-hw,hw,cy-hh,cy+hh,-2.0f,2.0f);
        m4_lookat(view,v3(0,cy,1),v3(0,cy,0),v3(0,1,0)); m4_mul(mvp,proj,view);
        float cam[3]={0,cy,1};
        tr_draw_leaf(r,&lg,ntex,0.10f,mvp,model,cam,light);
    } else {
        // Laub: ein BUESCHEL kleiner Blaetter entlang eines kurzen Stiels (Batched Leaf,
        // wie SpeedTree) -> Karte liest als dichte Blattmasse, nicht als Einzelblatt-Konfetti.
        float proj[16],view[16],vp[16];
        m4_ortho(proj,-0.62f,0.62f,-0.06f,1.16f,-2.0f,2.0f);   // festes Sprig-Frame (2:3)
        m4_lookat(view,v3(0,0,1),v3(0,0,0),v3(0,1,0)); m4_mul(vp,proj,view);
        float cam[3]={0,0,1};
        unsigned rs = 1357u + (unsigned)(lp->kind*91 + lp->lobes*7);
        #define LRND ((rs=rs*1664525u+1013904223u), (float)((rs>>8)&0xFFFFFF)/(float)0x1000000)
        // Lockerer Blatt-Faecher vom Bueschel-Grund (unten Mitte): wenige, klar
        // getrennte Blaetter mit Himmel-Luecken dazwischen -> liest als Blatt-Cluster,
        // nicht als ein verschmolzenes Riesenblatt. Ueberlappende Karten in der Krone
        // bilden die Dichte.
        int NL=7;
        float spread=1.35f;                                    // halber Faecherwinkel (rad)
        for (int i=0;i<NL;++i){
            float u = (NL>1)?((float)i/(NL-1)):0.5f;           // 0..1 ueber den Faecher
            float ang = -spread + 2.0f*spread*u + (LRND-0.5f)*0.18f;
            float sc = 0.58f + 0.16f*LRND;                     // lang -> Tips faechern auseinander
            // Ansatz leicht gestaffelt am Grund, damit die Stiele nicht exakt zusammenfallen
            float tx = (u-0.5f)*0.10f;
            float ty = 0.05f + 0.06f*(1.0f-fabsf(2.0f*u-1.0f));
            float mdl[16]; leaf_m2d(mdl, tx, ty, ang, sc);
            float mvp[16]; m4_mul(mvp, vp, mdl);              // Position MUSS ueber mvp laufen
            tr_draw_leaf(r,&lg,ntex,0.10f,mvp,mdl,cam,light);
        }
        #undef LRND
    }
    glFinish();
    unsigned char* px=(unsigned char*)malloc((size_t)CW*CH*4);
    glReadPixels(0,0,CW,CH,GL_RGBA,GL_UNSIGNED_BYTE,px);
    glBindFramebuffer(GL_FRAMEBUFFER, g_main_fbo);          // zurueck ins MSAA-Ziel
    unsigned char* fl=(unsigned char*)malloc((size_t)CW*CH*4);
    for(int y=0;y<CH;++y) memcpy(&fl[(size_t)y*CW*4],&px[(size_t)(CH-1-y)*CW*4],(size_t)CW*4);
    alpha_bleed(fl,CW,CH,10);                    // schwarze Halos vermeiden
    char path[300]; snprintf(path,sizeof(path),"assets/shots/sp_%s_card.png",base);
    png_write_rgba(path,fl,CW,CH);
    unsigned tex=tr_make_texture(fl,CW,CH);
    free(px);free(fl); glDeleteTextures(1,&ntex); tr_free_gpu(&lg); tree_mesh_free(&lm);
    return tex;
}

// Hemi-Oktaeder: Gitterzelle (u,v) -> Blickrichtung auf der oberen Halbkugel.
static V3 hemiOctDecode(float u, float v){
    float fx=u*2.0f-1.0f, fy=v*2.0f-1.0f;
    float nx=(fx+fy)*0.5f, nz=(fx-fy)*0.5f;
    return v3norm(v3(nx, 1.0f-fabsf(nx)-fabsf(nz), nz));
}

// Backt den Baum (Rinde+Krone) aus N*N Richtungen in einen Octahedral-Impostor-Atlas.
static unsigned bake_impostor(TreeRenderer* r, const TreeGPU* bark, const TreeParams* bp,
                              const CardInstances* cards, unsigned cardtex, float season,
                              V3 ctr, float ext, int N, int cell, const char* base){
    int AS=N*cell;
    GLuint icol,idep, ifbo=make_fbo(AS,AS,&icol,&idep);    // dedizierter hochaufl. Atlas-FBO
    glBindFramebuffer(GL_FRAMEBUFFER,ifbo);
    glViewport(0,0,AS,AS); glClearColor(0,0,0,0); glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    V3 ld=v3norm(v3(0.5f,0.8f,0.45f)); float light[3]={ld.x,ld.y,ld.z};
    for (int j=0;j<N;++j) for (int i=0;i<N;++i){
        V3 dir=hemiOctDecode((i+0.5f)/N,(j+0.5f)/N);
        V3 up = fabsf(dir.y)>0.95f ? v3(0,0,1) : v3(0,1,0);
        V3 eye=v3add(ctr, v3scale(dir, ext*3.0f));
        float proj[16],view[16],mvp[16],model[16]; m4_identity(model);
        float hs=ext*1.02f; m4_ortho(proj,-hs,hs,-hs,hs,0.01f,ext*8.0f);
        m4_lookat(view,eye,ctr,up); m4_mul(mvp,proj,view);
        glViewport(i*cell,j*cell,cell,cell);
        float cam[3]={eye.x,eye.y,eye.z};
        tr_draw(r,bark,bp,mvp,model,cam,light);
        tr_draw_cards_inst(r,cards,cardtex,season,0.0f,bp->leaf_color,mvp,model,cam,light);
    }
    glFinish();
    unsigned char* px=(unsigned char*)malloc((size_t)AS*AS*4);
    glReadPixels(0,0,AS,AS,GL_RGBA,GL_UNSIGNED_BYTE,px);
    // Atlas-Alpha verfestigen: das Baum-INNERE soll deckend sein (sonst durchschei-
    // nender "Geist"-Impostor bei duennen Nadelkarten); nur der Silhouettenrand
    // behaelt einen weichen Verlauf.
    for (size_t i=0;i<(size_t)AS*AS;++i){
        int a=px[i*4+3]; a=(int)(a*2.4f); if(a>255)a=255; px[i*4+3]=(unsigned char)a;
    }
    alpha_bleed(px,AS,AS,6);                                 // Halos/Konfetti vermeiden
    unsigned tex=tr_make_texture(px,AS,AS);                  // roh (GL-Orientierung) zum Sampeln
    unsigned char* fl=(unsigned char*)malloc((size_t)AS*AS*4);
    for(int y=0;y<AS;++y) memcpy(&fl[(size_t)y*AS*4],&px[(size_t)(AS-1-y)*AS*4],(size_t)AS*4);
    char path[300]; snprintf(path,sizeof(path),"assets/shots/sp_%s_impostor_atlas.png",base);
    png_write_rgba(path,fl,AS,AS);
    free(px); free(fl);
    glBindFramebuffer(GL_FRAMEBUFFER,g_main_fbo);          // Haupt-FBO wiederherstellen
    glDeleteFramebuffers(1,&ifbo); glDeleteTextures(1,&icol); glDeleteRenderbuffers(1,&idep);
    return tex;
}

// Baum (Rinde) + Laub-Karten-Krone in einer Ansicht.
static void draw_tree_cards(TreeRenderer* r, const TreeGPU* bark, const TreeParams* bp,
                            const CardInstances* cards, unsigned card, float season,
                            V3 ctr, float ext, float az_deg, const char* path, int W, int H){
    float dist=ext/0.45f, az=az_deg*0.01745f, el=0.16f;
    V3 eye=v3add(ctr, v3(cosf(el)*sinf(az)*dist, sinf(el)*dist, cosf(el)*cosf(az)*dist));
    float proj[16],view[16],mvp[16],model[16]; m4_identity(model);
    m4_perspective(proj,0.7f,(float)W/(float)H,0.05f,dist*4.0f);
    m4_lookat(view,eye,ctr,v3(0,1,0)); m4_mul(mvp,proj,view);
    glViewport(0,0,W,H); glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    float st[3]={0.45f,0.62f,0.85f}, sb[3]={0.82f,0.86f,0.84f}; tr_sky(r,st,sb);
    float cam[3]={eye.x,eye.y,eye.z}; V3 ld=v3norm(v3(0.5f,0.8f,0.45f)); float light[3]={ld.x,ld.y,ld.z};
    tr_draw(r,bark,bp,mvp,model,cam,light);
    tr_draw_cards_inst(r,cards,card,season,0.0f,bp->leaf_color,mvp,model,cam,light);   // 1 instanced Draw Call
    glFinish(); save_png(path,W,H);
}

static void render_canopy(TreeRenderer* r, const char* only){
    DIR* dir=opendir("species"); if(!dir){ printf("kein species/\n"); return; }
    TreeParams bp; neutral_params(&bp);
    struct dirent* e; char path[320];
    while((e=readdir(dir))){
        const char* nm=e->d_name; int L=(int)strlen(nm);
        if(L<6||strcmp(nm+L-5,".json")) continue;
        char base[64]; int bl=L-5; if(bl>63)bl=63; memcpy(base,nm,bl); base[bl]=0;
        if(only && strcmp(only,base)) continue;
        snprintf(path,sizeof(path),"species/%s",nm);
        MGParams mp; LeafParams lp; char common[96],botan[96];
        if(species_load(path,&mp,&lp,&bp,common,sizeof(common),botan,sizeof(botan))) continue;
        TreeMesh m; mg_build(&mp,&m); tree_normalize(&m);
        tr_set_wind(r,bp.wind_amp,bp.wind_freq);
        unsigned card=bake_leaf_card(r,&lp,base);
        float* inst; int ninst;
        canopy_build_instances(m.leaf_pts,m.leaf_pt_count,lp.card_w,lp.card_h,lp.cards_per_point,lp.card_budget,lp.kind,lp.droop,mp.seed,&inst,&ninst);
        CardInstances cg=tr_upload_instances(inst,ninst); free(inst);
        printf("[canopy] %-16s %s  | Blattpunkte=%d Karten=%d Tris=%d (1 instanced Draw Call)\n",
               base,common,m.leaf_pt_count,ninst,ninst*2);
        TreeGPU bg; memset(&bg,0,sizeof(bg)); tr_upload(&bg,&m);
        V3 ctr=v3scale(v3add(v3(m.bb_min.x,m.bb_min.y,m.bb_min.z),v3(m.bb_max.x,m.bb_max.y,m.bb_max.z)),0.5f);
        float ext=v3len(v3sub(v3(m.bb_max.x,m.bb_max.y,m.bb_max.z),v3(m.bb_min.x,m.bb_min.y,m.bb_min.z)))*0.5f;
        char out[340];
        // Nadelbaeume: tiefes immergruenes Sommergruen (Saison nahe c0), kein Herbst.
        int needle = (lp.kind==LEAF_NEEDLE);
        float summer_s = needle ? 0.0f : SEASON_SUMMER;
        float autumn_s = needle ? 0.0f : SEASON_AUTUMN;
        snprintf(out,sizeof(out),"assets/shots/sp_%s_canopy.png",base);     draw_tree_cards(r,&bg,&bp,&cg,card,summer_s,ctr,ext,25.0f,out,THUMB_W,THUMB_H);
        snprintf(out,sizeof(out),"assets/shots/sp_%s_canopy_hd.png",base);  draw_tree_cards(r,&bg,&bp,&cg,card,summer_s,ctr,ext,25.0f,out,HD_W,HD_H);
        snprintf(out,sizeof(out),"assets/shots/sp_%s_canopy_autumn_hd.png",base); draw_tree_cards(r,&bg,&bp,&cg,card,autumn_s,ctr,ext,25.0f,out,HD_W,HD_H);

        // LOD2: Octahedral-Impostor backen + zum Vergleich im gleichen Frame rendern.
        int N=8, cell=256;                              // 2048er Atlas -> volle Deckung
        unsigned imp=bake_impostor(r,&bg,&bp,&cg,card,summer_s,ctr,ext,N,cell,base);
        {
            float dist=ext/0.45f, az=25.0f*0.01745f, el=0.16f;
            V3 eye=v3add(ctr,v3(cosf(el)*sinf(az)*dist,sinf(el)*dist,cosf(el)*cosf(az)*dist));
            float proj[16],view[16],mvp[16]; m4_perspective(proj,0.7f,(float)HD_W/HD_H,0.05f,dist*4.0f);
            m4_lookat(view,eye,ctr,v3(0,1,0)); m4_mul(mvp,proj,view);
            V3 vd=v3norm(v3sub(eye,ctr)); V3 camR=v3norm(v3cross(v3(0,1,0),vd));  // = Bake-Kamera-Rechts (sonst gespiegelt)
            float center[3]={ctr.x,ctr.y,ctr.z}, size[2]={ext*2.04f,ext*2.04f};
            float viewd[3]={vd.x,vd.y,vd.z}, cR[3]={camR.x,camR.y,camR.z}, cU[3]={0,1,0};
            glViewport(0,0,HD_W,HD_H); glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
            float st[3]={0.45f,0.62f,0.85f}, sb[3]={0.82f,0.86f,0.84f}; tr_sky(r,st,sb);
            tr_draw_impostor(r,imp,N,center,size,viewd,mvp,cR,cU);
            glFinish();
            snprintf(out,sizeof(out),"assets/shots/sp_%s_impostor.png",base);
            save_png(out,HD_W,HD_H);
        }
        glDeleteTextures(1,&imp);
        tr_free_gpu(&bg); tr_free_instances(&cg); glDeleteTextures(1,&card);
        tree_mesh_free(&m);
    }
    closedir(dir);
}

// Modellmatrix (spaltenweise): RotationY(yaw) * Scale(sc) * Translation(tx,ty,tz).
static void model_trs(float* m, float tx, float ty, float tz, float yaw, float sc){
    float c=cosf(yaw)*sc, s=sinf(yaw)*sc;
    m[0]=c; m[1]=0;  m[2]=-s; m[3]=0;
    m[4]=0; m[5]=sc; m[6]=0;  m[7]=0;
    m[8]=s; m[9]=0;  m[10]=c; m[11]=0;
    m[12]=tx; m[13]=ty; m[14]=tz; m[15]=1;
}

// Haengt die Karten EINES Baums (lokal) baum-transformiert (Offset/Yaw/Scale) an
// einen gemeinsamen Instanzpuffer an -> alle Baeume einer LOD-Stufe in 1 Draw.
static void append_cards(float* dst, int* dn, const float* src, int n,
                         float tx, float tz, float yaw, float sc){
    float c=cosf(yaw), s=sinf(yaw);
    for(int i=0;i<n;++i){
        const float* in=&src[i*12]; float* o=&dst[(*dn)*12]; (*dn)++;
        float px=in[0],py=in[1],pz=in[2];
        o[0]=tx+sc*(c*px+s*pz); o[1]=sc*py; o[2]=tz+sc*(-s*px+c*pz);   // pos (R*sc*p+t)
        o[3]=c*in[3]+s*in[5]; o[4]=in[4]; o[5]=-s*in[3]+c*in[5];        // up-Richtung (R)
        o[6]=c*in[6]+s*in[8]; o[7]=in[7]; o[8]=-s*in[6]+c*in[8];        // Normale (R)
        o[9]=in[9]*sc; o[10]=in[10]*sc; o[11]=in[11];                   // size*sc, phase
    }
}

// Wald-Demo: viele Baeume mit distanzbasierter LOD-Auswahl auf einer Bodenebene.
// Nah = Rinde + volle Karten (LOD0); mittel = reduzierte Karten (LOD1);
// fern = Octahedral-Impostor (1 Billboard). Beweist, dass die LOD-Kette skaliert.
static void render_forest(TreeRenderer* r, const char* species, unsigned seed){
    const char* sp = species?species:"eiche";
    char path[320]; snprintf(path,sizeof(path),"species/%s.json",sp);
    MGParams mp; LeafParams lp; TreeParams bp; char common[96],botan[96];
    if(species_load(path,&mp,&lp,&bp,common,sizeof(common),botan,sizeof(botan))){ printf("forest: %s nicht gefunden\n",sp); return; }
    if(seed) mp.seed=seed;
    TreeMesh m; mg_build(&mp,&m); tree_normalize(&m);
    TreeGPU bg; memset(&bg,0,sizeof(bg)); tr_upload(&bg,&m);
    tr_set_wind(r,bp.wind_amp,bp.wind_freq);
    unsigned card=bake_leaf_card(r,&lp,sp);

    float* in0; int n0; canopy_build_instances(m.leaf_pts,m.leaf_pt_count,lp.card_w,lp.card_h,lp.cards_per_point,lp.card_budget,lp.kind,lp.droop,mp.seed,&in0,&n0);
    int b1=lp.card_budget/3; if(b1<64)b1=64;
    float* in1; int n1; canopy_build_instances(m.leaf_pts,m.leaf_pt_count,lp.card_w*1.6f,lp.card_h*1.6f,1,b1,lp.kind,lp.droop,mp.seed,&in1,&n1);

    V3 ctr=v3scale(v3add(v3(m.bb_min.x,m.bb_min.y,m.bb_min.z),v3(m.bb_max.x,m.bb_max.y,m.bb_max.z)),0.5f);
    float ext=v3len(v3sub(v3(m.bb_max.x,m.bb_max.y,m.bb_max.z),v3(m.bb_min.x,m.bb_min.y,m.bb_min.z)))*0.5f;
    int N=8, cell=256;
    float summer_s = (lp.kind==LEAF_NEEDLE) ? 0.0f : SEASON_SUMMER;   // Koniferen tief immergruen
    unsigned imp;
    { CardInstances cgb=tr_upload_instances(in0,n0);                  // cg nur fuer den Impostor-Bake
      imp=bake_impostor(r,&bg,&bp,&cgb,card,summer_s,ctr,ext,N,cell,sp); tr_free_instances(&cgb); }

    int W=HD_W,H=HD_H;
    glBindFramebuffer(GL_FRAMEBUFFER,g_main_fbo);
    glViewport(0,0,W,H); glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    float st[3]={0.46f,0.63f,0.86f}, sb[3]={0.80f,0.86f,0.88f}; tr_sky(r,st,sb);

    int Gx=11, Gz=14; float S=1.7f;
    float x0=-(Gx-1)*0.5f*S, zNear=2.0f;
    V3 eye=v3(1.0f,1.15f,zNear+3.2f), look=v3(0.0f,0.85f,zNear-Gz*S*0.5f);
    float proj[16],view[16],vp[16];
    m4_perspective(proj,0.82f,(float)W/H,0.05f,300.0f);
    m4_lookat(view,eye,look,v3(0,1,0)); m4_mul(vp,proj,view);
    float cam[3]={eye.x,eye.y,eye.z}; V3 ld=v3norm(v3(0.45f,0.85f,0.4f)); float light[3]={ld.x,ld.y,ld.z};
    tr_ground(r,vp,cam,sb);

    // Pass 1: jeden Baum klassifizieren (LOD nach Distanz), Transform speichern.
    int total=Gx*Gz;
    struct TInst { float tx,tz,yaw,sc; int lod; }* tr=malloc((size_t)total*sizeof(*tr));
    unsigned rs = seed?seed:1234u;
    #define FRND ((rs=rs*1664525u+1013904223u), (float)((rs>>8)&0xFFFFFF)/(float)0x1000000)
    int cL0=0,cL1=0,cIM=0, nt=0;
    for(int gz=Gz-1; gz>=0; --gz) for(int gx=0; gx<Gx; ++gx){   // hinten zuerst
        // Natuerliche Streuung statt Reihen-Tunnel: versetzte Reihen + starkes
        // Jitter + Hoehen-/Rotationsvarianz; Baeume duerfen die Mittelgasse fuellen.
        float stagger=(gz&1)?S*0.5f:0.0f;
        float jx=(FRND-0.5f)*1.5f, jz=(FRND-0.5f)*1.3f;
        float tx=x0+gx*S+stagger+jx, tz=zNear - gz*S + jz;
        float yaw=FRND*6.2831853f, sc=0.72f+FRND*0.66f;       // 0.72..1.38 Hoehenvarianz
        float dx=tx-eye.x, dz=tz-eye.z; float dist=sqrtf(dx*dx+dz*dz);
        int lod = dist<8.0f?0 : dist<16.0f?1 : 2;
        tr[nt].tx=tx;tr[nt].tz=tz;tr[nt].yaw=yaw;tr[nt].sc=sc;tr[nt].lod=lod; nt++;
        if(lod==0)cL0++; else if(lod==1)cL1++; else cIM++;
    }
    #undef FRND
    // Pass 2: Rinde-, Karten- und Impostor-Instanzen baumuebergreifend sammeln.
    float* bark0=malloc((size_t)(cL0?cL0:1)*5*sizeof(float));
    float* bark1=malloc((size_t)(cL1?cL1:1)*5*sizeof(float));
    float* impinst=malloc((size_t)(cIM?cIM:1)*5*sizeof(float));
    float* big0=malloc((size_t)(cL0?cL0:1)*n0*12*sizeof(float));   // alle LOD0-Karten
    float* big1=malloc((size_t)(cL1?cL1:1)*n1*12*sizeof(float));   // alle LOD1-Karten
    int b0=0,b1c=0,im=0,dn0=0,dn1=0;
    for(int i=0;i<nt;++i){
        float tx=tr[i].tx,tz=tr[i].tz,yaw=tr[i].yaw,sc=tr[i].sc;
        if(tr[i].lod==0){ float* o=&bark0[b0*5]; o[0]=tx;o[1]=0;o[2]=tz;o[3]=yaw;o[4]=sc; b0++;
                          append_cards(big0,&dn0,in0,n0,tx,tz,yaw,sc); }
        else if(tr[i].lod==1){ float* o=&bark1[b1c*5]; o[0]=tx;o[1]=0;o[2]=tz;o[3]=yaw;o[4]=sc; b1c++;
                          append_cards(big1,&dn1,in1,n1,tx,tz,yaw,sc); }
        else { float* o=&impinst[im*5]; o[0]=tx+sc*ctr.x;o[1]=sc*ctr.y;o[2]=tz+sc*ctr.z;
               o[3]=sc*ext*2.04f;o[4]=sc*ext*2.04f; im++; }
    }
    float I[16]; m4_identity(I);                              // Karten sind bereits welt-transformiert
    tr_draw_bark_batch(r,&bg,&bp,bark0,cL0,vp,cam,light);     // LOD0-Rinde: 1 Draw
    { CardInstances b=tr_upload_instances(big0,dn0); tr_draw_cards_inst(r,&b,card,summer_s,0.0f,bp.leaf_color,vp,I,cam,light); tr_free_instances(&b); } // LOD0-Kronen: 1 Draw
    tr_draw_bark_batch(r,&bg,&bp,bark1,cL1,vp,cam,light);     // LOD1-Rinde: 1 Draw
    { CardInstances b=tr_upload_instances(big1,dn1); tr_draw_cards_inst(r,&b,card,summer_s,0.0f,bp.leaf_color,vp,I,cam,light); tr_free_instances(&b); } // LOD1-Kronen: 1 Draw
    tr_draw_impostors_batch(r,imp,N,impinst,cIM,vp,cam);      // alle Impostoren: 1 Draw
    free(tr); free(impinst); free(bark0); free(bark1); free(big0); free(big1); free(in0); free(in1);
    glFinish();
    snprintf(path,sizeof(path),"assets/shots/forest_%s.png",sp);
    save_png(path,W,H);
    int dc=2 /*sky+ground*/ + 2 + 2 + 1;   // Rinde x2, Kronen x2, Impostoren x1 -> alles instanziert
    printf("[forest] %-12s Baeume=%d  LOD0=%d LOD1=%d Impostor=%d  DrawCalls=%d  (ALLE LODs baumuebergreifend instanziert; LOD0=%d Karten/Baum, LOD1=%d)\n",
           sp,total,cL0,cL1,cIM,dc,n0,n1);
    printf("  -> %s\n",path);

    glDeleteTextures(1,&imp); glDeleteTextures(1,&card);
    tr_free_gpu(&bg); tree_mesh_free(&m);
}

int main(int argc, char** argv) {
    if (egl_up()) return 1;
    printf("GL: %s | %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));
    TreeRenderer r; tr_init(&r);
    GLuint mcol,mdep; g_main_fbo = make_msaa_fbo(FBO_W,FBO_H,g_msaa,&mcol,&mdep);   // MSAA-Hauptziel
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){fprintf(stderr,"msaa fbo incomplete\n");return 1;}
    GLuint rcol,rdep; g_resolve_fbo = make_fbo(FBO_W,FBO_H,&rcol,&rdep);            // Aufloesungsziel
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){fprintf(stderr,"resolve fbo incomplete\n");return 1;}
    glBindFramebuffer(GL_FRAMEBUFFER, g_main_fbo);

    const char* only = argc>1 ? argv[1] : 0;
    unsigned seed = argc>2 ? (unsigned)atoi(argv[2]) : 0;

    if (only && strcmp(only, "four") == 0) { render_four(&r, seed); return 0; }
    if (only && strcmp(only, "wire") == 0) { render_wireframe_study(seed); return 0; }
    if (only && strcmp(only, "species") == 0) { render_species(&r, argc>2?argv[2]:0); return 0; }
    if (only && strcmp(only, "canopy") == 0) { render_canopy(&r, argc>2?argv[2]:0); return 0; }
    if (only && strcmp(only, "forest") == 0) { render_forest(&r, argc>2?argv[2]:0, argc>3?(unsigned)atoi(argv[3]):0); return 0; }

    // Ohne Subcommand: alle Arten (datengetrieben aus species/*.json) rendern.
    render_species(&r, only);
    return 0;
}
