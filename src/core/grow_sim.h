// Wachstums-Simulation (Space Colonization, Runions et al. 2007).
// Der Baum waechst iterativ: Knospen/Knoten wachsen Schritt fuer Schritt in den
// freien Raum (Anziehungspunkte) hinein. Realismus entsteht aus dem Prozess, nicht
// aus einer Formel. sim_grow_mesh fuehrt N Iterationen aus und vernetzt den
// aktuellen Zustand -> erlaubt Momentaufnahmen einzelner Wachstumsstadien.
#ifndef TREE_GROW_SIM_H
#define TREE_GROW_SIM_H
#include "tree/tree.h"

typedef struct {
    unsigned seed;
    // Kronen-Huellform (Ellipsoid), in die hinein gewachsen wird
    float crown_cy;             // Hoehe des Kronenzentrums ueber dem Wurzelpunkt
    float crown_rx, crown_ry, crown_rz;
    int   n_attractors;         // Anzahl Anziehungspunkte
    // Space-Colonization-Parameter
    float step;                 // Segmentlaenge D je Wachstumsschritt
    float influence;            // Einflussradius d_i
    float kill;                 // Kill-Distanz d_k
    float tropism_up;           // konstante Aufwaerts-Tendenz (Phototropismus)
    // Geometrie
    float tip_radius;           // Radius an den Spitzen
    float pipe_exp;             // Pipe-Model-Exponent
    int   max_iters;            // Sicherheits-Obergrenze
} SimParams;

void sim_default_params(SimParams* sp);
// Fuehrt min(iterations, max_iters) Wachstumsschritte aus und baut das Mesh.
void sim_grow_mesh(const SimParams* sp, int iterations, TreeMesh* out);

#endif
