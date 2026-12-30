/* $NHDT-Header: NetHack 5.0 botl.h 2026/06/20_16:31:17 NetHack-5.0:1.48 $ */
/* Copyright (c) Michael Allison, 2003                            */
/* NetHack may be freely redistributed.  See license for details. */

#ifndef BOTL_H
#define BOTL_H

/* Note: this comment is about the pre-VIA_WINDOWPORT two line status
 * which is still available but has not added a bunch of conditional
 * extra status conditions (Grab, InLava, Held, Zzz and many others)
 * or the new fields Weapon, Armor, Terrain, and Realtime; it does
 * show magic cancellation (MC) and base to-hit (TH).
 *
 * MAXCO must hold longest uncompressed status line, and must be larger
 * than COLNO
 *
 * longest practical second status line at the moment is
Astral Plane \GXXXXNNNN:123456 HP:1234(1234) Pw:1234(1234) AC:-127
 MC:3 TH:-99 Xp:30/123456789 T:123456  Stone Slime Strngl FoodPois
 TermIll Wither Satiated Overloaded Slow Blind Deaf Stun Conf Hallu Lev
 Ride Phasing
 * -- or about 216 characters, plus the version when 'showvers' is set.
 * '$' gets encoded even when it could be used as-is. The first five
 * status conditions are fatal so it's rare to have more than one at
 * a time.
 *
 * When the full line is wider than the map, the basic status line
 * formatting will move less important fields to the end, so if/when
 * truncation is necessary, it will chop off the least significant
 * information.
 */
#if COLNO <= 216
#define MAXCO 256
#else
#define MAXCO (COLNO + 40)
#endif

/* limit of the player's name in the status window */
#define BOTL_NSIZ 16

struct condmap {
    const char *id;
    cond_mask bitmask;
};

enum statusfields {
    BL_CHARACTERISTICS = -3, /* alias for BL_STR..BL_CH */
    BL_RESET = -2,           /* Force everything to redisplay */
    BL_FLUSH = -1,           /* Finished cycling through bot fields */
    /*
     * Note: status_sanity_check() in wintty.c has strings for the rest
     * of these, so if any get renumbered or more get added, be sure to
     * keep those in sync.
     */
    BL_TITLE = 0,
    BL_STR, BL_DX, BL_CO, BL_IN, BL_WI, BL_CH,  /*  1.. 6 */
    BL_ALIGN, BL_SCORE, BL_CAP, BL_GOLD,        /*  7..10 */
    BL_ENE, BL_ENEMAX, BL_XP, BL_AC, BL_MC,     /* 11..15 */
    BL_TOHIT, BL_HD, BL_TIME, BL_REALTIME,      /* 16..19 */
    BL_HUNGER, BL_HP, BL_HPMAX,                 /* 20..22 */
    BL_LEVELDESC, BL_EXP, BL_CONDITION,         /* 23..25 */
    BL_WEAPON, BL_ARMOR, BL_TERRAIN,            /* 26..28 */
    BL_VERS,                                    /*   29   */
    MAXBLSTATS /* [30] */
};

enum relationships {
    NO_LTEQGT = -1,
    EQ_VALUE, LT_VALUE, LE_VALUE,
    GE_VALUE, GT_VALUE, TXT_VALUE
};

enum blconditions {
    bl_bareh, /* deprecated -- bl_weapon encompasses this */
    bl_blind,
    bl_busy,
    bl_conf,
    bl_deaf,
    bl_phasing, /* in the slot of 5.0's elf_iron, which nothing ever set */
    bl_fly,
    bl_foodpois,
    bl_glowhands,
    bl_grab,
    bl_hallu,
    bl_held,
    bl_icy, /* bl_terrain encompasses this */
    bl_inlava,
    bl_lev,
    bl_parlyz,
    bl_ride,
    bl_sleeping,
    bl_slime,
    bl_slippery,
    bl_stone,
    bl_strngl,
    bl_stun,
    bl_submerged, /* bl_terrain encompasses this */
    bl_termill,
    bl_tethered,
    bl_trapped,
    bl_unconsc,
    bl_woundedl,
    bl_holding,
    bl_slow,
    bl_wither,

    CONDITION_COUNT
};
/*
 * To add a condition, put it at the end and give it a BL_MASK_* below. In
 * botl.c it needs a line in conditions[] and condtests[], a place in the
 * masks of condition_aliases[] ("all" and its group) and, to be lit, its
 * test in bot_via_windowport().
 * tty, curses, Amiga, classic Mac and 3DS go by conditions[]; these have
 * lists of their own:
 *      do_statusline2() (text dumplog)             botl.c
 *      genl_status_update(), dump_render_status()  windows.c
 *      tt_condorder[]; for the fancy status also   win/X11/winstat.c
 *       mask_to_fancyfield[], an F_* and its row
 *       and case, status_indices[]
 *      _condition_fields[] (in the enum's order)   win/win32/mswproc.c
 *      gem_conds[]                                 win/gem/wingem.c
 *      the condition icons                         win/Qt/qt_stat.cpp
 *      SET_CONSTANT(), three lists                 sys/libnh/libnhmain.c
 * The mask has room for BL_MASK_BITS of them. The names of all of them have
 * to fit into BUFSZ, which is enough for about ten more, and do_statusline2()
 * panics when its whole line is longer than MAXCO: that leaves about five.
 */

