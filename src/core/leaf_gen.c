#include "leaf_gen.h"
#include "treepriv.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

void leaf_default(LeafParams* p){
    memset(p,0,sizeof(*p));
    p->kind=LEAF_BROAD; p->segments=28; p->length=1.0f; p->width=0.34f;
    p->widest=0.45f; p->base_fill=0.0f; p->base_skew=0.0f; p->tip=0.5f; p->lobes=0; p->lobe_depth=0.0f;
    p->serration=0.0f; p->fold=0.10f; p->curve=0.16f;
    p->palmate_lobes=5; p->palmate_spread=78.0f; p->needle_width=0.03f; p->leaflets=0;
    p->needle_len=0.17f; p->needle_fwd=0.64f; p->droop=0;
    p->midrib=1.0f; p->vein_count=7; p->vein_angle=52.0f; p->vein_strength=0.5f;
    p->card_w=0.055f; p->card_h=0.075f; p->cards_per_point=3; p->card_budget=4200;
}

static float profile_w(const LeafParams* p, float t);   // weiter unten definiert

// ============================================================================
//  Aderung waechst per 2D-Space-Colonization in der Spreite, wird in ein flaches
//  Hoehenfeld rasterisiert und daraus die Normalmap gebacken.
// ============================================================================

// Aussenradius der handfoermigen Spreite (Laenge=1) bei Winkel th.
static float palmate_outline(const LeafParams* p, float th){
    float spread=p->palmate_spread*0.01745f;
    if (fabsf(th)>spread) return 0.0f;
    int nl=p->palmate_lobes; if(nl<3)nl=3;
    float t=(th+spread)/(2.0f*spread);
    float x=t*(nl-1), fk=x-floorf(x), tri=fabsf(2.0f*fk-1.0f);
    float outl=1.0f - p->lobe_depth*(1.0f-tri);
    outl *= 0.82f + 0.18f*cosf(th*(1.5708f/spread));
    return outl;
}
// Liegt der flache Punkt (x,y) in der Spreite? (Laenge=1)
static int leaf_inside(const LeafParams* p, float x, float y){
    if (p->kind==LEAF_PALMATE){
        float th=atan2f(x,y), r=sqrtf(x*x+y*y);
        return r <= palmate_outline(p,th);
    }
    if (y<0.0f||y>1.0f) return 0;
    return fabsf(x) <= profile_w(p,y);
}
// UV (0..1) -> flacher Punkt (x,y) der Spreite (Laenge=1).
static void flatpos(const LeafParams* p, float u, float v, float* ox, float* oy){
    if (p->kind==LEAF_PALMATE){
        float spread=p->palmate_spread*0.01745f, th=-spread+2.0f*spread*u;
        float r=palmate_outline(p,th)*v;
        *ox=sinf(th)*r; *oy=cosf(th)*r; return;
    }
    *oy=v; *ox=(u-0.5f)*2.0f*profile_w(p,v);
}

typedef struct { float x,y; int parent; } LNode;

