#include "render.h"
#include "core/leaf_gen.h"
#include "core/vmath.h"
#include <GLES3/gl3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

// ============================================================================
//  Shader (GLSL ES 3.00 -> laeuft auf WebGL2 und nativem GLES3)
// ============================================================================
static const char* SKY_VS =
"#version 300 es\n"
"const vec2 P[3]=vec2[3](vec2(-1.,-1.),vec2(3.,-1.),vec2(-1.,3.));\n"
"out vec2 uv;\n"
"void main(){vec2 p=P[gl_VertexID];uv=p*0.5+0.5;gl_Position=vec4(p,0.999,1.);}\n";
static const char* SKY_FS =
"#version 300 es\nprecision highp float;\n"
"in vec2 uv;out vec4 o;uniform vec3 top;uniform vec3 bot;\n"
"void main(){float t=pow(clamp(uv.y,0.,1.),0.8);o=vec4(mix(bot,top,t),1.);}\n";

// --- Boden (grosse Ebene y=0, prozedurales Gras, Distanz-Fog -> Horizont) ---
static const char* GROUND_VS =
"#version 300 es\n"
"uniform mat4 u_mvp;\n"
"out vec3 v_wpos;\n"
"void main(){\n"
"  float x=((gl_VertexID&1)==1)?1.0:-1.0;\n"
"  float z=((gl_VertexID&2)==2)?1.0:-1.0;\n"
"  vec3 w=vec3(x,0.0,z)*80.0;\n"
"  v_wpos=w; gl_Position=u_mvp*vec4(w,1.0);\n"
"}\n";
static const char* GROUND_FS =
"#version 300 es\nprecision highp float;\n"
"in vec3 v_wpos; out vec4 o;\n"
"uniform vec3 u_cam; uniform vec3 u_sky;\n"
"float h(vec2 p){return fract(sin(dot(p,vec2(12.9,78.2)))*43758.5);}\n"
"float vn(vec2 x){vec2 i=floor(x),f=fract(x);f=f*f*(3.0-2.0*f);\n"
"  return mix(mix(h(i),h(i+vec2(1,0)),f.x),mix(h(i+vec2(0,1)),h(i+vec2(1,1)),f.x),f.y);}\n"
"void main(){\n"
"  vec2 g=v_wpos.xz;\n"
"  float n=vn(g*1.3)*0.6+vn(g*6.0)*0.4;\n"
"  vec3 grass=mix(vec3(0.13,0.22,0.09), vec3(0.27,0.37,0.14), n);\n"
"  float d=length(u_cam.xz-g);\n"
"  float fog=clamp((d-22.0)/45.0,0.0,1.0);\n"
"  vec3 col=mix(grass,u_sky,fog);\n"
"  col=pow(col,vec3(0.4545));\n"
"  o=vec4(col,1.0);\n"
"}\n";

// Boden-Schlagschatten: dunkle, weiche Scheibe je Baum (instanziert) erdet die
// Baeume. Per Instanz [x,z,radius]; flach auf y=0.02.
static const char* SHADOW_VS =
"#version 300 es\n"
"layout(location=0) in vec3 i_xzr;\n"   // x, z, radius
"uniform mat4 u_vp;\n"
"out vec2 v_uv;\n"
"const vec2 Q[6]=vec2[6](vec2(-1.,-1.),vec2(1.,-1.),vec2(1.,1.),vec2(-1.,-1.),vec2(1.,1.),vec2(-1.,1.));\n"
"void main(){ vec2 q=Q[gl_VertexID];\n"
"  vec3 w=vec3(i_xzr.x + q.x*i_xzr.z, 0.02, i_xzr.y + q.y*i_xzr.z);\n"
"  v_uv=q; gl_Position=u_vp*vec4(w,1.0); }\n";
static const char* SHADOW_FS =
"#version 300 es\nprecision highp float;\n"
"in vec2 v_uv; out vec4 o;\n"
"void main(){ float d=length(v_uv); float a=smoothstep(1.0,0.25,d)*0.34; o=vec4(0.0,0.0,0.0,a); }\n";

// --- Rinde ---
static const char* BARK_VS =
"#version 300 es\n"
"layout(location=0) in vec3 a_pos;\n"
"layout(location=1) in vec3 a_nrm;\n"
"layout(location=2) in vec2 a_uv;\n"
"layout(location=3) in vec3 a_tan;\n"
"uniform mat4 u_mvp; uniform mat4 u_model;\n"
"out vec3 v_wpos; out vec3 v_opos; out vec3 v_nrm; out vec3 v_tan; out vec2 v_uv;\n"
"void main(){\n"
"  v_opos=a_pos;\n"
"  v_wpos=(u_model*vec4(a_pos,1.)).xyz;\n"
"  v_nrm =mat3(u_model)*a_nrm;\n"
"  v_tan =mat3(u_model)*a_tan;\n"
"  v_uv=a_uv;\n"
"  gl_Position=u_mvp*vec4(a_pos,1.);\n"
"}\n";

// Instanzierte Rinde: ein Mesh, viele Baeume in EINEM Draw. Pro Instanz Offset +
// (Yaw,Scale); Modellmatrix im Shader. v_opos bleibt Objektraum -> Rindenmuster
// je Baum konsistent. Fragment = BARK_FS.
static const char* BARK_INST_VS =
"#version 300 es\n"
"layout(location=0) in vec3 a_pos;\n"
"layout(location=1) in vec3 a_nrm;\n"
"layout(location=2) in vec2 a_uv;\n"
"layout(location=3) in vec3 a_tan;\n"
"layout(location=4) in vec3 i_off;\n"
"layout(location=5) in vec2 i_yawscale;\n"
"uniform mat4 u_vp;\n"
"out vec3 v_wpos; out vec3 v_opos; out vec3 v_nrm; out vec3 v_tan; out vec2 v_uv;\n"
"void main(){\n"
"  float c=cos(i_yawscale.x), s=sin(i_yawscale.x), sc=i_yawscale.y;\n"
"  mat3 R=mat3(c,0.0,-s, 0.0,1.0,0.0, s,0.0,c);\n"
"  vec3 wp=i_off + R*(a_pos*sc);\n"
"  v_opos=a_pos; v_wpos=wp; v_nrm=R*a_nrm; v_tan=R*a_tan; v_uv=a_uv;\n"
"  gl_Position=u_vp*vec4(wp,1.0);\n"
"}\n";

