// Generator: Stieleiche (Quercus robur).
// Ziel: kurzer, dicker, knorriger Stamm; breite, ausladende Krone; weit
// abgespreizte, sich windende Aeste; grosses, gelapptes Laub. Schwacher Leittrieb
// (sympodial wirkend) -> die Krone breitet sich aus statt in die Hoehe.
#include "tree/tree.h"

static void oak_defaults(TreeParams* p) {
    p->seed = 1;
    p->levels = 7;
    p->trunk_length = 3.0f;
    p->trunk_radius = 0.30f;          // dicker Stamm
    p->length_falloff = 0.80f;
    p->taper = 0.74f;
    p->pipe_exp = 2.5f;
    p->min_radius = 0.018f;

    p->children_min = 3; p->children_max = 4;
    p->lateral_density = 0.62f;
    p->lateral_ratio = 0.64f;          // kraeftige Seitenaeste -> ausladend
    p->branch_angle = 60.0f; p->branch_angle_var = 20.0f;
    p->roll_jitter = 32.0f;
    p->segments_per_branch = 8;
    p->wander = 14.0f;                 // knorrig
    p->phototropism = 0.22f;           // wenig Hoehendrang
    p->gravitropism = 0.30f;
    p->trunk_lean = 4.0f;
    p->bare_trunk_frac = 0.26f;
    p->cone = 0.0f;

    p->has_leader = 0;
    p->leader_angle = 24.0f;           // schwacher Leittrieb -> Krone spreizt
    p->leader_falloff = 0.72f;

    p->leaf_style = TREE_LEAF_BROAD;
    p->foliage_along = 0;
    p->leaf_size = 0.24f;
    p->leaf_radius = 0.045f;

    p->bark_color[0]=0.30f; p->bark_color[1]=0.25f; p->bark_color[2]=0.19f;
    p->bark_color2[0]=0.12f;p->bark_color2[1]=0.09f;p->bark_color2[2]=0.06f;
    p->bark_freq = 5.0f;
    p->bark_ridge = 0.85f;             // tiefe Laengsfurchen
    p->leaf_color[0]=0.24f; p->leaf_color[1]=0.42f; p->leaf_color[2]=0.16f;
    p->leaf_color2[0]=0.34f;p->leaf_color2[1]=0.50f;p->leaf_color2[2]=0.20f;
}

static const TreeGenerator OAK = {
    .name = "oak",
    .species = "Quercus robur / Stieleiche",
    .description = "Dicker knorriger Stamm, breite ausladende Krone, tiefe Rindenfurchen.",
    .default_params = oak_defaults,
    .build = tree_build_generic,
};
TREE_REGISTER_GENERATOR(OAK);