// Hierarchisches Adernwachstum: Mittelrippe -> regelmaessige Sekundaeradern, die
// nach aussen wachsen und sich zur Spitze kruemmen (camptodrom). Palmate: je Lappen
// eine Hauptader vom Blattgrund. Liefert node[]+thick[], gibt nn.
static int grow_veins(const LeafParams* p, LNode* node, float* thick, int maxn){
    Rng rng; rng_seed(&rng, 1469u + (unsigned)(p->vein_count*97 + p->kind*13));
    int nn=0;

    if (p->kind==LEAF_PALMATE){
        node[nn].x=0; node[nn].y=0.02f; node[nn].parent=-1; nn++;
        float spread=p->palmate_spread*0.01745f; int nl=p->palmate_lobes; if(nl<3)nl=3;
        for (int k=0;k<nl && nn<maxn-40;++k){
            float th=-spread+2.0f*spread*k/(nl-1), outl=palmate_outline(p,th);
            int prev=0; float x=0,y=0.02f, dx=sinf(th),dy=cosf(th);
            for (int s=0;s<60;++s){
                x+=dx*0.035f; y+=dy*0.035f;
                if (sqrtf(x*x+y*y) > outl*0.94f) break;
                node[nn].x=x; node[nn].y=y; node[nn].parent=prev; prev=nn; nn++;
                if (nn>=maxn-40) break;
                // 2 Sekundaeradern je Hauptader
                if (s>3 && (s%5)==0){
                    for (int sd=-1;sd<=1;sd+=2){
                        float bx=x,by=y,bdx=dx*0.5f+sd*dy*0.8f,bdy=dy*0.5f-sd*dx*0.8f;
                        float l=sqrtf(bdx*bdx+bdy*bdy); bdx/=l;bdy/=l; int bp=prev;
                        for (int t=0;t<7 && nn<maxn-2;++t){
                            bx+=bdx*0.028f; by+=bdy*0.028f;
                            if(!leaf_inside(p,bx,by)) break;
                            node[nn].x=bx; node[nn].y=by; node[nn].parent=bp; bp=nn; nn++;
                        }
                    }
                }
            }
        }
    } else {
        // --- Mittelrippe ---
        int mid[256], nm=0; float Dm=0.04f, tipY=0.95f, y=0.03f;
        node[nn].x=0; node[nn].y=y; node[nn].parent=-1; mid[nm++]=nn; nn++;
        while (y<tipY && nn<maxn-200 && nm<255){
            y+=Dm; float wob=sinf(y*7.0f)*0.004f + rng_pm(&rng)*0.003f;
            node[nn].x=wob; node[nn].y=y; node[nn].parent=mid[nm-1]; mid[nm++]=nn; nn++;
        }
        // --- Sekundaeradern: weich gebogene Boegen, die zur Spitze schwingen
        // (keine geraden "Blitze"). Pro Ader leichte Winkel-/Kruemmungsvarianz. ---
        int nsec=p->vein_count; if(nsec<3)nsec=3;
        float ang0=(90.0f-p->vein_angle)*0.01745f;          // Abzweigwinkel von der Senkrechten
        for (int s=0;s<nsec;++s){
            float vt=0.12f+(0.82f-0.12f)*((s+0.5f)/nsec);   // Position laengs
            int m=mid[0]; for(int j=0;j<nm;++j) if(fabsf(node[mid[j]].y-vt)<fabsf(node[m].y-vt)) m=mid[j];
            float ang=ang0 + rng_pm(&rng)*0.12f;            // leichte Streuung
            float curve=0.10f + rng_f(&rng)*0.04f;          // Aufwaerts-Kruemmung je Ader
            for (int sd=-1;sd<=1;sd+=2){
                float px=node[m].x, py=node[m].y;
                float dx=sd*cosf(ang), dy=sinf(ang); float l=sqrtf(dx*dx+dy*dy); dx/=l;dy/=l;
                int prev=m;
                for (int t=0;t<70 && nn<maxn-2;++t){
                    px+=dx*0.024f; py+=dy*0.024f;
                    dy+=curve; dx*=0.985f;                  // stetig zur Spitze schwenken -> Bogen
                    { float ll=sqrtf(dx*dx+dy*dy); dx/=ll;dy/=ll; }
                    if (py>0.97f || fabsf(px) > profile_w(p,py)*0.92f || !leaf_inside(p,px,py)) break;
                    node[nn].x=px; node[nn].y=py; node[nn].parent=prev; prev=nn; nn++;
                }
            }
        }
    }
    if (nn<1){ node[0].x=0;node[0].y=0.5f;node[0].parent=-1; nn=1; }

    int* desc=(int*)calloc(nn,sizeof(int));
    for (int i=nn-1;i>=0;--i){ desc[i]+=1; if(node[i].parent>=0) desc[node[i].parent]+=desc[i]; }
    int maxd=1; for(int i=0;i<nn;++i) if(desc[i]>maxd) maxd=desc[i];
    for (int i=0;i<nn;++i){ float f=powf((float)desc[i]/maxd,0.42f); thick[i]=0.004f+0.018f*f; }
    free(desc);
    return nn;
}

// Laplace-Glaettung der Aderpolylinien (gegen kantige "Blitze"). Wurzel fix.
static void smooth_veins(LNode* node, int nn, int iters){
    float* sx=(float*)malloc(sizeof(float)*nn), *sy=(float*)malloc(sizeof(float)*nn);
    int*   cn=(int*)malloc(sizeof(int)*nn);
    for (int it=0;it<iters;++it){
        for (int i=0;i<nn;++i){ sx[i]=0; sy[i]=0; cn[i]=0; }
        for (int i=1;i<nn;++i){ int pa=node[i].parent;
            sx[i]+=node[pa].x; sy[i]+=node[pa].y; cn[i]++;
            sx[pa]+=node[i].x; sy[pa]+=node[i].y; cn[pa]++; }
        for (int i=1;i<nn;++i) if(cn[i]>0){
            node[i].x=0.5f*node[i].x+0.5f*(sx[i]/cn[i]);
            node[i].y=0.5f*node[i].y+0.5f*(sy[i]/cn[i]); }
    }
    free(sx);free(sy);free(cn);
}

