/* $NHDT-Header: NetHack 5.0 nh3ds.c 2026/11/06_12:55:00 NetHack-5.0:1.1 $ */
/* Copyright (c) Joris Goosen 2026.                                      */
/* NetHack may be freely redistributed.  See license for details.        */

/* Nintendo 3DS front-end for EvilHack (libctru + shim windowport).
 *
 * The game core never touches the 3DS: it runs through win/shim/winshim.c,
 * which forwards every windowing call to the single variadic callback
 * implemented here.  This file owns the 3DS: console rendering, hid input,
 * the software keyboard, and the process lifecycle.
 *
 * Menus and text entry: add_menu streams are buffered per window;
 * select_menu renders them on the top screen (d-pad navigate, A
 * select/toggle, B cancel, START confirm, and the keys of a tty menu on
 * the touch keyboard; PICK_NONE lists and texts are paged, A next, B
 * close).  getlin/askname use the software keyboard;
 * #commands run through the core's own extcmd menu.  Character creation
 * uses the core's generic setup menus once a button press is seen.
 *
 * Input: d-pad/circle-pad = hjkl (two held = diagonals, L+direction =
 * run, R+direction = travel), A='.' rest, B='i', X=',', Y='s',
 * START='S', SELECT='?'; yn prompts answer via buttons (B = no/esc,
 * A = default); touch brings up verb buttons and a keyboard on the
 * bottom screen.
 *
 * Rendering: the top screen (50x30 with the 8x8 font) shows the message
 * area (3 rows), the map viewport (21 rows x 50 cols, horizontally
 * scrolled via cliparound), a field-driven 3-row status bar fed by
 * status_update events, and a key legend.  The bottom screen (40x30)
 * shows the message-history tail, or the contents of a blocking menu/
 * text window while the game waits for a key.  The top screen is a
 * citro2d stereo viewport: map glyphs are drawn as sprites from an
 * atlas of the same 8x8 console font (white pixels on transparent) on
 * depth layers -- wall tops on the screen plane, entities (hero,
 * monsters, objects) on an intermediate plane, floor terrain deepest,
 * with stairs down / pits below the floor plane and stairs up raised
 * above it.  Each layer's horizontal parallax scales with the 3D
 * slider (at 0 the picture collapses to the flat text view; only the
 * left eye is drawn then).  Levitation or flight raises the hero one
 * plane; the last thing the hero's tile showed before the hero glyph
 * covered it (plus the terrain the core reports beneath the hero via
 * the background glyph) is drawn on its own layer just above the floor.
 *
 * Build:  make CROSS_TO_3DS=1 all        (see sys/unix/hints/include/
 *         make CROSS_TO_3DS=1 3dspkg      cross-pre2.501 for the flags)
 */

#include "hack.h"       /* svp.plname, iflags, flags, NHW_*, ... */
#include "func_tab.h"   /* extcmdlist, CMD_* flags (not in hack.h) */
#include "dlb.h"        /* dlb_fopen: help/data.base live in nhdat */

#include <3ds.h>
#include <citro2d.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* --- libnh API (sys/libnh/libnhmain.c; there is no header by design) --- */
extern int nhmain(int argc, char *argv[]);
typedef void (*shim_callback_t)(const char *name, void *ret_ptr,
                                const char *fmt, ...);
extern void shim_graphics_set_callback(shim_callback_t cb);

/* nh3dslib.c */
extern void nh3ds_finish_files(const char *dir);

/* ----------------------------------------------------------------------*/
/* Configuration                                                          */
/* ----------------------------------------------------------------------*/

/* playground on the SD card; the front-end chdir()s here because the
 * SHIM_GRAPHICS configuration has no CHDIR (include/config.h) */
static const char *nh3ds_hackdir = HACKDIR;

/* fallback name when the software keyboard is cancelled (a role name
 * would pre-select that role in the core's name parsing) */
static const char *nh3ds_plname = "Adventurer";

/* libctru reads this at startup.  Its default is 32 KB, and travel uses 19
 * of them; the same margin as StackSize in cia.rsf */
extern u32 __stacksize__;
u32 __stacksize__ = 256 * 1024;

/* ----------------------------------------------------------------------*/
/* hold-on-exit error capture                                             */
/* ----------------------------------------------------------------------*/

/* first raw_print/error we saw, shown on the hold-on-exit screen -- on
 * real hardware the console is wiped the instant we return to the
 * Homebrew Menu, so a fatal error would otherwise flash by unread */
static char nh3ds_lastwords[192] = "";
/* hand-set reasons (chdir hint, atlas failure) are sticky: the
 * raw_print feed must not replace them with a less specific message */
static boolean nh3ds_lastwords_sticky;

/* the system wants the program gone, see nh3ds_gone(): no more waiting for
 * the player and no more drawing */
static boolean nh3ds_closing;

/* ----------------------------------------------------------------------*/
/* screen geometry and render state                                       */
/* ----------------------------------------------------------------------*/

/* top console is 50x30 with the 8x8 font; bottom is 40x30 */
#define TOP_COLS 50
#define TOP_ROWS 30
#define BOT_COLS 40
#define BOT_ROWS 30

/* top-screen layout */
#define MSG_ROW0 0              /* 3 message rows */
#define MSG_ROWS 3
#define MAP_ROW0 3              /* 21 map rows: full ROWNO */
#define MAP_ROWS 21
#define MAP_VIEW_COLS 50        /* COLNO is 80: horizontal scroll */
#define ST_ROW0 24              /* 3 status rows */
#define ST_ROWS 3
#define LEG_ROW0 27             /* 3 legend rows */

/* bottom-screen layout: message tail, then the touch verb grid (see
 * the touch section below) */
#define TBOT_MSGROWS 14

/* map glyph buffer: the whole level as print_glyph delivered it */
struct nh3ds_cell {
    char c;                     /* ttychar from glyph_info */
    signed char color;          /* gm.sym.color, -1 = default */
    u32 rgb;                    /* gm.customcolor as C2D_Color32, 0 = none:
                                 * draw the basic color above */
    int glyph;                  /* the display entity (glyph_is_* tests) */
    unsigned short gflags;      /* gm.glyphflags (MG_HERO, ...) */
};
static struct nh3ds_cell nh3ds_map[ROWNO][COLNO];
/* background terrain per cell (print_glyph's bkglyphinfo; delivered
 * only when iflags.use_background_glyph is set -- we turn it on in
 * shim_init_nhwindows): the floor plane beneath objects, monsters and
 * the hero */
static struct nh3ds_cell nh3ds_mapbg[ROWNO][COLNO];
/* the last foreground glyph each cell showed while the hero was not
 * standing on it: on the hero's tile this is what the hero stands on */
static struct nh3ds_cell nh3ds_mapunder[ROWNO][COLNO];
static boolean nh3ds_map_dirty;
static coordxy nh3ds_vx, nh3ds_vy; /* viewport origin (top-left cell) */
static int nh3ds_cur_x = -1, nh3ds_cur_y = -1; /* map cursor (getpos:
                                                * farlook/travel); the
                                                * cube hides on the hero */

/* ----------------------------------------------------------------------*/
/* stereoscopic depth rendering (P4a)                                     */
/* ----------------------------------------------------------------------*/

/* Depth layers, nearest (the screen plane) to deepest (behind it).
 * Depths are pixels of horizontal eye separation at 3D slider = 1.0;
 * the real slider scales all of them, so it acts as a depth fader from
 * the old flat view (0) to the full diorama (1). */
enum {
    NH3DS_D_WALL = 0,   /* wall tops, closed/open doors, trees, iron
                         * bars -- and all the UI text */
    NH3DS_D_LEV,        /* the hero while levitating or flying */
    NH3DS_D_ENTITY,     /* hero, monsters, objects (chests etc.) */
    NH3DS_D_FURNITURE,  /* altar, grave, throne, sink, fountain, forge,
                         * magic chest, webs, stairs/ladders up: raised
                         * above the floor */
    NH3DS_D_UNDER,      /* what the hero stands on */
    NH3DS_D_FLOOR,      /* floor terrain: room, corridor, ice, water,
                         * lava, air, cloud, open drawbridges */
    NH3DS_D_DOWN,       /* stairs/ladders down, pits, holes, trap doors:
                         * openings below the floor plane */
    NH3DS_D_LAYERS
};
static const unsigned char nh3ds_depth[NH3DS_D_LAYERS] = {
    0,  /* wall tops / UI: the screen plane everything else recedes from */
    2,  /* levitating hero */
    4,  /* entities */
    6,  /* furniture / stairs up */
    8,  /* under the hero */
    10, /* floor */
    15  /* stairs down / pits: a hole in the floor plane */
};

/* what the top screen currently paints */
enum {
    NH3DS_VM_GAME = 0,  /* map + messages + status + legend */
    NH3DS_VM_MENU,      /* a buffered menu owns the top screen */
    NH3DS_VM_LIST,      /* a text or a menu that is only read */
    NH3DS_VM_EXT,       /* the ext-command list owns the top screen */
    NH3DS_VM_PREVMSG,   /* the ^P message-history browser */
    NH3DS_VM_OPTS,      /* the front-end options screen */
    NH3DS_VM_EXIT       /* hold-on-exit screen (over the game view) */
};
static int nh3ds_view = NH3DS_VM_GAME;

static boolean nh3ds_gpu_ok;
static C3D_RenderTarget *nh3ds_rt_left, *nh3ds_rt_right;
static boolean nh3ds_stereo;     /* whether gfxSet3D is currently on */

/* glyph atlas: the libctru console font (8x8, 1bpp, 256 chars -- the
 * same font the old console view used) expanded to white pixels on
 * transparent, swizzled to the PICA hardware texture layout.  Tinting
 * per NetHack color turns the white pixels into colored glyphs while
 * the background stays transparent, so lower depth layers show
 * through. */
extern const unsigned char default_font_bin[]; /* libctru font.bin.o */
#define NH3DS_FONTCHARS 256
/* and behind it the small font, for texts and lists with lines that are
 * too long for the other one: 5x8 pixels, so that 80 columns fill the
 * screen.  This is 5x8 of the X Window System's misc-fixed fonts ("Public
 * domain font.  Share and enjoy."), ' ' to '~', with a clearer < and > */
static const unsigned char nh3ds_smallfont[][8] = {
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 }, /* ' ' */
    { 0x00, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04, 0x00 }, /* ! */
    { 0x00, 0x0a, 0x0a, 0x0a, 0x00, 0x00, 0x00, 0x00 }, /* " */
    { 0x0a, 0x0a, 0x1f, 0x0a, 0x1f, 0x0a, 0x0a, 0x00 }, /* # */
    { 0x04, 0x0e, 0x14, 0x0e, 0x05, 0x0e, 0x04, 0x00 }, /* $ */
    { 0x00, 0x08, 0x0a, 0x04, 0x0a, 0x02, 0x00, 0x00 }, /* % */
    { 0x08, 0x14, 0x14, 0x08, 0x14, 0x14, 0x0a, 0x00 }, /* & */
    { 0x00, 0x04, 0x04, 0x04, 0x00, 0x00, 0x00, 0x00 }, /* ' */
    { 0x00, 0x04, 0x08, 0x08, 0x08, 0x08, 0x04, 0x00 }, /* ( */
    { 0x00, 0x08, 0x04, 0x04, 0x04, 0x04, 0x08, 0x00 }, /* ) */
    { 0x00, 0x00, 0x12, 0x0c, 0x1e, 0x0c, 0x12, 0x00 }, /* * */
    { 0x00, 0x00, 0x04, 0x04, 0x1f, 0x04, 0x04, 0x00 }, /* + */
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x06, 0x04, 0x08 }, /* , */
    { 0x00, 0x00, 0x00, 0x00, 0x1e, 0x00, 0x00, 0x00 }, /* - */
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x0e, 0x04 }, /* . */
    { 0x00, 0x02, 0x02, 0x04, 0x08, 0x10, 0x10, 0x00 }, /* / */
    { 0x00, 0x04, 0x0a, 0x0a, 0x0a, 0x0a, 0x04, 0x00 }, /* 0 */
    { 0x00, 0x04, 0x0c, 0x04, 0x04, 0x04, 0x0e, 0x00 }, /* 1 */
    { 0x00, 0x0c, 0x12, 0x02, 0x0c, 0x10, 0x1e, 0x00 }, /* 2 */
    { 0x00, 0x1e, 0x04, 0x0c, 0x02, 0x12, 0x0c, 0x00 }, /* 3 */
    { 0x00, 0x04, 0x0c, 0x14, 0x1e, 0x04, 0x04, 0x00 }, /* 4 */
    { 0x00, 0x1e, 0x10, 0x1c, 0x02, 0x12, 0x0c, 0x00 }, /* 5 */
    { 0x00, 0x0c, 0x10, 0x1c, 0x12, 0x12, 0x0c, 0x00 }, /* 6 */
    { 0x00, 0x1e, 0x02, 0x04, 0x04, 0x08, 0x08, 0x00 }, /* 7 */
    { 0x00, 0x0c, 0x12, 0x0c, 0x12, 0x12, 0x0c, 0x00 }, /* 8 */
    { 0x00, 0x0c, 0x12, 0x12, 0x0e, 0x02, 0x0c, 0x00 }, /* 9 */
    { 0x00, 0x00, 0x0c, 0x0c, 0x00, 0x0c, 0x0c, 0x00 }, /* : */
    { 0x00, 0x00, 0x06, 0x06, 0x00, 0x06, 0x04, 0x08 }, /* ; */
    { 0x00, 0x02, 0x04, 0x08, 0x04, 0x02, 0x00, 0x00 }, /* < */
    { 0x00, 0x00, 0x00, 0x1e, 0x00, 0x1e, 0x00, 0x00 }, /* = */
    { 0x00, 0x08, 0x04, 0x02, 0x04, 0x08, 0x00, 0x00 }, /* > */
    { 0x00, 0x04, 0x0a, 0x02, 0x04, 0x00, 0x04, 0x00 }, /* ? */
    { 0x06, 0x09, 0x13, 0x15, 0x15, 0x12, 0x08, 0x06 }, /* @ */
    { 0x00, 0x0c, 0x12, 0x12, 0x1e, 0x12, 0x12, 0x00 }, /* A */
    { 0x00, 0x1c, 0x12, 0x1c, 0x12, 0x12, 0x1c, 0x00 }, /* B */
    { 0x00, 0x0c, 0x12, 0x10, 0x10, 0x12, 0x0c, 0x00 }, /* C */
    { 0x00, 0x1c, 0x12, 0x12, 0x12, 0x12, 0x1c, 0x00 }, /* D */
    { 0x00, 0x1e, 0x10, 0x1c, 0x10, 0x10, 0x1e, 0x00 }, /* E */
    { 0x00, 0x1e, 0x10, 0x1c, 0x10, 0x10, 0x10, 0x00 }, /* F */
    { 0x00, 0x0c, 0x12, 0x10, 0x16, 0x12, 0x0c, 0x00 }, /* G */
    { 0x00, 0x12, 0x12, 0x1e, 0x12, 0x12, 0x12, 0x00 }, /* H */
    { 0x00, 0x0e, 0x04, 0x04, 0x04, 0x04, 0x0e, 0x00 }, /* I */
    { 0x00, 0x0e, 0x04, 0x04, 0x04, 0x14, 0x08, 0x00 }, /* J */
    { 0x00, 0x12, 0x14, 0x18, 0x14, 0x14, 0x12, 0x00 }, /* K */
    { 0x00, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1e, 0x00 }, /* L */
    { 0x00, 0x12, 0x1e, 0x1e, 0x12, 0x12, 0x12, 0x00 }, /* M */
    { 0x00, 0x12, 0x1a, 0x1e, 0x16, 0x16, 0x12, 0x00 }, /* N */
    { 0x00, 0x0c, 0x12, 0x12, 0x12, 0x12, 0x0c, 0x00 }, /* O */
    { 0x00, 0x1c, 0x12, 0x12, 0x1c, 0x10, 0x10, 0x00 }, /* P */
    { 0x00, 0x0c, 0x12, 0x12, 0x1a, 0x16, 0x0c, 0x02 }, /* Q */
    { 0x00, 0x1c, 0x12, 0x12, 0x1c, 0x12, 0x12, 0x00 }, /* R */
    { 0x00, 0x0c, 0x12, 0x08, 0x04, 0x12, 0x0c, 0x00 }, /* S */
    { 0x00, 0x0e, 0x04, 0x04, 0x04, 0x04, 0x04, 0x00 }, /* T */
    { 0x00, 0x12, 0x12, 0x12, 0x12, 0x12, 0x0c, 0x00 }, /* U */
    { 0x00, 0x12, 0x12, 0x12, 0x12, 0x0c, 0x0c, 0x00 }, /* V */
    { 0x00, 0x12, 0x12, 0x12, 0x1e, 0x1e, 0x12, 0x00 }, /* W */
    { 0x00, 0x12, 0x12, 0x0c, 0x0c, 0x12, 0x12, 0x00 }, /* X */
    { 0x00, 0x11, 0x11, 0x0a, 0x04, 0x04, 0x04, 0x00 }, /* Y */
    { 0x00, 0x1e, 0x02, 0x04, 0x08, 0x10, 0x1e, 0x00 }, /* Z */
    { 0x00, 0x0e, 0x08, 0x08, 0x08, 0x08, 0x0e, 0x00 }, /* [ */
    { 0x00, 0x10, 0x10, 0x08, 0x04, 0x02, 0x02, 0x00 }, /* \ */
    { 0x00, 0x0e, 0x02, 0x02, 0x02, 0x02, 0x0e, 0x00 }, /* ] */
    { 0x00, 0x04, 0x0a, 0x00, 0x00, 0x00, 0x00, 0x00 }, /* ^ */
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1e }, /* _ */
    { 0x00, 0x08, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00 }, /* ` */
    { 0x00, 0x00, 0x00, 0x0e, 0x12, 0x12, 0x0e, 0x00 }, /* a */
    { 0x00, 0x10, 0x10, 0x1c, 0x12, 0x12, 0x1c, 0x00 }, /* b */
    { 0x00, 0x00, 0x00, 0x06, 0x08, 0x08, 0x06, 0x00 }, /* c */
    { 0x00, 0x02, 0x02, 0x0e, 0x12, 0x12, 0x0e, 0x00 }, /* d */
    { 0x00, 0x00, 0x00, 0x0c, 0x16, 0x18, 0x0c, 0x00 }, /* e */
    { 0x00, 0x04, 0x0a, 0x08, 0x1c, 0x08, 0x08, 0x00 }, /* f */
    { 0x00, 0x00, 0x00, 0x0c, 0x12, 0x0e, 0x02, 0x0c }, /* g */
    { 0x00, 0x10, 0x10, 0x1c, 0x12, 0x12, 0x12, 0x00 }, /* h */
    { 0x00, 0x04, 0x00, 0x0c, 0x04, 0x04, 0x0e, 0x00 }, /* i */
    { 0x00, 0x02, 0x00, 0x02, 0x02, 0x02, 0x0a, 0x04 }, /* j */
    { 0x00, 0x10, 0x10, 0x12, 0x1c, 0x12, 0x12, 0x00 }, /* k */
    { 0x00, 0x0c, 0x04, 0x04, 0x04, 0x04, 0x0e, 0x00 }, /* l */
    { 0x00, 0x00, 0x00, 0x1a, 0x15, 0x15, 0x15, 0x00 }, /* m */
    { 0x00, 0x00, 0x00, 0x1c, 0x12, 0x12, 0x12, 0x00 }, /* n */
    { 0x00, 0x00, 0x00, 0x0c, 0x12, 0x12, 0x0c, 0x00 }, /* o */
    { 0x00, 0x00, 0x00, 0x1c, 0x12, 0x1c, 0x10, 0x10 }, /* p */
    { 0x00, 0x00, 0x00, 0x0e, 0x12, 0x0e, 0x02, 0x02 }, /* q */
    { 0x00, 0x00, 0x00, 0x14, 0x1a, 0x10, 0x10, 0x00 }, /* r */
    { 0x00, 0x00, 0x00, 0x06, 0x0c, 0x02, 0x0c, 0x00 }, /* s */
    { 0x00, 0x08, 0x08, 0x1c, 0x08, 0x0a, 0x04, 0x00 }, /* t */
    { 0x00, 0x00, 0x00, 0x12, 0x12, 0x12, 0x0e, 0x00 }, /* u */
    { 0x00, 0x00, 0x00, 0x0a, 0x0a, 0x0a, 0x04, 0x00 }, /* v */
    { 0x00, 0x00, 0x00, 0x11, 0x15, 0x15, 0x0a, 0x00 }, /* w */
    { 0x00, 0x00, 0x00, 0x12, 0x0c, 0x0c, 0x12, 0x00 }, /* x */
    { 0x00, 0x00, 0x00, 0x12, 0x12, 0x0e, 0x12, 0x0c }, /* y */
    { 0x00, 0x00, 0x00, 0x1e, 0x04, 0x08, 0x1e, 0x00 }, /* z */
    { 0x06, 0x08, 0x04, 0x18, 0x04, 0x08, 0x06, 0x00 }, /* { */
    { 0x00, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x00 }, /* | */
    { 0x18, 0x04, 0x08, 0x06, 0x08, 0x04, 0x18, 0x00 }, /* } */
    { 0x00, 0x0a, 0x14, 0x00, 0x00, 0x00, 0x00, 0x00 }, /* ~ */
};
#define NH3DS_SMALLCHARS \
    ((int) (sizeof nh3ds_smallfont / sizeof nh3ds_smallfont[0]))
#define NH3DS_GLYPHS (NH3DS_FONTCHARS + NH3DS_SMALLCHARS)
#define NH3DS_ATLAS_W 256              /* 32 chars per atlas row */
#define NH3DS_ATLAS_H 128              /* 8 + 3 atlas rows are used */
static C3D_Tex nh3ds_glyph_tex;
static Tex3DS_SubTexture nh3ds_glyph_sub[NH3DS_GLYPHS];

