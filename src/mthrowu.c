/* $NHDT-Header: NetHack 5.0 mthrowu.c 2026/08/07_12:46:53 NetHack-5.0:1.195 $ */
/* Copyright (c) Stichting Mathematisch Centrum, Amsterdam, 1985. */
/*-Copyright (c) Pasi Kallinen, 2016. */
/* NetHack may be freely redistributed.  See license for details. */

#include "hack.h"

staticfn int monmulti(struct monst *, struct obj *, struct obj *);
staticfn void monshoot(struct monst *, struct obj *, struct obj *);
staticfn boolean ucatchgem(struct obj *, struct monst *);
staticfn boolean u_catch_thrown_obj(struct obj *);
staticfn const char *breathwep_name(int);
staticfn boolean drop_throw(struct obj *, boolean, coordxy, coordxy);
staticfn boolean blocking_terrain(coordxy, coordxy);
staticfn void return_from_mtoss(struct monst *, struct obj *, boolean);
staticfn boolean ammo_in_chain(struct obj *, struct obj *);
staticfn boolean prefers_launcher(struct monst *) NONNULLARG1;

#define URETREATING(x, y) \
    (distmin(u.ux, u.uy, x, y) > distmin(u.ux0, u.uy0, x, y))

/*
 * Keep consistent with breath weapons in zap.c; indexed by the
 * adtyp_to_zt() section offset of the breath damage type.
 */
static NEARDATA const char *breathwep[] = {
    "fragments", "fire", "frost", "sleep gas", "a disintegration blast",
    "lightning", "poison gas", "acid", "water", "a dark energy blast",
    "a disorienting blast"
};

/* skeletal dragon breath pool: every breath type except water */
static NEARDATA const int sd_breathtypes[] = {
    AD_MAGM, AD_FIRE, AD_COLD, AD_SLEE, AD_DISN,
    AD_ELEC, AD_DRST, AD_ACID, AD_DRLI, AD_STUN
};

/* parent stack of a missile in flight, so that an object property
   identified when one item from the stack hits can be learned for
   the rest of the stack */
static struct obj *ammo_stack = 0;

/* a wielded throw-and-return weapon in flight from m_throw(); ohitmon()
   leaves it for m_throw() to pull back along its tether instead of
   dropping it, and clears this when a passive response destroys it */
static struct obj *tethered_missile = 0;

/* hallucinatory ray types */
static const char *const hallublasts[] = {
    "asteroids", "beads", "bubbles", "butterflies", "champagne", "chaos",
    "coins", "cotton candy", "crumbs", "dark matter", "darkness", "data",
    "dust specks", "emoticons", "emotions", "entropy", "flowers", "foam",
    "fog", "gamma rays", "gelatin", "gemstones", "ghosts", "glass shards",
    "glitter", "good vibes", "gravel", "gravity", "gravy", "grawlixes",
    "holy light", "hornets", "hot air", "hyphens", "hypnosis", "infrared",
    "insects", "jargon", "laser beams", "leaves", "lightening", "logic gates",
    "magma", "marbles", "mathematics", "megabytes", "metal shavings",
    "metapatterns", "meteors", "mist", "mud", "music", "nanites", "needles",
    "noise", "nostalgia", "oil", "paint", "photons", "pixels", "plasma",
    "polarity", "powder", "powerups", "prismatic light", "pure logic",
    "purple", "radio waves", "rainbows", "rock music", "rocket fuel", "rope",
    "sadness", "salt", "sand", "scrolls", "sludge", "smileys", "snowflakes",
    "sparkles", "specularity", "spores", "stars", "steam", "tetrahedrons",
    "text", "the past", "tornadoes", "toxic waste", "ultraviolet light",
    "viruses", "water", "waveforms", "wind", "X-rays", "zorkmids"
};

/* Return a random hallucinatory blast. */
const char *
rnd_hallublast(void)
{
    return ROLL_FROM(hallublasts);
}

/* is there ammunition for 'launcher' among these objects or in a container
   a monster can open? */
staticfn boolean
ammo_in_chain(struct obj *chain, struct obj *launcher)
{
    struct obj *otmp;

    for (otmp = chain; otmp; otmp = otmp->nobj) {
        if (ammo_and_launcher(otmp, launcher))
            return TRUE;
        if (Is_container(otmp) && otmp->cobj && !mon_container_shut(otmp)
            && ammo_in_chain(otmp->cobj, launcher))
            return TRUE;
    }
    return FALSE;
}

boolean
m_has_launcher_and_ammo(struct monst *mtmp)
{
    struct obj *mwep = MON_WEP(mtmp);

    return (boolean) (mwep && is_launcher(mwep)
                      && ammo_in_chain(mtmp->minvent, mwep));
}

/* hero is hit by something other than a monster (though it could be a
   missile thrown or shot by a monster) */
int
thitu(
    int tlev, /* pseudo-level used when deciding whether to hit hero's AC */
    int dam,
    struct obj **objp,
    const char *name) /* if null, then format `*objp' */
{
    struct obj *obj = objp ? *objp : 0;
    const char *onm, *knm;
    boolean is_acid, is_webbing, is_needle, named = (name != 0);
    int kprefix = KILLED_BY_AN, dieroll, realac;
    char onmbuf[BUFSZ], knmbuf[BUFSZ];

    if (!name) {
        if (!obj)
            panic("thitu: name & obj both null?");
        name = strcpy(onmbuf,
                      (obj->quan > 1L) ? doname(obj) : mshot_xname(obj));
        if (gt.thrower) {
            boolean disguised = (ismnum(gt.thrower->cham)
                                 && &mons[gt.thrower->cham]
                                    != gt.thrower->data);
            boolean fired = (MON_WEP(gt.thrower)
                             && ammo_and_launcher(obj, MON_WEP(gt.thrower)));
            /* mon_killer_name() names these individually */
            boolean titled = (gt.thrower->isshk || gt.thrower->ispriest
                              || gt.thrower->isminion);

            if (disguised || titled || obj->oartifact) {
                /* a possessive reads oddly on an "imitating X" name, a
                   titled one ("Mr. Asidonhopo, the shopkeeper's") or a
                   proper-noun artifact ("a Woodland-elf's Sting"), so fall
                   back to the "by" form for a clean reading */
                const char *verb = is_pole(obj) ? "wielded"
                                   : fired ? "fired" : "thrown";

                (void) death_inflicted_by(knmbuf, killer_xname(obj),
                                          gt.thrower);
                (void) strsubst(knmbuf, "inflicted", verb);
            } else {
                /* "a goblin's thrown dagger" / "an orc's fired arrow"; a
                   polearm thrust is a wielded reach weapon, so no verb */
                char nbuf[BUFSZ];
                const char *verb = is_pole(obj) ? ""
                                   : fired ? "fired " : "thrown ";

                (void) weapon_killer(knmbuf,
                                     mon_killer_name(nbuf, gt.thrower),
                                     verb, obj);
            }
        } else {
            (void) strcpy(knmbuf, killer_xname(obj));
        }
        knm = knmbuf;
        kprefix = KILLED_BY; /* killer_xname supplies "an" if warranted */
    } else {
        knm = name;
        /* [perhaps ought to check for plural here too] */
        if (!strncmpi(name, "the ", 4) || !strncmpi(name, "an ", 3)
            || !strncmpi(name, "a ", 2))
            kprefix = KILLED_BY;
    }
    onm = (obj && obj_is_pname(obj)) ? the(name)
          : (obj && obj->quan > 1L) ? name
            : an(name);
    is_acid = (obj && obj->otyp == ACID_VENOM);
    is_webbing = (obj && obj->otyp == BALL_OF_WEBBING);
    is_needle = (obj && obj->otyp == BARBED_NEEDLE);

    /* deeply negative AC is randomly weakened so that no amount of it
       makes the hero untouchable; the near-miss message below stays on
       the raw value, so how close the shot came is reported honestly */
    realac = AC_VALUE(u.uac);
    if (realac + tlev <= (dieroll = rnd(20))) {
        ++gm.mesg_given;
        if (Blind || !flags.verbose) {
            pline("It misses.");
        } else if (u.uac + tlev <= dieroll - 2) {
            if (onm != onmbuf)
                Strcpy(onmbuf, onm); /* [modifiable buffer for upstart()] */
            if ((thick_skinned(gy.youmonst.data)
                 || (!Upolyd && Race_if(PM_TORTLE))
                 || Barkskin || Stoneskin) && rn2(2)) {
                Your("%s %s %s.",
                     is_dragon(gy.youmonst.data)
                       ? "scaly hide"
                       : (gy.youmonst.data == &mons[PM_GIANT_TURTLE]
                          || maybe_polyd(is_tortle(gy.youmonst.data),
                                         Race_if(PM_TORTLE)))
                         ? "protective shell"
                         : is_bone_monster(gy.youmonst.data)
                           ? "bony structure"
                           : (has_bark(gy.youmonst.data) || Barkskin)
                             ? "rough bark"
                             : Stoneskin ? "stony hide" : "thick hide",
                     rn2(2) ? "blocks" : "deflects", onm);
            } else if (uarms && rn2(2)) {
                boolean nameart = (uarms->oartifact && uarms->dknown);

                pline("%s%s %s %s.", nameart ? "Your " : "",
                      nameart ? xname(uarms) : Ysimple_name2(uarms),
                      rn2(2) ? "blocks" : "deflects", onm);
                /* a block is how shield skill is trained */
                use_skill(P_SHIELD, 1);
            } else {
                pline("%s %s you.", upstart(onmbuf), vtense(onmbuf, "miss"));
            }
        } else
            You("are almost hit by %s.", onm);
        return 0;
    } else {
        if (obj
            && (obj->oartifact
                || ((obj->oclass == WEAPON_CLASS || is_weptool(obj)
                     || is_bullet(obj))
                    && (obj->oprops & ITEM_PROP_MASK))))
            (void) artifact_hit((struct monst *) 0, &gy.youmonst, obj,
                                &dam, 0);
        else if (Blind || !flags.verbose)
            You("are hit%s", exclam(dam));
        else
            You("are hit by %s%s", onm, exclam(dam));

        if (ammo_stack && obj)
            ammo_stack->oprops_known |= obj->oprops_known;

        if (is_acid && Acid_resistance) {
            pline("It doesn't seem to hurt you.");
            monstseesu(M_SEEN_ACID);
        } else if (is_needle && Poison_resistance) {
            pline("It doesn't seem to affect you.");
            monstseesu(M_SEEN_POISON);
        } else if (is_webbing && (is_pool_or_lava(u.ux, u.uy)
                                  || is_puddle(u.ux, u.uy)
                                  || is_sewage(u.ux, u.uy)
                                  || IS_AIR(levl[u.ux][u.uy].typ))) {
            /* webbing has nothing to anchor to over liquid or air */
            You("easily disentangle yourself.");
        } else if (obj && stone_missile(obj)
                   && passes_rocks(gy.youmonst.data)) {
            /* use 'named' as an approximation for "hitting from above";
               we avoid "passes through you" for horizontal flight path
               because missile stops and that wording would suggest that
               it should keep going */
            pline("It %s you.",
                  named ? "passes harmlessly through" : "doesn't harm");
        } else if (obj && obj->oclass == POTION_CLASS) {
            /* an explosion which scatters objects might hit hero with one
               (potions deliberately thrown at hero are handled by m_throw) */
            potionhit(&gy.youmonst, obj, POTHIT_OTHER_THROW);
            *objp = obj = 0; /* potionhit() uses up the potion */
        } else {
            if (obj && Hate_material(obj->material)
                && !(Barkskin || Stoneskin)) {
                /* extra damage already applied by dmgval() */
                searmsg((struct monst *) 0, &gy.youmonst, obj, FALSE);
                exercise(A_CON, FALSE);
            }
            if (is_acid) {
                pline("It burns!");
                monstunseesu(M_SEEN_ACID);
            }
            if (is_needle) {
                pline("Ow, that stings!");
                monstunseesu(M_SEEN_POISON);
            }
            /* a fatal hit is the thrower's kill; a trap's missile, a
               scattered object or the hero's own boomerang has none */
            set_monster_killer_hp(gt.thrower, dam, TRUE);
            losehp(dam, knm, kprefix); /* acid damage */
            exercise(A_STR, FALSE);
        }
        return 1;
    }
}

