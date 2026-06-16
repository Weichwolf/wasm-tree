// Minimaler PNG-Writer (RGBA, 8-bit) ueber zlib. Genug fuer Screenshots.
#ifndef MINI_PNG_H
#define MINI_PNG_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <zlib.h>

static void png_put_u32(FILE* f, uint32_t v) {
    unsigned char b[4] = { (unsigned char)(v >> 24), (unsigned char)(v >> 16),
                           (unsigned char)(v >> 8), (unsigned char)v };
    fwrite(b, 1, 4, f);
}
static void png_chunk(FILE* f, const char* type, const unsigned char* data, uint32_t len) {
    png_put_u32(f, len);
    fwrite(type, 1, 4, f);
    if (len) fwrite(data, 1, len, f);
    uLong crc = crc32(0L, (const Bytef*)type, 4);
    if (len) crc = crc32(crc, data, len);
    png_put_u32(f, (uint32_t)crc);
}
// Schreibt RGBA8 (w*h*4). Bild ist oben-links; ggf. vorher flippen.
static int png_write_rgba(const char* path, const unsigned char* rgba, int w, int h) {
    FILE* f = fopen(path, "wb");
    if (!f) return 0;
    const unsigned char sig[8] = {137,80,78,71,13,10,26,10};
    fwrite(sig, 1, 8, f);
    unsigned char ihdr[13];
    ihdr[0]=(unsigned char)(w>>24); ihdr[1]=(unsigned char)(w>>16);
    ihdr[2]=(unsigned char)(w>>8);  ihdr[3]=(unsigned char)w;
    ihdr[4]=(unsigned char)(h>>24); ihdr[5]=(unsigned char)(h>>16);
    ihdr[6]=(unsigned char)(h>>8);  ihdr[7]=(unsigned char)h;
    ihdr[8]=8; ihdr[9]=6; ihdr[10]=0; ihdr[11]=0; ihdr[12]=0;  // 8-bit, RGBA
    png_chunk(f, "IHDR", ihdr, 13);
    // Rohdaten mit Filter-Byte 0 je Zeile.
    uLong raw_len = (uLong)h * (1 + (uLong)w * 4);
    unsigned char* raw = (unsigned char*)malloc(raw_len);
    for (int y = 0; y < h; ++y) {
        raw[y * (1 + w*4)] = 0;
        memcpy(&raw[y*(1+w*4)+1], &rgba[(size_t)y*w*4], (size_t)w*4);
    }
    uLong comp_cap = compressBound(raw_len);
    unsigned char* comp = (unsigned char*)malloc(comp_cap);
    uLong comp_len = comp_cap;
    compress2(comp, &comp_len, raw, raw_len, 6);
    png_chunk(f, "IDAT", comp, (uint32_t)comp_len);
    png_chunk(f, "IEND", NULL, 0);
    free(raw); free(comp); fclose(f);
    return 1;
}
#endif