enum { NH3DS_LARGE = 0, NH3DS_SMALL };
static const struct { int width, cols; } nh3ds_font[] = {
    { 8, TOP_COLS }, { 5, 80 },
};
/* the player wants the large one all the same (the Y button), then long
 * lines take several rows, or end at the edge in a menu to pick from */
static boolean nh3ds_onlylarge;
#define NH3DS_FONTHINT (nh3ds_onlylarge ? "Y=small font" : "Y=large font")

/* NetHack CLR_* (stored value; -1 = default) -> RGBA, filled at init */
static u32 nh3ds_rgb[16];
static C2D_ImageTint nh3ds_tints[16];
static C2D_ImageTint nh3ds_tints_dim[16]; /* 30% brightness -- the
                                           * under-the-hero glyphs */

/* message ring: putstr(WIN_MESSAGE) + putmsghistory.  200 wrapped
 * lines: the ^P (#prevmsg) browser shows the whole ring, the bottom
 * screen keeps showing the newest tail */
#define NH3DS_NMSGS 200
#define NH3DS_MSGLEN 128
static char nh3ds_msgs[NH3DS_NMSGS][NH3DS_MSGLEN];
static int nh3ds_msg_head;      /* next free slot */
static int nh3ds_msg_count;
static int nh3ds_msg_passing;   /* how many of the newest lines go away
                                 * with the next message: "Count: 12" */
static boolean nh3ds_msg_dirty;

/* per-window bookkeeping (winids are small sequential ints here) */
#define NH3DS_MAXWINID 64
static unsigned char nh3ds_wintype[NH3DS_MAXWINID]; /* NHW_* + 1, 0 = none */

/* popup content buffer: the one MENU/TEXT window whose blocking display
 * we render on the bottom screen */
#define NH3DS_POPLINES 512
#define NH3DS_POPLINELEN (2 * BUFSZ)
/* display_file page budget: content rows that fit between the prompt
 * row and the "[A] continue" row of the bottom-screen popup */
#define NH3DS_PAGEROWS (BOT_ROWS - 3)
static winid nh3ds_pop_win = -1;
static char nh3ds_pop_lines[NH3DS_POPLINES][NH3DS_POPLINELEN];
static int nh3ds_pop_n;
static boolean nh3ds_pop_trunc;
static boolean nh3ds_pop_more; /* a file goes on after the buffered lines */
static char nh3ds_pop_prompt[NH3DS_POPLINELEN];

/* one buffered menu window; items are the add_menu() stream between
 * start_menu and end_menu.  ch == 0 marks non-selectable text
 * (headings, blank filler).  (Declared here, before the render/refresh
 * code below needs nh3ds_menu.active.) */
#define NH3DS_MAXMENU 512
#define NH3DS_MENUROWS 26       /* items on one page of the top screen */
struct nh3ds_menuitem {
    ANY_P id;
    char ch, gch;
    boolean ownch;               /* ch came from the core */
    int attr, clr;               /* clr: -1 = no color */
    long count;                  /* how many of them; -1 = all */
    char str[BUFSZ];
    unsigned itemflags;
};
static struct nh3ds_menu {
    winid win;
    boolean active;
    int n;
    int top;                     /* first item of the page */
    int cursor;                  /* highlighted item */
    int how;                     /* PICK_ONE or PICK_ANY */
    int widest;                  /* columns of the longest line */
    long count;                  /* typed so far, for the next pick */
    boolean trunc;               /* add_menu dropped items: say so */
    struct nh3ds_menuitem item[NH3DS_MAXMENU];
    char prompt[128];
} nh3ds_menu;

/* a text (nh3ds_pop_lines[]) or a menu that is only read, on the top
 * screen: every line in as many rows as it takes */
#define NH3DS_LISTROWS 27       /* one page, with the row of the prompt */
#define NH3DS_MAXROWS 2048
static struct {
    boolean menu;                /* the lines are nh3ds_menu.item[] */
    int widest;                  /* columns of the longest line */
    int font;
    int n, top;                  /* rows, and the first one of the page */
    const char *prompt;
    boolean trunc;
    struct { short line, off, len, indent; } row[NH3DS_MAXROWS];
} nh3ds_list;

/* status bar state, fed by status_update.  The formats and which fields
 * are switched on come from genl_status_enablefield() in windows.c */
extern const char *status_fieldfmt[MAXBLSTATS];
extern boolean status_activefields[MAXBLSTATS];
static char nh3ds_st_val[MAXBLSTATS][MAXVALWIDTH];
static int nh3ds_st_color[MAXBLSTATS];
static unsigned long nh3ds_st_cond;
static boolean nh3ds_st_dirty;

/* ----------------------------------------------------------------------*/
/* console helpers (bottom screen only -- the top screen is citro2d)      */
/* ----------------------------------------------------------------------*/

static PrintConsole nh3ds_botcon;
static PrintConsole *nh3ds_bot;

static void
nh3ds_scr(void) /* select the console for printf(); only the bottom
                 * screen has one (the top screen is the citro2d
                 * stereo viewport) */
{
    consoleSelect(nh3ds_bot);
}

/* ----------------------------------------------------------------------*/
/* GPU renderer: glyph atlas, text, the layered stereo map                */
/* ----------------------------------------------------------------------*/

/* expand the libctru console font into a white-on-transparent RGBA
 * atlas and swizzle it into the PICA's 8x8-morton-tile texture layout
 * (reference: citra's texture_codec.h) */