static float dist_seg(float px,float py,float ax,float ay,float bx,float by){
    float dx=bx-ax, dy=by-ay, l2=dx*dx+dy*dy;
    float t = l2>1e-9f ? ((px-ax)*dx+(py-ay)*dy)/l2 : 0.0f;
    t = t<0?0:(t>1?1:t);
    float cx=ax+t*dx, cy=ay+t*dy;
    return sqrtf((px-cx)*(px-cx)+(py-cy)*(py-cy));
}
// Bilineares Sampling des flachen Hoehenfelds an UV(u,v).
static float sampleHB(const float* HB,int G,float x0,float x1,float y0,float y1,
                      const LeafParams* p,float u,float v){
    float fx,fy; flatpos(p,u,v,&fx,&fy);
    float hx=((fx-x0)/(x1-x0))*G-0.5f, hy=((fy-y0)/(y1-y0))*G-0.5f;
    int ix=(int)floorf(hx), iy=(int)floorf(hy);
    float tx=hx-ix, ty=hy-iy;
    if(ix<0||iy<0||ix>=G-1||iy>=G-1) return 0.0f;
    float a=HB[iy*G+ix],b=HB[iy*G+ix+1],c=HB[(iy+1)*G+ix],d=HB[(iy+1)*G+ix+1];
    return a*(1-tx)*(1-ty)+b*tx*(1-ty)+c*(1-tx)*ty+d*tx*ty;
}

