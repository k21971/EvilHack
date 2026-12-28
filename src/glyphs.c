/* $NHDT-Header: NetHack 5.0 glyphs.c 2026/09/30_14:47:34 NetHack-5.0:1.77 $ */
/* Copyright (c) Michael Allison, 2021. */
/* NetHack may be freely redistributed.  See license for details. */

#include "hack.h"

extern const struct symparse loadsyms[];
extern glyph_map glyphmap[MAX_GLYPH];
extern struct enum_dump monsdump[];
extern struct enum_dump objdump[];

#define Fprintf (void) fprintf

enum reserved_activities { res_nothing, res_dump_glyphnames };
enum things_to_find { find_nothing, find_symidx, find_glyph };
struct find_struct {
    enum things_to_find findtype;
    int val;
    int *extraval;
    uint32 color;
    const char *unicode_val; /* U+NNNN format */
    boolean from_options;    /* the player's own line */
    void (*callback)(int glyph, struct find_struct *);
    enum reserved_activities restype;
    genericptr_t reserved;
};
static const struct find_struct zero_find = { 0 };
struct glyphname_hash_index_entry_t {
    uint32 hash;
    int glyphnum;
};
static struct glyphname_hash_index_entry_t *glyphname_hash_indices_ptr;
static size_t glyphname_hash_indices_count;
static struct find_struct to_custom_symbol_find;
static const long nonzero_black = CLR_BLACK | NH_BASIC_COLOR;

staticfn int find_glyph_in_hashtable(const char *id);
staticfn int cmp_glyphname_entry(const void *a, const void *b);
staticfn uint32 glyph_hash(const char *id);
staticfn int compose_glyph_name(int glyph, char *buf, size_t bufsz);
staticfn int get_cmap_offset(void);
staticfn void to_custom_symset_entry_callback(int glyph,
                                            struct find_struct *findwhat);
staticfn int glyph_to_symidx(int glyph);
staticfn int parse_id(const char *id, struct find_struct *findwhat);
staticfn int glyph_find_core(const char *id, struct find_struct *findwhat);
staticfn char *fix_glyphname(char *str);
#ifdef ENHANCED_SYMBOLS
staticfn boolean player_symbol(int glyph, enum graphics_sets which_set);
#endif
staticfn void shuffle_customizations(void);
staticfn void reshow_shuffled_objects(void);
/* staticfn void purge_custom_entries(enum graphics_sets which_set); */

staticfn void
to_custom_symset_entry_callback(
    int glyph,
    struct find_struct *findwhat)
{
    int idx = gs.symset_which_set;
    const char *set_name;
#ifdef ENHANCED_SYMBOLS
    uint8 utf8str[6] = { 0, 0, 0, 0, 0, 0 };
    int uval = 0;
#endif

    if (findwhat->extraval)
        *findwhat->extraval = glyph;

    assert(idx >= 0 && idx < NUM_GRAPHICS);
    /* the default symbols have no symset; a player's entry is kept all the
       same, since the symset can be picked later */
    set_name = gs.symset[idx].name ? gs.symset[idx].name : "default";
#ifdef ENHANCED_SYMBOLS
    if (findwhat->unicode_val)
        uval = unicode_val(findwhat->unicode_val);
    if (uval && unicodeval_to_utf8str(uval, utf8str, sizeof utf8str)) {
        /* drawn while a symset with a UTF8 handler is in use, see
           apply_customizations() */
        add_custom_urep_entry(set_name, glyph, uval, utf8str,
                              gs.symset_which_set, findwhat->from_options);
    }
#endif
    /* a statue is drawn with its monster's symbol; it doesn't take the
       color given to that symbol, which would make it look alive */
    if (findwhat->color
        && !(findwhat->findtype == find_symidx && glyph_is_statue(glyph))) {
        add_custom_nhcolor_entry(set_name, glyph, findwhat->color,
                                 gs.symset_which_set,
                                 findwhat->from_options);
    }
}

/*
 * Return value:
 *               1 = success
 *               0 = failure
 */
int
glyphrep_to_custom_map_entries(
    const char *op,
    int *glyphptr,
    boolean from_options) /* True: the player's line, which stays when
                           * another symset is loaded; False: the symset's */
{
    to_custom_symbol_find = zero_find;
    char buf[BUFSZ], *c_glyphname, *c_unicode, *c_colorval, *cp;
    int reslt = 0;
    long rgb = 0L;
    boolean slash = FALSE, colon = FALSE;

    if (!glyphname_hash_indices_ptr)
        reslt = 1; /* for debugger use only; no cache available */
    nhUse(reslt);

    Snprintf(buf, sizeof buf, "%s", op);
    c_unicode = c_colorval = (char *) 0;
    c_glyphname = cp = buf;
    while (*cp) {
        if (*cp == ':' || *cp == '/') {
            if (*cp == ':') {
                colon = TRUE;
                *cp = '\0';
            }
            if (*cp == '/') {
                slash = TRUE;
                *cp = '\0';
            }
        }
        cp++;
        if (colon) {
            c_unicode = cp;
            colon = FALSE;
        }
        if (slash) {
            c_colorval = cp;
            slash = FALSE;
        }
    }
    /* some sanity checks */
    if (c_glyphname && *c_glyphname == ' ')
        c_glyphname++;
    if (c_colorval && *c_colorval == ' ')
        c_colorval++;
    if (c_unicode && *c_unicode == ' ') {
        while (*c_unicode == ' ') {
            c_unicode++;
        }
    }
    if (c_unicode && !*c_unicode)
        c_unicode = 0;

    if ((c_colorval && (rgb = rgbstr_to_int32(c_colorval)) != -1L)
        || !c_colorval) {
        /* if the color 0 is an actual color, as opposed to just "not set"
           we set a marker bit outside the 24-bit range to indicate a
           valid color value 0. That allows valid color 0, but allows a
           simple checking for 0 to detect "not set". The window port that
           implements the color switch, needs to either check that bit
           or appropriately mask colors with 0xFFFFFF. */
        to_custom_symbol_find.color = (rgb == -1 || !c_colorval) ? 0L
                                      : (rgb == 0L) ? nonzero_black
                                                    : rgb;
    }
    if (c_unicode)
        to_custom_symbol_find.unicode_val = c_unicode;
    to_custom_symbol_find.extraval = glyphptr;
    to_custom_symbol_find.from_options = from_options;
    to_custom_symbol_find.callback = to_custom_symset_entry_callback;

    /* the player is told what is wrong with a line of theirs; when one of
       its two values is good, that one still counts */
    if (from_options) {
#ifdef ENHANCED_SYMBOLS
        uint8 utf8str[6];
        int uval = c_unicode ? unicode_val(c_unicode) : 0;

        if (c_unicode
            && (!uval
                || !unicodeval_to_utf8str(uval, utf8str, sizeof utf8str))) {
            config_error_add("Unknown U+ value '%s' for glyph '%s'",
                             c_unicode, c_glyphname);
            if (!c_colorval)
                return 0;
            c_unicode = 0;
        }
#endif
        if (c_colorval && !to_custom_symbol_find.color) {
            config_error_add("Unknown color '%s' for glyph '%s'",
                             c_colorval, c_glyphname);
            if (!c_unicode)
                return 0;
        }
        if (!c_unicode && !c_colorval) {
            config_error_add("No U+ value or color for glyph '%s'",
                             c_glyphname);
            return 0;
        }
    }
    reslt = glyph_find_core(c_glyphname, &to_custom_symbol_find);
    if (!reslt && from_options) {
        if (to_custom_symbol_find.findtype == find_symidx)
            config_error_add("Symbol '%s' takes a plain character only",
                             c_glyphname);
        else
            config_error_add("Unknown glyph name '%s'", c_glyphname);
    }
    return reslt;
}