static boolean
nh3ds_atlas_init(void)
{
    /* within an 8x8 tile, row y starts at morton_row[y] texels and
     * column x adds morton_x[x]; linear image row r lands on morton
     * row r (verified empirically: sprite row s samples morton row s,
     * so storing the glyph rows in order keeps them upright) */
    static const u32 morton_row[8] = { 0x00, 0x02, 0x08, 0x0A, 0x20, 0x22,
                                       0x28, 0x2A };
    static const u32 morton_x[8] = { 0x00, 0x01, 0x04, 0x05, 0x10, 0x11,
                                     0x14, 0x15 };
    static u32 linbuf[NH3DS_ATLAS_W * NH3DS_ATLAS_H];
    static u32 tiled[NH3DS_ATLAS_W * NH3DS_ATLAS_H];
    int ch, r, x, tx, ty;

    for (ch = 0; ch < NH3DS_GLYPHS; ++ch) {
        int ax = (ch & 31) * 8, ay = (ch >> 5) * 8;
        boolean small = (ch >= NH3DS_FONTCHARS);

        for (r = 0; r < 8; ++r) {
            /* five pixels a row, in the low bits */
            u8 bits = small ? nh3ds_smallfont[ch - NH3DS_FONTCHARS][r] << 3
                            : default_font_bin[ch * 8 + r];
            u32 *dst = &linbuf[(ay + r) * NH3DS_ATLAS_W + ax];

            for (x = 0; x < 8; ++x)
                dst[x] = (bits & (0x80u >> x)) ? 0xFFFFFFFFu : 0u;
        }
    }
    for (ty = 0; ty < NH3DS_ATLAS_H / 8; ++ty) {
        for (tx = 0; tx < NH3DS_ATLAS_W / 8; ++tx) {
            u32 *tile = &tiled[(ty * (NH3DS_ATLAS_W / 8) + tx) * 64];

            for (r = 0; r < 8; ++r) {
                const u32 *src =
                    &linbuf[(ty * 8 + r) * NH3DS_ATLAS_W + tx * 8];
                u32 moff = morton_row[r];

                for (x = 0; x < 8; ++x)
                    tile[moff + morton_x[x]] = src[x];
            }
        }
    }
    if (!C3D_TexInit(&nh3ds_glyph_tex, NH3DS_ATLAS_W, NH3DS_ATLAS_H,
                     GPU_RGBA8))
        return FALSE;
    C3D_TexUpload(&nh3ds_glyph_tex, tiled);
    C3D_TexSetFilter(&nh3ds_glyph_tex, GPU_NEAREST, GPU_NEAREST);
    C3D_TexSetWrap(&nh3ds_glyph_tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    C3D_TexFlush(&nh3ds_glyph_tex);
    for (ch = 0; ch < NH3DS_GLYPHS; ++ch) {
        int ax = (ch & 31) * 8, ay = (ch >> 5) * 8;
        int w = nh3ds_font[ch >= NH3DS_FONTCHARS ? NH3DS_SMALL
                                                 : NH3DS_LARGE].width;

        nh3ds_glyph_sub[ch].width = w;
        nh3ds_glyph_sub[ch].height = 8;
        nh3ds_glyph_sub[ch].left = (float) ax / NH3DS_ATLAS_W;
        nh3ds_glyph_sub[ch].right = (float) (ax + w) / NH3DS_ATLAS_W;
        nh3ds_glyph_sub[ch].top = 1.0f - (float) ay / NH3DS_ATLAS_H;
        nh3ds_glyph_sub[ch].bottom =
            1.0f - (float) (ay + 8) / NH3DS_ATLAS_H;
    }
    return TRUE;
}

/* the NetHack classic palette; index by the stored color value
 * (-1/default maps to NO_COLOR's light gray, like the console did) */
static void
nh3ds_palette_init(void)
{
    nh3ds_rgb[0] = C2D_Color32(110, 110, 110, 255); /* CLR_BLACK */
    nh3ds_rgb[1] = C2D_Color32(255, 64, 64, 255);   /* CLR_RED */
    nh3ds_rgb[2] = C2D_Color32(0, 208, 0, 255);     /* CLR_GREEN */
    nh3ds_rgb[3] = C2D_Color32(176, 112, 32, 255);  /* CLR_BROWN */
    nh3ds_rgb[4] = C2D_Color32(96, 112, 255, 255);  /* CLR_BLUE */
    nh3ds_rgb[5] = C2D_Color32(255, 0, 255, 255);   /* CLR_MAGENTA */
    nh3ds_rgb[6] = C2D_Color32(0, 224, 224, 255);   /* CLR_CYAN */
    nh3ds_rgb[7] = C2D_Color32(176, 176, 176, 255); /* CLR_GRAY */
    nh3ds_rgb[8] = C2D_Color32(200, 200, 200, 255); /* NO_COLOR/default */
    nh3ds_rgb[9] = C2D_Color32(255, 144, 0, 255);   /* CLR_ORANGE */
    nh3ds_rgb[10] = C2D_Color32(0, 255, 0, 255);    /* BRIGHT_GREEN */
    nh3ds_rgb[11] = C2D_Color32(255, 232, 0, 255);  /* CLR_YELLOW */
    nh3ds_rgb[12] = C2D_Color32(136, 152, 255, 255);/* BRIGHT_BLUE */
    nh3ds_rgb[13] = C2D_Color32(255, 128, 255, 255);/* BRIGHT_MAGENTA */
    nh3ds_rgb[14] = C2D_Color32(128, 255, 255, 255);/* BRIGHT_CYAN */
    nh3ds_rgb[15] = C2D_Color32(255, 255, 255, 255);/* CLR_WHITE */
}

static int
nh3ds_tintidx(int clr)
{
    return (clr < 0 || clr > 15) ? 8 : clr;
}

/* the palette at greatly reduced brightness (C2D_Color32 packs ABGR):
 * the under-the-hero glyphs use it so they stay out of the hero glyph's
 * way when the slider is near the bottom and the layers overlap */
static u32
nh3ds_dim_rgb(u32 c)
{
    u32 r = (c & 0xFFu) * 3 / 10;
    u32 g = ((c >> 8) & 0xFFu) * 3 / 10;
    u32 b = ((c >> 16) & 0xFFu) * 3 / 10;

    return (c & 0xFF000000u) | (b << 16) | (g << 8) | r;
}

/* one glyph sprite at pixel position (px,py); spaces and unknown
 * characters draw nothing (the atlas background is transparent, so
 * deeper layers show through the gaps) */
static void
nh3ds_glyph(int font, char chr, const C2D_ImageTint *tint, float px,
            float py)
{
    unsigned ch = (unsigned char) chr;
    C2D_Image img;

    if (ch == ' ' || ch == '\0')
        return;
    if (font == NH3DS_SMALL) {
        if (ch < ' ' || ch > '~')
            ch = '?';
        ch += NH3DS_FONTCHARS - ' ';
    }
    img.tex = &nh3ds_glyph_tex;
    img.subtex = &nh3ds_glyph_sub[ch];
    (void) C2D_DrawImageAt(img, px, py, 0.5f, tint, 1.0f, 1.0f);
}

/* the glyph of a map cell, in its own RGB color if it has one; `dim`
 * picks the reduced brightness (under-the-hero layer) */
static void
nh3ds_cell_glyph(const struct nh3ds_cell *cell, float px, float py,
                 boolean dim)
{
    C2D_ImageTint tint;

    if (cell->rgb)
        C2D_PlainImageTint(&tint,
                           dim ? nh3ds_dim_rgb(cell->rgb) : cell->rgb, 1.0f);
    else
        tint = dim ? nh3ds_tints_dim[nh3ds_tintidx(cell->color)]
                   : nh3ds_tints[nh3ds_tintidx(cell->color)];
    nh3ds_glyph(NH3DS_LARGE, cell->c, &tint, px, py);
}

/* store what print_glyph delivered */
static void
nh3ds_set_cell(struct nh3ds_cell *cell, const glyph_info *gip)
{
    uint32 custom = gip->gm.customcolor;

    cell->c = (char) gip->ttychar;
    /* < 0, not <= 0: CLR_BLACK is a real color */
    cell->color = (signed char) (gip->gm.sym.color < 0
                                    ? -1 : gip->gm.sym.color);
    cell->rgb = 0;
    /* a color of the 256-color palette, or the player's own */
    if (custom && iflags.use_color) {
        if ((custom & NH_BASIC_COLOR) != 0)
            cell->color = (signed char) COLORVAL(custom);
        else
            cell->rgb = C2D_Color32((custom >> 16) & 0xFF,
                                    (custom >> 8) & 0xFF,
                                    custom & 0xFF, 255);
    }
    cell->glyph = gip->glyph;
    cell->gflags = gip->gm.glyphflags;
}

/* part of a line on the UI plane (screen depth), from s[off], in a color
 * and with a text attribute.  With `brackets` the color is only for what is
 * inside of [], see MENU_ITEMFLAGS_COLORBRACKETS */
static void
nh3ds_line(int font, int col, int row, const char *s, int off, int len,
           int clr, int attr, boolean brackets)
{
    const C2D_ImageTint *tint, *plain, *colored;
    C2D_ImageTint black;
    float px, py = (float) (row * 8), w = (float) nh3ds_font[font].width;
    boolean inside = FALSE;
    u32 rgb, pale;
    int i;

    attr &= 0x0f; /* without ATR_URGENT and the like */
    if ((attr == ATR_BOLD || attr == ATR_BLINK) && clr < 0)
        clr = CLR_WHITE;
    plain = &nh3ds_tints[nh3ds_tintidx(-1)];
    colored = (attr == ATR_DIM) ? &nh3ds_tints_dim[nh3ds_tintidx(clr)]
                                : &nh3ds_tints[nh3ds_tintidx(clr)];
    rgb = nh3ds_rgb[nh3ds_tintidx(clr)];
    pale = ((rgb & 0x00fefefeu) >> 1) | 0xff000000u;
    C2D_PlainImageTint(&black, C2D_Color32(0, 0, 0, 255), 1.0f);

    for (i = 0; i < off + len && s[i]; ++i) {
        if (s[i] == ']')
            inside = FALSE;
        if (i >= off) {
            px = (float) (col + i - off) * w;
            tint = (brackets && !inside) ? plain : colored;
            if (attr == ATR_INVERSE) {
                if (i == off) /* a margin */
                    (void) C2D_DrawRectSolid(px - 1.0f, py, 0.5f, 1.0f, 8.0f,
                                             rgb);
                (void) C2D_DrawRectSolid(px, py, 0.5f, w, 8.0f, rgb);
                tint = &black;
            } else if (attr == ATR_ULINE || attr == ATR_ITALIC) {
                /* behind the letters, or a g looks like a q */
                (void) C2D_DrawRectSolid(px, py + 7.0f, 0.5f, w, 1.0f, pale);
            }
            nh3ds_glyph(font, s[i], tint, px, py);
        }
        if (s[i] == '[')
            inside = TRUE;
    }
}

/* a text run on the UI plane: col/row in cells of the large font */
static void
nh3ds_text(int col, int row, const char *s, int clr)
{
    nh3ds_line(NH3DS_LARGE, col, row, s, 0, (int) strlen(s), clr, ATR_NONE,
               FALSE);
}

/* the font for a text or list whose longest line has that many columns */
static int
nh3ds_fontfor(int widest)
{
    return (nh3ds_onlylarge || widest <= nh3ds_font[NH3DS_LARGE].cols)
               ? NH3DS_LARGE : NH3DS_SMALL;
}

/* is this glyph flat terrain that belongs on the floor plane? */
static boolean
nh3ds_flat_glyph(int glyph)
{
    int c;

    if (!glyph_is_cmap(glyph))
        return FALSE;
    c = glyph_to_cmap(glyph);
    return is_cmap_room(c) || c == S_corr || c == S_litcorr || c == S_stone
           || c == S_engroom || c == S_engrcorr || c == S_ice || c == S_air
           || c == S_cloud || c == S_pool || c == S_water || c == S_lava
           || c == S_ndoor || c == S_vodbridge || c == S_hodbridge
           || c == S_grass || c == S_sand || c == S_puddle || c == S_sewage;
}

/* which depth layer does a foreground glyph belong to?  (The hero's
 * own glyph is decided per cell -- see nh3ds_cell_layer.) */
static int
nh3ds_glyph_layer(int glyph)
{
    int c, tt;

    if (glyph_is_trap(glyph)) { /* before cmap, which includes them */
        tt = glyph_to_trap(glyph);
        if (is_pit(tt) || is_hole(tt))
            return NH3DS_D_DOWN;    /* an opening below the floor */
        return (tt == WEB) ? NH3DS_D_FURNITURE : NH3DS_D_FLOOR;
    }
    if (glyph_is_cmap(glyph)) {
        c = glyph_to_cmap(glyph);
        if (is_cmap_stairs(c))
            return (c == S_upstair || c == S_upladder || c == S_brupstair
                    || c == S_brupladder) ? NH3DS_D_FURNITURE : NH3DS_D_DOWN;
        if (is_cmap_wall(c) || c == S_tree || c == S_deadtree
            || c == S_bars || c == S_lavawall
            || c == S_vcdbridge || c == S_hcdbridge
            || c == S_hcdoor || c == S_vcdoor || c == S_hodoor
            || c == S_vodoor)
            return NH3DS_D_WALL;
        if (c == S_altar || c == S_grave || c == S_throne || c == S_sink
            || c == S_fountain || c == S_forge || c == S_magic_chest)
            return NH3DS_D_FURNITURE;
        return NH3DS_D_FLOOR;
    }
    if (glyph_is_object(glyph) || glyph_is_monster(glyph)
        || glyph_is_swallow(glyph) || glyph_is_explosion(glyph)
        || glyph_is_warning(glyph) || glyph_is_invisible(glyph))
        return NH3DS_D_ENTITY;
    return NH3DS_D_WALL;
}

/* layer of a map cell; the hero's glyph rises a plane while
 * levitating or flying */
static int
nh3ds_cell_layer(const struct nh3ds_cell *cell)
{
    if (cell->gflags & MG_HERO) {
        return (nh3ds_st_cond & (BL_MASK_LEV | BL_MASK_FLY))
                   ? NH3DS_D_LEV : NH3DS_D_ENTITY;
    }
    return nh3ds_glyph_layer(cell->glyph);
}

/* the map viewport for one eye: every glyph drawn on its layer's
 * plane; `eye` is -1 (left) or +1 (right), `slider` scales the
 * parallax (0 collapses all layers onto the screen plane) */
static void
nh3ds_draw_map_eye(float eye, float slider)
{
    int layer;
    int hx = -1, hy = -1;

    /* painter's order: the deepest layer first */
    for (layer = NH3DS_D_DOWN; layer >= NH3DS_D_WALL; --layer) {
        float dx = eye * 0.5f * slider * (float) nh3ds_depth[layer];
        int cy, mx;

        if (layer == NH3DS_D_UNDER && slider < 0.05f)
            continue; /* flat mode: the under-glyphs would only smear
                       * into the hero glyph -- like tty, the hero
                       * hides what it stands on */

        for (cy = 0; cy < MAP_ROWS; ++cy) {
            int my = (int) nh3ds_vy + cy;
            float py = (float) ((MAP_ROW0 + cy) * 8);

            if (my < 0 || my >= ROWNO)
                continue;
            for (mx = 0; mx < MAP_VIEW_COLS; ++mx) {
                int cx = (int) nh3ds_vx + mx;
                struct nh3ds_cell *cell, *bg, *un;
                int lay;
                float px;

                if (cx < 0 || cx >= COLNO)
                    continue;
                cell = &nh3ds_map[my][cx];
                bg = &nh3ds_mapbg[my][cx];
                un = &nh3ds_mapunder[my][cx];
                if (cell->gflags & MG_HERO)
                    hx = cx, hy = my;
                if (!cell->c || cell->c == ' ')
                    continue;
                lay = nh3ds_cell_layer(cell);
                px = (float) (mx * 8) + dx;
                if (lay == layer)
                    nh3ds_cell_glyph(cell, px, py, FALSE);
                /* terrain behind whatever stands on it -- not behind
                 * walls (they have no floor footprint), not under
                 * the floor's own glyphs (that would double-draw) and
                 * not behind down-openings (stairs/pits are holes in
                 * the floor; the floor plane would cover them) */
                if (layer == NH3DS_D_FLOOR && lay != NH3DS_D_WALL
                    && lay != NH3DS_D_FLOOR && lay != NH3DS_D_DOWN
                    && bg->c && bg->c != ' ')
                    /* the tty shows the primary (above) glyph on this
                     * cell, so the terrain behind it is "under
                     * something" -- keep it well out of its way */
                    nh3ds_cell_glyph(bg, px, py, TRUE);
                /* what the hero stands on, one plane above the floor;
                 * stays put while the hero levitates away from it.
                 * Floor-like glyphs are skipped (the background terrain
                 * already shows them) and so are stale monsters and
                 * transient effect glyphs. */
                if (layer == NH3DS_D_UNDER && (cell->gflags & MG_HERO)
                    && un->c && un->c != ' ' && un->c != bg->c
                    && !nh3ds_flat_glyph(un->glyph)
                    && !glyph_is_monster(un->glyph)
                    && !glyph_is_swallow(un->glyph)
                    && !glyph_is_explosion(un->glyph)
                    && !glyph_is_warning(un->glyph))
                    nh3ds_cell_glyph(un, px, py, TRUE);
            }
        }
    }

    /* the map cursor (getpos -- farlook/travel targeting): a
     * translucent lightblue cube around the targeted tile, two faces
     * one step of depth either side of the tile's own plane; hidden
     * while the cursor sits on the hero */
    if (hx >= 0 && nh3ds_cur_x >= 0 && nh3ds_cur_y >= 0
        && nh3ds_cur_y < ROWNO && nh3ds_cur_x < COLNO
        && !(nh3ds_cur_x == hx && nh3ds_cur_y == hy)) {
        struct nh3ds_cell *cur = &nh3ds_map[nh3ds_cur_y][nh3ds_cur_x];
        float cdepth = (cur->c && cur->c != ' ')
                          ? (float) nh3ds_depth[nh3ds_cell_layer(cur)]
                          : (float) nh3ds_depth[NH3DS_D_FLOOR];
        int cmx = nh3ds_cur_x - (int) nh3ds_vx;
        int cmy = nh3ds_cur_y - (int) nh3ds_vy;

        if (cmx >= 0 && cmx < MAP_VIEW_COLS && cmy >= 0 && cmy < MAP_ROWS) {
            float cpx = (float) (cmx * 8);
            float cpy = (float) ((MAP_ROW0 + cmy) * 8);

            C2D_DrawRectSolid(cpx + eye * 0.5f * slider * (cdepth + 3.0f),
                              cpy, 0.5f, 8.0f, 8.0f,
                              C2D_Color32(136, 152, 255, 77));
            C2D_DrawRectSolid(cpx + eye * 0.5f * slider * (cdepth - 3.0f),
                              cpy, 0.5f, 8.0f, 8.0f,
                              C2D_Color32(136, 152, 255, 77));
        }
    }
}

static void
nh3ds_draw_messages(void)
{
    int i, oldest, n;

    oldest = (nh3ds_msg_head - nh3ds_msg_count + NH3DS_NMSGS) % NH3DS_NMSGS;
    oldest = (oldest + nh3ds_msg_count
              - (nh3ds_msg_count < MSG_ROWS ? nh3ds_msg_count : MSG_ROWS))
             % NH3DS_NMSGS;
    n = (nh3ds_msg_count < MSG_ROWS) ? nh3ds_msg_count : MSG_ROWS;
    for (i = 0; i < MSG_ROWS; ++i) {
        const char *s = "";

        if (i < n)
            s = nh3ds_msgs[(oldest + i) % NH3DS_NMSGS];
        nh3ds_text(0, MSG_ROW0 + i, s, -1);
    }
}

/* take back the lines that weren't meant to stay */
static void
nh3ds_msg_pass(void)
{
    if (nh3ds_msg_passing) {
        nh3ds_msg_head = (nh3ds_msg_head - nh3ds_msg_passing + NH3DS_NMSGS)
                         % NH3DS_NMSGS;
        nh3ds_msg_count -= nh3ds_msg_passing;
        nh3ds_msg_passing = 0;
        nh3ds_msg_dirty = TRUE;
    }
}

/* append one message to the ring; word-wrap s at the bottom-screen width
 * (40) so long messages stay readable on both screens instead of being
 * truncated, and start a new line where s does */

static void
nh3ds_msg_add(const char *s)
{
    const char *p = s ? s : "";

    nh3ds_msg_pass();
    while (*p) {
        char chunk[BOT_COLS + 1];
        int len = (int) strcspn(p, "\r\n");
        const char *cut;

        if (!len) {
            ++p;
            continue;
        }
        if (len <= BOT_COLS) {
            cut = p + len;
        } else {
            cut = p + BOT_COLS; /* break at the last space in range */
            while (cut > p && *cut != ' ')
                --cut;
            if (cut == p)       /* no space at all: hard break */
                cut = p + BOT_COLS;
        }
        len = (int) (cut - p);
        memcpy(chunk, p, (size_t) len);
        chunk[len] = '\0';
        p = cut;
        while (*p == ' ')
            ++p;
        strncpy(nh3ds_msgs[nh3ds_msg_head], chunk, NH3DS_MSGLEN - 1);
        nh3ds_msgs[nh3ds_msg_head][NH3DS_MSGLEN - 1] = '\0';
        nh3ds_msg_head = (nh3ds_msg_head + 1) % NH3DS_NMSGS;
        if (nh3ds_msg_count < NH3DS_NMSGS)
            ++nh3ds_msg_count;
    }
    nh3ds_msg_dirty = TRUE;
}

/* the same for a message that only stays until the next one */
static void
nh3ds_msg_add_passing(const char *s)
{
    int before;

    nh3ds_msg_pass();
    before = nh3ds_msg_head;
    nh3ds_msg_add(s);
    nh3ds_msg_passing = (nh3ds_msg_head - before + NH3DS_NMSGS)
                        % NH3DS_NMSGS;
}

/* strip trailing blanks (the core blank-pads some field values) */
static void
nh3ds_trim(char *s)
{
    size_t n = strlen(s);

    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t'))
        s[--n] = '\0';
}

/* the text of a status field as it is drawn; empty if the field is
 * switched off, not reported yet or has nothing to say */
static void
nh3ds_st_field(int fld, char *seg, size_t seglen)
{
    *seg = '\0';
    if (!status_activefields[fld] || !status_fieldfmt[fld]
        || !nh3ds_st_val[fld][0])
        return;
    (void) snprintf(seg, seglen, status_fieldfmt[fld], nh3ds_st_val[fld]);
    nh3ds_trim(seg);
}

/* draw one piece of a status row if it fits into what is left of it */
static boolean
nh3ds_st_put(int row, int *col, const char *seg, int clr)
{
    int len;

    if (!*col && *seg == ' ')
        ++seg; /* no gap at the start of a row */
    len = (int) strlen(seg);
    if (!len || *col + len > TOP_COLS)
        return FALSE;
    nh3ds_text(*col, ST_ROW0 + row, seg, clr);
    *col += len;
    return TRUE;
}

/* draw the fields of a list that fit.  One that doesn't is passed over,
 * not the rest of the row.  A maximum, or the points after Xp, needs its
 * partner, which is the field before it in the list */
static void
nh3ds_st_row(int row, int *col, const int *flds, int nflds, boolean *shown)
{
    char seg[TOP_COLS + 1];
    int i, fld;

    for (i = 0; i < nflds; ++i) {
        fld = flds[i];
        if (shown[fld])
            continue;
        if ((fld == BL_HPMAX || fld == BL_ENEMAX || fld == BL_EXP)
            && !shown[flds[i - 1]])
            continue;
        nh3ds_st_field(fld, seg, sizeof seg);
        shown[fld] = nh3ds_st_put(row, col, seg, nh3ds_st_color[fld]);
    }
}

/* draw the active conditions, the deadliest first, with the longest of
 * their three names that leaves `reserve` columns of the row free */
static void
nh3ds_st_conditions(int row, int *col, int reserve)
{
    const struct conditions_t *cnd;
    char seg[16];
    int i, lvl, width;

    for (lvl = 0; lvl < 2; ++lvl) {
        width = *col - 1 + reserve; /* the first one has no gap */
        for (i = 0; i < CONDITION_COUNT; ++i)
            if (nh3ds_st_cond & (unsigned long) conditions[i].mask)
                width += 1 + (int) strlen(conditions[i].text[lvl]);
        if (width <= TOP_COLS)
            break;
    }
    for (i = 0; i < CONDITION_COUNT; ++i) {
        cnd = &conditions[cond_idx[i]];
        if (!(nh3ds_st_cond & (unsigned long) cnd->mask))
            continue;
        (void) snprintf(seg, sizeof seg, " %s", cnd->text[lvl]);
        (void) nh3ds_st_put(row, col, seg, CLR_YELLOW);
    }
}

static void
nh3ds_draw_status(void)
{
    /* row 1: who and how healthy; row 2: where and the attributes; row 3:
     * what is wrong, then the rest in order of use */
    static const int row1flds[] = {
        BL_HP, BL_HPMAX, BL_ENE, BL_ENEMAX, BL_XP, BL_EXP, BL_HD, BL_AC,
    };
    static const int row2flds[] = {
        BL_LEVELDESC, BL_STR, BL_DX, BL_CO, BL_IN, BL_WI, BL_CH, BL_TIME,
    };
    static const int row3flds[] = {
        BL_HUNGER, BL_CAP, BL_TIME, BL_GOLD, BL_ALIGN, BL_MC, BL_TOHIT,
        BL_REALTIME, BL_SCORE, BL_WEAPON, BL_ARMOR, BL_TERRAIN, BL_VERS,
    };
    boolean shown[MAXBLSTATS];
    char seg[TOP_COLS + 1];
    int i, col, width;

    (void) memset((genericptr_t) shown, 0, sizeof shown);

    /* the title gets what the other fields of its row leave */
    for (width = 0, i = 0; i < SIZE(row1flds); ++i) {
        nh3ds_st_field(row1flds[i], seg, sizeof seg);
        width += (int) strlen(seg);
    }
    if (width > TOP_COLS)
        width = TOP_COLS;
    nh3ds_st_field(BL_TITLE, seg, sizeof seg);
    seg[TOP_COLS - width] = '\0';
    nh3ds_trim(seg);
    col = 0;
    (void) nh3ds_st_put(0, &col, seg, nh3ds_st_color[BL_TITLE]);
    nh3ds_st_row(0, &col, row1flds, SIZE(row1flds), shown);

    col = 0;
    nh3ds_st_row(1, &col, row2flds, SIZE(row2flds), shown);

    /* hunger and burden stay visible next to the conditions */
    nh3ds_st_field(BL_HUNGER, seg, sizeof seg);
    width = (int) strlen(seg);
    nh3ds_st_field(BL_CAP, seg, sizeof seg);
    width += (int) strlen(seg);
    col = 0;
    nh3ds_st_conditions(2, &col, width);
    nh3ds_st_row(2, &col, row3flds, SIZE(row3flds), shown);
}

static const char *const nh3ds_legend[TOP_ROWS - LEG_ROW0] = {
    "pad=hjkl 2=diag L+pad=run R+pad=travel",
    "A=rest B=inv X=grab Y=search L=shift",
    "START=save SEL=help hold=opts touch=btns",
};

static void
nh3ds_draw_legend(void)
{
    int i;

    for (i = 0; i < TOP_ROWS - LEG_ROW0; ++i)
        nh3ds_text(0, LEG_ROW0 + i, nh3ds_legend[i], -1);
}

/* ----------------------------------------------------------------------*/
/* top-screen view compositor and the citro3d frame loop                  */
/* ----------------------------------------------------------------------*/

static int
nh3ds_menu_selectable(int i); /* defined with the menu code below */

/* the ext-command list state (drawn from the top-screen renderer) */
#define NH3DS_EXTMAX 128
static struct {
    int idx[NH3DS_EXTMAX];   /* all available commands */
    int match[NH3DS_EXTMAX]; /* visible after the prefix filter */
    int n, nm, mtop, cursor, flen;
    char filter[24];
} nh3ds_ext;

/* its own color, or cyan for a line that can't be picked and has neither a
 * color nor an attribute */
static int
nh3ds_menu_color(const struct nh3ds_menuitem *m, boolean pick)
{
    return (m->clr < 0 && !m->attr && !pick) ? CLR_BRIGHT_CYAN : m->clr;
}

/* buffered menu on the top screen (rows: 0 prompt, 1..26 items, 27 page
 * and count, 28 footer) */
static void
nh3ds_draw_menu(void)
{
    int font = nh3ds_fontfor(nh3ds_menu.widest);
    int cols = nh3ds_font[font].cols;
    int row, i, len, npages;
    char line[128];

    nh3ds_line(font, 0, 0, nh3ds_menu.prompt, 0, cols, CLR_WHITE, ATR_NONE,
               FALSE);
    for (row = 0; row < NH3DS_MENUROWS; ++row) {
        const struct nh3ds_menuitem *m;
        boolean pick;

        i = nh3ds_menu.top + row;
        if (i >= nh3ds_menu.n)
            break;
        m = &nh3ds_menu.item[i];
        pick = nh3ds_menu_selectable(i);
        /* '*' is all of them, '#' some */
        (void) snprintf(line, sizeof line, "%c%c ",
                        (i == nh3ds_menu.cursor) ? '>' : ' ',
                        !(pick && (m->itemflags & MENU_ITEMFLAGS_SELECTED))
                            ? ' ' : (m->count > 0L) ? '#' : '*');
        if (m->ch && m->ch != ' ')
            /* four columns as on tty: the core pads lines without a letter
             * for that */
            (void) snprintf(line + 3, sizeof line - 3, "%c - ", m->ch);
        len = (int) strlen(line);
        nh3ds_line(font, 0, row + 1, line, 0, len, -1, ATR_NONE, FALSE);
        nh3ds_line(font, len, row + 1, m->str, 0, cols - len,
                   nh3ds_menu_color(m, pick), m->attr,
                   (m->itemflags & MENU_ITEMFLAGS_COLORBRACKETS) != 0);
    }

    line[0] = '\0';
    npages = (nh3ds_menu.n + NH3DS_MENUROWS - 1) / NH3DS_MENUROWS;
    if (npages > 1)
        (void) snprintf(line, sizeof line, "page %d of %d  ",
                        nh3ds_menu.top / NH3DS_MENUROWS + 1, npages);
    if (nh3ds_menu.widest > TOP_COLS)
        (void) snprintf(eos(line), sizeof line - strlen(line), "%s  ",
                        NH3DS_FONTHINT);
    if (nh3ds_menu.trunc)
        (void) strcat(line, "(list truncated)  ");
    if (nh3ds_menu.count)
        (void) snprintf(eos(line), sizeof line - strlen(line), "Count: %ld",
                        nh3ds_menu.count);
    nh3ds_line(font, 0, TOP_ROWS - 3, line, 0, cols, CLR_WHITE, ATR_NONE,
               FALSE);
    nh3ds_line(font, 0, TOP_ROWS - 2,
               (nh3ds_menu.how == PICK_ANY)
                   ? "pad=move A=mark START or B=done letter=mark"
                   : "pad=move A=ok B=cancel letter=select",
               0, cols, CLR_CYAN, ATR_NONE, FALSE);
}

/* the text of a line of nh3ds_list */
static const char *
nh3ds_list_line(int i)
{
    static char buf[BUFSZ + 4];
    const struct nh3ds_menuitem *m;

    if (!nh3ds_list.menu)
        return nh3ds_pop_lines[i];
    m = &nh3ds_menu.item[i];
    if (!m->ch || m->ch == ' ')
        return m->str;
    (void) snprintf(buf, sizeof buf, "%c - %s", m->ch, m->str);
    return buf;
}

/* rows of a page that are left for the text */
static int
nh3ds_list_page(void)
{
    return NH3DS_LISTROWS - (*nh3ds_list.prompt ? 1 : 0);
}

/* a text, or a menu that is only read (rows: 0 prompt if there is one, then
 * the text to row 26, 28 footer) */
static void
nh3ds_draw_list(void)
{
    int font = nh3ds_list.font, cols = nh3ds_font[font].cols;
    int page = nh3ds_list_page(), row0 = NH3DS_LISTROWS - page;
    int row, i, last;
    char line[80];

    nh3ds_line(font, 0, 0, nh3ds_list.prompt, 0, cols, CLR_WHITE, ATR_NONE,
               FALSE);
    last = nh3ds_list.top + page;
    if (last > nh3ds_list.n)
        last = nh3ds_list.n;
    for (row = row0, i = nh3ds_list.top; i < last; ++i, ++row) {
        const char *s = nh3ds_list_line(nh3ds_list.row[i].line);
        const struct nh3ds_menuitem *m
            = nh3ds_list.menu ? &nh3ds_menu.item[nh3ds_list.row[i].line] : 0;

        nh3ds_line(font, nh3ds_list.row[i].indent,
                   row, s, nh3ds_list.row[i].off, nh3ds_list.row[i].len,
                   !m ? -1 : nh3ds_menu_color(m, nh3ds_menu_selectable(
                                                   nh3ds_list.row[i].line)),
                   m ? m->attr : ATR_NONE,
                   m && (m->itemflags & MENU_ITEMFLAGS_COLORBRACKETS) != 0);
    }
    if (nh3ds_pop_more) { /* a file, its length isn't known */
        (void) strcpy(line, "A=next page B=close");
    } else {
        (void) strcpy(line, (last < nh3ds_list.n) ? "A=next page B=close"
                                                  : "A=continue");
        if (nh3ds_list.n > page) {
            /* after a change of the font a page can start on any row */
            i = (nh3ds_list.top + page - 1) / page + 1;
            (void) snprintf(eos(line), sizeof line - strlen(line),
                            " (%d of %d)", i,
                            i + (nh3ds_list.n - last + page - 1) / page);
        }
        if (nh3ds_list.trunc && last == nh3ds_list.n)
            (void) strcat(line, "  (list truncated)");
    }
    if (nh3ds_list.widest > TOP_COLS)
        (void) snprintf(eos(line), sizeof line - strlen(line), "  %s",
                        NH3DS_FONTHINT);
    nh3ds_line(font, 0, TOP_ROWS - 2, line, 0, cols, CLR_CYAN, ATR_NONE,
               FALSE);
}

/* ext-command list (rows: 0 "#filter_", 1..26 matches, 28 footer) */
static void
nh3ds_draw_ext(void)
{
    char line[96];
    int font = nh3ds_fontfor(80), cols = nh3ds_font[font].cols;
    int i;

    (void) snprintf(line, sizeof line, "#%.22s_", nh3ds_ext.filter);
    nh3ds_line(font, 0, 0, line, 0, cols, CLR_WHITE, ATR_NONE, FALSE);
    for (i = nh3ds_ext.mtop; i < nh3ds_ext.nm && i < nh3ds_ext.mtop + 26;
         ++i) {
        const struct ext_func_tab *ef = &extcmdlist[nh3ds_ext.match[i]];

        (void) snprintf(line, sizeof line, "%s%-*.16s %.60s",
                        (i == nh3ds_ext.cursor) ? "> " : "  ",
                        (font == NH3DS_SMALL) ? 16 : 14, ef->ef_txt,
                        ef->ef_desc ? ef->ef_desc : "");
        nh3ds_line(font, 0, i - nh3ds_ext.mtop + 1, line, 0, cols, -1,
                   ATR_NONE, FALSE);
    }
    if (!nh3ds_ext.nm)
        nh3ds_line(font, 0, 1, "  (no matching command)", 0, cols,
                   CLR_RED, ATR_NONE, FALSE);
    nh3ds_line(font, 0, TOP_ROWS - 3, NH3DS_FONTHINT, 0, cols, CLR_WHITE,
               ATR_NONE, FALSE);
    nh3ds_line(font, 0, TOP_ROWS - 2,
               "A=do B=backspace START=cancel pad=move", 0, cols, CLR_CYAN,
               ATR_NONE, FALSE);
}

/* front-end options: physical-button -> game-key remapping */
enum { NH3DS_BT_A, NH3DS_BT_B, NH3DS_BT_X, NH3DS_BT_Y, NH3DS_BT_SELECT,
       NH3DS_NBTNS };
static char nh3ds_btnmap[NH3DS_NBTNS] = { '.', 'i', ',', 's', '?' };
static const char nh3ds_btnmap_def[NH3DS_NBTNS] = { '.', 'i', ',', 's',
                                                    '?' };
static const char *const nh3ds_btnname[NH3DS_NBTNS] = {
    "A", "B", "X", "Y", "SELECT",
};
static int nh3ds_opt_cursor;
#define NH3DS_OPT_FONT NH3DS_NBTNS /* the line below the buttons */
#define NH3DS_NOPTS (NH3DS_NBTNS + 1)
static int nh3ds_sel_hold;      /* frames SELECT has been held */
#define NH3DS_OPT_HOLD 45      /* ~0.75 s at 60 fps */

static void nh3ds_options_menu(void); /* defined with the input code */
static void nh3ds_cfg_save(void);

/* the Y button in a text or a menu */
static void
nh3ds_font_toggle(void)
{
    nh3ds_onlylarge = !nh3ds_onlylarge;
    nh3ds_cfg_save();
}

/* the palette a button can be mapped to (curated game keys; the
 * d-pad, L/R and START are fixed: movement, run/travel and save) */
static const struct { char key; const char *desc; } nh3ds_keypal[] = {
    { '.', "rest" },       { 'i', "inventory" },  { ',', "pick up" },
    { 's', "search" },     { '?', "help" },       { 'o', "open" },
    { 'c', "close" },      { 'q', "quaff" },      { 'e', "eat" },
    { 'w', "wield" },      { 'W', "wear" },       { 'T', "take off" },
    { 'R', "remove" },     { 'd', "drop" },       { 'r', "read" },
    { 'z', "zap" },        { 'Z', "cast spell" }, { 't', "throw" },
    { 'f', "fire" },       { 'a', "apply" },      { '#', "loot" },
    { 'C', "call" },       { '*', "equip" },      { ';', "look" },
    { '>', "descend" },    { '<', "ascend" },     { 'm', "sneak" },
    { 'S', "save" },
};
#define NH3DS_NPAL ((int) (sizeof nh3ds_keypal / sizeof nh3ds_keypal[0]))

static const char *
nh3ds_keydesc(char c)
{
    int i;

    for (i = 0; i < NH3DS_NPAL; ++i)
        if (nh3ds_keypal[i].key == c)
            return nh3ds_keypal[i].desc;
    return "";
}

/* ^P history browser (rows: 0 header, 1..26 lines, 28 footer) */
static int nh3ds_pmsg_top;      /* oldest line shown (ring index) */

/* the i-th oldest line of the message ring */
static const char *
nh3ds_msg_at(int i)
{
    return nh3ds_msgs[(nh3ds_msg_head - nh3ds_msg_count + i + NH3DS_NMSGS)
                      % NH3DS_NMSGS];
}

static void
nh3ds_draw_prevmsg(void)
{
    char line[TOP_COLS + 1];
    int row, i, last;

    last = nh3ds_pmsg_top + 26;
    if (last > nh3ds_msg_count)
        last = nh3ds_msg_count;
    (void) snprintf(line, sizeof line, "message history %d-%d of %d",
                    nh3ds_pmsg_top + 1, last, nh3ds_msg_count);
    nh3ds_text(0, 0, line, 15);
    for (row = 0; row < 26; ++row) {
        i = nh3ds_pmsg_top + row;
        if (i >= nh3ds_msg_count)
            break;
        nh3ds_text(0, row + 1, nh3ds_msg_at(i), -1);
    }
    nh3ds_text(0, TOP_ROWS - 2, "pad=scroll A/B=back", 6);
}

static void
nh3ds_draw_opts(void)
{
    char line[TOP_COLS + 1];
    int b;

    nh3ds_text(0, 0, "3DS front-end options", 15);
    for (b = 0; b < NH3DS_NBTNS; ++b) {
        (void) snprintf(line, sizeof line, "%s%-6s  '%c'  %s",
                        (b == nh3ds_opt_cursor) ? "> " : "  ",
                        nh3ds_btnname[b], nh3ds_btnmap[b],
                        nh3ds_keydesc(nh3ds_btnmap[b]));
        nh3ds_text(0, b + 1, line, -1);
    }
    (void) snprintf(line, sizeof line, "%slong lines  %s",
                    (nh3ds_opt_cursor == NH3DS_OPT_FONT) ? "> " : "  ",
                    nh3ds_onlylarge ? "large font, in several rows"
                                    : "small font");
    nh3ds_text(0, NH3DS_OPT_FONT + 2, line, -1);
    nh3ds_text(0, TOP_ROWS - 4, "pad=select A/X=change", 6);
    nh3ds_text(0, TOP_ROWS - 3, "START=default B=save+exit", 6);
    nh3ds_text(0, TOP_ROWS - 2, "kept in nh3ds.cfg", 6);
}

/* how much of s goes on a row of that width: up to the last space that
 * fits, or a full row if there is none */
static int
nh3ds_wrap(const char *s, int width)
{
    int n = (int) strlen(s);

    if (n > width) {
        for (n = width; n > 0 && s[n] != ' '; --n)
            ;
        if (!n)
            n = width;
    }
    return n;
}

/* hold-on-exit lines, written over the (frozen) game view */
static void
nh3ds_draw_exit(void)
{
    char line[TOP_COLS + 1];
    const char *s = nh3ds_lastwords;
    int row, n;

    /* two rows for the reason */
    for (row = LEG_ROW0; *s && row < TOP_ROWS - 1; ++row) {
        n = nh3ds_wrap(s, TOP_COLS);
        (void) snprintf(line, sizeof line, "%.*s", n, s);
        nh3ds_text(0, row, line, CLR_RED);
        for (s += n; *s == ' '; ++s)
            ;
    }
    nh3ds_text(0, TOP_ROWS - 1,
               "exit -- press START to return to the launcher", CLR_CYAN);
}

static void
nh3ds_draw_view(float eye, float slider)
{
    switch (nh3ds_view) {
    case NH3DS_VM_EXIT:
        nh3ds_draw_messages();
        nh3ds_draw_map_eye(eye, slider);
        nh3ds_draw_status();
        nh3ds_draw_exit();
        break;
    case NH3DS_VM_MENU:
        nh3ds_draw_menu();
        break;
    case NH3DS_VM_LIST:
        nh3ds_draw_list();
        break;
    case NH3DS_VM_EXT:
        nh3ds_draw_ext();
        break;
    case NH3DS_VM_PREVMSG:
        nh3ds_draw_prevmsg();
        break;
    case NH3DS_VM_OPTS:
        nh3ds_draw_opts();
        break;
    default: /* NH3DS_VM_GAME */
        nh3ds_draw_messages();
        nh3ds_draw_map_eye(eye, slider);
        nh3ds_draw_status();
        nh3ds_draw_legend();
        break;
    }
}

/* one citro3d frame: both eyes when the slider is up, else only the
 * left one (a flat picture) */
static void
nh3ds_frame_draw(void)
{
    float slider = (float) osGet3DSliderState();
    boolean stereo = slider > 0.001f;

    if (stereo != nh3ds_stereo) {
        gfxSet3D(stereo);
        nh3ds_stereo = stereo;
    }
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    C2D_TargetClear(nh3ds_rt_left, C2D_Color32(0, 0, 0, 255));
    C2D_SceneBegin(nh3ds_rt_left);
    C2D_Prepare();
    nh3ds_draw_view(-1.0f, slider);
    if (stereo) {
        C2D_TargetClear(nh3ds_rt_right, C2D_Color32(0, 0, 0, 255));
        C2D_SceneBegin(nh3ds_rt_right);
        C2D_Prepare();
        nh3ds_draw_view(1.0f, slider);
    }
    C3D_FrameEnd(C3D_FRAME_SYNCDRAW);
}

/* redraw the top screen; called whenever anything is dirty.  The LCD
 * keeps scanning out the last transferred frame, so turns without
 * visible changes cost nothing. */
static void
nh3ds_render_frame(void)
{
    /* once the system has asked for the end, the graphics chip may be
     * somebody else's, and waiting for it would never end */
    if (!nh3ds_gpu_ok || nh3ds_closing)
        return;
    nh3ds_frame_draw();
}

static void
nh3ds_gpu_init(void)
{
    int i;

    nh3ds_gpu_ok = FALSE;
    if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE))
        return;
    /* a page of the small font has 2240 characters, and there are two eyes */
    if (!C2D_Init(2 * C2D_DEFAULT_MAX_OBJECTS)) {
        C3D_Fini();
        return;
    }
    nh3ds_rt_left = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    nh3ds_rt_right = C2D_CreateScreenTarget(GFX_TOP, GFX_RIGHT);
    if (!nh3ds_rt_left || !nh3ds_rt_right) {
        C2D_Fini();
        C3D_Fini();
        return;
    }
    (void) C2D_SetTintMode(C2D_TintMult);
    nh3ds_palette_init();
    for (i = 0; i < 16; ++i) {
        C2D_PlainImageTint(&nh3ds_tints[i], nh3ds_rgb[i], 1.0f);
        C2D_PlainImageTint(&nh3ds_tints_dim[i], nh3ds_dim_rgb(nh3ds_rgb[i]),
                           1.0f);
    }
    if (!nh3ds_atlas_init()) {
        /* leave nh3ds_gpu_ok FALSE: frame drawing and the GPU teardown
         * are skipped; sampling an uninitialized texture would be
         * worse than a dark top screen */
        (void) snprintf(nh3ds_lastwords, sizeof nh3ds_lastwords,
                        "glyph atlas init failed -- top screen off");
        nh3ds_lastwords_sticky = TRUE;
        return;
    }
    gfxSet3D(FALSE);
    nh3ds_stereo = FALSE;
    nh3ds_gpu_ok = TRUE;
}