static const char* BARK_FS =
"#version 300 es\nprecision highp float;\n"
"in vec3 v_wpos; in vec3 v_opos; in vec3 v_nrm; in vec3 v_tan; in vec2 v_uv;\n"
"out vec4 o;\n"
"uniform vec3 u_cam; uniform vec3 u_light;\n"
"uniform vec3 u_col; uniform vec3 u_col2; uniform float u_freq; uniform float u_ridge;\n"
"uniform int u_style;   // 0=Furchen, 1=Birke\n"
"float hash(vec3 p){p=fract(p*0.3183099+0.1);p*=17.0;return fract(p.x*p.y*p.z*(p.x+p.y+p.z));}\n"
"float vnoise(vec3 x){vec3 i=floor(x),f=fract(x);f=f*f*(3.0-2.0*f);\n"
"  float n=mix(mix(mix(hash(i+vec3(0,0,0)),hash(i+vec3(1,0,0)),f.x),\n"
"                  mix(hash(i+vec3(0,1,0)),hash(i+vec3(1,1,0)),f.x),f.y),\n"
"              mix(mix(hash(i+vec3(0,0,1)),hash(i+vec3(1,0,1)),f.x),\n"
"                  mix(hash(i+vec3(0,1,1)),hash(i+vec3(1,1,1)),f.x),f.y),f.z);\n"
"  return n;}\n"
// Rinden-Hoehenfeld: entlang der Astachse (tan) gestaucht -> vertikale Furchen.
"float barkH(vec3 P){\n"
"  vec3 T=normalize(v_tan);\n"
"  float ax=dot(P,T);\n"
"  vec3 perp=P-T*ax;\n"
"  vec3 q=perp*u_freq + T*(ax*u_freq*0.18);\n"
"  float f=0.0,a=0.5;vec3 p=q;\n"
"  for(int i=0;i<4;i++){\n"
"     float n=vnoise(p);\n"
"     float ridged=1.0-abs(n*2.0-1.0);\n"
"     f+=a*mix(n,ridged*ridged,u_ridge);\n"
"     p*=2.03;a*=0.5;}\n"
"  return f;}\n"
"void main(){\n"
"  vec3 N=normalize(v_nrm);\n"
"  vec3 T=normalize(v_tan-N*dot(v_tan,N));\n"
"  vec3 B=normalize(cross(N,T));\n"
"  float e=0.06/max(u_freq,0.001);\n"
"  float h0=barkH(v_opos);\n"
"  float ht=barkH(v_opos+T*e);\n"
"  float hb=barkH(v_opos+B*e);\n"
"  vec3 Np=normalize(N-(T*(ht-h0)+B*(hb-h0))*(0.7/e));\n"
"  vec3 base; float ao;\n"
"  if(u_style==1){\n"
"    // Birke: helle, papierartige Borke mit horizontalen Lentizellen, dunkle Basis\n"
"    vec3 T2=normalize(v_tan); float ax=dot(v_opos,T2);\n"
"    vec3 perp=v_opos-T2*ax; float around=atan(perp.z,perp.x);\n"
"    float line=smoothstep(0.07,0.0,abs(fract(ax*6.5+vnoise(v_opos*2.5)*0.35)-0.5)-0.40);\n"
"    float dash=smoothstep(0.40,0.62,vnoise(vec3(around*2.5,ax*6.5,3.0)));\n"
"    float lent=line*dash;\n"
"    float dirt=smoothstep(0.50,0.80,vnoise(v_opos*vec3(1.1,0.4,1.1)));\n"
"    base=mix(u_col,u_col2,dirt*0.7);\n"
"    base=mix(base,vec3(0.09,0.08,0.07),lent);\n"
"    base=mix(vec3(0.13,0.11,0.10),base,smoothstep(0.0,0.10,v_opos.y));\n"
"    Np=normalize(mix(Np,N,0.85)); ao=1.0;        // glatte Borke\n"
"  } else if(u_style==2){\n"
"    // Kiefer: graubraune rissige Basis -> fuchsrot-orange Oberrinde/Aeste\n"
"    vec3 plate=mix(u_col2,u_col,smoothstep(0.2,0.8,h0));\n"
"    vec3 baseLow=vec3(0.16,0.12,0.09);\n"
"    base=mix(baseLow,plate,smoothstep(0.18,0.55,v_opos.y));\n"
"    ao=mix(0.55,1.0,smoothstep(0.0,0.6,h0));\n"
"  } else {\n"
"    base=mix(u_col2,u_col,smoothstep(0.2,0.8,h0));\n"
"    ao=mix(0.55,1.0,smoothstep(0.0,0.6,h0));     // Furchen dunkler\n"
"  }\n"
"  vec3 L=normalize(u_light);\n"
"  vec3 V=normalize(u_cam-v_wpos);\n"
"  float diff=max(dot(Np,L),0.0);\n"
"  float amb=0.30+0.20*Np.y;                 // Himmel oben heller\n"
"  float spec=pow(max(dot(reflect(-L,Np),V),0.0),12.0)*0.10;\n"
"  vec3 col=base*((amb+0.9*diff)*ao)+vec3(spec);\n"
"  col=pow(col,vec3(0.4545));               // Gamma\n"
"  o=vec4(col,1.0);\n"
"}\n";

// --- Blaetter (doppelseitig, mit Backlight-Transluzenz) ---
static const char* LEAF_VS =
"#version 300 es\n"
"layout(location=0) in vec3 a_pos;\n"
"layout(location=1) in vec3 a_nrm;\n"
"layout(location=2) in vec2 a_uv;\n"
"uniform mat4 u_mvp; uniform mat4 u_model;\n"
"out vec3 v_wpos; out vec3 v_nrm; out vec2 v_uv;\n"
"void main(){v_wpos=(u_model*vec4(a_pos,1.)).xyz;v_nrm=mat3(u_model)*a_nrm;v_uv=a_uv;\n"
"  gl_Position=u_mvp*vec4(a_pos,1.);}\n";

// Blatt: Silhouette+Woelbung = Geometrie; Aderung/Struktur = Normalmap (TBN aus
// Ableitungen); Farbe = saisonal im Shader; Transluzenz im Gegenlicht.
// Gemeinsame GLSL-Bausteine fuer Blatt-Shader (Mesh + Card): per-Blatt-Hash und
// die saisonale Farbrampe gruen->herbst. Einmal definiert, in beiden FS genutzt.
#define GLSL_H21 \
"float h21(vec2 p){return fract(sin(dot(p,vec2(41.3,289.1)))*43758.5);}\n"
#define GLSL_SEASONCOL \
"vec3 seasonCol(float s, float var){\n" \
"  vec3 c0=vec3(0.13,0.34,0.11), c1=vec3(0.26,0.42,0.12), c2=vec3(0.84,0.64,0.16);\n" \
"  vec3 c3=vec3(0.82,0.40,0.11), c4=vec3(0.52,0.20,0.11);\n" \
"  vec3 c = s<0.25 ? mix(c0,c1,s/0.25)\n" \
"         : s<0.5  ? mix(c1,c2,(s-0.25)/0.25)\n" \
"         : s<0.75 ? mix(c2,c3,(s-0.5)/0.25) : mix(c3,c4,(s-0.75)/0.25);\n" \
"  return c*(0.90+0.20*var);\n" \
"}\n"

static const char* LEAF_FS =
"#version 300 es\nprecision highp float;\n"
"in vec3 v_wpos; in vec3 v_nrm; in vec2 v_uv; out vec4 o;\n"
"uniform vec3 u_cam; uniform vec3 u_light; uniform sampler2D u_nmap; uniform float u_season;\n"
GLSL_H21
GLSL_SEASONCOL
"void main(){\n"
"  vec4 nm=texture(u_nmap,v_uv);\n"
"  vec3 tn=normalize(nm.xyz*2.0-1.0);\n"
"  vec3 N=normalize(v_nrm);\n"
"  vec3 V=normalize(u_cam-v_wpos);\n"
"  if(dot(N,V)<0.0) N=-N;                                 // doppelseitig\n"
"  vec3 dp1=dFdx(v_wpos), dp2=dFdy(v_wpos);\n"
"  vec2 dt1=dFdx(v_uv),  dt2=dFdy(v_uv);\n"
"  vec3 T=dp1*dt2.y - dp2*dt1.y;\n"
"  T=normalize(T-N*dot(N,T)); vec3 B=cross(N,T);\n"
"  vec3 Np=normalize(T*tn.x + B*tn.y + N*tn.z);\n"
"  vec3 L=normalize(u_light);\n"
"  float diff=max(dot(Np,L),0.0);\n"
"  float trans=pow(max(dot(-V,L),0.0),3.0);\n"
"  float var=h21(floor(v_wpos.xz*7.0+v_wpos.y*3.0));\n"
"  vec3 base=seasonCol(u_season,var);\n"
"  base*=mix(1.0,0.74,nm.a);                              // Adern leicht dunkler\n"
"  vec3 col=base*(0.30+0.85*diff)+base*trans*0.9;\n"
"  col=pow(col,vec3(0.4545));\n"
"  o=vec4(col,1.0);\n"
"}\n";

