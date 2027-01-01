/* $NHDT-Header: NetHack 5.0 bones.c 2026/06/20_22:26:43 NetHack-5.0:1.161 $ */
/* Copyright (c) Stichting Mathematisch Centrum, Amsterdam, 1985,1993. */
/*-Copyright (c) Robert Patrick Rankin, 2012. */
/* NetHack may be freely redistributed.  See license for details. */

#include "hack.h"

#ifndef SFCTOOL
staticfn boolean no_bones_level(d_level *);
staticfn void goodfruit(int);
staticfn void empty_inuse_container(struct obj *) NONNULLARG1;
staticfn void resetobjs(struct obj *, boolean);
staticfn void give_to_nearby_mon(struct obj *, coordxy, coordxy) NONNULLARG1;
staticfn boolean fixuporacle(struct monst *) NONNULLARG1;
staticfn boolean in_owner_lair(struct obj *);
staticfn struct monst *find_owner_on_level(struct obj *);
staticfn void remove_mon_from_bones(struct monst *) NONNULLARG1;
staticfn void set_ghostly_objlist(struct obj *objchain);

static NHFILE *bones_nhfp = (NHFILE *) 0; /* while getbones() is reading */

staticfn boolean
no_bones_level(d_level *lev)
{
    s_level *sptr;

    if (ledger_no(&gs.save_dlevel))
        assign_level(lev, &gs.save_dlevel);

    return (boolean) (((sptr = Is_special(lev)) != 0 && !sptr->boneid)
                      || !svd.dungeons[lev->dnum].boneid
                      /* no bones on the last or multiway branch levels
                         in any dungeon (level 1 isn't multiway) */
                      || Is_botlevel(lev)
                      || (Is_branchlev(lev) && lev->dlevel > 1)
                      /* no bones in the Valley while Cerberus lives;
                         a Valley bones file may carry its own Cerberus */
                      || (Is_valley(lev) && !u.uevent.ucerberus)
                      /* no bones in the invocation level */
                      || (In_hell(lev)
                          && lev->dlevel == dunlevs_in_dungeon(lev) - 1));
}

/* Call this function for each fruit object saved in the bones level: it marks
 * that particular type of fruit as existing (the marker is that that type's
 * ID is positive instead of negative).  This way, when we later save the
 * chain of fruit types, we know to only save the types that exist.
 */
staticfn void
goodfruit(int id)
{
    struct fruit *f = fruit_from_indx(-id);

    if (f)
        f->fid = id;
}

/* a container in use as the hero died (a bag of holding blowing up) is
   gone, but what it still held lands where it was; the contents have
   been reset already */
staticfn void
empty_inuse_container(struct obj *container)
{
    struct obj *otmp, *parent;

    while ((otmp = container->cobj) != 0) {
        obj_extract_self(otmp);
        switch (container->where) {
        case OBJ_FLOOR:
            otmp->ghostly = 1;
            place_object(otmp, container->ox, container->oy);
            break;
        case OBJ_MINVENT:
            otmp->ghostly = 1;
            (void) add_to_minv(container->ocarry, otmp);
            break;
        case OBJ_CONTAINED:
            parent = container->ocontainer;
            /* an ice box freezes it, as when it is put in */
            if (parent->otyp == ICE_BOX)
                put_in_icebox(otmp);
            (void) add_to_container(parent, otmp);
            container_weight(parent);
            break;
        case OBJ_BURIED:
            otmp->ghostly = 1;
            otmp->ox = container->ox, otmp->oy = container->oy;
            add_to_buried(otmp);
            break;
        default:
            impossible("empty_inuse_container: %s, where=%d",
                       simpleonames(container), container->where);
            obfree(otmp, (struct obj *) 0);
            break;
        }
    }
}

