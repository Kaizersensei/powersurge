#include "../editor_shell/shell.h"
/*
 * Open Surge Engine
 * video.c - video manager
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

#define ALLEGRO_UNSTABLE /* al_x_set_initial_icon(), al_clear_keyboard_state() */
#include <allegro5/allegro.h>
#include <allegro5/allegro_image.h>
#include <allegro5/allegro_primitives.h>
#include <allegro5/allegro_font.h>
#include <allegro5/allegro_memfile.h>
#include <allegro5/allegro_opengl.h>

#if defined(ALLEGRO_UNIX)
# include <allegro5/allegro_x.h>
#elif defined(ALLEGRO_WINDOWS)
# include <allegro5/allegro_windows.h>
# include "../misc/resource.h"
#endif

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include "video.h"
#include "../vector_terrain/frame_metrics.h"
#include "../labs/portable.h"
#include "../vector_terrain/scene.h"
#include "../presentation/video_presentation.h"
#include "image.h"
#include "shader.h"
#include "engine.h"
#include "timer.h"
#include "logfile.h"
#include "global.h"
#include "font.h"
#include "lang.h"
#include "asset.h"
#include "config.h"
#include "../util/util.h"
#include "../util/stringutil.h"
#include "../util/fps.h"
#include "../entities/mobilegamepad.h"

#ifndef WANT_GLES
#define WANT_GLES 0
#endif

#if !(WANT_GLES) && defined(__ANDROID__)
# error "Compile-time option WANT_GLES is required on Android"
#endif

/* Display (window) */
#define DEFAULT_WINDOW_TITLE (GAME_TITLE " " POWERSURGE_VERSION_STRING)
static char window_title[256] = DEFAULT_WINDOW_TITLE;
static ALLEGRO_DISPLAY* display = NULL; /* game window */
static bool create_display(int width, int height);
static void destroy_display();
static void reconfigure_display();
static void constrain_window(void);
static void fit_client_size(int* width,int* height);
static void compute_display_transform(ALLEGRO_TRANSFORM* transform);
static void set_display_icon(ALLEGRO_DISPLAY* display);
static void a5_handle_video_event(const ALLEGRO_EVENT* event, void* data);
static int get_display_adapter(ALLEGRO_DISPLAY* display);
static struct {
    bool valid;
    int x,y,width,height;
    videoresolution_t resolution;
#if defined(ALLEGRO_WINDOWS)
    WINDOWPLACEMENT placement;
#endif
} windowed_restore;



/* Backbuffer */
#define USE_ROUNDROBIN_BACKBUFFER 1 /* use a small pool of FBOs in a round-robin fashion? */
#define DEFAULT_SCREEN_WIDTH  426 /* this is set on stone! Picked a 16:9 resolution */
#define DEFAULT_SCREEN_HEIGHT 240
static int game_screen_width = DEFAULT_SCREEN_WIDTH; /* the width of the backbuffer during regular gameplay (i.e., not in the level editor) */
static int game_screen_height = DEFAULT_SCREEN_HEIGHT; /* the height of the backbuffer during regular gameplay */
static image_t* backbuffer[2] = { NULL, NULL };
static int backbuffer_index = 0; /* round-robin backbuffer: 0 = primary; 1 = secondary */
static bool create_backbuffer();
static void destroy_backbuffer();
static void reconfigure_backbuffer();
static void compute_screen_size(videomode_t mode, int* screen_width, int* screen_height);


/* OpenGL-specific */
ALLEGRO_DEFINE_PROC_TYPE(void, fun_glinvalidateframebuffer_t, (GLenum, GLsizei, const GLenum*));
ALLEGRO_DEFINE_PROC_TYPE(void, fun_glclear_t, (GLbitfield));
ALLEGRO_DEFINE_PROC_TYPE(void, fun_glclearcolor_t, (GLfloat, GLfloat, GLfloat, GLfloat));
ALLEGRO_DEFINE_PROC_TYPE(void, fun_glcleardepth_t, (GLdouble));
ALLEGRO_DEFINE_PROC_TYPE(void, fun_glflush_t, (void));
ALLEGRO_DEFINE_PROC_TYPE(const GLubyte*, fun_glgetstring_t, (GLenum));
ALLEGRO_DEFINE_PROC_TYPE(GLenum, fun_glgeterror_t, (void));
static fun_glinvalidateframebuffer_t _glInvalidateFramebuffer = NULL;
static fun_glclear_t _glClear = NULL;
static fun_glclearcolor_t _glClearColor = NULL;
static fun_glcleardepth_t _glClearDepth = NULL;
static fun_glflush_t _glFlush = NULL;
static fun_glgetstring_t _glGetString = NULL;
static fun_glgeterror_t _glGetError = NULL;
static void import_opengl_symbols();
static const char* get_opengl_error();


/* Video settings */
static struct {

    /* current resolution */
    videoresolution_t resolution;

    /* current mode */
    videomode_t mode;

    /* current quality */
    videoquality_t quality;

    /* fullscreen mode? */
    bool is_fullscreen;

    /* immersive mode? */
    bool is_immersive;

    /* should we display the FPS counter? */
    bool is_fps_visible;

} settings = {
    .resolution = VIDEORESOLUTION_1X,
    .mode = VIDEOMODE_DEFAULT,
    .quality = VIDEOQUALITY_MEDIUM,
    .is_fullscreen = false,
    .is_immersive = false,
    .is_fps_visible = false,
};


/* Console */
#define CONSOLE_MAX_ENTRIES       30
#define CONSOLE_MESSAGE_TIMEOUT   5.0 /* in seconds */
#define CONSOLE_MESSAGE_MAXSIZE   256
static struct {

    /* entries */
    struct {
        char message[CONSOLE_MESSAGE_MAXSIZE];
        double expire_time;
    } entry[CONSOLE_MAX_ENTRIES];

    /* index of the first empty entry */
    int head;

    /* font */
    ALLEGRO_FONT* font;

} console = {
    .head = 0,
    .font = NULL
};
static void init_console();
static void release_console();
static void print_to_console(const char* message);
static void render_console();


/* Loading screen */
static const char LOADING_FONT[] = "Loading";
static const char LOADING_TEXT[] = "$LOADING_TEXT";
static const char LOADING_IMAGE[] = "images/loading.png";


/* Misc */
static const char* RESOLUTION_NAME[] = {
    [VIDEORESOLUTION_1X] = "1x",
    [VIDEORESOLUTION_2X] = "2x",
    [VIDEORESOLUTION_3X] = "3x",
    [VIDEORESOLUTION_4X] = "4x"
};

static const char* VIDEOMODE_NAME[] = {
    [VIDEOMODE_DEFAULT] = "default",
    [VIDEOMODE_FILL] = "fill",
    [VIDEOMODE_BESTFIT] = "best-fit"
};

static const char* VIDEOQUALITY_NAME[] = {
    [VIDEOQUALITY_LOW] = "low",
    [VIDEOQUALITY_MEDIUM] = "medium",
    [VIDEOQUALITY_HIGH] = "high"
};

#define DRAW_TEXT(x, y, flags, fmt, ...) DRAW_COLORED_TEXT((x), (y), (flags), al_map_rgb(255, 255, 255), (fmt), __VA_ARGS__)

#define DRAW_COLORED_TEXT(x, y, flags, color, fmt, ...) do { \
    al_draw_textf(console.font, al_map_rgb(0, 0, 0), (x) + 1.0f, (y) + 1.0f, (flags) | ALLEGRO_ALIGN_INTEGER, (fmt), __VA_ARGS__); \
    al_draw_textf(console.font, al_map_rgb(0, 0, 0), (x) + 0.0f, (y) + 1.0f, (flags) | ALLEGRO_ALIGN_INTEGER, (fmt), __VA_ARGS__); \
    al_draw_textf(console.font, (color), (x), (y), (flags) | ALLEGRO_ALIGN_INTEGER, (fmt), __VA_ARGS__); \
} while(0)

#define FONT_SCALE() (( \
    al_get_display_width(display) >= 2 * game_screen_width && \
    al_get_display_height(display) >= 2 * game_screen_height \
) ? 2 : 1)

#define LOG(...)    logfile_message("Video - " __VA_ARGS__)
#define FATAL(...)  fatal_error("Video - " __VA_ARGS__)