// Laub-Karte: Atlastextur (Albedo+Alpha), Alpha-Test-Cutout, Blob-Normale,
// saisonale Faerbung (Luminanz traegt das Aderdetail), Gegenlicht-Transluzenz.
static const char* CARD_FS =
"#version 300 es\nprecision highp float;\n"
"in vec3 v_wpos; in vec3 v_nrm; in vec2 v_uv; out vec4 o;\n"
"uniform sampler2D u_atlas; uniform vec3 u_cam; uniform vec3 u_light; uniform float u_season;\n"
"uniform vec3 u_tint;   // artspezifische Blatt-Toenung (Default 1,1,1)\n"
"uniform float u_treevar; // 0 = aus (Einzelbaum), 1 = Baum-zu-Baum-Variation (Wald)\n"
GLSL_H21
GLSL_SEASONCOL
"void main(){\n"
"  vec4 t=texture(u_atlas,v_uv);\n"
"  if(t.a<0.15) discard;                         // nur voll-transparent verwerfen\n"
"  float g=dot(t.rgb,vec3(0.333));               // Luminanz = Aderdetail\n"
"  vec3 N=normalize(v_nrm); vec3 V=normalize(u_cam-v_wpos); if(dot(N,V)<0.0)N=-N;\n"
"  vec3 L=normalize(u_light);\n"
"  float var=h21(floor(v_wpos.xz*5.0+v_wpos.y*3.0));\n"
"  float sv=clamp(u_season + (var-0.5)*0.15, 0.0, 1.0);   // Saison pro Blatt leicht streuen\n"
"  float tv=h21(floor(v_wpos.xz*0.5));                    // ~ pro Baum (Raster ~2 Einh.)\n"
"  vec3 tvar=mix(vec3(1.0), vec3(0.80+0.34*tv,0.86+0.24*tv,0.80+0.34*(1.0-tv)), u_treevar);\n"
"  vec3 base=seasonCol(sv,var)*clamp(g*2.2,0.3,1.6)*u_tint*tvar;\n"
"  // Blattmaterial: weiches Wrap-Diffus, hemisphaerisches Ambient (Himmel oben),\n"
"  // warm-gruene Gegenlicht-Transluzenz, dezenter Glanz.\n"
"  float wrap=max(dot(N,L)*0.6+0.4, 0.0);\n"
"  float back=pow(max(-dot(V,L),0.0),2.5);                 // Licht durchs Blatt\n"
"  vec3 amb=mix(vec3(0.17,0.20,0.15), vec3(0.34,0.42,0.42), N.y*0.5+0.5);\n"
"  float spec=pow(max(dot(normalize(L+V),N),0.0),20.0)*0.10;\n"
"  vec3 col=base*(amb + wrap*0.85) + base*vec3(1.05,1.2,0.65)*back*0.7 + vec3(spec);\n"
"  col=pow(col,vec3(0.4545)); o=vec4(col,t.a);   // Alpha -> Alpha-to-Coverage (MSAA-Kanten)\n"
"}\n";

// Instanzierte Laub-Karte: geteilter Quad via gl_VertexID, Transform pro Instanz,
// Wind-Auslenkung. Fragment = CARD_FS (gleiche Ein-/Ausgaben).
static const char* CARD_INST_VS =
"#version 300 es\n"
"layout(location=0) in vec3 i_pos;\n"     // Ansatzpunkt am Zweig (Blattbasis/Stiel)
"layout(location=1) in vec3 i_up;\n"      // Blattachse Basis->Spitze (nach aussen)
"layout(location=2) in vec3 i_norm;\n"    // Flaechennormale (Ausrichtung)
"layout(location=3) in vec2 i_size;\n"
"layout(location=4) in float i_phase;\n"
"uniform mat4 u_mvp; uniform mat4 u_model; uniform float u_time;\n"
"uniform float u_wind_amp; uniform float u_wind_freq;   // artspezifischer Wind\n"
"out vec3 v_wpos; out vec3 v_nrm; out vec2 v_uv;\n"
"const vec2 Q[6]=vec2[6](vec2(-0.5,-0.5),vec2(0.5,-0.5),vec2(0.5,0.5),\n"
"                        vec2(-0.5,-0.5),vec2(0.5,0.5),vec2(-0.5,0.5));\n"
"void main(){\n"
"  vec2 q=Q[gl_VertexID];\n"
"  vec3 up=normalize(i_up); vec3 nrm=normalize(i_norm);\n"
"  vec3 right=normalize(cross(up,nrm)); nrm=cross(right,up);\n"
"  // Basis (q.y=-0.5 -> 0) sitzt am Ansatzpunkt, Spitze (q.y=0.5 -> 1) aussen.\n"
"  vec3 wp=i_pos + right*(q.x*i_size.x) + up*((q.y+0.5)*i_size.y);\n"
"  // Hierarchischer Wind (SpeedTree-artig, rein im Vertex-Shader):\n"
"  // global sway (ganzer Baum) + Astwind + Blatt-Ripple, moduliert von einer\n"
"  // wandernden Boe; Per-Instanz-Signatur aus der Welt-Position des Baums.\n"
"  float t=u_time*u_wind_freq;\n"
"  vec3 wbase=(u_model*vec4(i_pos,1.0)).xyz;            // Welt-Ansatzpunkt (Transform in u_model ODER eingebacken)\n"
"  vec2 sig=floor(wbase.xz*0.6);                        // grob pro Baum -> Wind-Signatur\n"
"  float sigp=sig.x*0.7+sig.y*1.3;\n"
"  float gust=0.55+0.45*sin(t*0.33 + wbase.x*0.15);     // langsame, raeumlich wandernde Boe\n"
"  float gsway=sin(t*0.8 + sigp);                        // globaler Schwung\n"
"  float branch=sin(t*1.0 + i_phase*0.5 + sigp*0.3);     // Astebene\n"
"  float ripple=sin(t*2.7 + i_phase*3.0);                // Blattflattern (schnell)\n"
"  float tip=(q.y+0.5);                                   // Spitze schwingt mehr\n"
"  float sway=u_wind_amp*i_size.y*tip*((0.6*branch+0.25*gsway)*(0.5+0.9*gust)+0.18*ripple);\n"
"  wp += right*sway + nrm*(0.4*sway);                     // seitlich + leichtes Wippen\n"
"  v_wpos=(u_model*vec4(wp,1.0)).xyz;\n"
"  v_nrm=mat3(u_model)*nrm;\n"
"  v_uv=q+0.5;\n"
"  gl_Position=u_mvp*vec4(wp,1.0);\n"
"}\n";

