/*
 * Open Surge Engine
 * background.c - level background/foreground
 * Copyright 2008-2026 Alexandre Martins <alemartf(at)gmail.com>
 * http://opensurge2d.org
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <stdlib.h>
#include <stdbool.h>
#include <math.h>
#include <limits.h>
#include "background.h"
#include "../environment/background_runtime.h"
#include <stdio.h>
#include <string.h>
#include "actor.h"
#include "../core/sprite.h"
#include "../core/color.h"
#include "../core/video.h"
#include "../core/asset.h"
#include "../core/logfile.h"
#include "../core/timer.h"
#include "../core/nanoparser.h"
#include "../util/numeric.h"
#include "../util/rect.h"
#include "../util/util.h"
#include "../util/stringutil.h"

/* FastDraw library */
#if WANT_FASTDRAW
#include "../third_party/fast_draw.h"
#endif

/* forward declarations */
typedef struct bglayer_t bglayer_t;
typedef struct bgbehavior_t bgbehavior_t;
typedef struct bgbehavior_default_t bgbehavior_default_t;
typedef struct bgbehavior_circular_t bgbehavior_circular_t;
typedef struct bgbehavior_linear_t bgbehavior_linear_t;

/* bgtheme struct: represents a .bg file */
struct bgtheme_t {
    bglayer_t** layer; /* array of bglayer_t* */
    int layer_count; /* length of layer[] */
    int background_count; /* number of background layers */
    int foreground_count; /* number of foreground layers */
    char* filepath; /* filepath of the background */
    double animation_time; /* animation time, in seconds */
    bool managed,budget_refused,budget_reported,editor_mode;
#if WANT_FASTDRAW
    FAST_DRAW_CACHE* cache; /* FastDraw cache */
#endif
};

/* bglayer struct: a background (or foreground) layer */
struct bglayer_t {
    spriteinfo_t* data; /* this is not stored in the main hash */
    const animation_t* animation; /* animation 0 of the sprite of the layer */

    v2d_t initial_position; /* initial position */
    v2d_t scroll_speed; /* scroll speed */
    bool repeat_x, repeat_y; /* repeat layer? */
    float zindex; /* 0.0 (far) <= zindex <= 1.0 (near) */

    bgbehavior_t* behavior; /* behavior */
    int group_index; /* for deferred drawing */
    char* managed_id;image_t* atlas;image_t** frames;double* ends;
    int frame_count,stable_order;bool loop;double managed_time,motion_x,motion_y;
    BgProperties properties;
    BgEditorFlags editor_flags;
};
static bglayer_t* bglayer_new(); /* constructor */
static bglayer_t* bglayer_delete(bglayer_t* layer); /* destructor */





/* behaviors of layers */

/* abstract behavior */
struct bgbehavior_t {
    v2d_t offset; /* given in pixels */
    void (*update)(bgbehavior_t*); /* update function */
    bgbehavior_t* (*delete)(bgbehavior_t*); /* destructor */
};
static void bgbehavior_update(bgbehavior_t* behavior); /* update behavior */
static bgbehavior_t* bgbehavior_delete(bgbehavior_t* behavior); /* class destructor */

/* default behavior */
struct bgbehavior_default_t {
    bgbehavior_t base; /* inherits from bgbehavior_t */
};
static bgbehavior_t* bgbehavior_default_new(); /* constructor */
static bgbehavior_t* bgbehavior_default_delete(bgbehavior_t* behavior); /* destructor */
static void bgbehavior_default_update(bgbehavior_t* behavior); /* private method */

/* circular strategy (elliptical trajectory) */
struct bgbehavior_circular_t {
    bgbehavior_t base; /* base class */
    float elapsed_time; /* in seconds */
    v2d_t amplitude; /* in pixels */
    v2d_t angular_speed; /* in radians per second */
    v2d_t initial_phase; /* in radians */
};
static bgbehavior_t* bgbehavior_circular_new(float amplitude_x, float amplitude_y, float angularspeed_x, float angularspeed_y, float initialphase_x, float initialphase_y); /* constructor */
static bgbehavior_t* bgbehavior_circular_delete(bgbehavior_t* behavior); /* destructor */
static void bgbehavior_circular_update(bgbehavior_t* behavior); /* private method */

/* linear strategy */
struct bgbehavior_linear_t {
    bgbehavior_t base; /* base class */
    v2d_t speed; /* in pixels per second */
};
static bgbehavior_t* bgbehavior_linear_new(float speed_x, float speed_y); /* constructor */
static bgbehavior_t* bgbehavior_linear_delete(bgbehavior_t* behavior); /* destructor */
static void bgbehavior_linear_update(bgbehavior_t* behavior); /* private method */




/* internal utilities */

/* preprocessing */
#define IS_FOREGROUND_LAYER(layer)    ((layer)->zindex > 0.5f)
static void sort_layers(bgtheme_t* bgtheme);
static int sort_cmp(const void* a, const void* b);
static void split_layers(bgtheme_t* bgtheme);
static void group_layers(bgtheme_t* bgtheme);

