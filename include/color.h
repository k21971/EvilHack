/* $NHDT-Header: NetHack 5.0 color.h 2026/06/20_22:26:43 NetHack-5.0:1.29 $ */
/* Copyright (c) Steve Linhart, Eric Raymond, 1989. */
/* NetHack may be freely redistributed.  See license for details. */

#ifndef COLOR_H
#define COLOR_H

/*
 * The color scheme used is tailored for an IBM PC.  It consists of the
 * standard 8 colors, followed by their bright counterparts.  There are
 * exceptions; these are listed below.	Bright black doesn't mean very
 * much, so it is used as the "default" foreground color of the screen.
 */
#define CLR_BLACK 0
#define CLR_RED 1
#define CLR_GREEN 2
#define CLR_BROWN 3 /* on IBM, low-intensity yellow is brown */
#define CLR_BLUE 4
#define CLR_MAGENTA 5
#define CLR_CYAN 6
#define CLR_GRAY 7 /* low-intensity white */
#define NO_COLOR 8
#define CLR_ORANGE 9
#define CLR_BRIGHT_GREEN 10
#define CLR_YELLOW 11
#define CLR_BRIGHT_BLUE 12
#define CLR_BRIGHT_MAGENTA 13
#define CLR_BRIGHT_CYAN 14
#define CLR_WHITE 15
#define CLR_MAX 16

/* the 256-color palette of xterm: 0 to 15 are the colors above, 16 to 231
   are a 6x6x6 cube and 232 to 255 are shades of gray */
#define CLR_EXT_MAX 256
#define IS_EXT_COLOR(c) ((c) >= CLR_MAX && (c) < CLR_EXT_MAX)
/* iflags.colorcount for 24-bit color */
#define TRUECOLOR_COUNT 16777216

/* The "half-way" point for tty-based color systems.  This is used in */
/* the tty color setup code.  (IMHO, it should be removed - dean).    */
#define BRIGHT 8

/* color aliases used in monsters.h and display.c  */
#define HI_DOMESTIC CLR_WHITE /* for player + pets */
#define HI_LORD CLR_MAGENTA /* for high-end monsters */
#define HI_OVERLORD CLR_BRIGHT_MAGENTA /* for few uniques */

/* these can be configured */
#define HI_OBJ CLR_MAGENTA
#define HI_METAL CLR_CYAN
#define HI_LEATHER CLR_BROWN
#define HI_ORGANIC CLR_BROWN
#define HI_LIQUID CLR_BROWN
#define HI_PAPER CLR_WHITE
#define HI_IRON CLR_CYAN
#define DRAGON_SILVER CLR_BRIGHT_CYAN
#define HI_ZAP CLR_BRIGHT_BLUE

/* EvilHack's colors for materials, from the 256-color palette;
   obj_color_fallback() in display.c has the ones drawn in their place
   where only sixteen are available */
#define HI_WAX 229         /* lemon chiffon */
#define HI_VEGGY 64        /* olive green */
#define HI_FLESH 167       /* indian red */
#define HI_CLOTH 180       /* medium burlywood */
#define HI_SPIDER_SILK 253 /* very light gray */
#define HI_WOOD 94         /* dark goldenrod */
#define HI_BONE 230        /* cornsilk */
#define HI_DRAGON_HIDE 52  /* dark maroon */
#define HI_STEEL 67        /* steel blue */
#define HI_COPPER 166      /* rust */
#define HI_BRONZE 172      /* dark orange */
#define HI_SILVER 249      /* silver */
#define HI_GOLD 220        /* gold */
#define HI_PLATINUM 254    /* near white */
#define HI_MITHRIL 110     /* light steel blue */
#define HI_ADAMANTINE 236  /* dark gray */
#define HI_PLASTIC 156     /* pale green */
#define HI_GLASS 195       /* azure */
#define HI_GEMSTONE 196    /* bright red */
#define HI_MINERAL 244     /* gray */

/* and for some kinds of monsters; mon_color_fallback() has the ones for
   sixteen colors */
#define HI_MPLAYER 228 /* player monsters */
#define HI_ORANGE 208  /* orange fur or scales */
#define HI_PURPLE 93   /* purple creatures */
#define HI_TREE 76     /* tree creatures */
#define HI_PLANT 106   /* plants */
#define HI_WATER 27    /* aquatic or blue */

#define NH_BASIC_COLOR  0x1000000
#define NH_ALTPALETTE   0x2000000
#define COLORVAL(x) ((x) & 0xFFFFFF)

enum nhcolortype { no_color, nh_color, rgb_color };

struct nethack_color {
    enum nhcolortype colortyp;
    int tableindex;
    int rgbindex;
    const char *name;
    long r, g, b;
};

typedef struct color_and_attr {
           int color, attr;
} color_attr;

extern const struct nethack_color colortable[];

#endif /* COLOR_H */

/*color.h*/
