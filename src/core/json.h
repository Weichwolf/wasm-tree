// Minimaler flacher JSON-Reader: liest Top-Level "key": value Paare (Zahl, String,
// bool). Verschachtelte Objekte/Arrays werden uebersprungen. Genug fuer die
// Arten-Parameterdateien (flach gehalten).
#ifndef TREE_JSON_H
#define TREE_JSON_H
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define JSON_MAX 128
typedef struct { char key[48]; int is_str; double num; char str[96]; } JKV;
typedef struct { JKV a[JSON_MAX]; int n; } JDoc;

static const char* json__ws(const char* p){
    while (*p && (isspace((unsigned char)*p) || *p==',')) p++;
    return p;
}
static const char* json__skip_val(const char* p){      // ueberspringt verschachtelt
    if (*p=='{' || *p=='['){
        char open=*p, close = open=='{' ? '}' : ']'; int d=0;
        for (; *p; ++p){ if(*p==open)d++; else if(*p==close){d--; if(d==0){return p+1;}} }
    }
    return p;
}
static int json_parse(const char* p, JDoc* d){
    d->n=0;
    p=strchr(p,'{'); if(!p) return 1; p++;
    long guard=0;
    while (1){
        if (++guard > 100000) break;                 // Fortschrittssicherung
        p=json__ws(p);
        if (*p=='}' || !*p) break;
        if (*p!='"') { p++; continue; }              // Streuzeichen ueberspringen (immer Fortschritt)
        p++; char key[48]; int k=0;
        while (*p && *p!='"' && k<47) key[k++]=*p++;
        while (*p && *p!='"') p++;                    // Restschluessel (zu lang) ueberspringen
        key[k]=0; if(*p=='"')p++;
        p=json__ws(p); if(*p==':')p++; p=json__ws(p);
        if (d->n>=JSON_MAX) break;
        JKV* kv=&d->a[d->n];
        strncpy(kv->key,key,47); kv->key[47]=0; kv->is_str=0; kv->num=0; kv->str[0]=0;
        if (*p=='"'){
            p++; int s=0;
            while(*p && *p!='"'){ if(s<95) kv->str[s++]=*p; p++; }  // immer bis '"' lesen
            kv->str[s]=0; if(*p=='"')p++; kv->is_str=1; d->n++;
        } else if (*p=='{' || *p=='['){
            p=json__skip_val(p);                          // nicht speichern
        } else {
            if (!strncmp(p,"true",4)){ kv->num=1; p+=4; }
            else if(!strncmp(p,"false",5)){ kv->num=0; p+=5; }
            else if(!strncmp(p,"null",4)){ kv->num=0; p+=4; }
            else { char* end; kv->num=strtod(p,&end); p=(end>p)?end:p+1; }
            d->n++;
        }
    }
    return 0;
}
static const JKV* json_find(const JDoc* d, const char* key){
    for (int i=0;i<d->n;++i) if(!strcmp(d->a[i].key,key)) return &d->a[i];
    return 0;
}
static double json_num(const JDoc* d, const char* key, double def){
    const JKV* k=json_find(d,key); return (k && !k->is_str)? k->num : def;
}
static const char* json_str(const JDoc* d, const char* key, const char* def){
    const JKV* k=json_find(d,key); return (k && k->is_str)? k->str : def;
}
#endif