staticfn char *
fix_glyphname(char *str)
{
    char *c;

    for (c = str; *c; c++) {
        if (*c >= 'A' && *c <= 'Z')
            *c += (char) ('a' - 'A');
        else if (*c >= '0' && *c <= '9')
            ;
        else if (*c < 'a' || *c > 'z')
            *c = '_';
    }
    return str;
}

/* First SYM_PCHAR index in loadsyms[], cached (0 = not computed yet;
   SYM_PCHAR is never at index 0). */
static int cached_cmap_offset = 0;

staticfn int
get_cmap_offset(void)
{
    if (!cached_cmap_offset) {
        int i;

        for (i = 0; loadsyms[i].range; i++) {
            if (loadsyms[i].range == SYM_PCHAR) {
                cached_cmap_offset = i;
                break;
            }
        }
    }
    return cached_cmap_offset;
}

/* Build the canonical "G_xxx" identifier for the given glyph into buf.
 * Returns 1 if a name was produced, 0 if this glyph has no canonical name
 * (a few unused object indices); buf[0] is set to '\0' in that case.
 * Callers must pass a BUFSZ-sized buffer.
 * Used by find_glyph_in_hashtable to verify hash matches, by the
 * --dumpglyphnames path, by populate_glyphname_hash_indices to fill the
 * table, and by wizcustom_glyphnames. */
