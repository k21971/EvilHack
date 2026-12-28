/* $NHDT-Header: NetHack 5.0 pager.c 2026/06/20_22:26:43 NetHack-5.0:1.304 $ */
/* Copyright (c) Stichting Mathematisch Centrum, Amsterdam, 1985. */
/*-Copyright (c) Robert Patrick Rankin, 2018. */
/* NetHack may be freely redistributed.  See license for details. */

/*
 * This file contains the command routines dowhatis() and dohelp() and
 * a few other help related facilities such as data.base lookup.
 */

#include "hack.h"
#include "dlb.h"

staticfn boolean is_swallow_sym(int);
staticfn boolean any_swallow_sym(const boolean *) NONNULLARG1;
staticfn boolean find_lookalikes(const glyph_info *, boolean *) NONNULLPTRS;
staticfn int append_str(char *, const char *) NONNULLPTRS;
staticfn void append_spot_lighting(char *, coordxy, coordxy,
                                   boolean) NONNULLARG1;
staticfn void trap_description(char *, int, coordxy, coordxy) NONNULLARG1;
staticfn void look_at_object(char *, coordxy, coordxy, int) NONNULLARG1;
staticfn void lookat_clause(char *, const char *, size_t) NONNULLARG12;
staticfn void look_at_monster(char *, char *, struct monst *,
                                               coordxy, coordxy) NONNULLARG13;
/* lookat() can return Null */
staticfn struct permonst *lookat(coordxy, coordxy, char *, char *) NONNULLPTRS;
staticfn char *hallucinatory_armor(char *) NONNULLARG1;
staticfn const char *attacktype_name(int);
staticfn const char *damagetype_name(int);
staticfn void add_mon_info(winid, struct permonst *) NONNULLARG2;
staticfn const char *material_noun(int);
staticfn void add_obj_info(winid, short);
staticfn const char *arti_adtyp_str(int, boolean);
staticfn const char *arti_invprop_str(int);
staticfn void add_mhflag_names(unsigned long, char *) NONNULLARG2;
staticfn void add_arti_info(winid, int);
staticfn boolean checkfile(char *, struct permonst *, unsigned,
                                                            char *) NO_NNARGS;
staticfn int add_cmap_descr(int, int, int, int, coord,
                          const char *, const char *,
                          boolean *, const char **, char *) NONNULLPTRS;
staticfn void look_region_nearby(coordxy *, coordxy *, coordxy *, coordxy *,
                               boolean) NONNULLPTRS;
staticfn void look_all(boolean, boolean);
staticfn void look_traps(boolean);
staticfn void look_engrs(boolean);
staticfn void do_supplemental_info(char *, struct permonst *,
                                                         boolean) NONNULLPTRS;
staticfn void whatdoes_help(void);
staticfn void docontact(void);
staticfn void dispfile_help(void);
staticfn void dispfile_shelp(void);
staticfn void dispfile_optionfile(void);
staticfn void dispfile_optmenu(void);
staticfn void dispfile_license(void);
staticfn void dispfile_debughelp(void);
staticfn void dispfile_usagehelp(void);
staticfn void dispfile_guidebook(void);
staticfn void hmenu_doextversion(void);
staticfn void hmenu_dohistory(void);
staticfn void hmenu_dowhatis(void);
staticfn void hmenu_dowhatdoes(void);
staticfn void hmenu_doextlist(void);
staticfn void domenucontrols(void);
#ifdef PORT_HELP
extern void port_help(void);
#endif
staticfn char *setopt_cmd(char *) NONNULL NONNULLARG1;
staticfn boolean add_quoted_engraving(coordxy, coordxy, char *, boolean)
                                                                  NONNULLARG3;

enum checkfileflags {
    chkfilNone     = 0,
    chkfilUsrTyped = 1,
    chkfilDontAsk  = 2,
    chkfilIaCheck  = 4,
};

static const char invisexplain[] = "remembered, unseen, creature",
           altinvisexplain[] = "unseen creature"; /* for clairvoyance */

/* Returns "true" for characters that could represent a monster's stomach. */
staticfn boolean
is_swallow_sym(int c)
{
    int i;

    for (i = S_sw_tl; i <= S_sw_br; i++)
        if ((int) gs.showsyms[i] == c)
            return TRUE;
    return FALSE;
}

/* Append " or "+new_str to the end of buf if new_str doesn't already exist
   as a substring of buf.  Return 1 if the string was appended, 0 otherwise.
   It is expected that buf is of size BUFSZ. */
staticfn int
append_str(char *buf, const char *new_str)
{
    static const char sep[] = " or ";
    size_t oldlen, space_left;

    if (strstri(buf, new_str))
        return 0; /* already present */

    oldlen = strlen(buf);
    if (oldlen >= BUFSZ - 1) {
        if (oldlen > BUFSZ - 1)
            impossible("append_str: 'buf' contains %lu characters.",
                       (unsigned long) oldlen);
        return 0; /* no space available */
    }

    /* some space available, but not necessarily enough for full append */
    space_left = BUFSZ - 1 - oldlen;  /* space remaining in buf */
    (void) strncat(buf, sep, space_left);
    if (space_left > sizeof sep - 1)
        (void) strncat(buf, new_str, space_left - (sizeof sep - 1));
    return 1; /* something was appended, possibly just part of " or " */
}

/* shared by monster probing (via query_objlist!) as well as lookat() */
char *
self_lookat(char *outbuf)
{
    char race[QBUFSZ], trapbuf[QBUFSZ];

    /* include race with role unless polymorphed */
    race[0] = '\0';
    if (!Upolyd)
        Sprintf(race, "%s ", gu.urace.adj);
    Sprintf(outbuf, "%s%s%s called %s",
            /* being blinded may hide invisibility from self */
            (Invis && (senseself() || !Blind)) ? "invisible " : "", race,
            pmname(&mons[u.umonnum], Ugender), svp.plname);
    if (u.usteed)
        Sprintf(eos(outbuf), ", mounted on %s", y_monnam(u.usteed));
    if (u.uundetected || (Upolyd && U_AP_TYPE)
        || visible_region_at(u.ux, u.uy))
        mhidden_description(&gy.youmonst,
                            MHID_PREFIX | MHID_ARTICLE | MHID_REGION,
                            eos(outbuf));
    if (Punished)
        Sprintf(eos(outbuf), ", chained to %s",
                uball ? ansimpleoname(uball) : "nothing?");
    if (u.utrap) /* bear trap, pit, web, in-floor, in-lava, tethered */
        Sprintf(eos(outbuf), ", %s", trap_predicament(trapbuf, 0, FALSE));
    if (u.utether_pending) /* a chain waiting behind that hold */
        Snprintf(eos(outbuf), BUFSZ - strlen(outbuf),
                 ", tethered to something buried");
    return outbuf;
}

/* format a description of 'mon's health for look_at_monster(), done_in_by();
   result isn't Healer-specific (not trained for arbitrary creatures) */
char *
monhealthdescr(struct monst *mon, boolean addspace, char *outbuf)
{
#if 0   /* [disable this for the time being] */
    int mhp_max = max(mon->mhpmax, 1), /* bullet proofing */
        pct = (mon->mhp * 100) / mhp_max;

    if (mon->mhp >= mhp_max)
        Strcpy(outbuf, "uninjured");
    else if (mon->mhp <= 1 || pct < 5)
        Sprintf(outbuf, "%s%s", (mon->mhp > 0) ? "nearly " : "",
                !nonliving(mon->data) ? "deceased" : "defunct");
    else
        Sprintf(outbuf, "%swounded",
                (pct >= 95) ? "barely "
                : (pct >= 80) ? "slightly "
                  : (pct < 20) ? "heavily "
                    : "");
    if (addspace)
        (void) strkitten(outbuf, ' ');
#else
    nhUse(mon);
    nhUse(addspace);
    *outbuf = '\0';
#endif
    return outbuf;
}

/* copy a trap's description into outbuf[] */
staticfn void
trap_description(char *outbuf, int tnum, coordxy x, coordxy y)
{
    /*
     * Trap detection used to display a bear trap at locations having
     * a trapped door or trapped container or both.  They're semi-real
     * traps now (defined trap types but not part of ftrap chain).
     */
    if (trapped_chest_at(tnum, x, y))
        Strcpy(outbuf, "trapped chest"); /* might actually be a large box */
    else if (trapped_door_at(tnum, x, y))
        Strcpy(outbuf, "trapped door"); /* not "trap door"... */
    else
        Strcpy(outbuf, trapname(tnum, FALSE));
    return;
}

/* describe a hidden monster; used for look_at during extended monster
   detection and for probing; also when looking at self and camera feedback */
void
mhidden_description(
    struct monst *mon,   /* hidden monster to describe */
    unsigned mhid_flags, /* controls optional aspects of description */
    char *outbuf)        /* output buffer */
{
    struct obj *otmp;
    const char *what;
    NhRegion *reg;
    size_t buflen;
    boolean incl_prefix = (mhid_flags & MHID_PREFIX) != 0,
            incl_article = (mhid_flags & MHID_ARTICLE) != 0,
            show_altmon = (mhid_flags & MHID_ALTMON) != 0,
            force_region = (mhid_flags & MHID_REGION) != 0;
    boolean fakeobj, isyou = (mon == &gy.youmonst);
    coordxy x = isyou ? u.ux : mon->mx, y = isyou ? u.uy : mon->my;
    int glyph = (svl.level.flags.hero_memory && !isyou) ? levl[x][y].glyph
                                                       : glyph_at(x, y);

    *outbuf = '\0';
    if (M_AP_TYPE(mon) == M_AP_FURNITURE
        || M_AP_TYPE(mon) == M_AP_OBJECT) {
        if (incl_prefix)
            Strcpy(outbuf, ", mimicking ");
        if (M_AP_TYPE(mon) == M_AP_FURNITURE) {
            what = defsyms[mon->mappearance].explanation;
            if (incl_article)
                what = an(what);
            Strcat(outbuf, what);
        } else if (M_AP_TYPE(mon) == M_AP_OBJECT
                   /* remembered glyph, not glyph_at() which is 'mon' */
                   && glyph_is_object(glyph)) {
 objfrommap:
            otmp = (struct obj *) 0;
            fakeobj = object_from_map(glyph, x, y, &otmp);
            what = (otmp && otmp->otyp != STRANGE_OBJECT)
                   ? simpleonames(otmp)
                   : obj_descr[STRANGE_OBJECT].oc_name;
            if (incl_article && (!otmp || otmp->quan == 1L))
                what = an(what);
            Strcat(outbuf, what);

            if (fakeobj && otmp) {
                otmp->where = OBJ_FREE; /* object_from_map set to OBJ_FLOOR */
                dealloc_obj(otmp); /* has no contents */
            }
        } else {
            Strcat(outbuf, something);
        }
    } else if (M_AP_TYPE(mon) == M_AP_MONSTER) {
        if (show_altmon) {
            if (incl_prefix)
                Strcat(outbuf, ", masquerading as ");
            what = pmname(&mons[mon->mappearance], Mgender(mon));
            if (incl_prefix)
                what = an(what);
            Strcat(outbuf, what);
        }
    } else if (isyou ? u.uundetected : mon->mundetected) {
        Strcpy(outbuf, ", hiding");
        if (hides_under(mon->data)) {
            const char *terrain = hider_terrain_cover(mon);

            if (terrain) {
                /* grass, sand or furniture, not an object pile */
                Sprintf(eos(outbuf), " %s", terrain);
            } else {
                Strcat(outbuf, " under ");
                /* remembered glyph, not glyph_at() which is 'mon' */
                if (glyph_is_object(glyph))
                    goto objfrommap;
                Strcat(outbuf, something);
            }
        } else if (is_hider(mon->data)) {
            Sprintf(eos(outbuf), " on the %s",
                    ceiling_hider(mon->data) ? "ceiling"
                       : surface(x, y)); /* trapper */
        } else {
            if (mon->data->mlet == S_EEL && is_pool(x, y))
                Strcat(outbuf, " in murky water");
            if (mon->data->mlet == S_EEL && is_puddle(x, y))
                Strcat(outbuf, " in a murky puddle");
            if (mon->data == &mons[PM_GIANT_LEECH] && is_sewage(x, y))
                Strcat(outbuf, " in raw sewage");
        }
    }

    /* FIXME: <x,y> isn't right when looking at long worm tails */
    if (!(isyou && hero_sealed_from_gas())
        && (reg = visible_region_at(x, y)) != 0
        && (buflen = strlen(outbuf)) < BUFSZ - 1) {
        int r = (u.xray_range > 1) ? u.xray_range : 1;

        /* at present, hero must be next to the monster; being able to see
           from the hero's spot to the monster's spot would be much better,
           but a visible region marks all its spots as can't-be-seen, so
           this monster's spot is !cansee and !couldsee [maybe we need an
           additional vision bit for "hero's side of edge of gas cloud"?] */
        if (distu(x, y) <= r * (r + 1) || force_region) {
            int rglyph = reg->glyph;
            boolean poison_gas = (glyph_is_cmap(rglyph)
                                  && glyph_to_cmap(rglyph) == S_poisoncloud);

            Snprintf(eos(outbuf), BUFSZ - buflen, ", in a cloud of %s",
                     poison_gas ? "poison gas" : "vapor");
        }
    }
}

/* extracted from lookat(); also used by namefloorobj() */
boolean
object_from_map(
    int glyph,
    coordxy x, coordxy y,
    struct obj **obj_p)
{
    boolean fakeobj = FALSE, mimic_obj = FALSE;
    struct monst *mtmp;
    struct obj *otmp;
    int glyphotyp = glyph_is_object(glyph) ? glyph_to_obj(glyph)
                    /* if not an object, probably a detected chest trap */
                    : glyph_is_cmap(glyph) /* assume trapped chest|door */
                      ? (sobj_at(CHEST, x, y) ? CHEST : LARGE_BOX)
                      : STRANGE_OBJECT;

    *obj_p = (struct obj *) 0;
    /* TODO: check inside containers in case glyph came from detection */
    if ((otmp = sobj_at(glyphotyp, x, y)) == 0)
        for (otmp = svl.level.buriedobjlist; otmp; otmp = otmp->nobj)
            if (otmp->ox == x && otmp->oy == y && otmp->otyp == glyphotyp)
                break;

    /* there might be a mimic here posing as an object */
    mtmp = m_at(x, y);
    if (mtmp && is_obj_mappear(mtmp, (unsigned) glyphotyp)) {
        otmp = 0;
        mimic_obj = TRUE;
    } else
        mtmp = 0;

    if (!otmp || otmp->otyp != glyphotyp) {
        /* this used to exclude STRANGE_OBJECT; now caller deals with it */
        if (OBJ_NAME(objects[glyphotyp])) {
            /* map shows a regular object, but one that's not actually here */
            otmp = mksobj(glyphotyp, FALSE, FALSE);
        } else {
            /* map shows a non-item that holds an extra object type (shown
               on map due to hallucination) for a name which might have been
               shuffled into play but wasn't (or was shuffled out of play);
               pick another item that is a regular one in same object class */
            otmp = mkobj(objects[glyphotyp].oc_class, FALSE);
            /* mkobj() doesn't provide any no-init option; however, there
               aren't any extra tool items (or statues) so we won't get here
               for tools and don't need to check for and delete container
               contents or extinguish lights on the temporary object */
        }
        /* mksobj() and mkobj() roll a random material, but the map only
           remembers an object's type */
        set_material(otmp, objects[otmp->otyp].oc_material);
        /* even though we pass False for mksobj()'s 'init' arg, corpse-rot,
           egg-hatch, and figurine-transform timers get initialized */
        if (otmp->timed)
            obj_stop_timers(otmp);
        fakeobj = TRUE;
        if (otmp->oclass == COIN_CLASS)
            otmp->quan = 2L; /* to force pluralization */
        else if (otmp->otyp == SLIME_MOLD)
            otmp->spe = svc.context.current_fruit; /* give it a type */
        if (mtmp && has_mcorpsenm(mtmp)) { /* mimic as corpse/statue */
            if (otmp->otyp == SLIME_MOLD)
                /* override svc.context.current_fruit to avoid
                     look, use 'O' to make new named fruit, look again
                   giving different results when current_fruit changes */
                otmp->spe = MCORPSENM(mtmp);
            else
                otmp->corpsenm = MCORPSENM(mtmp);
        } else if (otmp->otyp == CORPSE && glyph_is_body(glyph)) {
            otmp->corpsenm = glyph_to_body_corpsenm(glyph);
        } else if (otmp->otyp == STATUE && glyph_is_statue(glyph)) {
            otmp->corpsenm = glyph_to_statue_corpsenm(glyph);
        }
        if (otmp->otyp == LEASH)
            otmp->leashmon = 0;
        /* extra fields needed for shop price with doname() formatting */
        otmp->where = OBJ_FLOOR;
        otmp->ox = x, otmp->oy = y;
        otmp->no_charge = (otmp->otyp == STRANGE_OBJECT && costly_spot(x, y));
    }
    /* if located at adjacent spot, mark it as having been seen up close
       (corpse type will be known even if dknown is 0, so we don't need a
       touch check for cockatrice corpse--we're looking without touching) */
    if (otmp && next2u(x, y) && !Blind && !Hallucination
        /* redundant: we only look for an object which matches current
           glyph among floor and buried objects; when !Blind, any buried
           object's glyph will have been replaced by whatever is present
           on the surface as soon as we moved next to its spot */
        && (fakeobj || otmp->where == OBJ_FLOOR) /* not buried */
        /* terrain mode views what's already known, doesn't learn new stuff */
        && !iflags.terrainmode) /* so don't set dknown when in terrain mode */
        observe_object(otmp); /* if a pile, clearly see the top item only */
    if (fakeobj && mtmp && mimic_obj
        && (otmp->dknown || (M_AP_FLAG(mtmp) & M_AP_F_DKNOWN))) {
        mtmp->m_ap_type |= M_AP_F_DKNOWN;
        observe_object(otmp);
    }
    *obj_p = otmp;
    return fakeobj; /* when True, caller needs to dealloc *obj_p */
}

/* append ", in darkness" or ", in light" for the spot at (x, y); a
   spot holding a described creature is reported unconditionally the
   way probing does, since some combat mechanics key off it even for
   creatures merely sensed; otherwise stay quiet unless the hero has
   an unobstructed view of the spot and could occupy it - with clear
   line of sight, a spot too dark to make out is thereby known to be
   dark (vision_recalc computes could-see even while blind, for the
   benefit of monsters, so blindness must be checked explicitly) */
staticfn void
append_spot_lighting(
    char *buf, /* output buffer, assumed to be of size BUFSZ */
    coordxy x, coordxy y,
    boolean mon_spot)
{
    if (!isok(x, y))
        return;
    if (!mon_spot) {
        boolean submerged = (Underwater && !Is_waterlevel(&u.uz)
                             && !See_underwater);

        if (Blind || !couldsee(x, y) || u.uswallow || submerged)
            return;
        if (!(ACCESSIBLE(levl[x][y].typ) || is_pool_or_lava(x, y)))
            return;
    }
    (void) strncat(buf, spot_is_dark(x, y) ? ", in darkness" : ", in light",
                   BUFSZ - strlen(buf) - 1);
}

staticfn void
look_at_object(
    char *buf, /* output buffer */
    coordxy x, coordxy y,
    int glyph)
{
    struct obj *otmp = 0;
    const char *where = 0;
    boolean fakeobj = object_from_map(glyph, x, y, &otmp);

    if (otmp) {
        Strcpy(buf, (otmp->otyp != STRANGE_OBJECT)
                     ? distant_name(otmp, otmp->dknown ? doname_with_price
                                                       : doname_vague_quan)
                     : obj_descr[STRANGE_OBJECT].oc_name);
        if (fakeobj) {
            struct monst *mtmp = m_at(x, y);

            /* a real object named from close by has just been marked
               as seen; a monster posing as one keeps the mark itself */
            if (otmp->dknown && mtmp
                && is_obj_mappear(mtmp, (unsigned) otmp->otyp))
                mtmp->m_ap_type |= M_AP_F_DKNOWN;
            otmp->where = OBJ_FREE; /* object_from_map set it to OBJ_FLOOR */
            dealloc_obj(otmp), otmp = NULL; /* has no contents */
        }
    } else {
        Strcpy(buf, something); /* sanity precaution */
    }

    if (otmp && otmp->where == OBJ_BURIED)
        where = " (buried)";
    /* check TREE before STONE due to level.flags.arboreal */
    else if (IS_TREE(levl[x][y].typ))
        /* "dangling": "hanging" could imply that it's growing on this tree */
        where = (otmp && is_treefruit(otmp)) ? " dangling in a tree"
                                             : " stuck in a tree";
    else if (levl[x][y].typ == STONE || levl[x][y].typ == SCORR)
        where = " embedded in stone";
    else if (IS_WALL(levl[x][y].typ) || levl[x][y].typ == SDOOR)
        where = " embedded in a wall";
    else if (closed_door(x, y))
        where = " embedded in a door";
    else if (is_pool(x, y))
        where = " in water";
    else if (is_lava(x, y))
        where = " in molten lava"; /* [can this ever happen?] */
    /* buf is BUFSZ and the object's name may already fill most of it */
    if (where)
        Snprintf(eos(buf), BUFSZ - strlen(buf), "%s", where);
    return;
}

/* add one clause to look_at_monster()'s description; a clause that
   doesn't fit, with 'reserve' bytes still kept back for a later one,
   is left out whole rather than cut off part way */
staticfn void
lookat_clause(char *buf, const char *clause, size_t reserve)
{
    size_t len = strlen(buf);

    if (len + strlen(clause) + reserve < BUFSZ)
        Strcpy(buf + len, clause);
}