static int nh3ds_wrap_rows(const char *, int); /* defined below */

/* render one page of the popup buffer (wrapped to BOT_COLS) onto the
 * bottom screen, starting with line `top`; returns the first line of the
 * next page, or nh3ds_pop_n after the last one */
static int
nh3ds_draw_popup(int top)
{
    int row = 0, i;

    nh3ds_scr();
    printf("\x1b[2J\x1b[0m");
    if (nh3ds_pop_prompt[0]) {
        printf("\x1b[1;1H\x1b[37;1m%-40.40s", nh3ds_pop_prompt);
        row = 1;
    }
    for (i = top; i < nh3ds_pop_n; ++i) {
        const char *s = nh3ds_pop_lines[i];

        if (i > top && row + (*s ? nh3ds_wrap_rows(s, BOT_COLS) : 1)
                           > NH3DS_PAGEROWS)
            break;
        if (!*s)
            ++row;
        while (*s) {
            char chunk[NH3DS_POPLINELEN];
            int n = 0;

            while (s[n] && n < BOT_COLS)
                ++n;
            if (s[n]) { /* wrap at the last space within the chunk */
                int j = n;

                while (j > 0 && s[j] != ' ')
                    --j;
                if (j > 0)
                    n = j;
            }
            (void) memcpy(chunk, s, (size_t) n);
            chunk[n] = '\0';
            printf("\x1b[%d;1H\x1b[0m%-40.40s", row + 2, chunk);
            ++row;
            s += n;
            while (*s == ' ')
                ++s;
        }
    }
    if (nh3ds_pop_trunc && i >= nh3ds_pop_n)
        printf("\x1b[%d;1H\x1b[0m%-40.40s", BOT_ROWS - 1,
               "(list truncated)");
    printf("\x1b[%d;1H\x1b[0m%-40.40s", BOT_ROWS,
           (i < nh3ds_pop_n || nh3ds_pop_more)
               ? "[A] next page  [B] close" : "[A] continue");
    return i;
}

/* the keyboard is open during play, in place of the verb buttons */
static boolean nh3ds_keys_open;
/* ... and has done its work: a command was typed */
static boolean nh3ds_keys_done;
/* ... and was opened while the game waited for a command */
static boolean nh3ds_keys_cmd;
/* the key that is being read is neither a command nor for the map cursor:
 * the rest of a count at an item prompt, "Bind which key?".  Only the
 * keyboard answers, and of the buttons B (Esc) and START (Enter): the letters
 * that the others stand for would be taken for an item */
static boolean nh3ds_anykey;
/* the question that such a count belongs to, and its first digit until it has
 * been shown */
static char nh3ds_countquery[BUFSZ], nh3ds_countdigit;

static void nh3ds_bot_buttons(void); /* touch verb grid (defined below) */
static void nh3ds_overlay_draw(void); /* the keyboard (defined below) */

/* bottom screen default view: message-history tail + verb buttons */
static void
nh3ds_draw_bot_msgs(void)
{
    int i, n, oldest;

    /* any core-driven bottom redraw ends the keys overlay: its pixels
     * are gone, so its input mode must go too */
    nh3ds_keys_open = FALSE;
    nh3ds_scr();
    printf("\x1b[2J\x1b[0m");
    /* the exit screen has no use for the buttons */
    n = (nh3ds_view == NH3DS_VM_EXIT) ? BOT_ROWS - 1 : TBOT_MSGROWS;
    if (n > nh3ds_msg_count)
        n = nh3ds_msg_count;
    oldest = (nh3ds_msg_head - nh3ds_msg_count + NH3DS_NMSGS) % NH3DS_NMSGS;
    oldest = (oldest + nh3ds_msg_count - n) % NH3DS_NMSGS;
    for (i = 0; i < n; ++i)
        printf("\x1b[%d;1H\x1b[0m%-40.40s", i + 1,
               nh3ds_msgs[(oldest + i) % NH3DS_NMSGS]);
    if (nh3ds_view != NH3DS_VM_EXIT)
        nh3ds_bot_buttons();
}

/* aptMainLoop() turns FALSE when the system wants the process gone: the
 * player has closed it in the HOME menu or pressed the power button.  That
 * is what a hangup is to a terminal, and the game does the same: it is saved
 * as soon as the command in progress is over.  Every loop that waits for the
 * player calls this, and gives up with the answer for "cancel" when it is
 * TRUE; the core asks nothing more after that */
static boolean
nh3ds_gone(void)
{
    if (!nh3ds_closing && !aptMainLoop()) {
        nh3ds_closing = TRUE;
        if (program_state.gameover) {
            /* too late to save, but the bones and the top ten list are still
             * to come: as done_hangup(), which needs signals */
            program_state.done_hup++;
            program_state.stopprint++;
            nhwindows_hangup();
        } else {
            hangup(0); /* only comes back if there is a game to be saved */
        }
    }
    return nh3ds_closing;
}

/* the buttons (and the touch screen) that answer a menu or a prompt */
#define NH3DS_MENUWAIT_MASK \
    (KEY_A | KEY_B | KEY_X | KEY_Y | KEY_START | KEY_SELECT \
     | KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT | KEY_TOUCH)

/* the press that closed a page, picked from a menu or answered a prompt
 * may still be held when the next command is read: nh3ds_next_key()
 * reports nothing until the buttons in this set are let go */
static u32 nh3ds_drain;

/* wait for any button press (edge-triggered: must be released first);
 * returns the button bits, or B when the program has to end */
static u32
nh3ds_wait_button(void)
{
    u32 held;

    do {
        if (nh3ds_gone())
            return KEY_B;
        hidScanInput();
        gspWaitForVBlank();
        held = hidKeysHeld();
    } while (held != 0);
    for (;;) {
        if (nh3ds_gone())
            return KEY_B;
        hidScanInput();
        gspWaitForVBlank();
        held = hidKeysHeld();
        if (held != 0) {
            nh3ds_drain = held & NH3DS_MENUWAIT_MASK;
            return held;
        }
    }
}

/* one row of a line that is shown in as many as it takes: from *off, which
 * is moved to where the next row starts.  Returns its length and, in
 * *indent, how far in it is: what goes on in the next row starts a bit
 * further in */
static int
nh3ds_list_row(const char *s, int *off, int cols, int *indent)
{
    int n;

    *indent = 0;
    if (*off) {
        while (*indent < 20 && s[*indent] == ' ')
            ++*indent;
        *indent += 2;
    }
    n = nh3ds_wrap(s + *off, cols - *indent);
    *off += n;
    while (s[*off] == ' ')
        ++*off;
    return n;
}

/* how many rows a line takes there */
static int
nh3ds_list_rows(const char *s, int cols)
{
    int off = 0, indent, rows = 0;

    do {
        (void) nh3ds_list_row(s, &off, cols, &indent);
        ++rows;
    } while (s[off]);
    return rows;
}

/* set nh3ds_list up from a text or a menu whose longest line has `widest`
 * columns: which font, and what goes on which row */
static void
nh3ds_list_layout(boolean menu, int widest)
{
    int i, n, off, start, indent, cols, lines, r = 0;
    int font = nh3ds_fontfor(widest);
    const char *s;

    nh3ds_list.menu = menu;
    nh3ds_list.widest = widest;
    nh3ds_list.font = font;
    nh3ds_list.top = 0;
    nh3ds_list.prompt = menu ? nh3ds_menu.prompt : nh3ds_pop_prompt;
    nh3ds_list.trunc = menu ? nh3ds_menu.trunc : nh3ds_pop_trunc;
    lines = menu ? nh3ds_menu.n : nh3ds_pop_n;
    cols = nh3ds_font[font].cols;
    for (i = 0; i < lines; ++i) {
        s = nh3ds_list_line(i);
        off = 0;
        do {
            if (r == NH3DS_MAXROWS)
                break;
            start = off;
            n = nh3ds_list_row(s, &off, cols, &indent);
            nh3ds_list.row[r].line = (short) i;
            nh3ds_list.row[r].off = (short) start;
            nh3ds_list.row[r].len = (short) n;
            nh3ds_list.row[r].indent = (short) indent;
            ++r;
        } while (s[off]);
        if (r == NH3DS_MAXROWS)
            nh3ds_list.trunc = TRUE;
    }
    nh3ds_list.n = r;
}

/* the longest line of a text or menu, and of its prompt */
static int
nh3ds_list_widest(boolean menu)
{
    int i, len, widest, lines = menu ? nh3ds_menu.n : nh3ds_pop_n;

    nh3ds_list.menu = menu; /* for nh3ds_list_line() */
    widest = (int) strlen(menu ? nh3ds_menu.prompt : nh3ds_pop_prompt);
    for (i = 0; i < lines; ++i) {
        len = (int) strlen(nh3ds_list_line(i));
        if (len > widest)
            widest = len;
    }
    return widest;
}

/* show nh3ds_list on the top screen, page by page; TRUE if B closed it */
static boolean
nh3ds_list_show(void)
{
    int i, line, page = nh3ds_list_page();
    u32 down;

    nh3ds_keys_open = FALSE; /* the list owns the bottom screen, too */
    for (;;) {
        nh3ds_view = NH3DS_VM_LIST;
        nh3ds_render_frame();
        nh3ds_scr();
        printf("\x1b[2J\x1b[0m\x1b[29;1H\x1b[0m%-40.40s",
               (nh3ds_pop_more || nh3ds_list.top + page < nh3ds_list.n)
                   ? "[A] next page  [B] close" : "[A] continue");
        down = nh3ds_wait_button();
        if ((down & KEY_B) != 0)
            return TRUE;
        if ((down & KEY_Y) != 0 && nh3ds_list.widest > TOP_COLS) {
            /* the other font, from the line at the top on */
            line = nh3ds_list.row[nh3ds_list.top].line;
            nh3ds_font_toggle();
            nh3ds_list_layout(nh3ds_list.menu, nh3ds_list.widest);
            for (i = 0; i < nh3ds_list.n - 1; ++i)
                if (nh3ds_list.row[i].line == line)
                    break;
            nh3ds_list.top = i;
            continue;
        }
        if (nh3ds_list.top + page >= nh3ds_list.n)
            return FALSE;
        nh3ds_list.top += page;
    }
}

/* show the popup buffer page by page; B closes it early.  Lines that are
 * too long for the bottom screen go to the top one */
static void
nh3ds_show_popup(void)
{
    int top = 0, widest = nh3ds_list_widest(FALSE);

    if (widest > BOT_COLS) {
        nh3ds_list_layout(FALSE, widest);
        (void) nh3ds_list_show();
        return;
    }
    do {
        top = nh3ds_draw_popup(top);
    } while (!(nh3ds_wait_button() & KEY_B) && top < nh3ds_pop_n);
}

/* ----------------------------------------------------------------------*/
/* helpers                                                                */
/* ----------------------------------------------------------------------*/

static void
nh3ds_ensure_file(const char *fn)
{
    FILE *f = fopen(fn, "ab");

    if (f)
        (void) fclose(f);
}

/* refresh any dirty region; called once per turn before returning input */
static void
nh3ds_refresh(void)
{
    if (nh3ds_msg_dirty) {
        /* the bottom screen is the message-history tail; redraw it in
         * step.  Refresh runs before each input read and in the
         * synchronous display paths, so it never fires while a
         * menu or popup owns the bottom.  (No pop_win guard: the
         * perm_invent window keeps a MENU winid alive forever, which
         * would block the tail forever.) */
        if (nh3ds_keys_open)
            nh3ds_overlay_draw();
        else
            nh3ds_draw_bot_msgs();
    }
    if (nh3ds_map_dirty || nh3ds_msg_dirty || nh3ds_st_dirty)
        nh3ds_render_frame();
    nh3ds_map_dirty = nh3ds_msg_dirty = nh3ds_st_dirty = FALSE;
}

/* full redraw after something else owned a screen (menus render on the
 * top screen and wipe the map); hands the top screen back to the game
 * view -- nothing else resets nh3ds_view once a menu or the ext-command
 * list has claimed it */
static void
nh3ds_full_redraw(void)
{
    nh3ds_view = NH3DS_VM_GAME;
    nh3ds_msg_dirty = TRUE;
    nh3ds_map_dirty = TRUE;
    nh3ds_st_dirty = TRUE;
    nh3ds_refresh();
}

/* rows that s takes on a screen of that width */
static int
nh3ds_wrap_rows(const char *s, int width)
{
    int rows = 0;

    while (*s) {
        ++rows;
        s += nh3ds_wrap(s, width);
        while (*s == ' ')
            ++s;
    }
    return rows;
}

/* shim_display_file: page a data file (help, the data.base, history,
 * guidebook excerpts -- dlb reaches into nhdat) through the popup buffer:
 * on the bottom screen if every line fits there, else on the top one.  One
 * screenful per button press, B skips the rest. */
#define NH3DS_FILELINE 128
/* a page ends at a blank line if there is one that close to its end: then a
 * diagram or a paragraph isn't torn apart */