// Octahedral-Impostor: kamerafestes Quad, das pro Pixel die passende gebackene
// Ansicht (Hemi-Oktaeder-Zelle) aus dem Atlas zieht.
static const char* IMPOSTOR_VS =
"#version 300 es\n"
"uniform mat4 u_mvp; uniform vec3 u_center; uniform vec3 u_camR; uniform vec3 u_camU; uniform vec2 u_size;\n"
"out vec2 v_uv;\n"
"const vec2 Q[6]=vec2[6](vec2(-0.5,-0.5),vec2(0.5,-0.5),vec2(0.5,0.5),vec2(-0.5,-0.5),vec2(0.5,0.5),vec2(-0.5,0.5));\n"
"void main(){ vec2 q=Q[gl_VertexID];\n"
"  vec3 wp=u_center + u_camR*(q.x*u_size.x) + u_camU*(q.y*u_size.y);\n"
"  v_uv=q+0.5; gl_Position=u_mvp*vec4(wp,1.0); }\n";
static const char* IMPOSTOR_FS =
"#version 300 es\nprecision highp float;\n"
"in vec2 v_uv; out vec4 o; uniform sampler2D u_atlas; uniform vec3 u_view; uniform float u_N;\n"
"vec2 hemiOctEnc(vec3 n){ n/=(abs(n.x)+abs(n.y)+abs(n.z)); return vec2(n.x+n.z,n.x-n.z)*0.5+0.5; }\n"
"void main(){ vec3 vd=normalize(u_view); vd.y=max(vd.y,0.03);\n"
"  vec2 oc=clamp(hemiOctEnc(vd),0.0,0.999);\n"
"  vec2 cell=floor(oc*u_N);\n"
"  vec2 uv=(cell + clamp(v_uv,0.003,0.997))/u_N;\n"
"  vec4 t=texture(u_atlas,uv); if(t.a<0.15) discard;\n"
"  o=vec4(t.rgb,t.a); }\n";   // Alpha -> Alpha-to-Coverage

// Instanzierte Impostoren: ein Draw Call fuer den ganzen Wald. Billboard (Y-Achse)
// + Octahedral-Zelle werden je Instanz aus u_cam und i_center/i_size berechnet.
static const char* IMPOSTOR_INST_VS =
"#version 300 es\n"
"layout(location=0) in vec3 i_center;\n"
"layout(location=1) in vec2 i_size;\n"
"uniform mat4 u_vp; uniform vec3 u_cam;\n"
"out vec2 v_uv; out vec3 v_view;\n"
"const vec2 Q[6]=vec2[6](vec2(-0.5,-0.5),vec2(0.5,-0.5),vec2(0.5,0.5),vec2(-0.5,-0.5),vec2(0.5,0.5),vec2(-0.5,0.5));\n"
"void main(){ vec2 q=Q[gl_VertexID];\n"
"  vec3 vd=normalize(u_cam - i_center);\n"
"  vec3 right=normalize(cross(vec3(0,1,0), vd));\n"
"  vec3 wp=i_center + right*(q.x*i_size.x) + vec3(0,1,0)*(q.y*i_size.y);\n"
"  v_uv=q+0.5; v_view=vd; gl_Position=u_vp*vec4(wp,1.0); }\n";
static const char* IMPOSTOR_INST_FS =
"#version 300 es\nprecision highp float;\n"
"in vec2 v_uv; in vec3 v_view; out vec4 o; uniform sampler2D u_atlas; uniform float u_N;\n"
"vec2 hemiOctEnc(vec3 n){ n/=(abs(n.x)+abs(n.y)+abs(n.z)); return vec2(n.x+n.z,n.x-n.z)*0.5+0.5; }\n"
"void main(){ vec3 vd=normalize(v_view); vd.y=max(vd.y,0.03);\n"
"  vec2 oc=clamp(hemiOctEnc(vd),0.0,0.999);\n"
"  vec2 cell=floor(oc*u_N);\n"
"  vec2 uv=(cell + clamp(v_uv,0.003,0.997))/u_N;\n"
"  vec4 t=texture(u_atlas,uv); if(t.a<0.15) discard;\n"
"  o=vec4(t.rgb,t.a); }\n";   // Alpha -> Alpha-to-Coverage

// ============================================================================
static unsigned compile(unsigned type, const char* src) {
    unsigned s = glCreateShader(type);
    glShaderSource(s, 1, &src, 0); glCompileShader(s);
    int ok; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[1024]; glGetShaderInfoLog(s, 1024, 0, log);
               fprintf(stderr, "[shader] %s\n", log); }
    return s;
}
static unsigned linkp(const char* vs, const char* fs) {
    unsigned p = glCreateProgram();
    unsigned v = compile(GL_VERTEX_SHADER, vs), f = compile(GL_FRAGMENT_SHADER, fs);
    glAttachShader(p, v); glAttachShader(p, f); glLinkProgram(p);
    int ok; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { char log[1024]; glGetProgramInfoLog(p, 1024, 0, log);
               fprintf(stderr, "[link] %s\n", log); }
    glDeleteShader(v); glDeleteShader(f);
    return p;
}