staticfn void
resetobjs(struct obj *ochain, boolean restore)
{
    struct obj *otmp, *nobj;

    for (otmp = ochain; otmp; otmp = nobj) {
        nobj = otmp->nobj;
        if (otmp->cobj)
            resetobjs(otmp->cobj, restore);
        if (otmp->in_use) {
            if (Has_contents(otmp))
                empty_inuse_container(otmp);
            obj_extract_self(otmp);
            dealloc_obj(otmp);
            continue;
        }

        if (restore) {
            /* artifact bookkeeping needs to be done during
               restore; other fixups are done while saving */
            if (otmp->oartifact) {
                if (exist_artifact(otmp->otyp, safe_oname(otmp))
                    || is_quest_artifact(otmp)) {
                    /* prevent duplicate--revert to ordinary obj */
                    otmp->oartifact = 0;
                    if (has_oname(otmp))
                        free_oname(otmp);
                } else {
                    artifact_exists(otmp, safe_oname(otmp), TRUE,
                                    ONAME_BONES);
                }
            } else if (has_oname(otmp)) {
                sanitize_name(ONAME(otmp));
            }
            /* a corpse or statue can carry a name of its own with the
               monster stored in it: a dead hero's, or a named pet's */
            if (has_omonst(otmp) && has_mgivenname(OMONST(otmp)))
                sanitize_name(MGIVENNAME(OMONST(otmp)));

            /* prevent materials from differing on things like rings */
            if (!valid_obj_material(otmp, otmp->material)) {
                set_material(otmp, objects[otmp->otyp].oc_material);
            }

            /* 3.6.3: set no_charge for partly eaten food in shop;
               all other items become goods for sale if in a shop */
            if (otmp->oclass == FOOD_CLASS && otmp->oeaten) {
                struct obj *top;
                char *p;
                coordxy ox, oy;

                for (top = otmp; top->where == OBJ_CONTAINED;
                     top = top->ocontainer)
                    continue;
                otmp->no_charge = (top->where == OBJ_FLOOR
                                   && get_obj_location(top, &ox, &oy, 0)
                                   /* can't use costly_spot() since its
                                      result depends upon hero's location */
                                   && inside_shop(ox, oy)
                                   && *(p = in_rooms(ox, oy, SHOPBASE))
                                 && tended_shop(&svr.rooms[*p - ROOMOFFSET]));
            }
        } else { /* saving */
            /* do not zero out o_ids for ghost levels anymore */

            if (objects[otmp->otyp].oc_uses_known)
                otmp->known = 0;
            otmp->dknown = otmp->bknown = 0;
            otmp->oprops_known = 0;
            otmp->rknown = 0;
            otmp->lknown = 0;
            otmp->cknown = 0;
            otmp->tknown = 0;
            otmp->invlet = 0;
            otmp->no_charge = 0;
            otmp->how_lost = LOST_NONE;
            /* the #shield designation belonged to the dead hero; this
               catches shields that were not in inventory at death and
               so never passed through drop_upon_death() */
            otmp->altshield = 0;

            /* strip user-supplied names */
            /* Statue and some corpse names are left intact,
               presumably in case they came from score file.
               [TODO: this ought to be done differently--names
               which came from such a source or came from any
               stoned or killed monster should be flagged in
               some manner; then we could just check the flag
               here and keep "real" names (dead pets, &c) while
               discarding player notes attached to statues.] */
            if (has_oname(otmp)
                && !(otmp->oartifact || otmp->otyp == STATUE
                     || otmp->otyp == SPE_NOVEL
                     || (otmp->otyp == CORPSE
                         && otmp->corpsenm >= SPECIAL_PM))) {
                free_oname(otmp);
            }

            /* Prevent non-wishable artifacts that are
               meant to be found with their owners or at
               the end of a specific quest from winding up
               in a bones pile. Forged artifacts also fall
               under this category, as all of them are
               flagged as SPFX_NOWISH. Note: when called from
               the monster save loop, an artifact may be
               re-processed if it moves to a later monster in
               the chain, so every branch here is idempotent */
            if (non_wishable_artifact(otmp)) {
                struct monst *mtmp;

                mtmp = find_owner_on_level(otmp);
                if (mtmp) {
                    /* return special artifact to its owner when they are on
                     * the bones level, if they aren't carrying it already */
                    if (!mcarried(otmp) || otmp->ocarry != mtmp) {
                        obj_extract_self(otmp);
                        (void) mpickobj(mtmp, otmp);
                    }
                } else if (!in_owner_lair(otmp)) {
                    otmp->oartifact = 0;
                    free_oname(otmp);
                }
            }

            if (otmp->otyp == SLIME_MOLD) {
                goodfruit(otmp->spe);
#ifdef MAIL_STRUCTURES
            } else if (otmp->otyp == SCR_MAIL) {
                /* 0: delivered in-game via external event;
                   1: from bones or wishing; 2: written with marker */
                if (otmp->spe == 0)
                    otmp->spe = 1;
#endif
            } else if (otmp->otyp == EGG) {
                otmp->spe = 0; /* not "laid by you" in next game */
            } else if (otmp->otyp == TIN) {
                /* make tins of unique monster's meat be empty */
                if (ismnum(otmp->corpsenm)
                    && unique_corpstat(&safe_mons(otmp->corpsenm)))
                    otmp->corpsenm = NON_PM;
            } else if (otmp->otyp == CORPSE || otmp->otyp == STATUE) {
                int mnum = otmp->corpsenm;

                /* Discard incarnation details of unique monsters
                   (by passing null instead of otmp for object),
                   shopkeepers (by passing false for revival flag),
                   temple priests, and vault guards in order to
                   prevent corpse revival or statue reanimation. */
                if (has_omonst(otmp)
                    && cant_revive(&mnum, FALSE, (struct obj *) 0)) {
                    free_omonst(otmp);
                    /* mnum is now either human_zombie or doppelganger;
                       for corpses of uniques, we need to force the
                       transformation now rather than wait until a
                       revival attempt, otherwise eating this corpse
                       would behave as if it remains unique */
                    if (mnum == PM_DOPPELGANGER && otmp->otyp == CORPSE)
                        set_corpsenm(otmp, mnum);
                }
            } else if (is_mines_prize(otmp) || is_soko_prize(otmp)) {
                /* achievement tracking; in case prize was moved off its
                   original level (which is always a no-bones level) */
                otmp->nomerge = 0;
            } else if (otmp->otyp == MAGIC_KEY) {
                /* magic key becomes a regular key */
                otmp->otyp = SKELETON_KEY;
                set_material(otmp, BONE);
            } else if (otmp->otyp == BLACKSMITH_HAMMER) {
                /* blacksmith hammer becomes a war hammer */
                otmp->otyp = WAR_HAMMER;
                set_material(otmp, IRON);
            } else if (otmp->otyp == SCR_CONSECRATION) {
                /* scroll of consecration becomes a scroll
                   of blank paper */
                otmp->otyp = SCR_BLANK_PAPER;
                curse(otmp);
            } else if (otmp->otyp == AMULET_OF_YENDOR) {
                /* no longer the real Amulet */
                otmp->otyp = FAKE_AMULET_OF_YENDOR;
                set_material(otmp, PLASTIC);
                curse(otmp);
            } else if (otmp->otyp == CANDELABRUM_OF_INVOCATION) {
                if (otmp->lamplit)
                    end_burn(otmp, TRUE);
                otmp->otyp = WAX_CANDLE;
                set_material(otmp, WAX);
                otmp->age = 50L; /* assume used */
                if (otmp->spe > 0)
                    otmp->quan = (long) otmp->spe;
                otmp->spe = 0;
                otmp->owt = weight(otmp);
                curse(otmp);
            } else if (otmp->otyp == BELL_OF_OPENING) {
                otmp->otyp = BELL;
                set_material(otmp, SILVER);
                curse(otmp);
            } else if (otmp->otyp == SPE_BOOK_OF_THE_DEAD) {
                otmp->otyp = SPE_BLANK_PAPER;
                curse(otmp);
            }
        }
    }
}