/* Windows policy callbacks run on Allegro's window thread; flags are interlocked. Signed: President. */
#if defined(ALLEGRO_WINDOWS)
static volatile LONG window_transition=0,window_fullscreen=0;
static bool fit_outer_rect(RECT* rect,const RECT* work){
    LONG width=(LONG)min((int64_t)work->right-work->left,max(1,(int64_t)rect->right-rect->left));
    LONG height=(LONG)min((int64_t)work->bottom-work->top,max(1,(int64_t)rect->bottom-rect->top));
    if(width<1||height<1)return false;RECT before=*rect;
    rect->left=max(work->left,min(rect->left,work->right-width));rect->top=max(work->top,min(rect->top,work->bottom-height));rect->right=rect->left+width;rect->bottom=rect->top+height;
    return memcmp(&before,rect,sizeof before)!=0;
}
static bool work_for_rect(const RECT* rect,RECT* work){MONITORINFO info={.cbSize=sizeof info};if(!GetMonitorInfoW(MonitorFromRect(rect,MONITOR_DEFAULTTONEAREST),&info))return false;*work=info.rcWork;return work->right>work->left&&work->bottom>work->top;}
static bool ordinary_window(HWND window){return !InterlockedCompareExchange(&window_transition,0,0)&&!InterlockedCompareExchange(&window_fullscreen,0,0)&&!IsZoomed(window)&&!IsIconic(window);}
static bool window_policy_callback(ALLEGRO_DISPLAY* owner,UINT message,WPARAM wparam,LPARAM lparam,LRESULT* result,void* userdata){
    HWND window=al_get_win_window_handle(owner);if(!ordinary_window(window))return false;
    RECT current,work;if(!GetWindowRect(window,&current))return false;
    if(message==WM_WINDOWPOSCHANGING){WINDOWPOS* pos=(WINDOWPOS*)lparam;int width=(pos->flags&SWP_NOSIZE)?current.right-current.left:pos->cx,height=(pos->flags&SWP_NOSIZE)?current.bottom-current.top:pos->cy;int x=(pos->flags&SWP_NOMOVE)?current.left:pos->x,y=(pos->flags&SWP_NOMOVE)?current.top:pos->y;RECT proposed={x,y,x+max(1,width),y+max(1,height)};
        const RECT* monitor_rect=((pos->flags&SWP_NOMOVE)||(x==current.left&&y==current.top))?&current:&proposed;
        if(work_for_rect(monitor_rect,&work)&&fit_outer_rect(&proposed,&work)){pos->x=proposed.left;pos->y=proposed.top;pos->cx=proposed.right-proposed.left;pos->cy=proposed.bottom-proposed.top;pos->flags&=~(SWP_NOMOVE|SWP_NOSIZE);}
    }else if(message==WM_GETMINMAXINFO&&work_for_rect(&current,&work)){MINMAXINFO* info=(MINMAXINFO*)lparam;info->ptMaxTrackSize.x=work.right-work.left;info->ptMaxTrackSize.y=work.bottom-work.top;}
    else if((message==WM_SETTINGCHANGE||message==WM_DISPLAYCHANGE)&&work_for_rect(&current,&work)&&fit_outer_rect(&current,&work))SetWindowPos(window,NULL,current.left,current.top,current.right-current.left,current.bottom-current.top,SWP_NOZORDER|SWP_NOACTIVATE);
    (void)wparam;(void)result;(void)userdata;return false;
}
#endif
static void constrain_window(void){
#if defined(ALLEGRO_WINDOWS)
    if(!display)return;HWND window=al_get_win_window_handle(display);if(!ordinary_window(window))return;RECT rect,work;if(GetWindowRect(window,&rect)&&work_for_rect(&rect,&work)&&fit_outer_rect(&rect,&work))SetWindowPos(window,NULL,rect.left,rect.top,rect.right-rect.left,rect.bottom-rect.top,SWP_NOZORDER|SWP_NOACTIVATE);
#endif
}
static void fit_client_size(int* width,int* height){
#if defined(ALLEGRO_WINDOWS)
    RECT outer,client,work;HWND window=al_get_win_window_handle(display);
    if(GetWindowRect(window,&outer)&&GetClientRect(window,&client)){
        int chrome_x=max(0,(outer.right-outer.left)-(client.right-client.left)),chrome_y=max(0,(outer.bottom-outer.top)-(client.bottom-client.top));
        /* Allegro may temporarily restore onto its creation adapter. Fit against the saved destination, not that intermediate rectangle. */
        RECT target=outer;if(windowed_restore.valid){target.left=windowed_restore.x;target.top=windowed_restore.y;target.right=target.left+windowed_restore.width+chrome_x;target.bottom=target.top+windowed_restore.height+chrome_y;}
        if(work_for_rect(&target,&work)){*width=min(max(1,*width),max(1,work.right-work.left-chrome_x));*height=min(max(1,*height),max(1,work.bottom-work.top-chrome_y));}
    }
#else
    int adapter=get_display_adapter(display);ALLEGRO_MONITOR_INFO info;if(adapter>=0&&al_get_monitor_info(adapter,&info)){*width=min(max(1,*width),info.x2-info.x1);*height=min(max(1,*height),info.y2-info.y1);}
#endif
}

static void render_fps();
static void render_texts();
static bool use_default_shader();






/* -------------------- public stuff -------------------- */





/*
 * video_init()
 * Initializes the video manager
 */
void video_init()
{
    LOG("Initializing the video manager...");

    /* initialize Allegro */
    if(!al_is_image_addon_initialized()) {
        if(!al_init_image_addon())
            FATAL("Can't initialize Allegro's image addon");
    }

    if(!al_is_primitives_addon_initialized()) {
        if(!al_init_primitives_addon())
            FATAL("Can't initialize Allegro's primitives addon");
    }

    if(!al_is_font_addon_initialized()) {
        if(!al_init_font_addon()) /* initialize the font addon before creating the console font */
            FATAL("Can't initialize Allegro's font addon");
    }

    al_inhibit_screensaver(true);

    /* load the default video settings */
    settings.mode = VIDEOMODE_DEFAULT;
    game_screen_width = config_video_screen_width(DEFAULT_SCREEN_WIDTH);
    game_screen_height = config_video_screen_height(DEFAULT_SCREEN_HEIGHT);
    str_cpy(window_title, config_game_title(DEFAULT_WINDOW_TITLE), sizeof(window_title));

    /* create the display */
    if(!create_display(game_screen_width, game_screen_height))
        FATAL("Failed to create a %dx%d display. %s", game_screen_width, game_screen_height, get_opengl_error());

    /* create the backbuffer */
    if(!create_backbuffer())
        FATAL("Failed to create the backbuffer. %s", get_opengl_error());

    /* import OpenGL symbols */
    import_opengl_symbols();

    /* now that we have a display (i.e., a valid OpenGL context) and the
       OpenGL symbols, let's log a few more things */
    if(_glGetString != NULL) {
        LOG("GL version: %s", (const char*)_glGetString(GL_VERSION));
        LOG("GL vendor: %s", (const char*)_glGetString(GL_VENDOR));
        LOG("GL renderer: %s", (const char*)_glGetString(GL_RENDERER));
    }

    /* log & validate OpenGL version */
    if(video_is_using_gles()) {
        LOG("OpenGL ES version 0x%08x", al_get_opengl_version());
        if(al_get_opengl_version() < 0x02000000u)
            FATAL("OpenGL ES 2.0 or later is required to run the game");
    }
    else {
        LOG("OpenGL version 0x%08x", al_get_opengl_version());
        if(al_get_opengl_version() < 0x02010000u)
            FATAL("OpenGL 2.1 or later is required to run the game");
    }

    /* initialize the FPS counter */
    fps_init();

    /* initialize the console */
    init_console();

    /* initialize the shader system */
    shader_init();
    if(!use_default_shader())
        FATAL("Failed to use the default shader. %s", get_opengl_error());
}

/*
 * video_release()
 * Releases the video manager
 */
void video_release()
{
    bsl_shell_shutdown();
    LOG("Releasing the video manager...");

    /* release the shader system */
    shader_release();

    /* release the console */
    release_console();

    /* release the FPS counter */
    fps_release();

    /* destroy the backbuffer */
    destroy_backbuffer();

    /* destroy the display */
    destroy_display();
}

/*
 * video_render()
 * Updates the video manager and the screen
 * An optional callback may be used to render an overlay in window space (not screen space)
 */
void video_render(void (*render_overlay)())
{
    ALLEGRO_TRANSFORM display_transform;
    ALLEGRO_TRANSFORM identity_transform;

    /* compute an appropriate transform */
    al_identity_transform(&identity_transform);
    compute_display_transform(&display_transform);

    /* hint the graphics driver that we no longer need the depth buffer
       just before switching the target bitmap */
    if(_glInvalidateFramebuffer != NULL) {
        static const GLenum attachments[1] = { GL_DEPTH_ATTACHMENT };
        _glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, attachments);
    }
    else
        al_clear_depth_buffer(1);

    /* copy our backbuffer to the display backbuffer */
    al_set_target_bitmap(al_get_backbuffer(display));
    al_use_transform(&display_transform);
