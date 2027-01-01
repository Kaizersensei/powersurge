/*
 * Open Surge Engine
 * brick.c - brick module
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

#include <stdio.h>
#include <math.h>
#include <float.h>
#include <string.h>
#include "brick.h"
#include "../environment/canvas_effect.h"
#include "../vector_terrain/scene.h"
#include "player.h"
#include "actor.h"
#include "sfx.h"
#include "legacy/item.h"
#include "legacy/enemy.h"
#include "../core/global.h"
#include "../core/video.h"
#include "../core/image.h"
#include "../core/shader.h"
#include "../core/owned_png.h"
#include "../core/logfile.h"
#include "../core/asset.h"
#include "../core/asset_index.h"
#include "../core/timer.h"
#include "../core/audio.h"
#include "../core/sprite.h"
#include "../core/animation.h"
#include "../core/nanoparser.h"
#include "../util/numeric.h"
#include "../util/util.h"
#include "../util/stringutil.h"
#include "../physics/collisionmask.h"
#include "../physics/obstacle.h"
#include "../physics/physicsactor.h"
#include "../scenes/level.h"

/* constants */
#define BRKDATA_MAX             16384 /* up to BRKDATA_MAX bricks per theme are supported */
#define BRICK_MAXVALUES         1
#define BRICKBEHAVIOR_MAXARGS   5

/* types */
typedef enum brickstate_t brickstate_t;
typedef struct brickdata_t brickdata_t;
typedef struct maskdetails_t maskdetails_t;

/* brick state */
enum brickstate_t {
    BRS_IDLE,           /* the brick is alive, idle */
    BRS_DEAD,           /* must be removed from the level */
    BRS_ACTIVE,         /* generic action */
};

/* brick theme: meta data of bricks */
struct brickdata_t {
    int id; /* brick ID */
    brickrole_t role;
    int palette_order;
    char shape_group[65];
    char category[65], definition[129];
    spriteinfo_t *data; /* this is not stored in the main hash */
    const image_t *image; /* pointer to a brick image in the animation */
    image_t *decoration_image; /* owned static image for folder decorations */
    image_t *decoration_thumb;
    char *decoration_path;
    bool decoration_available;
    int image_width, image_height; /* cached image size */
    char* maskfile; /* collision mask file (may be NULL) */
    collisionmask_t *mask;
    collisionmask_t *surface_mask; /* collision mask (may be NULL) */
    image_t* maskimg; /* mask image for rendering (may be NULL) */
    float zindex; /* 0.0 (background) <= z-index <= 1.0 (foreground) */
    bricktype_t type;
    brickbehavior_t behavior;
    float behavior_arg[BRICKBEHAVIOR_MAXARGS];
};

/* brick instances */
struct brick_t { /* a real, concrete brick */
    const brickdata_t *brick_ref; /* brick metadata */
    uint64_t placement_id;
    double brightness, opacity;
    int z_override;
    int depth_step;
    char texture_id[65];
    image_t* surface_image;
    uint64_t surface_revision;
    int x, y; /* current position */
    int sx, sy; /* spawn point */
    brickstate_t state; /* brick state: BRS_* */
    float value[BRICK_MAXVALUES]; /* alterable values */
    bricklayer_t layer; /* loop system: BRL_* */
    brickflip_t flip; /* flip bitwise flags */
    obstacle_t* obstacle; /* used by the physics system */
    const image_t *image; /* pointer to the current brick image in the animation */
};

/* collision mask (parsed data) */
struct maskdetails_t {
    const char *source_file;
    int x, y, w, h;
};

/* private stuff */
static void animate_brick(brick_t *brk);
static brickdata_t *brickdata_get(int id);
static brickdata_t* brickdata_new(int brick_id);
static brickdata_t* brickdata_delete(brickdata_t *obj);
static void validate_brickdata(const brickdata_t *obj);
static int traverse(const parsetree_statement_t *stmt);
static int traverse_brick_attributes(const parsetree_statement_t *stmt, void *brickdata);
static int traverse_collisionmask(const parsetree_statement_t *stmt, void *maskdetails);
static collisionmask_t *read_collisionmask(const parsetree_program_t *block);
static void create_collisionmasks();
static obstacle_t* create_obstacle(const brick_t* brick);
static obstacle_t* destroy_obstacle(obstacle_t* obstacle);
static inline int get_obstacle_flags(const brick_t* brick);
static inline obstaclelayer_t get_obstacle_layer(const brick_t* brick);
static inline int get_image_flags(const brick_t* brick);
static bool is_player_standing_on_platform(const player_t *player, const brick_t *brk);
static bool can_be_clipped_out(const brick_t* brick, int x, int y);
static surgescript_object_t* create_particle(const brick_t* brick, int source_x, int source_y, int width, int height, v2d_t position, v2d_t velocity);
static uint64_t brick_placement_sequence;
static uint64_t* brick_reserved_ids;
static size_t brick_reserved_count, brick_reserved_capacity;
static bool brick_role_visibility[3][2] = {{true,true},{false,true},{true,true}};
static void srf_clear(void);
static void srf_register(brick_t*);
static void srf_unregister(brick_t*);
static void srf_dirty(void);
static void srf_geometry_dirty(void);
static bool srf_render(brick_t*,v2d_t,bool);
static void srf_load(const char*);
static bool bsl_palette_loading = false; /* Folder registry overlay; never replace existing bricks. Signed: Mech. */
static int brickdata_count = 0; /* size of brickdata[] */
static brickdata_t* brickdata[BRKDATA_MAX]; /* brick data */

/* utilities */
#define ROUND(x)   (int)(((x)>=0.0f)?((x)+0.5f):((x)-0.5f))
static const float BRICK_FALL_TTL = 1.0f; /* time in seconds before a BRB_FALL gets destroyed */
static const float BRICK_FLOAT_AMPLITUDE = 8.0f; /* if a player touches a floating brick, how deep in pixels should it go? */
static const float BRICK_FLOAT_TIME = 0.25f; /* time in seconds before a floating brick reaches full amplitude */
static const float BRICK_FLOAT_TTL = 0.75f; /* time to live: seconds before a floating brick falls down (if it falls) */



/* public functions */

/* ========== brick theme interface ================ */

/* The definition ID is derived from the relative path, so level saves resolve
 * independently of enumeration order and numeric brick slots. Signed: President. */
static int bsl_register_decoration(const char* path, void* unused)
{
    (void)unused;
    const char* prefix = "images/decoration/";
    if(strncmp(path,prefix,strlen(prefix)) || !path[strlen(prefix)]) return 0;
    uint64_t hash = UINT64_C(14695981039346656037);
    for(const unsigned char* p=(const unsigned char*)path;*p;++p) {
        unsigned char c=*p; if(c>='A'&&c<='Z')c=(unsigned char)(c-'A'+'a');
        hash=(hash^c)*UINT64_C(1099511628211);
    }
    char definition[64];snprintf(definition,sizeof definition,"decoration-image:%016llx",(unsigned long long)hash);
    for(int i=0;i<brickdata_count;i++)if(brickdata[i]&&!strcmp(brickdata[i]->definition,definition)) {
        if(!brickdata[i]->decoration_path || str_icmp(brickdata[i]->decoration_path,path))
            fatal_error("Decoration identity collision for %s; no level was changed",path);
        brickdata[i]->decoration_available=true;
        return 0;
    }
    int id=0;while(id<BRKDATA_MAX&&brickdata[id])++id;
    if(id==BRKDATA_MAX){logfile_message("Decoration limit reached; cannot register %s",path);return 0;}
    /* Image decoding is deferred until a placement or a visible thumbnail needs it. */
    brickdata_t* entry=brickdata_new(id);entry->role=BRR_DECORATION;
    str_cpy(entry->category,"Decorations",sizeof entry->category);
    str_cpy(entry->definition,definition,sizeof entry->definition);
    entry->decoration_path=str_dup(path);entry->decoration_available=true;
    brickdata[id]=entry;brickdata_count=max(brickdata_count,id+1);
    return 0;
}

/* Keep existing image objects alive: placed bricks and undo history borrow them. */
int brick_refresh_decorations(void)
{
    for(int i=0;i<brickdata_count;i++)if(brickdata[i]&&brickdata[i]->decoration_path)brickdata[i]->decoration_available=false;
    if(!ps_project_pngs("images/decoration",bsl_register_decoration,NULL))
        logfile_message("Could not refresh the active project's decoration folder");
    int count=0;for(int i=0;i<brickdata_count;i++)if(brickdata[i]&&brickdata[i]->decoration_path&&brickdata[i]->decoration_available)++count;
    return count;
}

/*
 * brickset_load()
 * Loads a brickset from a file
 */