int tr_init(TreeRenderer* r) {
    r->bib_vao=r->bib_vbo=r->imb_vao=r->imb_vbo=r->shb_vao=r->shb_vbo=0;  // persistente Batch-Puffer
    r->bib_cap=r->imb_cap=r->shb_cap=0;
    r->sky_prog  = linkp(SKY_VS, SKY_FS);
    r->u_s_top = glGetUniformLocation(r->sky_prog, "top");
    r->u_s_bot = glGetUniformLocation(r->sky_prog, "bot");

    r->ground_prog = linkp(GROUND_VS, GROUND_FS);
    r->u_gr_mvp = glGetUniformLocation(r->ground_prog, "u_mvp");
    r->u_gr_cam = glGetUniformLocation(r->ground_prog, "u_cam");
    r->u_gr_sky = glGetUniformLocation(r->ground_prog, "u_sky");

    r->shadow_prog = linkp(SHADOW_VS, SHADOW_FS);
    r->u_sh_vp = glGetUniformLocation(r->shadow_prog, "u_vp");

    r->bark_prog = linkp(BARK_VS, BARK_FS);
    r->u_b_mvp   = glGetUniformLocation(r->bark_prog, "u_mvp");
    r->u_b_model = glGetUniformLocation(r->bark_prog, "u_model");
    r->u_b_cam   = glGetUniformLocation(r->bark_prog, "u_cam");
    r->u_b_light = glGetUniformLocation(r->bark_prog, "u_light");
    r->u_b_col   = glGetUniformLocation(r->bark_prog, "u_col");
    r->u_b_col2  = glGetUniformLocation(r->bark_prog, "u_col2");
    r->u_b_freq  = glGetUniformLocation(r->bark_prog, "u_freq");
    r->u_b_ridge = glGetUniformLocation(r->bark_prog, "u_ridge");
    r->u_b_style = glGetUniformLocation(r->bark_prog, "u_style");

    r->leaf_prog  = linkp(LEAF_VS, LEAF_FS);
    r->u_l_mvp    = glGetUniformLocation(r->leaf_prog, "u_mvp");
    r->u_l_model  = glGetUniformLocation(r->leaf_prog, "u_model");
    r->u_l_cam    = glGetUniformLocation(r->leaf_prog, "u_cam");
    r->u_l_light  = glGetUniformLocation(r->leaf_prog, "u_light");
    r->u_l_nmap   = glGetUniformLocation(r->leaf_prog, "u_nmap");
    r->u_l_season = glGetUniformLocation(r->leaf_prog, "u_season");


    r->card_inst_prog = linkp(CARD_INST_VS, CARD_FS);
    r->u_ci_mvp    = glGetUniformLocation(r->card_inst_prog, "u_mvp");
    r->u_ci_model  = glGetUniformLocation(r->card_inst_prog, "u_model");
    r->u_ci_cam    = glGetUniformLocation(r->card_inst_prog, "u_cam");
    r->u_ci_light  = glGetUniformLocation(r->card_inst_prog, "u_light");
    r->u_ci_atlas  = glGetUniformLocation(r->card_inst_prog, "u_atlas");
    r->u_ci_season = glGetUniformLocation(r->card_inst_prog, "u_season");
    r->u_ci_time   = glGetUniformLocation(r->card_inst_prog, "u_time");
    r->u_ci_tint   = glGetUniformLocation(r->card_inst_prog, "u_tint");
    r->u_ci_wamp   = glGetUniformLocation(r->card_inst_prog, "u_wind_amp");
    r->u_ci_wfreq  = glGetUniformLocation(r->card_inst_prog, "u_wind_freq");
    r->u_ci_treevar= glGetUniformLocation(r->card_inst_prog, "u_treevar");
    r->wind_amp=0.012f; r->wind_freq=1.6f; r->treevar=0.0f;

    r->impostor_prog = linkp(IMPOSTOR_VS, IMPOSTOR_FS);
    r->u_im_mvp    = glGetUniformLocation(r->impostor_prog, "u_mvp");
    r->u_im_center = glGetUniformLocation(r->impostor_prog, "u_center");
    r->u_im_camR   = glGetUniformLocation(r->impostor_prog, "u_camR");
    r->u_im_camU   = glGetUniformLocation(r->impostor_prog, "u_camU");
    r->u_im_size   = glGetUniformLocation(r->impostor_prog, "u_size");
    r->u_im_atlas  = glGetUniformLocation(r->impostor_prog, "u_atlas");
    r->u_im_view   = glGetUniformLocation(r->impostor_prog, "u_view");
    r->u_im_N      = glGetUniformLocation(r->impostor_prog, "u_N");

    r->impostor_inst_prog = linkp(IMPOSTOR_INST_VS, IMPOSTOR_INST_FS);
    r->u_imi_vp    = glGetUniformLocation(r->impostor_inst_prog, "u_vp");
    r->u_imi_cam   = glGetUniformLocation(r->impostor_inst_prog, "u_cam");
    r->u_imi_atlas = glGetUniformLocation(r->impostor_inst_prog, "u_atlas");
    r->u_imi_N     = glGetUniformLocation(r->impostor_inst_prog, "u_N");

    r->bark_inst_prog = linkp(BARK_INST_VS, BARK_FS);
    r->u_bi_vp    = glGetUniformLocation(r->bark_inst_prog, "u_vp");
    r->u_bi_cam   = glGetUniformLocation(r->bark_inst_prog, "u_cam");
    r->u_bi_light = glGetUniformLocation(r->bark_inst_prog, "u_light");
    r->u_bi_col   = glGetUniformLocation(r->bark_inst_prog, "u_col");
    r->u_bi_col2  = glGetUniformLocation(r->bark_inst_prog, "u_col2");
    r->u_bi_freq  = glGetUniformLocation(r->bark_inst_prog, "u_freq");
    r->u_bi_ridge = glGetUniformLocation(r->bark_inst_prog, "u_ridge");
    r->u_bi_style = glGetUniformLocation(r->bark_inst_prog, "u_style");

    glGenVertexArrays(1, &r->dummy_vao);
    return 0;
}

void tr_draw_impostor(TreeRenderer* r, unsigned atlas, int N, const float center[3],
                      const float size[2], const float viewdir[3], const float* mvp,
                      const float camR[3], const float camU[3]){
    glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
    glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    glUseProgram(r->impostor_prog);
    glUniformMatrix4fv(r->u_im_mvp,1,GL_FALSE,mvp);
    glUniform3fv(r->u_im_center,1,center); glUniform3fv(r->u_im_camR,1,camR);
    glUniform3fv(r->u_im_camU,1,camU); glUniform2fv(r->u_im_size,1,size);
    glUniform3fv(r->u_im_view,1,viewdir); glUniform1f(r->u_im_N,(float)N);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D,atlas); glUniform1i(r->u_im_atlas,0);
    glBindVertexArray(r->dummy_vao);
    glDrawArrays(GL_TRIANGLES,0,6);
    glBindVertexArray(0);
    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
}

// Alle Impostoren eines Atlas in EINEM instanced Draw Call. inst = je Baum
// [cx,cy,cz, sx,sy] (5 floats). Billboard/Zelle werden im Shader berechnet.
// Persistenter Instanz-Puffer: anlegen + bei Bedarf vergroessern, Daten hochladen
// (kein Gen/Delete pro Frame -> kein Allokations-/Treiber-Stall im Game-Loop).
static void upload_inst(unsigned* vbo, long* cap, const void* data, long bytes){
    if (!*vbo) glGenBuffers(1, vbo);
    glBindBuffer(GL_ARRAY_BUFFER, *vbo);
    if (*cap < bytes){ glBufferData(GL_ARRAY_BUFFER, bytes, 0, GL_DYNAMIC_DRAW); *cap=bytes; }
    glBufferSubData(GL_ARRAY_BUFFER, 0, bytes, data);
}

void tr_draw_impostors_batch(TreeRenderer* r, unsigned atlas, int N,
                             const float* inst, int count, const float* vp, const float cam[3]){
    if (count<=0) return;
    if (!r->imb_vao) glGenVertexArrays(1,&r->imb_vao);
    glBindVertexArray(r->imb_vao);
    upload_inst(&r->imb_vbo,&r->imb_cap,inst,(long)count*5*sizeof(float));
    int st=5*sizeof(float);
    glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,st,(void*)0);     glEnableVertexAttribArray(0); glVertexAttribDivisor(0,1);
    glVertexAttribPointer(1,2,GL_FLOAT,GL_FALSE,st,(void*)(3*4)); glEnableVertexAttribArray(1); glVertexAttribDivisor(1,1);
    glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
    glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    glUseProgram(r->impostor_inst_prog);
    glUniformMatrix4fv(r->u_imi_vp,1,GL_FALSE,vp);
    glUniform3fv(r->u_imi_cam,1,cam); glUniform1f(r->u_imi_N,(float)N);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D,atlas); glUniform1i(r->u_imi_atlas,0);
    glDrawArraysInstanced(GL_TRIANGLES,0,6,count);
    glBindVertexArray(0);
    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
}