#if USE_ROUNDROBIN_BACKBUFFER
#if 1
        /* render the current frame */
        al_draw_bitmap(IMAGE2BITMAP(backbuffer[backbuffer_index]), 0.0f, 0.0f, 0);
#else
        /* render the previous frame */
        al_draw_bitmap(IMAGE2BITMAP(backbuffer[1-backbuffer_index]), 0.0f, 0.0f, 0);
#endif
#else
        al_draw_bitmap(IMAGE2BITMAP(backbuffer[backbuffer_index]), 0.0f, 0.0f, 0);
#endif
    al_use_transform(&identity_transform);

    /* render stuff in window space */
    if(render_overlay != NULL)
        render_overlay();
    render_texts();

    /* Shared editor renders at display resolution, above engine overlays. */
    bsl_shell_render();
    /* flip display */
    double flip_begin = al_get_time();
    al_flip_display();
    ps_perf_add(PS_FLIP, al_get_time()-flip_begin);

    /* update the FPS counter */
    fps_update();

    /* OpenGL: clear values */
    if(_glClearColor != NULL)
        _glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    if(_glClearDepth != NULL)
        _glClearDepth(1.0);

    /* clearing just after flipping may provide a slight performance increase
       in some drivers */
    if(_glClear != NULL)
        _glClear(GL_COLOR_BUFFER_BIT);
    else
        al_clear_to_color(al_map_rgba_f(0.0f, 0.0f, 0.0f, 0.0f));

#if USE_ROUNDROBIN_BACKBUFFER
    /* use a round-robin scheme for a (possible) performance improvement,
       in an attempt to avoid pipeline stalling */
    backbuffer_index = 1 - backbuffer_index;
#endif

    /* restore our backbuffer */
    al_set_target_bitmap(IMAGE2BITMAP(backbuffer[backbuffer_index]));

    /* it's a good idea to call glClear() just after glBindFramebuffer() in
       some tiled architectures (mobile) */
    if(_glClear != NULL) {
        /* clear color & depth buffers in a single call */
        _glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }
    else {
        /* Allegro should call glClear() behind the scenes */
        al_clear_to_color(al_map_rgba_f(0.0f, 0.0f, 0.0f, 0.0f));
        al_clear_depth_buffer(1);
    }

    /*

    See also:
    https://community.arm.com/arm-community-blogs/b/graphics-gaming-and-vr-blog/posts/mali-performance-2-how-to-correctly-handle-framebuffers

    */
}

/*
 * video_set_resolution()
 * Set the resolution, which controls the size of the window
 */
void video_set_resolution(videoresolution_t resolution)
{
    LOG("Changing the video resolution to %s", RESOLUTION_NAME[(int)resolution]);
    settings.resolution = resolution;
    reconfigure_display();
}

/*
 * video_get_resolution()
 * Get the current resolution
 */
videoresolution_t video_get_resolution()
{
    return settings.resolution;
}

/*
 * video_best_fit_resolution()
 * Compute the best fit resolution for the user
 */
videoresolution_t video_best_fit_resolution()
{
    ALLEGRO_MONITOR_INFO info;
    int adapter;

    /* pick the best adapter */
    if(display == NULL || (adapter = get_display_adapter(display)) < 0)
        adapter = 0;

    /* pick the best resolution */
    if(al_get_monitor_info(adapter, &info)) {
        int desktop_width = info.x2 - info.x1;
        int desktop_height = info.y2 - info.y1;

        if(desktop_width > 4 * game_screen_width && desktop_height > 4 * game_screen_height)
            return VIDEORESOLUTION_4X;
        else if(desktop_width > 3 * game_screen_width && desktop_height > 3 * game_screen_height)
            return VIDEORESOLUTION_3X;
        else if(desktop_width > 2 * game_screen_width && desktop_height > 2 * game_screen_height)
            return VIDEORESOLUTION_2X;
        else
            return VIDEORESOLUTION_1X;
    }

    /* if the monitor info is unavailable, return a safe guess */
    return VIDEORESOLUTION_2X;
}

/*
 * video_set_fullscreen()
 * Enable/disable fullscreen
 */
void video_set_fullscreen(bool fullscreen)
{
    if(display != NULL && fullscreen == !!(al_get_display_flags(display) & ALLEGRO_FULLSCREEN_WINDOW) && !(windowed_restore.valid&&!fullscreen)) {
        settings.is_fullscreen=fullscreen;
        if(!fullscreen)constrain_window();
        return;
    }
    LOG("%s fullscreen", fullscreen ? "Enabling" : "Disabling");
    settings.is_fullscreen = fullscreen;

    reconfigure_display();
}

/*
 * video_is_fullscreen()
 * Are we in fullscreen mode?
 */
bool video_is_fullscreen()
{
    return settings.is_fullscreen;
}

/*
 * video_set_immersive()
 * Enable/disable immersive mode
 */
void video_set_immersive(bool immersive)
{
    bool changed_mode = (settings.is_immersive != immersive);

    /* log */
    if(changed_mode)
        LOG("%s immersive mode", immersive ? "Enabling" : "Disabling");

#if defined(__ANDROID__)

    /* Android-only */

    /* If the engine is being restarted, changing the display flag below causes
       an AllegroActivity.nativeOnChange() call, which in turn triggers an
       ALLEGRO_EVENT_DISPLAY_RESIZE event. Allegro will wait on the main thread
       until the game calls al_acknowledge_resize(), but by that time we'll be
       trying to destroy the display. Allegro will call postDestroySurface(),
       which intends to make the main thread call destroySurface(). The latter
       will never be called, because Allegro is waiting on the main thread.
       Since destroySurface() is not called, AllegroSurface.surfaceDestroyed()
       isn't called either. Therefore, AllegroSurface.nativeOnDestroy() won't
       ever be called and Allegro will freeze on android_destroy_display().
       It will be waiting both on the main thread and in the game thread.
       This causes the game to freeze. Tested with Allegro 5.2.9. */
    if(engine_is_init() && !engine_must_quit() && !engine_must_restart(NULL)) {

        /* change the display flag */
        al_set_display_flag(display, ALLEGRO_FRAMELESS, immersive);

        /* restore the default shader */
        if(changed_mode) {
            if(!use_default_shader())
                LOG("Can't set the default shader. %s", get_opengl_error());
        }

    }
    else {
        LOG("ERROR: can't change the immersive mode!");
        return;
    }

#else

    /* the immersive mode is unavailable in this platform */

#endif

    /* update the internal flag */
    settings.is_immersive = immersive;
}

/*
 * video_is_immersive()
 * Are we in immersive mode?
 */
bool video_is_immersive()
{
    return settings.is_immersive;
}

/*
 * video_set_mode()
 * Set the video mode
 */
void video_set_mode(videomode_t mode)
{
    /* no need to change anything */
    if(mode == settings.mode)
        return;

    /* change the video mode */
    LOG("Setting the video mode to %s", VIDEOMODE_NAME[mode]);
    settings.mode = mode;
    reconfigure_backbuffer();
}

/*
 * video_get_mode()
 * Get the current video mode
 */
videomode_t video_get_mode()
{
    return settings.mode;
}

/*
 * video_set_quality()
 * Set the video quality
 */
void video_set_quality(videoquality_t quality)
{
    /* no need to change anything */
    if(quality == settings.quality)
        return;

    /* change the video quality */
    LOG("Setting the video quality to %s", VIDEOQUALITY_NAME[quality]);
    settings.quality = quality;

    /* maybe we will or won't need a depth buffer */
    reconfigure_backbuffer();
}

/*
 * video_get_quality()
 * Get the current video quality
 */
videoquality_t video_get_quality()
{
    return settings.quality;
}

/*
 * video_set_fps_visible()
 * Shows/hides the FPS counter
 */
void video_set_fps_visible(bool visible)
{
    LOG("%s the FPS counter", visible ? "Enabling" : "Disabling");
    settings.is_fps_visible = visible;
}

/*
 * video_is_fps_visible()
 * Is the FPS counter visible?
 */
bool video_is_fps_visible()
{
    return settings.is_fps_visible;
}

/*
 * video_get_screen_size()
 * Returns the size of the backbuffer
 */
static v2d_t world_view_size = {0, 0};
void video_set_world_view_size(v2d_t size)
{
    world_view_size = size;
}