/* Be sure this corresponds with what happens to player-thrown objects in
 * dothrow.c (for consistency). --KAA
 * Returns FALSE if object still exists (not destroyed).
 */
staticfn boolean
drop_throw(
    struct obj *obj,
    boolean ohit,
    coordxy x,
    coordxy y)
{
    boolean broken;

    if (obj->otyp == CREAM_PIE || obj->oclass == VENOM_CLASS
        || (ohit && obj->otyp == EGG)) {
        broken = TRUE;
    } else {
        broken = (ohit && should_mulch_missile(obj));
    }

    if (broken) {
        delobj(obj);
    } else {
        /* a breakable object that comes down on hard ground breaks,
           whoever launched it; glass armor that only cracks is still
           here afterwards */
        if (!IS_SOFT(levl[x][y].typ))
            broken = (breaks(obj, x, y) != 0);
        if (!broken && down_gate(x, y) != -1)
            broken = ship_object(obj, x, y, FALSE);
        if (!broken) {
            struct monst *mtmp = m_at(x, y);
            if (!(broken = flooreffects(obj, x, y, "fall"))) {
                place_object(obj, x, y);
                if (!mtmp && u_at(x, y))
                    mtmp = &gy.youmonst;
                if (mtmp && ohit
                    && passive_obj(mtmp, obj, (struct attack *) 0)
                           == ER_DESTROYED) {
                    broken = TRUE; /* the passive counterattack consumed it */
                } else {
                    /* an unpaid missile that has landed inside its shop
                       is off the hero's bill, as one he threw would be;
                       last, so that one the landing or the target's
                       passive ruined is still billed */
                    mon_returns_obj(obj, x, y);
                    stackobj(obj);
                }
            }
        }
    }
    gt.thrownobj = 0;
    return broken;
}

/* calculate multishot volley count for mtmp throwing otmp (if not ammo) or
   shooting otmp with mwep (if otmp is ammo and mwep appropriate launcher) */
staticfn int
monmulti(
    struct monst *mtmp,
    struct obj *otmp, struct obj *mwep)
{
    int multishot = 1;

    if (otmp->quan > 1L /* no point checking if there's only 1 */
        /* ammo requires corresponding launcher be wielded */
        && (is_ammo(otmp)
               ? matching_launcher(otmp, mwep)
               /* otherwise any stackable (non-ammo) weapon */
               : otmp->oclass == WEAPON_CLASS)
        && !mtmp->mconf) {
        /* Assumes lords are skilled, princes are expert */
        if (is_prince(mtmp->data))
            multishot += 2;
        else if (is_lord(mtmp->data))
            multishot++;
        /* fake players treated as skilled (regardless of role limits) */
        else if (is_mplayer(mtmp->data))
            multishot++;
        /* Medusa is an expert archer */
        else if (mtmp->data == &mons[PM_MEDUSA])
            multishot += 2;
        /* mariliths have multiple pairs of limbs */
        else if (mtmp->data == &mons[PM_MARILITH])
            multishot += 2;

        /* this portion is different from hero multishot; from slash'em?
         */
        /* Elvenkind Craftsmanship makes for light, quick bows */
        if ((otmp->otyp == ELVEN_ARROW || otmp->otyp == DARK_ELVEN_ARROW)
            && !otmp->cursed)
            multishot++;
        /* for arrow, we checked bow&arrow when entering block, but for
           bow, so far we've only validated that otmp is a weapon stack;
           need to verify that it's a stack of arrows rather than darts */
        if (mwep
            && (mwep->otyp == ELVEN_BOW || mwep->otyp == DARK_ELVEN_BOW)
            && ammo_and_launcher(otmp, mwep) && !mwep->cursed)
            multishot++;
        /* 1/3 of launcher enchantment */
        if (ammo_and_launcher(otmp, mwep) && mwep->spe > 1)
            multishot += (long) rounddiv(mwep->spe, 3);
        /* Some randomness */
        multishot = rnd((int) multishot);

        /* class bonus */
        multishot += multishot_class_bonus(monsndx(mtmp->data), otmp, mwep);

        /* racial bonus */
        if (mwep
            && ((racial_elf(mtmp) && otmp->otyp == ELVEN_ARROW
                 && mwep->otyp == ELVEN_BOW)
                || (racial_drow(mtmp) && otmp->otyp == DARK_ELVEN_ARROW
                    && mwep->otyp == DARK_ELVEN_BOW)
                || (racial_orc(mtmp) && otmp->otyp == ORCISH_ARROW
                    && mwep->otyp == ORCISH_BOW)
                || (racial_drow(mtmp)
                    && otmp->otyp == DARK_ELVEN_CROSSBOW_BOLT
                    && mwep->otyp == DARK_ELVEN_HAND_CROSSBOW)
                || (racial_gnome(mtmp) && otmp->otyp == CROSSBOW_BOLT
                    && mwep->otyp == CROSSBOW)))
            multishot++;
    }

    if (otmp->quan < multishot)
        multishot = (int) otmp->quan;
    if (multishot < 1)
        multishot = 1;
    return multishot;
}

/* mtmp throws otmp, or shoots otmp with mwep, at hero or at monster mtarg */
staticfn void
monshoot(struct monst *mtmp, struct obj *otmp, struct obj *mwep)
{
    struct monst *mtarg = gm.mtarget;
    int dm = distmin(mtmp->mx, mtmp->my,
                     mtarg ? mtarg->mx : mtmp->mux,
                     mtarg ? mtarg->my : mtmp->muy),
        multishot = monmulti(mtmp, otmp, mwep);

    /*
     * Caller must have called linedup() to set up <gt.tbx, gt.tby>.
     */

    if (canseemon(mtmp)) {
        const char *onm;
        char onmbuf[BUFSZ], trgbuf[BUFSZ];

        if (multishot > 1) {
            /* "N arrows"; multishot > 1 implies otmp->quan > 1, so
               xname()'s result will already be pluralized */
            Snprintf(onmbuf, sizeof onmbuf, "%d %s", multishot, xname(otmp));
            onm = onmbuf;
        } else {
            /* "an arrow" */
            onm = singular(otmp, xname);
            onm = obj_is_pname(otmp) ? the(onm) : an(onm);
        }
        gm.m_shot.s = ammo_and_launcher(otmp, mwep) ? TRUE : FALSE;
        Strcpy(trgbuf, mtarg ? some_mon_nam(mtarg) : "");
        set_msg_xy(mtmp->mx, mtmp->my);
        pline("%s %s %s%s%s!", Monnam(mtmp),
              gm.m_shot.s ? "shoots" : "throws", onm,
              mtarg ? " at " : "", trgbuf);
        gm.m_shot.o = otmp->otyp;
    } else {
        gm.m_shot.o = STRANGE_OBJECT; /* don't give multishot feedback */
    }
    gm.m_shot.n = multishot;
    for (gm.m_shot.i = 1; gm.m_shot.i <= gm.m_shot.n; gm.m_shot.i++) {
        m_throw(mtmp, mtmp->mx, mtmp->my, sgn(gt.tbx), sgn(gt.tby), dm, otmp);
        /* conceptually all N missiles are in flight at once, but
           if mtmp gets killed (shot kills adjacent gas spore and
           triggers explosion, perhaps), inventory will be dropped
           and otmp might go away via merging into another stack */
        if ((DEADMONSTER(mtmp) || (mtarg && DEADMONSTER(mtarg)))
            && gm.m_shot.i < gm.m_shot.n)
            /* cancel pending shots (perhaps ought to give a message here
               since we gave one above about throwing/shooting N missiles) */
            break; /* endmultishot(FALSE); */
    }
    /* reset 'gm.m_shot' */
    gm.m_shot.n = gm.m_shot.i = 0;
    gm.m_shot.o = STRANGE_OBJECT;
    gm.m_shot.s = FALSE;
}

/* Find a target for a ranged attack; sets <gt.tbx, gt.tby> to the
   delta towards the returned target, or zeroes them when returning
   no target */
struct monst *
mfind_target(struct monst *mtmp)
{
    int dirx[8] = { 0, 1, 1, 1, 0, -1, -1, -1 },
        diry[8] = { 1, 1, 0, -1, -1, -1, 0, 1 };
    int dir, origdir = -1;
    int x, y, dx, dy;
    int i;
    struct monst *mat, *mret = (struct monst *) 0,
                 *oldmret = (struct monst *) 0;
    boolean conflicted = (Conflict && couldsee(mtmp->mx, mtmp->my)
                          && (distu(mtmp->mx, mtmp->my)
                              <= (BOLT_LIM * BOLT_LIM))
                          && !resist(mtmp, RING_CLASS, 0, 0));

    if (is_covetous(mtmp->data) && !mtmp->mtame) {
        /* find our mark and let him have it, if possible! */
        int goalx = mtmp->mgoal.x, goaly = mtmp->mgoal.y;
        struct monst *mtmp2 = isok(goalx, goaly) ? m_at(goalx, goaly)
                                                 : (struct monst *) 0;

        if (mtmp2 && m_lined_up(mtmp2, mtmp, FALSE))
            return mtmp2;

        /* kludge - attack the player first if possible */
        if (!mtmp->mpeaceful && !conflicted
            && ((mtmp->mstrategy & STRAT_STRATMASK) == STRAT_NONE)
            && lined_up(mtmp))
            return &gy.youmonst;

        for (dir = 0; dir < 8; dir++) {
            if (dirx[dir] == sgn(goalx - mtmp->mx)
                && diry[dir] == sgn(goaly - mtmp->my))
                break;
        }

        if (dir == 8) {
            gt.tbx = gt.tby = 0;
            return (struct monst *) 0;
        }

        origdir = -1;
    } else {
        dir = rn2(8);
        origdir = -1;

        /* kludge - attack the player first if possible */
        if (!mtmp->mpeaceful && !conflicted && lined_up(mtmp))
            return &gy.youmonst;
    }

    for (; dir != origdir; dir = ((dir + 1) % 8)) {
        if (origdir < 0)
            origdir = dir;

        mret = (struct monst *) 0;

        x = mtmp->mx;
        y = mtmp->my;
        dx = dirx[dir];
        dy = diry[dir];

        for (i = 0; i < BOLT_LIM; i++) {
            x += dx;
            y += dy;

            if (!isok(x, y) || !ZAP_POS(levl[x][y].typ)
                || closed_door(x, y))
                break; /* off the map or otherwise bad */

            if (!conflicted
                && ((mtmp->mpeaceful
                     && (x == mtmp->mux && y == mtmp->muy))
                    || (mtmp->mtame && x == u.ux && y == u.uy))) {
                mret = oldmret;
                break; /* don't attack you if peaceful */
            }

            if ((mat = m_at(x, y)) != 0) {
                /* i > 0 ensures this is not a close range attack */
                if (mtmp->mtame && !mat->mtame
                    && acceptable_pet_target(mtmp, mat, TRUE) && i > 0) {
                    if (!oldmret
                        || (mons[monsndx(mat->data)].difficulty
                            > mons[monsndx(oldmret->data)].difficulty)) {
                        mret = mat;
                        break;
                    }
                } else if (mm_aggression(mtmp, mat) || conflicted) {
                    if (mtmp->mtame && !conflicted
                        && !acceptable_pet_target(mtmp, mat, TRUE)) {
                        mret = oldmret;
                        break; /* not willing to attack in that
                                  direction */
                    }

                    /* Can't make some pairs work together
                       if they hate each other on principle */
                    if ((conflicted
                         || (!(mtmp->mtame && mat->mtame) || !rn2(5)))
                        && i > 0) {
                        if (!oldmret
                            || (mons[monsndx(mat->data)].difficulty
                                > mons[monsndx(oldmret->data)]
                                      .difficulty)) {
                            mret = mat;
                            break;
                        }
                    }
                }

                if (mtmp->mtame && mat->mtame) {
                    mret = oldmret;
                    break; /* Not going to hit friendlies unless they
                              already hate them, as above */
                }
            }
        }
        /* keep the best find so far; a later direction that finds
           nothing must not discard it */
        if (mret)
            oldmret = mret;
    }

    if (oldmret != (struct monst *) 0) {
        gt.tbx = (oldmret->mx - mtmp->mx);
        gt.tby = (oldmret->my - mtmp->my);
        return oldmret; /* should be the strongest monster that's not
                           behind a friendly */
    }
    /* Nothing lined up? */
    gt.tbx = gt.tby = 0;
    return (struct monst *) 0;
}