staticfn int
compose_glyph_name(int glyph, char *buf, size_t bufsz)
{
    int i, j, mnum, cmap_offset;
    boolean skip_base = FALSE;
    const char *buf2, *buf3, *buf4;
    char tmpbuf[4][QBUFSZ];

    if (bufsz < BUFSZ)
        return 0;
    buf[0] = '\0';
    tmpbuf[0][0] = tmpbuf[1][0] = tmpbuf[2][0] = tmpbuf[3][0] = '\0';
    cmap_offset = get_cmap_offset();

    if (glyph_is_monster(glyph)) {
        buf2 = "";
        buf3 = monsdump[glyph_to_mon(glyph)].nm;
        if (glyph_is_normal_male_monster(glyph)) {
            buf2 = "male_";
        } else if (glyph_is_normal_female_monster(glyph)) {
            buf2 = "female_";
        } else if (glyph_is_ridden_male_monster(glyph)) {
            buf2 = "ridden_male_";
        } else if (glyph_is_ridden_female_monster(glyph)) {
            buf2 = "ridden_female_";
        } else if (glyph_is_detected_male_monster(glyph)) {
            buf2 = "detected_male_";
        } else if (glyph_is_detected_female_monster(glyph)) {
            buf2 = "detected_female_";
        } else if (glyph_is_male_pet(glyph)) {
            buf2 = "pet_male_";
        } else if (glyph_is_female_pet(glyph)) {
            buf2 = "pet_female_";
        }
        Snprintf(buf, bufsz, "G_%s%s", buf2, buf3);
    } else if (glyph_is_body(glyph)) {
        buf2 = glyph_is_body_piletop(glyph) ? "piletop_body_" : "body_";
        buf3 = monsdump[glyph_to_body_corpsenm(glyph)].nm;
        Snprintf(buf, bufsz, "G_%s%s", buf2, buf3);
    } else if (glyph_is_statue(glyph)) {
        buf2 = glyph_is_fem_statue_piletop(glyph)
               ? "piletop_statue_of_female_"
               : glyph_is_fem_statue(glyph)
                 ? "statue_of_female_"
                 : glyph_is_male_statue_piletop(glyph)
                   ? "piletop_statue_of_male_"
                   : glyph_is_male_statue(glyph)
                     ? "statue_of_male_"
                     : "";
        buf3 = monsdump[glyph_to_statue_corpsenm(glyph)].nm;
        Snprintf(buf, bufsz, "G_%s%s", buf2, buf3);
    } else if (glyph_is_object(glyph)) {
        i = glyph_to_obj(glyph);
        if (((i > SCR_CONSECRATION) && (i < SCR_MAIL))
            || ((i > WAN_LIGHTNING) && (i < GOLD_PIECE))) {
            return 0;
        }
        if ((i >= WAN_LIGHT) && (i <= WAN_LIGHTNING))
            buf2 = "wand of ";
        else if ((i >= SPE_DIG) && (i < SPE_BLANK_PAPER))
            buf2 = "spellbook of ";
        else if ((i >= SCR_ENCHANT_ARMOR) && (i <= SCR_CONSECRATION))
            buf2 = "scroll of ";
        else if ((i >= POT_GAIN_ABILITY) && (i <= POT_WATER))
            buf2 = (i == POT_WATER) ? "flask of " : "potion of ";
        else if ((i >= RIN_ADORNMENT) && (i <= RIN_PROTECTION_FROM_SHAPE_CHAN))
            buf2 = "ring of ";
        /* trap objects that share a map trap's name */
        else if (i == LAND_MINE || (i >= ARROW_TRAP && i <= MAGIC_BEAM_TRAP))
            buf2 = "unset ";
        else
            buf2 = "";
        buf3 = (i == SCR_BLANK_PAPER) ? "blank scroll"
               : (i == SPE_BLANK_PAPER) ? "blank spellbook"
                 : (i == SLIME_MOLD) ? "slime mold"
                   : obj_descr[i].oc_name
                     ? obj_descr[i].oc_name
                     : obj_descr[i].oc_descr;
        Snprintf(buf, bufsz, "G_%s%s%s",
                 (glyph_is_normal_piletop_obj(glyph)
                  || glyph_is_piletop_generic_obj(glyph)) ? "piletop_" : "",
                 buf2, buf3);
    } else if (glyph_is_cmap(glyph) || glyph_is_cmap_zap(glyph)
               || glyph_is_swallow(glyph) || glyph_is_explosion(glyph)) {
        int cmap = -1;

        buf2 = "";
        buf3 = "";
        buf4 = "";
        if (glyph == GLYPH_CMAP_OFF) {
            cmap = S_stone;
            buf3 = "stone substrate";
            skip_base = TRUE;
        } else if (glyph_is_cmap_gehennom(glyph)) {
            cmap = (glyph - GLYPH_CMAP_GEH_OFF) + S_vwall;
            buf4 = "_gehennom";
        } else if (glyph_is_cmap_knox(glyph)) {
            cmap = (glyph - GLYPH_CMAP_KNOX_OFF) + S_vwall;
            buf4 = "_knox";
        } else if (glyph_is_cmap_main(glyph)) {
            cmap = (glyph - GLYPH_CMAP_MAIN_OFF) + S_vwall;
            buf4 = "_main";
        } else if (glyph_is_cmap_mines(glyph)) {
            cmap = (glyph - GLYPH_CMAP_MINES_OFF) + S_vwall;
            buf4 = "_mines";
        } else if (glyph_is_cmap_sokoban(glyph)) {
            cmap = (glyph - GLYPH_CMAP_SOKO_OFF) + S_vwall;
            buf4 = "_sokoban";
        } else if (glyph_is_cmap_a(glyph)) {
            cmap = (glyph - GLYPH_CMAP_A_OFF) + S_ndoor;
        } else if (glyph_is_cmap_altar(glyph)) {
            static const char *const altar_text[] = {
                "unaligned", "chaotic", "neutral",
                "lawful",    "other",
            };

            j = (glyph - GLYPH_ALTAR_OFF);
            cmap = S_altar;
            if (j != altar_other) {
                Snprintf(tmpbuf[2], sizeof tmpbuf[2], "%s_", altar_text[j]);
                buf2 = tmpbuf[2];
            } else {
                buf3 = "altar other";
                skip_base = TRUE;
            }
        } else if (glyph_is_cmap_b(glyph)) {
            cmap = (glyph - GLYPH_CMAP_B_OFF) + S_grave;
        } else if (glyph_is_cmap_zap(glyph)) {
            static const char *const zap_texts[] = {
                "missile", "fire",        "frost",      "sleep",
                "death",   "lightning",   "poison gas", "acid",
                "water",   "dark energy", "stun"
            };

            j = (glyph - GLYPH_ZAP_OFF);
            cmap = (j % 4) + S_vbeam;
            Snprintf(tmpbuf[2], sizeof tmpbuf[2], "%s",
                     loadsyms[cmap + cmap_offset].name + 2);
            Snprintf(tmpbuf[3], sizeof tmpbuf[3], "%s zap %s",
                     zap_texts[j / 4], fix_glyphname(tmpbuf[2]));
            buf3 = tmpbuf[3];
            buf2 = "";
            skip_base = TRUE;
        } else if (glyph_is_cmap_c(glyph)) {
            cmap = (glyph - GLYPH_CMAP_C_OFF) + S_digbeam;
        } else if (glyph_is_swallow(glyph)) {
            static const char *const swallow_texts[] = {
                "top left",      "top center",   "top right",
                "middle left",   "middle right", "bottom left",
                "bottom center", "bottom right",
            };

            j = glyph - GLYPH_SWALLOW_OFF;
            mnum = j / ((S_sw_br - S_sw_tl) + 1);
            if (!attacktype(&mons[mnum], AT_ENGL))
                return 0;
            cmap = glyph_to_swallow(glyph);
            Snprintf(tmpbuf[3], sizeof tmpbuf[3], "swallow %s %s",
                     monsdump[mnum].nm, swallow_texts[cmap]);
            buf3 = tmpbuf[3];
            skip_base = TRUE;
        } else if (glyph_is_explosion(glyph)) {
            static const char *const expl_type_texts[] = {
                "dark",    "noxious", "muddy",  "wet",
                "magical", "fiery",   "frosty", "acid",
                "shock",
            };
            static const char *const expl_texts[] = {
                "tl", "tc", "tr", "ml", "mc",
                "mr", "bl", "bc", "br",
            };
            int expl;

            j = glyph - GLYPH_EXPLODE_OFF;
            expl = j / ((S_expl_br - S_expl_tl) + 1);
            cmap = glyph_to_explosion(glyph) + S_expl_tl;
            i = cmap - S_expl_tl;
            Snprintf(tmpbuf[2], sizeof tmpbuf[2], "%s ",
                     expl_type_texts[expl]);
            buf2 = tmpbuf[2];
            Snprintf(tmpbuf[3], sizeof tmpbuf[3], "%s%s", "expl_",
                     expl_texts[i]);
            buf3 = tmpbuf[3];
            skip_base = TRUE;
        }
        if (!skip_base) {
            if (cmap >= 0 && cmap < MAXPCHARS)
                buf3 = loadsyms[cmap + cmap_offset].name + 2;
        }
        Snprintf(buf, bufsz, "G_%s%s%s", buf2, buf3, buf4);
    } else if (glyph_is_invisible(glyph)) {
        Snprintf(buf, bufsz, "G_invisible");
    } else if (glyph_is_nothing(glyph)) {
        Snprintf(buf, bufsz, "G_nothing");
    } else if (glyph_is_unexplored(glyph)) {
        Snprintf(buf, bufsz, "G_unexplored");
    } else if (glyph_is_warning(glyph)) {
        j = glyph - GLYPH_WARNING_OFF;
        Snprintf(buf, bufsz, "G_%s%d", "warning", j);
    }

    if (buf[0] == '\0')
        return 0;
    fix_glyphname(buf + 2);
    nhUse(mnum);
    return 1;
}