/* rendering */
typedef void (*renderstrategy_t)(const image_t*,v2d_t,v2d_t,color_t,void*);
static const image_t* layer_frame(const bglayer_t* layer,double time){
    if(!layer->managed_id)return animation_image_at_time(layer->animation,time);
    double phase=layer->managed_time,total=layer->ends[layer->frame_count-1];
    if(layer->loop)phase=fmod(phase,total);
    for(int i=0;i<layer->frame_count;i++)if(phase<layer->ends[i])return layer->frames[i];
    return layer->frames[layer->frame_count-1];
}
static void render_layers(bglayer_t* const *layers, int layer_count, v2d_t camera_position, double animation_time, void* data, renderstrategy_t render_image, bgtheme_t* owner);
/* One geometry calculation for rendering, selection and repeated-tile outlines. */
typedef struct BgLayerLayout {
    const image_t* image;
    v2d_t position,scale;
    float width,height;
    int rows,cols;
    bool culled;
} BgLayerLayout;
static bool layer_layout(const bglayer_t*,double time,v2d_t camera,v2d_t view_size,BgLayerLayout*);
static bool editor_any_solo(const bgtheme_t*);
static bool layer_visible(const bglayer_t*,bool editor,bool solo);
static BgEditorRect layout_nearest(const BgLayerLayout*,v2d_t point);
static void render_without_cache(const image_t* image, v2d_t position, v2d_t scale, color_t tint, void* data);
static void render_with_cache(const image_t* image, v2d_t position, v2d_t scale, color_t tint, void* data);

/* .bg files */
static int traverse(const parsetree_statement_t *stmt, void *bgtheme);
static int traverse_layer_attributes(const parsetree_statement_t *stmt, void *bglayer);
static void validate_layer(const bglayer_t* layer);
static void validate_theme(const bgtheme_t* theme);




/* public methods */

/*
 * background_load()
 * Loads a background theme from a .bg file
 */
/* Typed constructor does not invoke nanoparser/sprite parsing. Signed: President. */
static bool managed_props_valid(const BgProperties* p)
{
    if(!p)return false;
    const float values[]={p->position.x,p->position.y,p->origin.x,p->origin.y,p->parallax.x,p->parallax.y,p->velocity.x,p->velocity.y,p->scale.x,p->scale.y,p->tint[0],p->tint[1],p->tint[2],p->opacity};
    for(unsigned i=0;i<sizeof(values)/sizeof(*values);i++)if(!isfinite(values[i]))return false;
    return fabsf(p->position.x)<=1e7f&&fabsf(p->position.y)<=1e7f&&fabsf(p->origin.x)<=4096&&fabsf(p->origin.y)<=4096&&fabsf(p->parallax.x)<=8&&fabsf(p->parallax.y)<=8&&fabsf(p->velocity.x)<=16384&&fabsf(p->velocity.y)<=16384&&p->scale.x>=.03125f&&p->scale.x<=16&&p->scale.y>=.03125f&&p->scale.y<=16&&p->opacity>=0&&p->opacity<=1&&p->tint[0]>=0&&p->tint[0]<=1&&p->tint[1]>=0&&p->tint[1]<=1&&p->tint[2]>=0&&p->tint[2]<=1;
}
static bglayer_t* managed_find(const bgtheme_t* theme,const char* id)
{
    if(!theme||!theme->managed||!id)return NULL;
    for(int i=0;i<theme->layer_count;i++)if(!strcmp(theme->layer[i]->managed_id,id))return theme->layer[i];
    return NULL;
}
bgtheme_t* background_create_managed(const char* fallback,const BgLayerSource* source,int count,char* error,unsigned capacity)
{
    if(error&&capacity)error[0]='\0';const char* why=NULL;unsigned frames=0;uint64_t pixels=0;
    if(!fallback||count<0||count>64||(count&&!source))why="Invalid background descriptors";
    for(int i=0;!why&&i<count;i++){
        const BgLayerSource* s=&source[i];
        if(!s->id||!*s->id||strlen(s->id)>128||!s->atlas||!s->frames||s->count<1||s->count>256||!managed_props_valid(&s->properties)){why="Invalid background layer";break;}
        for(int j=0;j<i;j++)if(!strcmp(source[j].id,s->id)||source[j].atlas==s->atlas){why="Duplicate layer identity/owned atlas";break;}
        frames+=s->count;pixels+=(uint64_t)image_width(s->atlas)*image_height(s->atlas);
        if(frames>2048||pixels>32*1024*1024){why="Background frame/image residency budget exceeded";break;}
        double total=0;for(int j=0;!why&&j<s->count;j++){
            const BgFrame* f=&s->frames[j];
            if(f->x<0||f->y<0||f->width<1||f->height<1||(int64_t)f->x+f->width>image_width(s->atlas)||(int64_t)f->y+f->height>image_height(s->atlas)||f->width!=s->frames[0].width||f->height!=s->frames[0].height||!isfinite(f->seconds)||f->seconds<=0||f->seconds>60)why="Invalid animation region/timing";
            total+=f->seconds;
        }
        if(total>3600||(s->properties.repeat_x&&s->frames[0].width*s->properties.scale.x<1)||(s->properties.repeat_y&&s->frames[0].height*s->properties.scale.y<1))why="Invalid repeat dimensions/animation length";
    }
    if(why){if(error&&capacity)snprintf(error,capacity,"%s",why);return NULL;}
    bgtheme_t* theme=mallocx(sizeof *theme);memset(theme,0,sizeof *theme);theme->filepath=str_dup(fallback);theme->managed=true;theme->layer_count=count;
#if WANT_FASTDRAW
    theme->cache=fd_create_cache(0,true,false);
#endif
    if(count)theme->layer=mallocx(count*sizeof *theme->layer);
    for(int i=0;i<count;i++){
        const BgLayerSource* s=&source[i];bglayer_t* l=bglayer_new();theme->layer[i]=l;
        l->managed_id=str_dup(s->id);l->atlas=s->atlas;l->frame_count=s->count;l->loop=s->loop;l->stable_order=i;l->properties=s->properties;
        l->frames=mallocx(s->count*sizeof *l->frames);l->ends=mallocx(s->count*sizeof *l->ends);double total=0;
        for(int j=0;j<s->count;j++){const BgFrame* f=&s->frames[j];l->frames[j]=image_create_shared(s->atlas,f->x,f->y,f->width,f->height);l->ends[j]=(total+=f->seconds);}
        l->zindex=(l->properties.foreground?.75f:.25f)+.24f*i/(count+1);
    }
    if(count){sort_layers(theme);split_layers(theme);group_layers(theme);}return theme;
}
bool background_is_managed(const bgtheme_t* theme){return theme&&theme->managed;}
unsigned long long background_resident_pixels(const bgtheme_t* theme){
    if(!theme)return 0;unsigned long long pixels=0;
    for(int i=0;i<theme->layer_count;++i){const bglayer_t* layer=theme->layer[i];const image_t* image=layer->atlas?layer->atlas:spriteinfo_get_animation_frame(layer->data,0);const image_t* parent=image_parent(image);if(parent)image=parent;bool counted=false;
        for(int j=0;j<i;++j){const bglayer_t* previous=theme->layer[j];const image_t* other=previous->atlas?previous->atlas:spriteinfo_get_animation_frame(previous->data,0);parent=image_parent(other);if(parent)other=parent;if(other==image){counted=true;break;}}
        if(!counted)pixels+=(unsigned long long)image_width(image)*image_height(image);
    }return pixels;
}