/* while loading bones, strip out text possibly supplied by old player
   that might accidentally or maliciously disrupt new player's display */
void
sanitize_name(char *namebuf)
{
    int c;
    boolean strip_8th_bit = (WINDOWPORT(tty)
                             && !iflags.wc_eight_bit_input);

    /* it's tempting to skip this for single-user platforms, since
       only the current player could have left these bones--except
       things like "hearse" and other bones exchange schemes make
       that assumption false */
    while (*namebuf) {
        c = *namebuf & 0177;
        if (c < ' ' || c == '\177') {
            /* non-printable or undesirable */
            *namebuf = '.';
        } else if (c != *namebuf) {
            /* expected to be printable if user wants such things */
            if (strip_8th_bit)
                *namebuf = '_';
        }
        ++namebuf;
    }
}

/* put something that was a dead hero's on the floor; a boulder can't lie on
   water or lava: it's gone, without a message, and without filling the spot,
   which would bury the hero's corpse; returns False if it's gone */
boolean
place_heros_item(struct obj *otmp, coordxy x, coordxy y)
{
    if (otmp->otyp == BOULDER && is_pool_or_lava(x, y)) {
        obfree(otmp, (struct obj *) 0);
        return FALSE;
    }
    place_object(otmp, x, y);
    return TRUE;
}

/* Give object to a random object-liking monster on or adjacent to x,y
   but skipping hero's location.
   If no such monster, place object on floor at x,y. */
staticfn void
give_to_nearby_mon(struct obj *otmp, coordxy x, coordxy y)
{
    struct monst *mtmp;
    struct monst *selected = (struct monst *) 0;
    int nmon = 0, xx, yy;

    for (xx = x - 1; xx <= x + 1; ++xx) {
        for (yy = y - 1; yy <= y + 1; ++yy) {
            if (!isok(xx, yy))
                continue;
            if (u_at(xx, yy))
                continue;
            if (!(mtmp = m_at(xx, yy)))
                continue;
            /* This doesn't do any checks on otmp to see that it matches the
             * likes_* property, intentionally. Assume that the monster is
             * rifling through and taking things that look interesting. */
            if (!(likes_gold(mtmp->data) || likes_gems(mtmp->data)
                  || likes_objs(mtmp->data) || likes_magic(mtmp->data)))
                continue;
            nmon++;
            if (!rn2(nmon))
                selected = mtmp;
        }
    }
    /* can_carry() can report the part of a stack that fits; a stack too
       heavy to take whole stays on the floor (a handless monster's 1
       comes before the weight test and still takes the whole stack) */
    if (selected) {
        int carryamt = can_carry(selected, otmp);

        if (carryamt < otmp->quan
            && !(carryamt == 1 && nohands(selected->data)
                 && !mon_glomps(selected, otmp)))
            selected = (struct monst *) 0;
    }
    if (selected)
        add_to_minv(selected, otmp);
    else
        (void) place_heros_item(otmp, x, y);
}

/* called by savebones(); also by finish_paybill(shk.c) */
void
drop_upon_death(
    struct monst *mtmp, /* monster if hero rises as one (non ghost) */
    struct obj *cont,   /* container if hero is turned into a statue */
    coordxy x, coordxy y)
{
    struct obj *otmp;

    /* when dual-wielding, the second weapon gets dropped rather than
       welded if it becomes cursed; ensure that that won't happen here
       by ending dual-wield */
    u.twoweap = FALSE; /* bypass set_twoweap() */

    /* all inventory is dropped (for the normal case), even non-droppable
       things like worn armor and accessories, welded weapon, or cursed
       loadstones */
    while ((otmp = gi.invent) != 0) {
        obj_extract_self(otmp);
        /* when turning into green slime, all gear remains held;
           other types "arise from the dead" do aren't holding
           equipment during their brief interval as a corpse */
        if (!mtmp || is_undead(mtmp->data))
            obj_no_longer_held(otmp);

        /* lamps don't go out when dropped */
        if ((cont || artifact_light(otmp)) && obj_is_burning(otmp))
            end_burn(otmp, TRUE); /* smother in statue */
        otmp->owornmask = 0L;
        otmp->altshield = 0; /* don't carry the #shield mark into bones */

        if (otmp->otyp == SLIME_MOLD)
            goodfruit(otmp->spe);

        if (rn2(5))
            curse(otmp);
        if (mtmp)
            (void) add_to_minv(mtmp, otmp);
        else if (cont)
            (void) add_to_container(cont, otmp);
        else if (!rn2(8))
            give_to_nearby_mon(otmp, x, y);
        else
            (void) place_heros_item(otmp, x, y);
    }
    if (cont)
        cont->owt = weight(cont);
}

/* possibly restore oracle's room and/or put her back inside it; returns
   False if she's on the wrong level and should be removed, True otherwise */