void brickset_load(const char* filename)
{
    int i;
    const char* fullpath;
    parsetree_program_t* tree;

    if(brickset_loaded()) {
        fatal_error("Can't load brickset \"%s\": another brickset is already loaded.", filename);
        return;
    }

    logfile_message("Loading brickset \"%s\"...", filename);
    fullpath = asset_path(filename);

    brick_role_visibility[BRR_COLLISION][0] = getenv("BSL_COLLIDER_DEBUG") && !strcmp(getenv("BSL_COLLIDER_DEBUG"),"1");
    brick_role_visibility[BRR_COLLISION][1]=brick_role_visibility[BRR_COLLISION][0];
    brick_role_visibility[BRR_DECORATION][0]=brick_role_visibility[BRR_DECORATION][1]=true;
    brickdata_count = 0;
    for(i=0; i<BRKDATA_MAX; i++) 
        brickdata[i] = NULL;

    tree = nanoparser_construct_tree(fullpath);
    nanoparser_traverse_program(tree, traverse);
    tree = nanoparser_deconstruct_tree(tree);

    /* Optional level-specific folder palette; original level/theme stay authoritative. Signed: Mech. */
    const char* level_path = level_file();
    char palette_path[2048];
    if(level_path && !strncmp(level_path, "levels/", 7) && !strstr(level_path, "..") && !strchr(level_path, '\\') &&
       snprintf(palette_path, sizeof palette_path, "palettes/generated/%s.brk", level_path) < (int)sizeof palette_path && asset_exists(palette_path)) {
        logfile_message("Loading generated level palette \"%s\"...", palette_path);
        bsl_palette_loading = true;
        tree = nanoparser_construct_tree(asset_path(palette_path));
        nanoparser_traverse_program(tree, traverse);
        tree = nanoparser_deconstruct_tree(tree);
        bsl_palette_loading = false;
    }

    brick_refresh_decorations();

    if(brickdata_count == 0)
        fatal_error("FATAL ERROR: no bricks have been defined in \"%s\"", filename);

    logfile_message("Creating collision masks...");
    create_collisionmasks();

    logfile_message("The brickset has been loaded.");
}



/*
 * brickset_unload()
 * Unloads the current brickset
 */
void brickset_unload()
{
    srf_clear();
    int i;

    logfile_message("Unloading the brickset...");

    for(i = 0; i < brickdata_count; i++)
        brickdata[i] = brickdata_delete(brickdata[i]);
    brickdata_count = 0;

    logfile_message("The brickset has been unloaded.");
}


/*
 * brickset_size()
 * How many bricks are there (in this brickset)?
 */
int brickset_size()
{
    return brickdata_count;
}

/*
 * brickset_loaded()
 * Checks if a brickset is currently loaded
 */
int brickset_loaded()
{
    return brickset_size() > 0;
}




/* ========= brick interface ============== */

static bool bsl_decoration_load(brickdata_t* data)
{
    if(!data || !data->decoration_path || data->image) return data && data->image;
    const char* path=asset_read_path(data->decoration_path);ALLEGRO_FILE* file=path?al_fopen(path,"rb"):NULL;char error[512]="";
    image_t* image=image_try_load_owned_png_file(file,16*1024*1024,false,error,sizeof error);if(file)al_fclose(file);
    if(!image){logfile_message("Cannot load decoration %s: %s",data->decoration_path,error);return false;}
    data->decoration_image=image;data->image=image;data->image_width=image_width(image);data->image_height=image_height(image);return true;
}
/*
 * brick_create()
 * Spawns a new brick
 */
brick_t* brick_create(int id, v2d_t position, bricklayer_t layer, brickflip_t flip_flags)
{
    return brick_create_with_placement_id(id,position,layer,flip_flags,0);
}
brick_t* brick_create_with_placement_id(int id, v2d_t position, bricklayer_t layer, brickflip_t flip_flags, uint64_t uid)
{
    brick_t *b = mallocx(sizeof *b);
    int i;

    b->z_override = -1;
    b->depth_step = 0;
    b->opacity = 1.0;
    b->placement_id = uid ? uid : brick_fresh_placement_id();
    brick_reserve_placement_id(b->placement_id);
    b->brick_ref = brickdata_get(id);
    if(b->brick_ref == NULL)
        fatal_error("Can't create brick %d: brick not found.", id);
    if(b->brick_ref->decoration_path && !bsl_decoration_load(brickdata_get(id)))
        fatal_error("Cannot load decoration %s", b->brick_ref->decoration_path);

    b->x = b->sx = (int)position.x;
    b->y = b->sy = (int)position.y;
    b->state = BRS_IDLE;
    b->layer = layer;
    b->flip = flip_flags;
    b->image = b->brick_ref->image;
    b->obstacle = create_obstacle(b);

    for(i=0; i<BRICK_MAXVALUES; i++)
        b->value[i] = 0.0f;

    srf_register(b);
    return b;
}


/*
 * brick_destroy()
 * Destroys an existing brick instace
 */
brick_t* brick_destroy(brick_t *brk)
{
    srf_unregister(brk);
    destroy_obstacle(brk->obstacle);
    free(brk);
    return NULL;
}


/*
 * brick_update()
 * Updates a brick
 */
