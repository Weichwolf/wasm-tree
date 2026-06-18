// Mesh-natives Wachstum durch Extrusion (extrude -> extrude -> ...).
// Der Baum IST ein einziges geschlossenes Mesh, das waechst:
//   - Start: ein Ring + Bodenkappe (der "Samen").
//   - Wachsen: die offene Spitze (Cap-Ring) wird Schritt fuer Schritt extrudiert.
//   - Verzweigen: eine SEITENFLAECHE des Stamms wird extrudiert -> der Ast waechst
//     echt aus dem Stamm heraus (gleiche Topologie, kein Ueberlappen).
// Dadurch ist das Ergebnis garantiert geschlossen UND zusammenhaengend: Stamm und
// Aeste sind ein wasserdichtes Gewaechs.
#ifndef TREE_MESH_GROW_H
#define TREE_MESH_GROW_H
#include "tree/tree.h"

typedef struct {
    unsigned seed;
    int   trunk_sides;     // Ringaufloesung des Stamms (z.B. 8)
    float base_radius;     // Stammradius am Boden
    float step_len;        // Laenge je Extrusionsschritt
    int   trunk_steps;     // Schritte des Stamms (Hoehe)
    int   bare_steps;      // untere Schritte ohne Aeste -> klarer Stamm unter Krone
    float taper;           // Radiusfaktor je Schritt (<1)
    float min_radius;      // Abbruch darunter
    float twig_radius;     // unter diesem Radius: spitz zulaufen statt gabeln
    float branch_chance;   // je Kronenschritt: Wahrscheinlichkeit fuer einen Ast
    int   max_order;       // maximale Verzweigungsordnung
    int   terminal_fork;   // 1 = Triebe gabeln am Ende; 0 = spitz auslaufen (Nadelbaeume!)
    float branch_angle;    // Grad VON DER STAMMACHSE (90=waagerecht, <90 aufrecht, >90 haengend)
    float branch_angle_var;// Grad Streuung auf branch_angle
    float order_len;       // Schritt-Budget Kind = Eltern * order_len
    float order_radius;    // Astradius = Elternradius * order_radius
    float wander;          // Grad je Schritt (zufaelliges Schlaengeln)
    float leader_bias;     // Aufwaerts-Tendenz des Stamms (Leittrieb-Geradheit)
    float branch_up_bias;  // Aufwaerts/abwaerts-Tendenz der Aeste (negativ = haengend)
    float conical;         // 0..1: obere Aeste kuerzer -> Kegelkrone (Nadelbaeume)
    int   whorl_count;     // 0 = spiralig/wechselstaendig; >0 = N Aeste je Quirl (Nadelbaeume)
    int   whorl_spacing;   // Stammschritte zwischen zwei Astquirlen
    float foliage_factor;  // Laub-Ansatz ab Radius < twig_radius*foliage_factor
    int   foliage_on_leader; // 1 = auch der duenne Leittrieb (Ordnung 0) traegt Laub
                             //     (Nadelbaeume: benadelter Wipfel statt nackter Spiess)
    float crown_base;        // 0..1: Stammanteil von unten ohne belaubte Aeste
                             //     (Kronenbasis; Kiefer hoch -> Krone nur oben)
    float shade_prune;       // 0..1: Wahrscheinlichkeit, nach innen wachsende
                             //     (verschattete) Aeste >=Ordnung 2 zu entfernen
} MGParams;

void mg_default(MGParams* p);
void mg_build(const MGParams* p, TreeMesh* out);

#endif