staticfn boolean
fixuporacle(struct monst *oracle)
{
    coord cc;
    int ridx, o_ridx;

    /* oracle doesn't move, but knight's joust or monk's staggering blow
       could push her onto a hole in the floor; at present, traps don't
       activate in such situation hence she won't fall to another level;
       however, that could change so be prepared to cope with such things */
    if (!Is_oracle_level(&u.uz))
        return FALSE;

    oracle->mpeaceful = 1; /* for behavior toward next character */
    /* the next character finds her visible and at rest */
    oracle->movement = 0;
    oracle->minvis = oracle->perminvis = 0;
    o_ridx = isok(oracle->mx, oracle->my)
                 ? levl[oracle->mx][oracle->my].roomno - ROOMOFFSET
                 : -1;
    if (o_ridx >= 0 && svr.rooms[o_ridx].rtype == DELPHI
        && oracle->mx == (svr.rooms[o_ridx].lx + svr.rooms[o_ridx].hx) / 2
        && oracle->my == (svr.rooms[o_ridx].ly + svr.rooms[o_ridx].hy) / 2)
        return TRUE; /* no fixup needed */

    /*
     * The Oracle isn't in DELPHI room.  Either hero entered her chamber
     * and got the one-time welcome message, converting it into an
     * ordinary room, or she got teleported out, or both.  Try to put
     * her back inside her room, if necessary, and restore its type.
     */

    /* find original delphi chamber; should always succeed */
    for (ridx = 0; ridx < SIZE(svr.rooms); ++ridx)
        if (svr.rooms[ridx].orig_rtype == DELPHI)
            break;

    if (ridx < SIZE(svr.rooms)) {
        /* room found; put her on its centre square, from elsewhere in
           the room too */
        cc.x = (svr.rooms[ridx].lx + svr.rooms[ridx].hx) / 2;
        cc.y = (svr.rooms[ridx].ly + svr.rooms[ridx].hy) / 2;
        if (goodpos(cc.x, cc.y, oracle, NO_MM_FLAGS)
            || enexto_core_mon(&cc, cc.x, cc.y, oracle, NO_MM_FLAGS)) {
            rloc_to(oracle, cc.x, cc.y);
        }
        /* if she's in her room, mark it as such; not by room number,
           because she can be in a chamber within it that has its own.
           [if her room is already full, she might end up outside;
           that's ok, next hero just won't get any welcome message,
           same as used to happen before this fixup was introduced] */
        if (isok(oracle->mx, oracle->my)
            && inside_room_or_subroom(&svr.rooms[ridx],
                                      oracle->mx, oracle->my))
            svr.rooms[ridx].rtype = DELPHI;
    }
    return TRUE; /* keep oracle in new bones file */
}

/* is a non-wishable artifact on the level where it is meant to be
   found?  the other non-wishable artifacts have no fixed lair level
   and travel with their owners instead; those are handled by
   find_owner_on_level */
staticfn boolean
in_owner_lair(struct obj *obj)
{
    d_level *lair;

    if (!obj || !obj->oartifact)
        return FALSE;

    switch (obj->oartifact) {
    case ART_MAGIC_8_BALL:
        lair = &oracle_level;
        break;
    case ART_BUTCHER:
        lair = &hellb_level;
        break;
    case ART_WAND_OF_ORCUS:
        lair = &orcus_level;
        break;
    default:
        return FALSE;
    }
    return (Lcheck(&u.uz, lair));
}

/* find the unique monster on this level that a non-wishable artifact
   should be returned to when making bones */
staticfn struct monst *
find_owner_on_level(struct obj *obj)
{
    struct monst *mtmp;
    int owner = NON_PM;

    if (!obj || !obj->oartifact)
        return (struct monst *) 0;

    switch (obj->oartifact) {
    case ART_MAGIC_8_BALL:
        owner = PM_ORACLE;
        break;
    case ART_BUTCHER:
        owner = PM_YEENOGHU;
        break;
    case ART_LIFESTEALER:
        owner = PM_VLAD_THE_IMPALER;
        break;
    case ART_WAND_OF_ORCUS:
        owner = PM_ORCUS;
        break;
    case ART_EYE_OF_VECNA:
    case ART_HAND_OF_VECNA:
        owner = PM_VECNA;
        break;
    case ART_SWORD_OF_KAS:
        owner = PM_KAS;
        break;
    default:
        break;
    }

    if (owner != NON_PM) {
        for (mtmp = fmon; mtmp; mtmp = mtmp->nmon) {
            if (monsndx(mtmp->data) == owner)
                return mtmp;
        }
    }
    return (struct monst *) 0;
}

/* check whether bones are feasible */
boolean
can_make_bones(void)
{
    struct trap *ttmp;

    if (!flags.bones)
        return FALSE;
    if (ledger_no(&u.uz) <= 0 || ledger_no(&u.uz) > maxledgerno())
        return FALSE;
    if (no_bones_level(&u.uz))
        return FALSE; /* no bones for specific levels */
    if (u.uswallow) {
        return FALSE; /* no bones when swallowed */
    }
    if (is_open_air(u.ux, u.uy))
        return FALSE; /* no bones objects hovering in midair */
    if (!Is_branchlev(&u.uz)) {
        /* no bones on non-branches with portals */
        for (ttmp = gf.ftrap; ttmp; ttmp = ttmp->ntrap)
            if (ttmp->ttyp == MAGIC_PORTAL)
                return FALSE;
    }

    if (depth(&u.uz) <= 0                 /* bulletproofing for endgame */
        || (!rn2(1 + (depth(&u.uz) >> 2)) /* fewer ghosts on low levels */
            && !wizard))
        return FALSE;
    /* don't let multiple restarts generate multiple copies of objects
       in bones files */
    if (discover)
        return FALSE;
    return TRUE;
}

/* monster might need to be removed before saving a bones file,
   in case these characters are not in their home bases */
