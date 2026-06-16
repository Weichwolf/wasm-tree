#include "tree/tree.h"
#include <string.h>

#define MAX_GENERATORS 64
static const TreeGenerator* g_gens[MAX_GENERATORS];
static int g_count = 0;

void tree_register_generator(const TreeGenerator* g) {
    if (!g || g_count >= MAX_GENERATORS) return;
    for (int i = 0; i < g_count; ++i) if (g_gens[i] == g) return;
    g_gens[g_count++] = g;
}
int tree_generator_count(void) { return g_count; }
const TreeGenerator* tree_generator_at(int i) {
    return (i >= 0 && i < g_count) ? g_gens[i] : 0;
}
const TreeGenerator* tree_generator_find(const char* name) {
    for (int i = 0; i < g_count; ++i)
        if (strcmp(g_gens[i]->name, name) == 0) return g_gens[i];
    return 0;
}