v2d_t video_get_screen_size()
{
    if(world_view_size.x > 0 && world_view_size.y > 0) return world_view_size;
    int screen_width = game_screen_width;
    int screen_height = game_screen_height;

    compute_screen_size(settings.mode, &screen_width, &screen_height);

    return v2d_new(screen_width, screen_height);
}

/*
 * video_get_window_size()
 * Returns the window size
 */
v2d_t video_get_window_size()
{
    if(display != NULL)
        return v2d_new(al_get_display_width(display), al_get_display_height(display));
    else
        return v2d_new(game_screen_width, game_screen_height);
}

/*
 * video_get_backbuffer()
 * Returns a pointer to the backbuffer
 */
image_t* video_get_backbuffer()
{
    return backbuffer[backbuffer_index];
}

/*
 * video_showmessage()
 * Displays a text message in the built-in console
 */
void video_showmessage(const char *fmt, ...)
{
    char message[CONSOLE_MESSAGE_MAXSIZE];
    va_list args;

    va_start(args, fmt);
    vsnprintf(message, sizeof(message), fmt, args);
    va_end(args);

    print_to_console(message);
}

/*
 * video_clearmessages()
 * Clears the built-in console
 */
void video_clearmessages()
{
    for(int i = 0; i < CONSOLE_MAX_ENTRIES; i++)
        print_to_console("");
}

/*
 * video_display_loading_screen()
 * Displays a loading screen
 */
void video_display_loading_screen()
{
    video_display_loading_screen_ex(NAN);
}

/*
 * video_display_loading_screen_ex()
 * Displays a loading screen with a progress bar
 * 0 <= progress <= 1
 */
void video_display_loading_screen_ex(double progress)
{
    /* Owned movie presentation; classic screen remains fallback. Signed: Atlas. */
    if(bsl_presentation_loading_frame(progress))
        return;
    const image_t *img = image_load(LOADING_IMAGE);
    v2d_t camera = v2d_multiply(video_get_screen_size(), 0.5f);

    /* prepare the font */
    font_t* fnt = font_create(LOADING_FONT);
    font_set_align(fnt, FONTALIGN_CENTER);
    font_set_text(fnt, "%s", LOADING_TEXT);
    font_set_position(fnt, v2d_subtract(camera, v2d_new(0, font_get_textsize(fnt).y / 2)));

    /* make sure we're using the default shader */
    use_default_shader();

    /* render the loading screen */
    image_clear(color_rgb(0, 0, 0));
    image_draw(img, (VIDEO_SCREEN_W - image_width(img)) / 2, (VIDEO_SCREEN_H - image_height(img)) / 2, IF_NONE);
    font_render(fnt, camera);

    /* render the progress bar */
    if(!isnan(progress)) {
        double p = clip(progress, 0.0, 1.0);
        int progress_height = VIDEO_SCREEN_H / 60;
        color_t progress_fgcolor = color_rgb(255, 0, 0);
        color_t progress_bgcolor = color_rgba(0, 0, 0, 128);

        image_rectfill(0, 0, VIDEO_SCREEN_W, progress_height, progress_bgcolor);
        image_rectfill(0, 0, VIDEO_SCREEN_W * p, progress_height, progress_fgcolor);
    }

    /* render the backbuffer to the screen */
    video_render(NULL);

    /* cleanup */
    font_destroy(fnt);
    image_unload(img);
}

/*
 * video_get_window_title()
 * The title of the window as a statically allocated buffer
 */
const char* video_get_window_title()
{
    return window_title;
}

/*
 * video_convert_window_to_screen()
 * Convert a pair of window to screen coordinates
 */
v2d_t video_convert_window_to_screen(v2d_t window_coordinates)
{
    ALLEGRO_TRANSFORM transform;
    v2d_t screen_coordinates = window_coordinates;

    compute_display_transform(&transform);
    al_invert_transform(&transform); /* the inverse is guaranteed to exist, since transform is a non-zero 2D scale followed by a translation */
    al_transform_coordinates(&transform, &screen_coordinates.x, &screen_coordinates.y);

    return screen_coordinates;
}

/*
 * video_take_snapshot()
 * Take a screenshot (a copy of the backbuffer)
 * You must destroy the returned image after usage
 */
image_t* video_take_snapshot()
{
#if USE_ROUNDROBIN_BACKBUFFER
    int index = 1 - backbuffer_index;
#else
    int index = backbuffer_index;
#endif
    const image_t* bb = backbuffer[index];

    /* clone the backbuffer */
    if(bb != NULL)
        return image_clone(bb);

    /* when the app receives a ALLEGRO_EVENT_DISPLAY_HALT_DRAWING event,
       the backbuffers are destroyed. We can't take a snapshot in this case */
    int screen_width = game_screen_width;
    int screen_height = game_screen_height;
    compute_screen_size(settings.mode, &screen_width, &screen_height);

    /* return an empty image */
    return image_create(screen_width, screen_height);

    /* image_create() seems to work, even after ALLEGRO_EVENT_DISPLAY_HALT_DRAWING.
       Note that we're allocating and clearing a new video bitmap.
       Alternative: preallocate an image? Maintain the right size? (need to clone?) */
}

/*
 * video_use_default_shader()
 * Use the default shader. THIS IS NOT MEANT TO BE USED IN A LOOP.
 * Returns true on success
 */
bool video_use_default_shader()
{
    return use_default_shader();
}

/*
 * video_is_using_gles()
 * Are we using OpenGL ES?
 */
bool video_is_using_gles()
{
    const char* gl_version = "";

   /* According to the OpenGL ES 3.0.6 spec, section 2.1 page 5,
      "Issuing GL commands when the program is not connected to a context results in undefined behavior." */
    assertx(display != NULL, "need a valid OpenGL context");

    if(NULL == _glGetString || NULL == (gl_version = (const char*)_glGetString(GL_VERSION))) {
        /* fallback. As of Allegro 5.2.9, the return value of
           al_get_opengl_variant() is determined by a preprocessor constant.
           Note that ALLEGRO_OPENGL_ES_PROFILE may be used when creating the display. */
        return al_get_opengl_variant() == ALLEGRO_OPENGL_ES;
    }

    /*

    OpenGL 2.0 (sec 6.1.11), 3.0 (sec 6.1.11), 4.0 (sec 6.1.6) specifications:

        The VERSION string is laid out as follows:
        <version number> <vendor-specific information>

    OpenGL ES 2.0 (sec 6.1), 3.0 (sec 6.1.6) specifications:

        The VERSION string is laid out as follows:
        OpenGL ES <version number> <vendor-specific information>

    */

    return strncmp(gl_version, "OpenGL ES", 9) == 0;
}

/*
 * video_flush()
 * Empty the command buffer
 */
void video_flush()
{
    if(_glFlush != NULL)
        _glFlush();
}



/* -------------------- private stuff -------------------- */





/*
 *
 * DISPLAY
 *
 */