void leaf_bake_normalmap(const LeafParams* p, unsigned char* rgba, int W, int H){
    // Nadeln: KEINE Blattaderung (die ergibt auf den schmalen Nadel-UV-Streifen ein
    // sackleinen-artiges Muster). Stattdessen ein gerundeter Nadel-Querschnitt:
    // jede Nadel belegt eine UV-Zeile u=0..1 -> Halbzylinder-Normale quer (u).
    if (p->kind==LEAF_NEEDLE){
        for (int y=0;y<H;++y){
            for (int x=0;x<W;++x){
                float u=(x+0.5f)/W;
                float c=2.0f*u-1.0f;                 // -1..1 ueber die Nadelbreite
                float h=sqrtf(fmaxf(0.0f,1.0f-c*c)); // Halbzylinder-Hoehe
                float nx=c, ny=0.0f, nz=h;           // = Aussennormale (bereits normiert)
                unsigned char* o=&rgba[(y*W+x)*4];
                o[0]=(unsigned char)((nx*0.5f+0.5f)*255.0f);
                o[1]=(unsigned char)((ny*0.5f+0.5f)*255.0f);
                o[2]=(unsigned char)((nz*0.5f+0.5f)*255.0f);
                o[3]=(unsigned char)((1.0f-h)*90.0f);// Raender leicht abdunkeln
            }
        }
        return;
    }
    int maxn=8000;
    LNode* node=(LNode*)malloc(sizeof(LNode)*maxn);
    float* thick=(float*)malloc(sizeof(float)*maxn);
    int nn=grow_veins(p,node,thick,maxn);
    smooth_veins(node,nn,9);                        // gegen kantige "Blitze"

    // Flaches Hoehenfeld der Adern (Spreite-Koordinaten [-1,1]x[-0.05,1.1]).
    int G=384; float x0=-1.0f,x1=1.0f,y0=-0.05f,y1=1.10f;
    float* HB=(float*)calloc((size_t)G*G,sizeof(float));
    #define HX(X) (((X)-x0)/(x1-x0)*G)
    #define HY(Y) (((Y)-y0)/(y1-y0)*G)
    #define RASTER_SEG(AX,AY,BX,BY,HW,AMP) do{ \
        float _ax=(AX),_ay=(AY),_bx=(BX),_by=(BY),_hw=(HW),_amp=(AMP); \
        int _gx0=(int)fminf(HX(_ax),HX(_bx))-5,_gx1=(int)fmaxf(HX(_ax),HX(_bx))+5; \
        int _gy0=(int)fminf(HY(_ay),HY(_by))-5,_gy1=(int)fmaxf(HY(_ay),HY(_by))+5; \
        if(_gx0<0)_gx0=0; if(_gy0<0)_gy0=0; if(_gx1>=G)_gx1=G-1; if(_gy1>=G)_gy1=G-1; \
        for(int _gy=_gy0;_gy<=_gy1;++_gy)for(int _gx=_gx0;_gx<=_gx1;++_gx){ \
            float _px=x0+(_gx+0.5f)/G*(x1-x0),_py=y0+(_gy+0.5f)/G*(y1-y0); \
            float _d=dist_seg(_px,_py,_ax,_ay,_bx,_by); \
            float _hh=_amp*expf(-(_d*_d)/(2.0f*_hw*_hw)); \
            if(_hh>HB[_gy*G+_gx])HB[_gy*G+_gx]=_hh; } }while(0)
    for (int i=0;i<nn;++i){                          // Mittelrippe + Sekundaeradern
        int pa=node[i].parent; if(pa<0) continue;
        RASTER_SEG(node[i].x,node[i].y,node[pa].x,node[pa].y, thick[i], 0.30f+0.42f*(thick[i]/0.024f));  // Adern weicher
    }
    // Tertiaeres retikulaeres Netz (Areolen) per Gabriel-Graph dichter Punkte.
    {
        Rng rng; rng_seed(&rng, 7321u+(unsigned)(p->kind*53+p->vein_count));
        int NP=520; float* gx=(float*)malloc(sizeof(float)*NP), *gy=(float*)malloc(sizeof(float)*NP);
        int ng=0, guard=0;
        while (ng<NP && guard<NP*60){ guard++;
            float x=rng_pm(&rng)*1.05f, y=(p->kind==LEAF_PALMATE)?rng_pm(&rng)*1.05f:rng_f(&rng);
            if (leaf_inside(p,x,y)){ gx[ng]=x; gy[ng]=y; ng++; }
        }
        float maxd=0.155f;
        for (int i=0;i<ng;++i) for(int j=i+1;j<ng;++j){
            float dx=gx[j]-gx[i], dy=gy[j]-gy[i], d2=dx*dx+dy*dy;
            if (d2>maxd*maxd) continue;
            float mx=(gx[i]+gx[j])*0.5f, my=(gy[i]+gy[j])*0.5f, r2=d2*0.25f;
            int ok=1;                                  // Gabriel: kein Punkt im Kreis ueber ij
            for (int k=0;k<ng;++k){ if(k==i||k==j) continue;
                float ex=gx[k]-mx, ey=gy[k]-my; if(ex*ex+ey*ey<r2){ ok=0; break; } }
            if (ok) RASTER_SEG(gx[i],gy[i],gx[j],gy[j], 0.0035f, 0.035f);  // Areolen subtil
        }
        free(gx); free(gy);
    }
    // Hoehenfeld leicht glaetten (gegen kantiges/crunchy Netz).
    {
        float* tmp=(float*)malloc(sizeof(float)*G*G);
        for (int gy=0;gy<G;++gy) for(int gx=0;gx<G;++gx){
            float s=0; int n=0;
            for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx){
                int yy=gy+dy,xx=gx+dx; if(xx<0||yy<0||xx>=G||yy>=G)continue;
                s+=HB[yy*G+xx]; n++; }
            tmp[gy*G+gx]=s/n;
        }
        memcpy(HB,tmp,sizeof(float)*G*G); free(tmp);
    }
    #undef HX
    #undef HY
    #undef RASTER_SEG
    // Aus dem Hoehenfeld die Normalmap im UV-Raum backen.
    float du=1.0f/W, dv=1.0f/H, S=2.0f;   // schwaechere Normalmap (kein Sackleinen-Ripple)
    for (int y=0;y<H;++y){ float v=(y+0.5f)*dv;
        for (int x=0;x<W;++x){ float u=(x+0.5f)*du;
            float hl=sampleHB(HB,G,x0,x1,y0,y1,p,u-du,v), hr=sampleHB(HB,G,x0,x1,y0,y1,p,u+du,v);
            float hd=sampleHB(HB,G,x0,x1,y0,y1,p,u,v-dv), hup=sampleHB(HB,G,x0,x1,y0,y1,p,u,v+dv);
            float nx=-(hr-hl)*S, ny=-(hup-hd)*S, nz=1.0f;
            float inv=1.0f/sqrtf(nx*nx+ny*ny+nz*nz); nx*=inv; ny*=inv; nz*=inv;
            float m=sampleHB(HB,G,x0,x1,y0,y1,p,u,v); m=m>1?1:(m<0?0:m);
            unsigned char* o=&rgba[(y*W+x)*4];
            o[0]=(unsigned char)((nx*0.5f+0.5f)*255.0f);
            o[1]=(unsigned char)((ny*0.5f+0.5f)*255.0f);
            o[2]=(unsigned char)((nz*0.5f+0.5f)*255.0f);
            o[3]=(unsigned char)(m*255.0f);
        }
    }
    free(node);free(thick);free(HB);
}