staticfn void
remove_mon_from_bones(struct monst *mtmp)
{
    struct permonst *mptr = mtmp->data;

    if (mtmp->iswiz || mptr == &mons[PM_MEDUSA]
        || mtmp->isvecna || mtmp->isgking
        || mtmp->islucifer || mtmp->ismichael || mtmp->istalgath
        || mptr->msound == MS_NEMESIS || mptr->msound == MS_LEADER
        || is_Vlad(mtmp) /* mptr == &mons[VLAD_THE_IMPALER] || cham == VLAD */
        || (mptr == &mons[PM_ORACLE] && !fixuporacle(mtmp))
        /* Cerberus and Charon belong to the Valley; they may stay
           in Valley bones but never travel in any other level's */
        || (mtmp->iscerberus && !Is_valley(&u.uz))
        || (mptr == &mons[PM_CHARON] && !Is_valley(&u.uz))
        /* Kas might be vampshifted, the Rat King wereshifted */
        || mptr == &mons[PM_KAS] || mtmp->cham == PM_KAS
        || mptr == &mons[PM_RAT_KING] || mtmp->cham == PM_RAT_KING
        || mptr == &mons[PM_ABOMINABLE_SNOWMAN]
        || mptr == &mons[PM_KATHRYN_THE_ICE_QUEEN]
        || mptr == &mons[PM_KATHRYN_THE_ENCHANTRESS]) {
        mongone(mtmp);
        return; /* don't inspect erid on a detached monster */
    }

    /* monster steeds tend to wander off */
    if (has_erid(mtmp) && ERID(mtmp)->mon_steed) {
        struct monst *msteed = ERID(mtmp)->mon_steed;
        coord cc;

        /* anchor on the rider, not the hero; act on the return value
           so we don't silently place the steed on the fallback square
           (which would be the hero's tile when anchored on u.ux,u.uy) */
        if (enexto_core_mon(&cc, mtmp->mx, mtmp->my, msteed, NO_MM_FLAGS)
            && !m_at(cc.x, cc.y))
            place_monster(msteed, cc.x, cc.y);
        else
            mongone(msteed);
    }
    free_erid(mtmp);
}

