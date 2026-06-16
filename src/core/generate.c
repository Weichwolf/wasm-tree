// Generischer rekursiver Grower (monopodial). Ein Ast ist ein durchgehender Trieb
// (Leittrieb-Charakter); entlang seiner Laenge entspringen an den Internodien
// Seitentriebe in goldener-Winkel-Phyllotaxis (137.5 Grad) -> natuerliche Dichte
// statt "Bueschel an der Spitze". Radien folgen dem Pipe-Model; die Up-Referenz
// wird entlang des Astes mitgefuehrt (RMF-artig -> keine Verdrehung).
#include "treepriv.h"
#include <math.h>
#include <stdlib.h>

#define GOLDEN_ANGLE 2.39996323f   // rad (137.5 Grad)

typedef struct {
    const TreeParams* p;
    MeshBuilder*      mb;
    Rng               rng;
} Grow;

static int sides_for(float radius, float trunk_r) {
    float f = radius / (trunk_r + 1e-6f);
    int s = (int)(4 + f * 9);
    if (s < 4) s = 4;
    if (s > 14) s = 14;
    return s;
}

static void grow_branch(Grow* g, V3 pos, V3 dir, V3 up, float length,
                        float radius, int depth, float roll0) {
    const TreeParams* p = g->p;
    // Stamm/dicke Aeste fein aufloesen, duenne Triebe grob (Tris sparen).
    int segs = p->segments_per_branch - depth;
    if (segs < 2) segs = 2;
    float seglen = length / segs;
    float endrad = radius * p->taper;

    V3 cpos = pos, cdir = v3norm(dir), cup = up;
    float vacc = 0.0f;
    int sides = sides_for(radius, p->trunk_radius);
    float roll = roll0;

    int terminal = (depth + 1 >= p->levels);

    for (int s = 0; s < segs; ++s) {
        float r0 = radius + (endrad - radius) * ((float)s     / segs);
        float r1 = radius + (endrad - radius) * ((float)(s+1) / segs);

        // Tropismen + Schlaengeln. Schwere wirkt staerker bei duennen Aesten.
        float thin = 1.0f - radius / (p->trunk_radius + 1e-6f);
        V3 want = cdir;
        want = v3add(want, v3scale(v3(0, 1,0), p->phototropism * 0.13f));
        want = v3add(want, v3scale(v3(0,-1,0), p->gravitropism * 0.18f * thin*thin));
        V3 N0, B0; frame_from(cdir, cup, &N0, &B0);
        float wr = p->wander * 0.01745f;
        want = v3add(want, v3scale(N0, rng_pm(&g->rng) * wr));
        want = v3add(want, v3scale(B0, rng_pm(&g->rng) * wr));
        cdir = v3norm(want);
        V3 nn, bb; frame_from(cdir, cup, &nn, &bb); cup = nn;

        V3 npos = v3add(cpos, v3scale(cdir, seglen));
        float v1 = vacc + seglen;
        mb_segment(g->mb, cpos, r0, npos, r1, cup, vacc, v1, sides);
        cpos = npos; vacc = v1;

        // Seitentrieb an diesem Internodium (nicht am allerersten, nicht ganz oben)
        float local_r = r1;
        int can_branch = !terminal && depth + 1 < p->levels;
        // Unterer Stammanteil bleibt astfrei (klarer Stamm)
        if (depth == 0 && (float)(s + 1) < segs * p->bare_trunk_frac) can_branch = 0;
        float lat_r = local_r * p->lateral_ratio;
        if (can_branch && s >= 1 && lat_r > p->min_radius &&
            rng_f(&g->rng) < p->lateral_density) {
            roll += GOLDEN_ANGLE + rng_pm(&g->rng) * p->roll_jitter * 0.01745f;
            float ang = (p->branch_angle + rng_pm(&g->rng) * p->branch_angle_var) * 0.01745f;
            V3 Nl, Bl; frame_from(cdir, cup, &Nl, &Bl);
            V3 side = v3add(v3scale(Nl, cosf(roll)), v3scale(Bl, sinf(roll)));
            V3 cd = v3norm(v3add(v3scale(cdir, cosf(ang)), v3scale(side, sinf(ang))));
            V3 cu; { V3 tn, tb; frame_from(cd, cup, &tn, &tb); cu = tn; }
            // Laenge des Seitentriebs; Kegelform: nach oben kuerzer.
            float hfrac = (float)(s + 1) / segs;
            float conef = 1.0f - p->cone * hfrac * (depth == 0 ? 1.0f : 0.6f);
            if (conef < 0.12f) conef = 0.12f;
            float taper_len = length * p->length_falloff *
                              (0.75f + 0.4f*(1.0f-(float)s/segs)) * conef;
            grow_branch(g, cpos, cd, cu, taper_len, lat_r, depth + 1,
                        rng_f(&g->rng) * 6.2831853f);
        }

        // Nadelbaeume: Laub entlang der Triebe, nicht nur an den Spitzen.
        if (p->foliage_along && radius < p->leaf_radius)
            mb_leaf(g->mb, &g->rng, npos, cdir, cup, p->leaf_size, p->leaf_style);
    }

    // Astspitze
    if (terminal || endrad < p->min_radius) {
        mb_leaf(g->mb, &g->rng, cpos, cdir, cup, p->leaf_size, p->leaf_style);
        return;
    }

    // Leittrieb setzt die Achse fort (apikale Dominanz); plus evtl. Endgabel.
    float la = p->leader_angle * 0.01745f;
    V3 Nf, Bf; frame_from(cdir, cup, &Nf, &Bf);
    V3 ld = v3norm(v3add(cdir, v3scale(Nf, sinf(la) * rng_pm(&g->rng))));
    V3 lu; { V3 tn, tb; frame_from(ld, cup, &tn, &tb); lu = tn; }
    grow_branch(g, cpos, ld, lu, length * p->leader_falloff, endrad * 0.94f,
                depth + 1, roll + GOLDEN_ANGLE);

    int extra = rng_range(&g->rng, p->children_min - 1, p->children_max - 1);
    for (int k = 0; k < extra; ++k) {
        roll += GOLDEN_ANGLE;
        float ang = (p->branch_angle + rng_pm(&g->rng) * p->branch_angle_var) * 0.01745f;
        V3 side = v3add(v3scale(Nf, cosf(roll)), v3scale(Bf, sinf(roll)));
        V3 cd = v3norm(v3add(v3scale(cdir, cosf(ang)), v3scale(side, sinf(ang))));
        V3 cu; { V3 tn, tb; frame_from(cd, cup, &tn, &tb); cu = tn; }
        float cr = endrad * p->lateral_ratio;
        grow_branch(g, cpos, cd, cu, length * p->length_falloff, cr, depth + 1,
                    rng_f(&g->rng) * 6.2831853f);
    }
}

void tree_build_generic(const TreeParams* p, TreeMesh* out) {
    MeshBuilder mb; mb_init(&mb);
    Grow g; g.p = p; g.mb = &mb; rng_seed(&g.rng, p->seed);

    float lean = p->trunk_lean * 0.01745f;
    V3 dir = v3norm(v3(sinf(lean), cosf(lean), 0));
    grow_branch(&g, v3(0,0,0), dir, v3(0,0,1), p->trunk_length, p->trunk_radius, 0, 0.0f);

    mb_finish(&mb, out);
}