bool background_managed_swap(bgtheme_t* live,bgtheme_t* staged){
    if(!live||!staged||live==staged||!staged->managed||al_is_bitmap_drawing_held())return false;
    bgtheme_t previous=*live;*live=*staged;*staged=previous;return true;
}
bool background_managed_copy_phase(bgtheme_t* destination,const bgtheme_t* source,const char* id){
    bglayer_t* a=managed_find(destination,id);bglayer_t* b=managed_find(source,id);if(!a||!b)return false;
    a->managed_time=b->managed_time;a->motion_x=b->motion_x;a->motion_y=b->motion_y;return true;
}

bool background_managed_validate(const bgtheme_t* theme,const char* id,const BgProperties* p)
{
    bglayer_t* l=managed_find(theme,id);return l&&managed_props_valid(p)&&(!p->repeat_x||image_width(l->frames[0])*p->scale.x>=1)&&(!p->repeat_y||image_height(l->frames[0])*p->scale.y>=1);
}
bool background_managed_apply(bgtheme_t* theme,const char* id,const BgProperties* p)
{
    if(!background_managed_validate(theme,id,p))return false;bglayer_t* l=managed_find(theme,id);
    l->properties=*p;l->zindex=(p->foreground?.75f:.25f)+.24f*l->stable_order/(theme->layer_count+1);sort_layers(theme);split_layers(theme);group_layers(theme);return true;
}
bool background_managed_probe(const bgtheme_t* theme,const char* id,BgProperties* p,double* time,v2d_t* motion)
{
    bglayer_t* l=managed_find(theme,id);if(!l)return false;if(p)*p=l->properties;if(time)*time=l->managed_time;if(motion)*motion=v2d_new(l->motion_x,l->motion_y);return true;
}
bool background_managed_reset(bgtheme_t* theme,const char* id){bglayer_t* l=managed_find(theme,id);if(!l)return false;l->managed_time=l->motion_x=l->motion_y=0;return true;}
bool background_managed_advance(bgtheme_t* theme,double delta)
{
    if(!background_is_managed(theme)||!isfinite(delta)||delta<0||delta>1e9)return false;
    for(int i=0;i<theme->layer_count;i++)if(!isfinite(theme->layer[i]->managed_time+delta))return false;
    if(!theme->budget_refused)theme->budget_reported=false;theme->budget_refused=false;
    for(int i=0;i<theme->layer_count;i++){bglayer_t* l=theme->layer[i];l->managed_time+=delta;l->motion_x+=l->properties.velocity.x*delta;l->motion_y+=l->properties.velocity.y*delta;if(l->properties.repeat_x)l->motion_x=fmod(l->motion_x,image_width(l->frames[0])*l->properties.scale.x);if(l->properties.repeat_y)l->motion_y=fmod(l->motion_y,image_height(l->frames[0])*l->properties.scale.y);}
    return true;
}
bool background_managed_budget_refused(const bgtheme_t* theme){return theme&&theme->budget_refused;}
void background_editor_mode(bgtheme_t* theme,bool enabled){if(theme)theme->editor_mode=enabled;}
bool background_editor_get_flags(const bgtheme_t* theme,const char* id,BgEditorFlags* out){
    const bglayer_t* layer=managed_find(theme,id);if(!layer||!out)return false;*out=layer->editor_flags;return true;
}
bool background_editor_set_flags(bgtheme_t* theme,const char* id,const BgEditorFlags* flags){
    bglayer_t* layer=managed_find(theme,id);if(!layer||!flags)return false;layer->editor_flags=*flags;return true;
}
void background_editor_clear_flags(bgtheme_t* theme){
    if(theme)for(int i=0;i<theme->layer_count;i++)theme->layer[i]->editor_flags=(BgEditorFlags){0};
}
void background_editor_copy_flags(bgtheme_t* destination,const bgtheme_t* source){
    if(!destination||destination==source)return;
    for(int i=0;i<destination->layer_count;i++){
        bglayer_t* layer=destination->layer[i];const bglayer_t* prior=managed_find(source,layer->managed_id);
        layer->editor_flags=prior?prior->editor_flags:(BgEditorFlags){0};
    }
}
bool background_editor_rect(const bgtheme_t* theme,const char* id,v2d_t camera,v2d_t size,v2d_t near_point,BgEditorRect* out){
    const bglayer_t* layer=managed_find(theme,id);BgLayerLayout layout;
    if(!out||!layer||!isfinite(near_point.x)||!isfinite(near_point.y)||!layer_layout(layer,theme->animation_time,camera,size,&layout))return false;
    *out=layout_nearest(&layout,near_point);return true;
}
bool background_editor_pick(const bgtheme_t* theme,v2d_t camera,v2d_t size,v2d_t point,char* id,unsigned capacity){
    if(id&&capacity)id[0]='\0';
    if(!theme||!theme->managed||!id||!capacity||!isfinite(point.x)||!isfinite(point.y)||point.x<0||point.y<0||point.x>=size.x||point.y>=size.y)return false;
    const bglayer_t* picked=NULL;const bool solo=editor_any_solo(theme);unsigned budget=16384;
    for(int i=0;i<theme->layer_count;i++){
        if(i==theme->background_count)budget=16384; /* Each rendered pass owns its existing budget. */
        const bglayer_t* layer=theme->layer[i];BgLayerLayout layout;
        if(!layer_visible(layer,true,solo)||!layer_layout(layer,theme->animation_time,camera,size,&layout)||layout.culled)continue;
        double cost=(double)layout.rows*layout.cols;if(cost>budget)continue;budget-=(unsigned)cost;
        if(layer->editor_flags.locked)continue;
        BgEditorRect tile=layout_nearest(&layout,point);
        rect_t clip=rect_new(tile.x,tile.y,tile.width,tile.height),screen=rect_new(0,0,size.x,size.y);
        if(rect_overlaps(clip,screen)&&point.x>=tile.x&&point.x<tile.x+tile.width&&point.y>=tile.y&&point.y<tile.y+tile.height)picked=layer;
    }
    if(!picked||strlen(picked->managed_id)>=capacity)return false;
    memcpy(id,picked->managed_id,strlen(picked->managed_id)+1);return true;
}