staticfn void
look_at_monster(
    char *buf, char *monbuf, /* buf: output, monbuf: optional output */
    struct monst *mtmp,
    coordxy x, coordxy y)
{
    char *name, monnambuf[BUFSZ], healthbuf[BUFSZ];
    char clause[BUFSZ], ridebuf[BUFSZ];
    size_t reserve;
    boolean accurate = !Hallucination;
    char *mwounds;
    struct monst *rider = (struct monst *) 0;

    /* an unseen rider is described by the steed it is sitting on */
    if (!canspotmon(mtmp) && has_erid(mtmp)
        && canspotmon(ERID(mtmp)->mon_steed)) {
        rider = mtmp;
        mtmp = ERID(mtmp)->mon_steed;
    }

    name = (mtmp->data == &mons[PM_COYOTE] && accurate)
              ? coyotename(mtmp, monnambuf)
              : distant_monnam(mtmp, ARTICLE_NONE, monnambuf);
    Snprintf(buf, BUFSZ, "%s%s%s%s",
            (mtmp->mx != x || mtmp->my != y)
                ? ((mtmp->isshk && accurate) ? "tail of " : "tail of a ")
                : "",
            accurate ? monhealthdescr(mtmp, TRUE, healthbuf) : "",
            (mtmp->mtame && accurate)
                ? "tame "
                : (mtmp->mpeaceful && accurate)
                    ? "peaceful "
                    : "",
            name);

    /* the riding clause goes last, so nothing after it reads as the
       steed's; every clause before it leaves room for it, and a clause
       that doesn't fit is left out whole (names are player-chosen) */
    ridebuf[0] = '\0';
    if (has_erid(mtmp) && ERID(mtmp)->mon_steed) {
        struct monst *steed = ERID(mtmp)->mon_steed;
        /* the steed is off the map, so its half of a hold shows here */
        const char *held = (u.ustuck != steed) ? ""
                           : (Upolyd && sticks(gy.youmonst.data))
                             ? ", which you are holding"
                             : ", which is holding you";

        Snprintf(ridebuf, sizeof ridebuf, ", riding %s%s",
                 (is_rider(mtmp->data) && !m_next2u(mtmp)
                  && !canseemon(mtmp)) ? "its steed" : a_monnam(steed),
                 held);
    }
    reserve = strlen(ridebuf);

    if (mtmp->ridden_by) {
        /* the unseen rider's half of a hold shows here, mirroring the
           riding clause's steed half */
        Snprintf(clause, sizeof clause, ", being ridden%s",
                 !(rider && u.ustuck == rider) ? ""
                 : (Upolyd && sticks(gy.youmonst.data))
                   ? " by something you are holding"
                   : " by something holding you");
        lookat_clause(buf, clause, reserve);
    }
    /* a Healer senses how badly hurt the monster is */
    mwounds = mon_wounds(mtmp);
    if (mwounds) {
        Snprintf(clause, sizeof clause, ", %s", mwounds);
        lookat_clause(buf, clause, reserve);
    }
    if (u.ustuck == mtmp) {
        if (u.uswallow || iflags.save_uswallow) /* monster detection */
            lookat_clause(buf, digests(mtmp->data) ? ", swallowing you"
                                                   : ", engulfing you",
                          reserve);
        else
            lookat_clause(buf, (Upolyd && sticks(gy.youmonst.data))
                                 ? ", being held" : ", holding you",
                          reserve);
    }
    /* if mtmp isn't able to move (other than because it is a type of
       monster that never moves), say so [excerpt from mstatusline() for
       stethoscope or wand of probing] */
    if (mtmp->mfrozen)
        /* unfortunately mfrozen covers temporary sleep and being busy
           (donning armor, for instance) as well as paralysis */
        lookat_clause(buf, ", can't move (paralyzed or sleeping or busy)",
                      reserve);
    else if (mtmp->msleeping)
        /* sleeping for an indeterminate duration */
        lookat_clause(buf, ", asleep", reserve);
    else if ((mtmp->mstrategy & STRAT_WAITMASK) != 0)
        /* arbitrary reason why it isn't moving */
        lookat_clause(buf, ", meditating", reserve);

    if (mtmp->mleashed)
        lookat_clause(buf, ", leashed to you", reserve);
    if (mtmp->mentangled && cansee(mtmp->mx, mtmp->my))
        lookat_clause(buf, ", entangled", reserve);
    if (canseemon(mtmp) && !Blind) {
        if (accurate || program_state.gameover) {
            /* the gear of a monster that is posing as another kind would
               give it away */
            boolean disguised = disguised_as_mon(mtmp);

            if (!disguised && (mtmp->misc_worn_check & W_ARMOR) != 0L) {
                int base_ac = 0, arm_ct = 0;
                long atype;
                struct obj *otmp;

                for (atype = W_ARM; (atype & W_ARMOR) != 0L; atype <<= 1) {
                    if (!(otmp = which_armor(mtmp, atype)))
                        continue;
                    /* don't count armor->spe, since this represents only
                       what the hero can see from afar - a monster with +8
                       gloves will still seem "lightly armored" from a
                       distance */
                    base_ac += armor_bonus(otmp) - otmp->spe;
                    arm_ct++;
                }

                Snprintf(clause, sizeof clause, ", wearing %s%sarmor",
                         arm_ct > 4 ? "full " : arm_ct < 3 ? "some " : "",
                         base_ac > 9 ? "heavy "
                                     : base_ac < 6 ? "light " : "");
                lookat_clause(buf, clause, reserve);
            }
            if (!disguised && MON_WEP(mtmp)) {
                Snprintf(clause, sizeof clause, ", wielding %s",
                         ansimpleoname(MON_WEP(mtmp)));
                if (MON_WEP2(mtmp))
                    Snprintf(eos(clause), sizeof clause - strlen(clause),
                             " and %s", ansimpleoname(MON_WEP2(mtmp)));
                lookat_clause(buf, clause, reserve);
            }
        } else {
            /* hallucination dresses and arms the monster at random;
               display-only randomness stays off the core RNG and no
               real object is created for the name */
            if (rn2_on_display_rng(3)) {
                char harmor[BUFSZ];

                Snprintf(clause, sizeof clause, ", wearing %s",
                         hallucinatory_armor(harmor));
                lookat_clause(buf, clause, reserve);
            }
            if (rn2_on_display_rng(3)) {
                int htyp;

                do {
                    htyp = rn2_on_display_rng(NUM_OBJECTS);
                } while (htyp <= STRANGE_OBJECT
                         || !OBJ_NAME(objects[htyp]));
                Snprintf(clause, sizeof clause, ", wielding %s",
                         an(simple_typename(htyp)));
                lookat_clause(buf, clause, reserve);
            }
        }
    }
    if (mtmp->mtrapped && cansee(mtmp->mx, mtmp->my)) {
        struct trap *t = t_at(mtmp->mx, mtmp->my);
        int tt = t ? t->ttyp : NO_TRAP;

        /* newsym lets you know of the trap, so mention it here */
        if (tt == BEAR_TRAP || is_pit(tt) || tt == WEB) {
            Snprintf(clause, sizeof clause, ", trapped in %s",
                     an(trapname(tt, FALSE)));
            lookat_clause(buf, clause, reserve);
            t->tseen = 1;
        }
    }

    /* fleeing state is read from the monster's posture, so the
       hero must actually see it, not just sense it */
    if (mtmp->mflee && canseemon(mtmp))
        lookat_clause(buf, ", scared", reserve);

    /* we know the hero sees a monster at this location, but if it's shown
       due to persistent monster detection he might remember something else */
    if (mtmp->mundetected || M_AP_TYPE(mtmp) || visible_region_at(x, y)) {
        mhidden_description(mtmp, MHID_PREFIX | MHID_ARTICLE | MHID_REGION,
                            clause);
        lookat_clause(buf, clause, reserve);
    }

    /* last, so nothing after it reads as the steed's */
    lookat_clause(buf, ridebuf, 0);

    if (monbuf) {
        unsigned how_seen = howmonseen(mtmp);

        monbuf[0] = '\0';
        if (how_seen != 0 && how_seen != MONSEEN_NORMAL) {
            if (how_seen & MONSEEN_NORMAL) {
                Strcat(monbuf, "normal vision");
                how_seen &= ~MONSEEN_NORMAL;
                /* how_seen can't be 0 yet... */
                if (how_seen)
                    Strcat(monbuf, ", ");
            }
            if (how_seen & MONSEEN_SEEINVIS) {
                Strcat(monbuf, "see invisible");
                how_seen &= ~MONSEEN_SEEINVIS;
                if (how_seen)
                    Strcat(monbuf, ", ");
            }
            if (how_seen & MONSEEN_INFRAVIS) {
                Strcat(monbuf, "infravision");
                how_seen &= ~MONSEEN_INFRAVIS;
                if (how_seen)
                    Strcat(monbuf, ", ");
            }
            if (how_seen & MONSEEN_ULTRAVIS) {
                Strcat(monbuf, "ultravision");
                how_seen &= ~MONSEEN_ULTRAVIS;
                if (how_seen)
                    Strcat(monbuf, ", ");
            }
            if (how_seen & MONSEEN_TELEPAT) {
                Strcat(monbuf, "telepathy");
                how_seen &= ~MONSEEN_TELEPAT;
                if (how_seen)
                    Strcat(monbuf, ", ");
            }
            if (how_seen & MONSEEN_XRAYVIS) {
                /* Eyes of the Overworld */
                Strcat(monbuf, "astral vision");
                how_seen &= ~MONSEEN_XRAYVIS;
                if (how_seen)
                    Strcat(monbuf, ", ");
            }
            if (how_seen & MONSEEN_DETECT) {
                Strcat(monbuf, "monster detection");
                how_seen &= ~MONSEEN_DETECT;
                if (how_seen)
                    Strcat(monbuf, ", ");
            }
            if (how_seen & MONSEEN_WARNMON) {
                if (Hallucination) {
                    Strcat(monbuf, "paranoid delusion");
                } else {
                    unsigned long mW = (svc.context.warntype.obj
                                        | svc.context.warntype.polyd),
                                  mh = has_erac(mtmp) ? ERAC(mtmp)->mrace
                                                      : mtmp->data->mhflags;
                    const char *whom =
                        ((mW & MH_HUMAN & mh) ? "human"
                         : (mW & MH_ELF & mh) ? "elf"
                           : (mW & MH_DROW & mh) ? "drow"
                             : (mW & MH_ORC & mh) ? "orc"
                               : (mW & MH_UNDEAD & mh) ? "the undead"
                                 : (mW & MH_GIANT & mh) ? "giant"
                                   : (mW & MH_AASIMAR & mh) ? "aasimar"
                         : (mW & MH_WERE & mh) ? "werecreature"
                           : (mW & MH_DRAGON & mh) ? "dragon"
                             : (mW & MH_OGRE & mh) ? "ogre"
                               : (mW & MH_TROLL & mh) ? "troll"
                                 : (mW & MH_DEMON & mh) ? "demon"
                                   : (mW & MH_ANGEL & mh) ? "angel"
                         : (mW & MH_JABBERWOCK & mh) ? "jabberwock"
                           : (mW & MH_WRAITH & mh) ? "wraith"
                             : pmname(mtmp->data, Mgender(mtmp)));

                    Sprintf(eos(monbuf), "warned of %s", makeplural(whom));
                }
                how_seen &= ~MONSEEN_WARNMON;
                if (how_seen)
                    Strcat(monbuf, ", ");
            }
            /* should have used up all the how_seen bits by now */
            if (how_seen) {
                impossible("lookat: unknown method of seeing monster");
                Sprintf(eos(monbuf), "(%u)", how_seen);
            }
        } /* seen by something other than normal vision */
    } /* monbuf is non-null */
}

/* describe a pool location's contents; might return a static buffer so
   caller should use it or copy it before calling waterbody_name() again
   [5.0: moved here from mkmaze.c] */
const char *
waterbody_name(coordxy x, coordxy y)
{
    static char pooltype[40];
    schar ltyp;
    boolean hallucinate = Hallucination && !program_state.gameover;

    if (!isok(x, y))
        return "drink"; /* should never happen */
    ltyp = SURFACE_AT(x, y);

    if (ltyp == LAVAPOOL) {
        Snprintf(pooltype, sizeof pooltype, "molten %s", hliquid("lava"));
        return pooltype;
    } else if (ltyp == ICE) {
        if (!hallucinate)
            return "ice";
        Snprintf(pooltype, sizeof pooltype, "frozen %s", hliquid("water"));
        return pooltype;
    } else if (ltyp == POOL) {
        Snprintf(pooltype, sizeof pooltype, "pool of %s", hliquid("water"));
        return pooltype;
    } else if (ltyp == PUDDLE) {
        Snprintf(pooltype, sizeof pooltype, "pool of shallow %s",
                 hliquid("water"));
        return pooltype;
    } else if (ltyp == SEWAGE) {
        Snprintf(pooltype, sizeof pooltype, "pool of raw %s",
                 hliquid("sewage"));
        return pooltype;
    } else if (ltyp == MOAT) {
        /* a bit of extra flavor over general moat */
        if (hallucinate) {
            Snprintf(pooltype, sizeof pooltype, "deep %s", hliquid("water"));
            return pooltype;
        } else if (Is_medusa_level(&u.uz)) {
            /* somewhat iffy since ordinary stairs can take you beneath,
               but previous generic "water" was rather anti-climactic */
            return "shallow sea";
        } else if (Is_hella_level(&u.uz)) {
            return "swamp";
        } else if (Role_if(PM_SAMURAI) && Is_qstart(&u.uz)) {
            /* samurai quest home level has two isolated moat spots;
               they sound silly if farlook describes them as such */
            return "pond";
        } else {
            return "moat";
        }
    } else if (IS_WATERWALL(ltyp)) {
        if (Is_waterlevel(&u.uz))
            return "limitless water"; /* even if hallucinating */
        Snprintf(pooltype, sizeof pooltype, "wall of %s", hliquid("water"));
        return pooltype;
    } else if (ltyp == LAVAWALL) {
        Snprintf(pooltype, sizeof pooltype, "wall of %s", hliquid("lava"));
        return pooltype;
    }
    /* default; should be unreachable */
    return "water"; /* don't hallucinate this as some other liquid */
}

char *
ice_descr(coordxy x, coordxy y, char *outbuf)
{
    static const char *const icetyp[] = {
        "solid",    /* 0: not melting */
        "sturdy",   /* 1: more than 1000 turns left */
        "steady",   /* 2: 101..1000 turns left */
        "unsteady", /* 3:  51..100 turns left */
        "thin",     /* 4:  15..50 turns left */
        "slushy",   /* 5:   1..14 turns left; matches Warning on ice */
    };
    /* same formula as is used in distant_name() for objects */
    int r = (u.xray_range > 2) ? u.xray_range : 2,
        neardist = (r * r) * 2 - r; /* same as r*r + r*(r-1) */

    iflags.ice_rating = -1; /* secondary output, for 'mention_decor' */
    if (SURFACE_AT(x, y) != ICE) {
        Sprintf(outbuf, "[ice:%d?]", (int) levl[x][y].typ);
    } else if ((distu(x, y) > neardist
                || (!cansee(x, y) && (!u_at(x, y) || Levitation)))
               && !gd.decor_levitate_override) { /* probe_decor(pickup.c) */
        Strcpy(outbuf, waterbody_name(x, y)); /* "ice" or "frozen <liquid>" */
    } else {
        long time_left = spot_time_left(x, y, MELT_ICE_AWAY);

        /* other, real ice thickness/strength terminology exists but seems
           to be too unfamiliar for nethack's use */
        iflags.ice_rating = !time_left ? 0                /* solid */
                            : (time_left > 1000L) ? 1     /* sturdy */
                              : (time_left > 100L) ? 2    /* steady */
                                : (time_left > 50L) ? 3   /* unsteady */
                                  : (time_left > 14L) ? 4 /* thin */
                                    : 5;                  /* slushy */
        Sprintf(outbuf, "%s %s", icetyp[(int) iflags.ice_rating],
                waterbody_name(x, y));
    }
    return outbuf;
}

/*
 * Return the name of the glyph found at (x,y).
 * If not hallucinating and the glyph is a monster, also monster data.
 */
staticfn struct permonst *
lookat(coordxy x, coordxy y, char *buf, char *monbuf)
{
    struct monst *mtmp = (struct monst *) 0;
    struct permonst *pm = (struct permonst *) 0;
    int glyph;

    buf[0] = monbuf[0] = '\0';
    glyph = glyph_at(x, y);
    if (u_at(x, y) && canspotself()
        && !(iflags.save_uswallow
             && glyph == mon_to_glyph(u.ustuck, rn2_on_display_rng))
        && (!iflags.terrainmode || (iflags.terrainmode & TER_MON) != 0)) {
        /* fill in buf[] */
        (void) self_lookat(buf);

        /* file lookup can't distinguish between "gnomish wizard" monster
           and correspondingly named player character, always picking the
           former; force it to find the general "wizard" entry instead */
        if (Role_if(PM_WIZARD) && Race_if(PM_GNOME) && !Upolyd)
            pm = &mons[PM_WIZARD];

        /* When you see yourself normally, no explanation is appended
           (even if you could also see yourself via other means).
           Sensing self while blind or swallowed is treated as if it
           were by normal vision (cf canseeself()). */
        if ((Invisible || u.uundetected) && !Blind
            && !(u.uswallow || iflags.save_uswallow)) {
            unsigned how = 0;

            if (Infravision || Ultravision)
                how |= 1;
            if (Unblind_telepat)
                how |= 2;
            if (Detect_monsters)
                how |= 4;

            if (how)
                Sprintf(eos(buf), " [seen: %s%s%s%s%s]",
                        (how & 1) ? (Infravision ? "infravision"
                                                 : "ultravision")
                                  : "",
                        /* add comma if telep and infrav */
                        ((how & 3) > 2) ? ", " : "",
                        (how & 2) ? "telepathy" : "",
                        /* add comma if detect and (infrav or telep or both) */
                        ((how & 7) > 4) ? ", " : "",
                        (how & 4) ? "monster detection" : "");
        }
    } else if (u.uswallow) {
        /* when swallowed, we're only called for spots adjacent to hero,
           and blindness doesn't prevent hero from feeling what holds him */
        Sprintf(buf, "interior of %s", mon_nam(u.ustuck));
        pm = u.ustuck->data;
    } else if (glyph_is_monster(glyph)) {
        if ((mtmp = m_at(x, y)) != 0) {
            look_at_monster(buf, monbuf, mtmp, x, y);
            /* an unseen rider is described by the steed it is sitting on */
            if (!canspotmon(mtmp) && has_erid(mtmp)
                && canspotmon(ERID(mtmp)->mon_steed))
                mtmp = ERID(mtmp)->mon_steed;
            pm = mtmp->data;
        } else if (Hallucination) {
            /* 'monster' must actually be a statue */
            Strcpy(buf, rndmonnam((char *) 0));
        }
    } else if (glyph_is_object(glyph)) {
        look_at_object(buf, x, y, glyph); /* fill in buf[] */
    } else if (glyph_is_trap(glyph)) {
        int tnum = glyph_to_trap(glyph);

        trap_description(buf, tnum, x, y);
    } else if (glyph_is_warning(glyph)) {
        int warnindx = glyph_to_warning(glyph);

        Strcpy(buf, def_warnsyms[warnindx].explanation);
    } else if (glyph_is_invisible(glyph)) {
        Strcpy(buf, invisexplain); /* redundant; handled by caller */
    } else if (glyph_is_nothing(glyph)) {
        Strcpy(buf, "dark part of a room");
    } else if (glyph_is_unexplored(glyph)) {
        if (Underwater && !Is_waterlevel(&u.uz)) {
            /* "unknown" == previously mapped but not visible when
               submerged; better terminology appreciated... */
            Strcpy(buf, (next2u(x, y)) ? "land" : "unknown");
        } else {
            Strcpy(buf, "unexplored area");
        }
    } else if (glyph_is_cmap(glyph)) {
        int amsk;
        aligntyp algn;
        short symidx = glyph_to_cmap(glyph);

        switch (symidx) {
        case S_altar:
            amsk = altarmask_at(x, y);
            algn = Amask2align(amsk & AM_MASK);
            Sprintf(buf, "%s%s %saltar",
                    levl[x][y].frac_altar ? "fractured " : "",
                    /* like endgame high priests, endgame high altars
                       are only recognizable when immediately adjacent */
                    (Is_astralevel(&u.uz) && !next2u(x, y)
                     && (amsk & AM_SANCTUM))
                        ? "aligned"
                        : align_str(algn),
                    (amsk & AM_SANCTUM) ? "high " : "");
            break;
        case S_ndoor:
            if (is_drawbridge_wall(x, y) >= 0)
                Strcpy(buf, "open drawbridge portcullis");
            else if ((levl[x][y].doormask & ~D_TRAPPED) == D_BROKEN)
                Strcpy(buf, "broken door");
            else
                Strcpy(buf, "doorway");
            break;
        case S_vodoor:
        case S_hodoor:
        case S_vcdoor:
        case S_hcdoor: {
            int dmat = door_material(&levl[x][y]);

            /* name the material for non-wood doors, e.g. "closed iron
               door"; wood keeps the plain defsym wording */
            if (dmat != WOOD)
                Sprintf(buf, "%s %s door",
                        (levl[x][y].doormask & D_ISOPEN) ? "open" : "closed",
                        materialnm[dmat]);
            else
                Strcpy(buf, defsyms[glyph_to_cmap(glyph)].explanation);
            break;
        }
        case S_cloud:
            Strcpy(buf,
                   Is_airlevel(&u.uz) ? "cloudy area" : "fog/vapor cloud");
            break;
        case S_magic_chest:
            if (gm.mchest) {
                /* show the shared chest's lock status */
                char *chestnam = doname(gm.mchest);

                Strcpy(buf, chestnam);
                maybereleaseobuf(chestnam);
            } else {
                Strcpy(buf, "magic chest");
            }
            break;
        case S_pool:
        case S_water: /* was Plane of Water, now that or "wall of water" */
        case S_lava:
        case S_lavawall:
        case S_ice: /* for hallucination; otherwise defsyms[] would be fine */
            Strcpy(buf, waterbody_name(x, y));
            break;
        case S_engroom:
        case S_engrcorr:
            Strcpy(buf, "engraving");
            break;
        case S_stone:
            if (!levl[x][y].seenv) {
                Strcpy(buf, "unexplored");
                break;
            } else if (Underwater && !Is_waterlevel(&u.uz)) {
                /* "unknown" == previously mapped but not visible when
                   submerged; better terminology appreciated... */
                Strcpy(buf, (next2u(x, y)) ? "land" : "unknown");
                break;
            } else if (levl[x][y].typ == STONE || levl[x][y].typ == SCORR) {
                Strcpy(buf, "stone");
                break;
            }
            FALLTHROUGH;
            /*FALLTHRU*/
        default:
            Strcpy(buf, defsyms[symidx].explanation);
            break;
        }
    } else { /* not mon, obj, trap, or cmap */
        Strcpy(buf, "unexplored area");
    }
    return (pm && !Hallucination) ? pm : (struct permonst *) 0;
}

staticfn char *
hallucinatory_armor(char *buf)
{
#define HARMOR_FMT_HIS_HIS 0
#define HARMOR_FMT_HIS 4
    static const char *harmors[] = {
        "%s heart on %s sleeve",
        /* HARMOR_FMT_HIS_HIS */
        "out %s welcome",
        "%s birthday suit",
        "%s church clothes",
        "%s sunglasses at night",
        /* HARMOR_FMT_HIS */
        "a fursuit",
        "a rented tux",
        "cosplay",
        "a fig leaf",
        "nothing but a smile",
        "a wool coat",
        "fun socks",
        "expensive sneakers",
        "heels",
        "a little black dress",
        "some stylin' threads",
        "a smug look",
        "footie pajamas",
        "hand-me-downs",
        "a sundress",
        "a ballgown",
        "a towel",
        "a trucker hat",
        "a bald cap",
        "all black everything",
        "the emperor's new clothes",
        "rose-colored glasses",
        "blue suede shoes",
        "a raspberry beret",
        "flip flops",
        "bejeweled leather battle shorts",
        "an itsy bitsy teenie weenie yellow polka dot bikini",
        "the pants in the relationship",
        "a lei",
        "a ten gallon hat",
        "a tutu",
        "an ushanka",
        "MOPP level 4 gear",
    };

    /* the pronoun entries above, split so the format stays a literal */
    static const struct {
        const char *pre, *post;
    } harmor_his[] = {
        { "out ", " welcome" },
        { "", " birthday suit" },
        { "", " church clothes" },
        { "", " sunglasses at night" },
    };
    int harmor_idx = rn2_on_display_rng(SIZE(harmors));

    if (harmor_idx <= HARMOR_FMT_HIS_HIS) {
        const char *his = genders[rn2_on_display_rng(3)].his;

        Sprintf(buf, "%s heart on %s sleeve", his, his);
    } else if (harmor_idx <= HARMOR_FMT_HIS) {
        int hidx = harmor_idx - HARMOR_FMT_HIS_HIS - 1;

        Sprintf(buf, "%s%s%s", harmor_his[hidx].pre,
                genders[rn2_on_display_rng(3)].his, harmor_his[hidx].post);
    } else {
        Strcpy(buf, harmors[harmor_idx]);
    }

    return buf;
}

/* display name for an AT_ or AD_ value; the order of the cases follows
   monattk.h, and any value without a name gets a null pointer so the
   caller can complain instead of reading past a table */
staticfn const char *
attacktype_name(int aatyp)
{
    switch (aatyp) {
    case AT_NONE:
        return "passive";
    case AT_CLAW:
        return "claw";
    case AT_BITE:
        return "bite";
    case AT_KICK:
        return "kick";
    case AT_BUTT:
        return "butt";
    case AT_TUCH:
        return "touch";
    case AT_STNG:
        return "sting";
    case AT_HUGS:
        return "bearhug";
    case AT_SPIT:
        return "spit";
    case AT_ENGL:
        return "engulf";
    case AT_BREA:
        return "breathe";
    case AT_EXPL:
        return "explode";
    case AT_BOOM:
        return "explode on death";
    case AT_GAZE:
        return "gaze";
    case AT_TENT:
        return "tentacle";
    case AT_SCRE:
        return "scream";
    case AT_WEAP:
        return "weapon";
    case AT_MAGC:
        return "spellcast";
    default:
        break;
    }
    return (const char *) 0;
}

staticfn const char *
damagetype_name(int adtyp)
{
    switch (adtyp) {
    case AD_PHYS:
        return "physical";
    case AD_MAGM:
        return "magic missile";
    case AD_FIRE:
        return "fire";
    case AD_COLD:
        return "cold";
    case AD_SLEE:
        return "sleep";
    case AD_DISN:
        return "disintegration";
    case AD_ELEC:
        return "shock";
    case AD_DRST:
        return "strength poison";
    case AD_ACID:
        return "acid";
    case AD_BLND:
        return "blind";
    case AD_STUN:
        return "stun";
    case AD_SLOW:
        return "slow";
    case AD_PLYS:
        return "paralyze";
    case AD_DRLI:
        return "level drain";
    case AD_DREN:
        return "energy drain";
    case AD_LEGS:
        return "wound leg";
    case AD_STON:
        return "petrify";
    case AD_STCK:
        return "sticky";
    case AD_SGLD:
        return "steal gold";
    case AD_SITM:
        return "steal item";
    case AD_SEDU:
        return "charm";
    case AD_TLPT:
        return "teleport";
    case AD_RUST:
        return "rust";
    case AD_CONF:
        return "confuse";
    case AD_DGST:
        return "digest";
    case AD_HEAL:
        return "heal";
    case AD_WRAP:
        return "drown";
    case AD_WERE:
        return "lycanthropy";
    case AD_DRDX:
        return "dexterity poison";
    case AD_DRCO:
        return "constitution poison";
    case AD_DRIN:
        return "eat brains";
    case AD_DISE:
        return "disease";
    case AD_DCAY:
        return "decay";
    case AD_SSEX:
        return "seduce";
    case AD_HALU:
        return "hallucination";
    case AD_DETH:
        return "Death special";
    case AD_PEST:
        return "Pestilence special";
    case AD_FAMN:
        return "Famine special";
    case AD_SLIM:
        return "slime";
    case AD_ENCH:
        return "disenchant";
    case AD_CORR:
        return "corrode";
    case AD_POLY:
        return "polymorph";
    case AD_WATR:
        return "water";
    case AD_CNCL:
        return "cancel";
    case AD_BHED:
        return "behead";
    case AD_LUCK:
        return "affects luck";
    case AD_PSYC:
        return "psionic";
    case AD_LOUD:
        return "sonic";
    case AD_CLOB:
        return "knock-back";
    case AD_WTHR:
        return "withering";
    case AD_PITS:
        return "create pit";
    case AD_WEBS:
        return "web";
    case AD_FUSE:
        return "fire and cold";
    case AD_GOLD:
        return "transmute to gold";
    case AD_CLRC:
        return "clerical";
    case AD_SPEL:
        return "arcane";
    case AD_RBRE:
        return "random breath";
    case AD_SAMU:
        return "steal Amulet";
    case AD_CURS:
        return "steal intrinsic";
    default:
        break;
    }
    return (const char *) 0;
}

/* Add some information to an encyclopedia window which is printing information
 * about a monster. */
