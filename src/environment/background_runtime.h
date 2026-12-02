// Main-thread managed composition bridge; sources/props stay separate from live overrides. Signed: President.
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
#include "../entities/background.h"
/* 0 legacy,1 registered,-1 refused; no generated .bg serialization. */
bgtheme_t* ps_background_load(const char* scene,const char* fallback,int* status,char* error,unsigned capacity);
typedef struct PsBackgroundInfo {unsigned long long token,revision,generation;unsigned atlas_pixels;char composition[129],level[129];} PsBackgroundInfo;
void ps_background_watch(bgtheme_t*,const char* scene);
bool ps_background_context(const bgtheme_t*,PsBackgroundInfo*);
bool ps_background_info(const bgtheme_t*,PsBackgroundInfo*);
void ps_background_sync(bgtheme_t*);
void ps_background_forget(bgtheme_t*);
int ps_background_override(bgtheme_t*,const char* placement,const char* json,char* error,unsigned capacity);
/* Preview-only REPLACEMENT of complete placement.overrides. Runtime API MERGES patches.
   Files remain owned by Workspace; omitted authored fields inherit template defaults. */
int ps_background_authored_properties(bgtheme_t*,const char* placement,const char* json,char* error,unsigned capacity);
int ps_background_reset(bgtheme_t*,const char* placement,char* error,unsigned capacity);
int ps_background_check(int phase,const char* owned_root,char* error,unsigned capacity);
#ifdef __cplusplus
}
#endif