// Halbbreite (Anteil der Laenge) an Position t entlang der Mittelrippe.
static float profile_w(const LeafParams* p, float t){
    if (p->kind==LEAF_NEEDLE){
        float w = p->needle_width*(1.0f - 0.12f*t);
        if (t>0.82f) w *= (1.0f-t)/0.18f;          // Spitze
        return w;
    }
    // Eiform/Ellipse: Beta-Profil mit Maximum bei 'widest'. Die Basis ist IMMER
    // gerundet (Exponent >=~1); 'tip' zieht NUR die Spitze aus (klein=gerundet/
    // elliptisch wie Buche, gross=zugespitzt/acuminat wie Eiche/Birke) - statt wie
    // bisher beide Enden gleichzeitig zu spitzen (Rauten-/Drachenform).
    float a = p->widest*1.5f + 0.80f;                  // niedriger Exponent -> volle, gerundete Basis
    float b = (1.0f-p->widest)*1.5f + 0.95f - p->tip*1.25f;  // tip zieht nur die Spitze aus
    if (b<0.55f) b=0.55f;
    float peak = powf(p->widest,a)*powf(1.0f-p->widest,b);
    float w = (peak>1e-6f) ? powf(t,a)*powf(1.0f-t,b)/peak : 0.0f;
    w *= p->width;
    if (p->base_fill>0.0f) w += p->base_fill*p->width*expf(-t*9.0f);  // geohrte Basis
    if (p->lobes>0){                                                  // Fiederlappen
        float lob = 0.5f+0.5f*cosf(6.2831853f*p->lobes*t);
        w *= 1.0f - p->lobe_depth*lob;
    }
    if (p->serration>0.0f){                                           // Saegezahn
        float f = (p->lobes>0?p->lobes:7)*2.0f;
        float saw = fabsf(2.0f*(t*f - floorf(t*f+0.5f)));
        w *= 1.0f - p->serration*0.45f*saw;
    }
    return w;
}

// Eine Spreite: Mittelrippe ab 'base' in Richtung Winkel ang (XY-Ebene), Laenge
// length*lenscale. Streifen aus links/mitte/rechts mit Faltung + Kruemmung.
static void build_blade(MeshBuilder* mb, const LeafParams* p, V3 base,
                        float ang, float lenscale){
    int N=p->segments; if(N<4)N=4;
    int nv=(N+1)*3;
    V3* pos=(V3*)malloc(sizeof(V3)*nv);
    V3* nrm=(V3*)calloc(nv,sizeof(V3));
    float* uu=(float*)malloc(sizeof(float)*nv);
    V3 dir = v3(sinf(ang), cosf(ang), 0.0f);          // Mittelrippe
    V3 side= v3(cosf(ang),-sinf(ang), 0.0f);          // quer
    float L = p->length*lenscale;
    for (int i=0;i<=N;++i){
        float t=(float)i/N;
        float w = profile_w(p,t) * L;
        float z = -p->curve*L*t*t;                    // Laengskruemmung
        float fz= p->fold*w;                          // Randanhebung (Rinne)
        // Asymmetrische Basis (Ulme): untere Blatthaelfte einseitig voller (schiefe
        // Basis). Wirkt bis zur Blattmitte, damit es im Render deutlich liest.
        float skf = p->base_skew * (1.0f-t);
        float wl = w*(1.0f+skf*0.9f), wr = w*(1.0f-skf*0.9f);
        V3 c  = v3add(base, v3add(v3scale(dir, t*L), v3(0,0,z)));
        int b3=i*3;
        pos[b3+0]=v3add(c, v3add(v3scale(side,-wl), v3(0,0,fz))); uu[b3+0]=0.0f;
        pos[b3+1]=c;                                              uu[b3+1]=0.5f;
        pos[b3+2]=v3add(c, v3add(v3scale(side, wr), v3(0,0,fz))); uu[b3+2]=1.0f;
    }
    for (int i=0;i<N;++i){
        int a=i*3, d=(i+1)*3;
        int tri[4][3]={{a,a+1,d+1},{a,d+1,d},{a+1,a+2,d+2},{a+1,d+2,d+1}};
        for(int k=0;k<4;++k){
            V3 A=pos[tri[k][0]],B=pos[tri[k][1]],C=pos[tri[k][2]];
            V3 fn=v3cross(v3sub(B,A),v3sub(C,A));
            nrm[tri[k][0]]=v3add(nrm[tri[k][0]],fn);
            nrm[tri[k][1]]=v3add(nrm[tri[k][1]],fn);
            nrm[tri[k][2]]=v3add(nrm[tri[k][2]],fn);
        }
    }
    unsigned* idx=(unsigned*)malloc(sizeof(unsigned)*nv);
    for (int i=0;i<nv;++i)
        idx[i]=mb_lvert(mb,pos[i],v3norm(nrm[i]),uu[i],(float)(i/3)/N);
    for (int i=0;i<N;++i){
        int a=i*3,d=(i+1)*3;
        mb_ltri(mb, idx[a],idx[a+1],idx[d+1]); mb_ltri(mb, idx[a],idx[d+1],idx[d]);
        mb_ltri(mb, idx[a+1],idx[a+2],idx[d+2]); mb_ltri(mb, idx[a+1],idx[d+2],idx[d+1]);
    }
    free(pos);free(nrm);free(uu);free(idx);
}

