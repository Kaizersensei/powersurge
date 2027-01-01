/*
 * Open Surge Engine
 * brick.h - brick module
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

#ifndef _BRICK_H
#define _BRICK_H

#include <stdint.h>
#include "../util/v2d.h"
#include "../core/color.h"

/* Logical roles do not change terrain routes or rendering order. Signed: Atlas. */
struct brick_t;
typedef enum { BRR_LEGACY, BRR_COLLISION, BRR_DECORATION } brickrole_t;
brickrole_t brick_role_preview(int id);
int brick_palette_order(int id);
const char* brick_shape_group(int id);
int brick_z_override(const struct brick_t*);
void brick_set_z_override(struct brick_t*,int);
/* Relocation is restricted to non-moving decorations. */
bool brick_set_decoration_position(struct brick_t*,int,int);
double brick_brightness(const struct brick_t*);
double brick_opacity(const struct brick_t*);
void brick_set_opacity(struct brick_t*,double);
void brick_set_brightness(struct brick_t*,double);
const char* brick_texture(const struct brick_t*);
bool brick_set_texture(struct brick_t*,const char*);
bool brick_surface_set_light(double,double);
bool brick_has_surface(const struct brick_t*);
int brick_texture_count(void);
const char* brick_texture_id(int);
const char* brick_texture_label(int);
const struct image_t* brick_texture_preview(int);
void brick_surface_test_tick(void);
const char* brick_category_preview(int id);
const char* brick_definition_preview(int id);
int brick_resolve_definition(const char* definition);
bool brick_role_visible(brickrole_t role, bool editor);
void brick_set_role_visible(brickrole_t role, bool editor, bool visible);
void brick_toggle_role_visible(brickrole_t role, bool editor);
uint64_t brick_placement_id(const struct brick_t* brick);
void brick_reset_placement_ids(void);
uint64_t brick_fresh_placement_id(void);
void brick_reserve_placement_id(uint64_t id);
void brick_set_placement_id(struct brick_t* brick, uint64_t id);

/* brick type */
enum bricktype_t
{
    BRK_PASSABLE,       /* passable bricks */
    BRK_SOLID,       /* solid bricks (floors, walls, etc) */
    BRK_CLOUD           /* clouds (one-way platforms) */
};

/* brick behavior */
enum brickbehavior_t {
    BRB_DEFAULT,        /* static bricks */
    BRB_CIRCULAR,       /* bricks with elliptical movement */
    BRB_BREAKABLE,      /* bricks that can be broken by rolling on them */
    BRB_FALL,           /* bricks that are broken once you step on them */
    BRB_SMASHABLE,      /* bricks that can be broken by jumping on them */
    BRB_FLOAT,          /* floating bricks */
    BRB_PENDULAR,       /* pendular bricks */
    BRB_MARKER          /* markers are only rendered in the editor */
};

/* brick layer (loop system) */
enum bricklayer_t {
    BRL_DEFAULT,
    BRL_GREEN,
    BRL_YELLOW
};

/* brick flipping (mirroring) */
enum brickflip_t {
    BRF_NOFLIP = 0x0,
    BRF_HFLIP = 0x1,
    BRF_VFLIP = 0x2,
    BRF_VHFLIP = 0x3,
    BRF_ROT90 = 0x4,
    BRF_ROT180 = 0x8,
    BRF_ROT270 = 0xC,
    BRF_ROT_MASK = 0xC,
    BRF_DEPTH_CARD = 0x10 /* Graphite: visual yaw after the flat stamp transform */
};

/* forward declarations */
struct actor_t;
struct player_t;
struct obstacle_t;
struct brickdata_t;
struct brick_t;
struct image_t;

/* typedefs */
typedef struct brick_t brick_t;
typedef struct brick_list_t brick_list_t;
typedef enum bricktype_t bricktype_t;
typedef enum brickbehavior_t brickbehavior_t;
typedef enum bricklayer_t bricklayer_t;
typedef enum brickflip_t brickflip_t;

/* linked list of bricks */
struct brick_list_t {
    brick_t *data;
    brick_list_t *next;
};

