// Datengetriebenes Artladen (siehe species.h). GL-frei.
#include "core/species.h"
#include "core/json.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void species_neutral_params(TreeParams* p) {
    memset(p, 0, sizeof(*p));
    p->bark_color[0]=0.40f; p->bark_color[1]=0.31f; p->bark_color[2]=0.23f;
    p->bark_color2[0]=0.26f;p->bark_color2[1]=0.20f;p->bark_color2[2]=0.14f;
    p->bark_freq = 4.0f; p->bark_ridge = 0.2f;        // ruhige Rinde (Struktur-Fokus)
    p->bark_style = 0;
    // leaf_color = multiplikative Blatt-Toenung auf die Saisonfarbe; 1,1,1 = neutral.
    p->leaf_color[0]=1.0f; p->leaf_color[1]=1.0f; p->leaf_color[2]=1.0f;
    p->wind_amp=0.012f; p->wind_freq=1.6f;
}

int species_load(const char* path, MGParams* mp, LeafParams* lp, TreeParams* tp,
                 char* common, int csz, char* botan, int bsz){
    FILE* f=fopen(path,"rb"); if(!f) return 1;
    fseek(f,0,SEEK_END); long sz=ftell(f); fseek(f,0,SEEK_SET);
    if(sz<=0){ fclose(f); return 1; }
    char* buf=malloc(sz+1); if(fread(buf,1,sz,f)!=(size_t)sz){} buf[sz]=0; fclose(f);
    JDoc d; json_parse(buf,&d); free(buf);
    mg_default(mp);
    mp->seed        =(unsigned)json_num(&d,"seed",mp->seed);
    mp->trunk_sides =(int)json_num(&d,"trunk_sides",mp->trunk_sides);
    mp->base_radius =json_num(&d,"base_radius",mp->base_radius);
    mp->step_len    =json_num(&d,"step_len",mp->step_len);
    mp->trunk_steps =(int)json_num(&d,"trunk_steps",mp->trunk_steps);
    mp->bare_steps  =(int)json_num(&d,"bare_steps",mp->bare_steps);
    mp->taper       =json_num(&d,"taper",mp->taper);
    mp->min_radius  =json_num(&d,"min_radius",mp->min_radius);
    mp->twig_radius =json_num(&d,"twig_radius",mp->twig_radius);
    mp->branch_chance=json_num(&d,"branch_chance",mp->branch_chance);
    mp->max_order   =(int)json_num(&d,"max_order",mp->max_order);
    mp->terminal_fork=(int)json_num(&d,"terminal_fork",mp->terminal_fork);
    mp->branch_angle=json_num(&d,"branch_angle",mp->branch_angle);
    mp->branch_angle_var=json_num(&d,"branch_angle_var",mp->branch_angle_var);
    mp->order_len   =json_num(&d,"order_len",mp->order_len);
    mp->order_radius=json_num(&d,"order_radius",mp->order_radius);
    mp->wander      =json_num(&d,"wander",mp->wander);
    mp->leader_bias =json_num(&d,"leader_bias",mp->leader_bias);
    mp->branch_up_bias=json_num(&d,"branch_up_bias",mp->branch_up_bias);
    mp->conical     =json_num(&d,"conical",mp->conical);
    mp->whorl_count =(int)json_num(&d,"whorl_count",mp->whorl_count);
    mp->whorl_spacing=(int)json_num(&d,"whorl_spacing",mp->whorl_spacing);
    mp->foliage_factor=json_num(&d,"foliage_factor",mp->foliage_factor);
    mp->foliage_on_leader=(int)json_num(&d,"foliage_on_leader",mp->foliage_on_leader);
    mp->crown_base=json_num(&d,"crown_base",mp->crown_base);
    mp->shade_prune=json_num(&d,"shade_prune",mp->shade_prune);
    if(common){ const char* c=json_str(&d,"common",""); strncpy(common,c,csz-1); common[csz-1]=0; }
    if(botan){ const char* b=json_str(&d,"botanical",""); strncpy(botan,b,bsz-1); botan[bsz-1]=0; }
    if(lp){
        leaf_default(lp);
        const char* k=json_str(&d,"leaf_kind","broad");
        lp->kind = !strcmp(k,"needle")?LEAF_NEEDLE
                 : !strcmp(k,"palmate")?LEAF_PALMATE
                 : !strcmp(k,"pinnate")?LEAF_PINNATE
                 : !strcmp(k,"palmate_compound")?LEAF_PALMATE_COMPOUND
                 : LEAF_BROAD;
        lp->leaflets     =(int)json_num(&d,"leaf_leaflets",lp->leaflets);
        lp->segments     =(int)json_num(&d,"leaf_segments",lp->segments);
        lp->length       =json_num(&d,"leaf_length",lp->length);
        lp->width        =json_num(&d,"leaf_width",lp->width);
        lp->widest       =json_num(&d,"leaf_widest",lp->widest);
        lp->base_fill    =json_num(&d,"leaf_base_fill",lp->base_fill);
        lp->base_skew    =json_num(&d,"leaf_base_skew",lp->base_skew);
        lp->tip          =json_num(&d,"leaf_tip",lp->tip);
        lp->lobes        =(int)json_num(&d,"leaf_lobes",lp->lobes);
        lp->lobe_depth   =json_num(&d,"leaf_lobe_depth",lp->lobe_depth);
        lp->serration    =json_num(&d,"leaf_serration",lp->serration);
        lp->fold         =json_num(&d,"leaf_fold",lp->fold);
        lp->curve        =json_num(&d,"leaf_curve",lp->curve);
        lp->palmate_lobes=(int)json_num(&d,"leaf_palmate_lobes",lp->palmate_lobes);
        lp->palmate_spread=json_num(&d,"leaf_palmate_spread",lp->palmate_spread);
        lp->needle_width =json_num(&d,"leaf_needle_width",lp->needle_width);
        lp->needle_len   =json_num(&d,"leaf_needle_len",lp->needle_len);
        lp->needle_fwd   =json_num(&d,"leaf_needle_fwd",lp->needle_fwd);
        lp->droop        =(int)json_num(&d,"leaf_droop",lp->droop);
        lp->midrib       =json_num(&d,"leaf_midrib",lp->midrib);
        lp->vein_count   =(int)json_num(&d,"leaf_vein_count",lp->vein_count);
        lp->vein_angle   =json_num(&d,"leaf_vein_angle",lp->vein_angle);
        lp->vein_strength=json_num(&d,"leaf_vein_strength",lp->vein_strength);
        lp->card_w       =json_num(&d,"leaf_card_w",lp->card_w);
        lp->card_h       =json_num(&d,"leaf_card_h",lp->card_h);
        lp->cards_per_point=(int)json_num(&d,"leaf_cards",lp->cards_per_point);
        lp->card_budget  =(int)json_num(&d,"leaf_card_budget",lp->card_budget);
    }
    if(tp){
        species_neutral_params(tp);
        // Rinde artspezifisch: Hauptfarbe + Furchenfarbe(=dunkler) + Muster
        tp->bark_color[0]=json_num(&d,"bark_r",tp->bark_color[0]);
        tp->bark_color[1]=json_num(&d,"bark_g",tp->bark_color[1]);
        tp->bark_color[2]=json_num(&d,"bark_b",tp->bark_color[2]);
        float d2=json_num(&d,"bark_dark",0.62f);   // Furchenfarbe = Hauptfarbe * d2
        tp->bark_color2[0]=tp->bark_color[0]*d2;
        tp->bark_color2[1]=tp->bark_color[1]*d2;
        tp->bark_color2[2]=tp->bark_color[2]*d2;
        tp->bark_freq =json_num(&d,"bark_freq",tp->bark_freq);
        tp->bark_ridge=json_num(&d,"bark_ridge",tp->bark_ridge);
        tp->bark_style=(int)json_num(&d,"bark_style",0);
        // Blattgrundfarbe (Sommer) artspezifisch; evergreen-Flag (kein Herbst)
        tp->leaf_color[0]=json_num(&d,"leaf_r",tp->leaf_color[0]);
        tp->leaf_color[1]=json_num(&d,"leaf_g",tp->leaf_color[1]);
        tp->leaf_color[2]=json_num(&d,"leaf_b",tp->leaf_color[2]);
        tp->evergreen=(int)json_num(&d,"evergreen", lp ? (lp->kind==LEAF_NEEDLE) : 0);
        tp->wind_amp =json_num(&d,"wind_amp",tp->wind_amp);
        tp->wind_freq=json_num(&d,"wind_freq",tp->wind_freq);
    }
    return 0;
}
