// Siehe mesh_grow.h. Wachstum = Extrusion auf einem einzigen geschlossenen Mesh.
#include "mesh_grow.h"
#include "treepriv.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define GOLDEN 2.39996323f
#define MAXK 16

// --- Wachs-Mesh: Vertices + Faces (Quads; d<0 => Dreieck). Faces loeschbar. ---
typedef struct {
    V3*  v;   int nv, capv;
    int* f;   int nf, capf;        // stride 4: a,b,c,d  (d<0 -> Tri)
    char* dead;
} GMesh;

static int gm_addv(GMesh* m, V3 p){
    if (m->nv>=m->capv){ m->capv=m->capv?m->capv*2:1024; m->v=realloc(m->v,sizeof(V3)*m->capv); }
    m->v[m->nv]=p; return m->nv++;
}
static int gm_addf(GMesh* m, int a,int b,int c,int d){
    if (m->nf>=m->capf){ int n=m->capf?m->capf*2:1024; m->f=realloc(m->f,sizeof(int)*4*n);
                         m->dead=realloc(m->dead,n); m->capf=n; }
    int* o=&m->f[m->nf*4]; o[0]=a;o[1]=b;o[2]=c;o[3]=d; m->dead[m->nf]=0; return m->nf++;
}
static V3 gm_facenormal(GMesh* m, int fi){
    int* o=&m->f[fi*4];
    V3 a=m->v[o[0]], b=m->v[o[1]], c=m->v[o[2]];
    return v3norm(v3cross(v3sub(b,a), v3sub(c,a)));
}
static V3 gm_facecentroid(GMesh* m, int fi){
    int* o=&m->f[fi*4]; int n=o[3]<0?3:4;
    V3 s=v3(0,0,0); for(int i=0;i<n;++i) s=v3add(s,m->v[o[i]]);
    return v3scale(s,1.0f/n);
}

// --- Wachsende Spitze ---
typedef struct {
    int   ring[MAXK]; int K;
    V3    dir, up, pos;
    float radius;
    int   order, steps, bare;
    int   foliate;              // 0 = dieser Trieb (und tiefere Stammäste) traegt kein Laub
    float roll;
} Tip;

typedef struct { Tip* a; int n, cap, head; } Queue;
static void q_push(Queue* q, Tip t){
    if (q->n>=q->cap){ q->cap=q->cap?q->cap*2:64; q->a=realloc(q->a,sizeof(Tip)*q->cap); }
    q->a[q->n++]=t;
}

void mg_default(MGParams* p){
    p->seed=1; p->trunk_sides=10; p->base_radius=0.07f; p->step_len=0.16f;
    p->trunk_steps=26; p->bare_steps=9; p->taper=0.955f; p->min_radius=0.005f;
    p->twig_radius=0.013f;
    p->branch_chance=0.85f; p->max_order=3; p->terminal_fork=1;
    p->branch_angle=55.0f; p->branch_angle_var=12.0f;
    p->order_len=0.62f; p->order_radius=0.52f; p->wander=7.0f;
    p->leader_bias=0.18f; p->branch_up_bias=0.12f; p->conical=0.0f;
    p->whorl_count=0; p->whorl_spacing=4; p->foliage_factor=5.5f; p->foliage_on_leader=0; p->crown_base=0.0f; p->shade_prune=0.0f;
}

// Rotation-Minimizing-Frame per Doppelreflexion (Wang et al. 2008): transportiert
// die Referenznormale x0 von (p0,t0) nach (p1,t1) nahezu torsionsfrei -> kein Twist.
static V3 rmf_double(V3 p0, V3 p1, V3 t0, V3 t1, V3 x0){
    V3 v1=v3sub(p1,p0); float c1=v3dot(v1,v1);
    if (c1<1e-12f) return x0;
    V3 rL=v3sub(x0, v3scale(v1, 2.0f/c1*v3dot(v1,x0)));
    V3 tL=v3sub(t0, v3scale(v1, 2.0f/c1*v3dot(v1,t0)));
    V3 v2=v3sub(t1,tL); float c2=v3dot(v2,v2);
    if (c2<1e-12f) return v3norm(rL);
    V3 x1=v3sub(rL, v3scale(v2, 2.0f/c2*v3dot(v2,rL)));
    return v3norm(x1);
}