void brick_update(brick_t *brk, player_t** team, int team_size)
{
    int i, brk_width, brk_height, max_bw, max_bh;

    /* do we still need this? */
    if((brk == NULL) || (brk->brick_ref == NULL))
        return;

    /* find the size of the brick */
    brk_width = image_width(brk->brick_ref->image);
    brk_height = image_height(brk->brick_ref->image);

    /* limit the number of particles (if any) */
    max_bw = min(8, brk_width);
    max_bh = min(8, brk_height);

    /* move the brick */
    switch(brk->brick_ref->behavior) {
        /* breakable bricks */
        case BRB_BREAKABLE: {
            for(i=0; i<team_size; i++) {
                if(
                    player_is_aggressive(team[i]) ||
                    player_is_charging(team[i]) ||
                    (player_is_rolling(team[i]) && fabs(player_speed(team[i])) >= 270.0f)
                ) {
                    if(
                        !player_is_frozen(team[i]) &&
                        player_senses_layer(team[i], brk->layer) &&
                        player_overlaps(team[i], brk->x - 16, brk->y - 4, brk_width + 32, brk_height)
                    ) {
                        int bw = clip(brk->brick_ref->behavior_arg[0], 1, max_bw);
                        int bh = clip(brk->brick_ref->behavior_arg[1], 1, max_bh);
                        float dx = player_position(team[i]).x - brk->x;

                        /* create particles */
                        for(int bi=0; bi<bw; bi++) {
                            for(int bj=0; bj<bh; bj++) {
                                v2d_t brk_pos = v2d_new(brk->x + (bi*brk_width)/bw, brk->y + (bj*brk_height)/bh);
                                v2d_t brk_vel = v2d_new(
                                    dx >= 0 ? (90 + 60*(1+bi)/bw) : -(90 + 60*(bw-bi)/bw),
                                    -(120 + 60*(bh-bj)/bh)
                                );

                                create_particle(
                                    brk,
                                    (bi * brk_width) / bw,
                                    (bj * brk_height) / bh,
                                    brk_width / bw,
                                    brk_height / bh,
                                    brk_pos,
                                    brk_vel
                                );
                            }
                        }

                        /* destroy brick */
                        sound_play(SFX_BREAK);
                        {if(brk->state!=BRS_DEAD&&brk->brick_ref->role==BRR_COLLISION)srf_geometry_dirty();brk->state = BRS_DEAD;}
                    }
                }
            }
            
            break;
        }

        /* falling bricks */
        case BRB_FALL: {
            int collision = FALSE;

            for(i = 0; i < team_size && !collision; i++) {
                if(!player_is_frozen(team[i]) && player_senses_layer(team[i], brk->layer)) {
                    if(is_player_standing_on_platform(team[i], brk))
                        collision = TRUE;
                }
            }
            
            if(brk->state == BRS_IDLE && collision)
                brk->state = BRS_ACTIVE;

            if((brk->state == BRS_ACTIVE) && ((brk->value[0] += timer_get_delta()) >= BRICK_FALL_TTL)) {
                int bw = clip(brk->brick_ref->behavior_arg[0], 1, max_bw);
                int bh = clip(brk->brick_ref->behavior_arg[1], 1, max_bh);
                int right_oriented = ((int)brk->brick_ref->behavior_arg[2] >= 0);

                /* create particles */
                for(int bi=0; bi<bw; bi++) {
                    for(int bj=0; bj<bh; bj++) {
                        v2d_t piece_pos = v2d_new(brk->x + (bi*brk_width)/bw, brk->y + (bj*brk_height)/bh);
                        v2d_t piece_speed = v2d_new(0, (1+bj)*15 + (right_oriented?bi:bw-bi)*15);

                        create_particle(
                            brk,
                            (bi * brk_width) / bw,
                            (bj * brk_height) / bh,
                            brk_width / bw,
                            brk_height / bh,
                            piece_pos,
                            piece_speed
                        );
                    }
                }

                /* destroy brick */
                sound_play(SFX_BREAK);
                {if(brk->state!=BRS_DEAD&&brk->brick_ref->role==BRR_COLLISION)srf_geometry_dirty();brk->state = BRS_DEAD;}
            }

            break;
        }

        /* movable bricks */
        case BRB_CIRCULAR: {
            int dx, dy, old_x, old_y;

            /* get the parameters */
            float t = (brk->value[0] = level_time()); /* elapsed time */
            float rx = max(brk->brick_ref->behavior_arg[0], 0.0f); /* x-dist */
            float ry = max(brk->brick_ref->behavior_arg[1], 0.0f); /* y-dist */
            float sx = TWO_PI * brk->brick_ref->behavior_arg[2]; /* x-speed */
            float sy = TWO_PI * brk->brick_ref->behavior_arg[3]; /* y-speed */
            float ph = DEG2RAD * brk->brick_ref->behavior_arg[4]; /* initial phase */

            /* compute the position */
            old_x = brk->x; old_y = brk->y;
            brk->x = brk->sx + ROUND(rx * cosf(sx * t + ph));
            brk->y = brk->sy + ROUND(ry * sinf(sy * t + ph));
            dx = brk->x - old_x; dy = brk->y - old_y;

            /* passable bricks do not affect the player */
            if(brk->brick_ref->type == BRK_PASSABLE)
                break;

            /* move the player(s) */
            for(i = 0; i < team_size; i++) {
                if(!player_is_frozen(team[i]) && !player_is_dying(team[i]) && !player_is_getting_hit(team[i]) && !player_is_midair(team[i])) {
                    if(player_senses_layer(team[i], brk->layer)) {
                        if(is_player_standing_on_platform(team[i], brk)) {
                            v2d_t position = player_position(team[i]);
                            v2d_t new_position = v2d_add(position, v2d_new(dx, dy));

                            player_set_position(team[i], new_position);
                            team[i]->on_movable_platform = TRUE;
                        }
                    }
                }
            }

            /* move the obstacle after moving the player(s) */
            if(brk->obstacle != NULL)
                obstacle_set_position(brk->obstacle, point2d_new(brk->x, brk->y));

            /* done */
            break;
        }

        /* pendular bricks */
        case BRB_PENDULAR: {
            int dx, dy, old_x, old_y;

            /* get the parameters */
            float t = (brk->value[0] = level_time()); /* elapsed time */
            float r = max(brk->brick_ref->behavior_arg[0], 0.0f); /* radius */
            float f = TWO_PI * brk->brick_ref->behavior_arg[1]; /* cycles per second */
            float ph = DEG2RAD * brk->brick_ref->behavior_arg[2]; /* initial phase */
            float off = DEG2RAD * (90.0f + brk->brick_ref->behavior_arg[3]); /* angular offset */
            float a = DEG2RAD * (fmodf(180.0f + brk->brick_ref->behavior_arg[4], 360.0f)); /* angular amplitude */

            /* compute the angle */
            float ang = (a / 2.0f) * cosf(f * t + ph) + off;

            /* compute the position */
            old_x = brk->x; old_y = brk->y;
            brk->x = brk->sx + ROUND(r * cosf(ang));
            brk->y = brk->sy + ROUND(r * sinf(ang));
            dx = brk->x - old_x; dy = brk->y - old_y;

            /* passable bricks do not affect the player */
            if(brk->brick_ref->type == BRK_PASSABLE)
                break;

            /* move the player(s) */
            for(i = 0; i < team_size; i++) {
                if(!player_is_frozen(team[i]) && !player_is_dying(team[i]) && !player_is_getting_hit(team[i]) && !player_is_midair(team[i])) {
                    if(player_senses_layer(team[i], brk->layer)) {
                        if(is_player_standing_on_platform(team[i], brk)) {
                            v2d_t position = player_position(team[i]);
                            v2d_t new_position = v2d_add(position, v2d_new(dx, dy));

                            player_set_position(team[i], new_position);
                            team[i]->on_movable_platform = TRUE;
                        }
                    }
                }
            }

            /* move the obstacle after moving the player(s) */
            if(brk->obstacle != NULL)
                obstacle_set_position(brk->obstacle, point2d_new(brk->x, brk->y));

            /* done */
            break;
        }

        /* smashable bricks */
        case BRB_SMASHABLE: {
            int w, h, feet;
            v2d_t center;

            /* check collision & conditions */
            for(i=0; i<team_size; i++) {
                /* get the y-position of the feet of the player */
                physicsactor_bounding_box(team[i]->pa, &w, &h, &center);
                /*if(player_is_frozen(team[i]))
                    center = player_position(team[i]);*/
                feet = center.y + h/2 - 2;

                /* check collision */
                if(
                    (
                        (player_is_jumping(team[i]) && player_ysp(team[i]) > 0.0f) ||
                        ((player_is_charging(team[i]) || player_is_rolling(team[i])) &&
                        feet < brk->y)
                    ) &&
                    !player_is_frozen(team[i]) &&
                    player_senses_layer(team[i], brk->layer) &&
                    player_overlaps(team[i], brk->x, brk->y - 10, brk_width, min(8, brk_height))
                ) {
                    /* create particles */
                    int bw = clip(brk->brick_ref->behavior_arg[0], 1, max_bw);
                    int bh = clip(brk->brick_ref->behavior_arg[1], 1, max_bh);

                    for(int bi = 0; bi < bw; bi++) {
                        for(int bj = 0; bj < bh; bj++) {
                            v2d_t brk_pos = v2d_new(brk->x + (bi*brk_width)/bw, brk->y + (bj*brk_height)/bh);
                            v2d_t brk_vel = v2d_new(
                                60.0f * ((bi + 0.5f) / bw - 0.5f),
                                -(120 + 60*(bh-bj)/bh)
                            );

                            create_particle(
                                brk,
                                (bi * brk_width) / bw,
                                (bj * brk_height) / bh,
                                brk_width / bw,
                                brk_height / bh,
                                brk_pos,
                                brk_vel
                            );
                        }
                    }

                    /* bounce player */
                    if(player_bounce(team[i], -1.0f, FALSE)) {
                        player_set_ysp(team[i], -180.0f);
                        player_detach_from_ground(team[i]);
                    }

                    /* destroy brick */
                    sound_play(SFX_BREAK);
                    {if(brk->state!=BRS_DEAD&&brk->brick_ref->role==BRR_COLLISION)srf_geometry_dirty();brk->state = BRS_DEAD;}
                }
            }
            break;
        }

        /* floating bricks */
        case BRB_FLOAT: {
            const float ninety = 1.57079632679f; /* radians */
            player_t* player = NULL; /* player on top of the platform */
            float seconds_til_fall;
            int dy, old_y;

            /* get the parameters */
            int modifier = (int)(brk->brick_ref->behavior_arg[0]); /* seconds AFTER the player lands on the brick */
            if(modifier == 1)
                seconds_til_fall = BRICK_FLOAT_TTL;
            else /* 0 is the default value */
                seconds_til_fall = INFINITY;

            /* passable bricks do not affect the player */
            if(brk->brick_ref->type == BRK_PASSABLE)
                break;

            /* check for collisions */
            for(i = 0; i < team_size && !player; i++) {
                if(!player_is_frozen(team[i]) && !player_is_dying(team[i]) && !player_is_getting_hit(team[i]) && !player_is_midair(team[i])) {
                    if(player_senses_layer(team[i], brk->layer)) {
                        if(is_player_standing_on_platform(team[i], brk))
                            player = team[i];
                    }
                }
            }
            
            /* change states */
            if(brk->state == BRS_ACTIVE && !player) {
                if(!isfinite(seconds_til_fall)) {
                    brk->state = BRS_IDLE;
                    brk->value[0] = min(BRICK_FLOAT_TIME, brk->value[0]);
                }
            }
            else if(brk->state == BRS_IDLE && player)
                brk->state = BRS_ACTIVE;

            /* time logic */
            if(brk->state == BRS_ACTIVE)
                brk->value[0] += timer_get_delta();
            else if(brk->state == BRS_IDLE) {
                brk->value[0] -= timer_get_delta();
                if(brk->value[0] < 0.0f)
                    brk->value[0] = 0.0f;
            }

            /* compute the position */
            old_y = brk->y;
            brk->y = brk->sy + BRICK_FLOAT_AMPLITUDE * sinf(
                min(BRICK_FLOAT_TIME, brk->value[0]) * (ninety / BRICK_FLOAT_TIME)
            );
            dy = brk->y - old_y;

            /* set the obstacle */
            if(brk->obstacle != NULL)
                obstacle_set_position(brk->obstacle, point2d_new(brk->x, brk->y));

            /* move the player */
            /* NOTE: handle multiple players at once? is it really needed? */
            if(player != NULL) {
                float ypos = player_position(player).y;
                player_set_ypos(player, ypos + dy);
            }

            /* should the brick fall? */
            if(brk->state == BRS_ACTIVE && brk->value[0] >= seconds_til_fall) {
                /* create particle */
                v2d_t brk_pos = v2d_new(brk->x, brk->y);
                v2d_t brk_vel = v2d_new(0, 120);

                create_particle(
                    brk,
                    0,
                    0,
                    image_width(brk->image),
                    image_height(brk->image),
                    brk_pos,
                    brk_vel
                );

                /* destroy brick */
                {if(brk->state!=BRS_DEAD&&brk->brick_ref->role==BRR_COLLISION)srf_geometry_dirty();brk->state = BRS_DEAD;}
            }
            
            /* done */
            break;
        }

        /* static bricks */
        default: {
            break;
        }
    }
}

/*
 * brick_render()
 * Renders a brick
 */
/* Coordinates describe the upper-left corner after the quarter-turn. */
/* Graphite. Map the already rotated stamp's width to the shared depth axis.
 * Its lower left corner is fixed. Each 32 px spans one level step. */
