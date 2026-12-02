/*
 * Open Surge Engine
 * background.h - level background/foreground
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

#ifndef _BACKGROUND_H
#define _BACKGROUND_H

#include "../util/v2d.h"
#include "../core/image.h"
#include <stdbool.h>

typedef struct bgtheme_t bgtheme_t;

/* Registered compositions use copied descriptors and owned atlases. Signed: President. */
typedef struct BgProperties {
    v2d_t position,origin,parallax,velocity,scale;
    float tint[3],opacity;
    bool repeat_x,repeat_y,visible,foreground;
} BgProperties;
typedef struct BgFrame {int x,y,width,height;double seconds;} BgFrame;
typedef struct BgLayerSource {const char* id;image_t* atlas;const BgFrame* frames;int count;bool loop;BgProperties properties;} BgLayerSource;
/* Success transfers atlases; failure transfers nothing. Empty compositions are valid. */
bgtheme_t* background_create_managed(const char* fallback,const BgLayerSource*,int count,char* error,unsigned capacity);
bool background_is_managed(const bgtheme_t*);
unsigned long long background_resident_pixels(const bgtheme_t*);
/* Main-thread update boundary only, no held draws. Target may be legacy; candidate must be managed. No allocations at commit. */
bool background_managed_swap(bgtheme_t*,bgtheme_t*);
bool background_managed_copy_phase(bgtheme_t* destination,const bgtheme_t* source,const char* id);
bool background_managed_validate(const bgtheme_t*,const char* id,const BgProperties*);
bool background_managed_apply(bgtheme_t*,const char* id,const BgProperties*);
bool background_managed_probe(const bgtheme_t*,const char* id,BgProperties*,double* phase,v2d_t* motion);
bool background_managed_reset(bgtheme_t*,const char* id);
bool background_managed_advance(bgtheme_t*,double simulation_delta);
bool background_managed_budget_refused(const bgtheme_t*);
/* Transient editor state: never part of BgProperties, records or runtime visibility.
 * Managed stable IDs only; callers fence composition identity before copying. Signed: Mech. */
typedef struct BgEditorFlags {bool hidden,solo,locked;} BgEditorFlags;
typedef struct BgEditorRect {float x,y,width,height;} BgEditorRect;
void background_editor_mode(bgtheme_t*,bool enabled);
bool background_editor_get_flags(const bgtheme_t*,const char* id,BgEditorFlags*);
bool background_editor_set_flags(bgtheme_t*,const char* id,const BgEditorFlags*);
void background_editor_clear_flags(bgtheme_t*);
void background_editor_copy_flags(bgtheme_t* destination,const bgtheme_t* source);
/* Coordinates are pre-zoom native screen pixels, not world/window coordinates.
 * Rect ignores visibility/lock so a selected layer can always be recovered.
 * Pick follows rendered order/budget, ignores hidden/locked layers and uses
 * half-open image bounds. Both use the renderer's current animation frame. */
bool background_editor_rect(const bgtheme_t*,const char* id,v2d_t camera,v2d_t view_size,v2d_t near_point,BgEditorRect*);
bool background_editor_pick(const bgtheme_t*,v2d_t camera,v2d_t view_size,v2d_t point,char* id,unsigned capacity);

bgtheme_t* background_load(const char *filepath); /* loads a bg/fg theme from a .bg file */
bgtheme_t* background_unload(bgtheme_t *bgtheme); /* unloads the bg/fg theme */

void background_update(bgtheme_t *bgtheme); /* updates the given theme */
void background_render_bg(bgtheme_t *bgtheme, v2d_t camera_position); /* renders the background */
void background_render_fg(bgtheme_t *bgtheme, v2d_t camera_position); /* renders the foreground */

const char* background_filepath(const bgtheme_t *bgtheme); /* get the filepath of the background */
int background_number_of_bg_layers(const bgtheme_t* bgtheme); /* number of background layers */
int background_number_of_fg_layers(const bgtheme_t* bgtheme); /* number of foreground layers */

#endif