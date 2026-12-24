/* $NHDT-Header: NetHack 5.0 explode.c 2026/10/17_17:31:03 NetHack-5.0:1.133 $ */
/*      Copyright (C) 1990 by Ken Arromdee */
/* NetHack may be freely redistributed.  See license for details. */

#include "hack.h"

staticfn int explosionmask(struct monst *, uchar, char) NONNULLARG1;
staticfn void engulfer_explosion_msg(uchar, char);
staticfn void no_charge_gone(struct obj *);
staticfn boolean still_billed(struct obj *);
staticfn void unpaid_gone(struct obj *);
staticfn long flung_obj_lands(struct obj *, coordxy, coordxy, unsigned);
staticfn void flung_stock_leaves(struct obj *, coordxy, coordxy, unsigned,
                                 boolean);
staticfn long flung_spot_lands(coordxy, coordxy, unsigned, unsigned, long,
                               boolean);

/* Note: Arrays are column first, while the screen is row first */
static const int explosion[3][3] = {
        { S_expl_tl, S_expl_ml, S_expl_bl },
        { S_expl_tc, S_expl_mc, S_expl_bc },
        { S_expl_tr, S_expl_mr, S_expl_br } };

/* what to do at [x+i][y+j] for i=-1,0,1 and j=-1,0,1 */
enum explode_action {
    EXPL_NONE = 0, /* not specified yet or no shield effect needed */
    EXPL_MON  = 1, /* monster is affected */
    EXPL_HERO = 2, /* hero is affected */
    EXPL_SKIP = 4  /* don't apply shield effect (out of bounds) */
};

/* check if shield effects are needed for location affected by explosion */
staticfn int
explosionmask(
    struct monst *m, /* target monster (might be youmonst) */
    uchar adtyp,     /* damage type */
    char olet)       /* object class (only matters for AD_DISN) */
{
    int res = EXPL_NONE;

    if (m == &gy.youmonst) {
        switch (adtyp) {
        case AD_PHYS:
            /* leave 'res' with EXPL_NONE */
            break;
        case AD_MAGM:
            if (Antimagic)
                res = EXPL_HERO;
            break;
        case AD_FIRE:
            if (how_resistant(FIRE_RES) > 50)
                res = EXPL_HERO;
            break;
        case AD_COLD:
            if (how_resistant(COLD_RES) > 50)
                res = EXPL_HERO;
            break;
        case AD_DISN:
            if ((olet == WAND_CLASS)
                ? (Death_resistance || immune_death_magic(m->data))
                : how_resistant(DISINT_RES) > 50)
                res = EXPL_HERO;
            break;
        case AD_ELEC:
            if (how_resistant(SHOCK_RES) > 50)
                res = EXPL_HERO;
            break;
        case AD_DRST:
            if (how_resistant(POISON_RES) > 50)
                res = EXPL_HERO;
            break;
        case AD_ACID:
            if (Acid_resistance)
                res = EXPL_HERO;
            break;
        default:
            impossible("explosion type %d?", adtyp);
            break;
        }

    } else {
        /* 'm' is a monster */
        switch (adtyp) {
        case AD_PHYS:
            break;
        case AD_MAGM:
            if (resists_magm(m) || defended(m, AD_MAGM))
                res = EXPL_MON;
            break;
        case AD_FIRE:
            if (resists_fire(m) || defended(m, AD_FIRE))
                res = EXPL_MON;
            break;
        case AD_COLD:
            if (resists_cold(m) || defended(m, AD_COLD))
                res = EXPL_MON;
            break;
        case AD_DISN:
            if ((olet == WAND_CLASS)
                ? (immune_death_magic(m->data) || is_vampshifter(m))
                : (resists_disint(m) || defended(m, AD_DISN)))
                res = EXPL_MON;
            break;
        case AD_ELEC:
            if (resists_elec(m) || defended(m, AD_ELEC))
                res = EXPL_MON;
            break;
        case AD_DRST:
            if (resists_poison(m) || defended(m, AD_DRST))
                res = EXPL_MON;
            break;
        case AD_ACID:
            if (resists_acid(m) || defended(m, AD_ACID))
                res = EXPL_MON;
            break;
        default:
            impossible("explosion type %d?", adtyp);
            break;
        }
    }
    return res;
}

staticfn void
engulfer_explosion_msg(uchar adtyp, char olet)
{
    const char *adj = (char *) 0;

    if (digests(u.ustuck->data)) {
        switch (adtyp) {
        case AD_FIRE:
            adj = "heartburn";
            break;
        case AD_COLD:
            adj = "chilly";
            break;
        case AD_DISN:
            if (olet == WAND_CLASS)
                adj = "irradiated by pure energy";
            else
                adj = "perforated";
            break;
        case AD_ELEC:
            adj = "shocked";
            break;
        case AD_DRST:
            adj = "poisoned";
            break;
        case AD_ACID:
            adj = "an upset stomach";
            break;
        default:
            adj = "fried";
            break;
        }
        pline("%s gets %s!", Monnam(u.ustuck), adj);
    } else {
        switch (adtyp) {
        case AD_FIRE:
            adj = "toasted";
            break;
        case AD_COLD:
            adj = "chilly";
            break;
        case AD_DISN:
            if (olet == WAND_CLASS)
                adj = "overwhelmed by pure energy";
            else
                adj = "perforated";
            break;
        case AD_ELEC:
            adj = "shocked";
            break;
        case AD_DRST:
            adj = "intoxicated";
            break;
        case AD_ACID:
            adj = "burned";
            break;
        default:
            adj = "fried";
            break;
        }
        pline("%s gets slightly %s!", Monnam(u.ustuck), adj);
    }
}

/* Note: I had to choose one of three possible kinds of "type" when writing
 * this function: a wand type (like in zap.c), an adtyp, or an object type.
 * Wand types get complex because they must be converted to adtyps for
 * determining such things as fire resistance.  Adtyps get complex in that
 * they don't supply enough information--was it a player or a monster that
 * did it, and with a wand, spell, or breath weapon?  Object types share both
 * these disadvantages....
 *
 * Note: anything with a AT_BOOM AD_PHYS attack uses PHYS_EXPL_TYPE for type.
 *
 * Important note about Half_physical_damage:
 *      Unlike losehp(), explode() makes the Half_physical_damage adjustments
 *      itself, so the caller should never have done that ahead of time.
 *      It has to be done this way because the damage value is applied to
 *      things beside the player. Care is taken within explode() to ensure
 *      that Half_physical_damage only affects the damage applied to the hero.
 */