static v2d_t card_span(v2d_t camera, float width)
{
    PsDecorationOffset step = ps_vector_scene_depth_offset(1,camera.x,camera.y);
    return v2d_new((float)step.x * width / 32.f, (float)step.y * width / 32.f);
}

void brick_project_card(v2d_t camera, float x, float width)
{
    if(width <= 0)return;
    v2d_t span = card_span(camera,width);
    if(span.x==0 && span.y==0)return;
    ALLEGRO_TRANSFORM saved = *al_get_current_transform(), model;
    al_identity_transform(&model);
    model.m[0][0] = span.x / width;
    model.m[0][1] = span.y / width;
    model.m[3][0] = x - x * model.m[0][0];
    model.m[3][1] = -x * model.m[0][1];
    al_compose_transform(&model,&saved);
    al_use_transform(&model);
}

void brick_decoration_bounds(const brick_t* brk,v2d_t camera,v2d_t* origin,v2d_t* size)
{
    *origin=brick_render_position(brk,camera);
    *size=brick_size(brk);
    if(!(brk->flip & BRF_DEPTH_CARD))return;
    v2d_t span=card_span(camera,size->x);
    if(span.x==0 && span.y==0)return;
    origin->x+=fminf(0,span.x);
    origin->y+=fminf(0,span.y);
    size->x=fabsf(span.x);
    size->y+=fabsf(span.y);
}

bool brick_decoration_hit(const brick_t* brk,v2d_t camera,v2d_t point)
{
    v2d_t base=brick_render_position(brk,camera),size=brick_size(brk);
    float dx=point.x-base.x,dy=point.y-base.y;
    if(brk->flip & BRF_DEPTH_CARD){
        v2d_t span=card_span(camera,size.x);
        if(span.x!=0 || span.y!=0){
            if(fabsf(span.x)<.001f)return false;
            float fraction=dx/span.x;
            if(fraction<0 || fraction>=1)return false;
            dy-=span.y*fraction;
            return dy>=0 && dy<size.y;
        }
    }
    return dx>=0 && dx<size.x && dy>=0 && dy<size.y;
}

static void bsl_draw_decoration(brick_t* brk, int x, int y,float light,v2d_t camera)
{
    v2d_t bounds = brick_size(brk);
    float angle = (float)((((unsigned)brk->flip & BRF_ROT_MASK) >> 2) * 1.5707963267948966);
    int flags = ((brk->flip & BRF_HFLIP) ? ALLEGRO_FLIP_HORIZONTAL : 0) | ((brk->flip & BRF_VFLIP) ? ALLEGRO_FLIP_VERTICAL : 0);
    ALLEGRO_TRANSFORM saved = *al_get_current_transform();
    if(brk->flip & BRF_DEPTH_CARD)brick_project_card(camera,x,bounds.x);
    al_draw_tinted_rotated_bitmap(IMAGE2BITMAP(brk->image), al_map_rgba_f(light*(float)brk->opacity, light*(float)brk->opacity, light*(float)brk->opacity, (float)brk->opacity), image_width(brk->image) * .5f, image_height(brk->image) * .5f, x + bounds.x * .5f, y + bounds.y * .5f, angle, flags);
    if(brk->flip & BRF_DEPTH_CARD)al_use_transform(&saved);
}

double brick_opacity(const brick_t* brk){return brk?brk->opacity:1.0;}
void brick_set_opacity(brick_t* brk,double value){if(brk&&isfinite(value)&&value>=0&&value<=1)brk->opacity=value;}

v2d_t brick_decoration_offset(float z, v2d_t camera)
{
    PsDecorationOffset offset = ps_vector_scene_decoration_offset(z, camera.x, camera.y);
    return v2d_new((float)round(offset.x), (float)round(offset.y));
}

int brick_depth_step(const brick_t* brk) { return brk->depth_step; }
void brick_set_depth_step(brick_t* brk, int step) { brk->depth_step = step; }
v2d_t brick_layer_offset(const brick_t* brk, v2d_t camera)
{
    PsDecorationOffset step = ps_vector_scene_depth_offset(brk->depth_step, camera.x, camera.y);
    return v2d_add(brick_decoration_offset(brick_zindex(brk), camera), v2d_new((float)round(step.x), (float)round(step.y)));
}

v2d_t brick_render_position(const brick_t* brk, v2d_t camera)
{
    v2d_t position = brick_position(brk);
    if(brk->brick_ref->role == BRR_DECORATION)
        position = v2d_add(position, brick_layer_offset(brk, camera));
    return position;
}

void brick_render(brick_t *brk, v2d_t camera_position)
{
    bool surface=srf_render(brk,camera_position,false);
    if(!brick_role_visible(brk->brick_ref->role,false)&&surface)return;
    if(brk->brick_ref->role!=BRR_COLLISION&&!brick_role_visible(brk->brick_ref->role,false))return;
    if(brk->brick_ref->behavior != BRB_MARKER) {
        v2d_t topleft = v2d_subtract(camera_position, v2d_multiply(video_get_screen_size(), 0.5f));

        v2d_t position = brick_render_position(brk, camera_position);
        int x = (int)position.x - (int)topleft.x, y = (int)position.y - (int)topleft.y;
        if((brk->flip & BRF_DEPTH_CARD) || !can_be_clipped_out(brk, x, y)) {
            animate_brick(brk);
            shader_brightness_scope_t scope={0},effect={0};
            char uid[24];snprintf(uid,sizeof uid,"%llx",(unsigned long long)brk->placement_id);
            const bool shaded=brk->brick_ref->role==BRR_DECORATION&&ps_canvas_effect_begin(&effect,"decoration",uid,(float)brk->brightness);
            if(!shaded)shader_brightness_begin(&scope,(float)brk->brightness);
            float tint=shaded?1.0f:fminf((float)brk->brightness,1.0f);
            if(brk->brick_ref->role == BRR_DECORATION && (brk->flip & (BRF_ROT_MASK|BRF_DEPTH_CARD))) bsl_draw_decoration(brk, x, y,tint,camera_position);
            else image_draw_tinted(brk->image, x, y, (color_t){al_map_rgba_f(tint*(float)brk->opacity,tint*(float)brk->opacity,tint*(float)brk->opacity,(float)brk->opacity)}, get_image_flags(brk));
            shader_brightness_end(&scope);shader_brightness_end(&effect);
        }
    }
}

/*
 * brick_render_debug()
 * Renders a brick (editor)
 */
void brick_render_debug(brick_t *brk, v2d_t camera_position)
{
    bool surface=srf_render(brk,camera_position,true);
    if(!brick_role_visible(brk->brick_ref->role,true)&&surface)return;
    if(brk->brick_ref->role!=BRR_COLLISION&&!brick_role_visible(brk->brick_ref->role,true))return;
    v2d_t topleft = v2d_subtract(camera_position, v2d_multiply(video_get_screen_size(), 0.5f));

    v2d_t position = brick_render_position(brk, camera_position);
    int x = (int)position.x - (int)topleft.x, y = (int)position.y - (int)topleft.y;
    if((brk->flip & BRF_DEPTH_CARD) || !can_be_clipped_out(brk, x, y)) {
        animate_brick(brk);
        shader_brightness_scope_t scope={0},effect={0};
        char uid[24];snprintf(uid,sizeof uid,"%llx",(unsigned long long)brk->placement_id);
        const bool shaded=brk->brick_ref->role==BRR_DECORATION&&ps_canvas_effect_begin(&effect,"decoration",uid,(float)brk->brightness);
        if(!shaded)shader_brightness_begin(&scope,(brk->layer==BRL_DEFAULT||brk->brick_ref->role==BRR_DECORATION)?(float)brk->brightness:1.0f);
        float tint=shaded?1.0f:fminf((float)brk->brightness,1.0f);

        if(brk->brick_ref->role == BRR_DECORATION && (brk->flip & (BRF_ROT_MASK|BRF_DEPTH_CARD)))
            bsl_draw_decoration(brk, x, y,tint,camera_position);
        else if(!shaded&&brk->layer != BRL_DEFAULT && brk->opacity == 1.0)
            image_draw_lit(brk->image, x, y, brick_util_layercolor(brk->layer), get_image_flags(brk));
        else
            image_draw_tinted(brk->image, x, y, (color_t){al_map_rgba_f(tint*(float)brk->opacity,tint*(float)brk->opacity,tint*(float)brk->opacity,(float)brk->opacity)}, get_image_flags(brk));
        shader_brightness_end(&scope);shader_brightness_end(&effect);
    }
}

/*
 * brick_render_mask()
 * Renders the mask of a brick (if any)
 */
void brick_render_mask(const brick_t *brk, v2d_t camera_position)
{
    if(brk->brick_ref->maskimg != NULL) {
        v2d_t topleft = v2d_subtract(camera_position, v2d_multiply(video_get_screen_size(), 0.5f));

        int x = brk->x - (int)topleft.x, y = brk->y - (int)topleft.y;
        if(!can_be_clipped_out(brk, x, y))
            image_draw(brk->brick_ref->maskimg, x, y, get_image_flags(brk));
    }
}

/*
 * brick_render_path()
 * Renders the path of a moving brick (editor)
 */