#define NH3DS_PAGETAIL 9
static void
nh3ds_display_file(const char *fname, boolean complain)
{
    static long where[NH3DS_POPLINES]; /* of the lines of a page, in fp */
    dlb *fp;
    char line[BUFSZ];
    long linepos = 0L;
    int i, width, pagerows, widest = 0;
    boolean held = FALSE; /* line[] read but not shown yet */
    boolean stop = FALSE;

    fp = dlb_fopen(fname, "r");
    if (!fp) {
        if (complain)
            pline("Cannot open %s.", fname);
        return;
    }
    /* measure it first, so that all pages look the same */
    while (dlb_fgets(line, NH3DS_FILELINE, fp)) {
        line[strcspn(line, "\r\n")] = '\0';
        (void) tabexpand(line);
        if ((int) strlen(line) > widest)
            widest = (int) strlen(line);
    }
    (void) dlb_fseek(fp, 0L, SEEK_SET);

    nh3ds_keys_open = FALSE; /* the popup owns the bottom now */
    nh3ds_pop_trunc = FALSE;
    while (!stop) {
        int rows = 0;

        if (widest <= BOT_COLS)
            width = BOT_COLS, pagerows = NH3DS_PAGEROWS;
        else /* the font can change on any page */
            width = nh3ds_font[nh3ds_fontfor(widest)].cols,
            pagerows = NH3DS_LISTROWS;
        nh3ds_pop_n = 0;
        nh3ds_pop_prompt[0] = '\0';
        while (nh3ds_pop_n < NH3DS_POPLINES) {
            int r;

            if (!held) {
                linepos = dlb_ftell(fp);
                if (!dlb_fgets(line, NH3DS_FILELINE, fp))
                    break; /* end of file */
                line[strcspn(line, "\r\n")] = '\0';
                (void) tabexpand(line);
                held = TRUE;
            }
            /* on the bottom screen the next row isn't indented */
            r = !line[0] ? 1
                : (width == BOT_COLS) ? nh3ds_wrap_rows(line, width)
                  : nh3ds_list_rows(line, width);
            if (rows + r > pagerows && nh3ds_pop_n > 0)
                break; /* line[] stays held for the next page */
            rows += r;
            where[nh3ds_pop_n] = linepos;
            Strcpy(nh3ds_pop_lines[nh3ds_pop_n], line);
            ++nh3ds_pop_n;
            held = FALSE;
        }
        if (!nh3ds_pop_n)
            break; /* nothing left to show */
        nh3ds_refresh();
        nh3ds_pop_more = held;
        if (held && line[0])
            for (i = nh3ds_pop_n - 1;
                 i > 0 && i >= nh3ds_pop_n - NH3DS_PAGETAIL; --i)
                if (!nh3ds_pop_lines[i][0]) {
                    if (i < nh3ds_pop_n - 1) {
                        /* read what follows the blank line once more */
                        (void) dlb_fseek(fp, where[i + 1], SEEK_SET);
                        nh3ds_pop_n = i + 1;
                        held = FALSE;
                    }
                    break;
                }
        if (width == BOT_COLS) {
            (void) nh3ds_draw_popup(0);
            stop = (nh3ds_wait_button() & KEY_B) != 0;
        } else {
            nh3ds_list_layout(FALSE, widest);
            stop = nh3ds_list_show(); /* skip the rest of the file */
        }
        nh3ds_pop_more = FALSE;
    }
    (void) dlb_fclose(fp);
    nh3ds_full_redraw();
}

/* no status field has a value yet */
static void
nh3ds_st_init(void)
{
    int i;

    for (i = 0; i < MAXBLSTATS; ++i) {
        nh3ds_st_val[i][0] = '\0';
        nh3ds_st_color[i] = -1;
    }
}

/* ----------------------------------------------------------------------*/
/* touch: verb buttons (play) and letter keyboard (menus)                 */
/* ----------------------------------------------------------------------*/

/* the bottom screen is 40x30 console cells (8x8 px each); hidTouchRead
 * gives pixels, so the tapped cell is (px / 8, py / 8) */

/* the screen was being touched when last looked at */
static boolean nh3ds_touch_down;

/* edge-detected touch tap; returns TRUE once per fresh press and fills
 * the tapped console cell (0-based col/row) */
static boolean
nh3ds_tap(int *tcol, int *trow)
{
    touchPosition tp;
    boolean down;

    hidScanInput();
    down = (hidKeysHeld() & KEY_TOUCH) != 0;
    *tcol = *trow = -1;
    if (down) {
        hidTouchRead(&tp);
        if (!nh3ds_touch_down) {
            *tcol = tp.px / 8;
            *trow = tp.py / 8;
        }
    }
    nh3ds_touch_down = down;
    return *tcol >= 0;
}

/* verb buttons: below the message tail during play -- 5 rows x 5
 * columns of 8x2-cell buttons (label row + spacer row, one gap row
 * between button rows).  Kick is ^D; force opens the command menu
 * pre-filtered on "force" (it needs a wielded blade); k opens the
 * full keys overlay (digits, ^letters, all punctuation). */
#define TBOT_ROW0 15            /* 0-based console row of the first button */
#define TBOT_STEP 3             /* 2-row button + 1 gap row */
#define TBOT_COLW 8
#define NH3DS_VKEY_KEYS 0x100   /* sentinel: open the keys overlay */
struct nh3ds_verb {
    int key;
    const char label[9];
    const char *pre;            /* ext-menu prefill, or 0 */
};
static const struct nh3ds_verb nh3ds_verbs[] = {
    { 'a', "a:apply ", 0 }, { 'o', "o:open  ", 0 }, { 'c', "c:close ", 0 },
    { 0x04, "^D:kick ", 0 }, { 'q', "q:quaff ", 0 },
    { 'z', "z:zap   ", 0 }, { 'Z', "Z:spell ", 0 }, { 'e', "e:eat   ", 0 },
    { 'r', "r:read  ", 0 }, { 'w', "w:wield ", 0 },
    { 't', "t:throw ", 0 }, { 'f', "f:fire  ", 0 }, { 'd', "d:drop  ", 0 },
    { ';', ";:look  ", 0 }, { '#', "#:loot  ", "loot" },
    { 'T', "T:tkoff ", 0 }, { 'R', "R:rmv   ", 0 }, { 'C', "C:call  ", 0 },
    { '*', "*:equip ", 0 }, { '#', "#:cmd   ", 0 },
    { '>', ">:down  ", 0 }, { '<', "<:up    ", 0 },
    { '#', "F:force ", "force" },
    { NH3DS_VKEY_KEYS, "k:keys  ", 0 },
    { 'm', "m:sneak ", 0 },
};

/* ext-menu prefill queued by the F:force verb button */
static const char *nh3ds_ext_prefill;

/* index of the verb button under a tapped cell, or -1 */
static int
nh3ds_verb_at(int cx, int cy)
{
    int r, c;

    if (cy < TBOT_ROW0 || cy >= TBOT_ROW0 + 5 * TBOT_STEP)
        return -1;
    if ((cy - TBOT_ROW0) % TBOT_STEP >= 2)
        return -1; /* gap row between button rows */
    r = (cy - TBOT_ROW0) / TBOT_STEP;
    c = cx / TBOT_COLW;
    if (c >= 5)
        return -1;
    return r * 5 + c;
}

/* draw the verb grid + a hint line (bottom screen rows 16..30) */
static void
nh3ds_bot_buttons(void)
{
    int r, c;

    nh3ds_scr();
    for (r = 0; r < 5; ++r)
        for (c = 0; c < 5; ++c) {
            /* the drawn block covers exactly the pressable cells: a
             * 2-row x 8-col button, like the keyboard's keys */
            printf("\x1b[%d;%dH\x1b[44m        \x1b[0m",
                   TBOT_ROW0 + r * TBOT_STEP + 1, c * TBOT_COLW + 1);
            printf("\x1b[%d;%dH\x1b[44m\x1b[7m%-8.8s\x1b[0m",
                   TBOT_ROW0 + r * TBOT_STEP + 2, c * TBOT_COLW + 1,
                   nh3ds_verbs[r * 5 + c].label);
        }
    printf("\x1b[30;1H\x1b[36m%-40.40s",
           "L=run R=travel  tap a button");
}

/* the touch keyboard, for prompts and menus and in place of the verb
 * buttons: 5 rows x 10 keys of 4x4 cells (rows 9..28); the detail pane
 * sits above (rows 1..7) and a hint line below (row 29).  Every printable
 * ASCII character but the space is there: L (shift) gives the second sign of
 * a key, which is drawn in its corner, or the uppercase letter; R is ctrl.
 * With L, Esc takes back a digit of a count.  It is DEL, not ^H, because one
 * too many is a command: DEL shows a menu, ^H makes the hero run. */
#define KBD_ROW0 8              /* 0-based console row of the first key */
#define KBD_ROWS 5
#define KBD_STEP 4
#define KBD_COLS 10
#define KBD_COLW 4
#define NH3DS_DEL '\177'
struct nh3ds_key {
    char base, shifted;
};
static const struct nh3ds_key nh3ds_keys[KBD_ROWS * KBD_COLS] = {
    { '1', '!' }, { '2', '@' }, { '3', '#' }, { '4', '$' }, { '5', '%' },
    { '6', '^' }, { '7', '&' }, { '8', '*' }, { '9', '(' }, { '0', ')' },
    { 'q', 'Q' }, { 'w', 'W' }, { 'e', 'E' }, { 'r', 'R' }, { 't', 'T' },
    { 'y', 'Y' }, { 'u', 'U' }, { 'i', 'I' }, { 'o', 'O' }, { 'p', 'P' },
    { 'a', 'A' }, { 's', 'S' }, { 'd', 'D' }, { 'f', 'F' }, { 'g', 'G' },
    { 'h', 'H' }, { 'j', 'J' }, { 'k', 'K' }, { 'l', 'L' }, { ';', ':' },
    { 'z', 'Z' }, { 'x', 'X' }, { 'c', 'C' }, { 'v', 'V' }, { 'b', 'B' },
    { 'n', 'N' }, { 'm', 'M' }, { ',', '<' }, { '.', '>' }, { '/', '?' },
    { '*', '*' }, { '$', '$' }, { '-', '_' }, { '=', '+' }, { '[', '{' },
    { ']', '}' }, { '\\', '|' }, { '\'', '"' }, { '`', '~' },
    { '\033', NH3DS_DEL },
};

static void
nh3ds_kbd_render(void)
{
    int r, c, row, col;

    nh3ds_scr();
    for (r = 0; r < KBD_ROWS; ++r)
        for (c = 0; c < KBD_COLS; ++c) {
            const struct nh3ds_key *k = &nh3ds_keys[r * KBD_COLS + c];

            row = KBD_ROW0 + r * KBD_STEP + 1;
            col = c * KBD_COLW + 1;
            /* a blue border above and on the left, the second sign in it,
             * and the face: each key draws its whole 4x4-cell area */
            if (k->base == '\033')
                printf("\x1b[%d;%dH\x1b[44m Del\x1b[0m", row, col);
            else
                printf("\x1b[%d;%dH\x1b[44m  %c \x1b[0m", row, col,
                       (letter(k->base) || k->shifted == k->base)
                           ? ' ' : k->shifted);
            printf("\x1b[%d;%dH\x1b[44m \x1b[7m   \x1b[0m", row + 1, col);
            if (k->base == '\033')
                printf("\x1b[%d;%dH\x1b[44m \x1b[7mEsc\x1b[0m", row + 2,
                       col);
            else
                printf("\x1b[%d;%dH\x1b[44m \x1b[7m %c \x1b[0m", row + 2,
                       col, k->base);
            printf("\x1b[%d;%dH\x1b[44m \x1b[7m   \x1b[0m", row + 3, col);
        }
    printf("\x1b[29;1H\x1b[36m%-40.40s", "L=second sign R=ctrl");
}

/* character under a tapped cell (L = shift, R = ctrl applied), or 0 */
static int
nh3ds_kbd_map(int cx, int cy)
{
    const struct nh3ds_key *k;
    int r, c, ch;

    r = (cy - KBD_ROW0) / KBD_STEP;
    c = cx / KBD_COLW;
    if (cy < KBD_ROW0 || r >= KBD_ROWS || cx < 0 || c >= KBD_COLS)
        return 0;
    k = &nh3ds_keys[r * KBD_COLS + c];
    ch = (hidKeysHeld() & KEY_L) ? k->shifted : k->base;
    if ((hidKeysHeld() & KEY_R) && ch >= '@' && ch <= 'z')
        ch &= 0x1f; /* ctrl */
    return ch;
}

/* print s word-wrapped into the detail pane above the keyboard */
static void
nh3ds_detail(const char *s)
{
    int row, n;

    nh3ds_scr();
    for (row = 1; row < KBD_ROW0; ++row)
        printf("\x1b[%d;1H\x1b[0m\x1b[K", row);
    for (row = 1; row < KBD_ROW0; ++row) {
        while (*s == ' ')
            ++s;
        if (!*s)
            break;
        n = nh3ds_wrap(s, BOT_COLS);
        printf("\x1b[%d;1H\x1b[0m%.*s", row, n, s);
        s += n;
    }
}

/* the keyboard during play: the newest messages take the place of the
 * detail pane, or the question and the count so far.  B closes */
static void
nh3ds_overlay_draw(void)
{
    int i, n, rows = KBD_ROW0 - 1;

    nh3ds_scr();
    printf("\x1b[2J\x1b[0m");
    if (nh3ds_anykey && *nh3ds_countquery) {
        nh3ds_detail(nh3ds_countquery);
        rows = 1;
    }
    n = (nh3ds_msg_count < rows) ? nh3ds_msg_count : rows;
    for (i = 0; i < n; ++i)
        printf("\x1b[%d;1H\x1b[0m%-40.40s", KBD_ROW0 - rows + i,
               nh3ds_msg_at(nh3ds_msg_count - n + i));
    nh3ds_kbd_render();
    printf("\x1b[29;1H\x1b[36m%-40.40s",
           nh3ds_anykey ? "START=Enter B=cancel L=second sign"
                        : "L=second sign R=ctrl B=close");
}

/* before a key of the game is read: show what has been said since the last
 * one, and see to the keyboard.  It closes when a command has been typed on
 * it, but stays for the rest of a count and for what follows a prefix.  And
 * it opens for nh3ds_anykey */
static void
nh3ds_before_key(boolean anykey)
{
    /* (^A reads the keys for the map cursor one by one, too) */
    nh3ds_anykey = (program_state.input_state != getposInp
                    && (anykey || (!iflags.in_parse
                                   && program_state.input_state
                                      == otherInp)));
    if (nh3ds_anykey) {
        if (nh3ds_countdigit) {
            /* the core shows a count from its second digit on */
            char buf[QBUFSZ];

            Snprintf(buf, sizeof buf, "Count: %c", nh3ds_countdigit);
            nh3ds_msg_add_passing(buf);
            nh3ds_countdigit = '\0';
        }
        if (!nh3ds_keys_open) {
            nh3ds_keys_open = TRUE;
            nh3ds_keys_cmd = FALSE;
            nh3ds_msg_dirty = TRUE;
        }
    } else if (nh3ds_keys_open) {
        boolean rest = (iflags.in_parse
                        && (svc.context.nopick || svc.context.forcefight
                            || svc.context.run || iflags.menu_requested));

        /* a command that was typed on it wants the map cursor now, or is
         * over; or the map cursor or something else that it was opened for
         * is */
        if (!rest && (nh3ds_keys_done
                      || (iflags.in_parse && !nh3ds_keys_cmd))) {
            nh3ds_keys_open = FALSE;
            nh3ds_msg_dirty = TRUE;
        }
    }
    if (!nh3ds_anykey)
        nh3ds_countquery[0] = nh3ds_countdigit = '\0';
    nh3ds_refresh();
}

/* and after it was read */
static void
nh3ds_after_key(int key)
{
    nh3ds_anykey = FALSE;
    if (iflags.in_parse && !digit((char) key) && key != NH3DS_DEL)
        nh3ds_keys_done = TRUE;
}

/* ----------------------------------------------------------------------*/
/* hid input (phase 2b)                                                   */
/* ----------------------------------------------------------------------*/

/* Button mapping (the bottom-screen legend mirrors this):
 *   d-pad / circle pad  hjkl (two held = diagonals yubn)
 *   L+dir = run (HJKL/YUBN); L alone = shift for the touch keyboard
 *   R+dir = 'g' + dir travel (move until something interesting)
 *   A '.' rest          B 'i' inventory      X ',' pick up
 *   Y 's' search        START 'S' save       SELECT '?' help
 *   touch               verb buttons on the bottom screen (nh3ds_verbs)
 * Directions and A auto-repeat while held; the rest are edge-triggered.
 */
#define NH3DS_DIR_MASK (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT)

/* the direction key for a set of d-pad and circle pad bits */
static int
nh3ds_dir_key(u32 dir)
{
    if (dir & KEY_UP)
        return (dir & KEY_LEFT) ? 'y' : (dir & KEY_RIGHT) ? 'u' : 'k';
    if (dir & KEY_DOWN)
        return (dir & KEY_LEFT) ? 'b' : (dir & KEY_RIGHT) ? 'n' : 'j';
    return (dir & KEY_LEFT) ? 'h' : 'l';
}

/* Two directions are a diagonal, but nobody presses or lets go of two in
 * the same frame.  So one direction by itself counts after a moment, or when
 * it's let go before that, and one that is left over from a diagonal has to
 * wait longer.  Takes what the pad has in this frame, returns what counts;
 * `forget` when the buttons are somebody else's */
#define NH3DS_DIR_SETTLE 4      /* frames, 60 a second */
#define NH3DS_DIR_LEFTOVER 10
static u32
nh3ds_dir_settle(u32 dir, boolean forget)
{
    static u32 now;             /* what is held */
    static int wait;            /* frames until it counts */
    static boolean spent;       /* letting go of it means nothing */
    u32 before = now;

    if (forget) {
        now = dir;
        wait = NH3DS_DIR_SETTLE;
        spent = TRUE;
        return 0;
    }
    if (dir != before) {
        now = dir;
        if (!dir) /* a short tap */
            return spent ? 0 : before;
        if ((dir & before) == dir) { /* one of two was let go */
            wait = NH3DS_DIR_LEFTOVER;
            spent = TRUE;
        } else {
            wait = ((dir & (KEY_UP | KEY_DOWN))
                    && (dir & (KEY_LEFT | KEY_RIGHT))) ? 0 : NH3DS_DIR_SETTLE;
            spent = FALSE;
        }
    }
    if (!dir)
        return 0;
    if (wait > 0) {
        --wait;
        return 0;
    }
    spent = TRUE;
    return dir;
}

static int
nh3ds_next_key(void) /* 0 = nothing to report this frame */
{
    static int last_key;
    static u32 last_mask;
    static int frames_since;
    static int travel_armed;
    static int travel_dir;      /* the direction that belongs to a 'g' */
    u32 held, btns, dir;
    int key = 0;
    boolean repeatable = FALSE;
    static float last_slider = -1.0f;

    /* depth control without a keypress: re-render once when the 3D
     * slider moves (the usual per-turn redraw would wait for a move) */
    {
        float slider = (float) osGet3DSliderState();

        if (last_slider < 0.0f)
            last_slider = slider;
        if (slider != last_slider) {
            last_slider = slider;
            nh3ds_render_frame();
        }
    }

    hidScanInput();
    gspWaitForVBlank();
    held = hidKeysHeld(); /* KEY_UP.. include the circle pad */
    nh3ds_drain &= held;
    if (nh3ds_drain) {
        /* the same as a frame without a key */
        last_key = 0, last_mask = 0, frames_since = 0;
        travel_armed = FALSE;
        travel_dir = 0;
        (void) nh3ds_dir_settle(held & NH3DS_DIR_MASK, TRUE);
        return 0;
    }
    btns = held & (KEY_A | KEY_B | KEY_X | KEY_Y | KEY_START | KEY_SELECT);
    if (nh3ds_anykey) {
        int tcol, trow;

        last_key = 0, last_mask = 0, frames_since = 0;
        travel_dir = 0;
        (void) nh3ds_dir_settle(held & NH3DS_DIR_MASK, TRUE);
        if (btns) {
            nh3ds_drain = btns;
            return (btns & KEY_B) ? '\033' : (btns & KEY_START) ? '\n' : 0;
        }
        return nh3ds_tap(&tcol, &trow) ? nh3ds_kbd_map(tcol, trow) : 0;
    }
    dir = nh3ds_dir_settle(held & NH3DS_DIR_MASK, FALSE);

    if (travel_dir) { /* also if the pad has been let go since the 'g' */
        key = travel_dir;
        travel_dir = 0;
        last_key = key;
        last_mask = held;
        frames_since = 0;
        return key;
    }
    if (dir) {
        key = nh3ds_dir_key(dir);
        if (held & KEY_L)
            key = key - 'a' + 'A'; /* run: HJKL / YUBN (L = shift too) */
        else if (held & KEY_R && !travel_armed) {
            travel_armed = TRUE;
            travel_dir = key;
            return 'g'; /* travel: move until something interesting; the
                         * direction follows */
        }
        repeatable = TRUE;
    } else if (btns && (!nh3ds_keys_open
                        /* A picks a position, with the keyboard up as well */
                        || ((btns & KEY_A)
                            && program_state.input_state == getposInp))) {
        if (btns & KEY_A)
            key = nh3ds_btnmap[NH3DS_BT_A], repeatable = TRUE;
        else if (btns & KEY_B)
            /* in getpos (farlook/travel cursor mode) B is the escape */
            key = (program_state.input_state == getposInp)
                      ? '\033' : nh3ds_btnmap[NH3DS_BT_B];
        else if (btns & KEY_X)
            key = nh3ds_btnmap[NH3DS_BT_X];
        else if (btns & KEY_Y)
            key = nh3ds_btnmap[NH3DS_BT_Y];
        else if (btns & KEY_START)
            key = 'S';
    }
    /* SELECT: '?' on tap, the front-end options screen when held.
     * Movement keys take priority and the keys overlay owns SELECT
     * while it is up. */
    if (!(held & NH3DS_DIR_MASK) && !nh3ds_keys_open
        && (btns & KEY_SELECT)) {
        if (++nh3ds_sel_hold >= NH3DS_OPT_HOLD) {
            nh3ds_sel_hold = 0;
            last_key = 0, last_mask = 0, frames_since = 0;
            nh3ds_options_menu();
            return 0;
        }
    } else if (nh3ds_sel_hold > 0) {
        boolean tapped = (nh3ds_sel_hold < NH3DS_OPT_HOLD);

        nh3ds_sel_hold = 0;
        if (tapped && !nh3ds_keys_open) {
            last_key = '?', last_mask = held, frames_since = 0;
            return '?';
        }
    }
    if (!(held & NH3DS_DIR_MASK))
        travel_armed = FALSE; /* R+dir re-arms from the start */

    if (nh3ds_keys_open) {
        /* keys overlay: taps type characters and B closes, but the
         * d-pad stays live, for a step or the direction after a prefix */
        if (btns & KEY_B) {
            nh3ds_keys_open = FALSE;
            nh3ds_draw_bot_msgs();
            nh3ds_drain = KEY_B; /* it isn't the inventory key as well */
            last_key = 0;
            last_mask = 0;
            frames_since = 0;
            return 0;
        }
        if (!key) {
            int tcol, trow;

            if (nh3ds_tap(&tcol, &trow)) {
                int ch = nh3ds_kbd_map(tcol, trow);

                if (ch) {
                    last_key = 0;
                    last_mask = 0;
                    frames_since = 0;
                    /* the pad isn't an answer to what comes next */
                    (void) nh3ds_dir_settle(held & NH3DS_DIR_MASK, TRUE);
                    return ch;
                }
            }
            last_key = 0;
            last_mask = 0;
            frames_since = 0;
            return 0;
        }
        /* a d-pad direction: fall through so it answers the prompt */
    }

    if (!key) {
        int tcol, trow;

        if (nh3ds_tap(&tcol, &trow)) {
            int vi = nh3ds_verb_at(tcol, trow);

            if (vi >= 0) {
                const struct nh3ds_verb *v = &nh3ds_verbs[vi];

                last_key = 0;
                last_mask = 0;
                frames_since = 0;
                if (v->key == NH3DS_VKEY_KEYS) {
                    nh3ds_keys_open = TRUE;
                    nh3ds_keys_done = FALSE;
                    nh3ds_keys_cmd = iflags.in_parse;
                    nh3ds_overlay_draw();
                    return 0;
                }
                if (v->pre)
                    nh3ds_ext_prefill = v->pre;
                (void) nh3ds_dir_settle(held & NH3DS_DIR_MASK, TRUE);
                return v->key;
            }
        }
        last_key = 0;
        last_mask = 0;
        frames_since = 0;
        return 0;
    }
    ++frames_since;
    if (key == last_key && held == last_mask && !repeatable)
        return 0; /* non-repeatable button still held */
    if (key == last_key && held == last_mask && frames_since < 8)
        return 0; /* auto-repeat throttle (~130 ms) */
    last_key = key;
    last_mask = held;
    frames_since = 0;
    /* a button answers getpos once; only the pad repeats there */
    if (!dir && program_state.input_state == getposInp)
        nh3ds_drain = btns;
    return key;
}