/* Create the display (window) */
bool create_display(int width, int height)
{
    ALLEGRO_STATE state;

    LOG("Creating the display...");

    /* check for duplicates */
    if(display != NULL) {
        FATAL("Duplicate display");
        return false;
    }

    /* create a new display */
    memset(&state, 0, sizeof(state));
    al_store_state(&state, ALLEGRO_STATE_NEW_DISPLAY_PARAMETERS);
    al_set_new_display_flags(
        ALLEGRO_WINDOWED | ALLEGRO_RESIZABLE | ALLEGRO_MAXIMIZED |
        ALLEGRO_OPENGL | ALLEGRO_PROGRAMMABLE_PIPELINE
    );

#if WANT_GLES
    /* request OpenGL ES 2.0+ */
    al_set_new_display_flags(al_get_new_display_flags() | ALLEGRO_OPENGL_ES_PROFILE);
    al_set_new_display_option(ALLEGRO_OPENGL_MAJOR_VERSION, 2, ALLEGRO_SUGGEST);
    al_set_new_display_option(ALLEGRO_OPENGL_MINOR_VERSION, 0, ALLEGRO_SUGGEST);
#elif 0
    /* request OpenGL 2.1+ */
    /* does not work properly, why? */
    //al_set_new_display_flags(al_get_new_display_flags() | ALLEGRO_OPENGL_CORE_PROFILE); // OpenGL 3.2+; only X11/GLX on Allegro 5.2.7
    al_set_new_display_option(ALLEGRO_OPENGL_MAJOR_VERSION, 2, ALLEGRO_SUGGEST);
    al_set_new_display_option(ALLEGRO_OPENGL_MINOR_VERSION, 1, ALLEGRO_SUGGEST);
#else
    /* create an OpenGL context with "default" settings. Will likely work. */
    ;
#endif

#if 0
    /* specifying these may not work as expected? should be a given in newer OpenGL versions */
    al_set_new_display_option(ALLEGRO_SUPPORT_NPOT_BITMAP, 1, ALLEGRO_SUGGEST);
    al_set_new_display_option(ALLEGRO_CAN_DRAW_INTO_BITMAP, 1, ALLEGRO_REQUIRE);
    /*al_set_new_display_option(ALLEGRO_DEPTH_SIZE, 16, ALLEGRO_SUGGEST);*/
#endif
    al_set_new_display_option(ALLEGRO_COLOR_SIZE, 32, ALLEGRO_SUGGEST);

    if(game_screen_width >= game_screen_height)
        al_set_new_display_option(ALLEGRO_SUPPORTED_ORIENTATIONS, ALLEGRO_DISPLAY_ORIENTATION_LANDSCAPE, ALLEGRO_SUGGEST);
    else
        al_set_new_display_option(ALLEGRO_SUPPORTED_ORIENTATIONS, ALLEGRO_DISPLAY_ORIENTATION_PORTRAIT, ALLEGRO_SUGGEST);

#if AL_ID(ALLEGRO_VERSION, ALLEGRO_SUB_VERSION, ALLEGRO_WIP_VERSION, 0) >= AL_ID(5,2,8,0)
    al_set_new_display_option(ALLEGRO_DEFAULT_SHADER_PLATFORM, ALLEGRO_SHADER_GLSL_MINIMAL, ALLEGRO_REQUIRE); /* faster shader with no alpha testing */
#endif

#if defined(ALLEGRO_UNIX) && !defined(ALLEGRO_RASPBERRYPI)
    set_display_icon(NULL);
#endif

    al_set_new_window_title(window_title);

    display = al_create_display(width, height);
    al_restore_state(&state);

    if(display == NULL)
        return false;

    /* Configure policy before preferences/CLI resolution is applied. */
#if defined(ALLEGRO_WINDOWS)
    InterlockedExchange(&window_transition,0);InterlockedExchange(&window_fullscreen,0);
    if(!al_win_add_window_callback(display,window_policy_callback,NULL))LOG("Cannot install window work-area callback");
#endif
    al_set_display_flag(display,ALLEGRO_MAXIMIZED,true);al_acknowledge_resize(display);
    /* configure the display */
    al_set_window_title(display, window_title);
    al_hide_mouse_cursor(display);
    set_display_icon(display);

    /* listen to Allegro 5 events */
    engine_add_event_source(al_get_display_event_source(display));
    engine_add_event_listener(ALLEGRO_EVENT_DISPLAY_CLOSE, NULL, a5_handle_video_event);
    engine_add_event_listener(ALLEGRO_EVENT_DISPLAY_RESIZE, NULL, a5_handle_video_event);
    engine_add_event_listener(ALLEGRO_EVENT_DISPLAY_SWITCH_IN, NULL, a5_handle_video_event);
    engine_add_event_listener(ALLEGRO_EVENT_DISPLAY_SWITCH_OUT, NULL, a5_handle_video_event);
    engine_add_event_listener(ALLEGRO_EVENT_DISPLAY_HALT_DRAWING, NULL, a5_handle_video_event);
    engine_add_event_listener(ALLEGRO_EVENT_DISPLAY_RESUME_DRAWING, NULL, a5_handle_video_event);

    /* done! */
    return true;
}

/* Destroy the display */
void destroy_display()
{
    LOG("Destroying the display...");

    if(display == NULL)
        FATAL("Display released twice");

#if defined(ALLEGRO_WINDOWS)
    al_win_remove_window_callback(display,window_policy_callback,NULL);
#endif
    al_set_target_bitmap(NULL);
    al_destroy_display(display);
    windowed_restore.valid=false;
    display = NULL;
}

/* Reconfigure the display according to the current settings */
void reconfigure_display()
{
#if defined(ALLEGRO_WINDOWS)
    InterlockedExchange(&window_transition,1);
#endif
#if !defined(__ANDROID__)
    int multiplier = (int)(settings.resolution - VIDEORESOLUTION_1X) + 1;
    int new_display_width = game_screen_width * multiplier;
    int new_display_height = game_screen_height * multiplier;
    int delta_width = new_display_width - al_get_display_width(display);
    int delta_height = new_display_height - al_get_display_height(display);

    bool was_fullscreen=!!(al_get_display_flags(display)&ALLEGRO_FULLSCREEN_WINDOW);
    bool entering=settings.is_fullscreen&&!was_fullscreen;
#if defined(ALLEGRO_WINDOWS)
    ALLEGRO_MONITOR_INFO target_monitor;
    bool target_valid=false;
#endif
    if(entering) {
        al_get_window_position(display,&windowed_restore.x,&windowed_restore.y);
        windowed_restore.width=al_get_display_width(display);
        windowed_restore.height=al_get_display_height(display);
        windowed_restore.resolution=settings.resolution;
        windowed_restore.valid=true;
#if defined(ALLEGRO_WINDOWS)
        memset(&windowed_restore.placement,0,sizeof windowed_restore.placement);
        RECT client;
        if(GetClientRect(al_get_win_window_handle(display),&client)) {
            windowed_restore.width=client.right-client.left;
            windowed_restore.height=client.bottom-client.top;
        }
        windowed_restore.placement.length=sizeof(WINDOWPLACEMENT);
        GetWindowPlacement(al_get_win_window_handle(display),&windowed_restore.placement);
        /* Allegro selects fullscreen from its top-left point. Put that point safely
           inside the monitor containing most of the original window before toggling. */
        int adapter=get_display_adapter(display);
        target_valid=adapter>=0&&al_get_monitor_info(adapter,&target_monitor);
        if(target_valid) {
            if(al_get_display_flags(display)&ALLEGRO_MAXIMIZED)
                al_set_display_flag(display,ALLEGRO_MAXIMIZED,false);
            al_set_window_position(display,target_monitor.x1+32,target_monitor.y1+32);
        }
#endif
    }
    if(!al_set_display_flag(display,ALLEGRO_FULLSCREEN_WINDOW,settings.is_fullscreen)) {
        LOG("Can't toggle fullscreen mode");
        if(entering&&windowed_restore.valid)
            al_set_window_position(display,windowed_restore.x,windowed_restore.y);
    }
    settings.is_fullscreen=!!(al_get_display_flags(display)&ALLEGRO_FULLSCREEN_WINDOW);
#if defined(ALLEGRO_WINDOWS)
    if(entering&&settings.is_fullscreen&&target_valid) {
        /* Some Windows backends retain the creation adapter. Explicit borderless
           bounds plus resize acknowledgement keep native and renderer sizes aligned. */
        HWND window=al_get_win_window_handle(display);
        if(SetWindowPos(window,NULL,target_monitor.x1,target_monitor.y1,
            target_monitor.x2-target_monitor.x1,target_monitor.y2-target_monitor.y1,
            SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED))
            al_acknowledge_resize(display);
        else LOG("Can't apply fullscreen bounds to the selected monitor");
    }
#endif
    if(!settings.is_fullscreen) {
        bool restoring=windowed_restore.valid;
        bool original_size=restoring&&windowed_restore.resolution==settings.resolution;
        bool maximize=!restoring&&!!(al_get_display_flags(display)&ALLEGRO_MAXIMIZED);
#if defined(ALLEGRO_WINDOWS)
        maximize=maximize||(!restoring&&IsZoomed(al_get_win_window_handle(display)))||(restoring&&windowed_restore.placement.showCmd==SW_SHOWMAXIMIZED);
#endif
        if(maximize){
#if defined(ALLEGRO_WINDOWS)
            if(restoring)SetWindowPlacement(al_get_win_window_handle(display),&windowed_restore.placement);
#endif
            al_set_display_flag(display,ALLEGRO_MAXIMIZED,true);al_acknowledge_resize(display);windowed_restore.valid=false;
        }else{
            int width=original_size?windowed_restore.width:new_display_width;
            int height=original_size?windowed_restore.height:new_display_height;
            fit_client_size(&width,&height);
            if(al_resize_display(display,width,height)) {
                int x,y;if(restoring){x=windowed_restore.x;y=windowed_restore.y;}else{al_get_window_position(display,&x,&y);x-=delta_width/2;y-=delta_height/2;}
                al_set_window_position(display,x,y);if(restoring)windowed_restore.valid=false;
            }else LOG("Can't resize the display to %dx%d",width,height);
        }
        if(!use_default_shader())LOG("Can't set the default shader. %s",get_opengl_error());
    }

#else
    /* On Android, we can't change any display flag while the engine is restarting.
       The game will freeze if we try. (see an explanation of this at video_set_immersive()) */
#endif
#if defined(ALLEGRO_WINDOWS)
    InterlockedExchange(&window_fullscreen,settings.is_fullscreen);InterlockedExchange(&window_transition,0);
#endif
    constrain_window();
}