void brick_render_path(const brick_t *brk, v2d_t camera_position)
{
    v2d_t topleft = v2d_subtract(camera_position, v2d_multiply(video_get_screen_size(), 0.5f));
    v2d_t size = brick_size(brk);
    color_t color = color_rgb(255, 0, 0);
    int w = size.x;
    int h = size.y;

    switch(brk->brick_ref->behavior) {
        case BRB_CIRCULAR: {
            float rx = fabs(brk->brick_ref->behavior_arg[0]); /* x-dist */
            float ry = fabs(brk->brick_ref->behavior_arg[1]); /* y-dist */
            if(rx < 1)
                image_line(brk->sx - topleft.x + w/2, brk->sy - topleft.y - ry + h/2, brk->sx - topleft.x + w/2, brk->sy - topleft.y + ry + h/2, color);
            else if(ry < 1)
                image_line(brk->sx - topleft.x - rx + w/2, brk->sy - topleft.y + h/2, brk->sx - topleft.x + rx + w/2, brk->sy - topleft.y + h/2, color);
            else
                image_ellipse(brk->sx - topleft.x + w/2, brk->sy - topleft.y + h/2, rx, ry, color);
            break;
        }

        case BRB_PENDULAR: {
            float r = fabs(brk->brick_ref->behavior_arg[0]); /* radius */
            image_ellipse(brk->sx - topleft.x + w/2, brk->sy - topleft.y + h/2, r, r, color);
            break;
        }

        default:
            break;
    }
}

/*
 * brick_id()
 * Returns the brick ID, i.e., its number in the brickset
 */
int brick_id(const brick_t* brk)
{
    if(brk->brick_ref == NULL)
        return -1; /* not found */

    return brk->brick_ref->id;
}

/*
 * brick_type()
 * Returns the type of the brick
 */
bricktype_t brick_type(const brick_t* brk)
{
    if(brk->brick_ref)
        return brk->brick_ref->type;
    else
        return BRK_SOLID;
}


/*
 * brick_behavior()
 * Returns the behavior of the brick
 */
brickbehavior_t brick_behavior(const brick_t* brk)
{
    if(brk->brick_ref)
        return brk->brick_ref->behavior;
    else
        return BRB_DEFAULT;
}

/*
 * brick_layer()
 * Returns the layer of the brick (green, yellow, default)
 */
bricklayer_t brick_layer(const brick_t* brk)
{
    return brk->layer;
}

/*
 * brick_flip()
 * Returns the flip (mirroring) status of the brick
 */
bool brick_set_decoration_orientation(brick_t* brk, brickflip_t orientation)
{
    if(!brk || !brk->brick_ref || brk->brick_ref->role != BRR_DECORATION || ((unsigned)orientation & ~31u)) return false;
    brk->flip = orientation;
    return true;
}

brickflip_t brick_flip(const brick_t* brk)
{
    return brk->flip;
}

/*
 * brick_image()
 * Returns the image of an (animated?) brick
 */
const image_t *brick_image(const brick_t *brk)
{
    return brk->image;
}

/*
 * brick_obstacle()
 * Returns the obstacle associated with this brick
 * WARNING: will be NULL if the brick is passable!
 */
const obstacle_t* brick_obstacle(const brick_t* brk)
{
    if(brk->state != BRS_DEAD)
        return brk->obstacle;
    else
        return NULL;
}

/*
 * brick_zindex()
 * Returns the zindex of the brick
 */
int brick_z_override(const brick_t* brk) { return brk->z_override; }
void brick_set_z_override(brick_t* brk,int z) { brk->z_override=clip(z,-1,100); }
float brick_zindex(const brick_t* brk)
{
    if(brk->z_override >= 0) return brk->z_override / 100.0f;
    if(brk->brick_ref)
        return brk->brick_ref->zindex;
    else
        return 0.5f;
}

/*
 * brick_position()
 * Returns the position of the
 * (topleft corner of the) brick
 */
v2d_t brick_position(const brick_t* brk)
{
    return v2d_new(brk->x, brk->y);
}

/*
 * brick_spawnpoint()
 * Returns the spawn point of the brick
 */
v2d_t brick_spawnpoint(const brick_t* brk)
{
    return v2d_new(brk->sx, brk->sy);
}
bool brick_set_decoration_position(brick_t* brick,int x,int y)
{
    if(!brick||!brick_is_alive(brick)||brick_role_preview(brick_id(brick))!=BRR_DECORATION||brick_has_movement_path(brick))return false;
    brick->x=brick->sx=x;brick->y=brick->sy=y;return true;
}

/*
 * brick_size()
 * Returns the size of the brick
 */
v2d_t brick_size(const brick_t* brk)
{
    if(!brk->brick_ref) return v2d_new(0, 0);
    bool sideways = brk->brick_ref->role == BRR_DECORATION && (brk->flip & BRF_ROT90);
    return sideways ? v2d_new(brk->brick_ref->image_height, brk->brick_ref->image_width) : v2d_new(brk->brick_ref->image_width, brk->brick_ref->image_height);
}

/*
 * brick_kill()
 * Kills a brick
 */
void brick_kill(brick_t* brk)
{
    {if(brk->state!=BRS_DEAD&&brk->brick_ref->role==BRR_COLLISION)srf_geometry_dirty();brk->state = BRS_DEAD;}
}

/*
 * brick_is_alive()
 * Checks if a brick is alive
 */
int brick_is_alive(const brick_t* brk)
{
    return brk->state != BRS_DEAD;
}

/*
 * brick_has_movement_path()
 * Checks if a brick has a movement path
 */
bool brick_has_movement_path(const brick_t* brk)
{
    if(brk->brick_ref != NULL)
        return brk->brick_ref->behavior == BRB_CIRCULAR || brk->brick_ref->behavior == BRB_PENDULAR;
    else
        return false;
}

/*
 * brick_has_mask()
 * Checks if a brick has a collision mask
 */
bool brick_has_mask(const brick_t* brk)
{
    if(brk->brick_ref != NULL)
        return brk->brick_ref->mask != NULL;
    else
        return false;
}

/*
 * brick_util_typename()
 * Returns the name of a given brick type
 */
const char* brick_util_typename(bricktype_t type)
{
    switch(type) {
        case BRK_PASSABLE:
            return "PASSABLE";

        case BRK_SOLID:
            return "SOLID";

        case BRK_CLOUD:
            return "CLOUD";
    }

    return "UNKNOWN";
}



/*
 * brick_util_behaviorname()
 * Returns the name of a given brick behavior
 */
const char* brick_util_behaviorname(brickbehavior_t behavior)
{
    switch(behavior) {
        case BRB_DEFAULT:
            return "DEFAULT";

        case BRB_CIRCULAR:
            return "CIRCULAR";

        case BRB_BREAKABLE:
            return "BREAKABLE";

        case BRB_FALL:
            return "FALL";

        case BRB_SMASHABLE:
            return "SMASHABLE";

        case BRB_FLOAT:
            return "FLOAT";

        case BRB_PENDULAR:
            return "PENDULAR";

        case BRB_MARKER:
            return "MARKER";
    }

    return "UNKNOWN";
}

/* utilities */
color_t brick_util_layercolor(bricklayer_t layer)
{
    switch(layer) {
        case BRL_GREEN:     return color_rgb(0, 255, 0);
        case BRL_YELLOW:    return color_rgb(255, 255, 0);
        default:            return color_rgb(255, 255, 255);
    }
}

const char* brick_util_layername(bricklayer_t layer)
{
    switch(layer) {
        case BRL_GREEN:     return "green";
        case BRL_YELLOW:    return "yellow";
        default:            return "default";
    }
}

bricklayer_t brick_util_layercode(const char *name)
{
    if(str_icmp(name, "green") == 0)
        return BRL_GREEN;
    else if(str_icmp(name, "yellow") == 0)
        return BRL_YELLOW;
    else
        return BRL_DEFAULT;
}

const char* brick_util_flipstr(brickflip_t flip)
{
    static const char* const names[] = {"noflip", "hflip", "vflip", "vhflip", "r90", "r90hflip", "r90vflip", "r90vhflip", "r180", "r180hflip", "r180vflip", "r180vhflip", "r270", "r270hflip", "r270vflip", "r270vhflip",
        "card-noflip", "card-hflip", "card-vflip", "card-vhflip", "card-r90", "card-r90hflip", "card-r90vflip", "card-r90vhflip", "card-r180", "card-r180hflip", "card-r180vflip", "card-r180vhflip", "card-r270", "card-r270hflip", "card-r270vflip", "card-r270vhflip"};
    unsigned code = (unsigned)flip;
    return code < 32 ? names[code] : "noflip";
}

brickflip_t brick_util_flipcode(const char* str)
{
    for(int i = 1; i < 32; ++i)
        if(str_icmp(str, brick_util_flipstr((brickflip_t)i)) == 0) return (brickflip_t)i;
    return BRF_NOFLIP;
}

/*
 * brick_exists()
 * Does a brick with the given id exist?
 */
int brick_exists(int id)
{
    if(id >= 0 && id < brickdata_count)
        return brickdata[id] != NULL;
    else
        return FALSE;
}

/*
 * brick_image_flags()
 * Convert flags: brick flip to image flip
 */
int brick_image_flags(brickflip_t flip)
{
    brick_t b = { .flip = flip }; /* hackish */
    return get_image_flags(&b);
}