/* blocking read used by both input events */
static int
nh3ds_read_key(void)
{
    int key;

    for (;;) {
        if (nh3ds_gone())
            return '\033';
        key = nh3ds_next_key();
        if (key)
            return key;
    }
}

/* ----------------------------------------------------------------------*/
/* menus (phase 2c)                                                       */
/* ----------------------------------------------------------------------*/

/* (the menu state structs live near the top of the file, before the
 * refresh code that checks nh3ds_menu.active) */

static int
nh3ds_menu_selectable(int i)
{
    /* tty's rule: selectable iff the core gave the item an identifier
     * (headers/headings arrive with a zero id) */
    return nh3ds_menu.item[i].id.a_void != 0;
}

/* the first item of a page that can be picked, or -1 */
static int
nh3ds_menu_first(int top)
{
    int i;

    for (i = top; i < nh3ds_menu.n && i < top + NH3DS_MENUROWS; ++i)
        if (nh3ds_menu_selectable(i))
            return i;
    return -1;
}

/* turn to a page.  One without anything to pick can be looked at, too: the
 * cursor stays where it was */
static void
nh3ds_menu_turn(int page)
{
    int i, last = (nh3ds_menu.n - 1) / NH3DS_MENUROWS;

    page = max(0, min(page, last));
    nh3ds_menu.top = page * NH3DS_MENUROWS;
    if ((i = nh3ds_menu_first(nh3ds_menu.top)) >= 0)
        nh3ds_menu.cursor = i;
}

/* put the cursor on an item and show its page */
static void
nh3ds_menu_goto(int i)
{
    nh3ds_menu.cursor = i;
    nh3ds_menu.top = i / NH3DS_MENUROWS * NH3DS_MENUROWS;
}

/* tty assigns keyboard accelerators itself to items that arrived
 * without one (the pickup menu passes ch = 0 for floor objects), from 'a'
 * on every page */
static void
nh3ds_menu_assign_accels(void)
{
    char menu_ch = 'a';
    int i;

    for (i = 0; i < nh3ds_menu.n; ++i) {
        struct nh3ds_menuitem *m = &nh3ds_menu.item[i];

        if (i % NH3DS_MENUROWS == 0)
            menu_ch = 'a';
        m->ownch = (m->ch != 0);
        if (m->id.a_void && !m->ch)
            m->ch = menu_ch++;
    }
}

/* render the buffered menu on the TOP screen (the map is paused while
 * a menu owns the screen).  The bottom screen shows the keyboard plus the
 * highlighted item's full text (lines on the top screen end at its edge) */
static void
nh3ds_menu_render(void)
{
    nh3ds_keys_open = FALSE; /* the menu owns the bottom screen now */
    nh3ds_view = NH3DS_VM_MENU;
    nh3ds_render_frame();

    nh3ds_scr();
    printf("\x1b[2J\x1b[0m");
    nh3ds_kbd_render();
    nh3ds_detail(nh3ds_menu.item[nh3ds_menu.cursor].str);
}

/* show a menu that is only read, page by page; B closes it early */
static void
nh3ds_menu_show(void)
{
    nh3ds_list_layout(TRUE, nh3ds_list_widest(TRUE));
    (void) nh3ds_list_show();
}

/* wait for one edge-triggered button press or touch tap; returns the
 * hid keys-down bits (0 for a tap, with the tapped cell in *tcol and
 * *trow).  L/R are excluded from the release wait: L is the shift
 * modifier for the touch keyboard and must stay holdable.  Returns B when
 * the program has to end; where that isn't "cancel" the caller has to look
 * at nh3ds_closing. */
static u32
nh3ds_menu_input(int *tcol, int *trow)
{
    u32 down;

    *tcol = *trow = -1;
    /* wait for everything (incl. touch) to be released ... */
    do {
        if (nh3ds_gone())
            return KEY_B;
        hidScanInput();
        gspWaitForVBlank();
    } while (hidKeysHeld() & NH3DS_MENUWAIT_MASK);
    /* ... then for a fresh press or tap */
    for (;;) {
        int tc, tr;

        if (nh3ds_gone())
            return KEY_B;
        gspWaitForVBlank(); /* pace the spin to the frame rate */
        if (nh3ds_tap(&tc, &tr)) {
            *tcol = tc;
            *trow = tr;
            nh3ds_drain = KEY_TOUCH;
            return 0; /* tap: caller reads *tcol / *trow */
        }
        down = hidKeysDown();
        if (down)
            break;
    }
    nh3ds_drain = down & NH3DS_MENUWAIT_MASK;
    return down;
}

/* mark an item, or all but the count that was typed, or take the mark away
 * again: what tty's toggle_menu_curr() does */
static void
nh3ds_menu_toggle(struct nh3ds_menuitem *m)
{
    if (nh3ds_menu.count > 0L) {
        m->itemflags |= MENU_ITEMFLAGS_SELECTED;
        m->count = nh3ds_menu.count;
    } else {
        m->itemflags ^= MENU_ITEMFLAGS_SELECTED;
        m->count = -1L;
    }
}

/* mark (1), unmark (2) or invert (0) all items from `from` up to `to` that
 * let themselves be handled in bulk */
static void
nh3ds_menu_bulk(int from, int to, int mode)
{
    struct nh3ds_menuitem *m;
    boolean marked;
    int i;

    for (i = from; i < to && i < nh3ds_menu.n; ++i) {
        m = &nh3ds_menu.item[i];
        marked = (m->itemflags & MENU_ITEMFLAGS_SELECTED) != 0;
        if (!nh3ds_menu_selectable(i) || (mode == 1 && marked)
            || (mode == 2 && !marked)
            || !menuitem_invert_test(mode, m->itemflags, marked))
            continue;
        m->itemflags ^= MENU_ITEMFLAGS_SELECTED;
        m->count = -1L;
    }
}

/* pick an item in a PICK_ONE menu */
static void
nh3ds_menu_choose(int i)
{
    nh3ds_menu.cursor = i;
    nh3ds_menu.item[i].itemflags |= MENU_ITEMFLAGS_SELECTED;
    nh3ds_menu.item[i].count = (nh3ds_menu.count > 0L) ? nh3ds_menu.count
                                                       : -1L;
}

/* the item that ch is the letter of: on this page, or if it has a letter of
 * its own, on any; -1 if there is none */
static int
nh3ds_menu_byletter(int ch)
{
    int i;

    for (i = nh3ds_menu.top;
         i < nh3ds_menu.n && i < nh3ds_menu.top + NH3DS_MENUROWS; ++i)
        if (nh3ds_menu_selectable(i) && nh3ds_menu.item[i].ch == ch)
            return i;
    for (i = 0; i < nh3ds_menu.n; ++i)
        if (nh3ds_menu_selectable(i) && nh3ds_menu.item[i].ownch
            && nh3ds_menu.item[i].ch == ch)
            return i;
    return -1;
}

/* mark every item of the group ch (an object class); in a PICK_ONE menu it
 * has to be the only one there.  FALSE: there is no such group */
static boolean
nh3ds_menu_group(int ch)
{
    int i, only = -1, cnt = 0;

    for (i = 0; i < nh3ds_menu.n; ++i)
        if (nh3ds_menu_selectable(i) && nh3ds_menu.item[i].gch == ch) {
            only = i;
            ++cnt;
        }
    if (!cnt || (nh3ds_menu.how == PICK_ONE && cnt > 1))
        return FALSE;
    if (nh3ds_menu.how == PICK_ONE) {
        nh3ds_menu_choose(only);
        return TRUE;
    }
    for (i = 0; i < nh3ds_menu.n; ++i)
        if (nh3ds_menu_selectable(i) && nh3ds_menu.item[i].gch == ch) {
            /* a count doesn't change one that is marked, it unmarks it */
            if (nh3ds_menu.item[i].itemflags & MENU_ITEMFLAGS_SELECTED) {
                nh3ds_menu.item[i].itemflags &= ~MENU_ITEMFLAGS_SELECTED;
                nh3ds_menu.item[i].count = -1L;
            } else {
                nh3ds_menu_toggle(&nh3ds_menu.item[i]);
            }
        }
    return TRUE;
}

static boolean nh3ds_swkbd(const char *, char *, size_t); /* below */

/* mark every item with some text in it; in a PICK_ONE menu pick the first.
 * FALSE: there is none */
static boolean
nh3ds_menu_search(void)
{
    char text[BUFSZ], pattern[BUFSZ + 2];
    boolean found = FALSE;
    int i;

    if (!nh3ds_swkbd("Search for:", text, sizeof text) || !*text)
        return FALSE;
    Snprintf(pattern, sizeof pattern, "*%s*", text);
    for (i = 0; i < nh3ds_menu.n; ++i)
        if (nh3ds_menu_selectable(i)
            && pmatchi(pattern, nh3ds_menu.item[i].str)) {
            if (!found)
                nh3ds_menu_goto(i);
            found = TRUE;
            if (nh3ds_menu.how == PICK_ONE) {
                nh3ds_menu_choose(i);
                break;
            }
            nh3ds_menu_toggle(&nh3ds_menu.item[i]);
        }
    return found;
}

/* a key of the touch keyboard in a menu, in the order of tty's
 * process_menu_window(): 1 = done, -1 = cancelled, 0 = go on */
static int
nh3ds_menu_key(int ch)
{
    int i, cmd, page = nh3ds_menu.top / NH3DS_MENUROWS;
    boolean one = (nh3ds_menu.how == PICK_ONE);

    if (ch == '\033') {
        if (!nh3ds_menu.count)
            return -1;
        nh3ds_menu.count = 0L;
        return 0;
    }
    if (ch == NH3DS_DEL) {
        nh3ds_menu.count /= 10L;
        return 0;
    }
    i = nh3ds_menu_byletter(ch);
    if (i >= 0) {
        nh3ds_menu_goto(i);
        if (one) {
            nh3ds_menu_choose(i);
            return 1;
        }
        nh3ds_menu_toggle(&nh3ds_menu.item[i]);
    } else if (digit((char) ch)
               /* '0' is the class of iron balls, too */
               && (nh3ds_menu.count || !nh3ds_menu_group(ch))) {
        nh3ds_menu.count = AppendLongDigit(nh3ds_menu.count,
                                           (long) (ch - '0'));
        if (nh3ds_menu.count < 0L) /* too much for a long */
            nh3ds_menu.count = 0L;
        return 0;
    } else if (digit((char) ch) || (one && nh3ds_menu_group(ch))) {
        if (one)
            return 1;
    } else if ((cmd = get_menu_key_cmd((char) ch)) != MENUCMD_NONE) {
        switch (cmd) {
        case MENUCMD_FIRST_PAGE:
            nh3ds_menu_turn(0);
            break;
        case MENUCMD_LAST_PAGE:
            nh3ds_menu_turn(nh3ds_menu.n);
            break;
        case MENUCMD_NEXT_PAGE:
            nh3ds_menu_turn(page + 1);
            break;
        case MENUCMD_PREVIOUS_PAGE:
            nh3ds_menu_turn(page - 1);
            break;
        case MENUCMD_SELECT_ALL:
            if (!one)
                nh3ds_menu_bulk(0, nh3ds_menu.n, 1);
            break;
        case MENUCMD_UNSELECT_ALL:
            nh3ds_menu_bulk(0, nh3ds_menu.n, 2);
            break;
        case MENUCMD_INVERT_ALL:
            if (!one)
                nh3ds_menu_bulk(0, nh3ds_menu.n, 0);
            break;
        case MENUCMD_SELECT_PAGE:
            if (!one)
                nh3ds_menu_bulk(nh3ds_menu.top,
                                nh3ds_menu.top + NH3DS_MENUROWS, 1);
            break;
        case MENUCMD_UNSELECT_PAGE:
            nh3ds_menu_bulk(nh3ds_menu.top,
                            nh3ds_menu.top + NH3DS_MENUROWS, 2);
            break;
        case MENUCMD_INVERT_PAGE:
            if (!one)
                nh3ds_menu_bulk(nh3ds_menu.top,
                                nh3ds_menu.top + NH3DS_MENUROWS, 0);
            break;
        case MENUCMD_SEARCH:
            if (nh3ds_menu_search() && one)
                return 1;
            break;
        default:
            break;
        }
    } else {
        (void) nh3ds_menu_group(ch);
    }
    nh3ds_menu.count = 0L; /* used up */
    return 0;
}

/* interactive menu selection; returns the number of picks (or -1) and
 * fills *menulist with a menu_item array (core allocator; the core
 * frees it) */
static int
nh3ds_menu_pick(int how, MENU_ITEM_P **menulist)
{
    int i, n, res;
    MENU_ITEM_P *out;

    nh3ds_menu.how = how;
    nh3ds_menu.count = 0L;
    nh3ds_menu.top = 0;
    nh3ds_menu.cursor = -1;
    nh3ds_menu_assign_accels();
    nh3ds_menu.widest = (int) strlen(nh3ds_menu.prompt);
    for (i = 0; i < nh3ds_menu.n; ++i) {
        n = 3 + (nh3ds_menu.item[i].ch ? 4 : 0)
            + (int) strlen(nh3ds_menu.item[i].str);
        if (n > nh3ds_menu.widest)
            nh3ds_menu.widest = n;
        if (nh3ds_menu.cursor < 0 && nh3ds_menu_selectable(i))
            nh3ds_menu.cursor = i;
    }
    if (nh3ds_menu.cursor < 0)
        return -1; /* nothing selectable */
    if (how == PICK_ONE) /* the core's own choice, if it has one */
        for (i = 0; i < nh3ds_menu.n; ++i)
            if (nh3ds_menu_selectable(i)
                && (nh3ds_menu.item[i].itemflags & MENU_ITEMFLAGS_SELECTED)) {
                nh3ds_menu_goto(i);
                break;
            }

    for (res = 0; !res; ) {
        u32 down;
        int tcol, trow, ch;

        nh3ds_menu_render();
        down = nh3ds_menu_input(&tcol, &trow);
        if (nh3ds_closing)
            return -1; /* whatever was marked so far */
        if (tcol >= 0) {
            /* touch: a key; the list itself is on the top screen and not
             * touchable */
            if ((ch = nh3ds_kbd_map(tcol, trow)) != 0)
                res = nh3ds_menu_key(ch);
        } else if (down & KEY_DUP) {
            for (i = nh3ds_menu.cursor - 1; i >= 0; --i)
                if (nh3ds_menu_selectable(i))
                    break;
            if (i < 0) /* top of the list: go on at the bottom */
                for (i = nh3ds_menu.n - 1; i > nh3ds_menu.cursor; --i)
                    if (nh3ds_menu_selectable(i))
                        break;
            nh3ds_menu_goto(i);
        } else if (down & KEY_DDOWN) {
            for (i = nh3ds_menu.cursor + 1; i < nh3ds_menu.n; ++i)
                if (nh3ds_menu_selectable(i))
                    break;
            if (i == nh3ds_menu.n) /* bottom: go on at the top */
                for (i = 0; i < nh3ds_menu.cursor; ++i)
                    if (nh3ds_menu_selectable(i))
                        break;
            nh3ds_menu_goto(i);
        } else if (down & KEY_DLEFT) {
            nh3ds_menu_turn(nh3ds_menu.top / NH3DS_MENUROWS - 1);
        } else if (down & KEY_DRIGHT) {
            nh3ds_menu_turn(nh3ds_menu.top / NH3DS_MENUROWS + 1);
        } else if (down & KEY_B) {
            if (nh3ds_menu.count)
                nh3ds_menu.count = 0L; /* only the count */
            else
                res = (how == PICK_ONE) ? -1 /* cancel */
                                        : 1; /* done, keep the marks */
        } else if ((down & KEY_Y) && nh3ds_menu.widest > TOP_COLS) {
            nh3ds_font_toggle();
        } else if ((nh3ds_menu.cursor < nh3ds_menu.top
                    || nh3ds_menu.cursor >= nh3ds_menu.top + NH3DS_MENUROWS)
                   && (down & (KEY_A | (how == PICK_ONE ? KEY_START | KEY_X
                                                        : 0)))) {
            /* there is nothing to pick on this page: show what would be
             * picked, don't pick it unseen */
            nh3ds_menu_goto(nh3ds_menu.cursor);
        } else if (down & (KEY_A | KEY_START)) {
            if (how == PICK_ONE) {
                nh3ds_menu_choose(nh3ds_menu.cursor);
                res = 1;
            } else if (down & KEY_A) {
                nh3ds_menu_toggle(&nh3ds_menu.item[nh3ds_menu.cursor]);
                nh3ds_menu.count = 0L;
            } else {
                res = 1; /* START: done, keep the marks */
            }
        } else if (down & KEY_X) {
            /* grab: in a multi-select menu ("Things that are here")
             * take everything selectable and confirm; PICK_ONE acts
             * like A (take the cursor item) */
            if (how == PICK_ONE) {
                nh3ds_menu_choose(nh3ds_menu.cursor);
            } else {
                for (i = 0; i < nh3ds_menu.n; ++i)
                    if (nh3ds_menu_selectable(i))
                        nh3ds_menu.item[i].itemflags |=
                            MENU_ITEMFLAGS_SELECTED;
            }
            res = 1;
        }
        /* SELECT: ignored for now */
    }
    if (res < 0)
        return -1;
    n = 0;
    for (i = 0; i < nh3ds_menu.n; ++i)
        if ((nh3ds_menu.item[i].itemflags & MENU_ITEMFLAGS_SELECTED)
            && nh3ds_menu_selectable(i))
            ++n;
    if (n == 0)
        return 0;
    /* the core allocator panics on exhaustion instead of failing
     * silently; the core frees the list (doc/window.txt) */
    out = (MENU_ITEM_P *) alloc((unsigned) n * sizeof *out);
    n = 0;
    for (i = 0; i < nh3ds_menu.n; ++i)
        if ((nh3ds_menu.item[i].itemflags & MENU_ITEMFLAGS_SELECTED)
            && nh3ds_menu_selectable(i)) {
            out[n].item = nh3ds_menu.item[i].id;
            out[n].count = nh3ds_menu.item[i].count;
            out[n].itemflags = nh3ds_menu.item[i].itemflags;
            ++n;
        }
    *menulist = out;
    return n;
}

/* ----------------------------------------------------------------------*/
/* extended commands: top-screen list + touch letter keyboard             */
/* ----------------------------------------------------------------------*/

/* lowercase ASCII (the prefix filter is typed on the touch keyboard) */
static char
nh3ds_lower(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char) (c - 'A' + 'a') : c;
}

/* does txt start with the (already lowercase) prefix pre of length
 * plen, case-insensitively? */
static boolean
nh3ds_prefix_ci(const char *txt, const char *pre, int plen)
{
    int i;

    for (i = 0; i < plen; ++i)
        if (nh3ds_lower(txt[i]) != pre[i])
            return FALSE;
    return TRUE;
}

/* the ext-command menu, tty "#cmd" style: the available commands are
 * listed on the top screen and filtered live by the letters typed on
 * the bottom-screen touch keyboard (pad = move, A = run it, B =
 * backspace or cancel, START = cancel).  Returns an extcmdlist[]
 * index or -1.  (The core's extcmd_via_menu() is TTY/CURSES-only, and
 * the return must be a true extcmdlist index -- doextcmd() indexes
 * extcmdlist[] with it directly.) */