void
explode(
    coordxy x, coordxy y, /* explosion's location;
                           * adjacent spots are also affected */
    int type,     /* same as in zap.c; -(wand typ) for some WAND_CLASS */
    int dam,      /* damage amount */
    char olet,    /* object class or BURNING_OIL or MON_EXPLODE */
    int expltype) /* explosion type: controls color of explosion glyphs */
{
    int i, j, k, damu = dam;
    boolean starting = 1;
    boolean visible, any_shield;
    boolean was_tame; /* target's tameness before the blast */
    int uhurt = 0, /* 0=unhurt, 1=items damaged, 2=you and items damaged */
        do_hallu = 0;
    const char *str = (const char *) 0, *unmorphed_str = (const char *) 0;
    struct monst *mtmp, *mdef = 0;
    /* the two monsters the loop below singles out, by id: a pointer
       kept across it could outlive its monster */
    unsigned mdef_id = 0, ustuck_id = 0;
    uchar adtyp;
    int explmask[3][3]; /* 0=normal explosion, 1=do shieldeff, 2=do nothing */
    coordxy xx, yy, hero_x, hero_y;
    boolean shopdamage = FALSE, inside_engulfer, grabbed, grabbing;
    boolean pname_blast = FALSE; /* "Juiblex's explosion": no article */
    coord grabxy;
    char hallu_buf[BUFSZ], killr_buf[BUFSZ];
    short exploding_wand_typ = 0;
    boolean you_exploding = (olet == MON_EXPLODE && type >= 0);

    if (olet == WAND_CLASS) { /* retributive strike */
        /* 'type' is passed as (wand's object type * -1); save
           object type and convert 'type' itself to zap-type */
        if (type < 0) {
            type = -type;
            exploding_wand_typ = (short) type;
            /* most attack wands produce specific explosions;
               other types produce a generic magical explosion */
            if (objects[type].oc_dir == RAY
                && type != WAN_DIGGING && type != WAN_SLEEP) {
                type -= WAN_MAGIC_MISSILE;
                if (type < 0 || type >= MAX_ZT) {
                    impossible("explode: wand has bad zap type (%d).", type);
                    type = 0;
                }
            } else
                type = 0;
        }
        switch (Role_switch) {
        case PM_CLERIC:
        case PM_MONK:
        case PM_WIZARD:
        case PM_INFIDEL:
            damu /= 5;
            break;
        case PM_HEALER:
        case PM_KNIGHT:
        case PM_DRUID:
            damu /= 2;
            break;
        default:
            break;
        }
    } else if (olet == BURNING_OIL) {
        /* used to provide extra information to zap_over_floor() */
        exploding_wand_typ = POT_OIL;
    } else if (olet == SCROLL_CLASS) {
        /* ditto */
        exploding_wand_typ = SCR_FIRE;
    } else if (olet == FORGE_EXPLODE) {
        /* a forge explosion behaves like a non-wand fiery blast when
           it hits the surrounding terrain */
        exploding_wand_typ = SCR_FIRE;
    } else if (olet == TRAPPED_DOOR) {
        /* a booby-trapped door passes a monster-side type, which keeps
           the blame off the hero (a tin's stays the hero's); this only
           makes zap_over_floor() call it "the blast" at a door */
        exploding_wand_typ = type;
    } else if (olet == TRAP_EXPLODE) {
        /* always a generic magic explosion; one that a monster set off
           passes the monster-side type, which keeps the blame off the
           hero */
        if (type >= 0)
            type = 0;
    }
    /* muse_unslime: SCR_FIRE */
    if (expltype < 0) {
        /* hero gets credit/blame for killing this monster, not others */
        mdef = m_at(x, y);
        mdef_id = mdef ? mdef->m_id : 0;
        expltype = -expltype;
    }
    /* if hero is engulfed and caused the explosion, only hero and
       engulfer will be affected */
    inside_engulfer = (u.uswallow && type >= 0);
    /* held but not engulfed implies holder is reaching into second spot
       so might get hit by double damage */
    grabbed = grabbing = FALSE;
    if (u.ustuck && !u.uswallow) {
        if (Upolyd && sticks(gy.youmonst.data))
            grabbing = TRUE;
        else
            grabbed = TRUE;
        grabxy.x = u.ustuck->mx;
        grabxy.y = u.ustuck->my;
        ustuck_id = u.ustuck->m_id;
    } else
        grabxy.x = grabxy.y = 0; /* lint suppression */
    /* FIXME:
     *  It is possible for a grabber to be outside the explosion
     *  radius and reaching inside to hold the hero.  If so, it ought
     *  to take damage (the extra half of double damage).  It is also
     *  possible for poly'd hero to be outside the radius and reaching
     *  in to hold a monster.  Hero should take damage in that situation.
     *
     *  Probably the simplest way to handle this would be to expand
     *  the radius used when collecting targets but exclude everything
     *  beyond the regular radius which isn't reaching inside.  Then
     *  skip harm to gear of any extended targets when inflicting damage.
     */

    if (olet == MON_EXPLODE && !you_exploding) {
        /* when explode() is called recursively, svk.killer.name might change
           so retain a copy of the current value for this explosion */
        str = strcpy(killr_buf, svk.killer.name);

        unmorphed_str = strstr(str, "morphed into an ");
        if (unmorphed_str) {
            unmorphed_str += 16;
        } else {
            unmorphed_str = strstr(str, "morphed into a ");
            if (unmorphed_str)
                unmorphed_str += 15;
        }
        /* holds for killr_buf only; str can turn into a hallucinatory
           name or the unseen "explosion" below, and those do take an
           article */
        pname_blast = (!unmorphed_str && ge.exploder
                       && type_is_pname(ge.exploder->data));

        if (Hallucination) {
            do_hallu = ((strstri(str, "'s explosion")
                         || strstri(str, "s' explosion")))
                           ? 1
                       : (strstr(str, "explosion of an ")) ? 2
                       : (strstr(str, "explosion of a "))  ? 3
                                                           : 0;
        }
    }
    if (type == PHYS_EXPL_TYPE) {
        /* currently only gas spores */
        adtyp = AD_PHYS;
    } else {
        /* If str is e.g. "flaming sphere's explosion" from above, we want to
         * still assign adtyp appropriately, but not replace str. */
        const char *adstr = NULL;

        switch (BASE_ZT(abs(type))) {
        case 0:
            adstr = "magical blast";
            adtyp = AD_MAGM;
            break;
        case 1:
            adstr = (olet == BURNING_OIL) ? "burning oil"
                     : (olet == SCROLL_CLASS) ? "tower of flame"
                       : (olet == TRAPPED_DOOR) ? "explosion"
                         : (olet == FORGE_EXPLODE) ? "exploding forge"
                           : "fireball";
            /* fire damage, not physical damage */
            adtyp = AD_FIRE;
            break;
        case 2:
            adstr = "ball of cold";
            adtyp = AD_COLD;
            break;
        case 4:
            adstr = (olet == WAND_CLASS) ? "death field"
                                         : "disintegration field";
            adtyp = AD_DISN;
            break;
        case 5:
            adstr = "ball of lightning";
            adtyp = AD_ELEC;
            break;
        case 6:
            adstr = "poison gas cloud";
            adtyp = AD_DRST;
            break;
        case 7:
            adstr = "torrent of acid";
            adtyp = AD_ACID;
            break;
        default:
            impossible("explosion base type %d?", type);
            return;
        }
        if (!str)
            str = adstr;
    }

    any_shield = visible = FALSE;
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++) {
            xx = x + i - 1;
            yy = y + j - 1;
            if (!isok(xx, yy)) {
                explmask[i][j] = EXPL_SKIP;
                continue;
            }
            explmask[i][j] = EXPL_NONE;

            if (u_at(xx, yy)) {
                explmask[i][j] = explosionmask(&gy.youmonst, adtyp, olet);
            }
            /* can be both you and mtmp if you're swallowed or riding */
            mtmp = m_at(xx, yy);
            if (!mtmp && u_at(xx, yy))
                mtmp = u.usteed;
            if (mtmp && DEADMONSTER(mtmp))
                mtmp = 0;
            if (mtmp) {
                explmask[i][j] |= explosionmask(mtmp, adtyp, olet);
            }

            if (mtmp && cansee(xx, yy) && !canspotmon(mtmp))
                map_invisible(xx, yy);
            else if (!mtmp)
                (void) unmap_invisible(xx, yy);
            if (cansee(xx, yy))
                visible = TRUE;
            if ((explmask[i][j] & (EXPL_MON | EXPL_HERO)) != 0)
                any_shield = TRUE;
        }

    if (visible) {
        /* Start the explosion */
        for (i = 0; i < 3; i++)
            for (j = 0; j < 3; j++) {
                if (explmask[i][j] == EXPL_SKIP)
                    continue;
                xx = x + i - 1;
                yy = y + j - 1;
                tmp_at(starting ? DISP_BEAM : DISP_CHANGE,
                       explosion_to_glyph(expltype, explosion[i][j]));
                tmp_at(xx, yy);
                starting = 0;
            }
        curs_on_u(); /* will flush screen and output */

        if (any_shield && flags.sparkle) { /* simulate shield effect */
            int frame0 = rn2_on_display_rng(SHIELD_COUNT); /* random start */

            for (k = 0; k < flags.sparkle; k++) {
                int sglyph = cmap_to_glyph(
                                 shield_static[(frame0 + k) % SHIELD_COUNT]);

                for (i = 0; i < 3; i++)
                    for (j = 0; j < 3; j++) {
                        xx = x + i - 1;
                        yy = y + j - 1;
                        if ((explmask[i][j] & (EXPL_MON | EXPL_HERO)) != 0)
                            /*
                             * Bypass tmp_at() and send the shield glyphs
                             * directly to the buffered screen.  tmp_at()
                             * will clean up the location for us later.
                             */
                            show_glyph(xx, yy, sglyph);
                    }
                curs_on_u(); /* will flush screen and output */
                nh_delay_output();
            }

            /* Cover last shield glyph with blast symbol. */
            for (i = 0; i < 3; i++)
                for (j = 0; j < 3; j++) {
                    xx = x + i - 1;
                    yy = y + j - 1;
                    if ((explmask[i][j] & (EXPL_MON | EXPL_HERO)) != 0)
                        show_glyph(xx, yy,
                                   explosion_to_glyph(expltype,
                                                      explosion[i][j]));
                }

        } else { /* delay a little bit. */
            nh_delay_output();
            nh_delay_output();
        }

        tmp_at(DISP_END, 0); /* clear the explosion */
    } else {
        if (olet == MON_EXPLODE || olet == TRAP_EXPLODE) {
            str = "explosion";
            /* unseen, so don't name the shapeshifter's form either */
            unmorphed_str = (const char *) 0;
        }
        if (!Deaf && olet != SCROLL_CLASS) {
            Soundeffect(se_blast, 75);
            You_hear("a blast.");
        }
    }

    /* the hero can be moved mid-loop: killing u.usteed dismounts, and
       the dismount's float_down() can reposition him - dragged to the
       iron ball while Punished, or crawling out of the pool he was
       riding over. The explmask grid was computed for where the hero
       was, so match against that position rather than the live one, or
       he takes the blast a second time on the square he moved to */
    hero_x = u.ux, hero_y = u.uy;

    /* apply effects to monsters and floor objects first, in case the
       damage to the hero is fatal and leaves bones */
    if (dam) {
        for (i = 0; i < 3; i++) {
            for (j = 0; j < 3; j++) {
                int itemdmg = 0;
                boolean submerged;

                if (explmask[i][j] == EXPL_SKIP)
                    continue;
                xx = x + i - 1;
                yy = y + j - 1;
                if (xx == hero_x && yy == hero_y) {
                    uhurt = ((explmask[i][j] & EXPL_HERO) != 0) ? 1 : 2;
                    /* If the player is attacking via polyself into something
                     * with an explosion attack, leave them (and their gear)
                     * unharmed, to avoid punishing them from using such
                     * polyforms creatively */
                    if (!svc.context.mon_moving && you_exploding)
                        uhurt = 0;
                } else if (inside_engulfer) {
                    /* for inside_engulfer, only <u.ux,u.uy> is affected */
                    continue;
                }

                /* Affect the floor unless the player caused the explosion
                 * from inside their engulfer. */
                if (!(u.uswallow && !svc.context.mon_moving))
                    (void) zap_over_floor(xx, yy, type,
                                          &shopdamage, FALSE,
                                          exploding_wand_typ);

                mtmp = m_at(xx, yy);
                if (!mtmp && xx == hero_x && yy == hero_y)
                    mtmp = u.usteed;
                if (!mtmp)
                    continue;
                was_tame = mtmp->mtame;
                if (do_hallu) {
                    int tryct = 0;

                    /* replace "gas spore" with a different description
                       for each target (we can't distinguish personal names
                       like "Barney" here in order to suppress "the" below,
                       so avoid any which begins with a capital letter) */
                    do {
                        Sprintf(hallu_buf, "%s explosion",
                                s_suffix(rndmonnam((char *) 0)));
                    } while (*hallu_buf != lowc(*hallu_buf) && ++tryct < 20);
                    str = hallu_buf;
                    unmorphed_str = (const char *) 0;
                }
                if (engulfing_u(mtmp)) {
                    engulfer_explosion_msg(adtyp, olet);
                } else if (cansee(xx, yy)) {
                    if (mtmp->m_ap_type)
                        seemimic(mtmp);
                    pline("%s is caught in %s%s%s!", Monnam(mtmp),
                          (pname_blast && str == killr_buf) ? "" : "the ",
                          unmorphed_str ? s_suffix(unmorphed_str) : str,
                          unmorphed_str ? " explosion" : "");
                }

                /* water shields a submerged target from fire and acid */
                submerged = (mon_underwater(mtmp)
                             && (adtyp == AD_FIRE || adtyp == AD_ACID));
                if (!submerged) {
                    itemdmg = destroy_items(mtmp, (int) adtyp, dam);
                    if (adtyp == AD_FIRE) {
                        (void) burnarmor(mtmp);
                        ignite_items(mtmp->minvent);
                    }
                }

                if ((explmask[i][j] & EXPL_MON) != 0) {
                    /* Damage from ring/wand explosion isn't itself
                     * electrical in nature, nor is damage from freezing
                     * potion really cold in nature, nor is damage from
                     * boiling potion or exploding oil; only burning items
                     * damage is the "same type" as the explosion.  Because
                     * this is imperfect and marginal (burning items only
                     * deal 1 damage), ignore it for golemeffects(). */
                    golemeffects(mtmp, (int) adtyp, dam);
                    /* item destruction dmg */
                    (void) damage_mon(mtmp, itemdmg, (int) adtyp,
                                      !svc.context.mon_moving);
                } else {
                    /* Call resist with 0 and do damage manually so 1) we can
                     * get out the message before doing the damage, and 2) we
                     * can call mondied, not killed, if it's not your blast.
                     */
                    int mdam = dam;

                    if (resist(mtmp, olet, 0, FALSE)) {
                        /* inside_engulfer: <xx,yy> == <u.ux,u.uy> */
                        if (cansee(xx, yy) || inside_engulfer)
                            pline("%s resists %s%s%s!", Monnam(mtmp),
                                  (pname_blast && str == killr_buf)
                                      ? "" : "the ",
                                  unmorphed_str ? s_suffix(unmorphed_str)
                                                : str,
                                  unmorphed_str ? " explosion" : "");
                        mdam = (dam + 1) / 2;
                    }
                    /* if grabber is reaching into hero's spot and
                       hero's spot is within explosion radius, grabber
                       gets hit by double damage */
                    if (grabbed && ustuck_id && mtmp->m_id == ustuck_id
                        && next2u(x, y))
                        mdam *= 2;
                    if (submerged)
                        mdam = rnd(3); /* physical damage only */
                    /* elemental vulnerability is applied by damage_mon(),
                       to the item destruction damage as well */
                    (void) damage_mon(mtmp, mdam + itemdmg, (int) adtyp,
                                      !svc.context.mon_moving);
                }
                if (DEADMONSTER(mtmp)) {
                    int xkflg = ((adtyp == AD_FIRE
                                  && completelyburns(mtmp->data))
                                 ? XKILL_NOCORPSE : 0);

                    if (!svc.context.mon_moving) {
                        xkilled(mtmp, XKILL_GIVEMSG | xkflg);
                        /* the hero's kill skips the anger of the
                           non-fatal branch below; a target that lived
                           through it (life saving) takes that anger now */
                        if (hero_kill_survivor(mtmp, was_tame))
                            setmangry(mtmp, TRUE);
                    } else if (mdef_id && mtmp->m_id == mdef_id) {
                        /* 'mdef' killed self trying to cure being turned
                         * into slime due to some action by the player.
                         * Hero gets the credit (experience) and most of
                         * the blame (possible loss of alignment and/or
                         * luck and/or telepathy depending on mtmp) but
                         * doesn't break pacifism.  xkilled()'s message
                         * would be "you killed <mdef>" so give our own.
                         */
                        if (cansee(mtmp->mx, mtmp->my) || canspotmon(mtmp))
                            pline("%s is %s!", Monnam(mtmp),
                                  xkflg ? "burned completely"
                                        : nonliving(mtmp->data) ? "destroyed"
                                                                : "killed");
                        xkilled(mtmp, XKILL_NOMSG | XKILL_NOCONDUCT | xkflg);
                    } else {
                        /* pass -AD_RBRE (negative) so monkilled()'s
                           disintegested check fires and no corpse is
                           left; adtyp itself must NOT be mutated --
                           later iterations and the post-loop player
                           block still read it */
                        if (ge.exploder && ge.exploder->mtame)
                            set_pet_killer(ge.exploder);
                        monkilled(mtmp, "",
                                  xkflg ? -AD_RBRE : (int) adtyp);
                    }
                } else if (!svc.context.mon_moving) {
                    /* all affected monsters, even if mdef is set */
                    setmangry(mtmp, TRUE);
                }
            }
        }
    }

    /* Do your injury last */
    if (uhurt) {
        /* give message for any monster-induced explosion
           or player-induced one other than scroll of fire */
        if (flags.verbose && (type < 0 || olet != SCROLL_CLASS)) {
            if (do_hallu) { /* (see explanation above) */
                do {
                    Sprintf(hallu_buf, "%s explosion",
                            s_suffix(rndmonnam((char *) 0)));
                } while (*hallu_buf != lowc(*hallu_buf));
                str = hallu_buf;
                unmorphed_str = (const char *) 0;
            }
            You("are caught in %s%s%s!",
                (pname_blast && str == killr_buf) ? "" : "the ",
                unmorphed_str ? s_suffix(unmorphed_str) : str,
                unmorphed_str ? " explosion" : "");
            iflags.last_msg = PLNMSG_CAUGHT_IN_EXPLOSION;
        }
        /* do property damage first, in case we end up leaving bones;
           being underwater shields the hero from fire and acid */
        if (adtyp == AD_FIRE && !Underwater)
            burn_away_slime();
        if (Invulnerable) {
            damu = 0;
            You("are unharmed!");
        } else if (adtyp == AD_PHYS || adtyp == AD_ACID)
            damu = Maybe_Adjust_Phys(damu, STRANGE_OBJECT);
        if (adtyp == AD_FIRE) {
            if (Underwater) {
                damu = Maybe_Adjust_Phys(damu, STRANGE_OBJECT);
            } else {
                (void) burnarmor(&gy.youmonst);
                ignite_items(gi.invent);
            }
        } else if (adtyp == AD_ACID) {
            if (Underwater) {
                damu = Maybe_Adjust_Phys(damu, STRANGE_OBJECT);
            } else {
                /* using two weapons at once makes both of them more
                   vulnerable */
                if (rn2(u.twoweap ? 2 : 3))
                    acid_damage(uwep);
                if (u.twoweap && uswapwep && rn2(2))
                    acid_damage(uswapwep);
                if (rn2(4))
                    erode_armor(&gy.youmonst, ERODE_CORRODE);
            }
        }
        if (!(Underwater && (adtyp == AD_FIRE || adtyp == AD_ACID)))
            (void) destroy_items(&gy.youmonst, (int) adtyp, dam);

        ugolemeffects((int) adtyp, damu);
        if (uhurt == 2) {
            /* if poly'd hero is grabbing another victim, hero takes
               double damage (note: don't rely on u.ustuck here because
               that victim might have been killed when hit by the blast) */
            if (grabbing && dist2((int) grabxy.x, (int) grabxy.y, x, y) <= 2)
                damu *= 2;
            if (Upolyd)
                u.mh -= damu;
            else
                u.uhp -= damu;
            disp.botl = TRUE;
        }

        /* You resisted the damage, lets not keep that to ourselves */
        if (uhurt == 1)
            monstseesu_ad(adtyp);
        else
            monstunseesu_ad(adtyp);

        if (u.uhp <= 0 || (Upolyd && u.mh <= 0)) {
            if (Upolyd) {
                rehumanize();
            } else {
                if (olet == MON_EXPLODE) {
                    /* killr_buf kept this explosion's own name ("gas
                       spore's explosion"), which a nested explosion or
                       a life-saving may have since cleared from
                       svk.killer.name; str can be the unseen
                       "explosion" or a hallucinatory name instead */
                    if (!you_exploding && *killr_buf)
                        Strcpy(svk.killer.name, killr_buf);
                    else if (str != svk.killer.name && str != hallu_buf)
                        Strcpy(svk.killer.name, str);
                    svk.killer.format = pname_blast ? KILLED_BY
                                                    : KILLED_BY_AN;
                } else if (olet == TRAP_EXPLODE && type >= 0) {
                    svk.killer.format = NO_KILLER_PREFIX;
                    Snprintf(svk.killer.name, sizeof svk.killer.name,
                             "caught %sself in a %s", uhim(),
                             str);
                } else if (adtyp == AD_FIRE && olet == TRAPPED_DOOR) {
                    svk.killer.format = KILLED_BY_AN;
                    Strcpy(svk.killer.name, str);
                } else if (adtyp == AD_FIRE && olet == FORGE_EXPLODE) {
                    svk.killer.format = KILLED_BY_AN;
                    Strcpy(svk.killer.name, str);
                } else if (adtyp == AD_FIRE && olet == BURNING_OIL) {
                    svk.killer.format = KILLED_BY_AN;
                    Strcpy(svk.killer.name, "exploding fire bomb");
                } else if (type >= 0 && olet != SCROLL_CLASS) {
                    svk.killer.format = NO_KILLER_PREFIX;
                    Snprintf(svk.killer.name, sizeof svk.killer.name,
                             "caught %sself in %s own %s", uhim(),
                             uhis(), str);
                } else {
                    /* a monster-cast area spell (negative type) kills
                       as "a <blast>"; hero-caused leftovers reaching
                       here keep the bare form */
                    svk.killer.format = (type < 0
                                     || !strcmpi(str, "tower of flame")
                                     || !strcmpi(str, "fireball"))
                                        ? KILLED_BY_AN
                                        : KILLED_BY;
                    Strcpy(svk.killer.name, str);
                }
                if (iflags.last_msg == PLNMSG_CAUGHT_IN_EXPLOSION
                    || iflags.last_msg == PLNMSG_TOWER_OF_FLAME) /*seffects()*/
                    pline("It is fatal.");
                else if (pname_blast && str == killr_buf)
                    pline("%s is fatal.", str);
                else
                    pline_The("%s is fatal.", str);
                /* a monster's spell explosion or artifact surge is the
                   caster's, wielder's or thrower's kill, and a sphere's
                   own explosion is the sphere's; a death blast is
                   nobody's. Nothing rises from a body the fire burned
                   up */
                if (((!olet && type < 0)
                     || (olet == MON_EXPLODE && ge.exploder_attacked))
                    && ge.exploder != &gy.youmonst)
                    set_monster_killer(ge.exploder, adtyp != AD_FIRE);
                /* Known BUG: BURNING suppresses corpse in bones data,
                   but done does not handle killer reason correctly */
                done((adtyp == AD_FIRE) ? BURNING : DIED);
            }
        }
        exercise(A_STR, FALSE);
    }

    if (shopdamage) {
        pay_for_damage((adtyp == AD_FIRE) ? "burn away"
                          : (adtyp == AD_COLD) ? "shatter"
                             : (adtyp == AD_DISN) ? "disintegrate"
                                : (adtyp == AD_ACID) ? "dissolve"
                                : "destroy",
                       FALSE);
    }

    /* explosions are noisy */
    i = dam * dam;
    if (i < 50)
        i = 50; /* in case random damage is very small */
    if (inside_engulfer)
        i = (i + 3) / 4;
    wake_nearto(x, y, i);
}