// Handfoermiges Blatt (Ahorn) als EIN zusammenhaengendes Mesh: radiales Netz vom
// Blattgrund (Mitte) zum gelappten Aussenrand. Aussenradius(Winkel) hat Spitzen an
// den Lappen und Buchten dazwischen -> eine durchgehende Spreite, keine Ueberlappung.
static void build_palmate(MeshBuilder* mb, const LeafParams* p){
    int R=6;                                   // radiale Ringe
    int A=p->segments; if(A<16)A=16;           // Winkel-Abtastung
    int nl=p->palmate_lobes; if(nl<3)nl=3;
    float spread=p->palmate_spread*0.01745f;

    int nv = 1 + R*(A+1);
    V3* pos=(V3*)malloc(sizeof(V3)*nv);
    V3* nrm=(V3*)calloc(nv,sizeof(V3));
    float* uu=(float*)malloc(sizeof(float)*nv);
    float* vv=(float*)malloc(sizeof(float)*nv);
    pos[0]=v3(0,0,0); uu[0]=0.5f; vv[0]=0.0f;  // Blattgrund (Mitte)

    for (int i=1;i<=R;++i){
        for (int j=0;j<=A;++j){
            float t=(float)j/A, th=-spread+2.0f*spread*t;
            // Lappenspitzen herausgezogen, Buchten geradlinig dazwischen
            // (dreieckiges Profil zwischen den nl Lappenmitten).
            float x=t*(nl-1), fk=x-floorf(x);
            float tri=fabsf(2.0f*fk-1.0f);                      // 1 an Spitze, 0 in Bucht
            float outl=p->length*(1.0f - p->lobe_depth*(1.0f-tri));
            outl *= 0.82f + 0.18f*cosf(th*(1.5708f/spread));    // Seitenlappen etwas kuerzer
            if (p->serration>0.0f){
                float f=(nl-1)*4.0f, saw=fabsf(2.0f*(t*f-floorf(t*f+0.5f)));
                outl *= 1.0f - p->serration*0.10f*saw;
            }
            float rr = outl*(float)i/R;
            V3 dir=v3(sinf(th),cosf(th),0.0f);
            float z=-p->curve*p->length*(float)(i*i)/(float)(R*R);
            int idx=1+(i-1)*(A+1)+j;
            pos[idx]=v3add(v3scale(dir,rr), v3(0,0,z));
            uu[idx]=t; vv[idx]=(float)i/R;
        }
    }
    // Flaechen + Normalen-Akkumulation
    #define PIDX(i,j) (1+((i)-1)*(A+1)+(j))
    for (int j=0;j<A;++j){                       // Faecher von der Mitte zum Ring 1
        int a=0,b=PIDX(1,j),c=PIDX(1,j+1);
        V3 fn=v3cross(v3sub(pos[b],pos[a]),v3sub(pos[c],pos[a]));
        nrm[a]=v3add(nrm[a],fn); nrm[b]=v3add(nrm[b],fn); nrm[c]=v3add(nrm[c],fn);
    }
    for (int i=1;i<R;++i) for(int j=0;j<A;++j){   // Ringe
        int q[4]={PIDX(i,j),PIDX(i,j+1),PIDX(i+1,j+1),PIDX(i+1,j)};
        int tr[2][3]={{q[0],q[1],q[2]},{q[0],q[2],q[3]}};
        for(int k=0;k<2;++k){ V3 A2=pos[tr[k][0]],B2=pos[tr[k][1]],C2=pos[tr[k][2]];
            V3 fn=v3cross(v3sub(B2,A2),v3sub(C2,A2));
            nrm[tr[k][0]]=v3add(nrm[tr[k][0]],fn); nrm[tr[k][1]]=v3add(nrm[tr[k][1]],fn);
            nrm[tr[k][2]]=v3add(nrm[tr[k][2]],fn); }
    }
    unsigned* idx=(unsigned*)malloc(sizeof(unsigned)*nv);
    for(int i=0;i<nv;++i) idx[i]=mb_lvert(mb,pos[i],v3norm(nrm[i]),uu[i],vv[i]);
    for (int j=0;j<A;++j) mb_ltri(mb, idx[0], idx[PIDX(1,j)], idx[PIDX(1,j+1)]);
    for (int i=1;i<R;++i) for(int j=0;j<A;++j){
        mb_ltri(mb, idx[PIDX(i,j)], idx[PIDX(i,j+1)], idx[PIDX(i+1,j+1)]);
        mb_ltri(mb, idx[PIDX(i,j)], idx[PIDX(i+1,j+1)], idx[PIDX(i+1,j)]);
    }
    #undef PIDX
    free(pos);free(nrm);free(uu);free(vv);free(idx);
}