int
glyph_to_cmap(int glyph)
{
    if (glyph == GLYPH_CMAP_STONE_OFF)
        return S_stone;
    else if (glyph_is_cmap_main(glyph))
        return (glyph - GLYPH_CMAP_MAIN_OFF) + S_vwall;
    else if (glyph_is_cmap_mines(glyph))
        return (glyph - GLYPH_CMAP_MINES_OFF) + S_vwall;
    else if (glyph_is_cmap_gehennom(glyph))
        return (glyph - GLYPH_CMAP_GEH_OFF) + S_vwall;
    else if (glyph_is_cmap_knox(glyph))
        return (glyph - GLYPH_CMAP_KNOX_OFF) + S_vwall;
    else if (glyph_is_cmap_sokoban(glyph))
        return (glyph - GLYPH_CMAP_SOKO_OFF) + S_vwall;
    else if (glyph_is_cmap_a(glyph))
        return (glyph - GLYPH_CMAP_A_OFF) + S_ndoor;
    else if (glyph_is_cmap_altar(glyph))
        return S_altar;
    else if (glyph_is_cmap_b(glyph))
        return (glyph - GLYPH_CMAP_B_OFF) + S_grave;
    else if (glyph_is_cmap_c(glyph))
        return (glyph - GLYPH_CMAP_C_OFF) + S_digbeam;
    else if (glyph_is_cmap_zap(glyph))
        return ((glyph - GLYPH_ZAP_OFF) % 4) + S_vbeam;
    else if (glyph_is_swallow(glyph))
        return glyph_to_swallow(glyph) + S_sw_tl;
    else if (glyph_is_explosion(glyph))
        return glyph_to_explosion(glyph) + S_expl_tl;
    else
        return MAXPCHARS;    /* MAXPCHARS is legal array index because
                              * of trailing fencepost entry */
}

/* index into showsyms[] of the symbol that a glyph is drawn with, the one
   that reset_glyphmap() puts into glyphmap[]; that can't be asked, because
   the config file is read before the first call of reset_glyphmap() */
staticfn int
glyph_to_symidx(int glyph)
{
    int cmap, otyp;

    if (glyph_is_nothing(glyph))
        return SYM_NOTHING + SYM_OFF_X;
    if (glyph_is_unexplored(glyph))
        return SYM_UNEXPLORED + SYM_OFF_X;
    if (glyph_is_invisible(glyph))
        return SYM_INVISIBLE + SYM_OFF_X;
    if (glyph_is_warning(glyph))
        return glyph_to_warning(glyph) + SYM_OFF_W;
    if (glyph_is_monster(glyph))
        return mons[glyph_to_mon(glyph)].mlet + SYM_OFF_M;
    /* before the other objects: a statue looks like its monster */
    if (glyph_is_statue(glyph))
        return mons[glyph_to_statue_corpsenm(glyph)].mlet + SYM_OFF_M;
    if (glyph_is_object(glyph)) {
        otyp = glyph_to_obj(glyph); /* CORPSE for a body */
        return (otyp == BOULDER) ? (SYM_BOULDER + SYM_OFF_X)
                                 : (objects[otyp].oc_class + SYM_OFF_O);
    }
    cmap = glyph_to_cmap(glyph);
    return (cmap < MAXPCHARS) ? (cmap + SYM_OFF_P) : -1;
}

staticfn int
glyph_find_core(
    const char *id,
    struct find_struct *findwhat)
{
    int glyph, symidx, found = 0;

    if (!parse_id(id, findwhat))
        return 0;
    if (findwhat->findtype == find_glyph) {
        (*findwhat->callback)(findwhat->val, findwhat);
        return 1;
    }
    /* a symbol: every glyph that is drawn with it; there are none for
       S_pet_override and S_hero_override; S_rock is for boulders, except
       that they have a symbol of their own, S_boulder */
    for (glyph = 0; glyph < MAX_GLYPH; ++glyph) {
        symidx = glyph_to_symidx(glyph);
        if (symidx == findwhat->val
            || (symidx == SYM_BOULDER + SYM_OFF_X
                && findwhat->val == ROCK_CLASS + SYM_OFF_O)) {
            (*findwhat->callback)(glyph, findwhat);
            found = 1;
        }
    }
    return found;
}

/*
 * glyphname_hash_indices is a sorted (hash, glyph) index of canonical
 * "G_xxx" identifiers.  populate_glyphname_hash_indices() allocates one
 * block of MAX_GLYPH * sizeof(entry) (some entries go unused for the
 * scroll/gem appearance gaps), fills it via compose_glyph_name(), and
 * sorts ascending by hash.  Lookup is bsearch on the hash with
 * compose_glyph_name()+strcmpi to disambiguate the rare collision.
 *
 * The name "hashtable" is historical; this is a sorted array, not an
 * open-addressed hash table.  The on-disk API in extern.h is kept so
 * that callers (wizcmds.c, options.c) don't need to change.
 *
 * Memory: one alloc, ~75 KB for the 9577 named slots on a typical 5.0
 * build (struct is 8 bytes, no per-name strings).  The same data in
 * upstream's open-addressed table cost ~256 KB for the buckets plus
 * ~290 KB of dupstr'd names plus malloc overhead.
 */

staticfn int
cmp_glyphname_entry(const void *a, const void *b)
{
    uint32 ha = ((const struct glyphname_hash_index_entry_t *) a)->hash;
    uint32 hb = ((const struct glyphname_hash_index_entry_t *) b)->hash;

    if (ha < hb)
        return -1;
    if (ha > hb)
        return 1;
    return 0;
}

void
populate_glyphname_hash_indices(void)
{
    int glyph;
    size_t n = 0;
    char buf[BUFSZ];

    if (glyphname_hash_indices_ptr)
        return;
    glyphname_hash_indices_ptr = (struct glyphname_hash_index_entry_t *) alloc(
        MAX_GLYPH * sizeof (struct glyphname_hash_index_entry_t));

    for (glyph = 0; glyph < MAX_GLYPH; ++glyph) {
        if (compose_glyph_name(glyph, buf, sizeof buf)) {
            glyphname_hash_indices_ptr[n].hash = glyph_hash(buf);
            glyphname_hash_indices_ptr[n].glyphnum = glyph;
            ++n;
        }
    }
    qsort(glyphname_hash_indices_ptr, n,
          sizeof glyphname_hash_indices_ptr[0], cmp_glyphname_entry);
    glyphname_hash_indices_count = n;
}