struct scatter_chain {
    struct scatter_chain *next; /* pointer to next scatter item */
    struct obj *obj;            /* pointer to the object        */
    coordxy ox;                 /* location of                  */
    coordxy oy;                 /*      item                    */
    schar dx;                   /* direction of                 */
    schar dy;                   /*      travel                  */
    int range;                  /* range of object              */
    boolean stopped;            /* flag for in-motion/stopped   */
};

/* the hero's no_charge things are plain property off a shop's floor */
staticfn void
no_charge_gone(struct obj *obj)
{
    obj->no_charge = 0;
    if (Has_contents(obj))
        picked_container(obj);
}

/* is obj, or an unpaid object inside it, on a living shopkeeper's bill? */
staticfn boolean
still_billed(struct obj *obj)
{
    struct monst *mtmp;
    struct obj *otmp;

    if (obj->unpaid)
        for (mtmp = fmon; mtmp; mtmp = mtmp->nmon)
            if (!DEADMONSTER(mtmp) && mtmp->isshk
                && onshopbill(obj, mtmp, TRUE))
                return TRUE;
    for (otmp = obj->cobj; otmp; otmp = otmp->nobj)
        if (still_billed(otmp))
            return TRUE;
    return FALSE;
}

/* the shopkeeper is gone and setpaid() missed obj while it was flying */
staticfn void
unpaid_gone(struct obj *obj)
{
    struct obj *otmp;

    obj->unpaid = 0;
    for (otmp = obj->cobj; otmp; otmp = otmp->nobj)
        unpaid_gone(otmp);
}