/*
 * brick_image_preview()
 * Image of the brick with the given id (may be NULL)
 */
const image_t* brick_image_preview(int id)
{
    if(id >= 0 && id < brickdata_count) {
        if(brickdata[id] != NULL) {
            if(brickdata[id]->decoration_path && !bsl_decoration_load(brickdata[id])) return NULL;
            return brickdata[id]->image;
        }
    }
    return NULL;
}

const image_t* brick_palette_thumbnail(int id)
{
    if(id<0 || id>=brickdata_count || !brickdata[id]) return NULL;
    brickdata_t* data=brickdata[id];if(!data->decoration_path) return data->image;
    if(data->decoration_thumb) return data->decoration_thumb;
    const char* path=asset_read_path(data->decoration_path);ALLEGRO_FILE* file=path?al_fopen(path,"rb"):NULL;char error[512]="";
    image_t* source=image_try_load_owned_png_file(file,16*1024*1024,true,error,sizeof error);if(file)al_fclose(file);
    if(!source){logfile_message("Cannot preview decoration %s: %s",data->decoration_path,error);return NULL;}
    image_t* thumb=image_create_ex(64,64,IC_DEFAULT);if(!thumb){image_destroy(source);return NULL;}
    bool held=al_is_bitmap_drawing_held();if(held)al_hold_bitmap_drawing(false);ALLEGRO_STATE state;al_store_state(&state,ALLEGRO_STATE_TARGET_BITMAP|ALLEGRO_STATE_TRANSFORM|ALLEGRO_STATE_BLENDER);const shader_t* previous_shader=shader_get_active();shader_set_active(shader_get_default());
    al_set_target_bitmap(IMAGE2BITMAP(thumb));ALLEGRO_TRANSFORM identity;al_identity_transform(&identity);al_use_transform(&identity);al_clear_to_color(al_map_rgba(0,0,0,0));al_set_blender(ALLEGRO_ADD,ALLEGRO_ONE,ALLEGRO_INVERSE_ALPHA);
    float w=image_width(source),h=image_height(source),scale=64.0f/max(w,h);al_draw_scaled_bitmap(IMAGE2BITMAP(source),0,0,w,h,(64-w*scale)*.5f,(64-h*scale)*.5f,w*scale,h*scale,0);
    al_restore_state(&state);shader_set_active(previous_shader);if(held)al_hold_bitmap_drawing(true);image_destroy(source);data->decoration_thumb=thumb;return thumb;
}

/*
 * brick_type_preview()
 * The type of the brick having the given id
 */
bricktype_t brick_type_preview(int id)
{
    if(id >= 0 && id < brickdata_count) {
        if(brickdata[id] != NULL)
            return brickdata[id]->type;
    }
    return BRK_PASSABLE;
}

/*
 * brick_behavior_preview()
 * The behavior of the brick having the given id
 */
brickbehavior_t brick_behavior_preview(int id)
{
    if(id >= 0 && id < brickdata_count) {
        if(brickdata[id] != NULL)
            return brickdata[id]->behavior;
    }
    return BRB_DEFAULT;
}

/*
 * brick_zindex_preview()
 * The zindex of the brick having the given id
 */
float brick_zindex_preview(int id)
{
    if(id >= 0 && id < brickdata_count) {
        if(brickdata[id] != NULL)
            return brickdata[id]->zindex;
    }
    return -1.0f;
}





/* === private stuff === */

/* Animates a brick */
void animate_brick(brick_t *brk)
{
    const spriteinfo_t *sprite = brk->brick_ref->data;

    /* fake brick? */
    if(sprite == NULL)
        return;

    /* animate */
    const animation_t* anim = spriteinfo_get_animation(sprite, 0);
    brk->image = animation_image_at_time(anim, timer_get_elapsed());
}

/* Checks if the player is standing on top of a platform */
bool is_player_standing_on_platform(const player_t *player, const brick_t *brk)
{
    if(brk->obstacle == NULL)
        return false;

    return physicsactor_is_standing_on_platform(player->pa, brk->obstacle);
}

/* Checks if the brick can be clipped out (rendering) */
bool can_be_clipped_out(const brick_t* brick, int x, int y)
{
    v2d_t size = brick->brick_ref->role == BRR_DECORATION ? brick_size(brick) : v2d_new(image_width(brick->image), image_height(brick->image));
    int w = (int)size.x;
    int h = (int)size.y;

    v2d_t viewport = video_get_screen_size();
    return (x + w <= 0 || x >= viewport.x || y + h <= 0 || y >= viewport.y);
}

/* create a brick particle */
surgescript_object_t* create_particle(const brick_t* brick, int source_x, int source_y, int width, int height, v2d_t position, v2d_t velocity)
{
    /* create the particle */
    surgescript_object_t* particle = level_create_object("BrickParticle", position);

    /* create auxiliary variables */
    surgescript_var_t* id = surgescript_var_create();
    surgescript_var_t* x = surgescript_var_create();
    surgescript_var_t* y = surgescript_var_create();
    surgescript_var_t* w = surgescript_var_create();
    surgescript_var_t* h = surgescript_var_create();

    /* call particle.setBrick(brick_id, source_x, source_y, width, height) */
    const surgescript_var_t* args1[] = {
        surgescript_var_set_number(id, brick_id(brick)),
        surgescript_var_set_number(x, source_x),
        surgescript_var_set_number(y, source_y),
        surgescript_var_set_number(w, width),
        surgescript_var_set_number(h, height)
    };
    surgescript_object_call_function(particle, "setBrick", args1, 5, NULL);

    /* call particle.setVelocity(xvel, yvel) */
    const surgescript_var_t* args2[] = {
        surgescript_var_set_number(x, velocity.x),
        surgescript_var_set_number(y, velocity.y)
    };
    surgescript_object_call_function(particle, "setVelocity", args2, 2, NULL);

    /* call particle.set_zindex(zindex) */
    /*
    // the zindex of the brick is already set by setBrick()
    const surgescript_var_t* args3[] = {
        surgescript_var_set_number(x, 1.0)
    };
    surgescript_object_call_function(particle, "set_zindex", args3, 1, NULL);
    */

    /* release auxiliary variables */
    surgescript_var_destroy(h);
    surgescript_var_destroy(w);
    surgescript_var_destroy(y);
    surgescript_var_destroy(x);
    surgescript_var_destroy(id);

    /* return the particle */
    return particle;
}



/* new brick theme */
brickdata_t* brickdata_new(int brick_id)
{
    brickdata_t *obj = mallocx(sizeof *obj);

    obj->id = brick_id;
    obj->role = BRR_LEGACY;
    obj->palette_order=brick_id;obj->shape_group[0]=0;
    obj->category[0] = obj->definition[0] = 0;
    obj->data = NULL;
    obj->image = NULL;
    obj->decoration_image = NULL;obj->decoration_thumb = NULL;obj->decoration_path = NULL;obj->decoration_available = false;
    obj->image_width = 0;
    obj->image_height = 0;
    obj->mask = NULL;obj->surface_mask=NULL;
    obj->maskfile = NULL;
    obj->maskimg = NULL;
    obj->type = BRK_PASSABLE;
    obj->behavior = BRB_DEFAULT;
    obj->zindex = 0.5f;

    for(int i = 0; i < BRICKBEHAVIOR_MAXARGS; i++)
        obj->behavior_arg[i] = 0.0f;

    return obj;
}

/* delete brick theme */
brickdata_t* brickdata_delete(brickdata_t *obj)
{
    if(obj != NULL) {
        if(obj->data != NULL)
            spriteinfo_destroy(obj->data);
        if(obj->decoration_image)image_destroy(obj->decoration_image);
        if(obj->decoration_thumb)image_destroy(obj->decoration_thumb);
        free(obj->decoration_path);
        if(obj->surface_mask != NULL)collisionmask_destroy(obj->surface_mask);
        if(obj->mask != NULL)
            collisionmask_destroy(obj->mask);
        if(obj->maskimg != NULL)
            image_destroy(obj->maskimg);
        if(obj->maskfile != NULL)
            free(obj->maskfile);
        free(obj);
    }

    return NULL;
}

/* gets a brickdata object */
brickdata_t *brickdata_get(int id)
{
    id = clip(id, 0, brickdata_count-1);
    return brickdata[id];
}

/* validates a brick theme */
void validate_brickdata(const brickdata_t *obj)
{
    if(obj->data == NULL)
        fatal_error("Can't load bricks: all bricks must have a sprite!");
    if(obj->role != BRR_LEGACY && (!*obj->category || !*obj->definition))fatal_error("Typed bricks require category and definition ID");
    if(obj->role == BRR_COLLISION && obj->type == BRK_PASSABLE)fatal_error("Collision bricks must be solid or one-way");
    if(obj->role == BRR_DECORATION && (obj->type != BRK_PASSABLE || obj->mask || obj->maskfile))fatal_error("Decoration cannot define collision");
    if(*obj->definition)for(int i=0;i<brickdata_count;i++)if(brickdata[i]&&brickdata[i]!=obj&&!strcmp(brickdata[i]->definition,obj->definition))fatal_error("Duplicate brick definition ID: %s",obj->definition);
}