/* save bones and possessions of a deceased adventurer */
void
savebones(int how, time_t when, struct obj *corpse)
{
    coordxy x, y;
    struct trap *ttmp;
    struct monst *mtmp;
    struct fruit *f;
    struct cemetery *newbones;
    char c, *bonesid;
    char whynot[BUFSZ];
    NHFILE *nhfp;

    /* caller has already checked `can_make_bones()' */

    clear_bypasses();
    nhfp = open_bonesfile(&u.uz, &bonesid);
    if (nhfp) {
        close_nhfile(nhfp);
        if (wizard) {
            if (y_n("Bones file already exists.  Replace it?") == 'y') {
                if (delete_bonesfile(&u.uz))
                    goto make_bones;
                else
                    pline("Cannot unlink old bones.");
            }
        }
        /* compression can change the file's name, so must
           wait until after any attempt to delete this file */
        compress_bonesfile();
        return;
    }

 make_bones:
    unleash_all();
    /* new ghost or other undead isn't punished even if hero was;
       end-of-game disclosure has already had a chance to report the
       Punished status so we don't need to preserve it any further */
    if (Punished)
        unpunish(); /* unwear uball, destroy uchain */
    /* in case dismounting kills steed [is that even possible?], do so
       before cleaning up dead monsters */
    if (u.usteed)
        dismount_steed(DISMOUNT_BONES);

    /* a queen defeated in the fatal turn would be revived into the
       bones by dmonsfree() below; send her away like a living one */
    while ((mtmp = pending_icequeen()) != 0)
        mongone(mtmp);
    iter_mons(remove_mon_from_bones); /* send various unique monsters away, */
    /* a killer that died alongside the hero is still on fmon until
       dmonsfree() frees it; the looting leg below must not reach it
       (m_detach() ran before the pointer was set, so it could not
       clear it) */
    if (gu.ukiller && DEADMONSTER(gu.ukiller))
        gu.ukiller = (struct monst *) 0;
    dmonsfree();                      /* then discard dead or gone monsters */

    forget_engravings(); /* next hero won't have read any engravings yet */
    /* mark all named fruits as nonexistent; if/when we come to instances
       of any of them we'll mark those as existing (using goodfruit()) */
    for (f = gf.ffruit; f; f = f->nextf)
        f->fid = -f->fid;

    set_ghostly_objlist(gi.invent);
    /* dispose of your possessions, usually cursed */
    if (u.ugrave_arise == LEAVESTATUE) {
        struct obj *otmp;

        /* embed your possessions in your statue */
        otmp = mk_named_object(STATUE, &mons[u.umonnum], u.ux, u.uy,
                               svp.plname);
        /* every role monster is human: the statue of a hero in their
           own form has the sex and the race recorded with it */
        if (!Upolyd) {
            otmp->spe = flags.female ? CORPSTAT_FEMALE : CORPSTAT_MALE;
            otmp = record_player_race(otmp, u.umonnum, gu.urace.mnum,
                                      flags.female ? MM_FEMALE : MM_MALE,
                                      svp.plname);
        }

        drop_upon_death((struct monst *) 0, otmp, u.ux, u.uy);
        if (!otmp)
            return; /* couldn't make statue */
        mtmp = (struct monst *) 0;
    } else if (Race_if(PM_DRAUGR)) {
        /* don't let draugr arise as some other monster */
        drop_upon_death((struct monst *) 0, (struct obj *) 0, u.ux, u.uy);
        mtmp = (struct monst *) 0;
        u.ugrave_arise = NON_PM;
    } else if (Race_if(PM_VAMPIRE)) {
        /* don't let vampires arise as some other monster */
        drop_upon_death((struct monst *) 0, (struct obj *) 0, u.ux, u.uy);
        mtmp = (struct monst *) 0;
        u.ugrave_arise = NON_PM;
    } else if (ismnum(u.ugrave_arise)) {
        /* give your possessions to the monster you become */
        gi.in_mklev = TRUE; /* use <u.ux,u.uy> as-is */
        mtmp = makemon(&mons[u.ugrave_arise], u.ux, u.uy, NO_MINVENT);
        gi.in_mklev = FALSE;
        if (!mtmp) { /* arise-type might have been genocided */
            drop_upon_death((struct monst *) 0, (struct obj *) 0, u.ux, u.uy);
            u.ugrave_arise = NON_PM; /* in case caller cares */
            return;
        }
        give_u_to_m_resistances(mtmp);
        mtmp = christen_monst(mtmp, svp.plname);
        newsym(u.ux, u.uy);
        /* ["Your body rises from the dead as an <mname>..." used
           to be given here, but it has been moved to done() so that
           it gets delivered even when savebones() isn't called] */
        drop_upon_death(mtmp, (struct obj *) 0, u.ux, u.uy);
        assert(mtmp != NULL && mtmp->data != NULL); /* static analysis hack */
        /* 'mtmp' now has hero's inventory; if 'mtmp' is a mummy, give it
           a wrapping unless already carrying one */
        if (mtmp->data->mlet == S_MUMMY && !m_carrying(mtmp, MUMMY_WRAPPING))
            (void) mongets(mtmp, MUMMY_WRAPPING);
        m_dowear(mtmp, TRUE);
    } else { /* u.ugrave_arise == NON_PM */
        /* drop everything */
        drop_upon_death((struct monst *) 0, (struct obj *) 0, u.ux, u.uy);
        if (gu.ukiller) {
            /* If you don't rise from your grave (and are thus carrying
             * your stuff), the critter that killed you gets some special
             * handling here.
             *
             * First, it gets to loot your body; if it's a demon lord or
             * prince, it will tend to take all the "good stuff".
             *
             * It also gets a chance to be removed as well -- hitting
             * Yeenoghu bones once is not a big deal, but a persistent
             * upper-dungeon Yeenoghu from an unlucky fountain quaffer
             * would be a bit much.
             */
            struct obj *otmp, *otmp2;
            boolean greedy = FALSE;

            /* Actively mean monsters */
            if (is_dlord(gu.ukiller->data) || is_dprince(gu.ukiller->data))
                greedy = TRUE;

            for (otmp = svl.level.objects[u.ux][u.uy]; otmp; otmp = otmp2) {
                otmp2 = otmp->nexthere; /* mpickobj might free otmp */
                /* leave the hero's corpse on the floor so the newly
                   created ghost remains linked to it via obj_attach_mid;
                   otherwise the corpse ends up locked inside the
                   killer's inventory */
                if (otmp == corpse)
                    continue;
                if (!rn2(8) || find_owner_on_level(otmp) == gu.ukiller
                    || (greedy && rn2(2)
                        && (otmp->oartifact || Is_dragon_armor(otmp)
                            || otmp->otyp == AMULET_OF_LIFE_SAVING
                            || Is_allbag(otmp) || otmp->otyp == MAGIC_MARKER
                            || otmp->otyp == UNICORN_HORN))) {
                    if (!touch_artifact(otmp, gu.ukiller))
                        continue;
                    if (!can_carry(gu.ukiller, otmp))
                        continue;
                    if (otmp == uball || otmp == uchain)
                        continue;
                    obj_extract_self(otmp);
                    (void) mpickobj(gu.ukiller, otmp);
                }
            }
            m_dowear(gu.ukiller, TRUE); /* Let them wear it */
            /* This right here can help prevent an endless loop of low
             * dungeon level demon prince/lord bones, but some of the more
             * desirable loot could go with them */
            if (greedy && !rn2(3)) {
                mongone(gu.ukiller); /* m_detach() clears gu.ukiller */
                dmonsfree(); /* have to call this again */
            }
        }
        /* trick makemon() into allowing monster creation
         * on your location
         */
        gi.in_mklev = TRUE;
        mtmp = makemon(&mons[PM_GHOST], u.ux, u.uy, MM_NONAME);
        gi.in_mklev = FALSE;
        if (!mtmp)
            return;
        mtmp = christen_monst(mtmp, svp.plname);
        if (corpse)
            (void) obj_attach_mid(corpse, mtmp->m_id);
    }
    if (mtmp) {
        int i;

        mtmp->m_lev = (u.ulevel ? u.ulevel : 1);
        mtmp->mhp = mtmp->mhpmax = u.uhpmax;
        mtmp->female = flags.female;
        mtmp->msleeping = 1;

        if (!has_ebones(mtmp))
            newebones(mtmp);
        if (has_ebones(mtmp)) {
            /* matched on the monster, not the name, and never past the
               last real entry: a Dark Knight's role comes from a table
               of its own under a name roles[] does not have, and a
               crowned Infidel's race is in no table at all; what finds
               no match keeps index 0 */
            for (i = 0; i < NUM_ROLES; ++i) {
                if (roles[i].mnum == gu.urole.mnum) {
                    EBONES(mtmp)->role = i;
                    break;
                }
            }
            for (i = 0; i < NUM_RACES; ++i) {
                if (races[i].mnum == gu.urace.mnum) {
                    EBONES(mtmp)->race = i;
                    break;
                }
            }
            EBONES(mtmp)->oldalign = u.ualign;
            EBONES(mtmp)->deathlevel = u.ulevel;
            EBONES(mtmp)->luck = u.uluck; /* moreluck not included */
            EBONES(mtmp)->mnum = Role_switch;
            EBONES(mtmp)->female = flags.female;
            EBONES(mtmp)->demigod = u.uevent.udemigod;
            EBONES(mtmp)->crowned = u.uevent.uhand_of_elbereth;
        }
    }
    for (mtmp = fmon; mtmp; mtmp = mtmp->nmon) {
        set_ghostly_objlist(mtmp->minvent);
        resetobjs(mtmp->minvent, FALSE);
        /* do not zero out m_ids for bones levels any more */
        mtmp->mlstmv = 0L;
        if (mtmp->mtame)
            mtmp->mtame = mtmp->mpeaceful = 0;
        /* nor is the next hero to be credited with, or blamed for, a
           death this one set in motion, or held to have turned on a
           monster this one attacked */
        mtmp->mstonebyu = mtmp->msickbyu = mtmp->mdiseabyu = 0;
        mtmp->mprovoked = 0;
        mtmp->mwither_from_u = 0;
        /* nor a monster of that game, by an id that means nothing in
           the next one */
        mtmp->mstoner = 0;
        mtmp->msickener = mtmp->minfector = mtmp->mwitherer = 0;
        /* observations about the current hero won't apply to future game */
        mtmp->seen_resistance = M_SEEN_NOTHING;
        /* nor has the next hero seen an object-mimic's look up close;
           resetobjs() clears dknown on the real objects */
        mtmp->m_ap_type &= M_AP_TYPMASK;
    }
    for (ttmp = gf.ftrap; ttmp; ttmp = ttmp->ntrap) {
        ttmp->madeby_u = 0;
        ttmp->tseen = unhideable_trap(ttmp->ttyp);
    }
    set_ghostly_objlist(fobj);
    resetobjs(fobj, FALSE);
    set_ghostly_objlist(svl.level.buriedobjlist);
    resetobjs(svl.level.buriedobjlist, FALSE);

    /* Hero is no longer on the map. */
    u.ux0 = u.ux, u.uy0 = u.uy;
    u.ux = u.uy = 0;

    /* Clear all memory from the level. */
    for (x = 1; x < COLNO; x++)
        for (y = 0; y < ROWNO; y++) {
            levl[x][y].seenv = 0;
            levl[x][y].waslit = 0;
            levl[x][y].glyph = GLYPH_UNEXPLORED;
            svl.lastseentyp[x][y] = 0;
        }

    /* Attach bones info to the current level before saving. */
    newbones = (struct cemetery *) alloc(sizeof *newbones);
    /* entries are '\0' terminated but have fixed length allocations,
       so pre-fill with spaces to initialize any excess room */
    (void) memset((genericptr_t) newbones, ' ', sizeof *newbones);
    /* format name+role,&c, death reason, and date+time;
       gender and alignment reflect final values rather than what the
       character started out as, same as topten and logfile entries */
    Sprintf(newbones->who, "%s-%.3s-%.3s-%.3s-%.3s",
            svp.plname, gu.urole.filecode,
            gu.urace.filecode, genders[flags.female].filecode,
            aligns[u.ualign.type == A_NONE
                   ? 3 : 1 - u.ualign.type].filecode);
    formatkiller(newbones->how, sizeof newbones->how, how, TRUE);
    Strcpy(newbones->when, yyyymmddhhmmss(when));
    /* final resting place, used to decide when bones are discovered */
    newbones->frpx = u.ux0, newbones->frpy = u.uy0;
    newbones->bonesknown = FALSE;
    /* if current character died on a bones level, the cemetery list
       will have multiple entries, most recent (this dead hero) first */
    newbones->next = svl.level.bonesinfo;
    svl.level.bonesinfo = newbones;
    /* flag these bones if they are being created in wizard mode;
       they might already be flagged as such, even when we're playing
       in normal mode, if this level came from a previous bones file */
    if (wizard)
        svl.level.flags.wizard_bones = 1;

    nhfp = create_bonesfile(&u.uz, &bonesid, whynot);
    if (!nhfp) {
        if (wizard)
            pline1(whynot);
        /* bones file creation problems are silent to the player.
         * Keep it that way, but place a clue into the paniclog.
         */
        paniclog("savebones", whynot);
        return;
    }
    c = (char) (strlen(bonesid) + 1);

    nhfp->mode = WRITING;
    store_version(nhfp);
    Sfo_char(nhfp, &svn.nhuuid[0], "ancestor-nhuuid", sizeof svn.nhuuid);
    /* if a bones pool digit is in use, it precedes the bonesid
       string and isn't recorded in the file */
    Sfo_char(nhfp, &c, "bones_count", 1);
    Sfo_char(nhfp, bonesid, "bonesid", (int) c);       /* DD.nnn */
    savefruitchn(nhfp);
    update_mlstmv(); /* update monsters for eventual restoration */
    savelev(nhfp, ledger_no(&u.uz));
    if (!commit_bonesfile(nhfp, &u.uz)) {
        /* as silent as above; the rest of the end of the game, the score
           and the log entries included, is still to come */
        Sprintf(whynot, "Cannot write bones: %.80s.", why_not_written());
        if (wizard)
            pline1(whynot);
        paniclog("savebones", whynot);
        return;
    }
    compress_bonesfile();
}