/* compute a transform, so that we have a resized screen that maintains the original aspect ratio of the game */
void compute_display_transform(ALLEGRO_TRANSFORM* transform)
{
    v2d_t scale, offset;
    float display_width = (float)al_get_display_width(display);
    float display_height = (float)al_get_display_height(display);
    float backbuffer_width = (float)image_width(backbuffer[0]);
    float backbuffer_height = (float)image_height(backbuffer[0]);

    /* ensure non-zero scale for an invertible transform. is this necessary? */
    display_width = max(1, display_width);
    display_height = max(1, display_height);

    /* compute the scale */
    scale.x = display_width / backbuffer_width;
    scale.y = display_height / backbuffer_height;

    /* compute the offset */
    if(scale.x < scale.y)
        offset = v2d_new(0.0f, (display_height - scale.x * backbuffer_height) * 0.5f);
    else
        offset = v2d_new((display_width - scale.y * backbuffer_width) * 0.5f, 0.0f);

    /* compute the transform */
    float s = min(scale.x, scale.y);
    al_build_transform(transform, offset.x, offset.y, s, s, 0.0f);
}

/* sets the icon of the display to a built-in icon */
void set_display_icon(ALLEGRO_DISPLAY* display)
{
#if defined(ALLEGRO_WINDOWS)

    /*
     * Read the icon from the .exe file
     */

    if(display == NULL)
        return;

    LPCSTR name = MAKEINTRESOURCE(IDI_GAMEICON);
    HWND hwnd = al_get_win_window_handle(display);
    HINSTANCE hinstance = (HINSTANCE)GetWindowLongPtr(hwnd, GWLP_HINSTANCE);

    HICON big_icon = (HICON)LoadImage(hinstance, name, IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR);
    if(big_icon != NULL) {

        /* Why call CopyIcon()?
           Because we must not destroy a shared resource. Allegro calls DestroyIcon()
           when destroying the display. See _al_win_destroy_display_icons() at
           src/win/wgl_disp.c - verified for Allegro 5.2.11. */

        HICON new_icon = CopyIcon(big_icon);
        if(new_icon != NULL) {
            HICON old_icon = (HICON)SendMessage(hwnd, WM_SETICON, ICON_BIG, (LPARAM)new_icon);
            if(old_icon != NULL)
                DestroyIcon(old_icon);
        }
    }

    HICON small_icon = (HICON)LoadImage(hinstance, name, IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
    if(small_icon != NULL) {
        HICON new_icon = CopyIcon(small_icon);
        if(new_icon != NULL) {
            HICON old_icon = (HICON)SendMessage(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)new_icon);
            if(old_icon != NULL)
                DestroyIcon(old_icon);
        }
    }

#else

    /*
     * Use a built-in icon of Surge
     */

    extern const unsigned char ICON_PNG[];
    extern const size_t ICON_SIZE;

    ALLEGRO_FILE* f = al_open_memfile((void*)ICON_PNG, ICON_SIZE, "rb");
    if(!f) return;

    ALLEGRO_BITMAP* icon = al_load_bitmap_f(f, ".png");
    if(!icon) { al_fclose(f); return; }

    if(display != NULL)
        al_set_display_icon(display, icon);

# if defined(ALLEGRO_UNIX) && !defined(ALLEGRO_RASPBERRYPI)
    if(display == NULL)
        al_x_set_initial_icon(icon);
# endif

    al_destroy_bitmap(icon);
    al_fclose(f);

#endif
}

/* handle a video event from Allegro */
void a5_handle_video_event(const ALLEGRO_EVENT* event, void* data)
{
    static bool was_immersive = false;

    switch(event->type) {

        case ALLEGRO_EVENT_DISPLAY_CLOSE:
            if(event->display.source == display)
                engine_quit();
            break;

        case ALLEGRO_EVENT_DISPLAY_RESIZE:
            constrain_window();
            al_acknowledge_resize(event->display.source);
            if(settings.mode != VIDEOMODE_DEFAULT)
                reconfigure_backbuffer();
            break;

        case ALLEGRO_EVENT_DISPLAY_SWITCH_IN:
            constrain_window();
            break;

        case ALLEGRO_EVENT_DISPLAY_SWITCH_OUT:
            al_clear_keyboard_state(event->display.source);
            break;

        case ALLEGRO_EVENT_DISPLAY_HALT_DRAWING:
            ps_vector_scene_discard_gpu();
            al_acknowledge_drawing_halt(event->display.source);
            destroy_backbuffer(); /* the backbuffer has the ALLEGRO_NO_PRESERVE_TEXTURE flag enabled */
            shader_discard_all();
            was_immersive = video_is_immersive();
            break;

        case ALLEGRO_EVENT_DISPLAY_RESUME_DRAWING:
            al_acknowledge_drawing_resume(event->display.source);

            if(!create_backbuffer())
                FATAL("Can't create backbuffer after al_acknowledge_drawing_resume(). %s", get_opengl_error());

            shader_recreate_all();
            if(!use_default_shader())
                LOG("Can't set the default shader. %s", get_opengl_error());

            video_set_immersive(was_immersive);
            break;
    }

    (void)data;
}



/*
 *
 * BACKBUFFER
 *
 */

/* Create the backbuffer (i.e., the texture to which the graphics will be rendered) */
bool create_backbuffer()
{
    int screen_width = game_screen_width;
    int screen_height = game_screen_height;

    /* validate */
    if(backbuffer[0] != NULL) {
        FATAL("Duplicate backbuffer");
        return false;
    }

    /* compute the size of the backbuffer */
    compute_screen_size(settings.mode, &screen_width, &screen_height);

    /* create the images */
    int flags = IC_BACKBUFFER;
    const char* terrain_mode = ps_terrain_renderer();
    if(settings.quality < VIDEOQUALITY_MEDIUM || (terrain_mode && !strcmp(terrain_mode,"direct")))
        flags |= IC_DEPTH;

    if(NULL == (backbuffer[0] = image_create_ex(screen_width, screen_height, flags))) {
        return false;
    }
#if USE_ROUNDROBIN_BACKBUFFER
    else if(NULL == (backbuffer[1] = image_create_ex(screen_width, screen_height, flags))) {
        image_destroy(backbuffer[0]);
        backbuffer[0] = NULL;
        return false;
    }
#endif

    /* set the target bitmap */
    backbuffer_index = 0;
    al_set_target_bitmap(IMAGE2BITMAP(backbuffer[backbuffer_index]));

    /* done! */
    return true;
}

/* Destroy the backbuffer */
void destroy_backbuffer()
{
    /* a display is tied to an OpenGL rendering context. A video bitmap is tied
       to a display. If the display is invalidated, so is the backbuffer */
    if(backbuffer[0] == NULL) {
        FATAL("Backbuffer released twice");
        return;
    }

    /* restore the default framebuffer */
    al_set_target_bitmap(al_get_backbuffer(display));

    /* destroy the images */
    for(int b = sizeof(backbuffer) / sizeof(backbuffer[0]) - 1; b >= 0; b--) {
        if(backbuffer[b] != NULL)
            image_destroy(backbuffer[b]);
        backbuffer[b] = NULL;
    }
}

/* Reconfigure the backbuffer according to the current settings */
void reconfigure_backbuffer()
{
    /* validate */
    if(backbuffer[0] == NULL) {
        FATAL("Can't reconfigure the backbuffer: no backbuffer");
        return;
    }

    /* destroy the old */
    LOG("Will reconfigure the backbuffer...");
    destroy_backbuffer();

    /* create the new */
    if(!create_backbuffer())
        FATAL("Can't reconfigure the backbuffer. %s", get_opengl_error());

    /* reset shader */
    if(!use_default_shader())
        LOG("Can't set the default shader. %s", get_opengl_error());
}

/* Compute the size of the screen / backbuffer according to the video mode */
void compute_screen_size(videomode_t mode, int* screen_width, int* screen_height)
{
    int window_width = al_get_display_width(display);
    int window_height = al_get_display_height(display);

    switch(mode) {
        case VIDEOMODE_DEFAULT:
            *screen_width = game_screen_width;
            *screen_height = game_screen_height;
            break;

        case VIDEOMODE_FILL:
            *screen_width = window_width;
            *screen_height = window_height;
            break;

        case VIDEOMODE_BESTFIT:
            if(game_screen_width > 0 && game_screen_height > 0) { /* do we need to do this checking? */
                float aspect_ratio = (float)game_screen_width / (float)game_screen_height;

                if(aspect_ratio >= 1.0f) {
                    *screen_width = window_width;
                    *screen_height = (int)roundf((float)window_width / aspect_ratio);
                }
                else {
                    *screen_width = (int)roundf((float)window_height * aspect_ratio);
                    *screen_height = window_height;
                }
            }
            break;
    }
}