/* an object launched by someone/thing other than player attacks a monster;
   return 1 if the object has stopped moving (hit or its range used up);
   can anger the monster, if this happened due to hero (eg. exploding
   bag of holding throwing the items) */
boolean
ohitmon(
    struct monst *magr, /* monster that launched the missile, if any */
    struct monst *mtmp, /* accidental target, located at <gb.bhitpos.x,.y> */
    struct obj *otmp,   /* missile; might be destroyed by drop_throw */
    int range,          /* how much farther will object travel if it misses;
                         * use -1 to signify to keep going even after hit,
                         * unless it's gone (for rolling_boulder_traps) */
    boolean verbose) /* give messages even when you can't see what happened */
{
    int damage, tmp;
    boolean vis, ismimic, objgone;
    struct obj *mon_launcher = gm.marcher ? MON_WEP(gm.marcher) : NULL;

    /* assert(otmp != NULL); */
    gn.notonhead = (gb.bhitpos.x != mtmp->mx || gb.bhitpos.y != mtmp->my);
    ismimic = M_AP_TYPE(mtmp) && M_AP_TYPE(mtmp) != M_AP_MONSTER;
    vis = cansee(gb.bhitpos.x, gb.bhitpos.y);
    if (vis)
        observe_object(otmp);

    tmp = 5 + find_mac(mtmp) + omon_adj(magr, mtmp, otmp, FALSE);
    /* High level monsters will be more likely to hit */
    /* This check applies only if this monster is the target
     * the archer was aiming at. */
    if (gm.marcher && gm.mtarget == mtmp) {
        if (gm.marcher->m_lev > 5)
            tmp += gm.marcher->m_lev - 5;
        if (mon_launcher && mon_launcher->oartifact)
            tmp += spec_abon(mon_launcher, mtmp);
    }
    if (tmp < rnd(20)) {
        if (!ismimic) {
            if (vis)
                miss(distant_name(otmp, mshot_xname), mtmp);
            else if (verbose && !gm.mtarget)
                pline("It is missed.");
        }
        if (!range) { /* Last position; object drops */
            /* unless its tether pulls it back to the thrower */
            if (otmp != tethered_missile)
                (void) drop_throw(otmp, 0, mtmp->mx, mtmp->my);
            return 1;
        }
    } else if (otmp->oclass == POTION_CLASS) {
        if (ismimic)
            seemimic(mtmp);
        mtmp->msleeping = 0;
        /* probably thrown by a monster rather than 'other', but the
           distinction only matters when hitting the hero */
        if (magr && magr->mtame)
            set_pet_killer(magr);
        potionhit(mtmp, otmp, POTHIT_OTHER_THROW);
        /* the potion may not have killed; clear leftover attribution */
        set_pet_killer((struct monst *) 0);
        return 1;
    } else {
        boolean harmless = (stone_missile(otmp) && passes_rocks(mtmp->data));

        damage = dmgval(magr, otmp, mtmp);
        if (otmp->otyp == ACID_VENOM
            && (resists_acid(mtmp) || defended(mtmp, AD_ACID)))
            damage = 0;
        /* elven types hate orcs */
        if (magr && (racial_elf(magr) || racial_drow(magr))
            && racial_orc(mtmp))
            damage++;
        if (ismimic)
            seemimic(mtmp);
        mtmp->msleeping = 0;
        Soundeffect(se_splat_egg, 35);
        if (vis) {
            if (otmp->otyp == EGG) {
                pline("Splat!  %s is hit with %s egg!", Monnam(mtmp),
                      (otmp->known && ismnum(otmp->corpsenm))
                          ? an(safe_mons(otmp->corpsenm).pmnames[NEUTRAL])
                          : "an");
            } else {
                char how[BUFSZ];

                if (!harmless)
                    Strcpy(how, exclam(damage)); /* "!" or "." */
                else
                    Sprintf(how, " but passes harmlessly through %.9s.",
                            mhim(mtmp));
                hit(distant_name(otmp, mshot_xname), mtmp, how);
            }
        } else if (verbose && !gm.mtarget)
            pline("%s%s is hit%s", (otmp->otyp == EGG) ? "Splat!  " : "",
                  Monnam(mtmp), exclam(damage));

        if (otmp->opoisoned && is_poisonable(otmp)) {
            if (resists_poison(mtmp) || defended(mtmp, AD_DRST)) {
                if (vis)
                    pline_The("poison doesn't seem to affect %s.",
                              mon_nam(mtmp));
            } else {
                if (rn2(30)) {
                    damage += rnd(6);
                } else {
                    if (vis)
                        pline_The("poison was deadly...");
                    /* doubled: damage_mon() halves physical damage for
                       an SPFX_HPHDAM carrier */
                    damage = 2 * mtmp->mhp;
                }
            }
        }
        if (otmp->otainted && is_poisonable(otmp)) {
            if (resists_sleep(mtmp) || defended(mtmp, AD_SLEE)) {
                if (vis)
                    pline_The("drow poison doesn't seem to affect %s.",
                              mon_nam(mtmp));
            } else {
                if (!rn2(3)) {
                    damage += rnd(2);
                } else {
                    if (sleep_monst(mtmp, rn2(3) + 2, WEAPON_CLASS)) {
                        if (vis)
                            pline("%s loses consciousness.", Monnam(mtmp));
                        slept_monst(mtmp);
                    }
                }
            }
        }
        if (otmp->otyp == BARBED_NEEDLE) {
            if (resists_poison(mtmp) || defended(mtmp, AD_DRCO)) {
                if (vis)
                    pline_The("poison doesn't seem to affect %s.",
                              mon_nam(mtmp));
            } else {
                if (rn2(30)) {
                    damage += rnd(6);
                } else {
                    if (vis)
                        pline_The("poison was deadly...");
                    /* doubled: damage_mon() halves physical damage for
                       an SPFX_HPHDAM carrier */
                    damage = 2 * mtmp->mhp;
                }
            }
        }
        if (!DEADMONSTER(mtmp)
            && mon_hates_material(mtmp, otmp->material)) {
            /* note: extra material damage is handled by dmgval() */
            searmsg((struct monst *) 0, mtmp, otmp, FALSE);
        }
        if (!DEADMONSTER(mtmp)
            && (otmp->oartifact
                || ((otmp->oclass == WEAPON_CLASS || is_weptool(otmp)
                     || is_bullet(otmp))
                    && (otmp->oprops & ITEM_PROP_MASK)))) {
            /* damage from objects with offensive object properties; a
               surge that catches the hero is the thrower's kill */
            gt.thrower = magr;
            (void) artifact_hit((struct monst *) 0, mtmp, otmp, &damage, 0);
            gt.thrower = 0;
        }

        if (ammo_stack)
            ammo_stack->oprops_known |= otmp->oprops_known;

        if (otmp->otyp == ACID_VENOM && cansee(mtmp->mx, mtmp->my)) {
            if (resists_acid(mtmp) || defended(mtmp, AD_ACID)) {
                if (vis || (verbose && !gm.mtarget))
                    pline("%s is unaffected.", Monnam(mtmp));
            } else {
                if (vis)
                    pline_The("%s burns %s!", hliquid("acid"), mon_nam(mtmp));
                else if (verbose && !gm.mtarget)
                    pline("It is burned!");
            }
        }
        if (otmp->otyp == EGG && safe_touch_petrifies(otmp->corpsenm)) {
            /* the target starts turning to stone (a golem or an ent
               changes form at once); the hero is credited on the same
               test as for the missile's damage below */
            if (resists_ston(mtmp) || defended(mtmp, AD_STON))
                damage = 0;
            else
                start_mon_stoning(mtmp, !svc.context.mon_moving, magr);
        }

        /* might already be dead (if petrified) */
        if (!harmless && !DEADMONSTER(mtmp)) {
            /* don't blame hero for unknown rolling boulder trap */
            boolean hero_blamed = (!svc.context.mon_moving
                                   && (otmp->otyp != BOULDER || range >= 0
                                       || otmp->otrapped));

            if (damage_mon(mtmp, damage, AD_PHYS, hero_blamed)) {
                if (vis || (verbose && !gm.mtarget))
                    pline("%s is %s!", Monnam(mtmp),
                          (nonliving(mtmp->data) || is_vampshifter(mtmp)
                           || !canspotmon(mtmp)) ? "destroyed" : "killed");
                if (hero_blamed) {
                    xkilled(mtmp, XKILL_NOMSG);
                } else {
                    if (magr && magr->mtame)
                        set_pet_killer(magr);
                    mondied(mtmp);
                }
            }
        }

        /* blinding venom and cream pie do 0 damage, but verify
           that the target is still alive anyway */
        if (!DEADMONSTER(mtmp)
            && can_blnd((struct monst *) 0, mtmp,
                        (uchar) ((otmp->otyp == BLINDING_VENOM
                                  || otmp->otyp == SNOWBALL) ? AT_SPIT
                                                             : AT_WEAP),
                        otmp)) {
            if (vis && mtmp->mcansee)
                /* shorten object name to reduce redundancy in the
                   two message [first via hit() above] sequence:
                   "The {splash of venom,cream pie} hits <mon>."
                   "<Mon> is blinded by the {venom,pie}." */
                pline("%s is blinded by %s.", Monnam(mtmp),
                      the((otmp->otyp == SNOWBALL) ? "snowball"
                          : (otmp->oclass == VENOM_CLASS) ? "venom"
                            : (otmp->otyp == CREAM_PIE) ? "pie"
                              : xname(otmp))); /* catchall; not used */
            mtmp->mcansee = 0;
            tmp = (int) mtmp->mblinded + rnd(25) + 20;
            if (tmp > 127)
                tmp = 127;
            mtmp->mblinded = tmp;
        }

        if (!DEADMONSTER(mtmp) && otmp->otyp == BALL_OF_WEBBING
            && !t_at(mtmp->mx, mtmp->my)) {
            struct trap *web = maketrap(mtmp->mx, mtmp->my, WEB);

            if (web) {
                (void) mintrap(mtmp, NO_TRAP_FLAGS);
                web_unseats_rider(mtmp);
            }
        }

        if (!DEADMONSTER(mtmp) && !svc.context.mon_moving)
            setmangry(mtmp, TRUE);

        if (otmp == tethered_missile) {
            /* m_throw() pulls it back along its tether; the target's
               passive response still gets at it, as in drop_throw() */
            if (!DEADMONSTER(mtmp)
                && passive_obj(mtmp, otmp, (struct attack *) 0)
                       == ER_DESTROYED)
                tethered_missile = (struct obj *) 0;
            return TRUE;
        }
        objgone = drop_throw(otmp, 1, gb.bhitpos.x, gb.bhitpos.y);
        if (!objgone && range == -1) { /* special case */
            obj_extract_self(otmp);    /* free it for motion again */
            return FALSE;
        }
        return TRUE;
    }
    return FALSE;
}

