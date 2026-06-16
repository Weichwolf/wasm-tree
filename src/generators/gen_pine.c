// Generator: Waldkiefer (Pinus sylvestris).
// Ziel: hoher, langer astfreier Stamm; lockere, unregelmaessige schirmfoermige
// Krone nur im oberen Drittel; nach oben strebende Aeste mit Nadelbueschelung an
// den Enden; orange-braune Plattenrinde. Schwacher Leittrieb -> flache Krone.
#include "tree/tree.h"

static void pine_defaults(TreeParams* p) {
    p->seed = 1;
    p->levels = 6;
    p->trunk_length = 6.5f;
    p->trunk_radius = 0.19f;
    p->length_falloff = 0.84f;
    p->taper = 0.86f;
    p->pipe_exp = 2.2f;
    p->min_radius = 0.014f;

    p->children_min = 3; p->children_max = 4;
    p->lateral_density = 0.48f;        // lockerer
    p->lateral_ratio = 0.5f;
    p->branch_angle = 62.0f; p->branch_angle_var = 22.0f;
    p->roll_jitter = 36.0f;
    p->segments_per_branch = 9;
    p->wander = 9.0f;
    p->phototropism = 0.55f;           // Aeste streben zum Licht hoch
    p->gravitropism = 0.22f;
    p->trunk_lean = 5.0f;
    p->bare_trunk_frac = 0.60f;        // langer astfreier Stamm
    p->cone = 0.10f;

    p->has_leader = 0;
    p->leader_angle = 30.0f;           // schwacher Leittrieb -> Schirmkrone
    p->leader_falloff = 0.70f;

    p->leaf_style = TREE_LEAF_NEEDLE;
    p->foliage_along = 1;
    p->leaf_size = 0.20f;
    p->leaf_radius = 0.045f;

    p->bark_color[0]=0.58f; p->bark_color[1]=0.36f; p->bark_color[2]=0.20f; // orange-braun
    p->bark_color2[0]=0.32f;p->bark_color2[1]=0.18f;p->bark_color2[2]=0.11f;
    p->bark_freq = 6.0f;
    p->bark_ridge = 0.6f;
    p->leaf_color[0]=0.22f; p->leaf_color[1]=0.38f; p->leaf_color[2]=0.22f;
    p->leaf_color2[0]=0.30f;p->leaf_color2[1]=0.46f;p->leaf_color2[2]=0.28f;
}

static const TreeGenerator PINE = {
    .name = "pine",
    .species = "Pinus sylvestris / Waldkiefer",
    .description = "Hoher astfreier Stamm, schirmfoermige Krone oben, Nadelbueschel.",
    .default_params = pine_defaults,
    .build = tree_build_generic,
};
TREE_REGISTER_GENERATOR(PINE);