// Cap-Extrusion: offenen Ring der Spitze einen Schritt weiter ziehen.
// Legt K Seiten-Quads an; firstFace = Index des ersten. ringOut = neuer Ring.
static int extrude_cap(GMesh* m, Tip* t, V3 olddir, float step, float newRadius, int* ringOut){
    V3 npos = v3add(t->pos, v3scale(t->dir, step));
    V3 N = rmf_double(t->pos, npos, olddir, t->dir, t->up);  // torsionsfrei transportieren
    N = v3norm(v3sub(N, v3scale(t->dir, v3dot(N,t->dir))));  // exakt senkrecht zu dir
    V3 B = v3norm(v3cross(t->dir, N));
    t->up = N;
    int K=t->K;
    for (int k=0;k<K;++k){
        float ang=6.2831853f*k/K;
        V3 d=v3add(v3scale(N,cosf(ang)), v3scale(B,sinf(ang)));
        ringOut[k]=gm_addv(m, v3add(npos, v3scale(d,newRadius)));
    }
    int first=m->nf;
    for (int k=0;k<K;++k)
        gm_addf(m, t->ring[k], t->ring[(k+1)%K], ringOut[(k+1)%K], ringOut[k]);
    t->pos=npos; t->radius=newRadius;
    return first;
}

// Verzweigung: eine Seitenflaeche fi extrudieren -> neuer Ast (4-seitig), echt
// aus dem Stamm. Die Flaeche wird ersetzt (kein Loch) -> bleibt geschlossen.
static Tip branch_from_face(GMesh* m, int fi, V3 bdir, float bradius, float step){
    int o[4]; memcpy(o, &m->f[fi*4], sizeof(int)*4);
    V3 ctr=gm_facecentroid(m, fi);
    V3 up = fabsf(bdir.y)<0.9f ? v3(0,1,0) : v3(1,0,0);
    V3 N,B; frame_from(bdir, up, &N,&B);

    float mind=1e30f;
    for (int i=0;i<4;++i){ float d=v3len(v3sub(m->v[o[i]],ctr)); if(d<mind)mind=d; }
    float r = bradius < mind*0.9f ? bradius : mind*0.9f;

    m->dead[fi]=1;                                      // Wandflaeche entfernen
    const int KB=8;
    // REGULAERER Achteck-Querschnitt (echter Kreis) am Ansatz UND am ersten Ring
    // -> gleich grosse Segmente, keine Verzerrung. Winkel an extrude_cap (Start N).
    int inner[8], nr[8];
    V3 npos=v3add(ctr, v3scale(bdir, step));
    for (int j=0;j<KB;++j){
        float a=6.2831853f*j/KB;
        V3 d=v3add(v3scale(N,cosf(a)), v3scale(B,sinf(a)));
        inner[j]=gm_addv(m, v3add(ctr,  v3scale(d, r)));
        nr[j]   =gm_addv(m, v3add(npos, v3scale(d, r)));
    }
    for (int j=0;j<KB;++j)                               // Rohr: Ansatzkreis -> erster Ring
        gm_addf(m, inner[j], inner[(j+1)%KB], nr[(j+1)%KB], nr[j]);

    // Kragen: Stamm-Quad(4) -> Ansatz-Achteck(8) per winkelbasiertem Ring-Stitch.
    float oa[4];
    for (int i=0;i<4;++i){ V3 rel=v3sub(m->v[o[i]],ctr);
        float a=atan2f(v3dot(rel,B), v3dot(rel,N)); if(a<0)a+=6.2831853f; oa[i]=a; }
    int s = ((int)lroundf(oa[0]/6.2831853f*KB)) % KB; if(s<0)s+=KB;
    int ia=0, ib=0;
    while (ia<4 || ib<KB){
        int oc=o[ia%4];
        float ta=(float)ia/4.0f, tb=(float)ib/KB;
        if (ib>=KB || (ia<4 && ta<=tb)){
            gm_addf(m, oc, o[(ia+1)%4], inner[(s+ib)%KB], -1);     // ueber eine Stammkante
            ia++;
        } else {
            gm_addf(m, oc, inner[(s+ib+1)%KB], inner[(s+ib)%KB], -1); // ueber eine Achteckkante
            ib++;
        }
    }
    Tip b; b.K=KB; for(int j=0;j<KB;++j) b.ring[j]=nr[j];
    b.dir=bdir; b.up=N; b.pos=npos; b.radius=r; b.roll=0;
    return b;
}