// Viele Baeume mit gemeinsamem Rinden-Mesh in EINEM glDrawElementsInstanced.
// inst = je Baum [ox,oy,oz, yaw, scale] (5 floats).
void tr_draw_bark_batch(TreeRenderer* r, const TreeGPU* g, const TreeParams* p,
                        const float* inst, int count, const float* vp,
                        const float cam[3], const float light[3]){
    if (count<=0 || g->bark_icount<=0) return;
    glEnable(GL_DEPTH_TEST); glEnable(GL_CULL_FACE); glCullFace(GL_BACK);
    glBindVertexArray(g->bark_vao);                 // hat schon a_pos/a_nrm/a_uv/a_tan + Index
    upload_inst(&r->bib_vbo,&r->bib_cap,inst,(long)count*5*sizeof(float));
    int st=5*sizeof(float);
    glVertexAttribPointer(4,3,GL_FLOAT,GL_FALSE,st,(void*)0);     glEnableVertexAttribArray(4); glVertexAttribDivisor(4,1);
    glVertexAttribPointer(5,2,GL_FLOAT,GL_FALSE,st,(void*)(3*4)); glEnableVertexAttribArray(5); glVertexAttribDivisor(5,1);
    glUseProgram(r->bark_inst_prog);
    glUniformMatrix4fv(r->u_bi_vp,1,GL_FALSE,vp);
    glUniform3fv(r->u_bi_cam,1,cam); glUniform3fv(r->u_bi_light,1,light);
    glUniform3fv(r->u_bi_col,1,p->bark_color); glUniform3fv(r->u_bi_col2,1,p->bark_color2);
    glUniform1f(r->u_bi_freq,p->bark_freq); glUniform1f(r->u_bi_ridge,p->bark_ridge);
    glUniform1i(r->u_bi_style,p->bark_style);
    glDrawElementsInstanced(GL_TRIANGLES,g->bark_icount,GL_UNSIGNED_INT,0,count);
    glDisableVertexAttribArray(4); glDisableVertexAttribArray(5);
    glBindVertexArray(0);
}

CardInstances tr_upload_instances(const float* inst, int count){
    CardInstances ci; ci.count=count;
    glGenVertexArrays(1,&ci.vao); glBindVertexArray(ci.vao);
    glGenBuffers(1,&ci.vbo); glBindBuffer(GL_ARRAY_BUFFER,ci.vbo);
    glBufferData(GL_ARRAY_BUFFER,(long)(long)count*TREE_CARD_FLOATS*sizeof(float),inst,GL_STATIC_DRAW);
    int st=TREE_CARD_FLOATS*sizeof(float);
    glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,st,(void*)0);            glEnableVertexAttribArray(0); glVertexAttribDivisor(0,1);
    glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,st,(void*)(3*4));        glEnableVertexAttribArray(1); glVertexAttribDivisor(1,1);
    glVertexAttribPointer(2,3,GL_FLOAT,GL_FALSE,st,(void*)(6*4));        glEnableVertexAttribArray(2); glVertexAttribDivisor(2,1);
    glVertexAttribPointer(3,2,GL_FLOAT,GL_FALSE,st,(void*)(9*4));        glEnableVertexAttribArray(3); glVertexAttribDivisor(3,1);
    glVertexAttribPointer(4,1,GL_FLOAT,GL_FALSE,st,(void*)(11*4));       glEnableVertexAttribArray(4); glVertexAttribDivisor(4,1);
    glBindVertexArray(0);
    return ci;
}
void tr_free_instances(CardInstances* ci){
    if(ci->vao) glDeleteVertexArrays(1,&ci->vao);
    if(ci->vbo) glDeleteBuffers(1,&ci->vbo);
    ci->vao=ci->vbo=0; ci->count=0;
}
void tr_draw_cards_inst(TreeRenderer* r, const CardInstances* ci, unsigned atlas,
                        float season, float time, const float tint[3], const float* mvp, const float* model,
                        const float cam[3], const float light[3]){
    if (ci->count<=0) return;
    static const float white[3]={1,1,1}; if(!tint) tint=white;
    glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
    glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);          // weiche Cutout-Kanten (MSAA)
    glUseProgram(r->card_inst_prog);
    glUniformMatrix4fv(r->u_ci_mvp,1,GL_FALSE,mvp);
    glUniformMatrix4fv(r->u_ci_model,1,GL_FALSE,model);
    glUniform3fv(r->u_ci_cam,1,cam); glUniform3fv(r->u_ci_light,1,light);
    glUniform1f(r->u_ci_season,season); glUniform1f(r->u_ci_time,time);
    glUniform3fv(r->u_ci_tint,1,tint);
    glUniform1f(r->u_ci_wamp,r->wind_amp); glUniform1f(r->u_ci_wfreq,r->wind_freq);
    glUniform1f(r->u_ci_treevar,r->treevar);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D,atlas);
    glUniform1i(r->u_ci_atlas,0);
    glBindVertexArray(ci->vao);
    glDrawArraysInstanced(GL_TRIANGLES,0,6,ci->count);
    glBindVertexArray(0);
    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
}

unsigned tr_make_texture(const unsigned char* rgba, int w, int h) {
    unsigned t; glGenTextures(1,&t); glBindTexture(GL_TEXTURE_2D,t);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glGenerateMipmap(GL_TEXTURE_2D);
    return t;
}

// Farbe in transparente Pixel ausbluten (gegen schwarze Halos beim bilinearen
// Sampling der Cutout-Kanten). Alpha bleibt.
void tr_alpha_bleed(unsigned char* rgba, int W, int H, int passes){
    unsigned char* col=(unsigned char*)malloc((size_t)W*H*3);
    char* has=(char*)malloc((size_t)W*H);
    for (int i=0;i<W*H;++i){ has[i]=rgba[i*4+3]>=64; col[i*3]=rgba[i*4];col[i*3+1]=rgba[i*4+1];col[i*3+2]=rgba[i*4+2]; }
    for (int pass=0; pass<passes; ++pass){
        for (int y=0;y<H;++y) for(int x=0;x<W;++x){ int idx=y*W+x; if(has[idx]) continue;
            int rs=0,gs=0,bs=0,n=0;
            for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx){ int xx=x+dx,yy=y+dy; if(xx<0||yy<0||xx>=W||yy>=H)continue;
                int j=yy*W+xx; if(has[j]){ rs+=col[j*3];gs+=col[j*3+1];bs+=col[j*3+2];n++; } }
            if(n){ rgba[idx*4]=rs/n;rgba[idx*4+1]=gs/n;rgba[idx*4+2]=bs/n; } }
        for (int i=0;i<W*H;++i) if(!has[i] && (rgba[i*4]|rgba[i*4+1]|rgba[i*4+2])){ has[i]=2; col[i*3]=rgba[i*4];col[i*3+1]=rgba[i*4+1];col[i*3+2]=rgba[i*4+2]; }
        for (int i=0;i<W*H;++i) if(has[i]==2) has[i]=1;
    }
    free(col); free(has);
}

// 2D-Modellmatrix (XY): Translation(tx,ty) * RotZ(a) * Scale(s).
static void leaf_m2d(float* m, float tx, float ty, float a, float s){
    float c=cosf(a)*s, sn=sinf(a)*s;
    m[0]=c; m[1]=sn; m[2]=0; m[3]=0;  m[4]=-sn; m[5]=c; m[6]=0; m[7]=0;
    m[8]=0; m[9]=0; m[10]=s; m[11]=0; m[12]=tx; m[13]=ty; m[14]=0; m[15]=1;
}

