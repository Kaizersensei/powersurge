/* Shared asset relocation names. Mapping alone never reads, writes or moves files. Signed: President. */
#ifndef POWERSURGE_ASSET_ALIAS_H
#define POWERSURGE_ASSET_ALIAS_H
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

typedef struct ps_asset_alias_pair { const char* legacy; const char* modern; } ps_asset_alias_pair;
static const ps_asset_alias_pair ps_asset_alias_pairs[] = {
    {"textures/", "images/textures/"},
    {"walls/", "images/walls/"},
    {"generated/", "images/generated/"},
    {"fonts/", "images/fonts/"},
    {"inspection/", "images/inspection/"},
    {"musics/", "audio/music/"},
    {"samples/", "audio/sounds/"}
};
static inline unsigned char ps_asset_ascii_lower(unsigned char c) { return c >= 'A' && c <= 'Z' ? (unsigned char)(c - 'A' + 'a') : c; }
static inline bool ps_asset_prefix(const char* path, const char* prefix) {
    while(*prefix) { if(!*path || ps_asset_ascii_lower((unsigned char)*path++) != (unsigned char)*prefix++) return false; }
    return true;
}
static inline bool ps_asset_alias_safe(const char* path) {
    const char* segment = path;
    if(!path || !*path || *path == '/') return false;
    for(const char* p = path;; ++p) {
        unsigned char c = (unsigned char)*p;
        if(c == '\\' || c == ':' || (c != 0 && (c < 32 || c == 127))) return false;
        if(c == '/' || c == 0) {
            size_t n = (size_t)(p - segment);
            if((n == 0 && c != 0) || (n == 1 && segment[0] == '.') || (n == 2 && segment[0] == '.' && segment[1] == '.')) return false;
            if(c == 0) return true;
            segment = p + 1;
        }
    }
}
/* modern_only maps legacy to modern; otherwise either direction. Output must not overlap input. */
static inline bool ps_asset_alias_map(const char* path, char* output, size_t capacity, bool modern_only) {
    if(!output || !capacity || !ps_asset_alias_safe(path)) return false;
    for(size_t i=0; i<sizeof(ps_asset_alias_pairs)/sizeof(ps_asset_alias_pairs[0]); ++i) {
        if(!strcmp(ps_asset_alias_pairs[i].legacy,"fonts/")) { size_t n=strlen(path); if(n<4 || path[n-4]!='.' || ps_asset_ascii_lower((unsigned char)path[n-3])!='p' || ps_asset_ascii_lower((unsigned char)path[n-2])!='n' || ps_asset_ascii_lower((unsigned char)path[n-1])!='g') continue; }
        const char* from=ps_asset_alias_pairs[i].legacy; const char* to=ps_asset_alias_pairs[i].modern;
        if(!ps_asset_prefix(path,from)) { if(modern_only || !ps_asset_prefix(path,to)) continue; from=ps_asset_alias_pairs[i].modern; to=ps_asset_alias_pairs[i].legacy; }
        size_t a=strlen(to), b=strlen(path+strlen(from));
        if(a >= capacity || b >= capacity-a) return false;
        memcpy(output,to,a);memcpy(output+a,path+strlen(from),b+1);return true;
    }
    return false;
}
#endif