/* Polyfill for al_get_display_adapter() (since Allegro 5.2.10) */
/* Largest overlap, then nearest monitor for a temporarily off-desktop window. */
static int monitor_for_rectangle(int x,int y,int w,int h,const ALLEGRO_MONITOR_INFO* monitors,int count)
{
    int best=-1;int64_t best_area=-1;double best_distance=1e300;
    for(int i=0;i<count;i++) {
        const ALLEGRO_MONITOR_INFO* m=&monitors[i];
        if(m->x2<=m->x1||m->y2<=m->y1)continue;
        int64_t width=max(0,min(x+w,m->x2)-max(x,m->x1));
        int64_t height=max(0,min(y+h,m->y2)-max(y,m->y1));
        int64_t area=width*height;
        double cx=x+w*.5,cy=y+h*.5;
        double dx=cx< m->x1?m->x1-cx:cx>m->x2?cx-m->x2:0;
        double dy=cy< m->y1?m->y1-cy:cy>m->y2?cy-m->y2:0;
        double distance=dx*dx+dy*dy;
        if(area>best_area||(area==best_area&&distance<best_distance)){best=i;best_area=area;best_distance=distance;}
    }
    return best;
}
int get_display_adapter(ALLEGRO_DISPLAY* display)
{
    int x,y,w=al_get_display_width(display),h=al_get_display_height(display);
    al_get_window_position(display,&x,&y);
#if defined(ALLEGRO_WINDOWS)
    RECT rect;
    if(GetWindowRect(al_get_win_window_handle(display),&rect)){x=rect.left;y=rect.top;w=rect.right-rect.left;h=rect.bottom-rect.top;}
#endif
    ALLEGRO_MONITOR_INFO monitors[128]={0};
    int count=min(128,al_get_num_video_adapters());
    for(int i=0;i<count;i++)al_get_monitor_info(i,&monitors[i]);
    return monitor_for_rectangle(x,y,w,h,monitors,count);
}

/* Owned in-engine regression; never sends desktop input. Signed: President. */
int video_fullscreen_check_step(int phase,int* monitor_count,int* assertions,char* error,int capacity)
{
    static int original_x,original_y,original_w,original_h,x,y,w,h,checks;
    static bool original_fullscreen,original_maximized;
#if defined(ALLEGRO_WINDOWS)
    static WINDOWPLACEMENT original_placement;
#endif
    int count=al_get_num_video_adapters();*monitor_count=count;
#define DISPLAY_CHECK(condition,reason) do {if(!(condition)){snprintf(error,capacity,"%s",reason);goto test_failed;}checks++;}while(0)
    if(phase<0){snprintf(error,capacity,"Display checks timed out");goto test_failed;}
    if(phase==0){
        checks=0;original_fullscreen=video_is_fullscreen();
        DISPLAY_CHECK(original_fullscreen||(al_get_display_flags(display)&ALLEGRO_MAXIMIZED),"startup window is neither maximized nor fullscreen");video_set_fullscreen(false);
        al_get_window_position(display,&original_x,&original_y);original_w=al_get_display_width(display);original_h=al_get_display_height(display);
        original_maximized=!!(al_get_display_flags(display)&ALLEGRO_MAXIMIZED);
#if defined(ALLEGRO_WINDOWS)
        memset(&original_placement,0,sizeof original_placement);original_placement.length=sizeof original_placement;
        GetWindowPlacement(al_get_win_window_handle(display),&original_placement);
        RECT test={-800,-900,9000,9000},work={-1920,40,0,1040};
        DISPLAY_CHECK(fit_outer_rect(&test,&work)&&test.left==work.left&&test.top==work.top&&test.right==work.right&&test.bottom==work.bottom,"oversize/negative work-area fit failed");
        DISPLAY_CHECK(!fit_outer_rect(&test,&work),"work-area fit is not idempotent");
#endif
        ALLEGRO_MONITOR_INFO samples[]={{-1920,0,0,1080},{0,0,1920,1080},{1920,-200,3840,1080}};
        DISPLAY_CHECK(monitor_for_rectangle(-5,64,480,270,samples,3)==1,"largest window area must override top-left monitor");
        DISPLAY_CHECK(monitor_for_rectangle(64,-5,480,270,samples,3)==1,"top border above desktop must not default monitor");
        DISPLAY_CHECK(monitor_for_rectangle(-1800,64,480,270,samples,3)==0,"negative monitor coordinates rejected");
        DISPLAY_CHECK(monitor_for_rectangle(5000,64,480,270,samples,3)==2,"off-desktop nearest monitor selection failed");
    }else{
        int index=(phase-1)/9,stage=(phase-1)%3,edge=((phase-1)%9)/3;
        if(index>=count)goto test_restore;
        ALLEGRO_MONITOR_INFO m;
        DISPLAY_CHECK(al_get_monitor_info(index,&m),"cannot query attached monitor");
        if(stage==0){
            video_set_fullscreen(false);al_set_display_flag(display,ALLEGRO_MAXIMIZED,false);
            DISPLAY_CHECK(al_resize_display(display,480,270),"cannot size owned test window");
            al_set_window_position(display,m.x1+(edge==1?-5:64),m.y1+(edge==1?-5:64));
            if(edge==1)al_resize_display(display,10000,10000);
            if(edge==2)al_set_display_flag(display,ALLEGRO_MAXIMIZED,true);
            al_get_window_position(display,&x,&y);w=al_get_display_width(display);h=al_get_display_height(display);
            DISPLAY_CHECK(get_display_adapter(display)==index,"wrong monitor selected from live window rectangle");
        }else if(stage==1){
            /* Settle the callback-constrained native size before snapshotting. */
            al_acknowledge_resize(display);
            al_get_window_position(display,&x,&y);w=al_get_display_width(display);h=al_get_display_height(display);
#if defined(ALLEGRO_WINDOWS)
            if(edge!=2){RECT client;GetClientRect(al_get_win_window_handle(display),&client);DISPLAY_CHECK(w==client.right-client.left&&h==client.bottom-client.top,"Allegro/native client sizes differ before fullscreen");RECT outer,work;GetWindowRect(al_get_win_window_handle(display),&outer);DISPLAY_CHECK(work_for_rect(&outer,&work)&&outer.left>=work.left&&outer.top>=work.top&&outer.right<=work.right&&outer.bottom<=work.bottom,"ordinary window exceeds monitor work area");}
#endif
            video_set_fullscreen(true);
            int fx,fy;al_get_window_position(display,&fx,&fy);
            DISPLAY_CHECK(video_is_fullscreen(),"fullscreen transition failed");
            if(abs(fx-m.x1)>2||abs(fy-m.y1)>2){
                snprintf(error,capacity,"Monitor %d variant %d: fullscreen at %d,%d expected %d,%d",index,edge,fx,fy,m.x1,m.y1);goto test_failed;
            }checks++;
            DISPLAY_CHECK(abs(al_get_display_width(display)-(m.x2-m.x1))<=2&&abs(al_get_display_height(display)-(m.y2-m.y1))<=2,"fullscreen dimensions differ from target monitor");
        }else{
            video_set_fullscreen(false);int rx,ry;al_get_window_position(display,&rx,&ry);
            DISPLAY_CHECK(!video_is_fullscreen(),"windowed transition failed");
            if(edge==2)DISPLAY_CHECK(al_get_display_flags(display)&ALLEGRO_MAXIMIZED,"maximized window state not restored");
            DISPLAY_CHECK(abs(rx-x)<=2&&abs(ry-y)<=2,"windowed position not restored");
            if(al_get_display_width(display)!=w||al_get_display_height(display)!=h){
                snprintf(error,capacity,"Monitor %d variant %d: restored %dx%d, expected %dx%d",index,edge,al_get_display_width(display),al_get_display_height(display),w,h);goto test_failed;
            }checks++;
        }
    }
    *assertions=checks;return 0;
test_failed:
    phase=-1;
test_restore:
    video_set_fullscreen(false);al_set_display_flag(display,ALLEGRO_MAXIMIZED,false);
    al_resize_display(display,original_w,original_h);al_set_window_position(display,original_x,original_y);
#if defined(ALLEGRO_WINDOWS)
    if(original_maximized)SetWindowPlacement(al_get_win_window_handle(display),&original_placement);
#endif
    if(original_maximized)al_set_display_flag(display,ALLEGRO_MAXIMIZED,true);
    if(original_fullscreen)video_set_fullscreen(true);
    *assertions=checks;return phase<0?-1:1;
#undef DISPLAY_CHECK
}