/* 'obj', flung by the hero's doing (SHOP_BILL), comes down at <x,y>:
   unpaid shop goods come off the bill back inside the shop and are
   charged for anywhere else, as if thrown; returns the gold to credit
   the hero with (HERO_OWNS) */
staticfn long
flung_obj_lands(
    struct obj *obj,
    coordxy x, coordxy y,
    unsigned scflags)
{
    struct monst *shkp;
    boolean inside;

    if ((scflags & SHOP_BILL) == 0)
        return 0L;
    if (!*u.ushops || !(shkp = shop_keeper(*u.ushops))) {
        /* a shopkeeper the blast killed left this unpaid but unbilled */
        if (is_unpaid(obj) && !still_billed(obj))
            unpaid_gone(obj);
        return 0L;
    }
    inside = (costly_spot(x, y) && *in_rooms(x, y, SHOPBASE) == *u.ushops);
    if (is_unpaid(obj)) {
        if (inside)
            subfrombill(obj, shkp);
        /* with the shopkeeper out of his shop, what comes down on his
           shop floor again stays on his bill, as a dropped item does */
        else if (inhishop(shkp) || !shk_owns_spot(shkp, x, y))
            (void) ((scflags & HERO_OWNS) != 0
                    ? stolen_unpaid_value(obj, u.ux, u.uy,
                                          (boolean) shkp->mpeaceful, FALSE)
                    : stolen_value(obj, u.ux, u.uy,
                                   (boolean) shkp->mpeaceful, FALSE));
    }
    /* an angry shopkeeper keeps gold that lands in his shop, as when it
       is dropped there */
    if (!inside || (scflags & HERO_OWNS) == 0 || !inhishop(shkp)
        || !shkp->mpeaceful)
        return 0L;
    if (obj->oclass == COIN_CLASS)
        return obj->quan;
    return Has_contents(obj) ? contained_gold(obj, TRUE) : 0L;
}