/* the game is about to end because of what getbones() has read: neither the
   next one nor this one, when it is recovered, must come upon that file
   again */
void
give_up_bones(void)
{
    if (bones_nhfp) {
        close_nhfile(bones_nhfp);
        bones_nhfp = (NHFILE *) 0;
        set_bonesfile_aside();
    }
}

#endif /* !SFCTOOL */

int
getbones(void)
{
    int ok;
    NHFILE *nhfp = (NHFILE *) 0;
    char c = 0, *bonesid,
         oldbonesid[40] = { 0 }; /* was [10]; more should be safer */
    char ancestor_nhuuid[SIZE(svn.nhuuid)];

#ifndef SFCTOOL
    if (discover) /* save bones files for real games */
        return 0;

    if (!flags.bones)
        return 0;
    /* wizard check added by GAN 02/05/87 */
    if (rn2(3) /* only once in three times do we find bones */
        && !wizard)
        return 0;
    if (no_bones_level(&u.uz))
        return 0;
#endif /* !SFCTOOL */

    nhfp = open_bonesfile(&u.uz, &bonesid);
    if (!nhfp)
        return 0;
    if (nhfp && nhfp->structlevel && nhfp->fd < 0)
        return 0;
    if (nhfp && nhfp->fieldlevel) {
        if (nhfp->style.deflt && !nhfp->fpdef)
        return 0;
    }

    /* until getlev() has started, a file that is no good can still be
       discarded; the player had nothing to do with what is wrong with it */
    program_state.reading_bonesfile = 1;
    bones_nhfp = nhfp;
    if (!bones_complete(nhfp)) {
        if (wizard)
            pline("Bones file \"%s\" is incomplete.", gb.bones);
        ok = FALSE;
    } else if (validate(nhfp, gb.bones, FALSE, 0) != SF_UPTODATE) {
        ok = FALSE;
    } else {
        ok = TRUE;
        if (wizard) {
            if (y_n("Get bones?") == 'n') {
                close_nhfile(nhfp);
                bones_nhfp = (NHFILE *) 0;
                compress_bonesfile();
                program_state.reading_bonesfile = 0;
                return 0;
            }
        }
        Sfi_char(nhfp, &ancestor_nhuuid[0], "ancestor-nhuuid",
                 sizeof ancestor_nhuuid);
        Sfi_char(nhfp, &c, "bones_count", 1); /* length incl. '\0' */
        if ((unsigned) c <= sizeof oldbonesid) {
            Sfi_char(nhfp, oldbonesid, "bonesid", (int) c);
            oldbonesid[sizeof oldbonesid - 1] = '\0';
        } else {
            /* oldbonesid[] stays empty, which is no level's id */
            if (wizard)
                debugpline2("Abandoning bones , %u > %u.",
                            (unsigned) c, (unsigned) sizeof oldbonesid);
        }
        if (strcmp(bonesid, oldbonesid) != 0) {
            /* somebody has renamed it; that is no reason to end the game of
               a hero who comes by, as vanilla's trickery() does */
            if (wizard)
                pline("This is bones level '%s', not '%s'!",
                      oldbonesid, bonesid);
            ok = FALSE;
        } else {
            struct monst *mtmp;

            getlev(nhfp, 0, 0);

            /* Note that getlev() now keeps tabs on unique
             * monsters such as demon lords, and tracks the
             * birth counts of all species just as makemon()
             * does.  If a bones monster is extinct or has been
             * subject to genocide, their mhpmax will be
             * set to the magic DEFUNCT_MONSTER cookie value.
             */
            for (mtmp = fmon; mtmp; mtmp = mtmp->nmon) {
                if (has_mgivenname(mtmp))
                    sanitize_name(MGIVENNAME(mtmp));
                if (mtmp->mhpmax == DEFUNCT_MONSTER) {
                    if (wizard) {
                        debugpline1("Removing defunct monster %s from bones.",
                                    mtmp->data->pmnames[NEUTRAL]);
                    }
                    /* the cookie has served its purpose; a dead monster's
                       max HP must stay sane too */
                    mtmp->mhpmax = 1;
                    mongone(mtmp);
                } else
                    /* to correctly reset named artifacts on the level */
                    resetobjs(mtmp->minvent, TRUE);
            }
            resetobjs(fobj, TRUE);
            resetobjs(svl.level.buriedobjlist, TRUE);
            fix_shop_damage();
        }
    }
    if (!ok && !wizard)
        pline("Discarding unusable bones; no need to panic...");
    close_nhfile(nhfp);
    bones_nhfp = (NHFILE *) 0;
    program_state.reading_bonesfile = 0;
    sanitize_engravings();

    if (wizard) {
        if (y_n("Unlink bones?") == 'n') {
            compress_bonesfile();
            if (ok)
                u.uroleplay.numbones++;
            return ok;
        }
    }
    if (!delete_bonesfile(&u.uz)) {
        /* When N games try to simultaneously restore the same
         * bones file, N-1 of them will fail to delete it
         * (the first N-1 under AmigaDOS, the last N-1 under UNIX).
         * So no point in a mysterious message for a normal event
         * -- just generate a new level for those N-1 games.
         */
        /* pline("Cannot unlink bones."); */
        return 0;
    }
    if (ok)
        u.uroleplay.numbones++;
    return ok;
}