/* hero catches gem thrown by mon iff poly'd into unicorn and able to
   act; might drop it */
staticfn boolean
ucatchgem(
    struct obj *gem,   /* caller has verified gem->oclass */
    struct monst *mon)
{
    /* won't catch rock or gray stone; catch (then drop) worthless glass;
       a helpless hero doesn't catch, as in u_catch_thrown_obj() */
    if (gem->otyp <= LAST_GLASS_GEM && is_unicorn(gy.youmonst.data)
        && gm.multi >= 0) {
        char *gem_xname = xname(gem),
             *mon_s_name = s_suffix(mon_nam(mon));

        if (gem->otyp >= FIRST_GLASS_GEM) {
            You("catch the %s.", gem_xname);
            You("are not interested in %s junk.", mon_s_name);
            makeknown(gem->otyp);
            dropy(gem);
        } else {
            You("accept %s gift in the spirit in which it was intended.",
                mon_s_name);
            (void) hold_another_object(gem, "You catch, but drop, %s.",
                                       gem_xname, "You catch:");
        }
        return TRUE;
    }
    return FALSE;
}

/* hero may catch thrown obj. it is added to inventory, if possible;
   only a martial artist at Skilled or better with empty hands (bracers
   are fine) who isn't helpless makes the catch */
staticfn boolean
u_catch_thrown_obj(struct obj *otmp)
{
    int catch_chance = 100 - ACURR(A_DEX) - (Role_if(PM_MONK) ? 20 : 0);

    if (martial_bonus() && P_SKILL(P_MARTIAL_ARTS) >= P_SKILLED
        && !uwep && !u.twoweap && (!uarms || is_bracer(uarms))
        && !Hidinshell && gm.multi >= 0
        && !Blind && !Confusion && !Stunned && !Fumbling
        && otmp->oclass != VENOM_CLASS
        && !nohands(gy.youmonst.data)
        && calc_capacity(otmp->owt) <= SLT_ENCUMBER && !rn2(catch_chance)) {
        char buf[BUFSZ];

        Snprintf(buf, BUFSZ, "You catch the %s!", simpleonames(otmp));
        (void) hold_another_object(otmp, "You catch, but drop, the %s.",
                                   simpleonames(otmp), buf);
        return TRUE;
    }
    return FALSE;
}

#define MT_FLIGHTCHECK(pre,forcehit) \
    (/* missile hits edge of screen */                                 \
     !isok(gb.bhitpos.x + dx, gb.bhitpos.y + dy)                       \
     /* missile hits the wall */                                       \
     || IS_OBSTRUCTED(levl[gb.bhitpos.x + dx][gb.bhitpos.y + dy].typ)  \
     /* missile hit closed door */                                     \
     || closed_door(gb.bhitpos.x + dx, gb.bhitpos.y + dy)              \
     /* missile might hit iron bars */                                 \
     /* the random chance for small objects hitting bars is */         \
     /* skipped when reaching them at point blank range */             \
     || (levl[gb.bhitpos.x + dx][gb.bhitpos.y + dy].typ == IRONBARS    \
         && hits_bars(&singleobj,                                      \
                      gb.bhitpos.x, gb.bhitpos.y,                      \
                      gb.bhitpos.x + dx, gb.bhitpos.y + dy,            \
                      ((pre) ? 0 : forcehit), 0))                      \
     /* Thrown objects "sink" */                                       \
     || ((!(pre) && IS_SINK(levl[gb.bhitpos.x][gb.bhitpos.y].typ))     \
         || IS_FORGE(levl[gb.bhitpos.x][gb.bhitpos.y].typ))            \
     )

void
m_throw(
    struct monst *mon,      /* launching monster */
    coordxy x, coordxy y,   /* launch point */
    coordxy dx, coordxy dy, /* direction */
    int range,              /* maximum distance */
    struct obj *obj)        /* missile (or stack providing it) */
{
    struct monst *mtmp;
    struct obj *singleobj;
    boolean forcehit;
    char sym = obj->oclass;
    int hitu = 0, oldumort, blindinc = 0;
    const struct throw_and_return_weapon *arw = autoreturn_weapon(obj);
    boolean tethered_weapon =
                (obj == MON_WEP(mon) && arw && arw->tethered != 0),
            return_flightpath = FALSE;

    gb.bhitpos.x = x;
    gb.bhitpos.y = y;
    gn.notonhead = FALSE; /* reset potentially stale value */
    ammo_stack = obj;

    if (obj->quan == 1L) {
        /*
         * Remove object from minvent.  This cannot be done later on;
         * what if the player dies before then, leaving the monster
         * with 0 daggers?  (This caused the infamous 2^32-1 orcish
         * dagger bug).
         *
         * VENOM is not in minvent--it should already be OBJ_FREE.
         * The extract below does nothing.
         */

        /* not possibly_unwield(), which checks the object's location,
           not its existence */
        if (MON_WEP(mon) == obj)
            setmnotwielded(mon, obj);
        if (MON_WEP2(mon) == obj)
            setmnotwielded2(mon, obj);
        obj_extract_self(obj);
        singleobj = obj;
        obj = (struct obj *) 0;
    } else {
        singleobj = splitobj(obj, 1L);
        obj_extract_self(singleobj);
    }
    /* global pointer for missile object in OBJ_FREE state */
    gt.thrownobj = singleobj;

    singleobj->owornmask = 0L; /* threw one of multiple weapons in hand? */
    if (!canseemon(mon))
        clear_dknown(singleobj); /* singleobj->dknown = 0; */

    if ((singleobj->cursed || singleobj->greased) && (dx || dy) && !rn2(7)) {
        if (canseemon(mon) && flags.verbose) {
            if (is_ammo(singleobj))
                pline("%s misfires!", Monnam(mon));
            else
                pline("%s as %s throws it!", Tobjnam(singleobj, "slip"),
                      mon_nam(mon));
        }
        dx = rn2(3) - 1;
        dy = rn2(3) - 1;
        /* check validity of new direction */
        if (!dx && !dy) {
            (void) drop_throw(singleobj, 0, gb.bhitpos.x, gb.bhitpos.y);
            ammo_stack = (struct obj *) 0;
            return;
        }
    }

    if (MT_FLIGHTCHECK(TRUE, 0)) {
        /* MT_FLIGHTCHECK includes a call to hits_bars, which can end up
           destroying singleobj and setting it to null if it's any of
           certain breakable objects like glass weapons */
        if (singleobj)
            (void) drop_throw(singleobj, 0, gb.bhitpos.x, gb.bhitpos.y);
        ammo_stack = (struct obj *) 0;
        return;
    }
    gm.mesg_given = 0; /* a 'missile misses' message has not yet been shown */