/* shop stock the hero's blast flung out of the shop, lying at <x,y> now
   (on the floor, so stolen_value() prices a container's stock contents
   and gold too), is charged for as if thrown out; 'heros' is obj's
   no_charge from before place_object() cleared it off the shop floor,
   so the hero's own things are told apart */
staticfn void
flung_stock_leaves(
    struct obj *obj,
    coordxy x, coordxy y,
    unsigned scflags,
    boolean heros)
{
    struct monst *shkp;

    if ((scflags & (SHOP_BILL | HERO_OWNS)) != SHOP_BILL || !*u.ushops
        || obj->oclass == COIN_CLASS || obj->unpaid
        || (heros && !Has_contents(obj))
        || !(shkp = shop_keeper(*u.ushops)) || !inhishop(shkp)
        || (costly_spot(x, y) && *in_rooms(x, y, SHOPBASE) == *u.ushops))
        return;
    /* the hero's own container is priced for its stock and gold alone;
       the caller's no_charge_gone() clears the flag again */
    obj->no_charge = heros;
    (void) stolen_value(obj, u.ux, u.uy, (boolean) shkp->mpeaceful, FALSE);
}

/* the object 'o_id', 'quan' of them, that hit a monster was put down at
   <x,y> by drop_throw(); settle it as it lands, unless a stack already
   lying there merged into it (stacks only merge with matching flags,
   which are valid where they lie); 'heros' is its no_charge from before
   it was placed; returns the gold to credit the hero with, the flung
   coins alone if they merged with gold lying there */