void
empty_glyphname_hash_indices(void)
{
    if (!glyphname_hash_indices_ptr)
        return;
    free(glyphname_hash_indices_ptr);
    glyphname_hash_indices_ptr = (struct glyphname_hash_index_entry_t *) 0;
    glyphname_hash_indices_count = 0;
}









staticfn int
find_glyph_in_hashtable(const char *id)
{
    uint32 want = glyph_hash(id);
    size_t lo = 0, hi = glyphname_hash_indices_count, mid;
    char buf[BUFSZ];

    /* Binary-search the sorted array for the first entry whose hash >= want. */
    while (lo < hi) {
        mid = (lo + hi) >> 1;
        if (glyphname_hash_indices_ptr[mid].hash < want)
            lo = mid + 1;
        else
            hi = mid;
    }
    /* Walk forward across any equal-hash neighbours, verifying each by
       reconstructing the canonical name and strcmpi'ing it back. */
    while (lo < glyphname_hash_indices_count
           && glyphname_hash_indices_ptr[lo].hash == want) {
        int g = glyphname_hash_indices_ptr[lo].glyphnum;

        if (compose_glyph_name(g, buf, sizeof buf) && !strcmpi(id, buf))
            return g;
        ++lo;
    }
    return -1;
}

staticfn uint32
glyph_hash(const char *id)
{
    uint32 hash = 0;
    size_t i;

    for (i = 0; id[i] != '\0'; ++i) {
        char ch = id[i];
        if ('A' <= ch && ch <= 'Z') {
            ch += 'a' - 'A';
        }
        hash = (hash << 5) | (hash >> 27);
        hash ^= ch;
    }
    return hash;
}

boolean
glyphname_hash_indices_loaded(void)
{
    return (glyphname_hash_indices_ptr != 0);
}

int
match_glyph(char *buf)
{
    char workbuf[BUFSZ];

    /* buf contains a G_ glyph reference, not an S_ symbol.
        There could be an R-G-B color attached too.
        Let's get a copy to work with. */
    Snprintf(workbuf, sizeof workbuf, "%s", buf); /* get a copy */
    return glyphrep(workbuf);
}

int
glyphrep(const char *op)
{
    int reslt = 0, glyph = NO_GLYPH;

    if (!glyphname_hash_indices_ptr)
        reslt = 1;      /* for debugger use only; no cache available */
    nhUse(reslt);
    reslt = glyphrep_to_custom_map_entries(op, &glyph, FALSE);
    if (reslt)
        return 1;
    return 0;
}

int
add_custom_nhcolor_entry(
    const char *customization_name,
    int glyphidx,
    uint32 nhcolor,
    enum graphics_sets which_set,
    boolean from_options)
{
    struct symset_customization *gdc
                        = &gs.sym_customizations[which_set][custom_nhcolor];
    struct customization_detail *details, *newdetails = 0;
#if 0
    static uint32 closecolor = 0;
    static int clridx = 0;
#endif

    if (!gdc->details) {
        gdc->customization_name = dupstr(customization_name);
        gdc->custtype = custom_nhcolor;
        gdc->details = 0;
        gdc->details_end = 0;
    }
    for (details = gdc->details; details; details = details->next)
        if (details->content.ccolor.glyphidx == glyphidx) {
            /* the player's color goes before the symset's */
            if (from_options || !details->from_options) {
                details->content.ccolor.nhcolor = nhcolor;
                details->from_options = from_options;
            }
            return 1;
        }
    /* create new details entry */
    newdetails = (struct customization_detail *) alloc(sizeof *newdetails);
    newdetails->content.ccolor.glyphidx = glyphidx;
    newdetails->content.ccolor.nhcolor = nhcolor;
    newdetails->from_options = from_options;
    newdetails->next = (struct customization_detail *) 0;
    if (gdc->details == NULL) {
        gdc->details = newdetails;
    } else {
        gdc->details_end->next = newdetails;
    }
    gdc->details_end = newdetails;
    gdc->count++;
    return 1;
}

#ifdef ENHANCED_SYMBOLS
/* has the player given the symbol that a glyph is drawn with a character of
   their own, with SYMBOLS or the boulder option? */
staticfn boolean
player_symbol(int glyph, enum graphics_sets which_set)
{
    const nhsym *ov = (which_set == ROGUESET) ? go.ov_rogue_syms
                                              : go.ov_primary_syms;
    int symidx = glyph_to_symidx(glyph);

    if (symidx < 0)
        return FALSE;
    /* shown as the lit floor is, see darkroom_showsym() */
    if (symidx == S_darkroom + SYM_OFF_P)
        symidx = S_room + SYM_OFF_P;
    /* see get_othersym() */
    if (symidx == SYM_BOULDER + SYM_OFF_X && !ov[symidx])
        symidx = ROCK_CLASS + SYM_OFF_O;
    return (ov[symidx] != 0);
}

/* which of the symbols in showsyms[] stand for something that is drawn as
   'drawn' is?  With a Unicode symset showsyms[] itself has the plain
   characters that are not on the screen; alike[] has SYM_MAX elements */
void
symbols_drawn_as(uint32 drawn, boolean *alike)
{
    const glyph_map *gmap;
    int glyph, symidx;

    for (symidx = 0; symidx < SYM_MAX; ++symidx)
        alike[symidx] = FALSE;
    for (glyph = 0; glyph < MAX_GLYPH; ++glyph) {
        symidx = glyph_to_symidx(glyph);
        if (symidx < 0 || alike[symidx])
            continue;
        gmap = &glyphmap[glyph];
        if ((gmap->u ? gmap->u->utf32ch : (uint32) gs.showsyms[symidx])
            == drawn)
            alike[symidx] = TRUE;
    }
    /* a class without a monster, and so without a glyph; a mimic that isn't
       posing as anything special shows the strange object */
    if (alike[ILLOBJ_CLASS + SYM_OFF_O])
        alike[S_MIMIC_DEF + SYM_OFF_M] = TRUE;
}
#endif /* ENHANCED_SYMBOLS */