    /* Note: drop_throw may destroy singleobj.  Since obj must be destroyed
     * early to avoid the dagger bug, anyone who modifies this code should
     * be careful not to use either one after it's been freed.
     */
    if (sym) {
        if (!tethered_weapon) {
            tmp_at(DISP_FLASH, obj_to_glyph(singleobj, rn2_on_display_rng));
        } else {
            tmp_at(DISP_TETHER, obj_to_glyph(singleobj, rn2_on_display_rng));
            /*
             * Considerations for a tethered object based on throwit()/bhit() :
             * - wall of water/lava will stop items, and triggers return.
             * - iron bars will stop items, and triggers return.
             * - pass harmlessly through shades.
             * X stops forward motion at hit monster/hero, triggers return.
             * - closed door will stop item's forward motion, triggers return.
             * - sinks stop forward motion, triggers fall, then return.
             * - object can get tangled in a web, no return (tether snaps?).
             * On return:
             * X rn2(100) chance of returning to thrower's location.
             * X if impaired and rn2(100) == 0,
             *      -50/50 chance of landing on the ground.
             *      -50/50 chance of hitting the thrower and causing
             *       rnd(3) damage.
             *
             */
        }
    }
    if (tethered_weapon)
        tethered_missile = singleobj; /* see ohitmon() */
    while (range-- > 0) { /* Actually the loop is always exited by break */
        singleobj->ox = gb.bhitpos.x += dx;
        singleobj->oy = gb.bhitpos.y += dy;
        if (cansee(gb.bhitpos.x, gb.bhitpos.y))
            observe_object(singleobj);

        mtmp = m_at(gb.bhitpos.x, gb.bhitpos.y);
        if (mtmp && shade_miss(mon, mtmp, singleobj, TRUE, TRUE)) {
            /* if mtmp is a shade and missile passes harmlessly through it,
               give message and skip it in order to keep going */
            mtmp = (struct monst *) 0;
        } else if (mtmp) {
            if (ohitmon(mon, mtmp, singleobj, range, TRUE)) {
                /* ohitmon() held a tethered weapon back for its return
                   journey, or cleared tethered_missile when a passive
                   response destroyed it */
                if (tethered_weapon) {
                    if (tethered_missile)
                        return_flightpath = TRUE;
                    else
                        singleobj = (struct obj *) 0;
                }
                break;
            }
        } else if (u_at(gb.bhitpos.x, gb.bhitpos.y)) {
            if (gm.multi)
                nomul(0);

            /* hero might be poly'd into a unicorn */
            if (singleobj->oclass == GEM_CLASS && ucatchgem(singleobj, mon))
                break;

            if (!tethered_weapon && u_catch_thrown_obj(singleobj))
                break;

            if (singleobj->oclass == POTION_CLASS) {
                potionhit(&gy.youmonst, singleobj, POTHIT_MONST_THROW);
                break;
            }
            oldumort = u.umortality;

            switch (singleobj->otyp) {
            case EGG:
                if (!safe_touch_petrifies(singleobj->corpsenm)) {
                    impossible("monster throwing egg type %d",
                               singleobj->corpsenm);
                    hitu = 0;
                    break;
                }
                FALLTHROUGH;
                /*FALLTHRU*/
            case CREAM_PIE:
            case BLINDING_VENOM:
            case SNOWBALL:
            case BALL_OF_WEBBING:
                gt.thrower = mon; /* for death attribution */
                hitu = thitu(8, 0, &singleobj, (char *) 0);
                gt.thrower = 0;
                break;
            default:
                {
                    int dam, hitv;

                    dam = dmgval(mon, singleobj, &gy.youmonst);
                    hitv = 3 - distmin(u.ux, u.uy, mon->mx, mon->my);
                    if (hitv < -4)
                        hitv = -4;
                    /* [elves get a shooting bonus, orcs don't...] */
                    if (racial_elf(mon)
                        && objects[singleobj->otyp].oc_skill == -P_BOW) {
                        hitv++;
                        if (MON_WEP(mon) && MON_WEP(mon)->otyp == ELVEN_BOW)
                            hitv++;
                        if (singleobj->otyp == ELVEN_ARROW)
                            dam++;
                    }
                    if (racial_drow(mon)
                        && objects[singleobj->otyp].oc_skill == -P_BOW) {
                        hitv++;
                        if (MON_WEP(mon)
                            && MON_WEP(mon)->otyp == DARK_ELVEN_BOW)
                            hitv++;
                        if (singleobj->otyp == DARK_ELVEN_ARROW)
                            dam++;
                    }
                    if (bigmonst(gy.youmonst.data))
                        hitv++;
                    hitv += 8 + singleobj->spe;
                    /* M3_ACCURATE monsters get a significant bonus here */
                    if ((has_erac(mon) && (ERAC(mon)->mflags3 & M3_ACCURATE))
                        || (!has_erac(mon) && is_accurate(mon->data)))
                        hitv += mon->m_lev;
                    /* drow are affected by being in both the light or
                       the dark */
                    if (racial_drow(mon)) {
                        if (spot_is_dark(mon->mx, mon->my))
                            hitv += (mon->m_lev / 6) + 2;
                        else
                            hitv -= 3;
                    }
                    if (dam < 1)
                        dam = 1;
                    /* giants are especially vulnerable to sling damage */
                    if (maybe_polyd(is_giant(gy.youmonst.data),
                                    Race_if(PM_GIANT))
                        && MON_WEP(mon) && MON_WEP(mon)->otyp == SLING)
                        dam *= 2;
                    if (singleobj->otyp != ACID_VENOM)
                        dam = Maybe_Adjust_Phys(dam, singleobj->otyp);
                    /* for death attribution -> thrown/fired by */
                    gt.thrower = mon;
                    hitu = thitu(hitv, dam, &singleobj, (char *) 0);
                    gt.thrower = 0;
                }
            }
            if (hitu
                && ((singleobj->opoisoned && is_poisonable(singleobj))
                    || singleobj->otyp == BARBED_NEEDLE)) {
                char onmbuf[BUFSZ], knmbuf[BUFSZ];

                Strcpy(onmbuf, xname(singleobj));
                Strcpy(knmbuf, killer_xname(singleobj));
                /* a lethal dose is the thrower's kill, under the missile's
                   own name; poisoned()'s instant kill ignores polymorph */
                set_monster_killer(mon, TRUE);
                poisoned(onmbuf,
                         (singleobj->otyp == BARBED_NEEDLE) ? A_CON : A_STR,
                         knmbuf,
                         /* if damage triggered life-saving,
                            poison is limited to attrib loss */
                         (u.umortality > oldumort) ? 0 : 10, TRUE,
                         (struct monst *) 0);
                clear_monster_killer(mon);
            }
            if (hitu && singleobj->otainted && is_poisonable(singleobj)) {
                if (how_resistant(SLEEP_RES) == 100) {
                    monstseesu(M_SEEN_SLEEP);
                    pline_The("drow poison doesn't seem to affect you.");
                } else {
                    /* a fatal dose is the thrower's kill */
                    int taintdmg;

                    if (!rn2(3)) {
                        taintdmg = resist_reduce(rnd(2), POISON_RES);
                        set_monster_killer_hp(mon, taintdmg, TRUE);
                        losehp(taintdmg, xname(singleobj), KILLED_BY_AN);
                    } else {
                        if (u.usleep) { /* don't let sleep effect stack */
                            taintdmg = resist_reduce(rnd(2), POISON_RES);
                            set_monster_killer_hp(mon, taintdmg, TRUE);
                            losehp(taintdmg, xname(singleobj), KILLED_BY_AN);
                        } else {
                            You("lose consciousness.");
                            taintdmg = resist_reduce(rnd(2), POISON_RES);
                            set_monster_killer_hp(mon, taintdmg, TRUE);
                            losehp(taintdmg, xname(singleobj), KILLED_BY_AN);
                            fall_asleep(-resist_reduce(rn2(3) + 2, SLEEP_RES),
                                        TRUE);
                        }
                    }
                }
            }
            if (hitu && can_blnd((struct monst *) 0, &gy.youmonst,
                                 (uchar) ((singleobj->otyp == BLINDING_VENOM
                                           || singleobj->otyp == SNOWBALL)
                                             ? AT_SPIT
                                             : AT_WEAP),
                                 singleobj)) {
                blindinc = rnd(25);
                if (singleobj->otyp == CREAM_PIE) {
                    if (!Blind)
                        pline("Yecch!  You've been creamed.");
                    else
                        pline("There's %s sticky all over your %s.",
                              something, body_part(FACE));
                } else if (singleobj->otyp == BLINDING_VENOM
                           || singleobj->otyp == SNOWBALL) {
                    const char *eyes = body_part(EYE);

                    if (eyecount(gy.youmonst.data) != 1)
                        eyes = makeplural(eyes);
                    /* venom (or snow) in the eyes */
                    if (!Blind) {
                        if (singleobj->otyp == SNOWBALL)
                            pline_The("snowball blinds you.");
                        else
                            pline_The("venom blinds you.");
                    } else
                        Your("%s %s.", eyes, vtense(eyes, "sting"));
                }
            }
            if (hitu && singleobj->otyp == BALL_OF_WEBBING
                && !t_at(u.ux, u.uy)) {
                /* webbing will not form over liquid or air */
                struct trap *web = maketrap(u.ux, u.uy, WEB);

                if (web) {
                    pline("%s entangles you in a web%s", Monnam(mon),
                          is_giant(gy.youmonst.data)
                              ? ", but you rip through it!"
                              : (webmaker(gy.youmonst.data)
                                 || maybe_polyd(is_drow(gy.youmonst.data),
                                                Race_if(PM_DROW)))
                                  ? ", but you easily disentangle yourself."
                                  : "!");
                    dotrap(web, NOWEBMSG);
                    if (u.usteed && u.utrap)
                        dismount_steed(DISMOUNT_FELL);
                }
            }
            if (hitu && singleobj->otyp == EGG) {
                if (!Stoned && !Stone_resistance
                    && !(poly_when_stoned(gy.youmonst.data)
                         && polymon(stoned_form(gy.youmonst.data)))) {
                    make_stoned(5L, (char *) 0, KILLED_BY, "");
                }
            }
            stop_occupation();
            if (hitu) {
                if (!tethered_weapon) {
                    (void) drop_throw(singleobj, hitu, u.ux, u.uy);
                } else if (passive_obj(&gy.youmonst, singleobj,
                                       (struct attack *) 0)
                           == ER_DESTROYED) {
                    /* the hero's passive response consumed it, as it
                       would in drop_throw() */
                    singleobj = (struct obj *) 0;
                } else {
                    /* ready for return journey */
                    return_flightpath = TRUE;
                }
                break;
            }
        }

        forcehit = !rn2(5);
        if (!range || MT_FLIGHTCHECK(FALSE, forcehit)) {
            /* end of path or blocked */
            if (singleobj) { /* hits_bars might have destroyed it */
                /* note: pline(The(missile)) rather than pline_The(missile)
                   in order to get "Grimtooth" rather than "The Grimtooth" */
                if (range && cansee(gb.bhitpos.x, gb.bhitpos.y)
                    && IS_SINK(levl[gb.bhitpos.x][gb.bhitpos.y].typ))
                    pline("%s %s onto the sink.", The(mshot_xname(singleobj)),
                          otense(singleobj, Hallucination ? "plop" : "drop"));
                else if (range && cansee(gb.bhitpos.x, gb.bhitpos.y)
                         && IS_FORGE(levl[gb.bhitpos.x][gb.bhitpos.y].typ))
                    pline("%s %s onto the forge.",
                          The(mshot_xname(singleobj)),
                          otense(singleobj, Hallucination ? "boop" : "drop"));
                else if (gm.m_shot.n > 1
                         && (!gm.mesg_given
                             || gb.bhitpos.x != u.ux || gb.bhitpos.y != u.uy)
                         && (cansee(gb.bhitpos.x, gb.bhitpos.y)
                             || (gm.marcher && canseemon(gm.marcher))))
                    pline("%s misses.", The(mshot_xname(singleobj)));
                if (!tethered_weapon) {
                    (void) drop_throw(singleobj, 0,
                                      gb.bhitpos.x, gb.bhitpos.y);
                } else {
                    /*ready for return journey */
                    return_flightpath = TRUE;
                }
            }
            break;
        }
        tmp_at(gb.bhitpos.x, gb.bhitpos.y);
        nh_delay_output();
    }
    tmp_at(gb.bhitpos.x, gb.bhitpos.y);
    nh_delay_output();
    if (tethered_weapon)
        tethered_missile = (struct obj *) 0;
    if (return_flightpath && DEADMONSTER(mon)) {
        /* the thrower died while its weapon was in flight (the monster
           it hit was a gas spore beside it, perhaps); nothing is left
           to pull it back; drop it before ending the tether display,
           whose redraw of the path then shows it */
        (void) drop_throw(singleobj, 0, gb.bhitpos.x, gb.bhitpos.y);
        tmp_at(DISP_END, 0);
    } else if (arw && return_flightpath) {
        return_from_mtoss(mon, singleobj, tethered_weapon);
        /* mon could be DEADMONSTER now */
    } else {
        tmp_at(DISP_END, 0);
    }
    gm.mesg_given = 0; /* reset */

    if (blindinc) {
        u.ucreamed += blindinc;
        make_blinded(BlindedTimeout + (long) blindinc, FALSE);
        if (!Blind)
            Your1(vision_clears);
    }
    /* note: all early returns follow drop_throw() which clears thrownobj */
    gt.thrownobj = 0;
    ammo_stack = (struct obj *) 0;
    return;
}

#undef MT_FLIGHTCHECK

staticfn void
return_from_mtoss(
    struct monst *magr,
    struct obj *otmp,
    boolean tethered_weapon)
{
    boolean impaired = (magr->mconf || magr->mstun || magr->mblinded),
            notcaught = FALSE, hits_thrower = FALSE;
    coordxy x = gb.bhitpos.x, y = gb.bhitpos.y;
    int made_it_back = rn2(100), dmg = 0;

    if (otmp && made_it_back) {
        /* it made it back to thrower's location */
        if (tethered_weapon) {
            tmp_at(DISP_END, BACKTRACK);
        } else {
            int dx = sgn(x - magr->mx),
                dy = sgn(y - magr->my);

            if (x != magr->mx || y != magr->my) {
                tmp_at(DISP_FLASH, obj_to_glyph(otmp, rn2_on_display_rng));
                while (isok(x, y) && (x != magr->mx || y != magr->my)) {
                    tmp_at(x, y);
                    nh_delay_output();
                    x -= dx;
                    y -= dy;
                }
                tmp_at(DISP_END, 0);
            }
        }
        x = magr->mx;
        y = magr->my;
        if (!impaired && rn2(100)) {
            if (canseemon(magr))
                pline("%s to %s %s!", Tobjnam(otmp, "return"),
                      s_suffix(mon_nam(magr)), mbodypart(magr, HAND));
            /* add_to_minv() returns 1 when otmp merged into another
               stack and was freed; only a separate object is wielded */
            if (otmp && !add_to_minv(magr, otmp) && tethered_weapon) {
                magr->mw = otmp;
                otmp->owornmask |= W_WEP;
            }
            if (cansee(x, y))
                newsym(x, y);
        } else {
            boolean mlevitating = FALSE;  /* msg future-proofing only */

            dmg = rn2(2);
            if (!dmg) {
                if (canseemon(magr)) {
                    pline("%s back to %s, landing %s %s %s.",
                          Tobjnam(otmp, "return"), mon_nam(magr),
                          mlevitating ? "beneath" : "at", mhis(magr),
                          makeplural(mbodypart(magr, FOOT)));
                } else if (!Deaf) {
                    You_hear("%s land near %s.", Something, mon_nam(magr));
                }
            } else {
                dmg += rnd(3);
                if (canseemon(magr)) {
                    pline("%s back toward %s, hitting %s %s!",
                          Tobjnam(otmp, "fly"), mon_nam(magr),
                          mhis(magr), body_part(ARM));
                } else if (!Deaf) {
                    You_hear("%s hit %s with a thud!", something,
                             mon_nam(magr));
                }
                hits_thrower = TRUE;
            }
            notcaught = TRUE;
        }
    } else {
        /* it didn't make it back to thrower's location */
        if (tethered_weapon)
            tmp_at(DISP_END, 0);
        You_hear("a loud snap!");
        notcaught = TRUE;
    }
    if (otmp) {
        if (hits_thrower) {
            if (otmp->oartifact) {
                /* a surge that catches the hero is the thrower's kill */
                gt.thrower = magr;
                (void) artifact_hit((struct monst *) 0, magr, otmp, &dmg, 0);
                gt.thrower = 0;
            }
            /* an artifact instakill arm may already have killed magr */
            if (!DEADMONSTER(magr)
                && damage_mon(magr, dmg, AD_PHYS, FALSE))
                monkilled(magr, canspotmon(magr) ? "" : (char *) 0,
                          AD_PHYS);
        }
        if (notcaught) {
            (void) snuff_candle(otmp);
            if (!ship_object(otmp, x, y, FALSE)) {
                /* an unpaid returning weapon that falls inside its shop
                   is off the hero's bill */
                mon_returns_obj(otmp, x, y);
                if (flooreffects(otmp, x, y, "drop")) {
                    if (cansee(x, y))
                        newsym(x, y);
                    return;
                }
                place_object(otmp, x, y);
                stackobj(otmp);
            }
            if (!Deaf && !Underwater) {
                /* Some sound effects when item lands in water or lava */
                if (is_pool(x, y) || (is_lava(x, y) && !is_flammable(otmp))) {
                    Soundeffect(se_splash, 50);
                    pline((weight(otmp) > 9) ? "Splash!" : "Plop!");
                }
            }
            if (obj_sheds_light(otmp))
                gv.vision_full_recalc = 1;
        }
    }
    if (cansee(x, y))
        newsym(x, y);
}