/* Boolean condition bits for the condition mask */

#define BL_MASK_BITS 64 /* number of bits of a cond_mask (wintype.h) */
#define BL_MASK_BIT(c) ((cond_mask) 1 << (c))
/* the build fails here if there are more conditions than bits */
typedef char check_CONDITION_COUNT[(CONDITION_COUNT <= BL_MASK_BITS)
                                   ? 1 : -1];

/* clang-format off */
#define BL_MASK_BAREH        BL_MASK_BIT(bl_bareh)
#define BL_MASK_BLIND        BL_MASK_BIT(bl_blind)
#define BL_MASK_BUSY         BL_MASK_BIT(bl_busy)
#define BL_MASK_CONF         BL_MASK_BIT(bl_conf)
#define BL_MASK_DEAF         BL_MASK_BIT(bl_deaf)
#define BL_MASK_PHASING      BL_MASK_BIT(bl_phasing)
#define BL_MASK_FLY          BL_MASK_BIT(bl_fly)
#define BL_MASK_FOODPOIS     BL_MASK_BIT(bl_foodpois)
#define BL_MASK_GLOWHANDS    BL_MASK_BIT(bl_glowhands)
#define BL_MASK_GRAB         BL_MASK_BIT(bl_grab)
#define BL_MASK_HALLU        BL_MASK_BIT(bl_hallu)
#define BL_MASK_HELD         BL_MASK_BIT(bl_held)
#define BL_MASK_ICY          BL_MASK_BIT(bl_icy)
#define BL_MASK_INLAVA       BL_MASK_BIT(bl_inlava)
#define BL_MASK_LEV          BL_MASK_BIT(bl_lev)
#define BL_MASK_PARLYZ       BL_MASK_BIT(bl_parlyz)
#define BL_MASK_RIDE         BL_MASK_BIT(bl_ride)
#define BL_MASK_SLEEPING     BL_MASK_BIT(bl_sleeping)
#define BL_MASK_SLIME        BL_MASK_BIT(bl_slime)
#define BL_MASK_SLIPPERY     BL_MASK_BIT(bl_slippery)
#define BL_MASK_STONE        BL_MASK_BIT(bl_stone)
#define BL_MASK_STRNGL       BL_MASK_BIT(bl_strngl)
#define BL_MASK_STUN         BL_MASK_BIT(bl_stun)
#define BL_MASK_SUBMERGED    BL_MASK_BIT(bl_submerged)
#define BL_MASK_TERMILL      BL_MASK_BIT(bl_termill)
#define BL_MASK_TETHERED     BL_MASK_BIT(bl_tethered)
#define BL_MASK_TRAPPED      BL_MASK_BIT(bl_trapped)
#define BL_MASK_UNCONSC      BL_MASK_BIT(bl_unconsc)
#define BL_MASK_WOUNDEDL     BL_MASK_BIT(bl_woundedl)
#define BL_MASK_HOLDING      BL_MASK_BIT(bl_holding)
#define BL_MASK_SLOW         BL_MASK_BIT(bl_slow)
#define BL_MASK_WITHER       BL_MASK_BIT(bl_wither)
/* clang-format on */

struct conditions_t {
    int ranking;
    cond_mask mask;
    enum blconditions c;
    const char *text[3];
};
extern const struct conditions_t conditions[CONDITION_COUNT];

struct condtests_t {
    enum blconditions c;
    const char *useroption;
    enum optchoice opt;
    boolean enabled;
    boolean choice;
    boolean test;
};

extern struct condtests_t condtests[CONDITION_COUNT];
extern int cond_idx[CONDITION_COUNT];

#define BEFORE  0
#define NOW     1