staticfn void
add_mon_info(winid datawin, struct permonst *pm)
{
    char buf[BUFSZ];
    char buf2[BUFSZ];
    const char *atnam, *adnam;
    int i, gen = pm->geno;
    int freq = (gen & G_FREQ);
    int pct = max(5, (int) (pm->cwt / 90));
    int mon_align = (pm->maligntyp == -128) ? A_NONE : sgn(pm->maligntyp);
    boolean uniq = !!(gen & G_UNIQ);
    boolean hell = !!(gen & G_HELL);
    boolean nohell = !!(gen & G_NOHELL);
    boolean nogen = !!(gen & G_NOGEN);
    boolean iceq = is_iceq_only(pm);
    int mndx = monsndx(pm);
    unsigned long mflag2 = pm->mflags2;
    unsigned int mflag3 = pm->mflags3;
    unsigned int mflag4 = pm->mflags4;

#define ADDRESIST(condition, str) \
    if (condition) {              \
        if (*buf)                 \
            Strcat(buf, ", ");    \
        Strcat(buf, str);         \
    }
#define ADDMR(field, res, str)    \
    if (field & (res)) {          \
        if (*buf)                 \
            Strcat(buf, ", ");    \
        Strcat(buf, str);         \
    }
#define APPENDC(cond, str)        \
    if (cond) {                   \
        if (*buf)                 \
            Strcat(buf, ", ");    \
        Strcat(buf, str);         \
    }
#define ADDPCTRES(cond, amt, str)    \
    if (cond) {                      \
        if (*buf)                    \
            Strcat(buf, ", ");       \
        Sprintf(eos(buf), "%d%% %s", \
                amt, str);           \
    }

#define MONPUTSTR(str) putstr(datawin, ATR_NONE, str)

    /* differentiate the two forms of werecreatures */
    Strcpy(buf2, "");
    if (is_were(pm) && pm != &mons[PM_RAT_KING])
        Sprintf(buf2, " (%s form)",
                (pm->mlet == S_HUMAN) ? "human"
                : is_demon(pm) ? "demon" : "animal");

    Snprintf(buf, sizeof buf, "Monster lookup for \"%s\"%s:",
             pm->pmnames[NEUTRAL], buf2);
    putstr(datawin, ATR_BOLD, buf);
    MONPUTSTR("");

    /* Misc */
    Sprintf(buf, "Difficulty %d, speed %d, base level %d, base AC %d.",
            pm->difficulty, pm->mmove, pm->mlevel, pm->ac);
    MONPUTSTR(buf);
    Sprintf(buf, "Magic saving throw %d, weight %u, alignment: %s.",
            pm->mr, pm->cwt,
            (mon_align == A_LAWFUL) ? "lawful"
              : (mon_align == A_NEUTRAL) ? "neutral"
                : (mon_align == A_CHAOTIC) ? "chaotic" : "unaligned (evil)");
    MONPUTSTR(buf);

    /* Generation */
    if (uniq)
        Strcpy(buf, "Unique.");
    else if (freq == 0)
        Strcpy(buf, "Not randomly generated.");
    else
        Sprintf(buf, "Normally %s%s, %s.",
                hell ? "only appears in Gehennom" :
                nohell ? "only appears outside Gehennom" :
                nogen ? "only appears specially" :
                iceq ? "only appears in the Ice Queen's realm" :
                "appears in any branch",
                (gen & G_SGROUP) ? " in groups" :
                (gen & G_LGROUP) ? " in large groups" : "",
                freq >= 5 ? "very common" :
                freq == 4 ? "common" :
                freq == 3 ? "slightly rare" :
                freq == 2 ? "rare" : "very rare");
    MONPUTSTR(buf);

    /* Resistances */
    buf[0] = '\0';
    ADDRESIST(pm_resistance(pm, MR_FIRE), "fire");
    ADDRESIST(pm_resistance(pm, MR_COLD), "cold");
    ADDRESIST(pm_resistance(pm, MR_SLEEP), "sleep");
    ADDRESIST(pm_resistance(pm, MR_DISINT), "disintegration");
    ADDRESIST(pm_resistance(pm, MR_ELEC), "shock");
    ADDRESIST(pm_resistance(pm, MR_POISON), "poison");
    ADDRESIST(pm_resistance(pm, MR_ACID), "acid");
    ADDRESIST(pm_resistance(pm, MR_STONE), "petrification");
    ADDRESIST(pm_resistance(pm, MR_PSYCHIC), "psionic attacks");
    ADDRESIST(resists_drain(pm), "life-drain");
    ADDRESIST(ptr_resists_sick(pm), "sickness");
    ADDRESIST(resists_mgc(pm), "magic");
    ADDRESIST(resists_stun(pm), "stun");
    ADDRESIST(resists_slow(pm), "slow");
    ADDRESIST(immune_death_magic(pm), "death magic");
    if (*buf) {
        Snprintf(buf2, sizeof buf2, "Resists %s.", buf);
        MONPUTSTR(buf2);
    } else {
        MONPUTSTR("Has no resistances.");
    }

    /* Corpse conveyances */
    buf[0] = '\0';
    ADDPCTRES(intrinsic_possible(FIRE_RES, pm), pct, "fire");
    ADDPCTRES(intrinsic_possible(COLD_RES, pm), pct, "cold");
    ADDPCTRES(intrinsic_possible(SHOCK_RES, pm), pct, "shock");
    ADDPCTRES(intrinsic_possible(SLEEP_RES, pm), pct, "sleep");
    ADDPCTRES(intrinsic_possible(POISON_RES, pm), pct, "poison");
    ADDPCTRES(intrinsic_possible(DISINT_RES, pm), pct, "disintegration");
    /* acid, stone, and psionic resistance aren't currently conveyable */
    if (*buf)
        Strcat(buf, " resistance");
    APPENDC(intrinsic_possible(TELEPORT, pm), "teleportation");
    APPENDC(intrinsic_possible(TELEPORT_CONTROL, pm), "teleport control");
    APPENDC(intrinsic_possible(TELEPAT, pm), "telepathy");
    /* There are a bunch of things that happen in cpostfx (levels for wraiths,
     * stunning for bats...) but only count the ones that actually behave like
     * permanent intrinsic gains.
     * If you find yourself listing multiple things here for the same effect,
     * that may indicate the property should be added to psuedo_intrinsics. */
    APPENDC(pm == &mons[PM_QUANTUM_MECHANIC], "speed or slowness");
    APPENDC(pm == &mons[PM_MIND_FLAYER] || pm == &mons[PM_MASTER_MIND_FLAYER],
            "intelligence");
    if (is_were(pm)) {
        /* Weres need a bit of special handling, since 1) you always get
         * lycanthropy so "may convey" could imply the player might not contract
         * it; 2) the animal forms are flagged as G_NOCORPSE, but still have a
         * meaningless listed corpse nutrition value which shouldn't print. */
        if (pm->mlet == S_HUMAN) {
            Sprintf(buf2, "Provides %d nutrition when eaten.", pm->cnutrit);
            MONPUTSTR(buf2);
        }
        MONPUTSTR("Corpse conveys lycanthropy.");
    } else if (pm->mlet == S_PUDDING) {
        if (*buf) {
            Snprintf(buf2, sizeof buf2, "May drop globs that convey %s.", buf);
            MONPUTSTR(buf2);
        } else {
            MONPUTSTR("May drop globs.");
        }
    } else if (!(gen & G_NOCORPSE)) {
        Sprintf(buf2, "Provides %d nutrition when eaten.", pm->cnutrit);
        MONPUTSTR(buf2);
        if (*buf) {
            Snprintf(buf2, sizeof buf2, "Corpse conveys %s.", buf);
            MONPUTSTR(buf2);
        } else
            MONPUTSTR("Corpse conveys no intrinsics.");
    } else
        MONPUTSTR("Leaves no corpse.");

    /* Flag descriptions */
    buf[0] = '\0';
    APPENDC(is_male(pm), "male");
    APPENDC(is_female(pm), "female");
    APPENDC(is_neuter(pm), "genderless");
    APPENDC(pm->msize == MZ_TINY, "tiny");
    APPENDC(pm->msize == MZ_SMALL, "small");
    APPENDC(pm->msize == MZ_LARGE, "large");
    APPENDC(pm->msize == MZ_HUGE, "huge");
    APPENDC(pm->msize == MZ_GIGANTIC, "gigantic");
    if (!(*buf)) {
        /* for nonstandard sizes */
        if (verysmall(pm)) {
            APPENDC(TRUE, "small");
        } else if (bigmonst(pm)) {
            APPENDC(TRUE, "big");
        }
    }
    APPENDC(humanoid(pm), "humanoid");
    APPENDC(is_animal(pm), "animal-bodied");
    APPENDC(slithy(pm), "serpentine");

    /* inherent characteristics: "Monster is X." */
    APPENDC(!(gen & G_GENO), "ungenocideable");
    APPENDC(breathless(pm), "breathless");
    if (!breathless(pm))
        APPENDC(amphibious(pm), "amphibious");
    APPENDC(amorphous(pm), "amorphous");
    APPENDC(noncorporeal(pm), "incorporeal");
    if (!noncorporeal(pm))
        APPENDC(unsolid(pm), "unsolid");
    APPENDC(acidic(pm), "acidic");
    APPENDC(poisonous(pm), "poisonous");
    APPENDC(regenerates(pm), "regenerating");
    APPENDC(is_floater(pm), "floating");
    ADDRESIST(pm_resistance(pm, MR2_LEVITATE), "floating");
    APPENDC(pm_invisible(pm), "invisible");
    APPENDC(is_undead(pm), "undead");
    if (!is_undead(pm))
        APPENDC(nonliving(pm), "nonliving");
    APPENDC(mindless(pm), "mindless");
    APPENDC(!haseyes(pm), "eyeless");
    APPENDC(nolimbs(pm), "limbless");
    if (!nolimbs(pm))
        APPENDC(nohands(pm), "handless");
    APPENDC(!has_head(pm), "headless");
    APPENDC(telepathic(pm), "telepathic");
    ADDRESIST(pm_resistance(pm, MR2_TELEPATHY), "telepathic");
    APPENDC(is_displaced(pm), "displaced");
    ADDRESIST(pm_resistance(pm, MR2_DISPLACED), "displaced");
    APPENDC(strongmonst(pm), "strong");
    APPENDC(is_skittish(pm), "skittish");
    APPENDC(is_accurate(pm), "accurate");
    APPENDC(is_stationary(pm), "stationary");
    APPENDC(infravisible(pm), "infravisible");
    APPENDC(carnivorous(pm), "carnivorous");
    APPENDC(herbivorous(pm), "herbivorous");
    APPENDC(metallivorous(pm), "metallivorous");
    APPENDC(inediate(pm), "inediate");
    APPENDC(is_covetous(pm), "covetous");
    APPENDC(always_hostile(pm), "always hostile");
    APPENDC(always_peaceful(pm), "always peaceful");
    APPENDC(extra_nasty(pm), "extra-nasty");
    APPENDC(is_shapeshifter(pm), "a shapeshifter");
    APPENDC(is_lord(pm), "nobility among its kind");
    APPENDC(is_prince(pm), "royalty among its kind");
    APPENDC(is_minion(pm), "a minion of a deity");
    APPENDC(is_mercenary(pm), "a mercenary");
    APPENDC(hates_material(pm, IRON), "harmed by iron")
    APPENDC(hates_material(pm, MITHRIL), "harmed by mithril")
    APPENDC(hates_material(pm, SILVER), "harmed by silver")
    APPENDC((mflag4 & M4_VULNERABLE_FIRE) != 0, "vulnerable to fire");
    APPENDC((mflag4 & M4_VULNERABLE_COLD) != 0, "vulnerable to cold");
    APPENDC((mflag4 & M4_VULNERABLE_ELEC) != 0, "vulnerable to electricity");
    APPENDC((mflag4 & M4_VULNERABLE_ACID) != 0, "vulnerable to acid");
    if (*buf) {
        Snprintf(buf2, sizeof buf2, "Is %s.", buf);
        MONPUTSTR(buf2);
        buf[0] = '\0';
    }

    /* "Monster wants X." */
    APPENDC((mflag3 & M3_WANTSAMUL) != 0, "the Amulet of Yendor");
    APPENDC((mflag3 & M3_WANTSBELL) != 0, "the Bell of Opening");
    APPENDC((mflag3 & M3_WANTSBOOK) != 0, "the Book of the Dead");
    APPENDC((mflag3 & M3_WANTSCAND) != 0, "the Candelabrum");
    APPENDC((mflag3 & M3_WANTSARTI) != 0, "quest artifacts");
    if (*buf) {
        Snprintf(buf2, sizeof buf2, "Wants %s.", buf);
        MONPUTSTR(buf2);
        buf[0] = '\0';
    }

    /* "Monster collects X." */
    APPENDC(likes_gold(pm), "gold");
    APPENDC(likes_gems(pm), "gems");
    APPENDC(likes_objs(pm), "weapons and food");
    APPENDC(likes_magic(pm), "magic items");
    if (*buf) {
        Snprintf(buf2, sizeof buf2, "Collects %s.", buf);
        MONPUTSTR(buf2);
        buf[0] = '\0';
    }

    /* inherent abilities: "Monster can X." */
    APPENDC(perceives(pm), "see invisible");
    APPENDC(hides_under(pm), "hide under objects");
    if (!hides_under(pm))
        APPENDC(is_hider(pm), "hide");
    APPENDC(is_swimmer(pm), "swim");
    if (!is_floater(pm))
        APPENDC(is_flyer(pm), "fly");
    APPENDC(passes_walls(pm), "phase through walls");
    APPENDC(can_teleport(pm), "teleport");
    APPENDC(is_clinger(pm), "cling to the ceiling");
    APPENDC(is_jumper(pm), "jump");
    ADDRESIST(pm_resistance(pm, MR2_JUMPING), "jump");
    ADDRESIST(pm_resistance(pm, MR2_WATERWALK), "walk on water");
    APPENDC(lays_eggs(pm), "lay eggs");
    APPENDC(webmaker(pm), "spin webs");
    APPENDC(needspick(pm), "mine");
    APPENDC(throws_rocks(pm), "throw boulders");
    APPENDC(is_displacer(pm), "shove other monsters out of its way");
    APPENDC(is_berserker(pm), "go berserk");
    APPENDC(is_support(pm), "support allies")
    APPENDC(can_flollop(pm), "flollop");
    APPENDC(is_reviver(pm) || is_zombie(pm), "revive");
    if (!needspick(pm))
        APPENDC(tunnels(pm), "dig");
    if (*buf) {
        Snprintf(buf2, sizeof buf2, "Can %s.", buf);
        MONPUTSTR(buf2);
        buf[0] = '\0';
    }

    /* "Monster can't X." */
    APPENDC(non_tameable(pm), "be tamed");
    APPENDC(no_geno_vecna(pm), "be genocided until its leader is destroyed");
    APPENDC(no_geno_vlad(pm), "be genocided until its leader is destroyed");
    APPENDC(no_geno_talgath(pm), "be genocided until its leader is killed");
    APPENDC(is_defeated(pm), "be killed");
    APPENDC(notake(pm), "pick up items");
    APPENDC(hates_light(pm), "stand the light");
    if (*buf) {
        Snprintf(buf2, sizeof buf2, "Can't %s.", buf);
        MONPUTSTR(buf2);
        buf[0] = '\0';
    }

    /* Full-line remarks */
    if (touch_petrifies(pm))
        MONPUTSTR("Petrifies by touch.");
    if (infravision(pm))
        MONPUTSTR("Has infravision.");
    if (ultravision(pm))
        MONPUTSTR("Has ultravision.");
    if (thick_skinned(pm))
        MONPUTSTR("Has a thick hide.");
    if (control_teleport(pm))
        MONPUTSTR("Has teleport control.");
    if (is_domestic(pm) && !non_tameable(pm))
        MONPUTSTR("Can be tamed by feeding.");
    if (pm == &mons[PM_GELATINOUS_CUBE])
        MONPUTSTR("Eats objects off the floor.");
    if (pm == &mons[PM_CREEPING_MOUND])
        MONPUTSTR("Eats food off the floor.");
    if (pm == &mons[PM_HONEY_BADGER])
        MONPUTSTR("Eats royal jelly off the floor.");
    if (pm == &mons[PM_GOLLUM])
        MONPUTSTR("Eats fish, goblin, and bat corpses off the floor.");
    if (is_wanderer(pm))
        MONPUTSTR("Wanders about randomly.");
    if ((mflag2 & M2_STALK) != 0L)
        MONPUTSTR("Follows you to other levels.");
    if ((mflag3 & M3_WAITFORU) != 0)
        MONPUTSTR("Waits for you to arrive.");
    if ((mflag3 & M3_CLOSE) != 0)
        MONPUTSTR("Waits for you to get close.");
    if (your_race(pm))
        MONPUTSTR("Is the same race as you.");
    if (!(gen & G_NOCORPSE)) {
        if (vegan(pm))
            MONPUTSTR("May be eaten by vegans.");
        else if (vegetarian(pm))
            MONPUTSTR("May be eaten by vegetarians.");
        else if (has_blood(pm))
            MONPUTSTR("May be fed upon by vampires.");
    }
    if (emits_light(pm)) {
        if (pm == &mons[PM_SHADOW_DRAGON]
            || pm == &mons[PM_BABY_SHADOW_DRAGON])
            MONPUTSTR("Emits darkness.");
        else
            MONPUTSTR("Emits light.");
    }
    if (all_druid_forms(mndx)) {
        Sprintf(buf, "Is a druid wildshape form (experience level %d).",
                druid_form_A(mndx) ? 3
                  : druid_form_B(mndx) ? 8
                    : druid_form_C(mndx) ? 14 : 20);
        MONPUTSTR(buf);
    }
    if (all_vampire_forms(mndx))
        MONPUTSTR("Is a vampire shapechange form.");
    Sprintf(buf, "Is %sa valid polymorph form.",
            polyok(pm) ? "" : "not ");
    MONPUTSTR(buf);

    /* Attacks */
    buf[0] = buf2[0] = '\0';
    for (i = 0; i < NATTK; i++) {
        char dicebuf[20]; /* should be a safe limit */
        struct attack *attk = &(pm->mattk[i]);
        if (attk->damn) {
            Sprintf(dicebuf, "%dd%d", attk->damn, attk->damd);
        } else if (attk->damd) {
            Sprintf(dicebuf, "(level + 1)d%d", attk->damd);
        } else {
            if (!attk->aatyp && !attk->adtyp) {
                /* no attack in this slot */
                continue;
            } else {
                /* real attack, but 0d0 damage */
                dicebuf[0] = '\0';
            }
        }
        atnam = attacktype_name(attk->aatyp);
        adnam = damagetype_name(attk->adtyp);
        if (!atnam) {
            impossible("add_mon_info: unknown attack type %d", attk->aatyp);
        } else if (!adnam) {
            impossible("add_mon_info: unknown damage type %d", attk->adtyp);
        /* hack to display gelatinous cubes' (and potentially shambling
           horrors') suffocation attack correctly---swimming won't save you! */
        } else if (attk->aatyp == AT_ENGL && attk->adtyp == AD_WRAP
                   && !(pm == &mons[PM_SEA_DRAGON]
                        || pm == &mons[PM_WATER_ELEMENTAL])) {
            Sprintf(buf2, "%s%s%s %s", dicebuf, ((*dicebuf) ? " " : ""),
                    atnam, "suffocate");
            APPENDC(TRUE, buf2);
        } else {
            Sprintf(buf2, "%s%s%s %s", dicebuf, ((*dicebuf) ? " " : ""),
                    atnam, adnam);
            APPENDC(TRUE, buf2);
        }
    }
    if (*buf) {
        Snprintf(buf2, sizeof buf2, "Attacks: %s", buf);
        MONPUTSTR(buf2);
    } else
        MONPUTSTR("Has no attacks.");
}
#undef ADDRESIST
#undef ADDMR
#undef ADDPCTRES
#undef APPENDC
#undef MONPUTSTR

/* materialnm[] uses adjectival forms; two entries differ as nouns */
staticfn const char *
material_noun(int mat)
{
    if (mat == WOOD)
        return "wood";
    if (mat == VEGGY)
        return "vegetable matter";
    return materialnm[mat];
}

/* Add some information to an encyclopedia window which is printing information
 * about an object. */