/* Monster throws item at another monster */
int
thrwmm(struct monst *mtmp, struct monst *mtarg)
{
    struct obj *otmp, *mwep;
    coordxy x, y;
    boolean ispole;
    int res = M_ATTK_MISS;
    /* Save outer archer/target in case monshoot() ends up calling back
       into another ranged attack (e.g. an explosion or passive
       retaliation fires a shot of its own) and clobbers the pointers */
    struct monst *saved_archer = gm.marcher, *saved_target = gm.mtarget;

    /* set the target first: select_rwep(), here and inside
       mon_wield_item(), measures a throw-and-return weapon's reach to
       it, so a target beyond the tether gets the other missiles, and
       leaves polearms out */
    gm.mtarget = mtarg;

    /* Polearms won't be applied by monsters against other monsters */
    if (mtmp->weapon_check == NEED_WEAPON || !MON_WEP(mtmp)) {
        /* a monster with a breath or a gaze can get here with the hero
           next to it; it doesn't draw a bow then, nor does any for lack of
           something to shoot (see thrwmu()) */
        if (m_keeps_melee_weapon(mtmp)
            || (MON_WEP(mtmp) && !select_rwep(mtmp)))
            goto done;
        mtmp->weapon_check = NEED_RANGED_WEAPON;
        /* mon_wield_item resets weapon_check as appropriate */
        if (mon_wield_item(mtmp) != 0)
            goto done;
    }

    /* Pick a weapon */
    otmp = select_rwep(mtmp);
    if (!otmp)
        goto done;
    ispole = is_pole(otmp);

    x = mtmp->mx;
    y = mtmp->my;

    mwep = MON_WEP(mtmp); /* wielded weapon */

    if (!ispole && m_lined_up(mtarg, mtmp, FALSE)) {
        int chance = max(BOLT_LIM - distmin(x, y, mtarg->mx, mtarg->my), 1);

        if (!mtarg->mflee || !rn2(chance)) {
            if (ammo_and_launcher(otmp, mwep)
                && dist2(mtmp->mx, mtmp->my, mtarg->mx, mtarg->my)
                   > PET_MISSILE_RANGE2)
                goto done; /* Out of range */
            gm.marcher = mtmp;
            monshoot(mtmp, otmp, mwep); /* multishot shooting or throwing */
            nomul(0);
            res = M_ATTK_HIT;
        }
    }
 done:
    gm.marcher = saved_archer;
    gm.mtarget = saved_target;
    return res;
}

/* monster spits substance at monster */
int
spitmm(struct monst *mtmp, struct attack *mattk, struct monst *mtarg)
{
    struct obj *otmp;

    if (mtmp->mcan) {
        /* the dry rattle is for venom spitters; snow golems, spiders,
           and needle blights do not spit venom */
        if (!Deaf && mdistu(mtmp) < BOLT_LIM * BOLT_LIM
            && mtmp->data != &mons[PM_SNOW_GOLEM]
            && mtmp->data->mlet != S_SPIDER
            && mtmp->data != &mons[PM_NEEDLE_BLIGHT]) {
            if (canspotmon(mtmp)) {
                pline("A dry rattle comes from %s throat.",
                      s_suffix(mon_nam(mtmp)));
            } else {
                Soundeffect(se_dry_throat_rattle, 50);
                You_hear("a dry rattle nearby.");
            }
        }
        return M_ATTK_MISS;
    }
    if (mtmp->mbreath_attk)
        return M_ATTK_MISS;
    if (m_lined_up(mtarg, mtmp, FALSE)) {
        boolean utarg = (mtarg == &gy.youmonst);
        coordxy tx = utarg ? mtmp->mux : mtarg->mx;
        coordxy ty = utarg ? mtmp->muy : mtarg->my;

        switch (mattk->adtyp) {
        case AD_BLND:
        case AD_DRST:
            otmp = mksobj(BLINDING_VENOM, TRUE, FALSE);
            break;
        case AD_DRCO:
            otmp = mksobj(BARBED_NEEDLE, TRUE, FALSE);
            break;
        case AD_COLD:
            otmp = mksobj(SNOWBALL, TRUE, FALSE);
            break;
        case AD_WEBS:
            /* webbing spit takes a while to regenerate */
            mtmp->mbreath_attk = rn2(4);
            otmp = mksobj(BALL_OF_WEBBING, TRUE, FALSE);
            break;
        default:
            impossible("bad attack type in spitmm");
            FALLTHROUGH;
            /*FALLTHRU*/
        case AD_ACID:
            otmp = mksobj(ACID_VENOM, TRUE, FALSE);
            break;
        }
        if (!rn2(BOLT_LIM-distmin(mtmp->mx,mtmp->my,tx,ty))) {
            struct monst *saved_target;

            if (canseemon(mtmp)) {
                if (mtmp->data == &mons[PM_SNOW_GOLEM])
                    pline("%s throws a snowball!", Monnam(mtmp));
                else if (mtmp->data->mlet == S_SPIDER)
                    pline("%s shoots a ball of webbing!", Monnam(mtmp));
                else if (mtmp->data == &mons[PM_NEEDLE_BLIGHT])
                    pline("%s fires a barbed needle!", Monnam(mtmp));
                else
                    pline("%s spits venom!", Monnam(mtmp));
            }
            /* Save outer target in case m_throw() ends up reentering a
               ranged path and clobbers the pointer */
            saved_target = gm.mtarget;
            if (!utarg)
                gm.mtarget = mtarg;
            m_throw(mtmp, mtmp->mx, mtmp->my, sgn(gt.tbx), sgn(gt.tby),
                    distmin(mtmp->mx,mtmp->my,tx,ty), otmp);
            gm.mtarget = saved_target;
            nomul(0);

            /* If this is a pet, it'll get hungry. Minions and
             * spell beings won't hunger */
            if (mtmp->mtame && !mtmp->isminion) {
                struct edog *dog = EDOG(mtmp);

                /* Hunger effects will catch up next move */
                if (dog->hungrytime > 1)
                    dog->hungrytime -= 5;
            }

            return M_ATTK_HIT;
        } else {
            obj_extract_self(otmp);
            obfree(otmp, (struct obj *) 0);
        }
    }
    return M_ATTK_MISS;
}

/* Return the name of a breath weapon. If the player is hallucinating, return
 * a silly name instead.
 * typ is AD_MAGM, AD_FIRE, etc */
staticfn const char *
breathwep_name(int typ)
{
    if (Hallucination)
        return rnd_hallublast();

    return breathwep[BZ_OFS_AD(typ)];
}

/* pick a random breath damage type for a skeletal dragon (every
   breath type except water) */
int
sd_random_breath(void)
{
    return ROLL_FROM(sd_breathtypes);
}

/* the mresists bit that makes a skeletal dragon immune to its own
   breath, the way a living dragon resists its element; 0 for breath
   types with no resistance bit: magic missile and drain life are
   already covered by its static AD_RBRE attack and undead status, and
   stun has no bit (handled per instance by mon_resists_stun()) */
unsigned long
sd_breath_resist(int adtyp)
{
    switch (adtyp) {
    case AD_FIRE:
        return MR_FIRE;
    case AD_COLD:
        return MR_COLD;
    case AD_SLEE:
        return MR_SLEEP;
    case AD_DISN:
        return MR_DISINT;
    case AD_ELEC:
        return MR_ELEC;
    case AD_DRST:
        return MR_POISON;
    case AD_ACID:
        return MR_ACID;
    default:
        return 0L;
    }
}

/* fix a skeletal dragon's lifetime breath type (lazily assigned if
   still unset, e.g. newcham-created, a clone, or an old save) and
   grant the matching self-immunity; the hero's form resistances are
   driven from set_uasmon() instead, so skip mintrinsics for youmonst;
   its stun immunity is read live from mbreathtyp by mon_resists_stun */
void
sd_assign_breath(struct monst *mtmp)
{
    if (!BZ_VALID_ADTYP(mtmp->mbreathtyp) || mtmp->mbreathtyp == AD_WATR)
        mtmp->mbreathtyp = (uchar) sd_random_breath();
    if (mtmp != &gy.youmonst)
        mtmp->mintrinsics |= sd_breath_resist((int) mtmp->mbreathtyp);
}

/* effective breath damage type for a breather: a skeletal dragon uses
   the fixed type chosen when it rose; anything else defers to
   get_atkdam_type(), which re-rolls AD_RBRE on every use */
int
breath_adtyp(struct monst *mtmp, struct attack *mattk)
{
    if (mtmp->data == &mons[PM_SKELETAL_DRAGON]) {
        sd_assign_breath(mtmp);
        return (int) mtmp->mbreathtyp;
    }
    return get_atkdam_type(mattk->adtyp);
}