// Spitze schliessen. forward: spitz zulaufende Kappe (Twig-Ende), sonst Bodenkappe.
static void cap_ring(GMesh* m, Tip* t, int forward){
    V3 c=v3add(t->pos, v3scale(t->dir, t->radius*(forward?2.4f:-0.6f)));
    int ci=gm_addv(m, c);
    int K=t->K;
    for (int k=0;k<K;++k){
        if (forward) gm_addf(m, ci, t->ring[k], t->ring[(k+1)%K], -1);
        else         gm_addf(m, ci, t->ring[(k+1)%K], t->ring[k], -1);
    }
}

static void push_lp(float** a, int* n, int* cap, V3 p, V3 d){
    if (*n+6 > *cap){ *cap = *cap? *cap*2 : 256; *a = realloc(*a, sizeof(float)*(*cap)); }
    float* o=&(*a)[*n]; *n += 6;
    o[0]=p.x;o[1]=p.y;o[2]=p.z; o[3]=d.x;o[4]=d.y;o[5]=d.z;
}

// Blatt-/Nadel-Ansatz-Stufe: die feinste "Zweigebene". Erzeugt KEINE Geometrie,
// sondern verteilt rund um den Trieb (Umfang) Ansatzpunkte AUF DER TRIEBOBERFLAECHE
// mit auswaerts gerichtetem Stiel-Vektor (radial + etwas vorwaerts). So sitzt jedes
// Blatt/jeder Nadeltrieb garantiert am Zweig und waechst nach aussen (wie SpeedTrees
// Leaf-Generator an der Spine). roll = laufender Azimut fuer Phyllotaxis.
static void emit_leaf_twigs(float** a, int* n, int* cap, V3 pos, V3 dir, V3 up,
                            float radius, int count, float roll, Rng* rng){
    V3 N,B; frame_from(dir, up, &N,&B);
    if (count<1) count=1;
    for (int i=0;i<count;++i){
        float az = roll + 6.2831853f*((float)i/count) + rng_pm(rng)*0.30f;
        V3 radial = v3add(v3scale(N,cosf(az)), v3scale(B,sinf(az)));   // senkrecht zum Trieb, auswaerts
        V3 surf   = v3add(pos, v3scale(radial, radius*0.95f));          // Ansatz an der Oberflaeche
        V3 pdir   = v3norm(v3add(radial, v3scale(dir, 0.40f)));         // Stiel: auswaerts + leicht vorwaerts
        push_lp(a,n,cap, surf, pdir);
    }
}

// Einen Seitentrieb am Wandquad (first+k0 fuer Azimut 'roll') ansetzen.
static void spawn_lateral(GMesh* m, Tip* t, const MGParams* p, Rng* rng, Queue* q,
                          int first, float roll, int s){
    int k0=((int)(roll/6.2831853f*t->K))%t->K; if(k0<0)k0+=t->K;
    int fi=first+k0; if(m->dead[fi]) return;
    V3 fn=gm_facenormal(m,fi);
    float a=(p->branch_angle+rng_pm(rng)*p->branch_angle_var)*0.01745f;
    V3 bdir=v3norm(v3add(v3scale(t->dir,cosf(a)), v3scale(fn,sinf(a))));
    float br=t->radius*p->order_radius;
    if (br<=p->min_radius) return;
    // Shade-Pruning: nach innen (zum Stamm) wachsende Aeste ab Ordnung 2 sind
    // verschattet -> mit Wahrscheinlichkeit shade_prune weglassen (geschlossene
    // Aussenhuelle, weniger sichtbares Innenskelett).
    if (p->shade_prune>0.0f && t->order>=2){
        float rl=sqrtf(t->pos.x*t->pos.x+t->pos.z*t->pos.z);
        if (rl>1e-4f){
            float dout=(bdir.x*t->pos.x+bdir.z*t->pos.z)/rl;   // >0 auswaerts, <0 einwaerts
            if (dout < -0.05f && rng_f(rng) < p->shade_prune) return;
        }
    }
    Tip b=branch_from_face(m,fi,bdir,br,p->step_len);
    b.order=t->order+1;
    float clen=p->order_len;
    if (t->order==0 && p->conical>0.0f) clen*=(1.0f - p->conical*((float)s/(float)t->steps));
    b.steps=(int)(t->steps*clen); if(b.steps<3)b.steps=3; b.bare=1;
    // Kronenbasis: vom Stamm (Ordnung 0) abgehende Aeste unterhalb crown_base sind
    // selbst-ausgeastet -> tragen kein Laub (Kiefer: Krone nur oben).
    b.foliate = t->foliate && (t->order!=0 || s >= (int)(p->crown_base * t->steps));
    q_push(q,b);
}

