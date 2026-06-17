// Kleine Vektor-/Matrixmathematik (inline). Column-major Matrizen.
#ifndef TREE_VMATH_H
#define TREE_VMATH_H
#include <math.h>

typedef struct { float x, y, z; } V3;

static inline V3   v3(float x, float y, float z) { V3 r = {x, y, z}; return r; }
static inline V3   v3add(V3 a, V3 b)  { return v3(a.x+b.x, a.y+b.y, a.z+b.z); }
static inline V3   v3sub(V3 a, V3 b)  { return v3(a.x-b.x, a.y-b.y, a.z-b.z); }
static inline V3   v3scale(V3 a, float s){ return v3(a.x*s, a.y*s, a.z*s); }
static inline V3   v3mul(V3 a, V3 b)  { return v3(a.x*b.x, a.y*b.y, a.z*b.z); }
static inline float v3dot(V3 a, V3 b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
static inline V3   v3cross(V3 a, V3 b){ return v3(a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x); }
static inline float v3len(V3 a)       { return sqrtf(v3dot(a, a)); }
static inline V3   v3norm(V3 a) {
    float l = v3len(a);
    return l > 1e-8f ? v3scale(a, 1.0f/l) : v3(0, 1, 0);
}
static inline V3   v3lerp(V3 a, V3 b, float t){ return v3add(v3scale(a,1-t), v3scale(b,t)); }
static inline V3   v3min(V3 a, V3 b){ return v3(fminf(a.x,b.x), fminf(a.y,b.y), fminf(a.z,b.z)); }
static inline V3   v3max(V3 a, V3 b){ return v3(fmaxf(a.x,b.x), fmaxf(a.y,b.y), fmaxf(a.z,b.z)); }

// Orthonormale Basis (n, b) senkrecht zu t, wobei n moeglichst nahe an ref liegt
// (Rotation-Minimizing-artige Reprojektion -> keine Verdrehung entlang eines Astes).
static inline void frame_from(V3 t, V3 ref, V3* n, V3* b) {
    V3 tt = v3norm(t);
    V3 nn = v3sub(ref, v3scale(tt, v3dot(ref, tt)));
    if (v3len(nn) < 1e-5f) {                 // ref fast parallel zu t -> Fallback
        V3 alt = fabsf(tt.y) < 0.9f ? v3(0,1,0) : v3(1,0,0);
        nn = v3sub(alt, v3scale(tt, v3dot(alt, tt)));
    }
    *n = v3norm(nn);
    *b = v3norm(v3cross(tt, *n));
}

// --- mat4 (column-major) ---
static inline void m4_identity(float* m) {
    for (int i = 0; i < 16; ++i) m[i] = 0;
    m[0] = m[5] = m[10] = m[15] = 1;
}
static inline void m4_mul(float* o, const float* a, const float* b) {
    float t[16];
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) {
            float s = 0;
            for (int k = 0; k < 4; ++k) s += a[k*4+r] * b[c*4+k];
            t[c*4+r] = s;
        }
    for (int i = 0; i < 16; ++i) o[i] = t[i];
}
static inline void m4_perspective(float* m, float fovy, float asp, float zn, float zf) {
    float f = 1.0f / tanf(fovy * 0.5f);
    for (int i = 0; i < 16; ++i) m[i] = 0;
    m[0] = f/asp; m[5] = f;
    m[10] = (zf+zn)/(zn-zf); m[11] = -1.0f;
    m[14] = (2*zf*zn)/(zn-zf);
}
static inline void m4_ortho(float* m, float l, float r, float b, float t, float n, float f) {
    for (int i = 0; i < 16; ++i) m[i] = 0;
    m[0]=2.0f/(r-l); m[5]=2.0f/(t-b); m[10]=-2.0f/(f-n);
    m[12]=-(r+l)/(r-l); m[13]=-(t+b)/(t-b); m[14]=-(f+n)/(f-n); m[15]=1.0f;
}
static inline void m4_lookat(float* m, V3 eye, V3 ctr, V3 up) {
    V3 f = v3norm(v3sub(ctr, eye));
    V3 s = v3norm(v3cross(f, up));
    V3 u = v3cross(s, f);
    m[0]=s.x; m[4]=s.y; m[8]=s.z;   m[12]=-v3dot(s,eye);
    m[1]=u.x; m[5]=u.y; m[9]=u.z;   m[13]=-v3dot(u,eye);
    m[2]=-f.x;m[6]=-f.y;m[10]=-f.z; m[14]= v3dot(f,eye);
    m[3]=0;   m[7]=0;   m[11]=0;    m[15]=1;
}
// Rotation von v um Achse axis (normiert) um Winkel a (Rodrigues).
static inline V3 v3rotate(V3 v, V3 axis, float a) {
    float c = cosf(a), s = sinf(a);
    return v3add(v3add(v3scale(v, c), v3scale(v3cross(axis, v), s)),
                 v3scale(axis, v3dot(axis, v) * (1 - c)));
}
#endif