/* monster breathes at monster (ranged) */
int
breamm(struct monst *mtmp, struct attack *mattk, struct monst *mtarg)
{
    int typ = breath_adtyp(mtmp, mattk);
    boolean utarget = (mtarg == &gy.youmonst);
    boolean target_resists = FALSE;

    if (m_lined_up(mtarg, mtmp, TRUE)) {
        if (mtmp->mcan) {
            if (!Deaf) {
                if (canseemon(mtmp)) {
                    pline("%s coughs.", Monnam(mtmp));
                } else {
                    Soundeffect(se_cough, 100);
                    You_hear("a cough.");
                }
            }
            return M_ATTK_MISS;
        }

        /* monster target: check its actual resistance/reflection for
           this breath type; don't waste the attack if it fully resists
           or would reflect the breath back from point-blank range.
           The hero gets no such check: a breather keeps breathing at a
           hero it has seen resist or reflect, since reflection is only
           partial and a resisted breath can still destroy carried
           items */
        if (!utarget) {
            switch (typ) {
            case AD_MAGM:
                target_resists = (resists_magm(mtarg)
                                  || defended(mtarg, AD_MAGM));
                break;
            case AD_FIRE:
                target_resists = (resists_fire(mtarg)
                                  || defended(mtarg, AD_FIRE));
                break;
            case AD_COLD:
                target_resists = (resists_cold(mtarg)
                                  || defended(mtarg, AD_COLD));
                break;
            case AD_SLEE:
                target_resists = (resists_sleep(mtarg)
                                  || defended(mtarg, AD_SLEE));
                break;
            case AD_DISN:
                target_resists = (resists_disint(mtarg)
                                  || defended(mtarg, AD_DISN));
                break;
            case AD_ELEC:
                target_resists = (resists_elec(mtarg)
                                  || defended(mtarg, AD_ELEC));
                break;
            case AD_DRST:
                target_resists = (resists_poison(mtarg)
                                  || defended(mtarg, AD_DRST));
                break;
            case AD_ACID:
                target_resists = (resists_acid(mtarg)
                                  || defended(mtarg, AD_ACID));
                break;
            case AD_DRLI:
                target_resists = (resists_drli(mtarg)
                                  || defended(mtarg, AD_DRLI));
                break;
            case AD_STUN:
                target_resists = (mon_resists_stun(mtarg)
                                  || defended(mtarg, AD_STUN));
                break;
            case AD_WATR: /* physical; no monster resistance bit */
            default:
                target_resists = FALSE;
                break;
            }
            if (target_resists
                || (mon_reflects(mtarg, (char *) 0)
                    && monnear(mtmp, mtarg->mx, mtarg->my)))
                return M_ATTK_MISS;
        }

        if (!mtmp->mbreath_attk && rn2(3)) {
            if (BZ_VALID_ADTYP(typ)) {
                if (canseemon(mtmp))
                    pline("%s breathes %s!",
                          Monnam(mtmp), breathwep_name(typ));
                gb.buzzer = mtmp;
                dobuzz(BZ_M_BREATH(BZ_OFS_AD(typ)), (int) mattk->damn,
                       mtmp->mx, mtmp->my, sgn(gt.tbx), sgn(gt.tby),
                       utarget, utarget);
                gb.buzzer = 0;
                nomul(0);
                /* breath runs out sometimes. Also, give monster some
                 * cunning; don't breath if the target fell asleep.
                 */
                if (!utarget || !rn2(3))
                    mtmp->mbreath_attk = 8 + rn2(18);
                if (utarget && typ == AD_SLEE
                    && how_resistant(SLEEP_RES) < 100)
                    mtmp->mbreath_attk += rnd(20);

                /* If this is a pet, it'll get hungry. Minions and
                 * spell beings won't hunger */
                if (mtmp->mtame && !mtmp->isminion) {
                    struct edog *dog = EDOG(mtmp);

                    /* Hunger effects will catch up next move */
                    if (dog->hungrytime >= 10)
                        dog->hungrytime -= 10;
                }
            } else impossible("Breath weapon %d used", typ);
        } else
            return M_ATTK_MISS;
    } else {
        /* not lined up: no breath, so nothing was hit */
        return M_ATTK_MISS;
    }
    return M_ATTK_HIT;
}

/* remove an entire item from a monster's inventory; destroy that item */
void
m_useupall(struct monst *mon, struct obj *obj)
{
    extract_from_minvent(mon, obj, TRUE, FALSE);
    obfree(obj, (struct obj *) 0);
}

/* remove one instance of an item from a monster's inventory */
void
m_useup(struct monst *mon, struct obj *obj)
{
    if (obj->quan > 1L) {
        obj->quan--;
        obj->owt = weight(obj);
    } else {
        m_useupall(mon, obj);
    }
}

/* is the hero out of reach of the polearm in the monster's hands while it
   has a launcher and something to shoot? Without the launcher in hand it
   would throw its arrows */
staticfn boolean
prefers_launcher(struct monst *mtmp)
{
    if (dist2(mtmp->mx, mtmp->my, mtmp->mux, mtmp->muy) <= MON_POLE_DIST)
        return FALSE;
    /* select_rwep() sets gp.propellor for the ammunition it picks */
    return (boolean) (select_rwep(mtmp) != 0 && gp.propellor
                      && is_launcher(gp.propellor));
}

/* monster attempts ranged weapon attack against player;
   returns TRUE if it did something, FALSE if it decided not to attack */
boolean
thrwmu(struct monst *mtmp)
{
    struct obj *otmp, *mwep;
    coordxy x, y;
    const char *onm;
    int rang;
    const struct throw_and_return_weapon *arw;
    boolean always_toss = FALSE;

    /* Rearranged beginning so monsters can use polearms not in a line;
       skip re-wielding when already holding a polearm so the monster
       cannot oscillate between it and another weapon, unless it needs
       its hands for a bow */
    if ((mtmp->weapon_check == NEED_WEAPON
         && MON_WEP(mtmp) && (!is_pole(MON_WEP(mtmp))
                              || prefers_launcher(mtmp)))
        || !MON_WEP(mtmp)) {
        boolean adjacent = (dist2(mtmp->mx, mtmp->my,
                                  mtmp->mux, mtmp->muy) <= 3),
                /* a monster that can step up to the hero would have to put
                   a polearm away again there; if it has a hand-to-hand
                   weapon, it draws the polearm only when the way is
                   blocked or the hero is walking off, whom it might
                   never catch */
                closing_in = (!adjacent
                              && !(u.umoved
                                   && URETREATING(mtmp->mx, mtmp->my))
                              && (otmp = select_rwep(mtmp)) != 0
                              && is_pole(otmp) && select_hwep(mtmp) != 0
                              && m_can_close_in(mtmp));

        /* prefer a hand-to-hand weapon when already close */
        if (adjacent || closing_in) {
            mtmp->weapon_check = NEED_HTH_WEAPON;
            if (mon_wield_item(mtmp) != 0)
                return TRUE;
            if (closing_in)
                return FALSE;
        }
        /* mon_wield_item() also draws a launcher there is nothing to shoot
           with; don't put a weapon away for that, or dochug() would draw
           it again when the hero is near but out of reach */
        if (MON_WEP(mtmp) && !select_rwep(mtmp))
            return FALSE;
        /* nor for a launcher (select_rwep() has set gp.propellor) while the
           hero is within two squares and the monster can step up: it would
           have to be put away again there; polearms have their own rule */
        if (MON_WEP(mtmp) && !is_pole(MON_WEP(mtmp)) && !adjacent
            && gp.propellor && is_launcher(gp.propellor)
            && m_keeps_melee_weapon(mtmp))
            return FALSE;
        mtmp->weapon_check = NEED_RANGED_WEAPON;
        /* mon_wield_item resets weapon_check as appropriate */
        if (mon_wield_item(mtmp) != 0)
            return TRUE;
    }

    /* Pick a weapon */
    otmp = select_rwep(mtmp);
    if (!otmp)
        return FALSE;

    if (is_pole(otmp)) {
        int dam, hitv;

        if (otmp != MON_WEP(mtmp))
            return FALSE; /* polearm, aklys must be wielded */

        /*
         * MON_POLE_DIST encompasses knight's move range (5): two spots
         * away provided it's not on a straight diagonal, same as skilled
         * hero.  Using polearm while adjacent is allowed but the verb
         * is adjusted from "thrusts" to "bashes", where the hero would
         * have to switch from applying a polearm to ordinary melee attack
         * to accomplish that.
         *
         *  .545.
         *  52125
         *  41014
         *  52125
         *  .545.
         */
        rang = dist2(mtmp->mx, mtmp->my, mtmp->mux, mtmp->muy);
        if (rang > MON_POLE_DIST || !couldsee(mtmp->mx, mtmp->my))
            return FALSE; /* Out of range, or intervening wall */

        if (canseemon(mtmp)) {
            onm = xname(otmp);
            pline_mon(mtmp, "%s %s %s.", Monnam(mtmp),
                  /* "thrusts" or "swings", or "bashes with" if adjacent */
                  mswings_verb(otmp, (rang <= 2) ? TRUE : FALSE),
                  obj_is_pname(otmp) ? the(onm) : an(onm));
        }

        dam = dmgval(mtmp, otmp, &gy.youmonst);
        hitv = 3 - distmin(u.ux, u.uy, mtmp->mx, mtmp->my);
        if (hitv < -4)
            hitv = -4;
        if (bigmonst(gy.youmonst.data))
            hitv++;
        hitv += 8 + otmp->spe;
        if (dam < 1)
            dam = 1;

        gt.thrower = mtmp; /* polearm thrust -> "wielded by" attribution */
        (void) thitu(hitv, Maybe_Adjust_Phys(dam, otmp->otyp), &otmp,
                     (char *) 0);
        gt.thrower = 0;
        stop_occupation();
        return TRUE;
    } else if ((arw = autoreturn_weapon(otmp)) != 0) {
        /* select_rwep() never offers a welded one, except to an
           Infidel, who still keeps to the tether's range */
        rang = dist2(mtmp->mx, mtmp->my, mtmp->mux, mtmp->muy);
        if (rang > arw->range || !couldsee(mtmp->mx, mtmp->my))
            return FALSE; /* Out of range, or intervening wall */
        always_toss = TRUE;
    }

    x = mtmp->mx;
    y = mtmp->my;
    /* If you are coming toward the monster, the monster
     * should try to soften you up with missiles.  If you are
     * going away, you are probably hurt or running.  Give
     * chase, but if you are getting too far away, throw.
     * If you have stopped, you aren't going away any more,
     * even if your last step was one back.
     */
    if (!lined_up(mtmp))
        return FALSE;
    if (u.umoved && URETREATING(x, y) && !always_toss
        && rn2(BOLT_LIM - distmin(x, y, mtmp->mux, mtmp->muy))) {
        /* held its fire; dochug()'s ranged scan moves it instead */
        gm.mheld_fire = TRUE;
        return FALSE;
    }

    mwep = MON_WEP(mtmp); /* wielded weapon */
    monshoot(mtmp, otmp, mwep); /* multishot shooting or throwing */
    nomul(0);
    return TRUE;
}

/* monster spits substance at you */
int
spitmu(struct monst *mtmp, struct attack *mattk)
{
    return spitmm(mtmp, mattk, &gy.youmonst);
}

/* monster breathes at you (ranged) */
int
breamu(struct monst *mtmp, struct attack *mattk)
{
    return breamm(mtmp, mattk, &gy.youmonst);
}

/* return TRUE if terrain at x,y blocks linedup checks */
staticfn boolean
blocking_terrain(coordxy x, coordxy y)
{
    if (!isok(x, y) || IS_OBSTRUCTED(levl[x][y].typ) || closed_door(x, y)
        || is_waterwall(x, y) || levl[x][y].typ == LAVAWALL)
        return TRUE;
    return FALSE;
}

/* Move from (ax,ay) to (bx,by), but only if distance is up to BOLT_LIM
   and only in straight line or diagonal, calling fnc for each step.
   Stops if fnc return TRUE, or if step was blocked by wall or closed door.
   Returns TRUE if fnc returned TRUE. */
boolean
linedup_callback(
    coordxy ax,
    coordxy ay,
    coordxy bx,
    coordxy by,
    boolean (*fnc)(coordxy, coordxy))
{
    int dx, dy;

    /* These two values are set for use after successful return. */
    gt.tbx = ax - bx;
    gt.tby = ay - by;

    /* sometimes displacement makes a monster think that you're at its
       own location; prevent it from throwing and zapping in that case */
    if (!gt.tbx && !gt.tby)
        return FALSE;

    /* straight line, orthogonal to the map or diagonal */
    if ((!gt.tbx || !gt.tby || abs(gt.tbx) == abs(gt.tby))
        && distmin(gt.tbx, gt.tby, 0, 0) < BOLT_LIM) {
        dx = sgn(ax - bx), dy = sgn(ay - by);
        do {
            /* <bx,by> is guaranteed to eventually converge with <ax,ay> */
            bx += dx, by += dy;
            if (blocking_terrain(bx, by))
                return FALSE;
            if ((*fnc)(bx, by))
                return TRUE;
        } while (bx != ax || by != ay);
    }
    return FALSE;
}