static int
nh3ds_ext_menu(void)
{
    const struct ext_func_tab *efp;
    int n = 0, i;

    for (efp = extcmdlist; efp->ef_txt && n < NH3DS_EXTMAX; ++efp) {
        if ((efp->flags & (CMD_NOT_AVAILABLE | INTERNALCMD))
            || !(efp->flags & AUTOCOMPLETE)
            || (!wizard && (efp->flags & WIZMODECMD)))
            continue;
        nh3ds_ext.idx[n++] = (int) (efp - extcmdlist);
    }
    if (!n)
        return -1;
    nh3ds_ext.n = n;
    nh3ds_ext.filter[0] = '\0';
    nh3ds_ext.flen = 0;
    nh3ds_ext.mtop = 0;
    nh3ds_ext.cursor = 0;
    nh3ds_keys_open = FALSE; /* the menu owns the bottom screen now */
    if (nh3ds_ext_prefill) { /* F:force verb button queued a filter */
        (void) strncpy(nh3ds_ext.filter, nh3ds_ext_prefill,
                       sizeof nh3ds_ext.filter - 1);
        nh3ds_ext.filter[sizeof nh3ds_ext.filter - 1] = '\0';
        nh3ds_ext.flen = (int) strlen(nh3ds_ext.filter);
        nh3ds_ext_prefill = 0;
    }

    for (;;) {
        boolean filter_changed = FALSE;
        u32 down;
        int tcol, trow;

        /* recompute the match list for the current prefix filter */
        nh3ds_ext.nm = 0;
        for (i = 0; i < nh3ds_ext.n; ++i)
            if (!nh3ds_ext.flen
                || nh3ds_prefix_ci(extcmdlist[nh3ds_ext.idx[i]].ef_txt,
                                   nh3ds_ext.filter, nh3ds_ext.flen))
                nh3ds_ext.match[nh3ds_ext.nm++] = nh3ds_ext.idx[i];

        /* clamp the cursor into the current match list */
        if (nh3ds_ext.cursor >= nh3ds_ext.nm)
            nh3ds_ext.cursor = nh3ds_ext.nm - 1;
        if (nh3ds_ext.cursor < 0)
            nh3ds_ext.cursor = 0;
        if (nh3ds_ext.mtop > nh3ds_ext.cursor)
            nh3ds_ext.mtop = nh3ds_ext.cursor;
        if (nh3ds_ext.mtop < nh3ds_ext.cursor - (NH3DS_MENUROWS - 1))
            nh3ds_ext.mtop = nh3ds_ext.cursor - (NH3DS_MENUROWS - 1);
        if (nh3ds_ext.mtop > nh3ds_ext.nm - 1)
            nh3ds_ext.mtop = nh3ds_ext.nm - 1;
        if (nh3ds_ext.mtop < 0)
            nh3ds_ext.mtop = 0;

        nh3ds_view = NH3DS_VM_EXT;
        nh3ds_render_frame();

        /* bottom screen: description of the highlighted command over
         * the letter keyboard */
        nh3ds_scr();
        printf("\x1b[2J\x1b[0m");
        nh3ds_detail(nh3ds_ext.nm
                         ? (extcmdlist[nh3ds_ext.match[nh3ds_ext.cursor]]
                                .ef_desc
                            ? extcmdlist[nh3ds_ext.match[nh3ds_ext.cursor]]
                                  .ef_desc
                            : extcmdlist[nh3ds_ext.match[nh3ds_ext.cursor]]
                                  .ef_txt)
                         : "no matching command");
        nh3ds_kbd_render();

        down = nh3ds_menu_input(&tcol, &trow);
        if (nh3ds_closing)
            return -1;
        if (tcol >= 0) {
            int ch = nh3ds_kbd_map(tcol, trow);

            if (ch == '\033') {
                return -1;
            } else if (ch == NH3DS_DEL) {
                if (nh3ds_ext.flen) {
                    nh3ds_ext.filter[--nh3ds_ext.flen] = '\0';
                    filter_changed = TRUE;
                }
            } else if (ch > ' '
                       && nh3ds_ext.flen < (int) sizeof nh3ds_ext.filter - 1) {
                nh3ds_ext.filter[nh3ds_ext.flen++] =
                    nh3ds_lower((char) ch);
                nh3ds_ext.filter[nh3ds_ext.flen] = '\0';
                filter_changed = TRUE;
            }
        } else if (down & KEY_DUP) {
            if (nh3ds_ext.cursor > 0)
                --nh3ds_ext.cursor;
            else
                nh3ds_ext.cursor = nh3ds_ext.nm - 1; /* wrap to bottom */
        } else if (down & KEY_DDOWN) {
            if (nh3ds_ext.cursor < nh3ds_ext.nm - 1)
                ++nh3ds_ext.cursor;
            else
                nh3ds_ext.cursor = 0; /* wrap to top */
        } else if (down & KEY_B) {
            if (nh3ds_ext.flen) {
                nh3ds_ext.filter[--nh3ds_ext.flen] = '\0';
                filter_changed = TRUE;
            } else {
                return -1;
            }
        } else if (down & KEY_START) {
            return -1;
        } else if (down & KEY_Y) {
            nh3ds_font_toggle();
        } else if (down & KEY_A) {
            if (nh3ds_ext.nm)
                return nh3ds_ext.match[nh3ds_ext.cursor];
        }
        if (filter_changed) { /* new filter: jump to the first match */
            nh3ds_ext.cursor = 0;
            nh3ds_ext.mtop = 0;
        }
    }
}

/* next/previous palette entry around c (a mapping outside the palette
 * wraps in from the matching end) */
static char
nh3ds_pal_next(char c, int dir)
{
    int i;

    for (i = 0; i < NH3DS_NPAL; ++i)
        if (nh3ds_keypal[i].key == c)
            break;
    if (i == NH3DS_NPAL)
        i = (dir > 0) ? -1 : 0;
    i = (i + dir + NH3DS_NPAL) % NH3DS_NPAL;
    return nh3ds_keypal[i].key;
}

static const char *const nh3ds_btnfile[NH3DS_NBTNS] = {
    "map_a", "map_b", "map_x", "map_y", "map_select",
};

/* the front-end options file (nh3ds.cfg in the playground): the
 * A/B/X/Y/SELECT mapping, one "map_<button>=<key>" line each, and the font
 * for long lines */
static void
nh3ds_cfg_save(void)
{
    /* beside the old one, as commit_nhfile() does it */
    FILE *f = fopen("nh3ds.cfg" NEWFILE_SUFFIX, "w");
    int b;

    if (!f)
        return;
    (void) fprintf(f,
                   "# EvilHack 3DS front-end options\n"
                   "# A/B/X/Y/SELECT -> game key; the d-pad, L/R and\n"
                   "# START are fixed (movement, run/travel, save)\n");
    for (b = 0; b < NH3DS_NBTNS; ++b)
        (void) fprintf(f, "%s=%c\n", nh3ds_btnfile[b], nh3ds_btnmap[b]);
    (void) fprintf(f, "# font for texts and lists with long lines\n"
                      "long_lines=%s\n", nh3ds_onlylarge ? "large" : "small");
    if (fclose(f) != 0
        || rename("nh3ds.cfg" NEWFILE_SUFFIX, "nh3ds.cfg") != 0)
        (void) unlink("nh3ds.cfg" NEWFILE_SUFFIX);
}

static void
nh3ds_cfg_load(void)
{
    char buf[128];
    FILE *f = fopen("nh3ds.cfg", "r");

    if (!f)
        return;
    while (fgets(buf, (int) sizeof buf, f)) {
        int b;

        if (!strncmp(buf, "long_lines=", 11))
            nh3ds_onlylarge = !strncmp(buf + 11, "large", 5);
        for (b = 0; b < NH3DS_NBTNS; ++b) {
            size_t nl = strlen(nh3ds_btnfile[b]);

            if (!strncmp(buf, nh3ds_btnfile[b], nl) && buf[nl] == '=') {
                char c = buf[nl + 1];

                if (c >= 0x20 && c < 0x7f)
                    nh3ds_btnmap[b] = c;
                break;
            }
        }
    }
    (void) fclose(f);
}

/* the front-end options screen: remap A/B/X/Y/SELECT; changes apply
 * at once, B writes nh3ds.cfg and returns to the game */
static void
nh3ds_options_menu(void)
{
    nh3ds_keys_open = FALSE;
    nh3ds_scr();
    printf("\x1b[2J\x1b[0m\x1b[1;1H\x1b[36m%-40.40s",
           "front-end options: see the top screen");
    for (;;) {
        u32 down;
        int tcol, trow;

        nh3ds_view = NH3DS_VM_OPTS;
        nh3ds_render_frame();
        down = nh3ds_menu_input(&tcol, &trow);
        if (tcol >= 0) {
            /* the list is on the top screen; taps do nothing here */
        } else if (down & KEY_DUP) {
            nh3ds_opt_cursor = (nh3ds_opt_cursor + NH3DS_NOPTS - 1)
                               % NH3DS_NOPTS;
        } else if (down & KEY_DDOWN) {
            nh3ds_opt_cursor = (nh3ds_opt_cursor + 1) % NH3DS_NOPTS;
        } else if (nh3ds_opt_cursor == NH3DS_OPT_FONT
                   && (down & (KEY_A | KEY_X))) {
            nh3ds_onlylarge = !nh3ds_onlylarge;
        } else if (down & KEY_A) {
            nh3ds_btnmap[nh3ds_opt_cursor] =
                nh3ds_pal_next(nh3ds_btnmap[nh3ds_opt_cursor], 1);
        } else if (down & KEY_X) {
            nh3ds_btnmap[nh3ds_opt_cursor] =
                nh3ds_pal_next(nh3ds_btnmap[nh3ds_opt_cursor], -1);
        } else if (down & KEY_START) {
            memcpy(nh3ds_btnmap, nh3ds_btnmap_def, sizeof nh3ds_btnmap);
            nh3ds_onlylarge = FALSE;
        } else if (down & KEY_B) {
            nh3ds_cfg_save();
            nh3ds_full_redraw();
            return;
        }
    }
}

/* ^P (#prevmsg): browse the message ring on the top screen, newest
 * line at the bottom; the pad scrolls (left/right a page), a tap on a
 * line scrolls it to the bottom, A/B/START returns */
static void
nh3ds_prevmsg_browse(void)
{
    int rows = 26;

    if (!nh3ds_msg_count)
        return;
    nh3ds_pmsg_top = nh3ds_msg_count - rows;
    if (nh3ds_pmsg_top < 0)
        nh3ds_pmsg_top = 0;
    nh3ds_scr();
    printf("\x1b[2J\x1b[0m\x1b[1;1H\x1b[36m%-40.40s",
           "message history: see the top screen");
    for (;;) {
        u32 down;
        int tcol, trow;

        nh3ds_view = NH3DS_VM_PREVMSG;
        nh3ds_render_frame();
        down = nh3ds_menu_input(&tcol, &trow);
        if (tcol >= 0) {
            /* the list is on the top screen; taps do nothing here */
        } else if (down & (KEY_A | KEY_B | KEY_START)) {
            break;
        } else if (down & KEY_DUP) {
            if (nh3ds_pmsg_top > 0)
                --nh3ds_pmsg_top;
        } else if (down & KEY_DDOWN) {
            if (nh3ds_pmsg_top + rows < nh3ds_msg_count)
                ++nh3ds_pmsg_top;
        } else if (down & KEY_DLEFT) {
            nh3ds_pmsg_top -= rows;
            if (nh3ds_pmsg_top < 0)
                nh3ds_pmsg_top = 0;
        } else if (down & KEY_DRIGHT) {
            nh3ds_pmsg_top += rows;
            if (nh3ds_pmsg_top + rows > nh3ds_msg_count)
                nh3ds_pmsg_top = nh3ds_msg_count - rows;
            if (nh3ds_pmsg_top < 0)
                nh3ds_pmsg_top = 0;
        }
    }
    nh3ds_full_redraw();
}

/* libctru software keyboard; returns FALSE when cancelled.  The text is
 * copied into buf (truncated to fit). */
static boolean
nh3ds_swkbd(const char *hint, char *buf, size_t buflen)
{
    SwkbdState sw;
    static char tmp[256];
    char shorthint[SWKBD_MAX_HINT_TEXT_LEN + 1];
    size_t n;
    SwkbdButton res;

    if (buflen > sizeof tmp)
        buflen = sizeof tmp;
    if (!hint)
        hint = "";
    /* swkbdSetHintText() doesn't cut a hint that is too long: it ends it
     * inside the fields that follow, and with 77 characters, for one,
     * swkbdInputText() then reads through a null pointer.  Such a question
     * is shown in full among the messages */
    if (strlen(hint) > SWKBD_MAX_HINT_TEXT_LEN) {
        nh3ds_msg_add(hint);
        nh3ds_refresh();
    }
    (void) strncpy(shorthint, hint, sizeof shorthint - 1);
    shorthint[sizeof shorthint - 1] = '\0';
    swkbdInit(&sw, SWKBD_TYPE_NORMAL, 2, (int) buflen - 1);
    swkbdSetHintText(&sw, shorthint);
    swkbdSetValidation(&sw, SWKBD_ANYTHING, 0, 0);
    res = swkbdInputText(&sw, tmp, sizeof tmp);
    /* the press on OK isn't a command as well.  A touch only counts as
     * already seen: an emulator that shows its own text dialog can miss
     * the end of the tap that opened it, and waiting for that would leave
     * the buttons dead */
    nh3ds_drain = NH3DS_MENUWAIT_MASK & ~KEY_TOUCH;
    nh3ds_touch_down = TRUE;
    /* a request to close ends the keyboard as well, and what it reports then
     * is not to be relied on */
    if (nh3ds_gone() || res != SWKBD_BUTTON_CONFIRM) {
        buf[0] = '\0';
        return FALSE;
    }
    (void) strncpy(buf, tmp, buflen - 1);
    buf[buflen - 1] = '\0';
    /* the keyboard counts characters and buf holds bytes: if the cut went
     * through a UTF-8 character, drop the rest of it; a file name that
     * ends in half a character is refused */
    n = strlen(buf);
    if ((tmp[n] & 0xc0) == 0x80) {
        while (n > 0 && (buf[n - 1] & 0xc0) == 0x80)
            --n;
        buf[n > 0 ? n - 1 : 0] = '\0';
    }
    return TRUE;
}

/* what the Esc key and B answer at a question.  Esc is tty's: quit, else no,
 * else the default; "no" can be a choice with consequences, such as wiping
 * out the engraving that you don't want to add to.  B is labeled "no", so
 * that comes first there.  An Esc in the response set only separates the
 * choices that aren't shown, it's never the answer */
static char
nh3ds_yn_cancel(const char *resp, char def, boolean setup, boolean b_button)
{
    if (setup)
        return 'n';
    if (!resp)
        return '\033';
    if (b_button && strchr(resp, 'n'))
        return 'n';
    return strchr(resp, 'q') ? 'q' : strchr(resp, 'n') ? 'n' : def;
}

/* ----------------------------------------------------------------------*/
/* the shim callback                                                      */
/* ----------------------------------------------------------------------*/

/* argument slots: fmt chars i/c/b/0/1/2 arrive as int (default argument
 * promotions), s/p as pointers.  fmt[0] is the return type. */
#define SHIM_MAXARGS 12
union shimarg {
    int i;
    void *p;
    const char *s;
};