/* brickset: theme interface */
void brickset_load(const char *filename); /* loads a brickset */
void brickset_unload(); /* unloads the current brickset */
int brickset_size(); /* number of bricks */
int brickset_loaded(); /* is a brickset loaded? */

/* brick interface */
brick_t* brick_create_with_placement_id(int id, v2d_t position, bricklayer_t layer, brickflip_t flip, uint64_t uid);
brick_t* brick_create(int id, v2d_t position, bricklayer_t layer, brickflip_t flip_flags); /* creates a new brick */
brick_t* brick_destroy(brick_t *brk); /* destroys an existing brick */
void brick_update(brick_t *brk, struct player_t** team, int team_size); /* updates a brick */
void brick_render(brick_t *brk, v2d_t camera_position); /* renders a brick */
void brick_render_debug(brick_t *brk, v2d_t camera_position); /* renders a brick (editor) */
void brick_render_mask(const brick_t *brk, v2d_t camera_position); /* renders the mask of a brick */
void brick_render_path(const brick_t *brk, v2d_t camera_position); /* renders the path of a moving brick (editor) */

/* brick properties & operations */
int brick_id(const brick_t* brk); /* brick id (its number in the brickset) */
bricktype_t brick_type(const brick_t* brk); /* brick type */
brickbehavior_t brick_behavior(const brick_t* brk); /* brick behavior */
bricklayer_t brick_layer(const brick_t* brk); /* brick layer */
bool brick_set_decoration_orientation(brick_t* brk, brickflip_t orientation);
brickflip_t brick_flip(const brick_t* brk); /* brick flip status */
const struct image_t* brick_image(const brick_t *brk); /* returns the image of the brick */
const struct obstacle_t* brick_obstacle(const brick_t* brk); /* returns the obstacle associated with this brick (may be NULL) */
float brick_zindex(const brick_t* brk); /* brick zindex */
v2d_t brick_position(const brick_t* brk); /* authored world position */
int brick_depth_step(const brick_t* brk);
void brick_set_depth_step(brick_t* brk, int step);
v2d_t brick_layer_offset(const brick_t* brk, v2d_t camera);
v2d_t brick_render_position(const brick_t* brk, v2d_t camera);
v2d_t brick_decoration_offset(float z, v2d_t camera);
v2d_t brick_spawnpoint(const brick_t* brk); /* brick spawn point */
void brick_project_card(v2d_t camera, float x, float width);
bool brick_decoration_hit(const brick_t* brk, v2d_t camera, v2d_t point);
void brick_decoration_bounds(const brick_t* brk, v2d_t camera, v2d_t* origin, v2d_t* size);
v2d_t brick_size(const brick_t* brk); /* brick size, in pixels */
void brick_kill(brick_t* brk); /* kills a brick */
int brick_is_alive(const brick_t* brk); /* checks if a brick is alive */
bool brick_has_movement_path(const brick_t* brk); /* checks if a brick has a movement path */
bool brick_has_mask(const brick_t* brk); /* checks if a brick has a collision mask */

/* brick utilities */
int brick_exists(int id); /* does a brick with the given id exist in the brickset? */
color_t brick_util_layercolor(bricklayer_t layer);
bricklayer_t brick_util_layercode(const char *name);
brickflip_t brick_util_flipcode(const char* str);
const char* brick_util_typename(bricktype_t type); /* type name */
const char* brick_util_behaviorname(brickbehavior_t behavior); /* behavior name */
const char* brick_util_layername(bricklayer_t layer); /* layer name */
const char* brick_util_flipstr(brickflip_t flip); /* flip string */
int brick_image_flags(brickflip_t flip); /* convert flags: brick flip to image flip */
int brick_refresh_decorations(void);
bool brick_palette_available(int id);
const char* brick_decoration_path(int id); /* project-relative image path for folder decorations */
const struct image_t* brick_palette_thumbnail(int id);
const struct image_t* brick_image_preview(int id); /* image of the brick having the given id (may be NULL) */
bricktype_t brick_type_preview(int id); /* the type of the brick having the given id */
brickbehavior_t brick_behavior_preview(int id); /* the behavior of the brick having the given id */
float brick_zindex_preview(int id); /* the zindex of the brick having the given id */

#endif