staticfn long
flung_spot_lands(
    coordxy x, coordxy y,
    unsigned scflags,
    unsigned o_id, long quan,
    boolean heros)
{
    struct obj *otmp;
    long gold = 0L;

    for (otmp = svl.level.objects[x][y]; otmp; otmp = otmp->nexthere)
        if (otmp->o_id == o_id) {
            if (otmp->oclass == COIN_CLASS) {
                if (flung_obj_lands(otmp, x, y, scflags))
                    gold = quan;
            } else if (otmp->quan == quan) {
                boolean was_unpaid = is_unpaid(otmp);

                gold = flung_obj_lands(otmp, x, y, scflags);
                /* unpaid goods have just been charged for */
                if (!was_unpaid)
                    flung_stock_leaves(otmp, x, y, scflags, heros);
                if (!costly_spot(x, y))
                    no_charge_gone(otmp);
            }
            break;
        }
    return gold;
}

/*
 * scflags:
 *      VIS_EFFECTS     Add visual effects to display
 *      MAY_HITMON      Objects may hit monsters
 *      MAY_HITYOU      Objects may hit hero
 *      MAY_HIT         Objects may hit you or monsters
 *      MAY_DESTROY     Objects may be destroyed at random
 *      MAY_FRACTURE    Stone objects can be fractured (statues, boulders)
 *      SHOP_BILL       The hero is to blame: shop goods that break are
 *                      billed, unpaid ones settle where they land
 *      HERO_OWNS       With SHOP_BILL: unflagged objects and gold are the
 *                      hero's rather than shop stock
 */

/* returns number of scattered objects */
long
scatter(
    coordxy sx, coordxy sy,  /* location of objects to scatter */
    int blastforce,          /* force behind the scattering */
    unsigned int scflags,
    struct obj *obj)         /* only scatter this obj */
{
    struct obj *otmp, *item;
    int tmp;
    int farthest = 0;
    uchar typ;
    long qtmp;
    boolean used_up;
    boolean individual_object = obj ? TRUE : FALSE;
    boolean shop_origin, lostgoods = FALSE;
    /* the hero's blast breaking shop stock (not the hero's own things) */
    boolean bill_stock = ((scflags & (SHOP_BILL | HERO_OWNS)) == SHOP_BILL);
    struct monst *mtmp, *shkp = 0;
    struct scatter_chain *stmp, *stmp2 = 0;
    struct scatter_chain *schain = (struct scatter_chain *) 0;
    long total = 0L, held_gold = 0L;

    if (individual_object && (obj->ox != sx || obj->oy != sy))
        impossible("scattered object <%d,%d> not at scatter site <%d,%d>",
                   obj->ox, obj->oy, sx, sy);

    shop_origin = ((shkp = shop_keeper(*in_rooms(sx, sy, SHOPBASE))) != 0
                && costly_spot(sx, sy));
    if (shop_origin)
        credit_report(shkp, 0, TRUE);   /* establish baseline, without msgs */

    while ((otmp = (individual_object ? obj
                                      : svl.level.objects[sx][sy])) != 0) {
        if (otmp == uball || otmp == uchain) {
            Soundeffect(se_chain_shatters, 25);
            pline_The("chain shatters!");
            unpunish();
            /* unpunish() frees uchain unconditionally and may free uball
               (open-air floor case via flooreffects -> delobj). otmp is
               dangling; uball/uchain globals are now Null. Bail this
               iteration; the objects re-fetch will return the next object
               (or the placed-back ball, no longer matching uball/uchain) */
            obj = (struct obj *) 0; /* in-flight obj path: terminate loop */
            continue;
        }
        if (otmp->quan > 1L) {
            qtmp = otmp->quan - 1L;
            if (qtmp > LARGEST_INT)
                qtmp = LARGEST_INT;
            qtmp = (long) rnd((int) qtmp);
            otmp = splitobj(otmp, qtmp);
        } else {
            obj = (struct obj *) 0; /* all used */
        }
        obj_extract_self(otmp);
        used_up = FALSE;

        /* 9 in 10 chance of fracturing boulders or statues */
        if ((scflags & MAY_FRACTURE) != 0
            && (otmp->otyp == BOULDER || otmp->otyp == STATUE)
            && rn2(10)) {
            if (otmp->otyp == BOULDER) {
                if (cansee(sx, sy)) {
                    pline("%s apart.", Tobjnam(otmp, "break"));
                } else {
                    Soundeffect(se_stone_breaking, 100);
                    You_hear("stone breaking.");
                }
                fracture_rock(otmp);
                place_object(otmp, sx, sy);
                if ((otmp = sobj_at(BOULDER, sx, sy)) != 0) {
                    /* another boulder here, restack it to the top */
                    obj_extract_self(otmp);
                    place_object(otmp, sx, sy);
                }
            } else {
                struct trap *trap;

                if ((trap = t_at(sx, sy)) && trap->ttyp == STATUE_TRAP)
                    deltrap(trap);
                if (cansee(sx, sy)) {
                    pline("%s.", Tobjnam(otmp, "crumble"));
                } else {
                    Soundeffect(se_stone_crumbling, 100);
                    You_hear("stone crumbling.");
                }
                /* a statue blown out of a container is OBJ_FREE here, so
                   fracture_rock() can't bill for it; bill an unpaid one,
                   or shop stock the hero's blast broke, for the statue
                   but not its contents */
                if (*u.ushops
                    && (otmp->unpaid
                        || (bill_stock && shop_origin && !otmp->no_charge))) {
                    struct obj *hide_contents = otmp->cobj;

                    otmp->cobj = 0;
                    if (!otmp->unpaid)
                        addtobill(otmp, FALSE, FALSE, TRUE);
                    costly_alteration(otmp, COST_FRACTURE);
                    otmp->cobj = hide_contents;
                } else if ((scflags & SHOP_BILL) != 0 && otmp->unpaid
                           && !still_billed(otmp)) {
                    /* the blast killed the shopkeeper */
                    otmp->unpaid = 0;
                }
                /* break_statue() drops the contents here */
                for (item = otmp->cobj; item; item = item->nobj) {
                    held_gold += flung_obj_lands(item, sx, sy, scflags);
                    if (!costly_spot(sx, sy))
                        no_charge_gone(item);
                }
                /* otmp is off the floor and the trap here is gone, so
                   this cannot find a statue to bring to life */
                (void) break_statue(otmp);
                if (!costly_spot(sx, sy))
                    no_charge_gone(otmp);
                place_object(otmp, sx, sy); /* put fragments on floor */
            }
            newsym(sx, sy); /* in case it's beyond radius of 'farthest' */
            used_up = TRUE;

            /* 1 in 10 chance of destruction of obj; glass, egg destruction */
        } else if ((scflags & MAY_DESTROY) != 0
                   && (!rn2(10) || otmp->material == GLASS
                       || otmp->otyp == EGG)) {
            boolean tempbill = FALSE;

            /* the hero pays for shop stock the blast breaks (unpaid goods
               are charged anyway once breaks() uses them up); never a
               container, whose contents would be billed with it */
            if (bill_stock && shop_origin && *u.ushops && !otmp->unpaid
                && !otmp->no_charge && otmp->oclass != COIN_CLASS
                && !Has_contents(otmp)) {
                addtobill(otmp, FALSE, FALSE, TRUE);
                tempbill = otmp->unpaid ? TRUE : FALSE;
            }
            if (breaks(otmp, sx, sy))
                used_up = TRUE;
            else if (tempbill && otmp->unpaid)
                subfrombill(otmp, shkp);
        }

        if (!used_up) {
            stmp = (struct scatter_chain *) alloc(sizeof *stmp);
            stmp->next = (struct scatter_chain *) 0;
            stmp->obj = otmp;
            stmp->ox = sx;
            stmp->oy = sy;
            tmp = rn2(N_DIRS); /* get the direction */
            stmp->dx = xdir[tmp];
            stmp->dy = ydir[tmp];
            tmp = blastforce - (otmp->owt / 40);
            if (tmp < 1)
                tmp = 1;
            stmp->range = rnd(tmp); /* anywhere up to that determ. by wt */
            if (farthest < stmp->range)
                farthest = stmp->range;
            stmp->stopped = FALSE;
            if (!schain)
                schain = stmp;
            else
                stmp2->next = stmp;
            stmp2 = stmp;
        }
    }