/*
 *
 * DEFAULT SHADER
 *
 */

/* use the default shader */
bool use_default_shader()
{
    const shader_t* default_shader = shader_get_default();

#if USE_ROUNDROBIN_BACKBUFFER
    if(backbuffer[0] == NULL || backbuffer[1] == NULL)
        return shader_set_active(default_shader);

    /* According to the Allegro manual, al_use_shader() "uses the shader for
       subsequent drawing operations on the current target bitmap".

       https://liballeg.org/a5docs/trunk/shader.html */

    /* *** THIS IS SLOW ***
       not meant to be used in a loop! */
    al_set_target_bitmap(IMAGE2BITMAP(backbuffer[backbuffer_index]));
    bool a = shader_set_active(default_shader);
    al_set_target_bitmap(IMAGE2BITMAP(backbuffer[1 - backbuffer_index]));
    bool b = shader_set_active(default_shader);
    al_set_target_bitmap(IMAGE2BITMAP(backbuffer[backbuffer_index]));

    return a && b;
#else
    return shader_set_active(default_shader);
#endif
}



/*
 *
 * BUILT-IN CONSOLE
 *
 */

/* Initialize the console */
void init_console()
{
    LOG("Initializing the console...");

    /* initialize the entries */
    for(int i = 0; i < CONSOLE_MAX_ENTRIES; i++) {
        console.entry[i].message[0] = '\0';
        console.entry[i].expire_time = 0.0;
    }

    /* initialize the head */
    console.head = 0;

    /* create a font for the console */
    console.font = al_create_builtin_font();
}

/* Release the console */
void release_console()
{
    LOG("Releasing the console...");

    /* release the font of the console */
    al_destroy_font(console.font);
}

/* Print a message to the console */
void print_to_console(const char* message)
{
    /* create the entry */
    str_cpy(console.entry[console.head].message, message, sizeof(console.entry[console.head].message));
    console.entry[console.head].expire_time = timer_get_elapsed() + CONSOLE_MESSAGE_TIMEOUT;

    /* advance the head */
    console.head = (console.head + 1) % CONSOLE_MAX_ENTRIES;
}

/* Render the messages of the console */
void render_console()
{
    int font_scale = FONT_SCALE();
    int font_height = al_get_font_line_height(console.font);
    int first = console.head;
    int last = (console.head + (CONSOLE_MAX_ENTRIES - 1)) % CONSOLE_MAX_ENTRIES;
    int ypos = al_get_display_height(display) / font_scale;
    double elapsed = timer_get_elapsed();

    ALLEGRO_STATE state;
    al_store_state(&state, ALLEGRO_STATE_TRANSFORM);

    ALLEGRO_TRANSFORM transform;
    al_identity_transform(&transform);
    al_scale_transform(&transform, font_scale, font_scale);
    al_use_transform(&transform);

    #define PRINT_ENTRIES(from, to) \
        for(int i = (to); i >= (from); i--) { \
            if(elapsed < console.entry[i].expire_time) { \
                ypos -= font_height; \
                DRAW_TEXT(0, ypos, ALLEGRO_ALIGN_LEFT, "%s", console.entry[i].message); \
            } \
        }

    if(first < last) {
        PRINT_ENTRIES(first, last);
    }
    else {
        PRINT_ENTRIES(0, last);
        PRINT_ENTRIES(first, CONSOLE_MAX_ENTRIES - 1);
    }

    #undef PRINT_ENTRIES

    al_restore_state(&state);
}




/*
 *
 * MISC
 *
 */

/* render texts with Allegro's built-in font */
void render_texts()
{
    al_hold_bitmap_drawing(true);

    if(settings.is_fps_visible)
        render_fps();

    render_console();

    al_hold_bitmap_drawing(false);
}

/* render the FPS counter */
void render_fps()
{
#if !defined(__ANDROID__)
    int font_scale = FONT_SCALE();
    int display_width = al_get_display_width(display);
    int xpos = display_width;
#else
    int font_scale = 2;
    int display_width = al_get_display_width(display);
    int display_height = al_get_display_height(display);
    int backbuffer_width = image_width(backbuffer[0]);
    int backbuffer_height = image_height(backbuffer[0]);
    float scale = (float)display_height / (float)backbuffer_height;

    int xpos = (display_width + scale * backbuffer_width) * 0.5f;
    if(xpos > display_width)
        xpos = display_width;
#endif

    ALLEGRO_STATE state;
    al_store_state(&state, ALLEGRO_STATE_TRANSFORM);

    ALLEGRO_TRANSFORM transform;
    al_identity_transform(&transform);
    al_scale_transform(&transform, font_scale, font_scale);
    al_translate_transform(&transform, xpos, 0.0f);

    al_use_transform(&transform);
    {
        double fps = fps_current(), stability = fps_stability(), maxdelta = fps_maxdelta();
        int width = al_get_text_width(console.font, " " STRINGIFY(TARGET_FPS) ".0");
        int height = al_get_font_line_height(console.font);

        DRAW_TEXT(0.0f, 0.0f, ALLEGRO_ALIGN_RIGHT, "%.1lf", fps);
        DRAW_TEXT(-width, 0.0f, ALLEGRO_ALIGN_RIGHT, "%.2lf", -maxdelta);
        DRAW_TEXT(0.0f, height, ALLEGRO_ALIGN_RIGHT, "%.0lf%%", stability * 100.0);
    }
    al_restore_state(&state);
}


/* import OpenGL symbols */
void import_opengl_symbols()
{
#if 1
    /* glClear & friends */
    _glClear = (fun_glclear_t)al_get_opengl_proc_address("glClear");
    _glClearColor = (fun_glclearcolor_t)al_get_opengl_proc_address("glClearColor");
    _glClearDepth = (fun_glcleardepth_t)al_get_opengl_proc_address("glClearDepth");

    /* glInvalidateFramebuffer: OpenGL 4.3+ and OpenGL ES 3.0+ */
    _glInvalidateFramebuffer = (fun_glinvalidateframebuffer_t)al_get_opengl_proc_address("glInvalidateFramebuffer");

    /* glFlush */
    _glFlush = (fun_glflush_t)al_get_opengl_proc_address("glFlush");

    /* glGetString */
    _glGetString = (fun_glgetstring_t)al_get_opengl_proc_address("glGetString");

    /* glGetError */
    _glGetError = (fun_glgeterror_t)al_get_opengl_proc_address("glGetError");
#else
    _glClear = NULL;
    _glClearColor = NULL;
    _glClearDepth = NULL;
    _glInvalidateFramebuffer = NULL;
    _glFlush = NULL;
    _glGetString = NULL;
    _glGetError = NULL;
#endif

    /* log */
    #define LOG_GL(symbol) LOG("Found " #symbol ": %s", (_ ## symbol != NULL) ? "yes" : "no")

    LOG("Importing OpenGL symbols");
    LOG_GL(glClear);
    LOG_GL(glClearColor);
    LOG_GL(glClearDepth);
    LOG_GL(glInvalidateFramebuffer);
    LOG_GL(glFlush);
    LOG_GL(glGetString);
    LOG_GL(glGetError);

    #undef LOG_GL
}

/* a string that tells the OpenGL error flag */
const char* get_opengl_error()
{
    /* glGetError() is unavailable */
    if(_glGetError == NULL)
        return "";

    GLenum error = _glGetError();
    switch(error)
    {
        case GL_NO_ERROR:                       return "GL no error";
        case GL_INVALID_ENUM:                   return "GL invalid enum";
        case GL_INVALID_VALUE:                  return "GL invalid value";
        case GL_INVALID_OPERATION:              return "GL invalid operation";
        case GL_INVALID_FRAMEBUFFER_OPERATION:  return "GL invalid framebuffer operation";
        case GL_OUT_OF_MEMORY:                  return "GL out of memory";

#if defined(GL_STACK_OVERFLOW) && defined(GL_STACK_UNDERFLOW)
        /* the following error codes are not defined on OpenGL ES 2.0 / 3.0:
           https://registry.khronos.org/OpenGL-Refpages/es3.0/html/glGetError.xhtml */
        case GL_STACK_UNDERFLOW:                return "GL stack underflow";
        case GL_STACK_OVERFLOW:                 return "GL stack overflow";
#endif

        default:                                return "GL unknown error";
    }
}