bgtheme_t* background_load(const char* filepath)
{
    bgtheme_t* bgtheme;
    parsetree_program_t* tree;
    const char* fullpath;

    logfile_message("Loading background \"%s\"...", filepath);
    fullpath = asset_path(filepath);

    /* create the struct */
    bgtheme = mallocx(sizeof *bgtheme);
    bgtheme->filepath = str_dup(filepath);
    bgtheme->layer = NULL;
    bgtheme->layer_count = 0;
    bgtheme->background_count = 0;
    bgtheme->foreground_count = 0;
    bgtheme->animation_time = 0.0;
    bgtheme->managed=bgtheme->budget_refused=bgtheme->budget_reported=bgtheme->editor_mode=false;
#if WANT_FASTDRAW
    bgtheme->cache = fd_create_cache(0, true, false);
#endif

    /* read the .bg file */
    tree = nanoparser_construct_tree(fullpath);
    nanoparser_traverse_program_ex(tree, (void*)bgtheme, traverse);
    tree = nanoparser_deconstruct_tree(tree);
    validate_theme(bgtheme);

    /* prepare for rendering */
    sort_layers(bgtheme);
    split_layers(bgtheme);
    group_layers(bgtheme);

    /* done! */
    return bgtheme;
}

/*
 * background_unload()
 * Unloads a background theme
 */
bgtheme_t* background_unload(bgtheme_t* bgtheme)
{
    ps_background_forget(bgtheme);
    logfile_message("Will unload background \"%s\"...", bgtheme->filepath);

    if(bgtheme->layer != NULL) {
        for(int i = 0; i < bgtheme->layer_count; i++)
            bgtheme->layer[i] = bglayer_delete(bgtheme->layer[i]);

        free(bgtheme->layer);
    }

#if WANT_FASTDRAW
    if(bgtheme->cache != NULL)
        fd_destroy_cache(bgtheme->cache);
#endif

    free(bgtheme->filepath);
    free(bgtheme);
    return NULL;
}

/*
 * background_update()
 * Updates the background
 */
void background_update(bgtheme_t* bgtheme)
{
    if(bgtheme->managed){ps_background_sync(bgtheme);return;}
    /* update layers */
    for(int i = 0; i < bgtheme->layer_count; i++) {
        const bglayer_t* layer = bgtheme->layer[i];
        bgbehavior_update(layer->behavior);
    }

    /* update animation time */
    bgtheme->animation_time += timer_get_delta();
}

/*
 * background_render_bg()
 * Renders the background
 */
void background_render_bg(bgtheme_t* bgtheme, v2d_t camera_position)
{
    if(bgtheme->layer_count==0)return;
    bglayer_t** layers = bgtheme->layer;
    int layer_count = bgtheme->background_count;
    double animation_time = bgtheme->animation_time;

#if WANT_FASTDRAW
    if(bgtheme->cache != NULL) {
        render_layers(layers, layer_count, camera_position, animation_time, bgtheme->cache, render_with_cache, bgtheme);
        fd_flush_cache(bgtheme->cache); /* invokes al_draw_indexed_prim() and clears the cached vertices */
    }

    /*

    there is overhead (CPU) when invoking al_draw_prim() and variants
    this is meant for GPU optimization

    [1] https://www.allegro.cc/forums/thread/613609
    [2] https://www.allegro.cc/forums/thread/614949

    */
#else
    image_hold_drawing(true);
    render_layers(layers, layer_count, camera_position, animation_time, NULL, render_without_cache, bgtheme);
    image_hold_drawing(false);

    (void)render_with_cache;
#endif
}