boolean
linedup(
    coordxy ax,
    coordxy ay,
    coordxy bx,
    coordxy by,
    int boulderhandling) /* 0=block, 1=ignore, 2=conditionally block */
{
    int dx, dy, boulderspots;

    /* These two values are set for use after successful return. */
    gt.tbx = ax - bx;
    gt.tby = ay - by;

    /* sometimes displacement makes a monster think that you're at its
       own location; prevent it from throwing and zapping in that case */
    if (!gt.tbx && !gt.tby)
        return FALSE;

    /* straight line, orthogonal to the map or diagonal */
    if ((!gt.tbx || !gt.tby || abs(gt.tbx) == abs(gt.tby))
        && distmin(gt.tbx, gt.tby, 0, 0) < BOLT_LIM) {
        if (u_at(ax, ay) ? (boolean) couldsee(bx, by)
                         : clear_path(ax, ay, bx, by))
            return TRUE;
        /* don't have line of sight, but might still be lined up
           if that lack of sight is due solely to boulders */
        if (boulderhandling == 0)
            return FALSE;
        dx = sgn(ax - bx), dy = sgn(ay - by);
        boulderspots = 0;
        do {
            /* <bx,by> is guaranteed to eventually converge with <ax,ay> */
            bx += dx, by += dy;
            if (blocking_terrain(bx, by))
                return FALSE;
            if (sobj_at(BOULDER, bx, by))
                ++boulderspots;
        } while (bx != ax || by != ay);
        /* reached target position without encountering obstacle */
        if (boulderhandling == 1 || rn2(2 + boulderspots) < 2)
            return TRUE;
    }
    return FALSE;
}

int
m_lined_up(
    struct monst *mtarg,
    struct monst *mtmp,
    boolean breath) /* breath weapons pass through the target and
                     * keep going, so scan the entire firing line */
{
    boolean utarget = (mtarg == &gy.youmonst);
    coordxy tx = utarget ? mtmp->mux : mtarg->mx;
    coordxy ty = utarget ? mtmp->muy : mtarg->my;
    boolean ignore_boulders = utarget && (racial_throws_rocks(mtmp)
                                          || m_carrying(mtmp, WAN_STRIKING));
    int lined;

    /* hero concealment usually trumps monst awareness of being lined up */
    if (utarget && Upolyd && rn2(25)
        && (u.uundetected || (U_AP_TYPE != M_AP_NOTHING
                              && U_AP_TYPE != M_AP_MONSTER)))
        return FALSE;

    /* [no callers care about the 1 vs 2 situation any more] */
    lined = linedup(tx, ty, mtmp->mx, mtmp->my,
                    utarget ? (ignore_boulders ? 1 : 2) : 0);

    /* a tame attacker aiming at a monster walks the firing line and
       holds off when the hero or another tame monster would be hit;
       no special checks if confused - can't tell friend from foe */
    if (lined && !utarget && mtmp->mtame && !mtmp->mconf) {
        struct monst *mat;
        int dx = sgn(mtarg->mx - mtmp->mx), dy = sgn(mtarg->my - mtmp->my);
        coordxy x = mtmp->mx, y = mtmp->my;
        int i = 10; /* arbitrary */

        for (; !breath || i > 0; --i) {
            x += dx;
            y += dy;
            if (!isok(x, y))
                break;
            if (u_at(x, y))
                return FALSE;
            if ((mat = m_at(x, y)) != 0) {
                if (!breath && mat == mtarg)
                    break;
                /* don't hit friendlies */
                if (mat->mtame)
                    return FALSE;
            }
        }
    }
    return lined;
}

/* is mtmp in position to use ranged attack on hero? */
boolean
lined_up(struct monst *mtmp)
{
    return m_lined_up(&gy.youmonst, mtmp, FALSE) ? TRUE : FALSE;
}

/* check if a monster is carrying an item of a particular type */
struct obj *
m_carrying(struct monst *mtmp, int type)
{
    struct obj *otmp;

    for (otmp = (mtmp == &gy.youmonst) ? gi.invent : mtmp->minvent; otmp;
         otmp = otmp->nobj)
        if (otmp->otyp == type)
            break;
    return otmp;
}

void
hit_bars(
    struct obj **objp,    /* *objp will be set to NULL if object breaks */
    coordxy objx, coordxy objy, /* hero's (when wielded) or missile's spot */
    coordxy barsx, coordxy barsy, /* adjacent spot where bars are located */
    unsigned breakflags)  /* breakage control */
{
    struct obj *otmp = *objp;
    int obj_type = otmp->otyp;
    /* the Ice Queen's realm carve-out lets acid dissolve even
       nondiggable bars there */
    boolean nodissolve = ((levl[barsx][barsy].wall_info & W_NONDIGGABLE) != 0)
                         && !Iniceq,
            your_fault = (breakflags & BRK_BY_HERO) != 0,
            melee_attk = (breakflags & BRK_MELEE) != 0;
    int noise = 0;

    if (your_fault
        ? hero_breaks(otmp, objx, objy, breakflags)
        : breaks(otmp, objx, objy)) {
        *objp = 0; /* object is now gone */
        /* breakage makes its own noises */
        if (obj_type == POT_ACID) {
            if (cansee(barsx, barsy) && !nodissolve) {
                pline_The("iron bars are dissolved!");
            } else {
                Soundeffect(se_angry_snakes, 100);
                You_hear(Hallucination ? "angry snakes!"
                                       : "a hissing noise.");
            }
            if (!nodissolve) {
                /* add_damage before terrain change so original type
                   is saved */
                if (*in_rooms(barsx, barsy, SHOPBASE))
                    add_damage(barsx, barsy,
                               your_fault ? SHOP_BARS_COST : 0L);
                else if (temple_at_boundary(barsx, barsy))
                    add_damage(barsx, barsy, 0L);
                dissolve_bars(barsx, barsy);
            }
        }
    } else if ((obj_type == LONG_SWORD && otmp->oartifact == ART_DIRGE)
               || (obj_type == AKLYS && otmp->oartifact == ART_HARBINGER)) {
        if (cansee(barsx, barsy) && !nodissolve) {
            pline_The("acidic %s right through the iron bars!",
                      otmp->oartifact == ART_DIRGE ? "blade slices"
                                                   : "aklys eats");
        } else {
            Soundeffect(se_angry_snakes, 100);
            You_hear(Hallucination ? "a hot knife slice through butter!"
                                   : "a hissing noise.");
        }
        if (!nodissolve) {
            /* add_damage before terrain change so original type is saved */
            if (*in_rooms(barsx, barsy, SHOPBASE))
                add_damage(barsx, barsy, your_fault ? SHOP_BARS_COST : 0L);
            else if (temple_at_boundary(barsx, barsy))
                add_damage(barsx, barsy, 0L);
            dissolve_bars(barsx, barsy);
        }
    } else {
        if (!Deaf) {
            static enum sound_effect_entries se[] = {
                se_zero_invalid,
                se_bars_whang, se_bars_whap, se_bars_flapp,
                se_bars_clink, se_bars_clonk
            };
            static const char *const barsounds[] = {
                "", "Whang", "Whap", "Flapp", "Clink", "Clonk"
            };
            int bsindx = (obj_type == BOULDER || obj_type == HEAVY_IRON_BALL)
                         ? 1
                         : harmless_missile(otmp) ? 2
                         : is_flimsy(otmp) ? 3
                         : (otmp->oclass == COIN_CLASS
                            || otmp->material == GOLD
                            || otmp->material == SILVER)
                           ? 4
                           : SIZE(barsounds) - 1;

            Soundeffect(se[bsindx], 100);
            pline("%s!", barsounds[bsindx]);
            nhUse(se[bsindx]);
        }
        if (!(harmless_missile(otmp) || is_flimsy(otmp)))
            noise = 4 * 4;

        if (your_fault && (otmp->otyp == WAR_HAMMER
                           || otmp->otyp == HEAVY_WAR_HAMMER
                           || otmp->otyp == HEAVY_IRON_BALL)) {
            /* iron ball isn't a weapon or wep-tool so doesn't use obj->spe;
               weight is normally 480 but can be increased by increments
               of 160 (scrolls of punishment read while already punished) */
            int spe = ((otmp->otyp == HEAVY_IRON_BALL) /* 3+ for iron ball */
                       ? ((int) otmp->owt / WT_IRON_BALL_INCR)
                       : otmp->spe);
            /* chance: used in saving throw for the bars; more likely to
               break those when 'chance' is _lower_; acurrstr(): 3..25 */
            int chance = (melee_attk ? 40 : 60) - acurrstr() - spe;

            if (!rn2(max(2, chance))) {
                You("break the bars apart!");
                /* add_damage before terrain change so original type
                   is saved */
                if (*in_rooms(barsx, barsy, SHOPBASE))
                    add_damage(barsx, barsy, SHOP_BARS_COST);
                else if (temple_at_boundary(barsx, barsy))
                    add_damage(barsx, barsy, 0L);
                dissolve_bars(barsx, barsy);
                noise = noise * 2;
            }
        }

        if (noise)
            wake_nearto(barsx, barsy, noise);
    }
}

/* TRUE iff thrown/kicked/rolled object doesn't pass through iron bars */
boolean
hits_bars(
    struct obj **obj_p,   /* *obj_p will be set to NULL if object breaks */
    coordxy x, coordxy y,
    coordxy barsx, coordxy barsy,
    int always_hit,       /* caller can force a hit for items which would
                           * fit through */
    int whodidit)         /* 1==hero, 0=other, -1==just check whether it
                           * will pass through */
{
    struct obj *otmp = *obj_p;
    int obj_type = otmp->otyp;
    boolean hits = always_hit;

    if (!hits)
        switch (otmp->oclass) {
        case WEAPON_CLASS: {
            int oskill = objects[obj_type].oc_skill;

            hits = (oskill != -P_BOW && oskill != -P_CROSSBOW
                    && oskill != -P_DART && oskill != -P_SHURIKEN
                    && oskill != P_SPEAR);
            break;
        }
        case ARMOR_CLASS:
            hits = (objects[obj_type].oc_armcat != ARM_GLOVES);
            break;
        case TOOL_CLASS:
            hits = (obj_type != SKELETON_KEY && obj_type != LOCK_PICK
                    && obj_type != CREDIT_CARD && obj_type != TALLOW_CANDLE
                    && obj_type != WAX_CANDLE && obj_type != LENSES
                    && obj_type != PEA_WHISTLE && obj_type != MAGIC_WHISTLE
                    && obj_type != GOGGLES);
            break;
        case ROCK_CLASS: /* includes boulder */
            if (obj_type != STATUE || safe_mons(otmp->corpsenm).msize > MZ_TINY)
                hits = TRUE;
            break;
        case FOOD_CLASS:
            if (obj_type == CORPSE && safe_mons(otmp->corpsenm).msize > MZ_TINY)
                hits = TRUE;
            else
                hits = (is_meat_armor(otmp) || obj_type == MEAT_STICK
                        || obj_type == STRIP_OF_BACON
                        || obj_type == ENORMOUS_MEATBALL);
            break;
        case SPBOOK_CLASS:
        case WAND_CLASS:
        case BALL_CLASS:
        case CHAIN_CLASS:
            hits = TRUE;
            break;
        default:
            break;
        }

    if (hits && whodidit != -1) {
        hit_bars(obj_p, x, y, barsx, barsy,
                 (whodidit == 1) ? BRK_BY_HERO : 0);
    }

    return hits;
}

/*mthrowu.c*/