void
apply_customizations(
    enum graphics_sets which_set,
    enum do_customizations docustomize)
{
    glyph_map *gmap;
    struct customization_detail *details;
    struct symset_customization *sc;
    boolean at_least_one = FALSE,
        do_colors = ((docustomize & do_custom_colors) != 0);
#ifdef ENHANCED_SYMBOLS
    boolean do_symbols = ((docustomize & do_custom_symbols) != 0);
    int glyph;
#endif
    int custs;

    for (custs = 0; custs < (int) custom_count; ++custs) {
        sc = &gs.sym_customizations[which_set][custs];
        if (sc->count && sc->details) {
            at_least_one = TRUE;
            /* These glyph customizations get applied to the glyphmap array,
               not to symset entries */
            details = sc->details;
            while (details) {
#ifdef ENHANCED_SYMBOLS
                if (iflags.customsymbols && do_symbols) {
                    if (sc->custtype == custom_ureps) {
                        glyph = details->content.urep.glyphidx;
                        gmap = &glyphmap[glyph];
                        /* the player's own character for a symbol goes
                           before the one that the symset has */
                        if (gs.symset[which_set].handling == H_UTF8
                            && (details->from_options
                                || !player_symbol(glyph, which_set)))
                            (void) set_map_u(gmap,
                                             details->content.urep.u.utf32ch,
                                             details->content.urep.u.utf8str);
                    }
                }
#endif  /* ENHANCED_SYMBOLS */
                if (iflags.customcolors && do_colors) {
                    if (sc->custtype == custom_nhcolor) {
                        gmap = &glyphmap[details->content.ccolor.glyphidx];
                        (void) set_map_customcolor(gmap,
                                             details->content.ccolor.nhcolor);
                    }
                }
                details = details->next;
            }
        }
    }
    iflags.pending_customizations = at_least_one;
}

/* Shuffle the customizations to match shuffled object descriptions,
 * so a red potion isn't displayed with a blue customization, and so on.
 */

void
maybe_shuffle_customizations(void)
{
    if (iflags.pending_customizations) {
        shuffle_customizations();
        iflags.pending_customizations = 0;
        reshow_shuffled_objects();
    }
}

/* The map is drawn once before the shuffle runs, and each cell keeps a
   copy of its glyph's customization. For an object that copy now shows
   the look from before, through a pointer the shuffle freed or gave to
   another object, so fetch the shuffled fields again and have the cell
   printed again. Not docrt(): it would put --More-- after the message */
staticfn void
reshow_shuffled_objects(void)
{
    coordxy x, y;
    int glyph;
#ifndef UNBUFFERED_GLYPHINFO
    glyph_info fresh;
#endif

    for (y = 0; y < ROWNO; y++) {
        for (x = 1; x < COLNO; x++) {
            glyph = gg.gbuf[y][x].glyphinfo.glyph;
            if (!((glyph >= GLYPH_OBJ_OFF
                   && glyph < GLYPH_OBJ_OFF + NUM_OBJECTS)
                  || (glyph >= GLYPH_OBJ_PILETOP_OFF
                      && glyph < GLYPH_OBJ_PILETOP_OFF + NUM_OBJECTS)))
                continue;
#ifndef UNBUFFERED_GLYPHINFO
            map_glyphinfo(x, y, glyph, 0, &fresh);
#ifdef ENHANCED_SYMBOLS
            gg.gbuf[y][x].glyphinfo.gm.u = fresh.gm.u;
#endif
            gg.gbuf[y][x].glyphinfo.gm.customcolor = fresh.gm.customcolor;
            gg.gbuf[y][x].glyphinfo.gm.color256idx = fresh.gm.color256idx;
#endif
            gg.gbuf[y][x].gnew = 1;
            if (gg.gbuf_start[y] > x)
                gg.gbuf_start[y] = x;
            if (gg.gbuf_stop[y] < x)
                gg.gbuf_stop[y] = x;
        }
    }
}

#if 0
staticfn void
shuffle_customizations(void)
{
    static const int offsets[2] = { GLYPH_OBJ_OFF, GLYPH_OBJ_PILETOP_OFF };
    int j;

    for (j = 0; j < SIZE(offsets); j++) {
        glyph_map *obj_glyphs = glyphmap + offsets[j];
        int i;
        struct unicode_representation *tmp_u[NUM_OBJECTS];
        int duplicate[NUM_OBJECTS];

        for (i = 0; i < NUM_OBJECTS; i++) {
            duplicate[i] = -1;
            tmp_u[i] = (struct unicode_representation *) 0;
        }
        for (i = 0; i < NUM_OBJECTS; i++) {
            int idx = objects[i].oc_descr_idx;

            /*
             * Shuffling gem appearances can cause the same oc_descr_idx to
             * appear more than once. Detect this condition and ensure that
             * each pointer points to a unique allocation.
             */
            if (duplicate[idx] >= 0) {
                /* Current structure already appears in tmp_u */
                struct unicode_representation *other = tmp_u[duplicate[idx]];

                tmp_u[i] = (struct unicode_representation *)
                           alloc(sizeof *tmp_u[i]);
                *tmp_u[i] = *other;
                if (other->utf8str != NULL) {
                    tmp_u[i]->utf8str = (uint8 *)
                                        dupstr((const char *) other->utf8str);
                }
            } else {
                tmp_u[i] = obj_glyphs[idx].u;
                if (obj_glyphs[idx].u != NULL)  {
                    duplicate[idx] = i;
                    obj_glyphs[idx].u = NULL;
                }
            }
        }
        for (i = 0; i < NUM_OBJECTS; i++) {
            /* Some glyphmaps may not have been transferred */
            if (obj_glyphs[i].u != NULL) {
                free(obj_glyphs[i].u->utf8str);
                free(obj_glyphs[i].u);
            }
            obj_glyphs[i].u = tmp_u[i];
        }
    }
}