// Nadel-„Karte": ein dicht benadelter Kurztrieb (Bottlebrush) statt Einzelnadel.
// Kurze, dichte Nadeln (Picea/Abies) — nicht lange gefiederte Dreiecke.
static void build_needle_shoot(MeshBuilder* mb, const LeafParams* p){
    // Feiner, dichter Nadeltrieb: viele schmale Nadeln, vorwaerts/aufwaerts geneigt
    // (Fichten-/Tannen-Spray statt grobem Saegezahn-Kamm). needle_width/length aus JSON
    // steuern Pinus (lang) vs. Picea/Abies (kurz).
    float L=p->length; int N=(int)(L/0.0085f); if(N<44)N=44; if(N>180)N=180;
    float nl=L*p->needle_len, nw=fmaxf(p->needle_width*0.26f, 0.0042f);
    float fwd=p->needle_fwd;                      // Anteil Vorwaertsneigung (entlang Trieb)
    Rng rng; rng_seed(&rng, 99u);
    float sw=L*0.010f;                            // sehr duenne Triebachse
    unsigned s0=mb_lvert(mb,v3(-sw,0,0),v3(0,0,1),0.47f,0), s1=mb_lvert(mb,v3(sw,0,0),v3(0,0,1),0.53f,0);
    unsigned s2=mb_lvert(mb,v3(sw,L,0),v3(0,0,1),0.53f,1), s3=mb_lvert(mb,v3(-sw,L,0),v3(0,0,1),0.47f,1);
    mb_ltri(mb,s0,s1,s2); mb_ltri(mb,s0,s2,s3);
    for (int i=0;i<N;++i){
        float t=(float)(i+1)/(N+1), y=t*L; int side=(i%2)?1:-1;
        float sx=side*(1.0f-fwd) + rng_pm(&rng)*0.05f;
        V3 dir=v3norm(v3(sx, fwd + rng_pm(&rng)*0.10f, 0));
        V3 base=v3(0,y,0);
        V3 tip=v3add(base, v3scale(dir, nl*(0.8f+0.35f*rng_f(&rng))));
        V3 perp=v3norm(v3(dir.y,-dir.x,0)); perp=v3scale(perp,nw);
        unsigned a=mb_lvert(mb, v3sub(base,perp), v3(0,0,1), 0.0f, t);
        unsigned b=mb_lvert(mb, v3add(base,perp), v3(0,0,1), 1.0f, t);
        unsigned c=mb_lvert(mb, tip,             v3(0,0,1), 0.5f, t);
        mb_ltri(mb,a,b,c);
    }
}

// Gefiedertes Blatt (Esche, Eberesche): duenne Rachis, Blaettchen paarweise +
// Endblaettchen. Jedes Blaettchen ist eine kleine Spreite (build_blade).
static void build_compound_pinnate(MeshBuilder* mb, const LeafParams* p){
    int pairs=p->leaflets>0?p->leaflets:5;
    float L=p->length, rw=L*0.006f;
    // Rachis als duenner Streifen 0..0.95L
    unsigned r0=mb_lvert(mb,v3(-rw,0,0),v3(0,0,1),0.48f,0), r1=mb_lvert(mb,v3(rw,0,0),v3(0,0,1),0.52f,0);
    unsigned r2=mb_lvert(mb,v3(rw,L*0.95f,0),v3(0,0,1),0.52f,1), r3=mb_lvert(mb,v3(-rw,L*0.95f,0),v3(0,0,1),0.48f,1);
    mb_ltri(mb,r0,r1,r2); mb_ltri(mb,r0,r2,r3);
    float ls=0.34f, ang=1.02f;                       // Blaettchen-Laengenanteil + Abspreizung
    for (int i=0;i<pairs;++i){
        float t=0.14f + 0.78f*(pairs>1?(float)i/(pairs-1):0.5f);
        V3 base=v3(0,t*L,0);
        build_blade(mb,p,base, ang, ls);
        build_blade(mb,p,base,-ang, ls);
    }
    build_blade(mb,p,v3(0,L*0.93f,0), 0.0f, ls);     // Endblaettchen
}

// Handfoermig gefingertes Blatt (Rosskastanie): Blaettchen strahlen aus einem Punkt.
static void build_compound_palmate(MeshBuilder* mb, const LeafParams* p){
    int n=p->leaflets>0?p->leaflets:5;
    float spread=(p->palmate_spread>0?p->palmate_spread:80.0f)*0.01745f;
    for (int i=0;i<n;++i){
        float t=(n>1)?(float)i/(n-1):0.5f, ang=-spread+2.0f*spread*t;
        float ls=0.62f + 0.38f*(1.0f-fabsf(2.0f*t-1.0f));  // mittlere Finger laenger
        build_blade(mb,p,v3(0,0,0),ang,ls);
    }
}