static void
shim_cb(const char *name, void *ret_ptr, const char *fmt, ...)
{
    union shimarg args[SHIM_MAXARGS];
    char rtype = fmt[0];
    int argn = 0;
    int rint = 0;
    void *rptr = (void *) 0;
    va_list ap;
    int i;

    va_start(ap, fmt);
    for (i = 1; fmt[i] && argn < SHIM_MAXARGS; ++i) {
        char t = fmt[i];
        if (t == 'v') /* no-argument marker: never a vararg */
            break;
        if (t == 's' || t == 'p')
            args[argn++].p = va_arg(ap, void *);
        else
            args[argn++].i = va_arg(ap, int);
    }
    va_end(ap);

    /* ---- window lifecycle --------------------------------------------*/
    if (!strcmp(name, "shim_init_nhwindows")) {
        /* the shim windowport never sets this itself; without it
         * getlock() would take the raw getchar() path */
        iflags.window_inited = TRUE;
        /* ask the core for background glyphs: the floor terrain beneath
         * objects, monsters and the hero (the stereo floor plane and
         * the terrain under the hero) */
        iflags.use_background_glyph = TRUE;
        /* the top ten list goes into a text window, which can be paged */
        iflags.toptenwin = TRUE;
        set_option_mod_status("toptenwin", set_in_config);
    } else if (!strcmp(name, "shim_player_selection")) {
        /* generic role/race/gender/alignment menus (the core's
         * genl setup drives this windowport's own menus) */
        if (!genl_player_setup(80)) {
            /* cancelled: end here, as tty does, and don't go on with a hero
             * that nobody has asked for */
            clearlocks();
            exit_nhwindows((char *) 0);
            nh_terminate(EXIT_SUCCESS);
        }
    } else if (!strcmp(name, "shim_player_selection_or_tty")) {
        rint = 0; /* FALSE: don't run the generic tty-style setup */
    } else if (!strcmp(name, "shim_askname")) {
        if (!nh3ds_swkbd("Who are you?", svp.plname, sizeof svp.plname)) {
            (void) strncpy(svp.plname, nh3ds_plname,
                           sizeof svp.plname - 1);
            svp.plname[sizeof svp.plname - 1] = '\0';
        }
    } else if (!strcmp(name, "shim_get_nh_event")) {
        /* once in a turn: a long search or meal doesn't wait for the player,
         * and a request to close must not have to wait for its end.  Being
         * helpless isn't kept in the save file, so closing would be a way
         * out of that.  moveloop() has just looked for a hangup; save now, as
         * it does, and not after one more turn without any answers */
        if (gm.multi >= 0 && nh3ds_gone())
            end_of_input();
    } else if (!strcmp(name, "shim_exit_nhwindows")) {
        /* a config file error from the start isn't why the game ends;
         * panic() and error() print their reason after this */
        if (!nh3ds_lastwords_sticky)
            nh3ds_lastwords[0] = '\0';
    } else if (!strcmp(name, "shim_suspend_nhwindows")) {
        /* nothing */
    } else if (!strcmp(name, "shim_resume_nhwindows")) {
        /* nothing */
    } else if (!strcmp(name, "shim_create_nhwindow")) {
        int type = args[0].i;
        winid w;

        /* take the lowest free id: destroyed popups hand their slot
         * back for reuse, mirroring tty_create_nhwindow -- the core
         * churns through popup menus, and a monotonic counter would
         * exhaust the table mid-session and silently kill every
         * menu from then on */
        for (w = 1; w < NH3DS_MAXWINID; ++w)
            if (!nh3ds_wintype[w])
                break;
        if (w == NH3DS_MAXWINID) {
            panic("No window slots!");
            /*NOTREACHED*/
            rint = 0;
        } else {
            rint = (int) w;
            nh3ds_wintype[w] = (unsigned char) (type + 1);
            if (type == NHW_MENU || type == NHW_TEXT) {
                nh3ds_pop_win = w;
                nh3ds_pop_n = 0;
                nh3ds_pop_trunc = FALSE;
                nh3ds_pop_prompt[0] = '\0';
            }
        }
    } else if (!strcmp(name, "shim_clear_nhwindow")) {
        winid w = (winid) args[0].i;
        int ty = (w > 0 && w < NH3DS_MAXWINID) ? nh3ds_wintype[w] - 1 : -1;

        if (ty == NHW_MAP) {
            memset(nh3ds_map, 0, sizeof nh3ds_map);
            memset(nh3ds_mapbg, 0, sizeof nh3ds_mapbg);
            memset(nh3ds_mapunder, 0, sizeof nh3ds_mapunder);
            nh3ds_cur_x = nh3ds_cur_y = -1;
            nh3ds_map_dirty = TRUE;
        } else if (ty == NHW_MESSAGE) {
            nh3ds_msg_pass();
        }
    } else if (!strcmp(name, "shim_display_nhwindow")) {
        winid w = (winid) args[0].i;
        boolean blocking = (args[1].i != 0);
        int ty = (w > 0 && w < NH3DS_MAXWINID) ? nh3ds_wintype[w] - 1 : -1;

        /* a text or menu can't stay up while the game goes on, so it
         * always waits, as on tty; an empty window has nothing to show */
        if (w == nh3ds_pop_win && (ty == NHW_MENU || ty == NHW_TEXT)
            && (nh3ds_pop_n > 0
                || (nh3ds_menu.active && nh3ds_menu.win == w
                    && nh3ds_menu.n > 0)))
            blocking = TRUE;
        nh3ds_refresh();
        if (blocking) {
            nh3ds_keys_open = FALSE; /* the popup owns the bottom now */
            if ((ty == NHW_MENU || ty == NHW_TEXT) && w == nh3ds_pop_win) {
                if (nh3ds_menu.active && nh3ds_menu.win == w
                    && nh3ds_menu.n > 0) {
                    /* a menu that is displayed rather than selected */
                    nh3ds_menu_show();
                } else {
                    nh3ds_show_popup();
                }
                nh3ds_full_redraw();
            } else {
                /* --More-- style pause (message window, map, ...) */
                nh3ds_scr();
                printf("\x1b[%d;1H\x1b[0m%-40.40s", BOT_ROWS,
                       "[A] continue");
                (void) nh3ds_wait_button();
                nh3ds_draw_bot_msgs();
            }
        }
    } else if (!strcmp(name, "shim_destroy_nhwindow")) {
        winid w = (winid) args[0].i;

        if (w == nh3ds_pop_win)
            nh3ds_pop_win = -1;
        if (nh3ds_menu.win == w)
            nh3ds_menu.active = FALSE;
        if (w > 0 && w < NH3DS_MAXWINID)
            nh3ds_wintype[w] = 0;
    } else if (!strcmp(name, "shim_curs")) {
        /* position indicator: on the map this is the getpos cursor
         * (farlook/travel targeting); the cube hides while it sits on
         * the hero -- which is where curs() puts it after every move */
        {
            winid w = (winid) args[0].i;
            int ty = (w > 0 && w < NH3DS_MAXWINID) ? nh3ds_wintype[w] - 1
                                                   : -1;

            if (ty == NHW_MAP) {
                nh3ds_cur_x = (int) args[1].i;
                nh3ds_cur_y = (int) args[2].i;
                /* getpos moves the cursor without passing turns, so
                 * refresh() (per-turn) will not fire: redraw now or
                 * the cursor cube is invisible while it moves */
                nh3ds_map_dirty = TRUE;
                nh3ds_render_frame();
            }
        }
    } else if (!strcmp(name, "shim_putstr")) {
        winid w = (winid) args[0].i;
        const char *str = args[2].s ? args[2].s : "";
        int ty = (w > 0 && w < NH3DS_MAXWINID) ? nh3ds_wintype[w] - 1 : -1;

        if (ty == NHW_MESSAGE) {
            if (args[1].i & ATR_NOHISTORY)
                nh3ds_msg_add_passing(str);
            else
                nh3ds_msg_add(str);
        } else if ((ty == NHW_MENU || ty == NHW_TEXT)
                   && w == nh3ds_pop_win) {
            if (nh3ds_pop_n < NH3DS_POPLINES) {
                strncpy(nh3ds_pop_lines[nh3ds_pop_n], str,
                        NH3DS_POPLINELEN - 1);
                nh3ds_pop_lines[nh3ds_pop_n][NH3DS_POPLINELEN - 1] = '\0';
                ++nh3ds_pop_n;
            } else {
                nh3ds_pop_trunc = TRUE;
            }
        }
    } else if (!strcmp(name, "shim_display_file")) {
        nh3ds_display_file(args[0].s ? args[0].s : "", args[1].i != 0);
    } else if (!strcmp(name, "shim_start_menu")) {
        winid w = (winid) args[0].i;

        if (w > 0 && w < NH3DS_MAXWINID
            && nh3ds_wintype[w] - 1 == NHW_MENU) {
            nh3ds_menu.win = w;
            nh3ds_menu.active = TRUE;
            nh3ds_menu.n = 0;
            nh3ds_menu.top = 0;
            nh3ds_menu.trunc = FALSE;
            nh3ds_menu.prompt[0] = '\0';
        }
    } else if (!strcmp(name, "shim_add_menu")) {
        /* fmt "vipi00iisi": 0=win, 2=identifier (pointer bits in an int
         * slot), 3=ch, 4=gch, 5=attr, 6=clr, 7=str, 8=itemflags (the
         * shim forwards plain varargs). */
        winid w = (winid) args[0].i;
        char ch = (char) args[3].i;
        const char *str = args[7].s ? args[7].s : "";

        if (nh3ds_menu.active && w == nh3ds_menu.win) {
            if (nh3ds_menu.n < NH3DS_MAXMENU) {
                struct nh3ds_menuitem *m = &nh3ds_menu.item[nh3ds_menu.n];

                m->id = *(const ANY_P *) (const void *) (uintptr_t)
                            args[2].i;
                m->ch = ch;
                m->gch = (char) args[4].i;
                m->attr = args[5].i;
                m->clr = (args[6].i == NO_COLOR) ? -1 : args[6].i;
                m->count = -1L;
                (void) strncpy(m->str, str, sizeof m->str - 1);
                m->str[sizeof m->str - 1] = '\0';
                m->itemflags = (unsigned) args[8].i;
                ++nh3ds_menu.n;
            } else {
                nh3ds_menu.trunc = TRUE;
            }
        }
    } else if (!strcmp(name, "shim_end_menu")) {
        const char *prompt = args[1].s;

        if (prompt && *prompt) {
            if (nh3ds_menu.active) {
                (void) strncpy(nh3ds_menu.prompt, prompt,
                               sizeof nh3ds_menu.prompt - 1);
                nh3ds_menu.prompt[sizeof nh3ds_menu.prompt - 1] = '\0';
            }
            (void) strncpy(nh3ds_pop_prompt, prompt, NH3DS_POPLINELEN - 1);
            nh3ds_pop_prompt[NH3DS_POPLINELEN - 1] = '\0';
        }
    } else if (!strcmp(name, "shim_select_menu")) {
        winid w = (winid) args[0].i;
        int how = args[1].i;

        if (args[2].p)
            *(MENU_ITEM_P **) args[2].p = (MENU_ITEM_P *) 0;
        if (w != nh3ds_menu.win || !nh3ds_menu.active) {
            rint = -1; /* stale or unbuffered window: cancelled */
        } else if (how == PICK_NONE
                   /* what the hero had, at the end: the core lets you pick,
                    * but does nothing with it, and A should turn the page */
                   || (program_state.gameover
                       && w == gc.cached_pickinv_win)) {
            nh3ds_menu_show();
            nh3ds_full_redraw();
            nh3ds_menu.active = FALSE;
            rint = 0;
        } else {
            rint = nh3ds_menu_pick(how, (MENU_ITEM_P **) args[2].p);
            nh3ds_menu.active = FALSE;
            nh3ds_full_redraw(); /* the menu owned the top screen */
        }
    } else if (!strcmp(name, "shim_message_menu")) {
        /* acknowledge the message (equivalent of pressing the key) */
        if (args[2].s)
            nh3ds_msg_add(args[2].s);
        rint = args[0].i;
    } else if (!strcmp(name, "shim_mark_synch")
               || !strcmp(name, "shim_wait_synch")) {
        /* nothing */
    } else if (!strcmp(name, "shim_cliparound")) {
        coordxy x = (coordxy) args[0].i;
        coordxy y = (coordxy) args[1].i;
        coordxy nvx = (x > MAP_VIEW_COLS / 2) ? x - MAP_VIEW_COLS / 2 : 0;
        coordxy nvy = (y > MAP_ROWS / 2) ? y - MAP_ROWS / 2 : 0;

        if (nvx > COLNO - MAP_VIEW_COLS)
            nvx = COLNO - MAP_VIEW_COLS;
        if (nvy > ROWNO - MAP_ROWS)
            nvy = ROWNO - MAP_ROWS;
        if (nvx != nh3ds_vx || nvy != nh3ds_vy) {
            nh3ds_vx = nvx;
            nh3ds_vy = nvy;
            nh3ds_map_dirty = TRUE;
        }
    } else if (!strcmp(name, "shim_update_positionbar")) {
        /* nothing */
    } else if (!strcmp(name, "shim_print_glyph")) {
        coordxy x = (coordxy) args[1].i;
        coordxy y = (coordxy) args[2].i;
        const glyph_info *gip = (const glyph_info *) args[3].p;
        const glyph_info *bgip = (const glyph_info *) args[4].p;

        if (x >= 0 && x < COLNO && y >= 0 && y < ROWNO && gip) {
            /* keep the last non-hero foreground glyph per cell: on the
             * hero's tile it is what the hero stands on */
            if (!(gip->gm.glyphflags & MG_HERO))
                nh3ds_set_cell(&nh3ds_mapunder[y][x], gip);
            nh3ds_set_cell(&nh3ds_map[y][x], gip);
            if (bgip)
                nh3ds_set_cell(&nh3ds_mapbg[y][x], bgip);
            nh3ds_map_dirty = TRUE;
        }
    } else if (!strcmp(name, "shim_raw_print")
               || !strcmp(name, "shim_raw_print_bold")) {
        /* error()/panic() surface here -- into the wrapped message ring
         * (a raw printf would land at an arbitrary console position,
         * often off-screen) */
        nh3ds_msg_add(args[0].s ? args[0].s : "");
        /* remember the last error for the hold-on-exit screen:
         * last-wins because panic() prints an "Oops..." prologue first
         * and the actual reason last (end.c); sticky hand-set reasons
         * are never replaced */
        if (!nh3ds_lastwords_sticky && args[0].s)
            (void) snprintf(nh3ds_lastwords, sizeof nh3ds_lastwords,
                            "%s", args[0].s);
    } else if (!strcmp(name, "shim_nhgetch")) {
        nh3ds_before_key(TRUE);
        rint = nh3ds_read_key();
        nh3ds_after_key(rint);
    } else if (!strcmp(name, "shim_nh_poskey")) {
        nh3ds_before_key(FALSE);
        rint = nh3ds_read_key();
        nh3ds_after_key(rint);
    } else if (!strcmp(name, "shim_nhbell")) {
        /* nothing */
    } else if (!strcmp(name, "shim_doprev_message")) {
        nh3ds_prevmsg_browse();
        rint = 0;
    } else if (!strcmp(name, "shim_yn_function")) {
        const char *query = args[0].s ? args[0].s : "";
        const char *resp = args[1].s;
        char def = (char) args[2].i;
        char ans = 0;
        /* no response set: getdir(), the role setup, or an item letter
         * or other key, for which A and START have no answer */
        boolean pad = (program_state.input_state == getdirInp),
                setup = (!resp && !strncmp(query, "Shall I pick", 12)),
                /* getlock()'s question about a game that was cut off,
                 * where a yes destroys it: only a tap on 'y' does that */
                oldgame = (resp && !strcmp(resp, "ynr"));

        /* real play: the query wraps in the detail pane, the touch
         * keyboard answers with the exact choice letter, and the
         * physical buttons shortcut the common cases (A = default,
         * B = no/escape, Y = yes, X = quit-choice) */
        nh3ds_keys_open = FALSE;
        nh3ds_scr();
        printf("\x1b[2J\x1b[0m");
        nh3ds_detail(query);
        nh3ds_kbd_render();
        if (resp && *resp > ' ' && !strchr(resp, 'y')) /* "Right or Left?" */
            printf("\x1b[29;1H\x1b[36mA=%c B=cancel tap=key%-20.20s",
                   (def && strchr(resp, def)) ? def : *resp, "");
        else
            printf("\x1b[29;1H\x1b[36m%-40.40s",
                   pad ? "pad=direction A=here B=cancel tap=key"
                   : (!resp && !setup) ? "tap=key B=cancel"
                     : oldgame ? "A=recover B=cancel tap y=destroy"
                       : "A=yes B=no START=def tap=key");
        for (;;) {
            u32 down;
            int tcol, trow;

            down = nh3ds_menu_input(&tcol, &trow);
            if (nh3ds_closing) {
                ans = (def || resp) ? def : '\033'; /* no is the default */
                break;
            }
            if (tcol >= 0) {
                int ch = nh3ds_kbd_map(tcol, trow);
                char c;

                if (!ch || ch == NH3DS_DEL)
                    continue;
                if (ch == '\033') {
                    ans = nh3ds_yn_cancel(resp, def, setup, FALSE);
                    break;
                }
                c = (char) ch;
                /* resp == NULL is the getdir() direction prompt:
                 * any tapped char is offered to the core, which
                 * validates it (help_dir on a bad one) */
                if (!resp || strchr(resp, c)) {
                    ans = c;
                    break;
                }
                c = nh3ds_lower(c); /* shifted tap -> choice letter */
                if (resp && strchr(resp, c)) {
                    ans = c;
                    break;
                }
            } else if (pad && (down & NH3DS_DIR_MASK)) {
                /* the pad answers a direction prompt directly, once it
                 * is let go, so that both halves of a diagonal count.
                 * Any other prompt would take the direction char for
                 * an inventory letter or a wrong answer. */
                for (; hidKeysHeld() & NH3DS_DIR_MASK; hidScanInput()) {
                    down |= hidKeysHeld();
                    if (nh3ds_gone())
                        break;
                    gspWaitForVBlank();
                }
                nh3ds_drain &= ~NH3DS_DIR_MASK; /* it was let go */
                ans = nh3ds_closing ? '\033' : (char) nh3ds_dir_key(down);
                break;
            } else if (setup
                       && (down & (KEY_A | KEY_START | KEY_Y | KEY_B))) {
                /* the generic role-setup prompt ("Shall I pick a
                 * role, race, ...? [ynaq]") arrives with resp NULL
                 * like a direction prompt; here B must answer "no"
                 * (pick via menus) because esc quits role selection
                 * outright and the game would start with a random
                 * role.  A/START/Y = yes (random pick + confirm). */
                ans = (down & KEY_B) ? 'n' : 'y';
                break;
            } else if (!resp && !pad && (down & (KEY_A | KEY_START))) {
                continue;
            } else if (down & KEY_A) {
                /* yes/no prompts: A = yes (console convention);
                 * otherwise the default or first choice */
                if (oldgame)
                    ans = 'r';
                else if (resp && strchr(resp, 'y'))
                    ans = 'y';
                else
                    ans = (def && resp && strchr(resp, def))
                              ? def
                              : (resp && *resp) ? *resp
                                  : (resp ? 'y' : '.');
                break;
            } else if (down & KEY_START) {
                /* START keeps the default-answer shortcut */
                ans = (def && resp && strchr(resp, def))
                          ? def
                          : (resp && *resp) ? *resp
                              : (resp ? 'y' : '.');
                break;
            } else if (down & KEY_B) {
                ans = nh3ds_yn_cancel(resp, def, setup, TRUE);
                break;
            } else if (down & KEY_Y) {
                if (resp && strchr(resp, 'y') && !oldgame) {
                    ans = 'y';
                    break;
                }
            } else if (down & KEY_X) {
                if (resp && strchr(resp, 'q')) {
                    ans = 'q';
                    break;
                }
            }
        }
        if (oldgame && ans != 'n')
            nh3ds_msg_add("Please wait...");
        if (!resp && !pad && digit(ans)) {
            /* maybe a count: then the core reads the rest key by key */
            Snprintf(nh3ds_countquery, sizeof nh3ds_countquery, "%s", query);
            nh3ds_countdigit = ans;
        }
        nh3ds_full_redraw();
        rint = ans;
    } else if (!strcmp(name, "shim_getlin")) {
        const char *query = args[0].s ? args[0].s : "";

        /* software keyboard; ESC/cancel -> "\033" */
        if (!nh3ds_swkbd(query, (char *) args[1].p, BUFSZ))
            strcpy((char *) args[1].p, "\033");
    } else if (!strcmp(name, "shim_get_ext_cmd")) {
        /* our own ext-command menu: top-screen list, live prefix
         * filtering from the touch letter keyboard (the core's
         * extcmd_via_menu() is TTY/CURSES-only) */
        rint = nh3ds_ext_menu();
        nh3ds_full_redraw();
    } else if (!strcmp(name, "shim_number_pad")) {
        /* nothing */
    } else if (!strcmp(name, "shim_delay_output")) {
        gspWaitForVBlank();
    } else if (!strcmp(name, "shim_change_color")
               || !strcmp(name, "shim_change_background")
               || !strcmp(name, "shim_preference_update")
               || !strcmp(name, "shim_status_init")) {
        /* nothing (status field labels come from the core) */
    } else if (!strcmp(name, "shim_status_update")) {
        int fldidx = args[0].i;
        void *ptr = args[1].p;
        int color = args[4].i;

        if (fldidx == BL_FLUSH) {
            nh3ds_st_dirty = TRUE;
        } else if (fldidx == BL_RESET) {
            /* the core re-sends every field after a reset */
            nh3ds_st_dirty = TRUE;
        } else if (fldidx >= 0 && fldidx < MAXBLSTATS) {
            if (fldidx == BL_CONDITION) {
                if (ptr)
                    nh3ds_st_cond = *(unsigned long *) ptr;
            } else {
                const char *text = (const char *) ptr;

                if (text) {
                    strncpy(nh3ds_st_val[fldidx], text,
                            MAXVALWIDTH - 1);
                    nh3ds_st_val[fldidx][MAXVALWIDTH - 1] = '\0';
                } else {
                    nh3ds_st_val[fldidx][0] = '\0';
                }
                /* tty-oriented fields carry padding and glyph encodings:
                 * title/ldesc are blank-padded, gold is \GXXXXXXXX:NNN */
                nh3ds_trim(nh3ds_st_val[fldidx]);
                if (nh3ds_st_val[fldidx][0] == '\\'
                    && nh3ds_st_val[fldidx][1] == 'G'
                    && strlen(nh3ds_st_val[fldidx]) >= 11
                    && nh3ds_st_val[fldidx][10] == ':') {
                    nh3ds_st_val[fldidx][0] = '$';
                    (void) memmove(nh3ds_st_val[fldidx] + 1,
                                   nh3ds_st_val[fldidx] + 10,
                                   strlen(nh3ds_st_val[fldidx] + 10) + 1);
                }
                nh3ds_st_color[fldidx] = color & 0x00FF; /* no attribute */
            }
        }
    } else if (!strcmp(name, "shim_update_inventory")) {
        /* deliberate: no permanent-inventory pane; the bottom screen
         * keeps the message tail and inventory is a menu away ('i') --
         * #perminv reports "not supported" (no WC_PERM_INVENT) */
    } else if (!strcmp(name, "shim_ctrl_nhwindow")) {
        rptr = (void *) 0;
    } else if (!strcmp(name, "shim_putmsghistory")) {
        /* restore feeds the saved history oldest-first, then a null
         * terminator; during play the core injects a few lines the
         * same way (count prompts, quest attributions) */
        const char *msg = args[0].s;

        if (msg)
            nh3ds_msg_add(msg);
    } else if (!strcmp(name, "shim_getmsghistory")) {
        /* save: walk the ring oldest-first, null when done */
        static int gm_next, gm_left;

        if (args[0].i) { /* init */
            nh3ds_msg_pass();
            gm_next = (nh3ds_msg_head - nh3ds_msg_count + NH3DS_NMSGS)
                      % NH3DS_NMSGS;
            gm_left = nh3ds_msg_count;
        }
        if (gm_left > 0) {
            --gm_left;
            rptr = (void *) nh3ds_msgs[gm_next];
            gm_next = (gm_next + 1) % NH3DS_NMSGS;
        } else {
            rptr = (void *) 0;
        }
    } else if (!strcmp(name, "set_shim_font_name")) {
        rint = 0;
    } else if (!strcmp(name, "shim_get_color_string")) {
        rptr = (void *) "";
    } else {
        /* unrecognized event: nothing to do */
    }

    /* ---- write the return value --------------------------------------*/
    if (ret_ptr) {
        switch (rtype) {
        case 'c':
        case '0':
            *(char *) ret_ptr = (char) rint;
            break;
        case 'b':
            *(unsigned char *) ret_ptr = (unsigned char) (rint ? 1 : 0);
            break;
        case '1':
        case '2': /* short in C (set_shim_font_name) */
            *(short *) ret_ptr = (short) rint;
            break;
        case 'i':
            *(int *) ret_ptr = rint;
            break;
        case 's':
            *(const char **) ret_ptr = (const char *) rptr;
            break;
        case 'p':
            *(void **) ret_ptr = rptr;
            break;
        default: /* 'v': ret_ptr is NULL for VDECLCB events */
            break;
        }
    }
}

/* ----------------------------------------------------------------------*/
/* 3DS entry point                                                        */
/* ----------------------------------------------------------------------*/

static void
nh3ds_cleanup(void)
{
    /* hold-on-exit screen: keep the exit reason visible until the user
     * acknowledges it (the screen is wiped on return to the launcher) */
    nh3ds_view = NH3DS_VM_EXIT;
    nh3ds_draw_bot_msgs();
    nh3ds_render_frame();
    for (;;) {
        u32 kdown;

        if (nh3ds_closing || !aptMainLoop())
            break; /* the system wants us gone: skip the wait (exit()
                    * here would re-enter atexit, which is undefined) */
        hidScanInput();
        kdown = hidKeysDown();
        if (kdown & (KEY_START | KEY_SELECT | KEY_A | KEY_B))
            break;
        svcSleepThread(50 * 1000 * 1000LL); /* 50 ms */
    }
    if (nh3ds_gpu_ok) {
        C2D_Fini();
        C3D_Fini();
    }
    gfxExit();
}

int
main(int argc, char *argv[])
{
    char *nh_argv[2];

    gfxInitDefault();
    /* The bottom screen keeps the libctru console (message history,
     * touch verb grid, keyboards, menu detail pane); the top screen is
     * a citro2d stereo viewport (see the depth section above). */
    nh3ds_bot = consoleInit(GFX_BOTTOM, &nh3ds_botcon);
    nh3ds_gpu_init();
    nh3ds_st_init();
    nh3ds_scr();
    printf("\x1b[2J\x1b[0m\x1b[1;1HEvilHack 3DS booting...\x1b[0m");

    if (chdir(nh3ds_hackdir) < 0) {
        printf("nh3ds: cannot chdir to %s\n", nh3ds_hackdir);
        (void) snprintf(nh3ds_lastwords, sizeof nh3ds_lastwords,
                        "no folder %s -- copy evilhack/ "
                        "from the zip to the SD card", nh3ds_hackdir);
        nh3ds_lastwords_sticky = TRUE;
    } else {
        /* CHDIR is disabled in the SHIM_GRAPHICS configuration, so
         * check_recordfile() never runs; create the variable files. */
        nh3ds_ensure_file("record");
        nh3ds_ensure_file("logfile");
        nh3ds_ensure_file("xlogfile");
        /* set_savefile_name() builds "save/<uid><plname>" relative to the
         * playground directory; without the subdirectory create_savefile()
         * fails and #save can never write ("Cannot open save file."), nor
         * can the automatic restore on the next boot find anything. */
        (void) mkdir("save", 0777); /* EEXIST is fine */
        nh3ds_finish_files(".");
        nh3ds_finish_files("save");
        nh3ds_cfg_load();
    }

    (void) atexit(nh3ds_cleanup);

    nh_argv[0] = (char *) "EvilHack3ds";
    nh_argv[1] = (char *) 0;
    (void) argc;
    (void) argv;

    /* first frame: legend over the empty map, so the top screen is
     * never showing an uninitialized framebuffer */
    nh3ds_render_frame();

    shim_graphics_set_callback(shim_cb);
    (void) nhmain(1, nh_argv); /* moveloop() only returns at game over */

    return 0;
}

/*nh3ds.c*/