staticfn void
add_obj_info(winid datawin, short otyp)
{
    struct objclass oc = objects[otyp];
    char olet = oc.oc_class;
    char buf[BUFSZ];
    char buf2[BUFSZ];
    boolean weptool = (olet == TOOL_CLASS && oc.oc_skill != P_NONE);
    boolean gemammo = (olet == GEM_CLASS
                       && (otyp == FLINT || otyp == SLING_BULLET
                           || otyp == ROCK));
    const char *dir = (oc.oc_dir == NODIR ? "Non-directional"
                                          : (oc.oc_dir == IMMEDIATE ? "Beam"
                                                                    : "Ray"));
    const struct forge_recipe *recipe;
    boolean has_recipes;
    const struct potion_alchemy *precipe;
    boolean has_precipes;
    const struct trap_recipe *trecipe;
    boolean has_trecipes;
    struct obj dummy;
    int mat, j, totprob, pmil;

#define OBJPUTSTR(str) putstr(datawin, ATR_NONE, str)
#define ADDCLASSPROP(cond, str)          \
    if (cond) {                          \
        if (*buf) { Strcat(buf, ", "); } \
        Strcat(buf, str);                \
    }

    Sprintf(buf, "Object lookup for \"%s\":", safe_typename(otyp));
    putstr(datawin, ATR_BOLD, buf);
    OBJPUTSTR("");

    if (olet == WEAPON_CLASS || weptool || gemammo) {
        const int skill = oc.oc_skill;
        const char *dmgtyp = "blunt";
        const char *sdambon = "";
        const char *ldambon = "";

        if (skill >= 0) {
            Sprintf(buf, "%s-handed weapon%s using the %s skill.",
                    (oc.oc_bimanual ? "Two" : "Single"),
                    (weptool ? "-tool" : ""),
                    skill_name(skill));
        } else if (skill <= -P_BOW && oc.oc_skill >= -P_CROSSBOW) {
            /* Minor assumption: the skill name will be the same as the launcher
             * itself. Currently this is only bow and crossbow. */
            Sprintf(buf, "Ammunition meant to be fired from a %s.",
                    skill_name(-skill));
        } else {
            Sprintf(buf, "Thrown missile using the %s skill.",
                    skill_name(-skill));
        }
        OBJPUTSTR(buf);

        if (oc.oc_dir & PIERCE) {
            dmgtyp = "piercing";
            if (oc.oc_dir & SLASH) {
                dmgtyp = "piercing/slashing";
            }
        } else if (oc.oc_dir & SLASH) {
            dmgtyp = "slashing";
        }
        Sprintf(buf, "Deals %s damage.", dmgtyp);
        OBJPUTSTR(buf);

        /* Ugh. Can we just get rid of dmgval() and put its damage bonuses into
         * the object class? */
        switch (otyp) {
        case IRON_CHAIN:
        case CROSSBOW_BOLT:
        case DARK_ELVEN_CROSSBOW_BOLT:
        case MACE:
        case DARK_ELVEN_MACE:
        case HEAVY_MACE:
        case DARK_ELVEN_HEAVY_MACE:
        case ROD:
        case WAR_HAMMER:
        case HEAVY_WAR_HAMMER:
        case FLAIL:
        case TRIPLE_HEADED_FLAIL:
        case SPETUM:
        case TRIDENT:
            sdambon = " + 1";
            break;
        case BATTLE_AXE:
        case BARDICHE:
        case BILL_GUISARME:
        case GUISARME:
        case LUCERN_HAMMER:
        case MORNING_STAR:
        case ORCISH_MORNING_STAR:
        case RANSEUR:
        case BROADSWORD:
        case ELVEN_BROADSWORD:
        case DARK_ELVEN_BROADSWORD:
        case RUNESWORD:
        case VOULGE:
            sdambon = " + 1d4";
            break;
        }
        /* and again, because /large/ damage is entirely separate. Bleah. */
        switch (otyp) {
        case CROSSBOW_BOLT:
        case DARK_ELVEN_CROSSBOW_BOLT:
        case MORNING_STAR:
        case ORCISH_MORNING_STAR:
        case PARTISAN:
        case RUNESWORD:
        case ELVEN_BROADSWORD:
        case DARK_ELVEN_BROADSWORD:
        case BROADSWORD:
            ldambon = " + 1";
            break;
        case FLAIL:
        case RANSEUR:
        case VOULGE:
            ldambon = " + 1d4";
            break;
        case HALBERD:
        case SPETUM:
            ldambon = " + 1d6";
            break;
        case BATTLE_AXE:
        case BARDICHE:
        case TRIDENT:
            ldambon = " + 2d4";
            break;
        case TSURUGI:
        case DWARVISH_MATTOCK:
        case TWO_HANDED_SWORD:
            ldambon = " + 2d6";
            break;
        case TRIPLE_HEADED_FLAIL:
            ldambon = " + 3d6";
            break;
        }
        Sprintf(buf,
               "Damage: 1d%d%s versus small and 1d%d%s versus large monsters.",
                oc.oc_wsdam, sdambon, oc.oc_wldam, ldambon);
        OBJPUTSTR(buf);
        Sprintf(buf, "Has a %s%d %s to hit.", (oc.oc_hitbon >= 0 ? "+" : ""),
                oc.oc_hitbon, (oc.oc_hitbon >= 0 ? "bonus" : "penalty"));
        OBJPUTSTR(buf);
        if (skill >= P_BOW && skill <= P_CROSSBOW) {
            Sprintf(buf, "Fires %s.",
                    (skill == P_BOW) ? "arrows"
                      : (skill == P_CROSSBOW) ? "crossbow bolts"
                        : "sling bullets, stones, and gems");
            OBJPUTSTR(buf);
        }
        if (olet == WEAPON_CLASS
            && !(skill >= P_BOW && skill <= P_CROSSBOW)
            && oc.oc_dir != WHACK)
            OBJPUTSTR("Can be coated with poison.");
        if (olet == WEAPON_CLASS
            && skill >= -P_SHURIKEN && skill <= -P_BOW)
            OBJPUTSTR("Normally generated in stacks.");
    }
    if (olet == ARMOR_CLASS) {
        /* Indexes here correspond to ARM_SHIELD, etc; not the W_* masks.
         * Expects ARM_SUIT = 0, all the way up to ARM_SHIRT = 6. */
        const char *armorslots[] = {
            "torso", "shield", "helm", "gloves", "boots", "cloak", "shirt"
        };
        Sprintf(buf, "%s, worn in the %s slot.",
                (oc.oc_bulky ? "Bulky armor" : "Armor"),
                armorslots[oc.oc_armcat]);

        OBJPUTSTR(buf);
        Sprintf(buf, "Base AC %d, magic cancellation %d.",
                oc.a_ac, oc.a_can);
        OBJPUTSTR(buf);
        Sprintf(buf, "Takes %d turn%s to put on or remove.",
                oc.oc_delay, (oc.oc_delay == 1 ? "" : "s"));
        OBJPUTSTR(buf);
    }
    if (olet == FOOD_CLASS) {
        if (otyp == TIN || otyp == CORPSE) {
            OBJPUTSTR("Comestible providing varied nutrition.");
            OBJPUTSTR("Takes various amounts of turns to eat.");
            OBJPUTSTR("May or may not be vegetarian.");
        } else {
            Sprintf(buf, "Comestible providing %d nutrition.", oc.oc_nutrition);
            OBJPUTSTR(buf);
            Sprintf(buf, "Takes %d turn%s to eat.", oc.oc_delay,
                    (oc.oc_delay == 1 ? "" : "s"));
            OBJPUTSTR(buf);
            /* TODO: put special-case VEGGY foods in a list which can be
             * referenced by doeat(), so there's no second source for this. */
            if (oc.oc_material == FLESH && otyp != EGG) {
                OBJPUTSTR("Is not vegetarian.");
            } else {
                /* is either VEGGY food or egg */
                switch (otyp) {
                case PANCAKE:
                case FORTUNE_COOKIE:
                case EGG:
                case CREAM_PIE:
                case CANDY_BAR:
                case LUMP_OF_ROYAL_JELLY:
                    OBJPUTSTR("Is vegetarian but not vegan.");
                    break;
                default:
                    OBJPUTSTR("Is vegan.");
                }
            }
        }
    }
    if (olet == POTION_CLASS) {
        /* nothing special */
        OBJPUTSTR("Potion.");
    }
    if (olet == SCROLL_CLASS) {
        /* nothing special (ink is covered below) */
        OBJPUTSTR("Scroll.");
    }
    if (olet == SPBOOK_CLASS) {
        if (otyp == SPE_BLANK_PAPER) {
            OBJPUTSTR("Spellbook.");
        } else if (otyp == SPE_NOVEL || otyp == SPE_BOOK_OF_THE_DEAD) {
            OBJPUTSTR("Book.");
        } else {
            Sprintf(buf, "Level %d spellbook, in the %s school. %s spell.",
                    oc.oc_level, spelltypemnemonic(oc.oc_skill), dir);
            OBJPUTSTR(buf);
            Sprintf(buf, "Takes %d actions to read.", oc.oc_delay);
            OBJPUTSTR(buf);
        }
    }
    if (olet == WAND_CLASS) {
        Sprintf(buf, "%s wand.", dir);
        OBJPUTSTR(buf);
    }
    if (olet == RING_CLASS) {
        OBJPUTSTR(oc.oc_charged ? "Chargeable ring." : "Ring.");
        /* see material comment below; only show toughness status if this
         * particular ring is already identified... */
        if (oc.oc_tough && oc.oc_name_known) {
            OBJPUTSTR("Is made of a hard material.");
        }
    }
    if (olet == GEM_CLASS && !gemammo) {
        if (oc.oc_material == MINERAL) {
            OBJPUTSTR("Type of stone.");
        } else if (oc.oc_material == GLASS) {
            OBJPUTSTR("Piece of colored glass.");
        } else {
            OBJPUTSTR("Precious gem.");
        }
        /* can do unconditionally, these aren't randomized */
        if (oc.oc_tough) {
            OBJPUTSTR("Is made of a hard material.");
        }
    }
    if (olet == TOOL_CLASS && !weptool) {
        const char *subclass = "tool";
        switch (otyp) {
        case LARGE_BOX:
        case CHEST:
        case ICE_BOX:
        case IRON_SAFE:
        case CRYSTAL_CHEST:
        case HIDDEN_CHEST:
        case SACK:
        case OILSKIN_SACK:
        case BAG_OF_HOLDING:
        case BAG_OF_TREASURE:
        case BAG_OF_DEVOURING:
            subclass = "container";
            break;
        case SKELETON_KEY:
        case LOCK_PICK:
        case CREDIT_CARD:
        case MAGIC_KEY:
            subclass = "unlocking tool";
            break;
        case TALLOW_CANDLE:
        case WAX_CANDLE:
        case LANTERN:
        case OIL_LAMP:
        case MAGIC_LAMP:
            subclass = "light source";
            break;
        case LAND_MINE:
        case BEARTRAP:
            subclass = "trap which can be set";
            break;
        case PEA_WHISTLE:
        case MAGIC_WHISTLE:
        case BELL:
        case LEATHER_DRUM:
        case DRUM_OF_EARTHQUAKE:
            subclass = "atonal instrument";
            break;
        case BUGLE:
        case MAGIC_FLUTE:
        case PAN_FLUTE:
        case FLUTE:
        case TOOLED_HORN:
        case FIRE_HORN:
        case FROST_HORN:
        case HARP:
        case MAGIC_HARP:
            subclass = "tonal instrument";
            break;
        case BLACKSMITH_HAMMER:
            subclass = "forging tool";
            break;
        }
        Sprintf(buf, "%s%s.", (oc.oc_charged ? "chargeable " : ""), subclass);
        /* capitalize first letter of buf */
        buf[0] -= ('a' - 'A');
        OBJPUTSTR(buf);
    }
    if (olet == AMULET_CLASS) {
        OBJPUTSTR("Amulet.");
    }
    if (olet == COIN_CLASS) {
        OBJPUTSTR("Coin.");
    }
    if (olet == ROCK_CLASS) {
        OBJPUTSTR(otyp == STATUE ? "Statue." : "Boulder.");
    }
    if (olet == BALL_CLASS) {
        OBJPUTSTR("Heavy iron ball.");
    }
    if (olet == CHAIN_CLASS) {
        OBJPUTSTR("Chain.");
    }
    if (olet == VENOM_CLASS) {
        OBJPUTSTR("Venom.");
    }

    /* cost, wt should go next */
    Sprintf(buf, "Base cost %d, weighs %u aum.", oc.oc_cost, oc.oc_weight);
    OBJPUTSTR(buf);

    /* generation frequency, only for the object classes that are part
       of mkobj's random mixture */
    if (olet == WEAPON_CLASS || olet == ARMOR_CLASS || olet == RING_CLASS
        || olet == AMULET_CLASS || olet == TOOL_CLASS || olet == FOOD_CLASS
        || olet == POTION_CLASS || olet == SCROLL_CLASS
        || olet == SPBOOK_CLASS || olet == WAND_CLASS
        || olet == GEM_CLASS) {
        if (!oc.oc_prob) {
            OBJPUTSTR("Not randomly generated.");
        } else {
            /* oc_prob values are relative weights, normalized over the
               class total at selection time (see mkobj); not every
               class sums its weights to 1000 */
            totprob = 0;
            for (j = svb.bases[(int) olet];
                 j < NUM_OBJECTS && objects[j].oc_class == olet; j++)
                totprob += objects[j].oc_prob;
            pmil = (oc.oc_prob * 1000 + totprob / 2) / totprob;
            if (pmil == 0)
                Sprintf(buf, "Makes up less than 0.1%% of randomly"
                             " generated %s.",
                        (olet == GEM_CLASS) ? "gems and stones"
                                            : def_oc_syms[(int) olet].name);
            else
                Sprintf(buf, "Makes up %d.%d%% of randomly generated %s.",
                        pmil / 10, pmil % 10,
                        (olet == GEM_CLASS) ? "gems and stones"
                                            : def_oc_syms[(int) olet].name);
            OBJPUTSTR(buf);
        }
    }

    /* Scrolls or spellbooks: ink cost */
    if (olet == SCROLL_CLASS || olet == SPBOOK_CLASS) {
        if (otyp == SCR_BLANK_PAPER || otyp == SPE_BLANK_PAPER) {
            OBJPUTSTR("Can be written on.");
        } else if (otyp == SPE_NOVEL || otyp == SPE_BOOK_OF_THE_DEAD
                   || otyp == SCR_CONSECRATION) {
            OBJPUTSTR("Cannot be written.");
        } else {
            Sprintf(buf, "Takes %d to %d ink to write.",
                    ink_cost(otyp)/2, ink_cost(otyp)-1);
            OBJPUTSTR(buf);
        }
    }

    /* power conferred */
    if (oc.oc_oprop) {
        int i;
        for (i = 0; propertynames[i].prop_name; ++i) {
            /* hack for alchemy smocks because everything about alchemy smocks
             * is a hack */
            if (propertynames[i].prop_num == ACID_RES
                && otyp == ALCHEMY_SMOCK) {
                OBJPUTSTR("Confers acid resistance.");
                continue;
            }
            if (oc.oc_oprop == propertynames[i].prop_num) {
                /* proper grammar */
                const char *confers = "Makes you";
                const char *effect = propertynames[i].prop_name;
                switch (propertynames[i].prop_num) {
                    /* special overrides because prop_name is bad */
                    case STRANGLED:
                        effect = "choke";
                        break;
                    case LIFESAVED:
                        effect = "life saving";
                        FALLTHROUGH;
                        /* FALLTHRU */
                    /* for things that don't work with "Makes you" */
                    case GLIB:
                    case WOUNDED_LEGS:
                    case DETECT_MONSTERS:
                    case SEE_INVIS:
                    case HUNGER:
                    case WARNING:
                    /* don't do special warn_of_mon */
                    case SEARCHING:
                    case INFRAVISION:
                    case ULTRAVISION:
                    case AGGRAVATE_MONSTER:
                    case CONFLICT:
                    case JUMPING:
                    case TELEPORT_CONTROL:
                    case SWIMMING:
                    case SLOW_DIGESTION:
                    case HALF_SPDAM:
                    case HALF_PHDAM:
                    case REGENERATION:
                    case ENERGY_REGENERATION:
                    case PROTECTION:
                    case PROT_FROM_SHAPE_CHANGERS:
                    case POLYMORPH_CONTROL:
                    case FREE_ACTION:
                    case FIXED_ABIL:
                    case MAGICAL_BREATHING:
                    case PASSES_WALLS:
                    case PASSES_TREES:
                        confers = "Confers";
                        break;
                    default:
                        break;
                }
                if (strstri(propertynames[i].prop_name, "resistance"))
                    confers = "Confers";
                Sprintf(buf, "%s %s.", confers, effect);
                OBJPUTSTR(buf);
            }
        }
    }

    buf[0] = '\0';
    ADDCLASSPROP(oc.oc_magic, "inherently magical");
    ADDCLASSPROP(oc.oc_nowish, "not wishable");
    if (*buf) {
        Snprintf(buf2, sizeof buf2, "Is %s.", buf);
        OBJPUTSTR(buf2);
    }

    /* Material.
     * Note that we should not show the material of certain objects if they are
     * subject to description shuffling that includes materials. If the player
     * has already discovered this object, though, then it's fine to show the
     * material.
     * Object classes where this may matter: rings, wands. All randomized tools
     * share materials, and all scrolls and potions are the same material. */
    if (!(olet == RING_CLASS || olet == WAND_CLASS) || oc.oc_name_known) {
        Sprintf(buf, "Normally made of %s.", material_noun(oc.oc_material));
        OBJPUTSTR(buf);

        /* other materials this object type can randomly generate as;
           the dummy stands in for a generic non-artifact instance */
        dummy = cg.zeroobj;
        dummy.otyp = otyp;
        dummy.oclass = olet;
        buf[0] = '\0';
        for (mat = 1; mat < NUM_MATERIAL_TYPES; mat++) {
            if (mat == (int) oc.oc_material)
                continue;
            if (valid_obj_material(&dummy, mat)) {
                ADDCLASSPROP(TRUE, material_noun(mat));
            }
        }
        if (*buf) {
            Snprintf(buf2, sizeof buf2, "Can also be made of %s.", buf);
            OBJPUTSTR(buf2);
        }
    }

    /* TODO: prevent obj lookup from displaying with monster database entry
     * (e.g. scroll of light gives "light" monster database) */

    /* Full-line remarks */
    if (oc.oc_merge) {
        OBJPUTSTR("Merges with identical items.");
    }
    if (oc.oc_unique) {
        OBJPUTSTR("Unique item.");
    }

    /* forge recipes */
    has_recipes = FALSE;

    for (recipe = fusions; recipe->result_typ; recipe++) {
        if (otyp == recipe->typ1 || otyp == recipe->typ2
            || otyp == recipe->result_typ) {
            if (!has_recipes) {
                OBJPUTSTR("");
                OBJPUTSTR("Forging recipes (#forge):");
                has_recipes = TRUE;
            }
            Sprintf(buf, "  %ld %s + %ld %s = %s", recipe->quan_typ1,
                    OBJ_NAME(objects[recipe->typ1]), recipe->quan_typ2,
                    OBJ_NAME(objects[recipe->typ2]),
                    OBJ_NAME(objects[recipe->result_typ]));
            OBJPUTSTR(buf);
        }
    }

    /* potion alchemy */
    has_precipes = FALSE;

    for (precipe = potion_fusions; precipe->result_typ; precipe++) {
        if (otyp == precipe->typ1 || otyp == precipe->typ2
            || otyp == precipe->result_typ) {
            const struct potion_alchemy *prev =
                (precipe != potion_fusions)
                    ? precipe - 1
                    : (const struct potion_alchemy *) 0;
            char odds[QBUFSZ];

            if (!has_precipes) {
                OBJPUTSTR("");
                OBJPUTSTR("Potion alchemy combinations (#dip):");
                has_precipes = TRUE;
            }
            /* a row right after a chance row for the same pair is the
               fallback when that roll fails */
            if (precipe->chance > 1)
                Sprintf(odds, " (1/%d chance)", precipe->chance);
            else if (prev && prev->chance > 1
                     && ((prev->typ1 == precipe->typ1
                          && prev->typ2 == precipe->typ2)
                         || (prev->typ1 == precipe->typ2
                             && prev->typ2 == precipe->typ1)))
                Sprintf(odds, " (%d/%d chance)", prev->chance - 1,
                        prev->chance);
            else
                odds[0] = '\0';
            Sprintf(buf, "  %s + %s = %s%s",
                    OBJ_NAME(objects[precipe->typ1]),
                    OBJ_NAME(objects[precipe->typ2]),
                    OBJ_NAME(objects[precipe->result_typ]), odds);
            OBJPUTSTR(buf);
        }
    }

    /* crafting traps */
    has_trecipes = FALSE;

    for (trecipe = trap_fusions; trecipe->result_typ; trecipe++) {
        if (otyp == trecipe->comp || otyp == trecipe->result_typ) {
            if (!has_trecipes) {
                OBJPUTSTR("");
                OBJPUTSTR("Trap crafting recipes (using trap kit):");
                has_trecipes = TRUE;
            }
            Sprintf(buf, "  trap kit + %ld %s%s = %s", trecipe->quan,
                    (objects[trecipe->comp].oc_class == WAND_CLASS
                     ? "wand of "
                     : objects[trecipe->comp].oc_class == POTION_CLASS
                       ? "potion of " : ""),
                    OBJ_NAME(objects[trecipe->comp]),
                    OBJ_NAME(objects[trecipe->result_typ]));
            OBJPUTSTR(buf);
        }
    }
}

/* convert damage type to readable string. If 'defense' is TRUE, returns
   the resistance name (e.g., "magic") rather than the attack name
   (e.g., "magic missile") */
staticfn const char *
arti_adtyp_str(int adtyp, boolean defense)
{
    switch (adtyp) {
    case AD_PHYS:
        return "physical";
    case AD_MAGM:
        return defense ? "magic" : "magic missile";
    case AD_FIRE:
        return "fire";
    case AD_COLD:
        return "cold";
    case AD_SLEE:
        return "sleep";
    case AD_DISN:
        return "disintegration";
    case AD_ELEC:
        return "shock";
    case AD_DRST:
        return "poison";
    case AD_ACID:
        return "acid";
    case AD_DRLI:
        return "drain life";
    case AD_STUN:
        return "stun";
    case AD_BLND:
        return "blindness";
    case AD_SLOW:
        return "slow";
    case AD_PLYS:
        return defense ? "free action" : "paralysis";
    case AD_DREN:
        return "drain energy";
    case AD_STON:
        return "petrification";
    case AD_DISE:
        return "disease";
    case AD_DETH:
        return "death";
    case AD_LOUD:
        return "sonic";
    case AD_WTHR:
        return "wither";
    case AD_FUSE:
        return "fire and cold";
    default:
        return (const char *) 0;
    }
}

/* convert invoke property to readable string */
staticfn const char *
arti_invprop_str(int invprop)
{
    switch (invprop) {
    case TAMING:
        return "taming";
    case HEALING:
        return "major healing";
    case ENERGY_BOOST:
        return "energy boost";
    case UNTRAP:
        return "detect and disarm traps";
    case CHARGE_OBJ:
        return "charging";
    case LEV_TELE:
        return "level teleport";
    case CREATE_PORTAL:
        return "branchporting";
    case ENLIGHTENING:
        return "enlightenment";
    case CREATE_AMMO:
        return "create ammunition";
    case SHADOWBLADE:
        return "cause fear / aura of darkness";
    case PHASING:
        return "phasing";
    case CHANNEL:
        return "convert altar / use figurine";
    case DEATH_MAGIC:
        return "death magic";
    case COMMAND_UNDEAD:
        return "command undead";
    case FLING_POISON:
        return "fling poison";
    case FIRESTORM:
        return "firestorm";
    case SNOWSTORM:
        return "snowstorm";
    case BLINDING_RAY:
        return "blinding ray";
    case CONFLICT:
        return "conflict";
    case LEVITATION:
        return "levitation";
    case INVIS:
        return "invisibility";
    case FIRE_RES:
        return "fire resistance";
    case COLD_RES:
        return "cold resistance";
    case SHOCK_RES:
        return "shock resistance";
    case ACID_RES:
        return "acid resistance";
    case POISON_RES:
        return "poison resistance";
    case SICK_RES:
        return "sickness resistance";
    case TELEPAT:
        return "telepathy";
    case WARNING:
        return "warning";
    default:
        return (const char *) 0;
    }
}

/* Helper macro: append to comma-separated list */
#define ADDTOLIST(list, item) \
    do { \
        if ((list)[0]) \
            Strcat((list), ", "); \
        Strcat((list), (item)); \
    } while (0)

/* MH_ monster-race flags mapped to display names, in output order;
   MH_UNDEAD (both zombie bits) must stay first so that either bit
   reads as "undead" */
static const struct mh_name {
    unsigned long flag;
    const char *name;
} mh_names[] = {
    { MH_UNDEAD, "undead" },
    { MH_DEMON, "demons" },
    { MH_DRAGON, "dragons" },
    { MH_GIANT, "giants" },
    { MH_ORC, "orcs" },
    { MH_TROLL, "trolls" },
    { MH_OGRE, "ogres" },
    { MH_ELF, "elves" },
    { MH_HUMAN, "humans" },
    { MH_WERE, "lycanthropes" },
    { MH_VAMPIRE, "vampires" },
    { MH_ANGEL, "angels" },
    { MH_JABBERWOCK, "jabberwocks" },
    { MH_SPIDER, "spiders" },
    { MH_DROW, "drow" },
    { MH_WRAITH, "wraiths" },
    { MH_AASIMAR, "aasimar" },
    { MH_DWARF, "dwarves" },
    { MH_GNOME, "gnomes" },
    { MH_HOBBIT, "hobbits" },
    { MH_CENTAUR, "centaurs" },
    { MH_ILLITHID, "illithids" },
    { MH_TORTLE, "tortles" },
    { MH_GNOLL, "gnolls" },
};

/* append the display name of each monster-race flag set in mtype */
staticfn void
add_mhflag_names(unsigned long mtype, char *outbuf)
{
    int i;

    for (i = 0; i < SIZE(mh_names); i++) {
        if (mtype & mh_names[i].flag)
            ADDTOLIST(outbuf, mh_names[i].name);
    }
}

/* per-artifact behaviors hardcoded in the game logic that the artilist
   data cannot express; shown under "Other properties" in the lookup */
static const struct arti_special {
    short artinum;
    const char *line;
} arti_specials[] = {
    { ART_MAGICBANE,
      "Magical hits may probe, stun, scare, or cancel the target." },
    { ART_MAGICBANE, "Protects your inventory from curses while wielded." },
    { ART_MAGICBANE, "Wielder takes extra damage from anti-magic fields." },
    { ART_BUTCHER, "Magical hits may probe or stun the target." },
    { ART_STAFF_OF_THE_ARCHMAGI,
      "Magical hits may probe, stun, or scare the target." },
    { ART_STAFF_OF_THE_ARCHMAGI,
      "Protects your inventory from curses while wielded." },
    { ART_STAFF_OF_THE_ARCHMAGI,
      "Shines with light while wielded (an aura of darkness for drow)." },
    { ART_TEMPEST, "Shock hits may unleash a lightning explosion." },
    { ART_TEMPEST, "Wielder cannot be stunned." },
    { ART_TEMPEST, "Protects your inventory from electrical damage." },
    { ART_HARBINGER, "Acid hits may unleash an acid explosion." },
    { ART_HARBINGER, "May instantly slay giants." },
    { ART_HARBINGER, "Raises strength to maximum while wielded." },
    { ART_HARBINGER, "Prevents knockback and protects your gear from acid." },
    { ART_HARBINGER, "Its presence angers giants." },
    { ART_DICHOTOMY, "Hits may explode in fire or frost." },
    { ART_DICHOTOMY, "Protects your gear from fire and cold." },
    { ART_DICHOTOMY, "Can burn through flammable doors and trees." },
    { ART_VORPAL_BLADE, "Damage bonus applies to every target." },
    { ART_VORPAL_BLADE, "Beheaded trolls and zombies cannot revive." },
    { ART_VORPAL_BLADE, "Always beheads jabberwocks." },
    { ART_VORPAL_BLADE, "Its presence angers jabberwocks." },
    { ART_TSURUGI_OF_MURAMASA, "May bisect its target outright." },
    { ART_SWORD_OF_KAS, "Deals triple damage to Vecna and double to liches." },
    { ART_SWORD_OF_KAS, "Poisons those it strikes." },
    { ART_SWORD_OF_KAS, "Raises strength to maximum while wielded." },
    { ART_SWORD_OF_KAS,
      "Bloodthirsty: attacks peaceful creatures without asking." },
    { ART_WAND_OF_ORCUS,
      "Hits may drain the soul or permanently reduce maximum HP." },
    { ART_WAND_OF_ORCUS,
      "Curses and welds itself to the hand that wields it." },
    { ART_WAND_OF_ORCUS, "Blocks natural HP regeneration while wielded." },
    { ART_WAND_OF_ORCUS, "Always blasts you when touched." },
    { ART_SWORD_OF_ANNIHILATION,
      "Hits may disintegrate the target and its armor." },
    { ART_SWORD_OF_ANNIHILATION, "Cannot be destroyed or polymorphed." },
    { ART_GIANTSLAYER, "May instantly slay giants." },
    { ART_GIANTSLAYER, "Raises strength to maximum while wielded." },
    { ART_GIANTSLAYER, "Prevents knockback." },
    { ART_GIANTSLAYER, "Its presence angers giants." },
    { ART_OGRESMASHER, "May instantly slay ogres." },
    { ART_OGRESMASHER, "Knocks smaller foes backwards." },
    { ART_OGRESMASHER, "Raises constitution to maximum while wielded." },
    { ART_OGRESMASHER, "Its presence angers ogres." },
    { ART_CLEAVER, "Swings in an arc, striking up to three adjacent foes." },
    { ART_WEREBANE, "May instantly slay lycanthropes." },
    { ART_WEREBANE, "Its presence angers lycanthropes." },
    { ART_SHADOWBLADE, "May instantly slay lycanthropes." },
    { ART_SHADOWBLADE, "Deals heavy bonus damage when backstabbing." },
    { ART_SHADOWBLADE, "Its presence angers lycanthropes." },
    { ART_TROLLSBANE, "May instantly slay trolls." },
    { ART_TROLLSBANE, "Nearby slain trolls never revive." },
    { ART_TROLLSBANE, "Its presence angers trolls." },
    { ART_ORCRIST, "May instantly slay orcs." },
    { ART_ORCRIST, "Its presence angers orcs." },
    { ART_STING, "May instantly slay orcs." },
    { ART_STING, "Cuts through webs." },
    { ART_STING, "Its presence angers orcs and spiders." },
    { ART_GLAMDRING, "Wizards can wield it at Expert skill." },
    { ART_GLAMDRING, "Its presence angers orcs." },
    { ART_GRIMTOOTH, "May instantly slay elves and drow." },
    { ART_GRIMTOOTH, "Its presence angers elves and drow." },
    { ART_SUNSWORD, "May incinerate undead, leaving no corpse." },
    { ART_SUNSWORD, "Nearby slain zombies leave no corpse." },
    { ART_SUNSWORD, "Shines with light while wielded." },
    { ART_SUNSWORD, "Its presence angers the undead." },
    { ART_DEMONBANE, "May banish demons outright." },
    { ART_DEMONBANE, "Blocks demon summoning and bribery while wielded." },
    { ART_DEMONBANE, "Its presence angers demons." },
    { ART_HAMMER_OF_THE_GODS, "May destroy demons and incinerate undead." },
    { ART_HAMMER_OF_THE_GODS,
      "Returns when thrown by a skilled hammer wielder." },
    { ART_HAMMER_OF_THE_GODS,
      "Blocks demon summoning and bribery while wielded." },
    { ART_HAMMER_OF_THE_GODS, "Shines with light while wielded." },
    { ART_HAMMER_OF_THE_GODS, "Its presence angers undead and demons." },
    { ART_DRAMBORLEG, "Slays balrogs outright." },
    { ART_DRAMBORLEG, "Damage bonus applies to every target." },
    { ART_ANGELSLAYER, "May incinerate angels and aasimar." },
    { ART_ANGELSLAYER, "Its hellfire burns even underwater." },
    { ART_ANGELSLAYER, "Can burn through flammable doors and trees." },
    { ART_ANGELSLAYER, "Its presence angers angels and aasimar." },
    { ART_MITRE_OF_HOLINESS, "Allows prayer within Gehennom while worn." },
    { ART_FIRE_BRAND, "Can burn through flammable doors and trees." },
    { ART_MJOLLNIR, "Strikes with thunderclaps that wake nearby monsters." },
    { ART_MJOLLNIR, "The mighty can throw it; returns to a Valkyrie's hand." },
    { ART_XIUHCOATL, "The dexterous can throw it, and it returns to hand." },
    { ART_XIUHCOATL, "Can burn through flammable doors and trees." },
    { ART_LONGBOW_OF_DIANA,
      "Fired arrows gain damage, range, and multishot bonuses." },
    { ART_CROSSBOW_OF_CARL,
      "Fired bolts gain damage, range, and multishot bonuses." },
    { ART_CROSSBOW_OF_CARL,
      "Magically lightened for gnome and hobbit Rangers." },
    { ART_SECESPITA,
      "Sacrifices made with it are worth half again as much." },
    { ART_SECESPITA, "Killing with it restores your magical energy." },
    { ART_STORMBRINGER,
      "Bloodthirsty: attacks peaceful creatures without asking." },
    { ART_MASTER_KEY_OF_THIEVERY,
      "Senses nearby traps when held with bare hands." },
    { ART_MASTER_KEY_OF_THIEVERY,
      "Unlocks locks by touch for Rogues or when blessed." },
    { ART_MASTER_KEY_OF_THIEVERY, "Never breaks while picking locks." },
    { ART_YENDORIAN_EXPRESS_CARD, "Never breaks while picking locks." },
    { ART_EXCALIBUR, "Grants flawless tracking of monsters." },
    { ART_EXCALIBUR, "Demons refuse bribes from its wielder." },
    { ART_BAG_OF_THE_HESPERIDES,
      "Lightens its contents more than any bag of holding." },
    { ART_BAG_OF_THE_HESPERIDES, "Keeps its contents dry." },
    { ART_BAG_OF_THE_HESPERIDES, "Nearly impossible to steal." },
    { ART_GJALLAR, "Blowing it wakes every monster on the level." },
    { ART_GJALLAR, "Blessed, its blast stuns those nearby." },
    { ART_IDOL_OF_MOLOCH, "Can be applied as a figurine of a horned devil." },
    { ART_MAGIC_8_BALL, "Dispenses advice when read." },
    { ART_HAND_OF_VECNA, "Raises strength to maximum while worn." },
    { ART_HAND_OF_VECNA,
      "Chills your strikes; bare-handed blows may burst in frost." },
    { ART_HAND_OF_VECNA,
      "Merges with your arm; cannot be removed or destroyed." },
    { ART_EYE_OF_VECNA, "Prized above all other sacrifices." },
    { ART_EYE_OF_VECNA, "Cannot be destroyed, even by lava." },
    { ART_GAUNTLETS_OF_PURITY,
      "Boosts martial arts damage for lawful wearers." },
    { ART_GAUNTLETS_OF_PURITY,
      "Wards off seduction and theft by nymphs and succubi." },
    { ART_GAUNTLETS_OF_PURITY, "Slides off wearers who stray from purity." },
    { ART_DRAGONBANE, "Sears dragons that attack the wearer." },
    { ART_DRAGONBANE, "Cannot be disintegrated by black dragons." },
    { ART_DRAGONBANE, "Its presence angers dragons." },
    { ART_ASHMAR, "May knock attackers back when it deflects a blow." },
    { ART_ASHMAR, "Raises constitution to maximum and grants extra AC." },
    { ART_ASHMAR, "Prevents knockback." },
    { ART_ARMOR_OF_RETRIBUTION, "May knock attackers back when struck." },
    { ART_ARMOR_OF_RETRIBUTION,
      "Raises constitution to maximum; adds AC and carry capacity." },
    { ART_ARMOR_OF_RETRIBUTION,
      "Resists cancellation and cannot be destroyed." },
    { ART_BRACERS_OF_THE_FIRST_CIRCLE, "Extra AC for Druids." },
    { ART_BRACERS_OF_THE_FIRST_CIRCLE, "No shield spellcasting penalty." },
    { ART_EYES_OF_THE_OVERWORLD,
      "Shields the wearer from most gaze attacks (not Medusa's)." },
    { ART_ITHILMAR, "Protects a jousting rider's lance from breaking." },
    { ART_STRIPED_SHIRT_OF_LIBERATION, "Cannot be removed once worn." },
    { ART_STRIPED_SHIRT_OF_LIBERATION,
      "Shopkeepers refuse entry to its wearer." },
    { ART_STRIPED_SHIRT_OF_LIBERATION,
      "Its phasing invoke is only reliable for Convicts." },
    { ART_ONE_RING, "Wearing it angers nearby wraiths." },
    { 0, (const char *) 0 }
};