/*
 * background_render_fg()
 * Renders the foreground
 */
void background_render_fg(bgtheme_t* bgtheme, v2d_t camera_position)
{
    if(bgtheme->layer_count==0)return;
    bglayer_t** layers = bgtheme->layer + bgtheme->background_count;
    int layer_count = bgtheme->foreground_count;
    double animation_time = bgtheme->animation_time;

    /* foregrounds typically have few layers (if any) */
    if(layer_count > 0) {
        image_hold_drawing(true);
        render_layers(layers, layer_count, camera_position, animation_time, NULL, render_without_cache, bgtheme);
        image_hold_drawing(false);
    }
}

/*
 * background_filepath()
 * Returns the filepath of the background
 */
const char* background_filepath(const bgtheme_t* bgtheme)
{
    return bgtheme->filepath;
}

/*
 * background_number_of_bg_layers()
 * Number of background layers
 */
int background_number_of_bg_layers(const bgtheme_t* bgtheme)
{
    return bgtheme->background_count;
}

/*
 * background_number_of_fg_layers()
 * Number of foreground layers
 */
int background_number_of_fg_layers(const bgtheme_t* bgtheme)
{
    return bgtheme->foreground_count;
}



/* private methods */



/* create a new layer */
bglayer_t* bglayer_new()
{
    bglayer_t* layer = mallocx(sizeof *layer);

    layer->data = NULL;
    layer->animation = NULL;
    layer->initial_position = v2d_new(0.0f, 0.0f);
    layer->scroll_speed = v2d_new(0.0f, 0.0f);
    layer->repeat_x = false;
    layer->repeat_y = false;
    layer->zindex = 0.0f;
    layer->behavior = bgbehavior_default_new(layer);
    layer->group_index = 0;
    layer->managed_id=NULL;layer->atlas=NULL;layer->frames=NULL;layer->ends=NULL;
    layer->frame_count=layer->stable_order=0;layer->loop=false;layer->managed_time=layer->motion_x=layer->motion_y=0;
    layer->properties=(BgProperties){.scale={1,1},.tint={1,1,1},.opacity=1,.visible=true};
    layer->editor_flags=(BgEditorFlags){0};

    return layer;
}

/* destroy a layer */
bglayer_t* bglayer_delete(bglayer_t* layer)
{
    if(layer->data != NULL)
        spriteinfo_destroy(layer->data);

    if(layer->frames){for(int i=0;i<layer->frame_count;i++)image_destroy(layer->frames[i]);free(layer->frames);}
    if(layer->atlas)image_destroy(layer->atlas);
    free(layer->managed_id);free(layer->ends);
    layer->behavior = bgbehavior_delete(layer->behavior);

    free(layer);
    return NULL;
}







/* behaviors */

bgbehavior_t* bgbehavior_delete(bgbehavior_t* behavior)
{
    return behavior->delete(behavior);
}

void bgbehavior_update(bgbehavior_t* behavior)
{
    behavior->update(behavior);
}


/* default behavior */

bgbehavior_t* bgbehavior_default_new()
{
    bgbehavior_default_t* me = mallocx(sizeof *me);
    bgbehavior_t* base = (bgbehavior_t*)me;

    base->offset = v2d_new(0.0f, 0.0f);
    base->update = bgbehavior_default_update;
    base->delete = bgbehavior_default_delete;

    return base;
}

bgbehavior_t* bgbehavior_default_delete(bgbehavior_t* behavior)
{
    free(behavior);
    return NULL;
}

void bgbehavior_default_update(bgbehavior_t* behavior)
{
    /* do nothing */
    (void)behavior;
}



/* circular behavior */

bgbehavior_t* bgbehavior_circular_new(float amplitude_x, float amplitude_y, float angularspeed_x, float angularspeed_y, float initialphase_x, float initialphase_y)
{
    bgbehavior_circular_t* me = mallocx(sizeof *me);
    bgbehavior_t* base = (bgbehavior_t*)me;

    base->offset = v2d_new(0.0f, 0.0f);
    base->update = bgbehavior_circular_update;
    base->delete = bgbehavior_circular_delete;

    me->elapsed_time = 0.0f;
    me->amplitude = v2d_new(amplitude_x, amplitude_y);
    me->angular_speed = v2d_multiply(v2d_new(angularspeed_x, angularspeed_y), TWO_PI);
    me->initial_phase = v2d_multiply(v2d_new(initialphase_x, initialphase_y), DEG2RAD);

    return base;
}

bgbehavior_t* bgbehavior_circular_delete(bgbehavior_t* behavior)
{
    free(behavior);
    return NULL;
}

void bgbehavior_circular_update(bgbehavior_t* behavior)
{
    bgbehavior_circular_t* me = (bgbehavior_circular_t*)behavior;
    float dt = timer_get_smooth_delta();
    float t, s, c;

    t = (me->elapsed_time += dt);
    s = sinf(me->angular_speed.y * t + me->initial_phase.y);
    c = cosf(me->angular_speed.x * t + me->initial_phase.x);

    /* elliptical trajectory */
    behavior->offset.x += me->amplitude.x * (me->angular_speed.x * c) * dt;
    behavior->offset.y += me->amplitude.y * (me->angular_speed.y * s) * dt;
}



/* linear behavior */