    while (farthest-- > 0) {
        for (stmp = schain; stmp; stmp = stmp->next) {
            if ((stmp->range-- > 0) && (!stmp->stopped)) {
                gt.thrownobj = stmp->obj; /* mainly in case it kills hero */
                gb.bhitpos.x = stmp->ox + stmp->dx;
                gb.bhitpos.y = stmp->oy + stmp->dy;
                if (isok(gb.bhitpos.x, gb.bhitpos.y))
                    typ = levl[gb.bhitpos.x][gb.bhitpos.y].typ;
                else
                    typ = STONE;
                if (!isok(gb.bhitpos.x, gb.bhitpos.y)) {
                    gb.bhitpos.x -= stmp->dx;
                    gb.bhitpos.y -= stmp->dy;
                    stmp->stopped = TRUE;
                } else if (!ZAP_POS(typ)
                           || closed_door(gb.bhitpos.x, gb.bhitpos.y)) {
                    gb.bhitpos.x -= stmp->dx;
                    gb.bhitpos.y -= stmp->dy;
                    stmp->stopped = TRUE;
                } else if ((mtmp = m_at(gb.bhitpos.x, gb.bhitpos.y)) != 0) {
                    if (scflags & MAY_HITMON) {
                        unsigned flung_id = stmp->obj->o_id;
                        long flung_quan = stmp->obj->quan;
                        boolean flung_nc = stmp->obj->no_charge;

                        stmp->range--;
                        if (ohitmon((struct monst *) 0, mtmp, stmp->obj, 1,
                                    FALSE)) {
                            stmp->obj = (struct obj *) 0;
                            stmp->stopped = TRUE;
                            held_gold += flung_spot_lands(gb.bhitpos.x,
                                                          gb.bhitpos.y,
                                                          scflags, flung_id,
                                                          flung_quan,
                                                          flung_nc);
                        }
                    }
                } else if (u_at(gb.bhitpos.x, gb.bhitpos.y)) {
                    if (scflags & MAY_HITYOU) {
                        int dam, hitvalu, hitu;

                        if (gm.multi)
                            nomul(0);
                        dam = dmgval((struct monst *) 0, stmp->obj,
                                     &gy.youmonst);
                        hitvalu = 8 + stmp->obj->spe;
                        if (bigmonst(gy.youmonst.data))
                            hitvalu++;
                        hitu = thitu(hitvalu,
                                     Maybe_Adjust_Phys(dam, stmp->obj->otyp),
                                     &stmp->obj, (char *) 0);
                        if (!stmp->obj)
                            stmp->stopped = TRUE;
                        if (hitu) {
                            stmp->range -= 3;
                            stop_occupation();
                        }
                    }
                } else {
                    if (scflags & VIS_EFFECTS) {
                        /* tmp_at(gb.bhitpos.x, gb.bhitpos.y); */
                        /* nh_delay_output(); */
                    }
                }
                stmp->ox = gb.bhitpos.x;
                stmp->oy = gb.bhitpos.y;
                if (IS_SINK(levl[stmp->ox][stmp->oy].typ)
                    || IS_FORGE(levl[stmp->ox][stmp->oy].typ))
                    stmp->stopped = TRUE;
                gt.thrownobj = (struct obj *) 0;
            }
        }
    }
    for (stmp = schain; stmp; stmp = stmp2) {
        coordxy x, y;
        boolean obj_left_shop = FALSE;

        stmp2 = stmp->next;
        x = stmp->ox;
        y = stmp->oy;
        if (stmp->obj) {
            if (x != sx || y != sy) {
                total += stmp->obj->quan;
                obj_left_shop = (shop_origin && !costly_spot(x, y));
            }
            if (!flooreffects(stmp->obj, x, y, "land")) {
                /* place_object() clears no_charge off the shop floor */
                boolean heros = stmp->obj->no_charge,
                        was_unpaid = is_unpaid(stmp->obj);

                /* settle the flags before stackobj() merges anything */
                held_gold += flung_obj_lands(stmp->obj, x, y, scflags);
                /* the hero's own gold leaving the shop is the hero's */
                if (obj_left_shop && (scflags & HERO_OWNS) == 0
                    && strchr(u.urooms, *in_rooms(u.ux, u.uy, SHOPBASE))) {
                    /* At the moment this only takes on gold. While it is
                       simple enough to call addtobill for other items that
                       leave the shop due to scatter(), by default the hero
                       will get billed for the full shopkeeper asking-price
                       on the object's way out of shop. That can leave the
                       hero in a pickle. Even if the hero then manages to
                       retrieve the item and drop it back inside the shop,
                       the owed charges will only be reduced at that point
                       by the lesser shopkeeper buying-price.
                       The non-gold situation will likely get adjusted
                       further.
                     */
                    if (stmp->obj->otyp == GOLD_PIECE) {
                        addtobill(stmp->obj, FALSE, FALSE, TRUE);
                        lostgoods = TRUE;
                    }
                }
                place_object(stmp->obj, x, y);
                /* other goods the hero's blast flings out (SHOP_BILL);
                   unpaid ones have just been charged for */
                if (!was_unpaid)
                    flung_stock_leaves(stmp->obj, x, y, scflags, heros);
                if (!costly_spot(x, y))
                    no_charge_gone(stmp->obj);
                stackobj(stmp->obj);
            }
        }
        free((genericptr_t) stmp);
        newsym(x, y);
    }
    newsym(sx, sy);
    if (u_at(sx, sy) && u.uundetected && hides_under(gy.youmonst.data))
        (void) hideunder(&gy.youmonst);
    if (((mtmp = m_at(sx, sy)) != 0) && mtmp->mtrapped)
        mtmp->mtrapped = 0;
    /* the blast tears a held monster out of the vegetation, silently */
    if (((mtmp = m_at(sx, sy)) != 0) && mtmp->mentangled) {
        mtmp->mentangled = 0;
        mtmp->mentangletime = 0;
        mon_hold_released(mtmp); /* a tree held it over a hole */
    }
    /* and the hero's steed, off the map where m_at() never finds it */
    if (u.usteed && u_at(sx, sy) && u.usteed->mentangled) {
        u.usteed->mentangled = 0;
        u.usteed->mentangletime = 0;
        mon_hold_released(u.usteed);
    }
    maybe_unhide_at(sx, sy);
    if (held_gold) { /* the hero's gold that came down inside the shop */
        struct monst *ushk = shop_keeper(*u.ushops);

        if (ushk)
            donate_gold(held_gold, ushk, TRUE);
    }
    if (lostgoods) /* implies shop_origin and therefore shkp valid */
        credit_report(shkp, 1, FALSE);
    return total;
}