/* Add artifact-specific information to the lookup window */
staticfn void
add_arti_info(winid datawin, int artinum)
{
    const struct artifact *arti;
    char buf[BUFSZ], buf2[BUFSZ], tmpbuf[BUFSZ];
    const char *tmp;

#define ARTIPUTSTR(str) putstr(datawin, ATR_NONE, str)

    arti = get_artilist_entry(artinum);
    if (!arti)
        return;

    /* Header */
    Sprintf(buf, "~~~ Artifact: %s ~~~", arti->name);
    putstr(datawin, ATR_BOLD, buf);
    ARTIPUTSTR("");

    /* Base type */
    Sprintf(buf, "Base item: %s.", OBJ_NAME(objects[arti->otyp]));
    ARTIPUTSTR(buf);

    /* Material - use artifact's material if specified, else base object's */
    {
        int mat = arti->material ? arti->material
                                 : objects[arti->otyp].oc_material;

        Sprintf(buf, "Material: %s.", material_noun(mat));
        ARTIPUTSTR(buf);
    }

    /* Price - same computation as arti_cost() */
    Sprintf(buf, "Base price: %ld zm.",
            arti->cost ? arti->cost
                       : 100L * (long) objects[arti->otyp].oc_cost);
    ARTIPUTSTR(buf);

    /* Alignment */
    Sprintf(buf, "Alignment: %s.",
            arti->alignment == A_LAWFUL ? "lawful" :
            arti->alignment == A_NEUTRAL ? "neutral" :
            arti->alignment == A_CHAOTIC ? "chaotic" : "unaligned");
    ARTIPUTSTR(buf);

    /* Role/Race restrictions */
    if (arti->role != NON_PM || arti->race != NON_PM) {
        buf2[0] = '\0';
        if (arti->role != NON_PM) {
            Strcat(buf2, mons[arti->role].pmnames[NEUTRAL]);
            if (arti->race != NON_PM)
                Strcat(buf2, "/");
        }
        if (arti->race != NON_PM)
            Strcat(buf2, mons[arti->race].pmnames[NEUTRAL]);
        Snprintf(buf, sizeof buf, "Associated role/race: %s.", buf2);
        ARTIPUTSTR(buf);
    }

    /* Restrictions/flags - build comma-separated list */
    buf2[0] = '\0';
    if (arti->spfx & SPFX_RESTR)
        ADDTOLIST(buf2, "cannot be #named");
    if (arti->spfx & SPFX_NOWISH)
        ADDTOLIST(buf2, "cannot be wished for");
    if (arti->spfx & SPFX_NOGEN)
        ADDTOLIST(buf2, "does not randomly spawn");
    if (arti->spfx & SPFX_FORGED)
        ADDTOLIST(buf2, "created via forging");
    if (arti->spfx & SPFX_INTEL)
        ADDTOLIST(buf2, "intelligent");
    if (buf2[0]) {
        Snprintf(buf, sizeof buf, "Restrictions: %s.", buf2);
        ARTIPUTSTR(buf);
    }

    /* consequence of restricted/self-willed status (touch_artifact) */
    if (((arti->spfx & SPFX_RESTR) && arti->alignment != A_NONE)
        || ((arti->spfx & SPFX_INTEL)
            && (arti->role != NON_PM || arti->race != NON_PM)))
        ARTIPUTSTR(
            "May blast you when touched (wrong alignment, role, or race).");

    /* Forge recipe - for forged artifacts, show what ingredients are needed */
    if (arti->spfx & SPFX_FORGED) {
        int typ1, typ2, first_typ1 = 0, idx = 0;

        /* Build recipe string, combining alternates that share the
           first ingredient */
        buf[0] = '\0';
        while (get_forge_recipe(artinum, idx, &typ1, &typ2)) {
            if (idx == 0) {
                Sprintf(buf, "Forge recipe: %s + %s",
                        artiname(typ1), artiname(typ2));
                first_typ1 = typ1;
            } else if (typ1 == first_typ1) {
                /* same first ingredient, just append alternate second */
                Sprintf(eos(buf), " or %s", artiname(typ2));
            } else {
                /* different first ingredient - print current and start new */
                ARTIPUTSTR(buf);
                Sprintf(buf, "Forge recipe: %s + %s",
                        artiname(typ1), artiname(typ2));
                first_typ1 = typ1;
            }
            idx++;
        }
        if (buf[0])
            ARTIPUTSTR(buf);
    }

    /* Attack properties - build comma-separated list */
    if (arti->attk.adtyp != AD_PHYS || arti->attk.damn || arti->attk.damd) {
        buf2[0] = '\0';
        tmp = arti_adtyp_str(arti->attk.adtyp, FALSE);
        /* damn = to-hit dice (1d[damn]), damd = damage dice (1d[damd])
           damd == 0 means double damage (spec_dbon returns max(tmp,1)) */
        if (arti->attk.damn) {
            Sprintf(tmpbuf, "+1d%d to-hit", arti->attk.damn);
            ADDTOLIST(buf2, tmpbuf);
        }
        if (arti->attk.damd) {
            if (tmp && arti->attk.adtyp != AD_PHYS) {
                Sprintf(tmpbuf, "+1d%d %s damage", arti->attk.damd, tmp);
            } else {
                Sprintf(tmpbuf, "+1d%d damage", arti->attk.damd);
            }
            ADDTOLIST(buf2, tmpbuf);
        } else if (arti->attk.damn) {
            /* damd == 0 with damn > 0 means double damage */
            if (tmp && arti->attk.adtyp != AD_PHYS) {
                Sprintf(tmpbuf, "double %s damage", tmp);
            } else {
                Strcpy(tmpbuf, "double damage");
            }
            ADDTOLIST(buf2, tmpbuf);
        }
        if (arti->spfx & SPFX_DRLI)
            ADDTOLIST(buf2, "drains life");
        if (arti->spfx & SPFX_BEHEAD)
            ADDTOLIST(buf2, "beheading");
        if (buf2[0]) {
            Snprintf(buf, sizeof buf, "Special attack: %s.", buf2);
            ARTIPUTSTR(buf);
        }
    }

    /* Bonus vs monster types */
    if (arti->spfx & SPFX_DBONUS) {
        buf2[0] = '\0';
        if (arti->spfx & SPFX_DCLAS) {
            Sprintf(buf2, "class '%c'", (char) arti->mtype);
        } else if (arti->spfx & SPFX_DFLAGH) {
            add_mhflag_names(arti->mtype, buf2);
        } else if (arti->spfx & SPFX_DALIGN) {
            Strcpy(buf2, "cross-aligned");
        } else if ((arti->spfx & SPFX_DMONS)
                   && (int) arti->mtype >= LOW_PM
                   && (int) arti->mtype < NUMMONS) {
            Strcpy(buf2, mons[arti->mtype].pmnames[NEUTRAL]);
        }
        if (buf2[0]) {
            Snprintf(buf, sizeof buf, "Damage bonus vs: %s.", buf2);
            ARTIPUTSTR(buf);
        }
    }

    /* Defense/wielded properties - build comma-separated list */
    buf2[0] = '\0';
    if (arti->defn.adtyp) {
        tmp = arti_adtyp_str(arti->defn.adtyp, TRUE);
        if (tmp) {
            Sprintf(tmpbuf, "%s resistance", tmp);
            ADDTOLIST(buf2, tmpbuf);
        }
    }
    if (arti->spfx & SPFX_ESP)
        ADDTOLIST(buf2, "telepathy");
    if (arti->spfx & SPFX_WARN) {
        if (arti->spfx & SPFX_DFLAGH) {
            /* Build "warns vs X, Y, Z" for specific monster types */
            char warnbuf[BUFSZ];
            warnbuf[0] = '\0';
            add_mhflag_names(arti->mtype, warnbuf);
            if (warnbuf[0]) {
                Snprintf(tmpbuf, sizeof tmpbuf, "warns vs %s", warnbuf);
                /* such artifacts glow when the warned type is near */
                if (arti->acolor != NO_COLOR)
                    Sprintf(eos(tmpbuf), " (glows %s)",
                            clr2colorname(arti->acolor));
                ADDTOLIST(buf2, tmpbuf);
            } else {
                ADDTOLIST(buf2, "warning");
            }
        } else {
            ADDTOLIST(buf2, "warning");
        }
    }
    if (arti->spfx & SPFX_SEEK)
        ADDTOLIST(buf2, "automatic searching");
    if (arti->spfx & SPFX_SEARCH)
        ADDTOLIST(buf2, "enhanced searching");
    if (arti->spfx & SPFX_HALRES)
        ADDTOLIST(buf2, "hallucination resistance");
    if (arti->spfx & SPFX_STLTH)
        ADDTOLIST(buf2, "stealth");
    if (arti->spfx & SPFX_REGEN)
        ADDTOLIST(buf2, "regeneration");
    if (arti->spfx & SPFX_EREGEN)
        ADDTOLIST(buf2, "energy regeneration");
    if (arti->spfx & SPFX_HSPDAM)
        ADDTOLIST(buf2, "half spell damage");
    if (arti->spfx & SPFX_HPHDAM)
        ADDTOLIST(buf2, "half physical damage");
    if (arti->spfx & SPFX_TCTRL)
        ADDTOLIST(buf2, "teleport control");
    if (arti->spfx & SPFX_LUCK)
        ADDTOLIST(buf2, "luck");
    if (arti->spfx & SPFX_XRAY)
        ADDTOLIST(buf2, "x-ray vision");
    if (arti->spfx & SPFX_REFLECT)
        ADDTOLIST(buf2, "reflection");
    if (arti->spfx & SPFX_PROTECT)
        ADDTOLIST(buf2, "protection");
    Snprintf(buf, sizeof buf, "While wielded/worn: %s.",
             buf2[0] ? buf2 : "(none)");
    ARTIPUTSTR(buf);

    /* Carry properties - build comma-separated list */
    buf2[0] = '\0';
    if (arti->cary.adtyp) {
        tmp = arti_adtyp_str(arti->cary.adtyp, TRUE);
        if (tmp) {
            Sprintf(tmpbuf, "%s resistance", tmp);
            ADDTOLIST(buf2, tmpbuf);
        }
    }
    if (arti->cspfx & SPFX_ESP)
        ADDTOLIST(buf2, "telepathy");
    if (arti->cspfx & SPFX_WARN)
        ADDTOLIST(buf2, "warning");
    if (arti->cspfx & SPFX_SEEK)
        ADDTOLIST(buf2, "automatic searching");
    if (arti->cspfx & SPFX_SEARCH)
        ADDTOLIST(buf2, "enhanced searching");
    if (arti->cspfx & SPFX_HALRES)
        ADDTOLIST(buf2, "hallucination resistance");
    if (arti->cspfx & SPFX_STLTH)
        ADDTOLIST(buf2, "stealth");
    if (arti->cspfx & SPFX_REGEN)
        ADDTOLIST(buf2, "regeneration");
    if (arti->cspfx & SPFX_EREGEN)
        ADDTOLIST(buf2, "energy regeneration");
    if (arti->cspfx & SPFX_HSPDAM)
        ADDTOLIST(buf2, "half spell damage");
    if (arti->cspfx & SPFX_HPHDAM)
        ADDTOLIST(buf2, "half physical damage");
    if (arti->cspfx & SPFX_TCTRL)
        ADDTOLIST(buf2, "teleport control");
    if (arti->cspfx & SPFX_LUCK)
        ADDTOLIST(buf2, "luck");
    if (arti->cspfx & SPFX_XRAY)
        ADDTOLIST(buf2, "x-ray vision");
    if (arti->cspfx & SPFX_REFLECT)
        ADDTOLIST(buf2, "reflection");
    if (arti->cspfx & SPFX_PROTECT)
        ADDTOLIST(buf2, "protection");
    Snprintf(buf, sizeof buf, "While carried: %s.", buf2[0] ? buf2 : "(none)");
    ARTIPUTSTR(buf);

    /* Invoke property */
    tmp = arti_invprop_str(arti->inv_prop);
    Sprintf(buf, "When invoked: %s.", tmp ? tmp : "(none)");
    ARTIPUTSTR(buf);

    /* behaviors hardcoded in the game logic beyond the artilist data */
    {
        const struct arti_special *asp;
        boolean first = TRUE;

        for (asp = arti_specials; asp->line; asp++) {
            if (asp->artinum == artinum) {
                if (first) {
                    ARTIPUTSTR("Other properties:");
                    first = FALSE;
                }
                Sprintf(buf, "  %s", asp->line);
                ARTIPUTSTR(buf);
            }
        }
    }

#undef ARTIPUTSTR
}

#undef ADDTOLIST

/* used to decide whether the context-sensitive inventory action menu for
   item 'otmp' should include the "/ - look up this item" choice */
boolean
ia_checkfile(struct obj *otmp)
{
    char itemnam[BUFSZ];

    /* singular() of xname() of otmp is what "/i" looks up */
    Strcpy(itemnam, singular(otmp, xname));
    return checkfile(itemnam, (struct permonst *) 0,
                     chkfilIaCheck | chkfilDontAsk, (char *) 0);
}

/*
 * Look in the "data" file for more info.  Called if the user typed in the
 * whole name (user_typed_name == TRUE), or we've found a possible match
 * with a character/glyph and flags.help is TRUE.
 *
 * NOTE: when (user_typed_name == FALSE), inp is considered read-only and
 *       must not be changed directly, e.g. via lcase(). We want to force
 *       lcase() for data.base lookup so that we can have a clean key.
 *       Therefore, we create a copy of inp _just_ for data.base lookup.
 *
 * Returns True if there was something to show (an encyclopedia entry
 * or generated lookup data), False otherwise.
 */
staticfn boolean
checkfile(
    char *inp, /* string to look up */
    struct permonst *pm, /* monster type to look up (overrides 'inp') */
    unsigned chkflags,
    char *supplemental_name)
{
    dlb *fp;
    char buf[BUFSZ], newstr[BUFSZ], givenname[BUFSZ];
    char *ep, *dbase_str, *dbase_str_with_material;
    boolean user_typed_name = (chkflags & chkfilUsrTyped) != 0,
            without_asking = (chkflags & chkfilDontAsk) != 0,
            ia_checking = (chkflags & chkfilIaCheck) != 0;
    unsigned long txt_offset = 0L;
    winid datawin = WIN_ERR;
    short otyp = STRANGE_OBJECT, mat;
    int artinum = 0;
    boolean lookat_mon = (pm != (struct permonst *) 0);
    boolean res = FALSE;

    fp = dlb_fopen(DATAFILE, "r");
    if (!fp) {
        pline("Cannot open 'data' file!");
        return res;
    }
    /* If someone passed us garbage, prevent fault. */
    if (!inp || strlen(inp) > (BUFSZ - 1)) {
        impossible("bad do_look buffer passed (%s)!",
                   !inp ? "null" : "too long");
        goto checkfile_done;
    }

    /* To prevent the need for entries in data.base like *ngel to account
     * for Angel and angel, make the lookup string the same for both
     * user_typed_name and picked name.
     */
    if (pm != (struct permonst *) 0 && !user_typed_name) {
        /* looking up a Rider must not name which one; the data.base
           entry is shared but the "More info about" prompt would leak
           the identity farlook withholds */
        if (is_rider(pm))
            dbase_str = strcpy(newstr, "Rider");
        else
            dbase_str = strcpy(newstr, pm->pmnames[NEUTRAL]);
    } else {
        dbase_str = strcpy(newstr, inp);
    }
    (void) lcase(dbase_str);

    /*
     * TODO:
     * The switch from xname() to doname_vague_quan() in look_at_obj()
     * had the unintended side-effect of making names picked from
     * pointing at map objects become harder to simplify for lookup.
     * We should split the prefix and suffix handling used by wish
     * parsing and also wizmode monster generation out into separate
     * routines and use those routines here.  This currently lacks
     * erosion handling and probably lots of other bits and pieces
     * that wishing already understands and most of this duplicates
     * stuff already done for wish handling or monster generation.
     */
    if (!strncmp(dbase_str, "interior of ", 12))
        dbase_str += 12;
    if (!strncmp(dbase_str, "a ", 2))
        dbase_str += 2;
    else if (!strncmp(dbase_str, "an ", 3))
        dbase_str += 3;
    else if (!strncmp(dbase_str, "the ", 4))
        dbase_str += 4;
    else if (!strncmp(dbase_str, "some ", 5))
        dbase_str += 5;
    else if (digit(*dbase_str)) {
        /* remove count prefix ("2 ya") which can come from looking at map */
        while (digit(*dbase_str))
            ++dbase_str;
        if (*dbase_str == ' ')
            ++dbase_str;
    }
    if (!strncmp(dbase_str, "pair of ", 8))
        dbase_str += 8;
    else if (!strncmp(dbase_str, "set of ", 7))
        dbase_str += 7;
    if (!strncmp(dbase_str, "tame ", 5))
        dbase_str += 5;
    else if (!strncmp(dbase_str, "peaceful ", 9))
        dbase_str += 9;
    if (!strncmp(dbase_str, "invisible ", 10))
        dbase_str += 10;
    if (!strncmp(dbase_str, "saddled ", 8))
        dbase_str += 8;
    if (!strncmp(dbase_str, "barded ", 7))
        dbase_str += 7;
    if (!strncmp(dbase_str, "blessed ", 8))
        dbase_str += 8;
    else if (!strncmp(dbase_str, "uncursed ", 9))
        dbase_str += 9;
    else if (!strncmp(dbase_str, "cursed ", 7))
        dbase_str += 7;
    if (!strncmp(dbase_str, "empty ", 6))
        dbase_str += 6;
    if (!strncmp(dbase_str, "partly used ", 12))
        dbase_str += 12;
    else if (!strncmp(dbase_str, "partly eaten ", 13))
        dbase_str += 13;
    if (!strncmp(dbase_str, "statue of ", 10))
        dbase_str[6] = '\0';
    else if (!strncmp(dbase_str, "figurine of ", 12))
        dbase_str[8] = '\0';
    /* remove "<color>-scaled " from dragon-scaled body armor; it leads
       the xname() text that "/i" looks up and precedes the enchantment
       when picked from the map ("gold-scaled +0 plate mail") */
    if ((ep = strchr(dbase_str, ' ')) != 0 && ep - dbase_str > 7
        && !strncmp(ep - 7, "-scaled", 7))
        dbase_str = ep + 1;
    /* remove enchantment ("+0 aklys"); [for 3.6.0 and earlier, this wasn't
       needed because looking at items on the map used xname() rather than
       doname() hence known enchantment was implicitly suppressed] */
    if (*dbase_str && strchr("+-", dbase_str[0]) && digit(dbase_str[1])) {
        ++dbase_str; /* skip sign */
        while (digit(*dbase_str))
            ++dbase_str;
        if (*dbase_str == ' ')
            ++dbase_str;
    }
    /* "towel", "wet towel", and "moist towel" share one data.base entry;
       for "wet towel", we keep prefix so that the prompt will ask about
       "wet towel"; for "moist towel", we also want to ask about "wet towel".
       (note: strncpy() only terminates output string if the specified
       count is bigger than the length of the substring being copied) */
    if (!strncmp(dbase_str, "moist towel", 11))
        memcpy(dbase_str += 2, "wet", 3); /* skip "mo" replace "ist" */

    /* Remove material, if it exists, but store the original value in
     * dbase_str_with_material. It should be cut out of dbase_str as a prefix
     * in order for the alt handling below to function properly.
     * Note that this assumes that material is always the last thing that needs
     * to be stripped out (e.g. it will not strip things out if dbase_str is
     * "silver +0 sword").
     * This is clunky in how it adds a third possibility that needs to be
     * pmatch()'ed; a better future refactor of this code would be to collect an
     * arbitrary number of possible strings as needed, then iterate through
     * them. */
    dbase_str_with_material = dbase_str;
    for (mat = 1; mat < NUM_MATERIAL_TYPES; ++mat) {
        size_t len = strlen(materialnm[mat]);

        /* check for e.g. "gold " without constructing it as a string */
        if (!strncmp(dbase_str, materialnm[mat], len)
            && strlen(dbase_str) > len && dbase_str[len] == ' ') {
            dbase_str_with_material = dbase_str;
            dbase_str += len + 1;
            break;
        }
    }

    /* Make sure the name is non-empty. */
    if (*dbase_str) {
        long pass1offset = -1L;
        int chk_skip, pass = 1;
        boolean yes_to_moreinfo, found_in_file, pass1found_in_file,
                skipping_entry;
        boolean data_shown = FALSE; /* the generated block already went
                                       out on the alternate-name pass */
        char *sp, *ap, *alt = 0; /* alternate description */
        char *encycl_matched = 0; /* which version of the string matched
                                     (for later printing) */
        char matcher[BUFSZ];      /* the string it matched against */

        /* adjust the input to remove "named " and "called " */
        if ((ep = strstri(dbase_str, " named ")) != 0) {
            alt = ep + 7;
            if ((ap = strstri(dbase_str, " called ")) != 0 && ap < ep)
                ep = ap; /* "named" is alt but truncate at "called" */
        } else if ((ep = strstri(dbase_str, " called ")) != 0) {
            copynchars(givenname, ep + 8, BUFSZ - 1);
            alt = givenname;
            if (supplemental_name && (sp = strstri(inp, " called ")) != 0)
                copynchars(supplemental_name, sp + 8, BUFSZ - 1);
        } else
            ep = strstri(dbase_str, ", ");
        if (ep && ep > dbase_str)
            *ep = '\0';
        /* remove article from 'alt' name ("a pair of lenses named
           The Eyes of the Overworld" simplified above to "lenses named
           The Eyes of the Overworld", now reduced to "The Eyes of the
           Overworld", skip "The" as with base name processing) */
        if (alt && (!strncmpi(alt, "a ", 2)
                    || !strncmpi(alt, "an ", 3)
                    || !strncmpi(alt, "the ", 4)))
            alt = strchr(alt, ' ') + 1;
        /* remove charges or "(lit)" or invweight "(N aum)" */
        if ((ep = strstri(dbase_str, " (")) != 0 && ep > dbase_str)
            *ep = '\0';
        if (alt && (ap = strstri(alt, " (")) != 0 && ap > alt)
            *ap = '\0';

        /* If the object's name matches the player-specified fruitname,
           then "fruit" is the alternate description. We do this here so that
           if the fruit name is an extant object, looking at the fruit yields
           that object's description. */
        if (!alt && fruit_from_name(dbase_str, TRUE, (int *) 0))
            alt = strcpy(newstr, obj_descr[SLIME_MOLD].oc_name);
        /*
         * If the object is named, then the name is the alternate description;
         * otherwise, the result of makesingular() applied to the name is.
         * This isn't strictly optimal, but named objects of interest to the
         * user will usually be found under their name, rather than under
         * their object type, so looking for a singular form is pointless.
         */
        else if (!alt)
            alt = makesingular(dbase_str);

        pass1found_in_file = FALSE;
        for (pass = !strcmp(alt, dbase_str) ? 0 : 1; pass >= 0; --pass) {
            long entry_offset = 0L, fseekoffset = 0L;
            int entry_count = 0;
            int i;

            found_in_file = skipping_entry = FALSE;
            txt_offset = 0L;
            if (dlb_fseek(fp, txt_offset, SEEK_SET) < 0 ) {
                impossible("can't get to start of 'data' file");
                goto checkfile_done;
            }
            /* skip first record; read second */
            if (!dlb_fgets(buf, BUFSZ, fp) || !dlb_fgets(buf, BUFSZ, fp)) {
                impossible("can't read 'data' file");
                goto checkfile_done;
            } else if (sscanf(buf, "%8lx\n", &txt_offset) < 1
                       || txt_offset == 0L)
                goto bad_data_file;

            /* look for the appropriate entry */
            while (dlb_fgets(buf, BUFSZ, fp)) {
                if (*buf == '.')
                    break; /* we passed last entry without success */

                if (digit(*buf)) {
                    /* a number indicates the end of current entry */
                    skipping_entry = FALSE;
                } else if (!skipping_entry) {
                    if (!(ep = strchr(buf, '\n')))
                        goto bad_data_file;
                    (void) strip_newline((ep > buf) ? ep - 1 : ep);
                    /* if we match a key that begins with "~", skip
                       this entry */
                    chk_skip = (*buf == '~') ? 1 : 0;
                    encycl_matched = (char *) 0;
                    if (pass == 0) {
                        if (pmatch(&buf[chk_skip], dbase_str_with_material))
                            encycl_matched = dbase_str_with_material;
                        else if (pmatch(&buf[chk_skip], dbase_str))
                            encycl_matched = dbase_str;
                    } else if (pass == 1 && alt
                               && pmatch(&buf[chk_skip], alt)) {
                        encycl_matched = alt;
                    }
                    if (encycl_matched) {
                        if (chk_skip) {
                            skipping_entry = TRUE;
                            continue;
                        } else {
                            found_in_file = TRUE;
                            Strcpy(matcher, buf);
                            if (pass == 1)
                                pass1found_in_file = TRUE;
                            break;
                        }
                    }
                }
            }

            /* database entry should exist, now find where it is */
            if (found_in_file) {
                /* skip over other possible matches for the info */
                do {
                    if (!dlb_fgets(buf, BUFSZ, fp))
                        goto bad_data_file;
                } while (!digit(*buf));
                if (sscanf(buf, "%ld,%d\n", &entry_offset, &entry_count) < 2)
                    goto bad_data_file;
                fseekoffset = (long) txt_offset + entry_offset;
                if (pass == 1)
                    pass1offset = fseekoffset;
                else if (fseekoffset == pass1offset)
                    goto checkfile_done;
            }

            /* monster lookup: try to parse as a monster
             * use dbase_str_with_material here; if it differs from
             * dbase_str, then it's likely that dbase_str stripped off the
             * "iron" from "iron golem" or something. */
            if (!lookat_mon) {
                pm = (struct permonst *) 0; /* just to be safe */
                if (!object_not_monster(dbase_str_with_material)) {
                    int mndx = name_to_mon(dbase_str_with_material,
                                           (int *) 0);

                    if (mndx != NON_PM)
                        pm = &mons[mndx];
                }
            }

            /* artifact lookup: try to parse as an artifact name first */
            artinum = name_to_arti(dbase_str);
            if (artinum == 0)
                artinum = name_to_arti(dbase_str_with_material);

            /* object lookup: if artifact found, use its base type;
             * otherwise try to parse as an object */
            if (artinum > 0) {
                const struct artifact *arti = get_artilist_entry(artinum);

                otyp = arti ? arti->otyp : STRANGE_OBJECT;
            } else {
                otyp = name_to_otyp(dbase_str_with_material);
                if (otyp == STRANGE_OBJECT)
                    otyp = name_to_otyp(dbase_str);
            }

            /* a picked-from-the-map or inventory artifact arrives as
               "<base item> named <artifact>", so on the alternate-
               description pass the artifact name is 'alt'; a player can
               #name an unrelated object after an artifact, so the base
               types must agree (an unidentified base item parses as no
               object at all and is accepted); "called" names label a
               whole object type and never mean the artifact */
            if (artinum == 0 && pass == 1 && alt && alt != givenname) {
                int altnum = name_to_arti(alt);
                const struct artifact *arti;

                arti = (altnum > 0) ? get_artilist_entry(altnum)
                                    : (const struct artifact *) 0;
                if (arti && (otyp == STRANGE_OBJECT || arti->otyp == otyp)) {
                    artinum = altnum;
                    otyp = arti->otyp;
                }
            }

            /* prompt for more info (if using whatis to navigate the map),
               but only when there is something to show */
            yes_to_moreinfo = FALSE;
            if (!user_typed_name && !without_asking
                && (found_in_file
                    || (!data_shown && flags.lookup_data
                        && (pm || otyp != STRANGE_OBJECT)))) {
                char *entrytext = pass ? alt : dbase_str;
                char question[QBUFSZ];

                Strcpy(question, "More info about \"");
                /* +2 => length of "\"?" */
                copynchars(eos(question), entrytext,
                           (int) (sizeof question - 1
                                  - (strlen(question) + 2)));
                Strcat(question, "\"?");
                if (y_n(question) == 'y')
                    yes_to_moreinfo = TRUE;
            }

            /* finally, put the appropriate information into a window */
            if (user_typed_name || without_asking || yes_to_moreinfo) {
                if (!found_in_file
                    && (data_shown || (!pm && otyp == STRANGE_OBJECT)
                        || !flags.lookup_data)) {
                    if (((user_typed_name && pass == 0
                          && !pass1found_in_file) || yes_to_moreinfo)
                        && !data_shown)
                        pline(
                          "You don't have any information on those things.");
                    /* don't print anything otherwise; we don't want it to
                     * e.g. print a database entry and then print the above
                     * message. */
                } else {
                    boolean do_obj_lookup = FALSE, do_mon_lookup = FALSE;

                    /* something will be shown; the silent probe from the
                       item-action menu only needs to know that much */
                    res = TRUE;
                    if (ia_checking)
                        goto checkfile_done;

                    if (pm) {
                        do_mon_lookup = TRUE;
                        if (!lookat_mon && otyp != STRANGE_OBJECT) {
                            /* found matches for both and player is NOT
                             * looking at a monster; ask which they want to
                             * see */
                            pline("That matches both a monster and an object.");
                            if (y_n("Show the monster information?") != 'y') {
                                do_obj_lookup = TRUE;
                                do_mon_lookup = FALSE;
                            }
                        }
                    } else if (otyp != STRANGE_OBJECT) {
                        do_obj_lookup = TRUE;
                    }
                    datawin = create_nhwindow(NHW_MENU);

                    if (!flags.lookup_data || data_shown) {
                        ; /* nothing to generate, or already shown */
                    } else if (do_obj_lookup) { /* object lookup info */
                        if (artinum > 0) {
                            add_arti_info(datawin, artinum);
                            putstr(datawin, 0, "");
                        }
                        add_obj_info(datawin, otyp);
                        putstr(datawin, 0, "");
                    /* secondary to object lookup because there are some
                     * monsters whose names are substrings of objects, like
                     * "skeleton" and "skeleton key". */
                    } else if (do_mon_lookup) { /* monster lookup info */
                        boolean withheld = FALSE;

                        if (!wizard && (pm == &mons[PM_SHAMBLING_HORROR])
                            && svm.mvitals[PM_SHAMBLING_HORROR].died < 1)
                            withheld = TRUE; /* no freebies until killed */
                        else if (is_rider(pm) && lookat_mon)
                            withheld = TRUE; /* no stats via farlook */
                        else
                            add_mon_info(datawin, pm);
                        if (is_were(pm) && pm != &mons[PM_RAT_KING]) {
                            /* also do the alternate form */
                            putstr(datawin, 0, "");
                            add_mon_info(datawin,
                                         &mons[counter_were(monsndx(pm))]);
                        }
                        if (!withheld)
                            putstr(datawin, 0, "");
                    }

                    /* encyclopedia entry */
                    if (found_in_file) {
                        char titlebuf[BUFSZ];

                        if (dlb_fseek(fp, fseekoffset, SEEK_SET) < 0) {
                            pline("? Seek error on 'data' file!");
                            goto checkfile_done;
                        }
                        Snprintf(titlebuf, sizeof titlebuf,
                                 "Encyclopedia entry for \"%s\""
                                 " (matched to \"%s\"):",
                                 encycl_matched, matcher);
                        putstr(datawin, ATR_BOLD, titlebuf);
                        putstr(datawin, ATR_NONE, "");

                        for (i = 0; i < entry_count; i++) {
                            /* room for 1-tab or 8-space prefix
                               + BUFSZ-1 + \0 */
                            char tabbuf[BUFSZ + 8], *tp;

                            if (!dlb_fgets(tabbuf, BUFSZ, fp))
                                goto bad_data_file;
                            tp = tabbuf;
                            if (!strchr(tp, '\n'))
                                goto bad_data_file;
                            (void) strip_newline(tp);
                            /* text in this file is indented with one tab
                               but someone modifying it might use spaces
                               instead */
                            if (*tp == '\t') {
                                ++tp;
                            } else if (*tp == ' ') {
                                /* remove up to 8 spaces (we expect 8-column
                                   tab stops but user might have them set at
                                   something else so we don't require it) */
                                do {
                                    ++tp;
                                } while (tp < &tabbuf[8] && *tp == ' ');
                            } else if (*tp) { /* empty lines are ok */
                                goto bad_data_file;
                            }
                            /* if a tab after the leading one is found,
                               convert tabs into spaces; the attributions
                               at the end of quotes typically have them */
                            if (strchr(tp, '\t') != 0)
                                (void) tabexpand(tp);
                            putstr(datawin, 0, tp);
                        }
                    }
                    display_nhwindow(datawin, FALSE);
                    destroy_nhwindow(datawin), datawin = WIN_ERR;
                    data_shown = TRUE;
                }
            }
        }
    }
    goto checkfile_done; /* skip error feedback */

 bad_data_file:
    impossible("'data' file in wrong format or corrupted");
 checkfile_done:
    if (datawin != WIN_ERR)
        destroy_nhwindow(datawin);
    (void) dlb_fclose(fp);
    return res;
}