#ifndef SFCTOOL

/* check whether current level contains bones from a particular player */
boolean
bones_include_name(const char *name)
{
    struct cemetery *bp;
    size_t len;
    char buf[BUFSZ];

    /* prepare buffer by appending terminal hyphen to name, to avoid partial
     * matches producing false positives */
    Strcpy(buf, name);
    Strcat(buf, "-");
    len = strlen(buf);

    for (bp = svl.level.bonesinfo; bp; bp = bp->next) {
        if (!strncmp(bp->who, buf, len))
            return TRUE;
    }

    return FALSE;
}

/* set the ghostly bit in a list of objects */
staticfn void
set_ghostly_objlist(struct obj *objchain)
{
    while (objchain) {
        objchain->ghostly = 1;
        objchain = objchain->nobj;
    }
}

/* This is called when a marked object from a bones file is picked-up.
   Some could result in a message, and the obj->ghostly flag is always
   cleared. obj->ghostly has no other usage at this time. */
void
fix_ghostly_obj(struct obj *obj)
{
    if (!obj->ghostly)
        return;
    switch(obj->otyp) {
        /* asymmetrical weapons */
        case BOW:
        case ELVEN_BOW:
        case ORCISH_BOW:
        case YUMI:
        case BOOMERANG:
            You("make adjustments to %s to suit your %s hand.",
                the(xname(obj)),
                URIGHTY ? "right" : "left");
            break;
        default:
            break;
    }
    obj->ghostly = 0;
}

void
newebones(struct monst *mtmp)
{
    if (!mtmp->mextra)
        mtmp->mextra = newmextra();
    if (!EBONES(mtmp)) {
        EBONES(mtmp) = (struct ebones *) alloc(
            sizeof (struct ebones));
        (void) memset((genericptr_t) EBONES(mtmp), 0,
                      sizeof (struct ebones));
        EBONES(mtmp)->parentmid = mtmp->m_id;
    }
}

/* this is not currently used */
void
free_ebones(struct monst *mtmp)
{
    if (mtmp->mextra && EBONES(mtmp)) {
        free((genericptr_t) EBONES(mtmp));
        EBONES(mtmp) = (struct ebones *) 0;
    }
}

#endif /* SFCTOOL */

/*bones.c*/
