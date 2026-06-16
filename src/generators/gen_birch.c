// Generator: Haengebirke (Betula pendula).
// Ziel: schlanker, heller Stamm, hoher Leittrieb, feine ueberhaengende Zweige,
// lockeres, kleinblaettriges Laub. Charakteristisch ist die weisse Rinde mit
// dunklen Querbaendern (spaeter im Shader) und die haengenden Aeste.
#include "tree/tree.h"

static void birch_defaults(TreeParams* p) {
    p->seed = 1;
    p->levels = 7;
    p->trunk_length = 4.2f;
    p->trunk_radius = 0.15f;
    p->length_falloff = 0.80f;
    p->taper = 0.70f;
    p->pipe_exp = 2.2f;
    p->min_radius = 0.012f;          // feinste Triebe -> Laubkarten statt Geometrie

    p->children_min = 2; p->children_max = 3;
    p->lateral_density = 0.72f;
    p->lateral_ratio = 0.55f;
    p->branch_angle = 48.0f; p->branch_angle_var = 14.0f;
    p->roll_jitter = 18.0f;
    p->segments_per_branch = 9;
    p->wander = 8.0f;
    p->phototropism = 0.55f;
    p->gravitropism = 0.85f;         // ueberhaengende Zweige
    p->trunk_lean = 3.0f;
    p->bare_trunk_frac = 0.38f;      // klarer unterer Stamm
    p->cone = 0.15f;
    p->foliage_along = 0;

    p->has_leader = 1;
    p->leader_angle = 8.0f;
    p->leader_falloff = 0.82f;

    p->leaf_style = TREE_LEAF_BROAD;
    p->leaf_size = 0.16f;
    p->leaf_radius = 0.03f;

    p->bark_color[0]=0.86f; p->bark_color[1]=0.86f; p->bark_color[2]=0.83f; // helle Rinde
    p->bark_color2[0]=0.30f;p->bark_color2[1]=0.28f;p->bark_color2[2]=0.26f;
    p->bark_freq = 8.0f;
    p->bark_ridge = 0.25f;           // Birke eher glatt/schuppig, kaum Furchen
    p->leaf_color[0]=0.46f; p->leaf_color[1]=0.62f; p->leaf_color[2]=0.22f;
    p->leaf_color2[0]=0.62f;p->leaf_color2[1]=0.72f;p->leaf_color2[2]=0.30f;
}

static const TreeGenerator BIRCH = {
    .name = "birch",
    .species = "Betula pendula / Haengebirke",
    .description = "Schlanker Stamm, Leittrieb, ueberhaengende feine Zweige, kleines Laub.",
    .default_params = birch_defaults,
    .build = tree_build_generic,
};
TREE_REGISTER_GENERATOR(BIRCH);