/* extracted from do_screen_description() */
staticfn int
add_cmap_descr(
    int found,          /* number of matching descriptions so far */
    int idx,            /* cmap index into defsyms[] */
    int glyph,          /* map glyph of screen symbol being described;
                         * anything other than NO_GLYPH implies 'looked' */
    int article,        /* 0: (none), 1: a/an, 2: the */
    coord cc,           /* map location */
    const char *x_str,  /* description of defsyms[idx] */
    const char *prefix, /* text to insert in front of first match */
    boolean *hit_trap,  /* input/output: True if a trap has been described */
    const char **firstmatch, /* output: pointer to 1st matching description */
    char *out_str)      /* input/output: current description gets appended */
{
    char *mbuf = NULL;
    const char *p;
    int absidx = abs(idx);

    if (glyph == NO_GLYPH) {
        /* use x_str [almost] as-is */
        if (!strcmp(x_str, "water")) {
            /* duplicate some transformations performed by waterbody_name() */
            if (idx == S_pool)
                x_str = "pool of water";
            else if (idx == S_water)
                x_str = !Is_waterlevel(&u.uz) ? "wall of water"
                                              : "limitless water";
        }
        if (absidx == S_pool)
            idx = S_pool;
    } else if (absidx == S_pool || idx == S_water
               || idx == S_lava || idx == S_lavawall || idx == S_ice) {
        /* replace some descriptions (x_str) with waterbody_name() */
        schar save_ltyp = levl[cc.x][cc.y].typ;
        long save_prop = EHalluc_resistance;

        /* grab a scratch buffer we can safely return (via *firstmatch
           when applicable) */
        mbuf = mon_nam(&gy.youmonst);

        if (absidx == S_pool) {
            levl[cc.x][cc.y].typ = (idx == S_pool) ? POOL : MOAT;
            idx = S_pool; /* force fake negative moat value to be positive */
        } else {
            /* we might be examining a pool location but trying to match
               water or lava; override the terrain with what we're matching
               because that's what waterbody_name() bases its result on;
               it's not pool so must be one of water/lava/ice to get here */
            levl[cc.x][cc.y].typ = (idx == S_water) ? WATER
                                   : (idx == S_lava) ? LAVAPOOL
                                     : (idx == S_lavawall) ? LAVAWALL
                                       : ICE;
        }
        EHalluc_resistance = 1;
        Strcpy(mbuf, waterbody_name(cc.x, cc.y));
        EHalluc_resistance = save_prop;
        levl[cc.x][cc.y].typ = save_ltyp;

        /* shorten the feedback for farlook/quicklook: "pool or ..." */
        if (!strcmp(mbuf, "pool of water"))
            mbuf[4] = '\0';
        else if (!strcmp(mbuf, "molten lava"))
            Strcpy(mbuf, "lava");
        x_str = mbuf;
        /* avoid "an ice" and so forth; "a pool", "a moat", and
           "a wall of ..." are grammatically correct but make
           "a pool or a moat or a wall of water" become too verbose */
        article = !(!strncmp(x_str, "water", 5)
                    || !strncmp(x_str, "ice", 3)
                    || !strncmp(x_str, "pool", 4)
                    || !strncmp(x_str, "moat", 4)
                    || !strncmp(x_str, "lava", 4)
                    || !strncmp(x_str, "swamp", 5)
                    || !strncmp(x_str, "molten", 6)
                    || !strncmp(x_str, "shallow", 7)
                    || !strncmp(x_str, "limitless", 9)
                    || !strncmp(x_str, "wall of lava", 12)
                    || !strncmp(x_str, "wall of water", 13)
                    /* ice while hallucinating */
                    || !strncmp(x_str, "frozen", 6)
                    /* thawing ice ("solid ice", "thin ice", &c) */
                    || ((p = strchr(x_str, ' ')) != 0 && !strcmpi(p, " ice"))
                    );
    }

    if (!found) {
        /* this is the first match */
        if (is_cmap_trap(idx) && idx != S_vibrating_square) {
            Sprintf(out_str, "%sa trap", prefix);
            *hit_trap = TRUE;
        } else {
            Sprintf(out_str, "%s%s", prefix, (article == 2) ? the(x_str)
                                             : (article == 1) ? an(x_str)
                                               : x_str);
        }
        *firstmatch = x_str;
        found = 1;
    } else if (!(*hit_trap && is_cmap_trap(idx))
               && !(found >= 3 && is_cmap_drawbridge(idx))
               /* don't mention vibrating square outside of Gehennom
                  unless this happens to be one (hallucination?) */
               && (idx != S_vibrating_square || Inhell
                   || (glyph_is_trap(glyph)
                       && glyph_to_trap(glyph) == VIBRATING_SQUARE))) {
        /* append unless out_str already contains the string to append */
        found += append_str(out_str, (article == 2) ? the(x_str)
                                     : (article == 1) ? an(x_str)
                                       : x_str);
        if (is_cmap_trap(idx) && idx != S_vibrating_square)
            *hit_trap = TRUE;
    }
    return found;
}

/* for do_screen_description(): when a Unicode symset is in use, find the
   symbols that look the same as this glyph on the screen; returns FALSE if
   showsyms[] can tell */
staticfn boolean
find_lookalikes(const glyph_info *glyphinfo, boolean *alike)
{
#ifdef ENHANCED_SYMBOLS
    /* the Rogue level doesn't show the characters that glyphmap[] has; while
       the dumplog is written, the default symbols are in use */
    if ((windowprocs.wincap2 & WC2_U_UTF8STR) != 0 && SYMHANDLING(H_UTF8)
        && !Is_rogue_level(&u.uz)) {
        symbols_drawn_as(glyphinfo->gm.u ? glyphinfo->gm.u->utf32ch
                                         : (uint32) (uchar) glyphinfo->ttychar,
                         alike);
        return TRUE;
    }
#else
    nhUse(glyphinfo);
    nhUse(alike);
#endif
    return FALSE;
}

/* is_swallow_sym() for what find_lookalikes() has found */
staticfn boolean
any_swallow_sym(const boolean *alike)
{
    int i;

    for (i = S_sw_tl; i <= S_sw_br; i++)
        if (alike[i + SYM_OFF_P])
            return TRUE;
    return FALSE;
}

int
do_screen_description(
    coord cc, boolean looked,
    int sym, char *out_str,
    const char **firstmatch,
    struct permonst **for_supplement)
{
    static const char mon_interior[] = "the interior of a monster",
                      unreconnoitered[] = "unreconnoitered";
    static char look_buf[BUFSZ];
    char prefix[BUFSZ];
    int i, j, alt_i, glyph = NO_GLYPH,
        skipped_venom = 0, found = 0; /* count of matching syms found */
    boolean hit_trap, need_to_look = FALSE,
            submerged = (Underwater && !Is_waterlevel(&u.uz)
                         && !See_underwater),
            hallucinate = (Hallucination && !program_state.gameover);
    const char *x_str;
    nhsym tmpsym;
    glyph_info glyphinfo = nul_glyphinfo;
    /* with a Unicode symset 'sym' isn't what is on the screen, so go by the
       symbols that look like the one there */
    boolean alike[SYM_MAX], by_looks = FALSE;
    boolean overridden = FALSE; /* once is enough, or an override that is the
                                 * same as what it stands for never ends */

/* is showsyms[idx] a match?  When asked about a typed character, 'defch', the
   default one, is what counts */
#define sym_matches(idx, defch) \
    (by_looks ? alike[idx] : (sym == (looked ? gs.showsyms[idx] : (defch))))

    if (looked) {
        glyph = glyph_at(cc.x, cc.y);
        /* Convert glyph at selected position to a symbol for use below;
           during the HTML dump the overrides are gone already */
        map_glyphinfo(cc.x, cc.y, glyph,
                      iflags.in_dumplog ? MG_FLAG_NOOVERRIDE
                                        : MG_FLAG_NORMAL, &glyphinfo);
        sym = glyphinfo.ttychar;
        by_looks = find_lookalikes(&glyphinfo, alike);
        Sprintf(prefix, "%s        ", encglyph(glyphinfo.glyph));
    } else
        Sprintf(prefix, "%c        ", sym);

    /*
     * Check all the possibilities, saving all explanations in a buffer.
     * When all have been checked then the string is printed.
     */

    /*
     * Handle restricted vision range (limited to adjacent spots when
     * swallowed or underwater) cases first.
     *
     * 3.6.0 listed anywhere on map, other than self, as "interior
     * of a monster" when swallowed, and non-adjacent water or
     * non-water anywhere as "dark part of a room" when underwater.
     * "unreconnoitered" is an attempt to convey "even if you knew
     * what was there earlier, you don't know what is there in the
     * current circumstance".
     *
     * (Note: 'self' will always be visible when swallowed so we don't
     * need special swallow handling for <ux,uy>.
     * Another note: for '#terrain' without monsters, u.uswallow and
     * submerged will always both be False and skip this code.)
     */
    x_str = 0;
    if (!looked) {
        ; /* skip special handling */
    } else if (((u.uswallow || submerged) && !next2u(cc.x, cc.y))
               /* detection showing some category, so mostly background */
               || ((iflags.terrainmode & (TER_DETECT | TER_MAP)) == TER_DETECT
                   && glyph == cmap_to_glyph(S_stone))) {
        x_str = unreconnoitered;
        need_to_look = FALSE;
    } else if (by_looks ? any_swallow_sym(alike) : is_swallow_sym(sym)) {
        x_str = mon_interior;
        need_to_look = TRUE; /* for specific monster type */
    }
    if (x_str) {
        /* we know 'found' is zero here, but guard against some other
           special case being inserted ahead of us someday */
        if (!found) {
            Sprintf(out_str, "%s%s", prefix, x_str);
            *firstmatch = x_str;
            found++;
        } else {
            found += append_str(out_str, x_str); /* not 'an(x_str)' */
        }
        /* for is_swallow_sym(), we want to list the current symbol's
           other possibilities (wand for '/', throne for '\\', &c) so
           don't jump to the end for the x_str==mon_interior case */
        if (x_str == unreconnoitered) {
            by_looks = FALSE; /* lookat() would tell */
            goto didlook;
        }
    }

 check_monsters:
    /* Check for monsters */
    if (!iflags.terrainmode || (iflags.terrainmode & TER_MON) != 0) {
        for (i = 1; i < MAXMCLASSES; i++) {
            if (i == S_invisible)  /* avoid matching on this */
                continue;
            if (sym_matches(i + SYM_OFF_M, def_monsyms[i].sym)
                && def_monsyms[i].explain && *def_monsyms[i].explain) {
                need_to_look = TRUE;
                if (!found) {
                    Sprintf(out_str, "%s%s",
                            prefix, an(def_monsyms[i].explain));
                    *firstmatch = def_monsyms[i].explain;
                    found++;
                } else {
                    found += append_str(out_str, an(def_monsyms[i].explain));
                }
            }
        }
        /* handle '@' as a special case if it refers to you and you're
           playing a character which isn't normally displayed by that
           symbol; firstmatch is assumed to already be set for '@' */
        if ((looked ? (sym_matches(S_HUMAN + SYM_OFF_M, 0)
                       && u_at(cc.x, cc.y))
                    : (sym == def_monsyms[S_HUMAN].sym && !flags.showrace))
            && !(Race_if(PM_HUMAN) || Race_if(PM_ELF)
                 || Race_if(PM_DROW) || Race_if(PM_AASIMAR)) && !Upolyd)
            found += append_str(out_str, "you"); /* tack on "or you" */
    }

    /* Now check for objects */
    if (!iflags.terrainmode || (iflags.terrainmode & TER_OBJ) != 0) {
        const char *oc_ptr;
        const nhsym *ov = Is_rogue_level(&u.uz) ? go.ov_rogue_syms
                                                : go.ov_primary_syms;
        nhsym bouldersym;
        boolean like_boulder;

        /* when asked about a typed character, one that the player has given
           to boulders counts too; see get_othersym() */
        bouldersym = ov[SYM_BOULDER + SYM_OFF_X];
        if (!bouldersym)
            bouldersym = ov[ROCK_CLASS + SYM_OFF_O];
        if (!bouldersym)
            bouldersym = def_oc_syms[ROCK_CLASS].sym;
        like_boulder = sym_matches(SYM_BOULDER + SYM_OFF_X, bouldersym);

        for (i = 1; i < MAXOCLASSES; i++) {
            if ((i != ROCK_CLASS)
                ? sym_matches(i + SYM_OFF_O, def_oc_syms[i].sym)
                /* ROCK_CLASS is complicated; statues are displayed as the
                   monster they depict rather than as S_rock; boulders might
                   be displayed as a custom symbol rather than as S_rock */
                : (glyph_is_statue(glyph) || like_boulder)) {
                oc_ptr = def_oc_syms[i].explain;
                /* for added fun, engravings are shown with the same symbol
                   as S_rock which is why we want to shorten this */
                if (i == ROCK_CLASS && !strcmp(oc_ptr, "boulder or statue")) {
                    if (like_boulder)
                        oc_ptr = "boulder"; /* discard "or statue" */
                    else if (glyph_is_statue(glyph))
                        oc_ptr = "statue"; /* discard "boulder or" */
                    else if (looked)
                        continue; /* discard both */
                }
                need_to_look = TRUE;
                if (looked && i == VENOM_CLASS) {
                    skipped_venom++;
                    continue;
                }
                if (!found) {
                    Sprintf(out_str, "%s%s", prefix, an(oc_ptr));
                    /* note: if the value assigned to *firstmatch ever
                       becomes dynamically constructed, it will need to be
                       copied into a static buffer; as of now, all alternate
                       values are string literals and implicitly static */
                    *firstmatch = oc_ptr;
                    found++;
                } else {
                    found += append_str(out_str, an(oc_ptr));
                }
            }
        }
    }

    if (by_looks ? alike[SYM_INVISIBLE + SYM_OFF_X]
                 : (sym == DEF_INVISIBLE)) {
        /* for active clairvoyance, use alternate "unseen creature" */
        boolean usealt = (EDetect_monsters & I_SPECIAL) != 0L;
        const char *unseen_explain = (usealt || Blind) ? altinvisexplain
                                                       : invisexplain;

        if (!found) {
            Sprintf(out_str, "%s%s", prefix, an(unseen_explain));
            *firstmatch = unseen_explain;
            found++;
        } else {
            found += append_str(out_str, an(unseen_explain));
        }
    }
    if ((glyph && glyph_is_nothing(glyph))
        || (looked && sym_matches(SYM_NOTHING + SYM_OFF_X, 0))) {
        x_str = "the dark part of a room";
        if (!found) {
            Sprintf(out_str, "%s%s", prefix, x_str);
            *firstmatch = x_str;
            found++;
        } else {
            found += append_str(out_str, x_str);
        }
    }
    if ((glyph && glyph_is_unexplored(glyph))
        || (looked && sym_matches(SYM_UNEXPLORED + SYM_OFF_X, 0))) {
        x_str = "unexplored";
        if (submerged)
            x_str = "land"; /* replace "unexplored" */
        if (!found) {
            Sprintf(out_str, "%s%s", prefix, x_str);
            *firstmatch = x_str;
            found++;
        } else {
            found += append_str(out_str, x_str);
        }
    }
    /* Now check for graphics symbols */
    for (hit_trap = FALSE, i = 0; i < MAXPCHARS; i++) {
        /*
         * Index hackery:  we want
         *   "pool or moat or wall of water or lava or wall of lava"
         * rather than
         *   "pool or moat or lava or wall of lava or wall of water"
         * but S_lava comes before S_water so 'i' reaches it sooner.
         * Use 'alt_i' for the rest of the loop to behave as if their
         * places were swapped.
         * This was much simpler when it just exchanged water and lava.
         * Now it rotates water to the first of (lava, lavawall, water)
         * lava to the middle of (lava, lavawall, water), and lavawall
         * to last of (lava, lavawall, water); other values are used
         * as-is.
         * If S_water (and corresponding tile) were renumbered, this
         * hackery could go away.
         */
        alt_i = (i == S_lava) ? S_water /* do water first (of these 3) */
                : (i == S_lavawall) ? S_lava /* process lava second */
                  : (i == S_water) ? S_lavawall /* and wall of lava third */
                    : i; /* other; handle in defsyms[] order */
        x_str = defsyms[alt_i].explanation;
        /* cmap includes beams, shield effects, swallow boundaries, and
           explosions; skip all of those */
        if (!*x_str)
            continue;

        if (sym_matches(alt_i + SYM_OFF_P, defsyms[alt_i].sym)) {
            int article; /* article==2 => "the", 1 => "an", 0 => (none) */

            /* check if dark part of a room was already included above */
            if (alt_i == S_darkroom && glyph && glyph_is_nothing(glyph))
                continue;

            /* magic chest shares '(' with tools; skip it for the generic
               symbol query, but name it when looking right at one and
               nothing else explained the spot */
            if (alt_i == S_magic_chest
                && !(looked && !found
                     && glyph == cmap_to_glyph(S_magic_chest)))
                continue;

            /* avoid "an unexplored", "an stone", "an air", "a grass",
               "a floor of a room", "a dark part of a room" */
            article = strstri(x_str, " of a room") ? 2
                      : !(alt_i == S_stone
                          || strcmp(x_str, "air") == 0
                          || strcmp(x_str, "land") == 0
                          || strcmp(x_str, "grass") == 0
                          || strcmp(x_str, "sand") == 0
                          || strcmp(x_str, "shallow water") == 0
                          || strcmp(x_str, "sewage") == 0);

            found = add_cmap_descr(found, alt_i, glyph, article,
                                   cc, x_str, prefix,
                                   &hit_trap, firstmatch, out_str);
            if (alt_i == S_pool) {
                /* "pool of water" and "moat" use the same symbol and glyph
                   but have different descriptions; when handling pool, add
                   it a second time for moat but pass an alternate symbol;
                   skip incrementing 'found' to avoid "can be many things" */
                (void) add_cmap_descr(found, -S_pool, glyph, 1,
                                      cc, "moat", prefix,
                                      &hit_trap, firstmatch, out_str);
                need_to_look = TRUE;
            }

            if (alt_i == S_altar || is_cmap_trap(alt_i)
                || (hallucinate && (alt_i == S_water /* S_pool already done */
                                    || alt_i == S_lava
                                    || alt_i == S_lavawall
                                    || alt_i == S_ice))
                || alt_i == S_engroom || alt_i == S_engrcorr
                || alt_i == S_grave /* 'need_to_look' to report engraving */
                /* magic chest: lookat() reports its lock state */
                || alt_i == S_magic_chest
                /* a non-wood door: lookat() names its material */
                || (looked && is_cmap_door(alt_i)
                    && door_material(&levl[cc.x][cc.y]) != WOOD))
                need_to_look = TRUE;
        }
    }