void leaf_build(const LeafParams* p, TreeMesh* out){
    MeshBuilder mb; mb_init(&mb);
    if      (p->kind==LEAF_PALMATE)          build_palmate(&mb,p);
    else if (p->kind==LEAF_PINNATE)          build_compound_pinnate(&mb,p);
    else if (p->kind==LEAF_PALMATE_COMPOUND) build_compound_palmate(&mb,p);
    else if (p->kind==LEAF_NEEDLE)           build_needle_shoot(&mb,p);
    else                                     build_blade(&mb,p,v3(0,0,0),0.0f,1.0f);
    mb_finish(&mb,out);
}

void canopy_build_instances(const float* lp, int npts, float cw, float ch,
                            int ncards, int maxcards, int leaf_kind, int droop, unsigned seed,
                            float** out_inst, int* out_count){
    if (ncards<1) ncards=1; if (maxcards<64) maxcards=64;
    // Budget gleichmaessig ueber ALLE Triebe verteilen (nicht ganze Triebe ueber-
    // springen): sonst entstehen Klumpen an jedem n-ten Punkt mit kahlen Trieben
    // dazwischen -> Laub wirkt losgeloest. Mit gleicher Verteilung traegt jeder
    // Trieb Laub, jede Karte sitzt mit ihrer Basis am Ansatzpunkt (= am Zweig).
    float keep = (float)maxcards / (float)(npts*ncards); if (keep>1.0f) keep=1.0f;
    float acc = 0.0f;
    float* a=(float*)malloc((size_t)npts*ncards*TREE_CARD_FLOATS*sizeof(float));
    int k=0; Rng rng; rng_seed(&rng, seed?seed:1);
    for (int i=0;i<npts && k<maxcards;++i){
        V3 pt=v3(lp[i*6+0],lp[i*6+1],lp[i*6+2]);
        V3 dir=v3norm(v3(lp[i*6+3],lp[i*6+4],lp[i*6+5]));     // Trieb-Auswaertsrichtung
        V3 N,B; frame_from(dir, v3(0,1,0), &N,&B);            // Basis senkrecht zum Trieb
        for (int c=0;c<ncards && k<maxcards;++c){
            acc += keep; if (acc < 1.0f) continue;            // gleichmaessig ausduennen
            acc -= 1.0f;
            V3 up_axis, normal;
            if (leaf_kind==LEAF_NEEDLE){
                // Nadeltriebe gehen faecherfoermig vom Ast weg; die Karten-Normale
                // wird ZUFAELLIG um die Triebachse gerollt, damit die Karten nicht
                // alle in einer Ebene liegen (sonst stehen sie an der Silhouette als
                // einzelne Bretter/Lametta ab) -> sie ueberlappen zu dichter Masse.
                float az=(float)c/ncards*6.2831853f + rng_pm(&rng)*0.45f;
                float el=0.50f + rng_pm(&rng)*0.22f;
                V3 side=v3add(v3scale(N,cosf(az)), v3scale(B,sinf(az)));
                up_axis=v3norm(v3add(v3scale(dir,cosf(el)), v3scale(side,sinf(el))));
                V3 n2,b2; frame_from(up_axis, v3(0,1,0), &n2,&b2);
                float roll=rng_f(&rng)*6.2831853f;
                normal=v3add(v3scale(n2,cosf(roll)), v3scale(b2,sinf(roll)));
            } else {
                // Laub-Bueschel: Stiel sitzt am Zweig (i_pos), das Blatt waechst NACH
                // AUSSEN. dir (radial auswaerts vom Trieb) bleibt dominant; das Wackeln
                // liegt nur in der Ebene SENKRECHT zu dir -> kein Blatt zeigt nach innen
                // oder verkehrt herum (Stiel immer zum Ast).
                V3 perp=v3add(v3scale(N, rng_pm(&rng)*0.7f), v3scale(B, rng_pm(&rng)*0.7f));
                up_axis=v3norm(v3add(dir, v3scale(perp, 0.5f)));
                if (droop) up_axis=v3norm(v3add(v3scale(up_axis,0.45f), v3(0,-0.8f,0)));  // Weide haengt
                V3 n2,b2; frame_from(up_axis, v3(0,1,0), &n2,&b2);
                float roll=rng_f(&rng)*6.2831853f;
                normal=v3add(v3scale(n2,cosf(roll)), v3scale(b2,sinf(roll)));
            }
            float w=cw*(0.8f+0.5f*rng_f(&rng)), h=ch*(0.8f+0.5f*rng_f(&rng));
            float* o=&a[k*TREE_CARD_FLOATS]; k++;
            o[0]=pt.x;o[1]=pt.y;o[2]=pt.z; o[3]=up_axis.x;o[4]=up_axis.y;o[5]=up_axis.z;
            o[6]=normal.x;o[7]=normal.y;o[8]=normal.z; o[9]=w;o[10]=h; o[11]=rng_f(&rng)*6.2831853f;
        }
    }
    *out_inst=a; *out_count=k;
}