// Backt die Leaf-Card-Atlastextur (Laub = Blatt-Bueschel/Faecher, Nadel =
// Bottlebrush) in eine GL-Textur. Eigenes Single-Sample-FBO; stellt das zuvor
// gebundene FBO wieder her. Von BEIDEN Backends genutzt (native + WASM).
// out_rgba (optional): caller-besessene RGBA-Kopie (z.B. fuer PNG); *w=256,*h=384.
unsigned tr_bake_leaf_atlas(TreeRenderer* r, const LeafParams* lp,
                            unsigned char** out_rgba, int* out_w, int* out_h){
    const int NMAP=512, CW=256, CH=384;
    GLint prevfbo=0; glGetIntegerv(GL_FRAMEBUFFER_BINDING,&prevfbo);
    TreeMesh lm; leaf_build(lp,&lm);
    unsigned char* nbuf=(unsigned char*)malloc((size_t)NMAP*NMAP*4);
    leaf_bake_normalmap(lp,nbuf,NMAP,NMAP);
    unsigned ntex=tr_make_texture(nbuf,NMAP,NMAP); free(nbuf);
    TreeGPU lg; memset(&lg,0,sizeof(lg)); tr_upload(&lg,&lm);
    // eigenes Single-Sample-FBO
    GLuint fbo,col,dep; glGenFramebuffers(1,&fbo); glBindFramebuffer(GL_FRAMEBUFFER,fbo);
    glGenTextures(1,&col); glBindTexture(GL_TEXTURE_2D,col);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,CW,CH,0,GL_RGBA,GL_UNSIGNED_BYTE,0);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR); glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,col,0);
    glGenRenderbuffers(1,&dep); glBindRenderbuffer(GL_RENDERBUFFER,dep);
    glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,CW,CH);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,dep);
    glViewport(0,0,CW,CH); glClearColor(0,0,0,0); glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    V3 ld=v3norm(v3(0.15f,0.4f,0.9f)); float light[3]={ld.x,ld.y,ld.z};
    if (lp->kind==LEAF_NEEDLE){
        float h=lm.bb_max.y-lm.bb_min.y, mxx=fmaxf(fabsf(lm.bb_min.x),fabsf(lm.bb_max.x));
        float cy=(lm.bb_min.y+lm.bb_max.y)*0.5f, hh=h*0.56f, hw=mxx*1.15f;
        float asp=(float)CW/CH; if(hw/hh<asp) hw=hh*asp; else hh=hw/asp;
        float proj[16],view[16],mvp[16],model[16]; m4_identity(model);
        m4_ortho(proj,-hw,hw,cy-hh,cy+hh,-2.0f,2.0f);
        m4_lookat(view,v3(0,cy,1),v3(0,cy,0),v3(0,1,0)); m4_mul(mvp,proj,view);
        float cam[3]={0,cy,1}; tr_draw_leaf(r,&lg,ntex,0.10f,mvp,model,cam,light);
    } else {
        float proj[16],view[16],vp[16];
        m4_ortho(proj,-0.62f,0.62f,-0.06f,1.16f,-2.0f,2.0f);
        m4_lookat(view,v3(0,0,1),v3(0,0,0),v3(0,1,0)); m4_mul(vp,proj,view);
        float cam[3]={0,0,1};
        unsigned rs = 1357u + (unsigned)(lp->kind*91 + lp->lobes*7);
        #define LRND ((rs=rs*1664525u+1013904223u), (float)((rs>>8)&0xFFFFFF)/(float)0x1000000)
        // Dichtes Blatt-BUESCHEL (SpeedTree Batched-Leaf): Aussenfaecher gibt die
        // Silhouette, eine innere Fuellung die Dichte mit Alpha-Luecken. ALLE Stiele
        // sitzen am Bueschel-Grund (unten Mitte) -> Karten-Basis (v=0) = Stiele am
        // Zweig, Blattspitzen nach aussen. Mehr, kleinere Blaetter -> liest als
        // Blattmasse, nicht als ein abstehendes Brett.
        int OUTER=8, INNER=6, NL=OUTER+INNER; float spread=1.12f;
        for (int i=0;i<NL;++i){
            int outer = (i<OUTER);
            float u = outer ? (float)i/(OUTER-1) : (float)(i-OUTER)/(INNER-1);
            float ang = -spread + 2.0f*spread*u + (LRND-0.5f)*0.22f;
            float sc  = outer ? (0.50f+0.13f*LRND) : (0.30f+0.10f*LRND);   // innen kleiner
            float tx  = (u-0.5f)*(outer?0.12f:0.20f) + (LRND-0.5f)*0.04f;
            float ty  = (outer?0.04f:0.10f) + (outer?0.06f:0.14f)*(1.0f-fabsf(2.0f*u-1.0f));
            float mdl[16]; leaf_m2d(mdl,tx,ty,ang,sc);
            float mvp[16]; m4_mul(mvp,vp,mdl);
            tr_draw_leaf(r,&lg,ntex,0.10f,mvp,mdl,cam,light);
        }
        #undef LRND
    }
    glFinish();
    unsigned char* px=(unsigned char*)malloc((size_t)CW*CH*4);
    glReadPixels(0,0,CW,CH,GL_RGBA,GL_UNSIGNED_BYTE,px);
    tr_alpha_bleed(px,CW,CH,10);
    // WICHTIG: Textur aus dem UNGEFLIPPTEN Puffer (GL: v=0 = unten = Blattbasis/Stiel).
    // Die Karte verankert v=0 am Zweig -> Stiel am Ast, Blattspitze nach aussen. Der
    // Flip dient NUR der PNG-Ansicht (oben-unten), nicht der Karte.
    unsigned tex=tr_make_texture(px,CW,CH);
    glBindFramebuffer(GL_FRAMEBUFFER,(GLuint)prevfbo);             // vorheriges FBO wiederherstellen
    glDeleteFramebuffers(1,&fbo); glDeleteTextures(1,&col); glDeleteRenderbuffers(1,&dep);
    glDeleteTextures(1,&ntex); tr_free_gpu(&lg); tree_mesh_free(&lm);
    if (out_rgba){                                                 // PNG: oben-unten geflippt
        unsigned char* fl=(unsigned char*)malloc((size_t)CW*CH*4);
        for(int y=0;y<CH;++y) memcpy(&fl[(size_t)y*CW*4],&px[(size_t)(CH-1-y)*CW*4],(size_t)CW*4);
        *out_rgba=fl; if(out_w)*out_w=CW; if(out_h)*out_h=CH;
    }
    free(px);
    return tex;
}

void tr_draw_leaf(TreeRenderer* r, const TreeGPU* g, unsigned nmap, float season,
                  const float* mvp, const float* model, const float cam[3], const float light[3]) {
    if (g->leaf_icount<=0) return;
    glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
    glUseProgram(r->leaf_prog);
    glUniformMatrix4fv(r->u_l_mvp,1,GL_FALSE,mvp);
    glUniformMatrix4fv(r->u_l_model,1,GL_FALSE,model);
    glUniform3fv(r->u_l_cam,1,cam); glUniform3fv(r->u_l_light,1,light);
    glUniform1f(r->u_l_season,season);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D,nmap);
    glUniform1i(r->u_l_nmap,0);
    glBindVertexArray(g->leaf_vao);
    glDrawElements(GL_TRIANGLES,g->leaf_icount,GL_UNSIGNED_INT,0);
    glBindVertexArray(0);
}