/* creates an obstacle (for the physics engine) corresponding to the brick */
obstacle_t* create_obstacle(const brick_t* brick)
{
    if(brick->brick_ref && brick->brick_ref->type != BRK_PASSABLE && brick->brick_ref->mask) {
        const collisionmask_t* mask = brick->brick_ref->mask;
        int flags = get_obstacle_flags(brick);
        obstaclelayer_t layer = get_obstacle_layer(brick);
        point2d_t position = point2d_new(brick->x, brick->y);

        return obstacle_create(mask, position, layer, flags);
    }
    else
        return NULL;
}

/* destroys an obstacle associated to a brick */
obstacle_t* destroy_obstacle(obstacle_t* obstacle)
{
    return (obstacle != NULL) ? obstacle_destroy(obstacle) : NULL;
}

int get_obstacle_flags(const brick_t* brick)
{
    return
        ((brick_type(brick) == BRK_CLOUD) ? OF_CLOUD : 0) |
        ((brick->flip & BRF_HFLIP) ? OF_HFLIP : 0) |
        ((brick->flip & BRF_VFLIP) ? OF_VFLIP : 0) |
        (brick_has_movement_path(brick) ? OF_NONSTATIC : 0)
    ;
}

obstaclelayer_t get_obstacle_layer(const brick_t* brick)
{
    (void)brick;
    return OL_DEFAULT;
}

int get_image_flags(const brick_t* brick)
{
    return ((brick->flip & BRF_HFLIP) ? IF_HFLIP : 0) | ((brick->flip & BRF_VFLIP) ? IF_VFLIP : 0);
}

/* traverses a .brk file */
int traverse(const parsetree_statement_t *stmt)
{
    const char *identifier;
    const parsetree_parameter_t *param_list;
    const parsetree_parameter_t *p1, *p2;
    const animation_t *anim;
    int brick_id;

    identifier = nanoparser_get_identifier(stmt);
    param_list = nanoparser_get_parameter_list(stmt);

    if(!str_icmp(identifier,"surface_profile")){p1=nanoparser_get_nth_parameter(param_list,1);nanoparser_expect_string(p1,"Terrain surface profile path required");srf_load(nanoparser_get_string(p1));return 0;}
    if(str_icmp(identifier, "brick") == 0) {
        p1 = nanoparser_get_nth_parameter(param_list, 1);
        p2 = nanoparser_get_nth_parameter(param_list, 2);

        nanoparser_expect_string(p1, "Can't load bricks: brick number must be provided");
        nanoparser_expect_program(p2, "Can't load bricks: brick attributes must be provided");

        brick_id = atoi(nanoparser_get_string(p1));
        if(brick_id < 0 || brick_id >= BRKDATA_MAX)
            fatal_error("Can't load bricks: brick number must be in range 0..%d", BRKDATA_MAX-1);

        if(brickdata[brick_id] != NULL && bsl_palette_loading)
            fatal_error("Generated palette brick %d conflicts with the level theme; refresh the palette registry.", brick_id);
        if(brickdata[brick_id] != NULL)
            brickdata[brick_id] = brickdata_delete(brickdata[brick_id]);

        brickdata_count = max(brickdata_count, brick_id+1);
        brickdata[brick_id] = brickdata_new(brick_id);
        nanoparser_traverse_program_ex(nanoparser_get_program(p2), (void*)brickdata[brick_id], traverse_brick_attributes);
        validate_brickdata(brickdata[brick_id]);

        /* setup preview image */
        anim = spriteinfo_get_animation(brickdata[brick_id]->data, 0);
        brickdata[brick_id]->image = animation_image(anim, 0);

        /* cache preview image size */
        brickdata[brick_id]->image_width = image_width(brickdata[brick_id]->image);
        brickdata[brick_id]->image_height = image_height(brickdata[brick_id]->image);
    }
    else
        fatal_error("Can't load bricks: unknown identifier '%s'", identifier);

    return 0;
}

/* traverses a brick { ... } block */
int traverse_brick_attributes(const parsetree_statement_t *stmt, void *brickdata)
{
    const char *identifier;
    const parsetree_parameter_t *param_list;
    const parsetree_parameter_t *p1, *pj;
    brickdata_t *dat = (brickdata_t*)brickdata;
    const char *type;
    int j;

    identifier = nanoparser_get_identifier(stmt);
    param_list = nanoparser_get_parameter_list(stmt);

    if(!str_icmp(identifier,"palette_order")){p1=nanoparser_get_nth_parameter(param_list,1);nanoparser_expect_string(p1,"Palette order required");dat->palette_order=atoi(nanoparser_get_string(p1));return 0;}
    if(!str_icmp(identifier,"shape_group")){p1=nanoparser_get_nth_parameter(param_list,1);nanoparser_expect_string(p1,"Shape group required");str_cpy(dat->shape_group,nanoparser_get_string(p1),sizeof dat->shape_group);return 0;}
    if(str_icmp(identifier, "role") == 0 || str_icmp(identifier, "category") == 0 || str_icmp(identifier, "definition") == 0) {
        p1 = nanoparser_get_nth_parameter(param_list, 1);
        nanoparser_expect_string(p1, "Brick role/category/definition requires one string");
        const char* value = nanoparser_get_string(p1);
        if(nanoparser_get_number_of_parameters(param_list) != 1)fatal_error("Brick metadata requires one string");
        if(str_icmp(identifier,"role") == 0) {
            if(!strcmp(value,"collision"))dat->role=BRR_COLLISION;
            else if(!strcmp(value,"decoration"))dat->role=BRR_DECORATION;
            else if(!strcmp(value,"legacy"))dat->role=BRR_LEGACY;
            else fatal_error("Unknown brick role: %s",value);
        }
        else if(str_icmp(identifier,"category") == 0) {
            if(!*value || strlen(value)>=sizeof dat->category)fatal_error("Invalid brick category");
            str_cpy(dat->category,value,sizeof dat->category);
        }
        else {
            if(!*value || strlen(value)>=sizeof dat->definition)fatal_error("Invalid brick definition ID");
            str_cpy(dat->definition,value,sizeof dat->definition);
        }
    }
    else if(str_icmp(identifier, "type") == 0) {
        p1 = nanoparser_get_nth_parameter(param_list, 1);
        nanoparser_expect_string(p1, "Can't read brick attributes: must specify brick type");
        type = nanoparser_get_string(p1);

        if(str_icmp(type, "SOLID") == 0 || str_icmp(type, "OBSTACLE") == 0)
            dat->type = BRK_SOLID;
        else if(str_icmp(type, "CLOUD") == 0)
            dat->type = BRK_CLOUD;
        else if(str_icmp(type, "PASSABLE") == 0)
            dat->type = BRK_PASSABLE;
        else
            fatal_error("Can't read brick attributes: unknown brick type '%s'", type);
    }
    else if(str_icmp(identifier, "behavior") == 0) {
        p1 = nanoparser_get_nth_parameter(param_list, 1);
        nanoparser_expect_string(p1, "Can't read brick attributes: must specify brick behavior");
        type = nanoparser_get_string(p1);

        if(str_icmp(type, "DEFAULT") == 0)
            dat->behavior = BRB_DEFAULT;
        else if(str_icmp(type, "CIRCULAR") == 0)
            dat->behavior = BRB_CIRCULAR;
        else if(str_icmp(type, "BREAKABLE") == 0)
            dat->behavior = BRB_BREAKABLE;
        else if(str_icmp(type, "FALL") == 0)
            dat->behavior = BRB_FALL;
        else if(str_icmp(type, "SMASHABLE") == 0)
            dat->behavior = BRB_SMASHABLE;
        else if(str_icmp(type, "FLOAT") == 0)
            dat->behavior = BRB_FLOAT;
        else if(str_icmp(type, "PENDULAR") == 0)
            dat->behavior = BRB_PENDULAR;
        else if(str_icmp(type, "MARKER") == 0)
            dat->behavior = BRB_MARKER;
        else
            fatal_error("Can't read brick attributes: unknown brick type '%s'", type);

        for(j = 0; j < BRICKBEHAVIOR_MAXARGS; j++) {
            pj = nanoparser_get_nth_parameter(param_list, 2+j);
            dat->behavior_arg[j] = atof(nanoparser_get_string(pj));
        }
    }
    else if(str_icmp(identifier, "angle") == 0) {
        /* brick angle is obsolete, but this section has been kept for compatibility purposes */
        p1 = nanoparser_get_nth_parameter(param_list, 1);
        nanoparser_expect_string(p1, "Can't read brick attributes: must specify brick angle, a number between 0 and 359");
    }
    else if(str_icmp(identifier, "zindex") == 0) {
        p1 = nanoparser_get_nth_parameter(param_list, 1);
        nanoparser_expect_string(p1, "Can't read brick attributes: zindex should be a number between 0.0 and 1.0");
        dat->zindex = atof(nanoparser_get_string(p1));
        dat->zindex = clip(dat->zindex, 0.0f, 1.0f);
    }
    else if(str_icmp(identifier, "mask") == 0) {
        p1 = nanoparser_get_nth_parameter(param_list, 1);
        nanoparser_expect_string(p1, "Can't read brick attrbitues: mask must be a filename");
        if(dat->maskfile != NULL)
            free(dat->maskfile);
        dat->maskfile = str_dup(nanoparser_get_string(p1));
    }
    else if(str_icmp(identifier, "collision_mask") == 0) { /* deprecated */
        p1 = nanoparser_get_nth_parameter(param_list, 1);
        logfile_message("WARNING: brick parameter collision_mask is deprecated. Use mask instead.");
        nanoparser_expect_program(p1, "Can't read brick attributes: collision_mask expects a block");
        if(dat->mask != NULL)
            collisionmask_destroy(dat->mask);
        dat->mask = read_collisionmask(nanoparser_get_program(p1));
    }
    else if(str_icmp(identifier, "sprite") == 0) {
        p1 = nanoparser_get_nth_parameter(param_list, 1);
        nanoparser_expect_program(p1, "Can't read brick attributes: a sprite block must be specified");
        if(dat->data != NULL)
            spriteinfo_destroy(dat->data);
        dat->data = spriteinfo_create(nanoparser_get_program(p1));
    }
    else
        fatal_error("Can't read brick attributes: unknown identifier '%s'", identifier);

    return 0;
}