    /* Now check for warning symbols */
    for (i = 1; i < WARNCOUNT; i++) {
        x_str = def_warnsyms[i].explanation;
        if (by_looks ? alike[i + SYM_OFF_W]
                     : (sym == (looked ? gw.warnsyms[i]
                                       : def_warnsyms[i].sym))) {
            if (!found) {
                Sprintf(out_str, "%s%s", prefix, x_str);
                *firstmatch = x_str;;
                found++;
            } else {
                found += append_str(out_str, x_str);
            }
            /* Kludge: warning trumps boulders on the display.
               Reveal the boulder too or player can get confused */
            if (looked && sobj_at(BOULDER, cc.x, cc.y)) {
                /* append_str() may already have filled out_str */
                (void) strncat(out_str, " co-located with a boulder",
                               BUFSZ - 1 - strlen(out_str));
            }
            break; /* out of for loop*/
        }
    }

    /* if we ignored venom and list turned out to be short, put it back */
    if (skipped_venom && found < 2) {
        x_str = def_oc_syms[VENOM_CLASS].explain;
        if (!found) {
            Sprintf(out_str, "%s%s", prefix, an(x_str));
            *firstmatch = x_str;
            found++;
        } else {
            found += append_str(out_str, an(x_str));
        }
    }

    /* Finally, handle some optional overriding symbols */
    for (j = SYM_OFF_X; j < SYM_MAX; ++j) {
        if (j == SYM_INVISIBLE + SYM_OFF_X || j == SYM_BOULDER + SYM_OFF_X)
            continue;       /* already handled above */
        tmpsym = Is_rogue_level(&u.uz) ? go.ov_rogue_syms[j]
                                       : go.ov_primary_syms[j];
        if (tmpsym && sym == tmpsym && !overridden) {
            switch (j) {
#if 0
            case SYM_BOULDER + SYM_OFF_X: {
                static const char boulder[] = "boulder";

                if (!found) {
                    *firstmatch = boulder;
                    Sprintf(out_str, "%s%s", prefix, an(*firstmatch));
                    found++;
                } else {
                    found += append_str(out_str, boulder);
                }
                break;
            }
#endif
            case SYM_PET_OVERRIDE + SYM_OFF_X:
                if (looked) {
                    overridden = TRUE;
                    /* convert to symbol without override in effect */
                    map_glyphinfo(cc.x, cc.y, glyph, MG_FLAG_NOOVERRIDE,
                                  &glyphinfo);
                    sym = glyphinfo.ttychar;
                    by_looks = find_lookalikes(&glyphinfo, alike);
                    goto check_monsters;
                }
                break;
            case SYM_HERO_OVERRIDE + SYM_OFF_X:
                overridden = TRUE;
                sym = gs.showsyms[S_HUMAN + SYM_OFF_M];
                by_looks = FALSE;
                goto check_monsters;
            }
        }
    }

    /*
     * If we are looking at the screen, follow multiple possibilities or
     * an ambiguous explanation by something more detailed.
     */

    if (found > 4)
        /* 3.6.3: this used to be "That can be many things" (without prefix)
           which turned it into a sentence that lacked its terminating period;
           we could add one below but reinstating the prefix here is better */
        Sprintf(out_str, "%scan be many things", prefix);

 didlook:
    if (looked) {
        struct permonst *pm = (struct permonst *) 0;
        /* one explanation is enough unless lookat() has something to add,
           such as which cloud it is or that the stairs are blocked */
        boolean only_if_more = (by_looks && found == 1 && !need_to_look
                                && glyph_is_cmap(glyph));

        if (found > 1 || need_to_look || only_if_more) {
            char monbuf[BUFSZ];
            char temp_buf[BUFSZ];

            pm = lookat(cc.x, cc.y, look_buf, monbuf);
            if (pm && for_supplement)
                *for_supplement = pm;
            if (!strcmp(look_buf, "ice"))
                (void) ice_descr(cc.x, cc.y, look_buf);
            if (!strcmp(look_buf, "staircase down")
                && on_level(&u.uz, &qstart_level) && !ok_to_quest())
                Strcpy(look_buf, "blocked staircase down");

            if (only_if_more && (look_buf[0] == '\0'
                                 || !strcmp(look_buf, *firstmatch)))
                goto described;
            if (look_buf[0] != '\0')
                *firstmatch = look_buf;
            if (*(*firstmatch)) {
                /* an object's look_buf[] description can fill BUFSZ */
                Snprintf(temp_buf, sizeof temp_buf, " (%s", *firstmatch);
                (void) add_quoted_engraving(cc.x, cc.y, temp_buf, FALSE);
                {
                    /* leave room for ')' within what out_str can take */
                    int room = BUFSZ - 2 - (int) strlen(out_str);

                    if ((int) strlen(temp_buf) > room)
                        temp_buf[max(room, 0)] = '\0';
                }
                Strcat(temp_buf, ")");
                (void) strncat(out_str, temp_buf,
                               BUFSZ - strlen(out_str) - 1);
#ifdef __POWERPC__
		out_str[BUFSZ - 1] = '\0';
#endif
		found = 1; /* we have something to look up */
            }
            if (monbuf[0]) {
                Snprintf(temp_buf, sizeof temp_buf, " [seen: %s]", monbuf);
                (void) strncat(out_str, temp_buf,
                               BUFSZ - strlen(out_str) - 1);
            }
        }
 described:
        /* is the described spot lit or dark */
        if (found && glyph_is_monster(glyph)) {
            /* only while a creature is actually there; a remembered
               creature glyph must not reveal the spot's current state */
            if (m_at(cc.x, cc.y) != 0 || u_at(cc.x, cc.y))
                append_spot_lighting(out_str, cc.x, cc.y, TRUE);
        } else if (found
                   && (glyph_is_cmap(glyph) || glyph_is_object(glyph))
                   /* skip the stone glyph so detection browsing stays
                      quiet about spots it deliberately describes as
                      unreconnoitered */
                   && glyph != cmap_to_glyph(S_stone)) {
            append_spot_lighting(out_str, cc.x, cc.y, FALSE);
        }
    }

    return found;
#undef sym_matches
}

/* when farlook is reporting on an engraving, include its text */
staticfn boolean
add_quoted_engraving(
    coordxy x, coordxy y,
    char *buf,
    boolean force) /* True: '/e' or '/E', False: '//' or ';' */
{
    char temp_buf[BUFSZ];
    struct engr *ep = engr_at(x, y);
    boolean floorengr = !strcmp(buf, " (engraving"),
            headstone = !strcmp(buf, " (grave");

    /*
     * If there is no engraving here, there's nothing to do; just return.
     *
     * When buf[] is " (engraving" or " (grave" then we're looking at an
     * engraving and we'll add its text.  Caller supplies the closing paren.
     *
     * If buf[] contains anything else, we're looking at something (monster
     * or object) that happens to be on top of an engraving, so we won't
     * append the engraving text.
     */
    if (!ep)
        return FALSE;

    if (!floorengr && !headstone && !force)
        return FALSE;

    if (ep->eread)
        Snprintf(temp_buf, sizeof temp_buf, " with %s: \"%s\"",
                 headstone ? "headstone reading" : "remembered text",
                 ep->engr_txt[remembered_text]);
    else
        Snprintf(temp_buf, sizeof temp_buf, " %s you haven't read",
                 headstone ? "whose headstone" : "that");

    (void) strncat(buf, temp_buf, BUFSZ - strlen(buf) - 1);
    return TRUE;
}

/* also used by getpos hack in getpos.c */
const char what_is_a_location[] = "a monster, object or location";

int
do_look(int mode, coord *click_cc)
{
    boolean quick = (mode == 1); /* use cursor; don't search for "more info" */
    boolean clicklook = (mode == 2); /* right mouse-click method */
    char out_str[BUFSZ] = DUMMY;
    struct _cmd_queue cq, *cmdq;
    const char *firstmatch = 0;
    struct permonst *pm = 0, *supplemental_pm = 0;
    int i = '\0', ans = 0;
    int sym;              /* typed symbol or converted glyph */
    int found;            /* count of matching syms found */
    coord cc;             /* screen pos of unknown glyph */
    boolean save_verbose; /* saved value of flags.verbose */
    boolean from_screen;  /* question from the screen */
    int clr = NO_COLOR;

    cc.x = 0;
    cc.y = 0;

    /* ^A: an answer to "More info?" is no choice of what to look at */
    (void) cmdq_skip_answers();
    if ((cmdq = cmdq_pop()) != 0) {
        cq = *cmdq;
        free((genericptr_t) cmdq);
        if (cq.typ == CMDQ_KEY)
            i = cq.key;
        else
            cmdq_clear(CQ_CANNED);
        goto dowhatiscmd;
    }

    if (!clicklook) {
        if (quick) {
            i = 'y';
        } else {
            menu_item *pick_list = (menu_item *) 0;
            winid win;
            anything any;

            any = cg.zeroany;
            win = create_nhwindow(NHW_MENU);
            start_menu(win, MENU_BEHAVE_STANDARD);

            /*
             * Originally this was just a y|n question about whether to
             * use the cursor or to type a word.  When other choices were
             * added, it was changed to be a menu.  Using 'y' and 'n' as
             * unshown accelerators keeps backwards compatibility with
             * the old y|n behavior.
             *
             * Initially the menu included a third choice and always used
             * 'a', 'b', and 'c'.  Then it was changed to be controlled by
             * the 'lootabc' option instead, defaulting to '/', 'i', '?'
             * when that's false.  Eventually additional entries have been
             * introduced.
             *
             * When lootabc is set, abandon the 'y'|'n' compatibility in
             * favor of newer '/' and '?' compatibility instead.
             */

            any.a_char = '/';
            add_menu(win, &nul_glyphinfo, &any,
                     flags.lootabc ? 0 : any.a_char,
                     flags.lootabc ? '/' : 'y', ATR_NONE,
                     clr, "something on the map", MENU_ITEMFLAGS_NONE);
            any.a_char = 'i';
            add_menu(win, &nul_glyphinfo, &any,
                     /* [don't use 'i' as lootabc group accelerator because
                        it will make the regular 'i' choice inaccessible] */
                     flags.lootabc ? 0 : any.a_char, 0, ATR_NONE,
                     clr, "something you're carrying", MENU_ITEMFLAGS_NONE);
            any.a_char = '?';
            add_menu(win, &nul_glyphinfo, &any,
                     flags.lootabc ? 0 : any.a_char,
                     flags.lootabc ? '?' : 'n', ATR_NONE,
                     clr, "something else (by symbol or name)",
                     MENU_ITEMFLAGS_NONE);
            if (!u.uswallow && !Hallucination) {
                any = cg.zeroany;
                add_menu_str(win, "");
                /* these options work sensibly for swallowed case, but
                   there's no reason for player to use them then because
                   the swallowed display hides all applicable targets;
                   objects work fine when hallucinating, but screen
                   symbol/monster class letter doesn't match up with
                   bogus monster type, so suppress when hallucinating */
                any.a_char = 'm';
                add_menu(win, &nul_glyphinfo, &any,
                         flags.lootabc ? 0 : any.a_char,
                         flags.lootabc ? any.a_char : 0, ATR_NONE,
                         clr, "nearby monsters", MENU_ITEMFLAGS_NONE);
                any.a_char = 'M';
                add_menu(win, &nul_glyphinfo, &any,
                         flags.lootabc ? 0 : any.a_char,
                         flags.lootabc ? any.a_char : 0, ATR_NONE,
                         clr, "all monsters shown on map",
                         MENU_ITEMFLAGS_NONE);
                any.a_char = 'o';
                add_menu(win, &nul_glyphinfo, &any,
                         flags.lootabc ? 0 : any.a_char,
                         flags.lootabc ? any.a_char : 0, ATR_NONE,
                         clr, "nearby objects", MENU_ITEMFLAGS_NONE);
                any.a_char = 'O';
                add_menu(win, &nul_glyphinfo, &any,
                         flags.lootabc ? 0 : any.a_char,
                         flags.lootabc ? any.a_char : 0, ATR_NONE,
                         clr, "all objects shown on map",
                         MENU_ITEMFLAGS_NONE);
                any.a_char = 't';
                add_menu(win, &nul_glyphinfo, &any,
                         flags.lootabc ? 0 : any.a_char,
                         flags.lootabc ? any.a_char : '^', ATR_NONE,
                         clr, "nearby traps", MENU_ITEMFLAGS_NONE);
                any.a_char = 'T';
                add_menu(win, &nul_glyphinfo, &any,
                         flags.lootabc ? 0 : any.a_char,
                         flags.lootabc ? any.a_char : '\"', ATR_NONE,
                         clr, "all seen or remembered traps",
                         MENU_ITEMFLAGS_NONE);
                any.a_char = 'e';
                add_menu(win, &nul_glyphinfo, &any,
                         flags.lootabc ? 0 : any.a_char,
                         /* [don't use 'e' as lootabc group accelerator] */
                         flags.lootabc ? 0 : '`', ATR_NONE,
                         clr, "nearby engravings", MENU_ITEMFLAGS_NONE);
                any.a_char = 'E';
                add_menu(win, &nul_glyphinfo, &any,
                         flags.lootabc ? 0 : any.a_char,
                         flags.lootabc ? any.a_char : '|', ATR_NONE,
                         clr, "all seen or remembered engravings",
                         MENU_ITEMFLAGS_NONE);
            }
            end_menu(win, "What do you want to look at:");
            if (select_menu(win, PICK_ONE, &pick_list) > 0) {
                i = pick_list->item.a_char;
                free((genericptr_t) pick_list);
            }
            destroy_nhwindow(win);
        }

 dowhatiscmd:
        switch (i) {
        default:
        case 'q':
            return ECMD_OK;
        case 'y':
        case '/':
            from_screen = TRUE;
            sym = 0;
            cc.x = u.ux;
            cc.y = u.uy;
            break;
        case 'i':
          {
            char invlet;
            struct obj *invobj;

            invlet = display_inventory((const char *) 0, TRUE);
            if (!invlet || invlet == '\033')
                return ECMD_OK;
            *out_str = '\0';
            for (invobj = gi.invent; invobj; invobj = invobj->nobj)
                if (invobj->invlet == invlet) {
                    Strcpy(out_str, singular(invobj, xname));
                    break;
                }
            if (*out_str)
                (void) checkfile(out_str, (struct permonst *) 0,
                                 chkfilUsrTyped | chkfilDontAsk, (char *) 0);
            return ECMD_OK;
          }
        case '?':
            from_screen = FALSE;
            getlin("Specify what? (type the word)", out_str);
            if (strcmp(out_str, " ")) /* keep single space as-is */
                /* remove leading and trailing whitespace and
                   condense consecutive internal whitespace */
                mungspaces(out_str);
            if (out_str[0] == '\0' || out_str[0] == '\033')
                return ECMD_OK;

            if (out_str[1]) { /* user typed in a complete string */
                (void) checkfile(out_str, pm,  chkfilUsrTyped | chkfilDontAsk,
                                 (char *) 0);
                return ECMD_OK;
            }
            sym = out_str[0];
            break;
        case 'm':
            look_all(TRUE, TRUE); /* list nearby monsters */
            return ECMD_OK;
        case 'M':
            look_all(FALSE, TRUE); /* list all monsters */
            return ECMD_OK;
        case 'o':
            look_all(TRUE, FALSE); /* list nearby objects */
            return ECMD_OK;
        case 'O':
            look_all(FALSE, FALSE); /* list all objects */
            return ECMD_OK;
        case 't':
            look_traps(TRUE); /* list nearby traps */
            return ECMD_OK;
        case 'T':
            look_traps(FALSE); /* list all traps (visible or remembered) */
            return ECMD_OK;
        case 'e':
            look_engrs(TRUE); /* list nearby engravings */
            return ECMD_OK;
        case 'E':
            look_engrs(FALSE); /* list all engravings (visible|remembered) */
            return ECMD_OK;
        }
    } else { /* clicklook */
        cc.x = click_cc->x;
        cc.y = click_cc->y;
        sym = 0;
        from_screen = FALSE;
    }

    /* Save the verbose flag, we change it later. */
    save_verbose = flags.verbose;
    flags.verbose = flags.verbose && !quick;
    /*
     * The user typed one letter, or we're identifying from the screen.
     */
    do {
        /* Reset some variables. */
        pm = supplemental_pm = (struct permonst *) 0;
        out_str[0] = '\0';

        if (from_screen || clicklook) {
            if (from_screen) {
                if (flags.verbose)
                    pline("Please move the cursor to %s.",
                          what_is_a_location);
                else
                    pline("Pick %s.", what_is_a_location);

                ans = getpos(&cc, quick, what_is_a_location);
                if (ans < 0 || cc.x < 0)
                    break; /* done */
                flags.verbose = FALSE; /* only print long question once */
            }
        }

        found = do_screen_description(cc, (from_screen || clicklook), sym,
                                      out_str, &firstmatch, &supplemental_pm);

        /* Finally, print out our explanation. */
        if (found) {
            /* use putmixed() because there may be an encoded glyph present */
            putmixed(WIN_MESSAGE, 0, out_str);
#if defined(DUMPLOG) || defined (DUMPHTML) || defined(DUMPLOG_CORE)
            {
                char dmpbuf[BUFSZ];

                /* putmixed() bypasses pline() so doesn't write to DUMPLOG;
                   tty puts it into ^P recall, so it ought to be there;
                   DUMPLOG is plain text, so override graphics character;
                   at present, force space, but we ought to use defsyms[]
                   value for the glyph the graphics character came from */
                (void) decode_mixed(dmpbuf, out_str);
                if (dmpbuf[0] < ' ' || dmpbuf[0] >= 127) /* ASCII isprint() */
                    dmpbuf[0] = ' ';
                dumplogmsg(dmpbuf);
            }
#endif

            /* check the data file for information about this thing */
            if (found == 1 && ans != LOOK_QUICK && ans != LOOK_ONCE
                && (ans == LOOK_VERBOSE || (flags.help && !quick))
                && !clicklook) {
                char temp_buf[BUFSZ], supplemental_name[BUFSZ];

                supplemental_name[0] = '\0';
                Strcpy(temp_buf, firstmatch);
                (void) checkfile(temp_buf, supplemental_pm,
                                 (ans == LOOK_VERBOSE) ? chkfilDontAsk
                                                       : chkfilNone,
                                 supplemental_name);
                if (supplemental_pm)
                    do_supplemental_info(supplemental_name, supplemental_pm,
                                         (boolean) (ans == LOOK_VERBOSE));
            }
        } else {
            pline("I've never heard of such things.");
        }
    } while (from_screen && !quick && ans != LOOK_ONCE && !clicklook);

    flags.verbose = save_verbose;
    return ECMD_OK;
}

staticfn void
look_region_nearby(
    coordxy *lo_x, coordxy *lo_y,
    coordxy *hi_x, coordxy *hi_y, boolean nearby)
{
    *lo_y = nearby ? max(u.uy - BOLT_LIM, 0) : 0;
    *lo_x = nearby ? max(u.ux - BOLT_LIM, 1) : 1;
    *hi_y = nearby ? min(u.uy + BOLT_LIM, ROWNO - 1) : ROWNO - 1;
    *hi_x = nearby ? min(u.ux + BOLT_LIM, COLNO - 1) : COLNO - 1;
}

DISABLE_WARNING_FORMAT_NONLITERAL /* RESTORE is after do_supplemental_info() */

staticfn void
look_all(
    boolean nearby,  /* True => within BOLTLIM, False => entire map */
    boolean do_mons) /* True => monsters, False => objects */
{
    winid win;
    int glyph, count = 0;
    coordxy x, y, lo_x, lo_y, hi_x, hi_y;
    char lookbuf[BUFSZ], outbuf[BUFSZ];

    win = create_nhwindow(NHW_TEXT);
    look_region_nearby(&lo_x, &lo_y, &hi_x, &hi_y, nearby);
    for (y = lo_y; y <= hi_y; y++) {
        for (x = lo_x; x <= hi_x; x++) {
            lookbuf[0] = '\0';
            glyph = glyph_at(x, y);
            if (do_mons) {
                if (glyph_is_monster(glyph)) {
                    struct monst *mtmp;

                    if (u_at(x, y) && canspotself()) {
                        (void) self_lookat(lookbuf);
                        ++count;
                    } else if ((mtmp = m_at(x, y)) != 0) {
                        look_at_monster(lookbuf, (char *) 0, mtmp, x, y);
                        ++count;
                    }
                } else if (glyph_is_invisible(glyph)) {
                    /* remembered, unseen, creature */
                    Strcpy(lookbuf, invisexplain);
                    ++count;
                } else if (glyph_is_warning(glyph)) {
                    int warnindx = glyph_to_warning(glyph);

                    Strcpy(lookbuf, def_warnsyms[warnindx].explanation);
                    ++count;
                }
            } else { /* !do_mons */
                if (glyph_is_object(glyph)) {
                    look_at_object(lookbuf, x, y, glyph);
                    ++count;
                }
            }
            if (*lookbuf) {
                char coordbuf[20], which[12], cmode;

                cmode = (iflags.getpos_coords != GPCOORDS_NONE)
                           ? iflags.getpos_coords : GPCOORDS_MAP;
                if (count == 1) {
                    Strcpy(which, do_mons ? "monsters" : "objects");
                    if (nearby)
                        Sprintf(outbuf, "%s currently shown near %s:",
                                upstart(which),
                                (cmode != GPCOORDS_COMPASS)
                                  ? coord_desc(u.ux, u.uy, coordbuf, cmode)
                                  : !canspotself() ? "your position" : "you");
                    else
                        Sprintf(outbuf, "All %s currently shown on the map:",
                                which);
                    putstr(win, 0, outbuf);
                    /* hack alert! Qt watches a text window for any line
                       with 4 consecutive spaces and renders the window
                       in a fixed-width font it if finds at least one */
                    putstr(win, 0, "    "); /* separator */
                }
                (void) coord_desc(x, y, coordbuf, cmode);
                /* this format wrinkle makes the commas of <x,y> line up;
                   it isn't needed when all the y values have same number
                   of digits but looks better when there is a mixture of 1
                   and 2 digit values; done unconditionally because we
                   would need two passes over the map to determine whether
                   y width is uniform or a mixture; x width is not a factor
                   because the result gets right-justified by %8s; adding
                   a trailing space effectively pushes non-space text left */
                if (cmode == GPCOORDS_MAP && y < 10)
                    (void) strkitten(coordbuf, ' ');
                /* prefix: "coords  C  " where 'C' is mon or obj symbol */
                Sprintf(outbuf, (cmode == GPCOORDS_SCREEN) ? "%s  "
                                  : (cmode == GPCOORDS_MAP) ? "%8s  "
                                      : "%12s  ",
                        coordbuf);
                Sprintf(eos(outbuf), "%s  ", encglyph(glyph));
                /* guard against potential overflow */
                lookbuf[sizeof lookbuf - 1 - strlen(outbuf)] = '\0';
                Strcat(outbuf, lookbuf);
                putmixed(win, 0, outbuf);
            }
        }
    }
    if (count)
        display_nhwindow(win, TRUE);
    else
        pline("No %s are currently shown %s.",
              do_mons ? "monsters" : "objects",
              nearby ? "nearby" : "on the map");
    destroy_nhwindow(win);
}

/* give a /M style display of discovered traps, even when they're covered */
staticfn void
look_traps(boolean nearby)
{
    winid win;
    struct trap *t;
    int glyph, tnum, count = 0;
    coordxy x, y, lo_x, lo_y, hi_x, hi_y;
    char lookbuf[BUFSZ], outbuf[BUFSZ];

    win = create_nhwindow(NHW_TEXT);
    look_region_nearby(&lo_x, &lo_y, &hi_x, &hi_y, nearby);
    for (y = lo_y; y <= hi_y; y++) {
        for (x = lo_x; x <= hi_x; x++) {
            lookbuf[0] = '\0';
            glyph = glyph_at(x, y);
            if (glyph_is_trap(glyph)) {
                tnum = glyph_to_trap(glyph);
                trap_description(lookbuf, tnum, x, y);
                ++count;
            } else if ((t = t_at(x, y)) != 0 && t->tseen
                       /* can't use /" to track traps moved by bubbles or
                          clouds except when hero has direct line of sight */
                       && ((!Is_waterlevel(&u.uz) && !Is_airlevel(&u.uz))
                           || couldsee(x, y))) {
                Strcpy(lookbuf, trapname(t->ttyp, FALSE));
                Sprintf(eos(lookbuf), ", obscured by %s", encglyph(glyph));
                glyph = trap_to_glyph(t);
                ++count;
            }
            if (*lookbuf) {
                char coordbuf[20], cmode;

                cmode = (iflags.getpos_coords != GPCOORDS_NONE)
                           ? iflags.getpos_coords : GPCOORDS_MAP;
                if (count == 1) {
                    Sprintf(outbuf, "%sseen or remembered traps%s:",
                            nearby ? "nearby " : "",
                            nearby ? "" : " on this level");
                    putstr(win, 0, upstart(outbuf));
                    /* hack alert! Qt watches a text window for any line
                       with 4 consecutive spaces and renders the window
                       in a fixed-width font it if finds at least one */
                    putstr(win, 0, "    "); /* separator */
                }
                /* prefix: "coords  C  " where 'C' is trap symbol */
                Sprintf(outbuf, (cmode == GPCOORDS_SCREEN) ? "%s  "
                                  : (cmode == GPCOORDS_MAP) ? "%8s  "
                                      : "%12s  ",
                        coord_desc(x, y, coordbuf, cmode));
                Sprintf(eos(outbuf), "%s  ", encglyph(glyph));
                /* guard against potential overflow */
                lookbuf[sizeof lookbuf - 1 - strlen(outbuf)] = '\0';
                Strcat(outbuf, lookbuf);
                putmixed(win, 0, outbuf);
            }
        }
    }
    if (count)
        display_nhwindow(win, TRUE);
    else
        pline("No traps seen or remembered%s.", nearby ? " nearby" : "");
    destroy_nhwindow(win);
}

/* display of discovered engravings including headstones, even when they're
   covered provided they've been read */