void tr_upload(TreeGPU* g, const TreeMesh* m) {
    glGenVertexArrays(1, &g->bark_vao); glBindVertexArray(g->bark_vao);
    glGenBuffers(1, &g->bark_vbo); glBindBuffer(GL_ARRAY_BUFFER, g->bark_vbo);
    glBufferData(GL_ARRAY_BUFFER, (long)m->bark_vcount*TREE_BARK_FLOATS*sizeof(float), m->bark_v, GL_STATIC_DRAW);
    glGenBuffers(1, &g->bark_ibo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g->bark_ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (long)m->bark_icount*sizeof(unsigned), m->bark_i, GL_STATIC_DRAW);
    int st = TREE_BARK_FLOATS*sizeof(float);
    glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,st,(void*)0);              glEnableVertexAttribArray(0);
    glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,st,(void*)(3*sizeof(float)));glEnableVertexAttribArray(1);
    glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,st,(void*)(6*sizeof(float)));glEnableVertexAttribArray(2);
    glVertexAttribPointer(3,3,GL_FLOAT,GL_FALSE,st,(void*)(8*sizeof(float)));glEnableVertexAttribArray(3);
    g->bark_icount = m->bark_icount;

    g->leaf_icount = m->leaf_icount;
    if (m->leaf_icount > 0) {
        glGenVertexArrays(1, &g->leaf_vao); glBindVertexArray(g->leaf_vao);
        glGenBuffers(1, &g->leaf_vbo); glBindBuffer(GL_ARRAY_BUFFER, g->leaf_vbo);
        glBufferData(GL_ARRAY_BUFFER, (long)m->leaf_vcount*TREE_LEAF_FLOATS*sizeof(float), m->leaf_v, GL_STATIC_DRAW);
        glGenBuffers(1, &g->leaf_ibo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g->leaf_ibo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, (long)m->leaf_icount*sizeof(unsigned), m->leaf_i, GL_STATIC_DRAW);
        int ls = TREE_LEAF_FLOATS*sizeof(float);
        glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,ls,(void*)0);              glEnableVertexAttribArray(0);
        glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,ls,(void*)(3*sizeof(float)));glEnableVertexAttribArray(1);
        glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,ls,(void*)(6*sizeof(float)));glEnableVertexAttribArray(2);
    }
    glBindVertexArray(0);
}

void tr_free_gpu(TreeGPU* g) {
    if (g->bark_vao) glDeleteVertexArrays(1,&g->bark_vao);
    if (g->bark_vbo) glDeleteBuffers(1,&g->bark_vbo);
    if (g->bark_ibo) glDeleteBuffers(1,&g->bark_ibo);
    if (g->leaf_vao) glDeleteVertexArrays(1,&g->leaf_vao);
    if (g->leaf_vbo) glDeleteBuffers(1,&g->leaf_vbo);
    if (g->leaf_ibo) glDeleteBuffers(1,&g->leaf_ibo);
}

// Gibt alle Renderer-Ressourcen frei (Shader-Programme, dummy_vao, persistente
// Batch-VBOs). Fuer Hot-Reload / sauberes Beenden.
void tr_destroy(TreeRenderer* r) {
    unsigned progs[]={r->sky_prog,r->ground_prog,r->shadow_prog,r->bark_prog,r->bark_inst_prog,
                      r->leaf_prog,r->card_inst_prog,r->impostor_prog,r->impostor_inst_prog};
    for (unsigned i=0;i<sizeof(progs)/sizeof(progs[0]);++i) if(progs[i]) glDeleteProgram(progs[i]);
    if (r->dummy_vao) glDeleteVertexArrays(1,&r->dummy_vao);
    if (r->bib_vao) glDeleteVertexArrays(1,&r->bib_vao); if(r->bib_vbo) glDeleteBuffers(1,&r->bib_vbo);
    if (r->imb_vao) glDeleteVertexArrays(1,&r->imb_vao); if(r->imb_vbo) glDeleteBuffers(1,&r->imb_vbo);
    if (r->shb_vao) glDeleteVertexArrays(1,&r->shb_vao); if(r->shb_vbo) glDeleteBuffers(1,&r->shb_vbo);
}

void tr_sky(TreeRenderer* r, const float top[3], const float bot[3]) {
    glDisable(GL_DEPTH_TEST);
    glUseProgram(r->sky_prog);
    glUniform3fv(r->u_s_top,1,top); glUniform3fv(r->u_s_bot,1,bot);
    glBindVertexArray(r->dummy_vao);
    glDrawArrays(GL_TRIANGLES,0,3);
    glEnable(GL_DEPTH_TEST);
}

void tr_set_wind(TreeRenderer* r, float amp, float freq){ r->wind_amp=amp; r->wind_freq=freq; }

// Boden-Schlagschatten: inst = je Baum [x,z,radius] (3 floats), ein instanced Draw.
void tr_draw_shadows_batch(TreeRenderer* r, const float* inst, int count, const float* vp){
    if (count<=0) return;
    if (!r->shb_vao) glGenVertexArrays(1,&r->shb_vao);
    glBindVertexArray(r->shb_vao);
    upload_inst(&r->shb_vbo,&r->shb_cap,inst,(long)count*3*sizeof(float));
    glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,3*sizeof(float),(void*)0);
    glEnableVertexAttribArray(0); glVertexAttribDivisor(0,1);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);                      // Schatten schreiben keine Tiefe
    glUseProgram(r->shadow_prog);
    glUniformMatrix4fv(r->u_sh_vp,1,GL_FALSE,vp);
    glDrawArraysInstanced(GL_TRIANGLES,0,6,count);
    glDepthMask(GL_TRUE); glDisable(GL_BLEND);
    glBindVertexArray(0);
}

void tr_ground(TreeRenderer* r, const float* mvp, const float cam[3], const float sky[3]) {
    glUseProgram(r->ground_prog);
    glUniformMatrix4fv(r->u_gr_mvp,1,GL_FALSE,mvp);
    glUniform3fv(r->u_gr_cam,1,cam); glUniform3fv(r->u_gr_sky,1,sky);
    glBindVertexArray(r->dummy_vao);
    glDrawArrays(GL_TRIANGLE_STRIP,0,4);
}

void tr_draw(TreeRenderer* r, const TreeGPU* g, const TreeParams* p,
             const float* mvp, const float* model,
             const float cam[3], const float light[3]) {
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE); glCullFace(GL_BACK);
    glUseProgram(r->bark_prog);
    glUniformMatrix4fv(r->u_b_mvp,1,GL_FALSE,mvp);
    glUniformMatrix4fv(r->u_b_model,1,GL_FALSE,model);
    glUniform3fv(r->u_b_cam,1,cam); glUniform3fv(r->u_b_light,1,light);
    glUniform3fv(r->u_b_col,1,p->bark_color); glUniform3fv(r->u_b_col2,1,p->bark_color2);
    glUniform1f(r->u_b_freq,p->bark_freq); glUniform1f(r->u_b_ridge,p->bark_ridge);
    glUniform1i(r->u_b_style,p->bark_style);
    glBindVertexArray(g->bark_vao);
    glDrawElements(GL_TRIANGLES,g->bark_icount,GL_UNSIGNED_INT,0);
    glBindVertexArray(0);
    // Blaetter werden separat ueber tr_draw_leaf gezeichnet (Normalmap + Saison).
}