bgbehavior_t* bgbehavior_linear_new(float speed_x, float speed_y)
{
    bgbehavior_linear_t* me = mallocx(sizeof *me);
    bgbehavior_t* base = (bgbehavior_t*)me;

    base->offset = v2d_new(0.0f, 0.0f);
    base->update = bgbehavior_linear_update;
    base->delete = bgbehavior_linear_delete;

    me->speed = v2d_new(speed_x, speed_y);

    return base;
}

bgbehavior_t* bgbehavior_linear_delete(bgbehavior_t* behavior)
{
    free(behavior);
    return NULL;
}

void bgbehavior_linear_update(bgbehavior_t* behavior)
{
    bgbehavior_linear_t* me = (bgbehavior_linear_t*)behavior;
    float dt = timer_get_smooth_delta();

    /* linear movement */
    behavior->offset.x += me->speed.x * dt;
    behavior->offset.y += me->speed.y * dt;
}







/* rendering */

/* render layers of the background or of the foreground */
/* Geometry remains axis-aligned with positive scale. Legacy .bg positioning is unchanged. */
static bool layer_layout(const bglayer_t* layer,double time,v2d_t camera,v2d_t size,BgLayerLayout* out)
{
    if(!layer||!out||!isfinite(camera.x)||!isfinite(camera.y)||!isfinite(size.x)||!isfinite(size.y)||size.x<=0||size.y<=0)return false;
    BgLayerLayout result={0};result.image=layer_frame(layer,time);
    result.scale=layer->managed_id?layer->properties.scale:v2d_new(1,1);
    result.width=image_width(result.image)*result.scale.x;result.height=image_height(result.image)*result.scale.y;
    if(!isfinite(result.width)||!isfinite(result.height)||result.width<=0||result.height<=0)return false;
    v2d_t topleft=v2d_subtract(camera,v2d_multiply(size,.5f));
    result.position=v2d_add(layer->initial_position,v2d_add(layer->behavior->offset,v2d_compmult(layer->scroll_speed,topleft)));
    bool repeat_x=layer->repeat_x,repeat_y=layer->repeat_y;
    if(layer->managed_id){const BgProperties* p=&layer->properties;
        result.position=v2d_new(p->position.x-p->origin.x*result.scale.x+layer->motion_x-p->parallax.x*topleft.x,p->position.y-p->origin.y*result.scale.y+layer->motion_y-p->parallax.y*topleft.y);
        repeat_x=p->repeat_x;repeat_y=p->repeat_y;
        result.culled=(!repeat_x&&(result.position.x+result.width<0||result.position.x>size.x))||(!repeat_y&&(result.position.y+result.height<0||result.position.y>size.y));
    }
    if(!isfinite(result.position.x)||!isfinite(result.position.y))return false;
    result.position.x=floorf(.5+result.position.x);result.position.y=floorf(.5+result.position.y);
    result.cols=result.rows=1;
    if(repeat_x){double count=3+(double)size.x/result.width;if(count>INT_MAX)return false;result.position.x=fmodf(result.position.x,result.width)-result.width;result.cols=3+(int)(size.x/result.width);}
    if(repeat_y){double count=3+(double)size.y/result.height;if(count>INT_MAX)return false;result.position.y=fmodf(result.position.y,result.height)-result.height;result.rows=3+(int)(size.y/result.height);}
    *out=result;return true;
}
static bool editor_any_solo(const bgtheme_t* theme){
    if(theme)for(int i=0;i<theme->layer_count;i++)if(theme->layer[i]->editor_flags.solo)return true;
    return false;
}
static bool layer_visible(const bglayer_t* layer,bool editor,bool solo){
    if(layer->managed_id&&(!layer->properties.visible||layer->properties.opacity==0))return false;
    return !editor||(!layer->editor_flags.hidden&&(!solo||layer->editor_flags.solo));
}
static BgEditorRect layout_nearest(const BgLayerLayout* layout,v2d_t point){
    double x=floor(((double)point.x-layout->position.x)/layout->width),y=floor(((double)point.y-layout->position.y)/layout->height);
    int column=x<0?0:x>=layout->cols?layout->cols-1:(int)x,row=y<0?0:y>=layout->rows?layout->rows-1:(int)y;
    return (BgEditorRect){layout->position.x+column*layout->width,layout->position.y+row*layout->height,layout->width,layout->height};
}
void render_layers(bglayer_t* const *layers, int layer_count, v2d_t camera_position, double animation_time, void* data, renderstrategy_t render_image, bgtheme_t* owner)
{
    unsigned draw_budget=16384;
    v2d_t screen_size=video_get_screen_size();
    rect_t screen_rect=rect_new(0,0,screen_size.x,screen_size.y);
    bool solo=owner->editor_mode&&editor_any_solo(owner);
    for(int i=0;i<layer_count;i++){
        const bglayer_t* layer=layers[i];BgLayerLayout layout;
        if(!layer_visible(layer,owner->editor_mode,solo)||!layer_layout(layer,animation_time,camera_position,screen_size,&layout)||layout.culled)continue;
        color_t tint=color_rgb(255,255,255);
        if(layer->managed_id){const BgProperties* p=&layer->properties;tint._color=al_map_rgba_f(p->tint[0]*p->opacity,p->tint[1]*p->opacity,p->tint[2]*p->opacity,p->opacity);
            double cost=(double)layout.rows*layout.cols;if(cost>draw_budget){owner->budget_refused=true;if(!owner->budget_reported){logfile_message("Background repeat pass exceeds16384-quads: %s",layer->managed_id);owner->budget_reported=true;}continue;}draw_budget-=(unsigned)cost;
        }
        for(int y=0;y<layout.rows;y++)for(int x=0;x<layout.cols;x++){
            v2d_t position=v2d_new(layout.position.x+x*layout.width,layout.position.y+y*layout.height);
            rect_t image_rect=rect_new(position.x,position.y,layout.width,layout.height);
            if(rect_overlaps(image_rect,screen_rect))render_image(layout.image,position,layout.scale,tint,data);
        }
    }
}
/* render an image */
void render_without_cache(const image_t* image, v2d_t position, v2d_t scale, color_t tint, void* data)
{
    al_draw_tinted_scaled_bitmap(IMAGE2BITMAP(image),tint._color,0,0,image_width(image),image_height(image),position.x,position.y,image_width(image)*scale.x,image_height(image)*scale.y,0);
    (void)data;
}