staticfn void
look_engrs(boolean nearby)
{
    winid win;
    struct engr *e;
    char lookbuf[BUFSZ], outbuf[BUFSZ];
    coordxy x, y, lo_x, lo_y, hi_x, hi_y;
    boolean is_headstone;
    nhsym sym;
    int glyph, count = 0;

    win = create_nhwindow(NHW_TEXT);
    look_region_nearby(&lo_x, &lo_y, &hi_x, &hi_y, nearby);
    /*assert(lo_x >= 1 && lo_y >= 0 && hi_x < MAXCO && hi_y < MAXLI);*/
    for (y = lo_y; y <= hi_y; y++) {
        for (x = lo_x; x <= hi_x; x++) {
            lookbuf[0] = '\0';
            if (!levl[x][y].seenv)
                continue;
            /* this won't find remembered engravings which aren't there
               anymore (in case the hero is unaware that they're gone;
               scuffed away by monster movement or deleted during shop
               or vault wall repair); not sure what to do about that */
            e = engr_at(x, y);
            if (!e)
                continue;
            is_headstone = IS_GRAVE(svl.lastseentyp[x][y]);
            Sprintf(lookbuf, " (%s", is_headstone ? "grave" : "engraving");
            (void) add_quoted_engraving(x, y, lookbuf, TRUE);
            /* the paren is used by farlook and add_quoted_engraving()
               expected to see it; we don't want it here */
            if (is_headstone) {
                (void) strsubst(lookbuf, "(grave with ", "");
                (void) strsubst(lookbuf, "(grave whose ", "");
            } else {
                (void) strsubst(lookbuf, "(engraving with ", "");
                (void) strsubst(lookbuf, "(engraving ", "engraving ");
            }

            glyph = glyph_at(x, y);
            sym = glyph_is_cmap(glyph) ? glyph_to_cmap(glyph) : SYM_NOTHING;
            if (is_cmap_engraving(sym) || sym == S_grave) {
                /* engraving or grave+headstone shown on the map */
                ++count;
            } else {
                /* engraving or grave covered by object(s) */
                Snprintf(eos(lookbuf), sizeof lookbuf - strlen(lookbuf),
                         ", obscured by %s", encglyph(glyph));
                glyph = is_headstone ? cmap_to_glyph(S_grave)
                                     : engraving_to_glyph(e);
                ++count;
            }
            if (*lookbuf) { /* (redundant) */
                char coordbuf[20], cmode;

                cmode = (iflags.getpos_coords != GPCOORDS_NONE)
                           ? iflags.getpos_coords : GPCOORDS_MAP;
                if (count == 1) {
                    Sprintf(outbuf, "%sseen or remembered engravings%s:",
                            nearby ? "nearby " : "",
                            nearby ? "" : " on this level");
                    putstr(win, 0, upstart(outbuf));
                    /* hack alert! Qt watches a text window for any line
                       with 4 consecutive spaces and renders the window
                       in a fixed-width font it if finds at least one */
                    putstr(win, 0, "    "); /* separator */
                }
                /* prefix: "coords  C  " where 'C' is engrvng|grave symbol */
                Sprintf(outbuf, (cmode == GPCOORDS_SCREEN) ? "%s  "
                                  : (cmode == GPCOORDS_MAP) ? "%8s  "
                                      : "%12s  ",
                        coord_desc(x, y, coordbuf, cmode));
                Sprintf(eos(outbuf), "%s ", encglyph(glyph));
                /* guard against potential overflow */
                lookbuf[sizeof lookbuf - 1 - strlen(outbuf)] = '\0';
                Strcat(outbuf, lookbuf);
                putmixed(win, 0, outbuf);
            }
        }
    }
    if (count)
        display_nhwindow(win, TRUE);
    else
        pline("No engravings seen or remembered%s.", nearby ? " nearby" : "");
    destroy_nhwindow(win);
}

static const char *suptext1[] = {
    "%s is a member of a marauding horde of orcs",
    "rumored to have brutally attacked and plundered",
    "the ordinarily sheltered town that is located ",
    "deep within The Gnomish Mines.",
    "",
    "The members of that vicious horde proudly and ",
    "defiantly acclaim their allegiance to their",
    "leader %s in their names.",
    (char *) 0,
};

static const char *suptext2[] = {
    "\"%s\" is the common dungeon name of",
    "a nefarious orc who is known to acquire property",
    "from thieves and sell it off for profit.",
    "",
    "The perpetrator was last seen hanging around the",
    "stairs leading to the Gnomish Mines.",
    (char *) 0,
};

staticfn void
do_supplemental_info(
    char *name,
    struct permonst *pm,
    boolean without_asking)
{
    const char **textp;
    winid datawin = WIN_ERR;
    char *entrytext = name, *bp = (char *) 0, *bp2 = (char *) 0;
    char question[QBUFSZ];
    boolean yes_to_moreinfo = FALSE;
    boolean is_marauder = is_orc(pm);

    /*
     * Provide some info on some specific things
     * meant to support in-game mythology, and not
     * available from data.base or other sources.
     */
    if (is_marauder && (strlen(name) < (BUFSZ - 1))) {
        char fullname[BUFSZ];

        bp = strstri(name, " of ");
        bp2 = strstri(name, " the Fence");

        if (bp || bp2) {
            Strcpy(fullname, name);
            if (!without_asking) {
                Strcpy(question, "More info about \"");
                /* +2 => length of "\"?" */
                copynchars(eos(question), entrytext,
                        (int) (sizeof question - 1 - (strlen(question) + 2)));
                Strcat(question, "\"?");
                if (y_n(question) == 'y')
                yes_to_moreinfo = TRUE;
            }
            if (yes_to_moreinfo) {
                int i, subs = 0;
                const char *gang = (char *) 0;

                if (bp) {
                    textp = suptext1;
                    gang = bp + 4;
                    *bp = '\0';
                } else {
                    textp = suptext2;
                    gang = "";
                }
                datawin = create_nhwindow(NHW_MENU);
                for (i = 0; textp[i]; i++) {
                    char buf[BUFSZ];
                    const char *txt;

                    if (strstri(textp[i], "%s") != 0) {
                        Snprintf(buf, sizeof buf, textp[i],
                                 subs++ ? gang : fullname);
                        txt = buf;
                    } else
                        txt = textp[i];
                    putstr(datawin, 0, txt);
                }
                display_nhwindow(datawin, FALSE);
                destroy_nhwindow(datawin), datawin = WIN_ERR;
            }
        }
    }
}

RESTORE_WARNING_FORMAT_NONLITERAL

/* the #whatis command */
int
dowhatis(void)
{
    return do_look(0, (coord *) 0);
}

/* the #glance command */
int
doquickwhatis(void)
{
    return do_look(1, (coord *) 0);
}

/* the #showtrap command */
int
doidtrap(void)
{
    struct trap *trap;
    int tt, glyph;
    coordxy x, y;

    if (!getdir("^"))
        return ECMD_CANCEL;
    x = u.ux + u.dx;
    y = u.uy + u.dy;

    /* trapped doors and chests used to be shown as fake bear traps;
       they have their own trap types now but aren't part of the ftrap
       chain; usually they revert to normal door or chest when the hero
       sees them but player might be using '^' while the hero is blind */
    glyph = glyph_at(x, y);
    if (glyph_is_trap(glyph)
        && ((tt = glyph_to_trap(glyph)) == BEAR_TRAP
            || tt == TRAPPED_DOOR || tt == TRAPPED_CHEST)) {
        boolean chesttrap = trapped_chest_at(tt, x, y);

        if (chesttrap || trapped_door_at(tt, x, y)) {
            pline("That is a trapped %s.", chesttrap ? "chest" : "door");
            return ECMD_OK; /* trap ID'd, but no time elapses */
        }
    }

    for (trap = gf.ftrap; trap; trap = trap->ntrap)
        if (trap->tx == x && trap->ty == y) {
            if (!trap->tseen)
                break;
            tt = trap->ttyp;
            if (u.dz) {
                if (u.dz < 0 ? is_hole(tt) : tt == ROCKTRAP)
                    break;
            }
            pline("That is %s%s%s.",
                  an(trapname(tt, FALSE)),
                  !trap->madeby_u
                     ? ""
                     : (tt == WEB)
                        ? " woven"
                        /* trap doors & spiked pits can't be made by
                           player, and should be considered at least
                           as much "set" as "dug" anyway */
                        : (tt == HOLE || tt == PIT)
                           ? " dug"
                           : " set",
                  !trap->madeby_u ? "" : " by you");
            return ECMD_OK;
        }
    pline("I can't see a trap there.");
    return ECMD_OK;
}

/*
    Implements a rudimentary if/elif/else/endif interpreter and use
    conditionals in dat/cmdhelp to describe what command each keystroke
    currently invokes, so that there isn't a lot of "(debug mode only)"
    and "(if number_pad is off)" cluttering the feedback that the user
    sees.  (The conditionals add quite a bit of clutter to the raw data
    but users don't see that.  number_pad produces a lot of conditional
    commands:  basic letters vs digits, 'g' vs 'G' for '5', phone
    keypad vs normal layout of digits, and QWERTZ keyboard swap between
    y/Y/^Y/M-y/M-Y/M-^Y and z/Z/^Z/M-z/M-Z/M-^Z.)

    The interpreter understands
     '&#' for comment,
     '&? option' for 'if' (also '&? !option'
                           or '&? option=value[,value2,...]'
                           or '&? !option=value[,value2,...]'),
     '&: option' for 'elif' (with argument variations same as 'if';
                             any number of instances for each 'if'),
     '&:' for 'else' (also '&: #comment';
                      0 or 1 instance for a given 'if'), and
     '&.' for 'endif' (also '&. #comment'; required for each 'if').

    The option handling is a bit of a mess, with no generality for
    which options to deal with and only a comma separated list of
    integer values for the '=value' part.  number_pad is the only
    supported option that has a value; the few others (wizard/debug,
    rest_on_space, #if SHELL, #if SUSPEND) are booleans.
*/

staticfn void
whatdoes_help(void)
{
    dlb *fp;
    char *p, buf[BUFSZ];
    winid tmpwin;

    fp = dlb_fopen(KEYHELP, "r");
    if (!fp) {
        pline("Cannot open \"%s\" data file!", KEYHELP);
        display_nhwindow(WIN_MESSAGE, TRUE);
        return;
    }
    tmpwin = create_nhwindow(NHW_TEXT);
    while (dlb_fgets(buf, (int) sizeof buf, fp)) {
        if (*buf == '#')
            continue;
        for (p = buf; *p; p++)
            if (*p != ' ' && *p != '\t')
                break;
        putstr(tmpwin, 0, p);
    }
    (void) dlb_fclose(fp);
    display_nhwindow(tmpwin, TRUE);
    destroy_nhwindow(tmpwin);
}

#if 0
#define WD_STACKLIMIT 5
struct wd_stack_frame {
    Bitfield(active, 1);
    Bitfield(been_true, 1);
    Bitfield(else_seen, 1);
};

staticfn boolean whatdoes_cond(char *, struct wd_stack_frame *, int *, int);

staticfn boolean
whatdoes_cond(char *buf, struct wd_stack_frame *stack, int *depth, int lnum)
{
    const char badstackfmt[] = "cmdhlp: too many &%c directives at line %d.";
    boolean newcond, neg, gotopt;
    char *p, *q, act = buf[1];
    int np = 0;

    newcond = (act == '?' || !stack[*depth].been_true);
    buf += 2;
    mungspaces(buf);
    if (act == '#' || *buf == '#' || !*buf || !newcond) {
        gotopt = (*buf && *buf != '#');
        *buf = '\0';
        neg = FALSE; /* lint suppression */
        p = q = (char *) 0;
    } else {
        gotopt = TRUE;
        if ((neg = (*buf == '!')) != 0)
            if (*++buf == ' ')
                ++buf;
        p = strchr(buf, '='), q = strchr(buf, ':');
        if (!p || (q && q < p))
            p = q;
        if (p) { /* we have a value specified */
            /* handle a space before or after (or both) '=' (or ':') */
            if (p > buf && p[-1] == ' ')
                p[-1] = '\0'; /* end of keyword in buf[] */
            *p++ = '\0'; /* terminate keyword, advance to start of value */
            if (*p == ' ')
                p++;
        }
    }
    if (*buf && (act == '?' || act == ':')) {
        if (!strcmpi(buf, "number_pad")) {
            if (!p) {
                newcond = iflags.num_pad;
            } else {
                /* convert internal encoding (separate yes/no and 0..3)
                   back to user-visible one (-1..4) */
                np = iflags.num_pad ? (1 + iflags.num_pad_mode) /* 1..4 */
                                    : (-1 * iflags.num_pad_mode); /* -1..0 */
                newcond = FALSE;
                for (; p; p = q) {
                    q = strchr(p, ',');
                    if (q)
                        *q++ = '\0';
                    if (atoi(p) == np) {
                        newcond = TRUE;
                        break;
                    }
                }
            }
        } else if (!strcmpi(buf, "rest_on_space")) {
            newcond = flags.rest_on_space;
        } else if (!strcmpi(buf, "debug") || !strcmpi(buf, "wizard")) {
            newcond = flags.debug; /* == wizard */
        } else if (!strcmpi(buf, "shell")) {
#ifdef SHELL
            /* should we also check sysopt.shellers? */
            newcond = TRUE;
#else
            newcond = FALSE;
#endif
        } else if (!strcmpi(buf, "suspend")) {
#ifdef SUSPEND
            /* sysopt.shellers is also used for dosuspend()... */
            newcond = TRUE;
#else
            newcond = FALSE;
#endif
        } else {
            impossible(
                "cmdhelp: unrecognized &%c conditional at line %d: \"%.20s\"",
                       act, lnum, buf);
            neg = FALSE;
        }
        /* this works for number_pad too: &? !number_pad:-1,0
           would be true for 1..4 after negation */
        if (neg)
            newcond = !newcond;
    }
    switch (act) {
    default:
    case '#': /* comment */
        break;
    case '.': /* endif */
        if (--*depth < 0) {
            impossible(badstackfmt, '.', lnum);
            *depth = 0;
        }
        break;
    case ':': /* else or elif */
        if (*depth == 0 || stack[*depth].else_seen) {
            impossible(badstackfmt, ':', lnum);
            *depth = 1; /* so that stack[*depth - 1] is a valid access */
        }
        if (stack[*depth].active || stack[*depth].been_true
            || !stack[*depth - 1].active)
            stack[*depth].active = 0;
        else if (newcond)
            stack[*depth].active = stack[*depth].been_true = 1;
        if (!gotopt)
            stack[*depth].else_seen = 1;
        break;
    case '?': /* if */
        if (++*depth >= WD_STACKLIMIT) {
            impossible(badstackfmt, '?', lnum);
            *depth = WD_STACKLIMIT - 1;
        }
        stack[*depth].active = (newcond && stack[*depth - 1].active) ? 1 : 0;
        stack[*depth].been_true = stack[*depth].active;
        stack[*depth].else_seen = 0;
        break;
    }
    return stack[*depth].active ? TRUE : FALSE;
}
#endif /* 0 */

char *
dowhatdoes_core(char q, char *cbuf)
{
    char buf[BUFSZ];
#if 0
    dlb *fp;
    struct wd_stack_frame stack[WD_STACKLIMIT];
    boolean cond;
    int ctrl, meta, depth = 0, lnum = 0;
#endif /* 0 */
    const char *ec_desc;

    if ((ec_desc = key2extcmddesc(q)) != NULL) {
        char keybuf[QBUFSZ];

        /* note: if "%-8s" gets changed, the "%8.8s" in dowhatdoes() will
           need a comparable change */
        Sprintf(buf, "%-8s%s.", key2txt(q, keybuf), ec_desc);
        Strcpy(cbuf, buf);
        return cbuf;
    }
    return 0;
#if 0
    fp = dlb_fopen(CMDHELPFILE, "r");
    if (!fp) {
        pline("Cannot open \"%s\" data file!", CMDHELPFILE);
        return 0;
    }

    meta = (0x80 & (uchar) q) != 0;
    if (meta)
        q &= 0x7f;
    ctrl = (0x1f & (uchar) q) == (uchar) q;
    if (ctrl)
        q |= 0x40; /* NUL -> '@', ^A -> 'A', ... ^Z -> 'Z', ^[ -> '[', ... */
    else if (q == 0x7f)
        ctrl = 1, q = '?';

    (void) memset((genericptr_t) stack, 0, sizeof stack);
    cond = stack[0].active = 1;
    while (dlb_fgets(buf, sizeof buf, fp)) {
        ++lnum;
        if (buf[0] == '&' && buf[1] && strchr("?:.#", buf[1])) {
            cond = whatdoes_cond(buf, stack, &depth, lnum);
            continue;
        }
        if (!cond)
            continue;
        if (meta ? (buf[0] == 'M' && buf[1] == '-'
                    && (ctrl ? buf[2] == '^' && highc(buf[3]) == q
                             : buf[2] == q))
                 : (ctrl ? buf[0] == '^' && highc(buf[1]) == q
                         : buf[0] == q)) {
            (void) strip_newline(buf);
            if (strchr(buf, '\t'))
                (void) tabexpand(buf);
            if (meta && ctrl && buf[4] == ' ') {
                (void) strncpy(buf, "M-^?    ", 8);
                buf[3] = q;
            } else if (meta && buf[3] == ' ') {
                (void) strncpy(buf, "M-?     ", 8);
                buf[2] = q;
            } else if (ctrl && buf[2] == ' ') {
                (void) strncpy(buf, "^?      ", 8);
                buf[1] = q;
            } else if (buf[1] == ' ') {
                (void) strncpy(buf, "?       ", 8);
                buf[0] = q;
            }
            (void) dlb_fclose(fp);
            Strcpy(cbuf, buf);
            return cbuf;
        }
    }
    (void) dlb_fclose(fp);
    if (depth != 0)
        impossible("cmdhelp: mismatched &? &: &. conditionals.");
    return (char *) 0;
#endif /* 0 */
}

/* the whatdoes command */
int
dowhatdoes(void)
{
    static boolean once = FALSE;
    char bufr[BUFSZ];
    char q, *reslt;

    if (!once) {
        pline("Ask about '&' or '?' to get more info.%s",
#ifdef ALTMETA
              iflags.altmeta ? "  (For ESC, type it twice.)" :
#endif
              "");
        once = TRUE;
    }
#if defined(UNIX) || defined(VMS)
    introff(); /* disables ^C but not ^\ */
#endif
    q = yn_function("What command?", (char *) 0, '\0', TRUE);
#ifdef ALTMETA
    if (q == '\033' && iflags.altmeta) {
        /* in an ideal world, we would know whether another keystroke
           was already pending, but this is not an ideal world...
           if user typed ESC, we'll essentially hang until another
           character is typed */
        q = yn_function("]", (char *) 0, '\0', TRUE);
        if (q != '\033')
            q = (char) ((uchar) q | 0200);
    }
#endif /*ALTMETA*/
#if defined(UNIX) || defined(VMS)
    intron(); /* reenables ^C */
#endif
    reslt = dowhatdoes_core(q, bufr);
    if (reslt) {
        char *p = strchr(reslt, '\n'); /* 'm' prefix has two lines of output */

        if (q == '&' || q == '?')
            whatdoes_help();
        if (!p) {
            /* normal usage; 'reslt' starts with key, some indentation, and
               then explanation followed by '.' for sentence punctuation */
            pline("%s", reslt);
        } else {
            /* for 'm' prefix, where 'reslt' has an embedded newline to
               indicate and separate two lines of output; we add a comma to
               first line so that the combination is a complete sentence */
            *p = '\0'; /* replace embedded newline with end of first line */
            pline("%s,", reslt);
            /* cheat by knowing how dowhatdoes_core() handles key portion */
            pline("%8.8s%s", reslt, p + 1);
        }
    } else {
        pline("No such command '%s', char code %d (0%03o or 0x%02x).",
              visctrl(q), (uchar) q, (uchar) q, (uchar) q);
    }
    return ECMD_OK;
}

staticfn void
docontact(void)
{
    winid cwin = create_nhwindow(NHW_TEXT);
    char buf[BUFSZ];

    if (sysopt.support) {
        /*XXX overflow possibilities*/
        Sprintf(buf, "To contact local support, %s", sysopt.support);
        putstr(cwin, 0, buf);
        putstr(cwin, 0, "");
    } else if (sysopt.fmtd_wizard_list) { /* formatted SYSCF WIZARDS */
        Sprintf(buf, "To contact local support, contact %s.",
                sysopt.fmtd_wizard_list);
        putstr(cwin, 0, buf);
        putstr(cwin, 0, "");
    }
    putstr(cwin, 0, "To contact the EvilHack development team directly,");
    putstr(cwin, 0, "visit #evilhack or #hardfought on Libera Chat IRC,");
    /*XXX overflow possibilities*/
    Sprintf(buf, "#evilhack on the Roguelikes Discord, or email <%s>.",
            DEVTEAM_EMAIL);
    putstr(cwin, 0, buf);
    putstr(cwin, 0, "");
    putstr(cwin, 0, "For more information on EvilHack, or to report a bug,");
    Sprintf(buf, "visit our website \"%s\".", DEVTEAM_URL);
    putstr(cwin, 0, buf);
    display_nhwindow(cwin, FALSE);
    destroy_nhwindow(cwin);
}

staticfn void
dispfile_help(void)
{
    display_file(HELP, TRUE);
}

staticfn void
dispfile_shelp(void)
{
    display_file(SHELP, TRUE);
}

staticfn void
dispfile_optionfile(void)
{
    display_file(OPTIONFILE, TRUE);
}

staticfn void
dispfile_optmenu(void)
{
    display_file(OPTMENUHELP, TRUE);
}

staticfn void
dispfile_license(void)
{
    display_file(LICENSE, TRUE);
}

staticfn void
dispfile_debughelp(void)
{
    display_file(DEBUGHELP, TRUE);
}

staticfn void
dispfile_usagehelp(void)
{
    display_file(USAGEHELP, TRUE);
}

staticfn void
dispfile_guidebook(void)
{
    display_file(GUIDEBOOK, TRUE);
}

staticfn void
hmenu_doextversion(void)
{
    (void) doextversion();
}

staticfn void
hmenu_dohistory(void)
{
    (void) dohistory();
}

staticfn void
hmenu_dowhatis(void)
{
    (void) dowhatis();
}

staticfn void
hmenu_dowhatdoes(void)
{
    (void) dowhatdoes();
}

staticfn void
hmenu_doextlist(void)
{
    (void) doextlist();
}

staticfn void
domenucontrols(void)
{
    winid cwin = create_nhwindow(NHW_TEXT);

    show_menu_controls(cwin, FALSE);
    display_nhwindow(cwin, FALSE);
    destroy_nhwindow(cwin);
}

/* data for dohelp() */
static const struct {
    void (*f)(void);
    const char *text;
} help_menu_items[] = {
    { hmenu_doextversion, "About EvilHack (version information)." },
    { dispfile_help, "Long description of the game and commands." },
    { dispfile_shelp, "List of game commands." },
    { hmenu_dohistory, "Concise history of EvilHack." },
    { hmenu_dowhatis, "Info on a character in the game display." },
    { hmenu_dowhatdoes, "Info on what a given key does." },
    { option_help, "List of game options." },
    { dispfile_optionfile, "Longer explanation of game options." },
    { dispfile_optmenu, "Using the %s command to set options." },
    { dokeylist, "Full list of keyboard commands." },
    { hmenu_doextlist, "List of extended commands." },
    { domenucontrols, "List menu control keys." },
    { dispfile_usagehelp, "Description of EvilHack's command line." },
    { dispfile_guidebook, "The EvilHack Guidebook." },
    { dispfile_license, "The EvilHack license." },
    { docontact, "Support information." },
#ifdef PORT_HELP
    { port_help, "%s-specific help and commands." },
#endif
    { dispfile_debughelp, "List of wizard-mode commands." },
    { (void (*)(void)) 0, (char *) 0 }
};

DISABLE_WARNING_FORMAT_NONLITERAL

/* the #help command */
int
dohelp(void)
{
    winid tmpwin = create_nhwindow(NHW_MENU);
    char helpbuf[QBUFSZ], tmpbuf[QBUFSZ];
    int i, n;
    menu_item *selected;
    anything any;
    int sel;
    int clr = NO_COLOR;

    any = cg.zeroany; /* zero all bits */
    start_menu(tmpwin, MENU_BEHAVE_STANDARD);

    for (i = 0; help_menu_items[i].text; i++) {
        if (!wizard && help_menu_items[i].f == dispfile_debughelp)
            continue;
        if (sysopt.hideusage && help_menu_items[i].f == dispfile_usagehelp)
            continue;

        if (help_menu_items[i].text[0] == '%') {
            Sprintf(helpbuf, help_menu_items[i].text, PORT_ID);
        } else if (help_menu_items[i].f == dispfile_optmenu) {
            Sprintf(helpbuf, help_menu_items[i].text, setopt_cmd(tmpbuf));
        } else {
            Strcpy(helpbuf, help_menu_items[i].text);
        }
        any.a_int = i + 1;
        add_menu(tmpwin, &nul_glyphinfo, &any, 0, 0, ATR_NONE, clr,
                 helpbuf, MENU_ITEMFLAGS_NONE);
    }
    end_menu(tmpwin, "Select one item:");
    n = select_menu(tmpwin, PICK_ONE, &selected);
    destroy_nhwindow(tmpwin);
    if (n > 0) {
        sel = selected[0].item.a_int - 1;
        free((genericptr_t) selected);
        (void) (*help_menu_items[sel].f)();
    }
    return ECMD_OK;
}

RESTORE_WARNING_FORMAT_NONLITERAL

/* format the key or extended command name of command used to set options;
   normally 'O' but could be bound to something else, or not bound at all;
   with the implementation of a simple options subset, now need 'mO' to get
   the full options command; format it as 'm O' */
staticfn char *
setopt_cmd(char *outbuf)
{
    char cmdbuf[QBUFSZ];
    const char *cmdnm;
    char key;

    Strcpy(outbuf, "\'");
    /* #optionsfull */
    key = cmd_from_func(doset);
    if (key) {
        Strcat(outbuf, visctrl(key));
    } else {
        /* extended command name, with leading "#" */
        cmdnm = cmdname_from_func(doset, cmdbuf, TRUE);
        if (!cmdnm) /* paranoia */
            cmdnm = "optionsfull";
        Sprintf(eos(outbuf), "%s%.31s", (*cmdnm != '#') ? "#" : "", cmdnm);

        /* since there's no key bound to #optionsfull, include 'm O' */
        Strcat(outbuf, "\' or \'");
        /* m prefix plus #options */
        key = cmd_from_func(do_reqmenu);
        if (key) {
            /* key for 'm' prefix */
            Strcat(outbuf, visctrl(key));
        } else {
            /* extended command name for 'm' prefix */
            cmdnm = cmdname_from_func(do_reqmenu, cmdbuf, TRUE);
            if (!cmdnm)
                cmdnm = "reqmenu";
            Sprintf(eos(outbuf), "%s%.31s", (*cmdnm != '#') ? "#" : "", cmdnm);
        }
        /* this is slightly iffy because the user shouldn't type <space> to
           get the command we're describing, but it improves readability */
        Strcat(outbuf, " ");
        /* now #options, normally 'O' */
        key = cmd_from_func(doset_simple);
        if (key) {
            Strcat(outbuf, visctrl(key));
        } else {
            /* extended command name */
            cmdnm = cmdname_from_func(doset_simple, cmdbuf, TRUE);
            if (!cmdnm) /* paranoia */
                cmdnm = "options";
            Sprintf(eos(outbuf), "%s%.31s", (*cmdnm != '#') ? "#" : "", cmdnm);
        }
    }
    Strcat(outbuf, "\'");
    return outbuf;
}

/* the 'V' command; also a choice for '?' */
int
dohistory(void)
{
    display_file(HISTORY, TRUE);
    return ECMD_OK;
}

/*pager.c*/