/* this will read a collision_mask { ... } block */
int traverse_collisionmask(const parsetree_statement_t *stmt, void *maskdetails)
{
    const char *identifier;
    const parsetree_parameter_t *param_list;
    const parsetree_parameter_t *p1, *p2, *p3, *p4;
    maskdetails_t *s = (maskdetails_t*)maskdetails;

    identifier = nanoparser_get_identifier(stmt);
    param_list = nanoparser_get_parameter_list(stmt);

    if(str_icmp(identifier, "source_file") == 0) {
        p1 = nanoparser_get_nth_parameter(param_list, 1);
        nanoparser_expect_string(p1, "collision_mask: must provide path to source_file");
        s->source_file = nanoparser_get_string(p1);
    }
    else if(str_icmp(identifier, "source_rect") == 0) {
        p1 = nanoparser_get_nth_parameter(param_list, 1);
        p2 = nanoparser_get_nth_parameter(param_list, 2);
        p3 = nanoparser_get_nth_parameter(param_list, 3);
        p4 = nanoparser_get_nth_parameter(param_list, 4);

        nanoparser_expect_string(p1, "collision_mask: must provide four numbers to source_rect - xpos, ypos, width, height");
        nanoparser_expect_string(p2, "collision_mask: must provide four numbers to source_rect - xpos, ypos, width, height");
        nanoparser_expect_string(p3, "collision_mask: must provide four numbers to source_rect - xpos, ypos, width, height");
        nanoparser_expect_string(p4, "collision_mask: must provide four numbers to source_rect - xpos, ypos, width, height");

        s->x = max(0, atoi(nanoparser_get_string(p1)));
        s->y = max(0, atoi(nanoparser_get_string(p2)));
        s->w = max(1, atoi(nanoparser_get_string(p3)));
        s->h = max(1, atoi(nanoparser_get_string(p4)));
    }

    return 0;
}

/* read a collision mask from a file (deprecated) */
collisionmask_t *read_collisionmask(const parsetree_program_t *block)
{
    maskdetails_t s = { NULL, 0, 0, 0, 0 };
    collisionmask_t* mask = NULL;
    image_t* maskimg = NULL;

    nanoparser_traverse_program_ex(block, (void*)(&s), traverse_collisionmask);
    if(s.source_file == NULL)
        fatal_error("collision_mask: a source_file must be specified");

    /* specify a custom collision mask for this particular brick (deprecated) */
    maskimg = image_load(s.source_file);
    image_lock(maskimg, "r");
    mask = collisionmask_create(maskimg, s.x, s.y, s.w, s.h, 0);
    image_unlock(maskimg);
    image_unload(maskimg);
    return mask;
}

/* creates the collision masks of all bricks */
void create_collisionmasks()
{
    int i;
    image_t* mask = NULL;
    const char* prev_maskfile = "";

    /* creates the collision masks */
    for(i = 0; i < brickdata_count; i++) {
        if(brickdata[i] != NULL && brickdata[i]->type != BRK_PASSABLE && brickdata[i]->mask == NULL) {
            const spriteinfo_t* sprite = brickdata[i]->data;
            const char* maskfile = brickdata[i]->maskfile ? brickdata[i]->maskfile : spriteinfo_source_file(sprite);
            rect_t source_rect = spriteinfo_source_rect(sprite);
            int frame_width = spriteinfo_frame_width(sprite);
            int frame_height = spriteinfo_frame_height(sprite);
            int flags = (brickdata[i]->type == BRK_CLOUD) ? CMF_CLOUDIFY : 0;

            if(mask == NULL || 0 != str_pathcmp(prev_maskfile, maskfile)) {
                if(mask != NULL) {
                    image_unlock(mask);
                    image_unload(mask);
                }
                mask = image_load(maskfile);
                image_lock(mask, "r");
                prev_maskfile = maskfile;
            }

            brickdata[i]->mask = collisionmask_create(
                mask,
                source_rect.x,
                source_rect.y,
                frame_width,
                frame_height,
                flags
            );
            if(brickdata[i]->role==BRR_COLLISION&&brickdata[i]->type==BRK_CLOUD)brickdata[i]->surface_mask=collisionmask_create(mask,source_rect.x,source_rect.y,frame_width,frame_height,0);
        }
    }

    if(mask != NULL) {
        image_unlock(mask);
        image_unload(mask);
    }

    /* creates the images of the masks */
    for(i = 0; i < brickdata_count; i++) {
        if(brickdata[i] != NULL && brickdata[i]->mask != NULL) {
            bricktype_t type = brickdata[i]->type;
            color_t color = (type == BRK_SOLID) ? color_rgb(255, 0, 0) : color_rgb(255, 255, 255);
            brickdata[i]->maskimg = collisionmask_to_image(brickdata[i]->mask, color);
        }
    }
}
/* Typed definition metadata and independent presentation flags. Signed: Atlas. */
brickrole_t brick_role_preview(int id){return brick_exists(id)?brickdata[id]->role:BRR_LEGACY;}
const char* brick_category_preview(int id){return brick_exists(id)?brickdata[id]->category:"";}
const char* brick_definition_preview(int id){return brick_exists(id)?brickdata[id]->definition:"";}
const char* brick_decoration_path(int id){return brick_exists(id)&&brickdata[id]->decoration_path?brickdata[id]->decoration_path:"";}
bool brick_palette_available(int id){return brick_exists(id)&&(!brickdata[id]->decoration_path||brickdata[id]->decoration_available);}
int brick_resolve_definition(const char* definition){
 if(!definition||!*definition)return -1;
 for(int i=0;i<brickdata_count;i++)if(brickdata[i]&&!strcmp(brickdata[i]->definition,definition))return i;
 return -1;
}
bool brick_role_visible(brickrole_t role,bool editor){return role>=BRR_LEGACY&&role<=BRR_DECORATION&&brick_role_visibility[role][editor?1:0];}
void brick_set_role_visible(brickrole_t role,bool editor,bool visible){if(role>=BRR_LEGACY&&role<=BRR_DECORATION)brick_role_visibility[role][editor?1:0]=visible;}
void brick_toggle_role_visible(brickrole_t role,bool editor){brick_set_role_visible(role,editor,!brick_role_visible(role,editor));}
uint64_t brick_placement_id(const brick_t* brick){return brick->placement_id;}
static size_t brick_uid_lower_bound(uint64_t id){
 size_t lo=0,hi=brick_reserved_count;
 while(lo<hi){size_t mid=lo+(hi-lo)/2;if(brick_reserved_ids[mid]<id)lo=mid+1;else hi=mid;}
 return lo;
}
void brick_reset_placement_ids(void){free(brick_reserved_ids);brick_reserved_ids=NULL;brick_reserved_count=brick_reserved_capacity=0;brick_placement_sequence=0;}
void brick_reserve_placement_id(uint64_t id){
 if(!id)return;
 size_t at=brick_uid_lower_bound(id);
 if(at<brick_reserved_count&&brick_reserved_ids[at]==id)return;
 if(brick_reserved_count==brick_reserved_capacity){brick_reserved_capacity=brick_reserved_capacity?brick_reserved_capacity*2:128;brick_reserved_ids=reallocx(brick_reserved_ids,brick_reserved_capacity*sizeof(*brick_reserved_ids));}
 memmove(brick_reserved_ids+at+1,brick_reserved_ids+at,(brick_reserved_count-at)*sizeof(*brick_reserved_ids));brick_reserved_ids[at]=id;brick_reserved_count++;
}
uint64_t brick_fresh_placement_id(void){
 while(brick_placement_sequence!=UINT64_MAX){uint64_t candidate=++brick_placement_sequence;size_t at=brick_uid_lower_bound(candidate);if(at==brick_reserved_count||brick_reserved_ids[at]!=candidate){brick_reserve_placement_id(candidate);return candidate;}}
 fatal_error("Brick placement identity space exhausted");return 0;
}
void brick_set_placement_id(brick_t* brick,uint64_t id){if(!id)fatal_error("Zero brick placement ID");brick->placement_id=id;brick_reserve_placement_id(id);}

#include "../bor/terrain_surface.inc"
#include "../bor/terrain_surface_test.inc"