/* render an image with FastDraw */
void render_with_cache(const image_t* image, v2d_t position, v2d_t scale, color_t tint, void* data)
{
#if WANT_FASTDRAW
    FAST_DRAW_CACHE* cache = (FAST_DRAW_CACHE*)data;
    fd_draw_tinted_scaled_bitmap(cache,IMAGE2BITMAP(image),tint._color,0,0,image_width(image),image_height(image),position.x,position.y,image_width(image)*scale.x,image_height(image)*scale.y);
#else
    (void)image;
    (void)position;
    (void)scale;
    (void)tint;
    (void)data;
#endif
}





/* preprocessing */

/* sort layers by their z-index */
void sort_layers(bgtheme_t* bgtheme)
{
    /* merge_sort is a stable sorting algorithm. stdlib's qsort may not be. */
    merge_sort(bgtheme->layer, bgtheme->layer_count, sizeof *(bgtheme->layer), sort_cmp);
}

/* comparison function */
int sort_cmp(const void* a, const void* b)
{
    const bglayer_t* i = *((const bglayer_t**)a);
    const bglayer_t* j = *((const bglayer_t**)b);

    if(nearly_equal(i->zindex, j->zindex))
        return 0;

    return (i->zindex > j->zindex) - (i->zindex < j->zindex);
}

/* split background & foreground layers */
void split_layers(bgtheme_t* bgtheme)
{
    /*
     * bgtheme->layer[] is partitioned into background and foreground layers:
     *
     * layer[0 .. background_count-1] are the background layers
     * layer[background_count .. layer_count-1] are the foreground layers
     */

    bgtheme->foreground_count = 0;

    for(int i = bgtheme->layer_count - 1; i >= 0; i--) {
        if(IS_FOREGROUND_LAYER(bgtheme->layer[i]))
            bgtheme->foreground_count++;
        else
            break; /* the array is assumed to be sorted by z-index */
    }

    bgtheme->background_count = bgtheme->layer_count - bgtheme->foreground_count;
}

/* group layers for deferred drawing */
void group_layers(bgtheme_t* bgtheme)
{
    #define layer_image(layer) layer_frame((layer), 0)
    bglayer_t** layer = bgtheme->layer;

    /*
     * We use the technique explained at renderqueue.c for deferred drawing:
     * group_index is a piecewise monotonic decrease sequence: each piece
     * identifies a group of layers. Layers are grouped if they share a parent
     * bitmap. Grouped layers can be rendered efficiently via deferred drawing.
     */

    /* initialize indices */
    for(int i = 0; i < bgtheme->layer_count; i++)
        layer[i]->group_index = 1;

    /* group foreground layers */
    for(int i = bgtheme->layer_count - 2; i >= bgtheme->background_count; i--) {
        const image_t* a = layer_image(layer[i]);
        const image_t* b = layer_image(layer[i+1]);

        if(image_texture(a) == image_texture(b))
            layer[i]->group_index = 1 + layer[i+1]->group_index;
    }

    /* group background layers */
    for(int i = bgtheme->background_count - 2; i >= 0; i--) {
        const image_t* a = layer_image(layer[i]);
        const image_t* b = layer_image(layer[i+1]);

        if(image_texture(a) == image_texture(b))
            layer[i]->group_index = 1 + layer[i+1]->group_index;
    }

    /* warn if unoptimized */
    if(bgtheme->background_count > 0 && layer[0]->group_index < bgtheme->background_count)
        logfile_message("BACKGROUND: unoptimized multi-atlas background \"%s\"", bgtheme->filepath);

    #undef layer_image
}






/* .bg files */

/* traverse a .bg file */
int traverse(const parsetree_statement_t *stmt, void *bgtheme)
{
    const char *identifier;
    const parsetree_parameter_t *param_list;
    const parsetree_parameter_t *p1;
    bglayer_t *layer;
    bgtheme_t *theme = (bgtheme_t*)bgtheme;

    identifier = nanoparser_get_identifier(stmt);
    param_list = nanoparser_get_parameter_list(stmt);

    if(str_icmp(identifier, "background") == 0) {
        p1 = nanoparser_get_nth_parameter(param_list, 1);

        nanoparser_expect_program(p1, "Can't read background layer: missing attributes");

        layer = bglayer_new();
        theme->layer = reallocx(theme->layer, (++(theme->layer_count)) * sizeof(*(theme->layer)));
        theme->layer[theme->layer_count - 1] = layer;

        nanoparser_traverse_program_ex(nanoparser_get_program(p1), layer, traverse_layer_attributes);
        validate_layer(layer);
    }
    else
        fatal_error("Can't read background layer. Unknown identifier: '%s'", identifier);

    return 0;
}

