// Datengetriebenes Laden einer Baumart aus species/<name>.json in die
// Generator-/Render-Parameter. GL-frei -> Teil des Kerns, von allen Backends
// (native Headless, WASM) nutzbar.
#ifndef TREE_SPECIES_H
#define TREE_SPECIES_H
#include "tree/tree.h"
#include "core/mesh_grow.h"
#include "core/leaf_gen.h"

// Neutrale Render-/Shading-Defaults (Rinde/Blatt-Toenung/Wind).
void species_neutral_params(TreeParams* p);

// Laedt eine Art aus JSON: MGParams (Wuchs), LeafParams (Blatt), TreeParams
// (Shading). common/botan optional (lesbare Namen). Rueckgabe 0 = ok, !=0 Fehler.
int species_load(const char* path, MGParams* mp, LeafParams* lp, TreeParams* tp,
                 char* common, int csz, char* botan, int bsz);

#endif
