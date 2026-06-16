// Space-Colonization-Wachstum (Runions et al. 2007).
//   1. Anziehungspunkte ("freier Raum") in eine Kronen-Huelle streuen.
//   2. Jeder Punkt zieht den naechsten Knoten innerhalb d_i an.
//   3. Knoten mit zugeordneten Punkten wachsen einen Schritt D in die gemittelte
//      Richtung (+ Aufwaerts-Tendenz).
//   4. Punkte naeher als d_k an einem Knoten werden entfernt.
//   5. Wiederholen, bis nichts mehr waechst / keine Punkte mehr da sind.
// Danach: Radien per Pipe-Model (Spitzen -> Wurzel), Rahmen RMF-artig, Vernetzung.
#include "grow_sim.h"
#include "treepriv.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

typedef struct { V3 pos; int parent; } SNode;

void sim_default_params(SimParams* sp) {
    sp->seed = 1;
    sp->crown_cy = 2.4f;                 // groesser/hoeher
    sp->crown_rx = 1.3f; sp->crown_ry = 1.5f; sp->crown_rz = 1.3f;
    sp->n_attractors = 500;
    sp->step = 0.10f;
    sp->influence = 0.70f;
    sp->kill = 0.26f;                    // offen (grosse Kill-Distanz)
    sp->tropism_up = 0.30f;
    sp->tip_radius = 0.006f;             // schlanke Triebe
    sp->pipe_exp = 3.2f;                 // Stamm waechst langsamer in die Breite
    sp->max_iters = 500;
}