/* traverse a layer declaration of a .bg file */
int traverse_layer_attributes(const parsetree_statement_t *stmt, void *bglayer)
{
    const char *identifier;
    const parsetree_parameter_t *param_list;
    const parsetree_parameter_t *p1, *p2, *p3, *p4, *p5, *p6, *p7;
    bglayer_t *layer = (bglayer_t*)bglayer;

    identifier = nanoparser_get_identifier(stmt);
    param_list = nanoparser_get_parameter_list(stmt);

    if(str_icmp(identifier, "initial_position") == 0) {
        p1 = nanoparser_get_nth_parameter(param_list, 1);
        p2 = nanoparser_get_nth_parameter(param_list, 2);

        nanoparser_expect_string(p1, "initial_position must be a pair of numbers");
        nanoparser_expect_string(p2, "initial_position must be a pair of numbers");

        layer->initial_position.x = atof(nanoparser_get_string(p1));
        layer->initial_position.y = atof(nanoparser_get_string(p2));
    }
    else if(str_icmp(identifier, "scroll_speed") == 0) {
        p1 = nanoparser_get_nth_parameter(param_list, 1);
        p2 = nanoparser_get_nth_parameter(param_list, 2);

        nanoparser_expect_string(p1, "scroll_speed must be a pair of numbers");
        nanoparser_expect_string(p2, "scroll_speed must be a pair of numbers");

        layer->scroll_speed.x = atof(nanoparser_get_string(p1));
        layer->scroll_speed.y = atof(nanoparser_get_string(p2));
    }
    else if(str_icmp(identifier, "behavior") == 0) {
        p1 = nanoparser_get_nth_parameter(param_list, 1);
        p2 = nanoparser_get_nth_parameter(param_list, 2);
        p3 = nanoparser_get_nth_parameter(param_list, 3);
        p4 = nanoparser_get_nth_parameter(param_list, 4);
        p5 = nanoparser_get_nth_parameter(param_list, 5);
        p6 = nanoparser_get_nth_parameter(param_list, 6);
        p7 = nanoparser_get_nth_parameter(param_list, 7);

        nanoparser_expect_string(p1, "Background behavior must be a string");

        if(str_icmp(nanoparser_get_string(p1), "DEFAULT") == 0) {
            bgbehavior_delete(layer->behavior);
            layer->behavior = bgbehavior_default_new();
        }
        else if(str_icmp(nanoparser_get_string(p1), "LINEAR") == 0) {
            nanoparser_expect_string(p2, "Linear background behavior expects a pair of numbers");
            nanoparser_expect_string(p3, "Linear background behavior expects a pair of numbers");

            bgbehavior_delete(layer->behavior);
            layer->behavior = bgbehavior_linear_new(
                atof(nanoparser_get_string(p2)), /* speed in pixels per second */
                atof(nanoparser_get_string(p3))
            );
        }
        else if(str_icmp(nanoparser_get_string(p1), "CIRCULAR") == 0) {
            nanoparser_expect_string(p2, "Circular background behavior expects at least four numbers");
            nanoparser_expect_string(p3, "Circular background behavior expects at least four numbers");
            nanoparser_expect_string(p4, "Circular background behavior expects at least four numbers");
            nanoparser_expect_string(p5, "Circular background behavior expects at least four numbers");

            bgbehavior_delete(layer->behavior);
            layer->behavior = bgbehavior_circular_new(
                atof(nanoparser_get_string(p2)), /* amplitude in pixels */
                atof(nanoparser_get_string(p3)),
                atof(nanoparser_get_string(p4)), /* angular speed in cycles per second */
                atof(nanoparser_get_string(p5)),
                atof(nanoparser_get_string(p6)), /* initial phase in degrees */
                atof(nanoparser_get_string(p7))
            );
        }
        else
            fatal_error("Unknown background behavior: '%s'", nanoparser_get_string(p1));
    }
    else if(str_icmp(identifier, "repeat_x") == 0) {
        p1 = nanoparser_get_nth_parameter(param_list, 1);
        nanoparser_expect_string(p1, "repeat_x expects a boolean value");
        layer->repeat_x = atob(nanoparser_get_string(p1));
    }
    else if(str_icmp(identifier, "repeat_y") == 0) {
        p1 = nanoparser_get_nth_parameter(param_list, 1);
        nanoparser_expect_string(p1, "repeat_y expects a boolean value");
        layer->repeat_y = atob(nanoparser_get_string(p1));
    }
    else if(str_icmp(identifier, "zindex") == 0) {
        p1 = nanoparser_get_nth_parameter(param_list, 1);
        nanoparser_expect_string(p1, "Can't read background attributes: zindex expects a number between 0.0 (far) and 1.0 (near)");
        layer->zindex = clip01(atof(nanoparser_get_string(p1)));
    }
    else if(str_icmp(identifier, "sprite") == 0) {
        p1 = nanoparser_get_nth_parameter(param_list, 1);
        nanoparser_expect_program(p1, "Can't read background attributes: sprite block expected");

        if(layer->data != NULL)
            spriteinfo_destroy(layer->data);
        layer->data = spriteinfo_create(nanoparser_get_program(p1));
        layer->animation = spriteinfo_get_animation(layer->data, 0);
    }
    else
        fatal_error("Can't read background attributes. Unknown identifier: '%s'", identifier);

    return 0;
}

/* validate a layer */
void validate_layer(const bglayer_t* layer)
{
    if(layer->data == NULL || layer->animation == NULL)
        fatal_error("Can't read background layer: no sprite data given");
}

/* validate a background theme */
void validate_theme(const bgtheme_t* theme)
{
    if(theme->layer == NULL || theme->layer_count == 0)
        fatal_error("Invalid background: no layers were specified in \"%s\"", theme->filepath);
}