void mg_build(const MGParams* p, TreeMesh* out){
    GMesh m; memset(&m,0,sizeof(m));
    Rng rng; rng_seed(&rng, p->seed);
    float* lp=NULL; int nlp=0, lpcap=0;          // Blatt-Ansatzpunkte
    float leaf_thr = p->twig_radius * p->foliage_factor;  // Blaetter auf duennen Trieben

    // --- Samen: Basisring + Bodenkappe ---
    int K=p->trunk_sides; if(K>MAXK)K=MAXK;
    Tip trunk; trunk.K=K; trunk.dir=v3(0,1,0); trunk.up=v3(0,0,1);
    trunk.pos=v3(0,0,0); trunk.radius=p->base_radius;
    trunk.order=0; trunk.steps=p->trunk_steps; trunk.bare=p->bare_steps; trunk.roll=0; trunk.foliate=1;
    V3 N,B; frame_from(trunk.dir, trunk.up, &N,&B);
    for (int k=0;k<K;++k){
        float ang=6.2831853f*k/K;
        V3 d=v3add(v3scale(N,cosf(ang)), v3scale(B,sinf(ang)));
        trunk.ring[k]=gm_addv(&m, v3add(trunk.pos, v3scale(d,trunk.radius)));
    }
    { Tip tmp=trunk; cap_ring(&m,&tmp,0); }            // Bodenkappe (nach unten)

    Queue q; memset(&q,0,sizeof(q));
    q_push(&q, trunk);

    while (q.head < q.n){
        Tip t = q.a[q.head++];
        int newring[MAXK];
        int lastFirst = -1;
        float leafroll = t.roll;                        // laufender Azimut der Blatt-Ansatzpunkte
        for (int s=0; s<t.steps; ++s){
            if (m.nv > 200000) break;            // harte Sicherheitsgrenze (Tris)
            V3 olddir = t.dir;
            // Richtung: Schlaengeln + Tropismus. Stamm haelt Leittrieb gerade nach
            // oben (leader_bias); Aeste folgen branch_up_bias (negativ = haengend).
            V3 Nf,Bf; frame_from(t.dir, t.up, &Nf,&Bf);
            float wr=p->wander*0.01745f;
            float ub = (t.order==0) ? p->leader_bias : p->branch_up_bias;
            V3 want=t.dir;
            want=v3add(want, v3scale(Nf, rng_pm(&rng)*wr));
            want=v3add(want, v3scale(Bf, rng_pm(&rng)*wr));
            want=v3add(want, v3scale(v3(0,1,0), ub));
            t.dir=v3norm(want);

            float nr = t.radius * p->taper;
            int first = extrude_cap(&m, &t, olddir, p->step_len, nr, newring);
            lastFirst = first;
            memcpy(t.ring, newring, sizeof(int)*t.K);

            int leader_ok = (t.order!=0) || (s >= (int)(p->crown_base * t.steps));   // Leittrieb erst ab Kronenbasis benadeln
            int foliated = t.foliate && leader_ok && ((t.order>=1) || (p->foliage_on_leader && t.radius < leaf_thr));   // Nadelbaeume: auch der duenne Wipfel
            if (foliated && t.radius < leaf_thr){       // feinste Zweigebene: Ansatzpunkte rundum auf der Oberflaeche
                leafroll += GOLDEN;                     // Phyllotaxis entlang des Triebs
                emit_leaf_twigs(&lp,&nlp,&lpcap, t.pos, t.dir, t.up, t.radius, 3, leafroll, &rng);
            }

            if (t.bare>0){ t.bare--; }
            else if (t.order < p->max_order && m.nv < 220000){
                if (p->whorl_count>0 && t.order==0){
                    // Astquirl: an Quirlknoten N Aeste gleichmaessig rundum, sonst nichts.
                    if (((s - p->bare_steps) % p->whorl_spacing)==0){
                        for (int wb=0; wb<p->whorl_count; ++wb)
                            spawn_lateral(&m,&t,p,&rng,&q, first,
                                          wb*6.2831853f/p->whorl_count + rng_pm(&rng)*0.25f, s);
                    }
                } else if (rng_f(&rng) < p->branch_chance){
                    t.roll += GOLDEN + rng_pm(&rng)*0.4f;
                    spawn_lateral(&m,&t,p,&rng,&q, first, t.roll, s);
                }
            }
            if (t.radius < p->min_radius) break;
        }
        // Endgabel: Stamm/Ast teilt sich am Ende in 2 Triebe (statt flacher Kappe),
        // solange noch dick genug. Sonst spitz zulaufende Kappe.
        if (p->terminal_fork && lastFirst >= 0 && t.radius > p->twig_radius && t.order <= p->max_order && m.nv < 220000){
            int km[2] = { 0, t.K/2 };
            for (int j=0;j<2;++j){
                int fi = lastFirst + km[j];
                if (m.dead[fi]) continue;
                V3 fn = gm_facenormal(&m, fi);
                V3 bdir = v3norm(v3add(t.dir, v3scale(fn, 0.55f)));   // vorwaerts + auseinander
                float br = t.radius * 0.74f;
                Tip b = branch_from_face(&m, fi, bdir, br, p->step_len);
                b.order = t.order + 1;
                b.steps = (int)(t.steps * p->order_len); if (b.steps<3) b.steps=3;
                b.bare = 1; b.foliate = t.foliate;
                q_push(&q, b);
            }
        }
        cap_ring(&m, &t, 1);                            // Spitze (spitz) schliessen
        if (t.foliate && ((t.order>=1) || (p->foliage_on_leader && t.radius < leaf_thr*1.7f)) && t.radius < leaf_thr*1.7f)
            emit_leaf_twigs(&lp,&nlp,&lpcap, t.pos, t.dir, t.up, t.radius, 4, leafroll+1.1f, &rng);  // Laubbueschel an der Triebspitze
    }

    // --- Export: triangulieren, Normalen, TreeMesh ---
    V3* nrm=(V3*)calloc(m.nv, sizeof(V3));
    // Zaehle Dreiecke
    for (int fi=0; fi<m.nf; ++fi){
        if (m.dead[fi]) continue;
        int* o=&m.f[fi*4];
        int tri[2][3]; int nt = o[3]<0?1:2;
        tri[0][0]=o[0]; tri[0][1]=o[1]; tri[0][2]=o[2];
        if (nt==2){ tri[1][0]=o[0]; tri[1][1]=o[2]; tri[1][2]=o[3]; }
        for (int ti=0; ti<nt; ++ti){
            V3 a=m.v[tri[ti][0]], b=m.v[tri[ti][1]], c=m.v[tri[ti][2]];
            V3 fn=v3cross(v3sub(b,a), v3sub(c,a));
            nrm[tri[ti][0]]=v3add(nrm[tri[ti][0]],fn);
            nrm[tri[ti][1]]=v3add(nrm[tri[ti][1]],fn);
            nrm[tri[ti][2]]=v3add(nrm[tri[ti][2]],fn);
        }
    }
    MeshBuilder mb; mb_init(&mb);
    int* remap=(int*)malloc(sizeof(int)*m.nv);
    for (int i=0;i<m.nv;++i){
        V3 nn=v3norm(nrm[i]);
        remap[i]=(int)mb_vert(&mb, m.v[i], nn, 0.0f, m.v[i].y, v3(0,1,0));
    }
    for (int fi=0; fi<m.nf; ++fi){
        if (m.dead[fi]) continue;
        int* o=&m.f[fi*4];
        mb_tri(&mb, remap[o[0]], remap[o[1]], remap[o[2]]);
        if (o[3]>=0) mb_tri(&mb, remap[o[0]], remap[o[2]], remap[o[3]]);
    }
    mb_finish(&mb, out);
    out->leaf_pts = lp; out->leaf_pt_count = nlp/6;

    free(nrm); free(remap); free(m.v); free(m.f); free(m.dead); free(q.a);
}