void sim_grow_mesh(const SimParams* sp, int iterations, TreeMesh* out) {
    Rng rng; rng_seed(&rng, sp->seed);

    // --- Anziehungspunkte im Ellipsoid ---
    int NA = sp->n_attractors;
    V3* attr = (V3*)malloc(sizeof(V3) * NA);
    char* alive = (char*)malloc(NA);
    int na = 0;
    while (na < NA) {
        float x = rng_pm(&rng), y = rng_pm(&rng), z = rng_pm(&rng);
        if (x*x + y*y + z*z > 1.0f) continue;             // gleichmaessig in Kugel
        attr[na] = v3(x*sp->crown_rx, sp->crown_cy + y*sp->crown_ry, z*sp->crown_rz);
        alive[na] = 1; na++;
    }

    // --- Knoten ---
    int ncap = 4096, nn = 0;
    SNode* node = (SNode*)malloc(sizeof(SNode) * ncap);
    node[nn++] = (SNode){ v3(0,0,0), -1 };                // Wurzel

    // Stamm bis zur Kronenbasis vorwachsen, damit die Kolonisation einen Knoten
    // im Einflussbereich der Punkte hat (sonst startet sie nie).
    float trunk_h = sp->crown_cy - sp->crown_ry * 0.7f;
    for (float y = sp->step; y < trunk_h; y += sp->step) {
        node[nn++] = (SNode){ v3(0, y, 0), nn - 1 };
    }

    V3* accum = (V3*)malloc(sizeof(V3) * ncap);
    int* cnt  = (int*)malloc(sizeof(int) * ncap);

    int iters = iterations < sp->max_iters ? iterations : sp->max_iters;
    for (int it = 0; it < iters; ++it) {
        for (int i = 0; i < nn; ++i) { accum[i] = v3(0,0,0); cnt[i] = 0; }

        // Zuordnung: jeder lebende Punkt -> naechster Knoten in d_i
        int active_pts = 0;
        for (int a = 0; a < na; ++a) {
            if (!alive[a]) continue;
            active_pts++;
            int best = -1; float bd = sp->influence * sp->influence;
            for (int i = 0; i < nn; ++i) {
                V3 d = v3sub(attr[a], node[i].pos);
                float dd = v3dot(d, d);
                if (dd < bd) { bd = dd; best = i; }
            }
            if (best >= 0) {
                accum[best] = v3add(accum[best], v3norm(v3sub(attr[a], node[best].pos)));
                cnt[best]++;
            }
        }
        if (active_pts == 0) break;

        // Wachstum
        int grew = 0, old = nn;
        for (int i = 0; i < old; ++i) {
            if (cnt[i] == 0) continue;
            V3 dir = v3norm(accum[i]);
            dir = v3norm(v3add(dir, v3(0, sp->tropism_up, 0)));   // Phototropismus
            V3 np = v3add(node[i].pos, v3scale(dir, sp->step));
            if (nn >= ncap) {
                ncap *= 2;
                node = realloc(node, sizeof(SNode)*ncap);
                accum = realloc(accum, sizeof(V3)*ncap);
                cnt = realloc(cnt, sizeof(int)*ncap);
            }
            node[nn++] = (SNode){ np, i };
            grew = 1;
        }
        if (!grew) break;

        // Punkte entfernen, die erreicht wurden
        float dk2 = sp->kill * sp->kill;
        for (int a = 0; a < na; ++a) {
            if (!alive[a]) continue;
            for (int i = 0; i < nn; ++i) {
                V3 d = v3sub(attr[a], node[i].pos);
                if (v3dot(d, d) < dk2) { alive[a] = 0; break; }
            }
        }
    }

    // --- Radien per Pipe-Model (reverse Reihenfolge = Kinder vor Eltern) ---
    float e = sp->pipe_exp;
    double* acc = (double*)calloc(nn, sizeof(double));
    float* radius = (float*)malloc(sizeof(float) * nn);
    for (int i = nn - 1; i >= 0; --i) {
        float ri = (acc[i] <= 0.0) ? sp->tip_radius : (float)pow(acc[i], 1.0/e);
        radius[i] = ri;
        if (node[i].parent >= 0) acc[node[i].parent] += pow((double)ri, (double)e);
    }

    // --- Kinderlisten + Fortsetzungskind je Knoten ---
    int* chead = (int*)malloc(sizeof(int)*nn);
    int* cnext = (int*)malloc(sizeof(int)*nn);
    for (int i=0;i<nn;++i) chead[i]=-1;
    for (int i=1;i<nn;++i){ cnext[i]=chead[node[i].parent]; chead[node[i].parent]=i; }

    // Strang-Fortsetzung = dickstes Kind (dominante Achse) -> Stamm/Ast laeuft bis
    // zur Spitze durch und verjuengt sich sauber (keine abgeschnittenen Stummel).
    // Geradheit als leichter Tiebreaker.
    int* cont = (int*)malloc(sizeof(int)*nn);
    for (int i=0;i<nn;++i){
        V3 indir = node[i].parent>=0
                 ? v3norm(v3sub(node[i].pos, node[node[i].parent].pos)) : v3(0,1,0);
        int best=-1; float bs=-1e30f;
        for (int c=chead[i]; c!=-1; c=cnext[c]){
            float straight = v3dot(v3norm(v3sub(node[c].pos, node[i].pos)), indir);
            float score = radius[c] * 100.0f + straight;   // Dicke dominiert
            if (score>bs){ bs=score; best=c; }
        }
        cont[i]=best;
    }

    // --- Wasserdichte Vernetzung: je Strang ein durchgehendes, gekapptes Rohr ---
    MeshBuilder mb; mb_init(&mb);
    int* seq = (int*)malloc(sizeof(int)*(nn+1));
    unsigned* rs = (unsigned*)malloc(sizeof(unsigned)*(nn+1));
    for (int s=0;s<nn;++s){
        int is_start = (s==0) || (cont[node[s].parent]!=s);
        if (!is_start) continue;
        int n=0, prepended=0;
        if (s!=0){ seq[n++]=node[s].parent; prepended=1; } // am Astknoten beginnen (Ueberlappung)
        int cur=s; seq[n++]=cur;
        while (cont[cur]!=-1){ cur=cont[cur]; seq[n++]=cur; }
        if (n<2) continue;

        // Radius am Ansatz = eigener Astradius (NICHT der dicke Elternradius).
        float r0 = radius[seq[prepended?1:0]];
        int K = 5 + (int)(r0 / (sp->tip_radius*5.0f));
        if (K<4) K=4; if (K>14) K=14;

        V3 ref = v3(0,0,1);
        for (int i=0;i<n;++i){
            V3 a = node[seq[i>0?i-1:0]].pos, b = node[seq[i<n-1?i+1:n-1]].pos;
            V3 t = v3norm(v3sub(b,a));
            V3 N,B; frame_from(t, ref, &N,&B); ref=N;
            float r = radius[seq[i]];
            if (prepended && i==0) r = r0*1.1f;   // leichter Fillet am Ansatz
            for (int k=0;k<K;++k){
                float ang=6.2831853f*k/K;
                V3 dir=v3add(v3scale(N,cosf(ang)), v3scale(B,sinf(ang)));
                unsigned idx=mb_vert(&mb, v3add(node[seq[i]].pos, v3scale(dir,r)),
                                     dir, (float)k/K, (float)i, t);
                if (k==0) rs[i]=idx;
            }
            if (i>0){
                for (int k=0;k<K;++k){
                    unsigned a0=rs[i-1]+k, a1=rs[i-1]+(k+1)%K;
                    unsigned b0=rs[i]+k,   b1=rs[i]+(k+1)%K;
                    mb_tri(&mb, a0, b0, a1);
                    mb_tri(&mb, a1, b0, b1);
                }
            }
        }
        // Kappen (Start + Ende) -> geschlossenes Rohr
        V3 t0=v3norm(v3sub(node[seq[1]].pos, node[seq[0]].pos));
        unsigned c0=mb_vert(&mb, v3sub(node[seq[0]].pos, v3scale(t0, r0*0.6f)),
                            v3scale(t0,-1.0f), 0.5f, 0.0f, t0);
        for (int k=0;k<K;++k) mb_tri(&mb, c0, rs[0]+k, rs[0]+(k+1)%K);
        V3 tl=v3norm(v3sub(node[seq[n-1]].pos, node[seq[n-2]].pos));
        unsigned c1=mb_vert(&mb, v3add(node[seq[n-1]].pos, v3scale(tl, radius[seq[n-1]]*0.6f)),
                            tl, 0.5f, (float)n, tl);
        for (int k=0;k<K;++k) mb_tri(&mb, c1, rs[n-1]+(k+1)%K, rs[n-1]+k);
    }
    mb_finish(&mb, out);

    free(seq); free(rs); free(chead); free(cnext); free(cont);
    free(attr); free(alive); free(node); free(accum); free(cnt);
    free(acc); free(radius);
}