#else
staticfn void
shuffle_customizations(void)
{
    static const int offsets[2] = { GLYPH_OBJ_OFF, GLYPH_OBJ_PILETOP_OFF };
    int j;

    for (j = 0; j < SIZE(offsets); j++) {
        glyph_map *obj_glyphs = glyphmap + offsets[j];
        int i;
#ifdef ENHANCED_SYMBOLS
        struct unicode_representation *tmp_u[NUM_OBJECTS];
#endif
        uint32 tmp_customcolor[NUM_OBJECTS];
        uint16 tmp_color256idx[NUM_OBJECTS];

        int duplicate[NUM_OBJECTS];

        for (i = 0; i < NUM_OBJECTS; i++) {
            duplicate[i] = -1;
#ifdef ENHANCED_SYMBOLS
            tmp_u[i] = (struct unicode_representation *) 0;
#endif
            tmp_customcolor[i] = 0;
            tmp_color256idx[i] = 0;
        }
        for (i = 0; i < NUM_OBJECTS; i++) {
            int idx = objects[i].oc_descr_idx;

            /*
             * Shuffling gem appearances can cause the same oc_descr_idx to
             * appear more than once. Detect this condition and ensure that
             * each pointer points to a unique allocation.
             */
            if (duplicate[idx] >= 0) {
#ifdef ENHANCED_SYMBOLS
                /* Current structure already appears in tmp_u */
                struct unicode_representation *other = tmp_u[duplicate[idx]];
#endif
                uint32 other_customcolor = tmp_customcolor[duplicate[idx]];
                uint16 other_color256idx = tmp_color256idx[duplicate[idx]];

                tmp_customcolor[i] = other_customcolor;
                tmp_color256idx[i] = other_color256idx;
#ifdef ENHANCED_SYMBOLS
                if (other) {
                    tmp_u[i] = (struct unicode_representation *) alloc(
                        sizeof *tmp_u[i]);
                    *tmp_u[i] = *other;
                    if (other->utf8str != NULL) {
                        tmp_u[i]->utf8str =
                            (uint8 *) dupstr((const char *) other->utf8str);
                    }
                }
#endif
            } else {
                tmp_customcolor[i] = obj_glyphs[idx].customcolor;
                tmp_color256idx[i] = obj_glyphs[idx].color256idx;
#ifdef ENHANCED_SYMBOLS
                tmp_u[i] = obj_glyphs[idx].u;
#endif
                if (
#ifdef ENHANCED_SYMBOLS
                    obj_glyphs[idx].u != NULL ||
#endif
                    obj_glyphs[idx].customcolor != 0) {
                    duplicate[idx] = i;
#ifdef ENHANCED_SYMBOLS
                    obj_glyphs[idx].u = NULL;
#endif
                    obj_glyphs[idx].customcolor = 0;
                    obj_glyphs[idx].color256idx = 0;
                }
            }
        }
        for (i = 0; i < NUM_OBJECTS; i++) {
            /* Some glyphmaps may not have been transferred */
#ifdef ENHANCED_SYMBOLS
            if (obj_glyphs[i].u != NULL) {
                free(obj_glyphs[i].u->utf8str);
                free(obj_glyphs[i].u);
            }
            obj_glyphs[i].u = tmp_u[i];
#endif
            obj_glyphs[i].customcolor = tmp_customcolor[i];
            obj_glyphs[i].color256idx = tmp_color256idx[i];
        }
    }
}
#endif

void
purge_all_custom_entries(void)
{
    int i;

    for (i = 0; i < NUM_GRAPHICS + 1; ++i) {
        purge_custom_entries(i, TRUE);
    }
}

/* discard a symset's customizations; the player's own (a 'glyph' option)
   belong to no symset and stay for the next one, unless 'players_too' */
void
purge_custom_entries(enum graphics_sets which_set, boolean players_too)
{
    enum customization_types custtype;
    struct symset_customization *gdc;
    struct customization_detail *details, *next, *kept, *kept_end;
    int kept_count;

    for (custtype = custom_none; custtype < custom_count; ++custtype) {
        gdc = &gs.sym_customizations[which_set][custtype];
        details = gdc->details;
        kept = kept_end = (struct customization_detail *) 0;
        kept_count = 0;
        while (details) {
            next = details->next;
            if (details->from_options && !players_too) {
                details->next = (struct customization_detail *) 0;
                if (kept_end)
                    kept_end->next = details;
                else
                    kept = details;
                kept_end = details;
                ++kept_count;
                details = next;
                continue;
            }
            if (gdc->custtype == custom_ureps) {
                if (details->content.urep.u.utf8str)
                    free(details->content.urep.u.utf8str);
                details->content.urep.u.utf8str = (uint8 *) 0;
            } else if (gdc->custtype == custom_symbols) {
                details->content.sym.symparse = (struct symparse *) 0;
                details->content.sym.val = 0;
            } else if (gdc->custtype == custom_nhcolor) {
                details->content.ccolor.nhcolor = 0;
                details->content.ccolor.glyphidx = 0;
            }
            free(details);
            details = next;
        }
        gdc->details = kept;
        gdc->details_end = kept_end;
        if (!kept && gdc->customization_name) {
            free((genericptr_t) gdc->customization_name);
            gdc->customization_name = 0;
        }
        gdc->count = kept_count;
    }
}

void
dump_all_glyphnames(FILE *fp)
{
    struct find_struct dump_glyphname_find = zero_find;

    dump_glyphname_find.findtype = find_nothing;
    dump_glyphname_find.reserved = (genericptr_t) fp;
    dump_glyphname_find.restype = res_dump_glyphnames;
    (void) parse_id((char *) 0, &dump_glyphname_find);
}

void
wizcustom_glyphnames(winid win)
{
    int glyphnum;
    char buf[BUFSZ];

    for (glyphnum = 0; glyphnum < MAX_GLYPH; ++glyphnum) {
        if (compose_glyph_name(glyphnum, buf, sizeof buf))
            wizcustom_callback(win, glyphnum, buf);
    }
}

staticfn int
parse_id(
    const char *id,
    struct find_struct *findwhat)
{
    FILE *fp = (FILE *) 0;
    int glyph;
    const struct symparse *symp;
    boolean dump_ids = FALSE, is_S = FALSE, is_G = FALSE;
    char buf[BUFSZ];

    if (findwhat->findtype == find_nothing && findwhat->restype) {
        if (findwhat->restype == res_dump_glyphnames) {
            if (findwhat->reserved) {
                fp = (FILE *) findwhat->reserved;
                dump_ids = TRUE;
            } else {
                return 0;
            }
        }
    }

    is_G = (id && id[0] == 'G' && id[1] == '_');
    is_S = (id && id[0] == 'S' && id[1] == '_');