/*
 * Splatter burning oil from x,y to the surrounding area.
 *
 * This routine should really take a how and direction parameters.
 * The how is how it was caused, e.g. kicked verses thrown.  The
 * direction is which way to spread the flaming oil.  Different
 * "how"s would give different dispersal patterns.  For example,
 * kicking a burning flask will splatter differently from a thrown
 * flask hitting the ground.
 *
 * For now, just perform a "regular" explosion.
 */
void
splatter_burning_oil(
    coordxy x, coordxy y,
    boolean diluted_oil,
    boolean byyou) /* the hero broke the flask */
{
    int dmg = d(diluted_oil ? 3 : 4, 4);

    /* the hero's own flask is a hero-side fireball, confined to an
       engulfer the hero is inside; any other is monster-side, so its
       floor effects are never blamed on the hero */
    explode(x, y, byyou ? BZ_U_SPELL(ZT_FIRE) : BZ_M_SPELL(ZT_FIRE), dmg,
            BURNING_OIL, EXPL_FIERY);
}

/* lit potion of oil is exploding; extinguish it as a light source before
   possibly killing the hero and attempting to save bones; 'byyou' when
   the hero broke it */
void
explode_oil(struct obj *obj, coordxy x, coordxy y, boolean byyou)
{
    boolean diluted_oil = obj->odiluted;

    if (!obj->lamplit)
        impossible("exploding unlit oil");
    end_burn(obj, TRUE);
    if (cansee(x, y))
        makeknown(obj->otyp);
    obj->how_lost = LOST_EXPLODING;
    splatter_burning_oil(x, y, diluted_oil, byyou);
}

/* Convert a damage type into an explosion display type. */
int
adtyp_to_expltype(const int adtyp)
{
    switch(adtyp) {
    case AD_SPEL:
    case AD_DREN:
    case AD_ENCH:
        return EXPL_MAGICAL;
    case AD_FIRE:
        return EXPL_FIERY;
    case AD_COLD:
        return EXPL_FROSTY;
    case AD_ACID:
        return EXPL_ACID;
    case AD_ELEC:
        return EXPL_SHOCK;
    case AD_DRST:
    case AD_DRDX:
    case AD_DRCO:
    case AD_DISE:
    case AD_PEST:
    case AD_PHYS: /* gas spore */
        return EXPL_NOXIOUS;
    default:
        impossible("adtyp_to_expltype: bad explosion type %d", adtyp);
        return EXPL_FIERY;
    }
}

/* A monster explodes in a way that produces a real explosion (e.g. a sphere
 * or gas spore, not a yellow light or similar).
 * This is some common code between explmu() and explmm().
 */
void
mon_explodes(
    struct monst *mon,
    struct attack *mattk)
{
    struct monst *save_exploder;
    boolean save_attacked;
    int dmg, type, recent_altform = NON_PM;

    if (mattk->damn) {
        dmg = d((int) mattk->damn, (int) mattk->damd);
    }
    else if (mattk->damd) {
        dmg = d((int) mon->data->mlevel + 1, (int) mattk->damd);
    }
    else {
        dmg = 0;
    }

    if (mattk->adtyp == AD_PHYS) {
        type = PHYS_EXPL_TYPE;
    }
    else if (BZ_VALID_ADTYP(mattk->adtyp)) {
        /* set it up as a 'monster breath' type for the explosion (it
         * isn't, but this is the closest analogue) */
        type = BZ_M_BREATH(BZ_OFS_AD(mattk->adtyp));
    }
    else {
        impossible("unknown type for mon_explode %d", mattk->adtyp);
        return;
    }

    if (mon->cham != NON_PM && is_shapeshifter(&mons[mon->cham])) {
        recent_altform = monsndx(mon->data);
    }
    /* Kill it now so it won't appear to be caught in its own explosion.
     * Must check to see if already dead - which happens if this is called
     * from an AT_BOOM attack upon death. */
    if (!DEADMONSTER(mon)) {
        mondead(mon);
    }

    /* This might end up killing you, too; you never know...
     * also, it is used in explode() messages */

    svk.killer.format = KILLED_BY_AN;
    if (recent_altform != NON_PM && is_shapeshifter(mon->data)) {
        Sprintf(svk.killer.name, "explosion of %s morphed into %s",
                an(pmname(mon->data, Mgender(mon))),
                an(pmname(&mons[recent_altform], Mgender(mon))));
    } else {
        Sprintf(svk.killer.name, "%s explosion",
                s_suffix(pmname(mon->data, Mgender(mon))));
        /* "killed by Juiblex's explosion" */
        if (type_is_pname(mon->data))
            svk.killer.format = KILLED_BY;
    }

    /* credit the exploding monster for blast kills (set after the
       mondead() above so m_detach() doesn't clear it; a dead pet is
       still valid for the mtame check until dmonsfree()); save and
       restore so a chained explosion cannot clobber an outer one.
       Spheres and orbs carry both attacks, so only the attack itself
       tells their own explosion (AT_EXPL) from a death blast (AT_BOOM) */
    save_exploder = ge.exploder;
    save_attacked = ge.exploder_attacked;
    ge.exploder = mon;
    ge.exploder_attacked = (mattk->aatyp == AT_EXPL);
    explode(mon->mx, mon->my, type, dmg, MON_EXPLODE,
            adtyp_to_expltype(mattk->adtyp));
    ge.exploder = save_exploder;
    ge.exploder_attacked = save_attacked;

    /* reset killer */
    svk.killer.name[0] = '\0';
}

/*explode.c*/