/*
 * Possible additional conditions:
 *  major:
 *      grab   - grabbed by eel so about to be drowned ("wrapd"? damage type
 *               is AD_WRAP but message is "<mon> swings itself around you")
 *      digst  - swallowed and being digested
 *      lava   - trapped sinking into lava
 *  in_between: (potentially severe but don't necessarily lead to death;
 *               explains to player why he isn't getting to take any turns)
 *      unconc - unconscious
 *      parlyz - (multi < 0 && (!strncmp(multi_reason, "paralyzed", 9)
 *                              || !strncmp(multi_reason, "frozen", 6)))
 *      asleep - (multi < 0 && !strncmp(multi_reason, "sleeping", 8))
 *      busy   - other multi < 0
 *  minor:
 *      held   - grabbed by non-eel or by eel but not susceptible to drowning
 *      englf  - engulfed or swallowed but not being digested (usually
 *               obvious but the blank symbol set makes that uncertain)
 *      vomit  - vomiting (causes confusion and stun late in countdown)
 *      trap   - trapped in pit, bear trap, web, or floor (solidified lava)
 *      teth   - tethered to buried iron ball
 *      chain  - punished
 *      slip   - slippery fingers
 *      ice    - standing on ice (movement becomes uncertain)
 *     [underwater - movement uncertain, vision truncated, equipment at risk]
 *  other:
 *     [hold      - poly'd into grabber and holding adjacent monster]
 *      Stormbringer - wielded weapon poses risks
 *      Cleaver   - wielded weapon risks unintended consequences
 *      barehand  - not wielding any weapon nor wearing gloves
 *      no-weapon - not wielding any weapon
 *      bow/xbow/sling - wielding a missile launcher of specified type
 *      pole      - wielding a polearm
 *      pick      - wielding a pickaxe
 *      junk      - wielding non-weapon, non-weptool
 *      naked     - no armor
 *      no-gloves - self-explanatory
 *      no-cloak  - ditto
 *     [no-{other armor slots?} - probably much too verbose]
 *  conduct?
 *      [maybe if third status line is added]
 *
 *  Can't add all of these and probably don't want to.  But maybe we
 *  can add some of them and it's not as many as first appears:
 *  lava/trap/teth are mutually exclusive;
 *  digst/grab/englf/held/hold are also mutually exclusive;
 *  Stormbringer/Cleaver/barehand/no-weapon/bow&c/pole/pick/junk too;
 *  naked/no-{any armor slot} likewise.
 */

#define VIA_WINDOWPORT() \
    ((windowprocs.wincap2 & (WC2_HILITE_STATUS | WC2_FLUSH_STATUS)) != 0)

#define REASSESS_ONLY TRUE

/* #ifdef STATUS_HILITES */
/* hilite status field behavior - coloridx values */
#define BL_HILITE_NONE    -1    /* no hilite of this field */

#if 0
#define BL_HILITE_BOLD    -2    /* bold hilite */
#define BL_HILITE_DIM     -3    /* dim hilite */
#define BL_HILITE_ITALIC  -4    /* italic hilite */
#define BL_HILITE_ULINE   -5    /* underline hilite */
#define BL_HILITE_BLINK   -6    /* blink hilite */
#define BL_HILITE_INVERSE -7    /* inverse hilite */
                                /* or any color number (0 - 255) */
#endif

#define BL_TH_NONE 0
#define BL_TH_VAL_PERCENTAGE 100 /* threshold is percentage */
#define BL_TH_VAL_ABSOLUTE 101   /* threshold is particular value */
#define BL_TH_UPDOWN 102         /* threshold is up or down change */
#define BL_TH_CONDITION 103      /* threshold is bitmask of conditions */
#define BL_TH_TEXTMATCH 104      /* threshold text value to match against */
#define BL_TH_ALWAYS_HILITE 105  /* highlight regardless of value */
#define BL_TH_CRITICALHP 106     /* highlight critically low HP */

/* cond_hilites[] has a slot for every color of the 256-color palette, and
   these for the attributes after them */
#define HL_ATTCLR_NONE    (CLR_EXT_MAX + 1)
#define HL_ATTCLR_BOLD    (CLR_EXT_MAX + 2)
#define HL_ATTCLR_DIM     (CLR_EXT_MAX + 3)
#define HL_ATTCLR_ITALIC  (CLR_EXT_MAX + 4)
#define HL_ATTCLR_ULINE   (CLR_EXT_MAX + 5)
#define HL_ATTCLR_BLINK   (CLR_EXT_MAX + 6)
#define HL_ATTCLR_INVERSE (CLR_EXT_MAX + 7)
#define BL_ATTCLR_MAX     (CLR_EXT_MAX + 8)

enum hlattribs {
    HL_UNDEF   = 0x00,
    HL_NONE    = 0x01,
    HL_BOLD    = 0x02,
    HL_DIM     = 0x04,
    HL_ITALIC  = 0x08,
    HL_ULINE   = 0x10,
    HL_BLINK   = 0x20,
    HL_INVERSE = 0x40
};

#define MAXVALWIDTH 80 /* actually less, but was using 80 to allocate title
                        * and leveldesc then using QBUFSZ everywhere else   */
#ifdef STATUS_HILITES
struct hilite_s {
    enum statusfields fld;
    boolean set;
    enum any_types anytype;
    anything value;
    int behavior;
    char textmatch[MAXVALWIDTH];
    enum relationships rel;
    int coloridx;
    struct hilite_s *next;
};
#endif

/*
 * Note: If you add/change/remove fields in istat_s, you need to
 * update the initialization of the istat_s struct blstats[][]
 * array in instance_globals_b (decl.c).
 */
struct istat_s {
    const char *fldname;
    const char *fldfmt;
    long time;  /* moves when this field hilite times out */
    boolean chg; /* need to recalc time? */
    boolean percent_matters;
    short percent_value;
    enum any_types anytype;
    anything a, rawval;
    char *val;
    int valwidth;
    enum statusfields idxmax;
    enum statusfields fld;
#ifdef STATUS_HILITES
    struct hilite_s *hilite_rule; /* the entry, if any, in 'thresholds'
                                   * list that currently applies        */
    struct hilite_s *thresholds;
#endif
};

extern const char *status_fieldnames[]; /* in botl.c */

#endif /* BOTL_H */
