// Generator: Gemeine Fichte (Picea abies).
// Ziel: schlanke Kegelform; durchgehender, gerader Leittrieb; quirlfoermig
// abgehende, nahezu waagerechte und leicht haengende Aeste; dichte Benadelung
// entlang der Triebe. Nach oben deutlich kuerzere Aeste (Kegel).
#include "tree/tree.h"

static void spruce_defaults(TreeParams* p) {
    p->seed = 1;
    p->levels = 7;
    p->trunk_length = 6.0f;
    p->trunk_radius = 0.16f;
    p->length_falloff = 0.82f;
    p->taper = 0.84f;
    p->pipe_exp = 2.1f;
    p->min_radius = 0.012f;

    p->children_min = 4; p->children_max = 5;
    p->lateral_density = 0.92f;
    p->lateral_ratio = 0.42f;
    p->branch_angle = 82.0f; p->branch_angle_var = 8.0f;  // fast waagerecht
    p->roll_jitter = 14.0f;
    p->segments_per_branch = 9;
    p->wander = 4.0f;
    p->phototropism = 0.20f;
    p->gravitropism = 0.55f;           // leicht haengende Aeste
    p->trunk_lean = 1.0f;
    p->bare_trunk_frac = 0.10f;
    p->cone = 0.78f;                   // starke Kegelform

    p->has_leader = 1;
    p->leader_angle = 4.0f;            // sehr gerader Leittrieb
    p->leader_falloff = 0.88f;

    p->leaf_style = TREE_LEAF_NEEDLE;
    p->foliage_along = 1;              // Nadeln entlang der Triebe
    p->leaf_size = 0.13f;
    p->leaf_radius = 0.05f;

    p->bark_color[0]=0.40f; p->bark_color[1]=0.28f; p->bark_color[2]=0.22f;
    p->bark_color2[0]=0.20f;p->bark_color2[1]=0.13f;p->bark_color2[2]=0.10f;
    p->bark_freq = 10.0f;
    p->bark_ridge = 0.5f;
    p->leaf_color[0]=0.16f; p->leaf_color[1]=0.32f; p->leaf_color[2]=0.20f;
    p->leaf_color2[0]=0.22f;p->leaf_color2[1]=0.40f;p->leaf_color2[2]=0.26f;
}

static const TreeGenerator SPRUCE = {
    .name = "spruce",
    .species = "Picea abies / Gemeine Fichte",
    .description = "Schlanke Kegelform, gerader Leittrieb, waagerechte Quirlaeste, Nadeln.",
    .default_params = spruce_defaults,
    .build = tree_build_generic,
};
TREE_REGISTER_GENERATOR(SPRUCE);