    if (is_G && id) {
        if (glyphname_hash_indices_ptr) {
            /* Fast path: bsearch the populated index. */
            int val = find_glyph_in_hashtable(id);

            if (val >= 0) {
                findwhat->findtype = find_glyph;
                findwhat->val = val;
                return 1;
            }
        } else {
            /* Unpopulated: linear scan, no alloc. */
            for (glyph = 0; glyph < MAX_GLYPH; ++glyph) {
                if (compose_glyph_name(glyph, buf, sizeof buf)
                    && !strcmpi(id, buf)) {
                    findwhat->findtype = find_glyph;
                    findwhat->val = glyph;
                    return 1;
                }
            }
        }
        return 0;
    }
    if (dump_ids) {
        if (nomakedefs.git_sha) {
            Fprintf(fp, "EvilHack Git SHA: %s\n\n",
                       nomakedefs.git_sha);
        }

        /* iterate and dump every named glyph */
        for (glyph = 0; glyph < MAX_GLYPH; ++glyph) {
            if (compose_glyph_name(glyph, buf, sizeof buf))
                Fprintf(fp, "(%04d) %s\n", glyph, buf);
        }
#if defined(WIN32) && !defined(WIN32CON)
        wait_synch();
#endif
        return 1;
    }
    if (is_S) {
        /* takes the alternate spellings too */
        Snprintf(buf, sizeof buf, "%s", id);
        symp = match_sym(buf);
        if (symp && symp->range != SYM_CONTROL) {
            findwhat->findtype = find_symidx;
            findwhat->val = symp->idx;
            return 1;
        }
    }
    findwhat->findtype = find_nothing;
    findwhat->val = 0;
    return 0;
}

/* extern glyph_map glyphmap[MAX_GLYPH]; */

void
clear_all_glyphmap_colors(void)
{
    int glyph;

    for (glyph = 0; glyph < MAX_GLYPH; ++glyph) {
        if (glyphmap[glyph].customcolor)
            glyphmap[glyph].customcolor = 0;
        glyphmap[glyph].color256idx = 0;
    }
}

/* the shuffle that follows moves an object's color and its symbol together,
   so both have to go back to where they were configured, whichever of the
   two options has changed; glyphmap[] holds the primary set's entries, on
   the Rogue level too */
void
reset_customcolors(void)
{
    clear_all_glyphmap_colors();
#ifdef ENHANCED_SYMBOLS
    free_all_glyphmap_u();
#endif
    apply_customizations(PRIMARYSET, do_custom_symbols | do_custom_colors);
}

/* not used yet */

#if 0
staticfn struct customization_detail *find_display_sym_customization(
    const char *customization_name, const struct symparse *symparse,
    enum graphics_sets which_set);
staticfn struct customization_detail *find_display_urep_customization(
    const char *customization_name, int glyphidx,
    enum graphics_sets which_set);

struct customization_detail *
find_display_sym_customization(
    const char *customization_name,
    const struct symparse *symparse,
    enum graphics_sets which_set)
{
    struct symset_customization *gdc;
    struct customization_detail *symdetails;

    gdc = &gs.sym_customizations[which_set][custom_symbols];
    if ((gdc->custtype == custom_symbols)
        && (strcmp(customization_name, gdc->customization_name) == 0)) {
        symdetails = gdc->details;
        while (symdetails) {
            if (symdetails->content.sym.symparse == symparse)
                return symdetails;
            symdetails = symdetails->next;
        }
    }
    return (struct customization_detail *) 0;
}

struct customization_detail *
find_display_urep_customization(
    const char *customization_name,
    int glyphidx,
    enum graphics_sets which_set)
{
    struct symset_customization *gdc = &gs.sym_customizations[which_set];
    struct customization_detail *urepdetails;

    if ((gdc->custtype == custom_reps)
        || (strcmp(customization_name, gdc->customization_name) == 0)) {
        urepdetails = gdc->details;
        while (urepdetails) {
            if (urepdetails->content.urep.glyphidx == glyphidx)
                return urepdetails;
            urepdetails = urepdetails->next;
        }
    }
    return (struct customization_detail *) 0;
}
#endif  /* 0 not used yet */

#ifdef TEST_GLYPHNAMES

static struct {
    int idx;
    const char *nm1;
    const char *nm2;
} cmapname[MAXPCHARS] = {
#define PCHAR_TILES
#include "defsym.h"
#undef PCHAR_TILES
};

void
test_glyphnames(void)
{
    int reslt;

    reslt = find_glyphs("G_potion_of_monster_detection");
    reslt = find_glyphs("G_piletop_body_chickatrice");
    reslt = find_glyphs("G_detected_male_homunculus");
    reslt = find_glyphs("S_pool");
    reslt = find_glyphs("S_dog");
    reslt = glyphs_to_unicode("S_dog", "U+130E6", 0L);
}

staticfn void
just_find_callback(int glyph UNUSED, struct find_struct *findwhat UNUSED)
{
    return;
}

staticfn int
find_glyphs(const char *id)
{
    struct find_struct find_only = zero_find;

    find_only.unicode_val = 0;
    find_only.callback = just_find_callback;
    return glyph_find_core(id, &find_only);
}

staticfn void
to_unicode_callback(int glyph UNUSED, struct find_struct *findwhat)
{
    int uval;
#ifdef NO_PARSING_SYMSET
    glyph_map *gm = &glyphmap[glyph];
#endif
    uint8 utf8str[6];

    if (!findwhat->unicode_val)
        return;
    uval = unicode_val(findwhat->unicode_val);
    if (unicodeval_to_utf8str(uval, utf8str, sizeof utf8str)) {
#ifdef NO_PARSING_SYMSET
        set_map_u(gm, uval, utf8str,
                  (findwhat->color != 0L) ? findwhat->color : 0L);
#else

#endif
    }
}

int
glyphs_to_unicode(const char *id, const char *unicode_val, long clr)
{
    struct find_struct to_unicode = zero_find;

    to_unicode.unicode_val = unicode_val;
    to_unicode.callback = to_unicode_callback;
    /* if the color 0 is an actual color, as opposed to just "not set"
       we set a marker bit outside the 24-bit range to indicate a
       valid color value 0. That allows valid color 0, but allows a
       simple checking for 0 to detect "not set". The window port that
       implements the color switch, needs to either check that bit
       or appropriately mask colors with 0xFFFFFF. */
    to_unicode.color = (clr == -1) ? 0L : (clr == 0L) ? nonzero_black : clr;
    return glyph_find_core(id, &to_unicode);
}

#endif /* SOME TEST STUFF */

/* glyphs.c */

