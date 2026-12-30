/* $NHDT-Header: NetHack 5.0 monmove.c 2026/06/20_22:26:43 NetHack-5.0:1.286 $ */
/* Copyright (c) Stichting Mathematisch Centrum, Amsterdam, 1985. */
/*-Copyright (c) Michael Allison, 2006. */
/* NetHack may be freely redistributed.  See license for details. */

#include "hack.h"
#include "mfndpos.h"
#include "artifact.h"

staticfn void msg_mon_movement(struct monst *, coordxy, coordxy) NONNULLARG1;
staticfn void watch_on_duty(struct monst *);
staticfn int disturb(struct monst *);
staticfn void distfleeck(struct monst *, int *, int *, int *);
staticfn int m_arrival(struct monst *);
staticfn void mind_blast(struct monst *);
staticfn boolean holds_up_web(coordxy, coordxy);
staticfn int count_webbing_walls(coordxy, coordxy);
staticfn boolean soko_allow_web(struct monst *);
staticfn boolean mon_seeks_items(struct monst *) NONNULLARG1;
staticfn boolean likes_contents(struct monst *, struct obj *, coordxy,
                                coordxy) NONNULLARG12;
staticfn boolean m_search_items(struct monst *, coordxy *, coordxy *, int *,
                                int *, boolean *) NONNULLPTRS;
staticfn boolean m_item_in_reach(struct monst *, coordxy,
                                 coordxy) NONNULLARG1;
staticfn int postmov(struct monst *, struct permonst *, coordxy, coordxy, int,
                     unsigned, boolean, boolean, boolean,
                     boolean) NONNULLPTRS;
staticfn boolean m_leap_at_u(struct monst *) NONNULLARG1;
staticfn void m_worm_nomove(struct monst *) NONNULLARG1;
staticfn boolean mon_slowed_by_sewage(struct monst *);
staticfn boolean leppie_avoidance(struct monst *);
staticfn void leppie_stash(struct monst *);
staticfn boolean propellor_in_hand(struct monst *) NONNULLARG1;
staticfn boolean m_shoots_in_hand(struct monst *) NONNULLARG1;
staticfn boolean m_archer_closes_in(struct monst *) NONNULLARG1;
staticfn int m_balks_at_approaching(int, struct monst *);
staticfn boolean stuff_prevents_passage(struct monst *);
staticfn int vamp_shift(struct monst *, struct permonst *, boolean);
staticfn void maybe_spin_web(struct monst *);
staticfn int mon_pctload(struct monst *) NONNULLARG1;

/* a11y: give a message when monster moved */
staticfn void
msg_mon_movement(struct monst *mtmp, coordxy omx, coordxy omy)
{
    if (a11y.mon_movement && canspotmon(mtmp) && mtmp->mspotted) {
        coordxy nix = mtmp->mx, niy = mtmp->my;
        boolean n2u = next2u(nix, niy),
            close = !n2u && (distu(nix, niy) <= (BOLT_LIM * BOLT_LIM)),
            closer = !n2u && (distu(nix, niy) <= distu(omx, omy));

        pline_xy(nix, niy, "%s %s%s.", Monnam(mtmp),
                 vtense((char *) 0, locomotion(mtmp->data, "move")),
                 n2u ? " next to you"
                 : (close && closer) ? " closer"
                 : (close && !closer) ? " further away"
                 : " in the distance");
    }
}

/* monster has triggered trapped door lock or was present when it got
   triggered remotely (at door spot, door hit by zap); the same
   getdoortrap() varieties the hero faces, monster-targeted.
   Returns True if mtmp dies */
boolean
mb_trapped(
    struct monst *mtmp,
    boolean by_hand) /* True if the monster worked the knob/lock by hand */
{
    struct monst *save_exploder;
    coordxy mx = mtmp->mx, my = mtmp->my;
    int lvl = level_difficulty();
    int dmg = 0;

    switch (getdoortrap(mx, my)) {
    case HINGE_SCREECH:
        Soundeffect(se_screech, 60);
        if (!Deaf) {
            if (cansee(mx, my))
                pline_The("door hinges screech loudly.");
            else
                You_hear("a loud screech.");
        }
        wake_nearto(mx, my, 22 * lvl);
        mon_learns_traps(mtmp, TRAPPED_DOOR);
        return FALSE;
    case STATIC_SHOCK: {
        struct obj *gloves;
        boolean conduct;

        /* a doorknob trap only fires when the knob is handled by hand */
        if (!by_hand)
            return FALSE;
        gloves = which_armor(mtmp, W_ARMG);
        conduct = (gloves && is_metallic(gloves));
        /* monster elemental resistance fully negates (as in zhitm) */
        dmg = (resists_elec(mtmp) || defended(mtmp, AD_ELEC))
              ? 0 : rnd(lvl * 2);
        if (dmg > 0) {
            if (conduct)
                dmg += dmg / 2; /* metal gauntlets conduct: worse */
            else if (gloves)
                dmg /= 2; /* insulating gloves blunt the shock */
        }
        if (dmg > 0) {
            if (canseemon(mtmp))
                pline_mon(mtmp, "%s is zapped by a doorknob!", Monnam(mtmp));
            if (damage_mon(mtmp, dmg, AD_ELEC, FALSE)) {
                monkilled(mtmp, "", AD_ELEC);
                if (DEADMONSTER(mtmp))
                    return TRUE;
                /* will get here if lifesaved */
            }
        }
        mon_learns_traps(mtmp, TRAPPED_DOOR);
        return FALSE;
    }
    case WATER_BUCKET:
        if (cansee(mx, my)) {
            Soundeffect(se_splash, 60);
            pline("A bucket of water splashes down on %s!", mon_nam(mtmp));
        }
        water_damage_chain(mtmp->minvent, FALSE, (lvl / 5) + 1, FALSE);
        mon_learns_traps(mtmp, TRAPPED_DOOR);
        return FALSE;
    case ROCKFALL:
        if (cansee(mx, my)) {
            Soundeffect(se_boulder_drop, 60);
            You("see a tripwire snap!");
        }
        (void) drop_boulder_on_monster(mx, my, FALSE, FALSE);
        /* drop_boulder_on_monster returns True even when an amorphous
           monster takes no damage, so test liveness directly; the
           actual free is deferred to dmonsfree so the struct is safe
           to read. A survivor may have been relocated off its square,
           which is not death */
        if (DEADMONSTER(mtmp) || !mtmp->mx)
            return TRUE;
        mon_learns_traps(mtmp, TRAPPED_DOOR);
        return FALSE;
    case HOT_KNOB: {
        struct obj *gloves;

        /* a doorknob trap only fires when the knob is handled by hand */
        if (!by_hand)
            return FALSE;
        gloves = which_armor(mtmp, W_ARMG);
        /* monster elemental resistance fully negates (as in zhitm) */
        dmg = (resists_fire(mtmp) || defended(mtmp, AD_FIRE))
              ? 0 : rnd(lvl);
        if (gloves)
            dmg /= 2;
        if (canseemon(mtmp) && dmg > 0)
            pline_mon(mtmp, "%s is burned by a red-hot doorknob!",
                      Monnam(mtmp));
        if (gloves)
            (void) erode_obj(gloves, (char *) 0, ERODE_BURN, EF_GREASE);
        if (dmg > 0 && damage_mon(mtmp, dmg, AD_FIRE, FALSE)) {
            monkilled(mtmp, "", AD_FIRE);
            if (DEADMONSTER(mtmp))
                return TRUE;
            /* will get here if lifesaved */
        }
        mon_learns_traps(mtmp, TRAPPED_DOOR);
        return FALSE;
    }
    case FIRE_BLAST:
    default:
        /* parity with the hero's FIRE_BLAST: a real area explosion rather
           than single-target damage. explode() handles every victim
           (including this monster), per-target resistance, and death */
        dmg = rnd(5 + (lvl < 5 ? lvl : 2 + lvl / 2));
        /* a shattering metal or stone door throws more (and more
           damaging) shrapnel */
        if (hard_door(&levl[mx][my]))
            dmg *= 3;
        if (cansee(mx, my) && !Unaware) {
            Soundeffect(se_kaboom_door_explodes, 75);
            pline("KABOOM!!  The door was booby-trapped!");
        }
        if (!(mon_resists_stun(mtmp) || defended(mtmp, AD_STUN)
              || mon_wielding_artifact(mtmp, ART_TEMPEST)))
            mtmp->mstun = 1;
        save_exploder = ge.exploder;
        ge.exploder = mtmp;
        /* never the hero's zap: a monster-side type keeps it from being
           confined to an engulfer the hero is inside elsewhere, and
           keeps its floor effects from being blamed on the hero */
        explode(mx, my, BZ_M_SPELL(ZT_FIRE), dmg, TRAPPED_DOOR, EXPL_FIERY);
        ge.exploder = save_exploder;
        scatter(mx, my, dmg,
                VIS_EFFECTS | MAY_HIT | MAY_DESTROY | MAY_FRACTURE,
                (struct obj *) 0);
        wake_nearto(mx, my, 7 * 7);
        /* explode() inflicted the damage and any death; test liveness
           directly rather than inferring death from the map, since a
           survivor may have been relocated (the blast can melt ice out
           from under it and minliquid then moves it) */
        if (DEADMONSTER(mtmp) || !mtmp->mx)
            return TRUE;
        mon_learns_traps(mtmp, TRAPPED_DOOR);
        return FALSE;
    }
}

/* push coordinate x,y to mtrack, making monster remember where it was */
void
mon_track_add(struct monst *mtmp, coordxy x, coordxy y)
{
    int j;

    for (j = MTSZ - 1; j > 0; j--)
        mtmp->mtrack[j] = mtmp->mtrack[j - 1];
    mtmp->mtrack[0].x = x;
    mtmp->mtrack[0].y = y;
}

void
mon_track_clear(struct monst *mtmp)
{
    memset(mtmp->mtrack, 0, sizeof(mtmp->mtrack));
}

/* check whether a monster is carrying a locking/unlocking tool */
boolean
monhaskey(
    struct monst *mon,
    boolean for_unlocking) /* true => credit card ok, false => not ok */
{
    if (for_unlocking && m_carrying(mon, CREDIT_CARD))
        return TRUE;
    return m_carrying(mon, SKELETON_KEY) || m_carrying(mon, LOCK_PICK);
}

void
mon_yells(struct monst *mon, const char *shout)
{
    if (Deaf) {
        if (canspotmon(mon))
            /* Sidenote on "A watchman angrily waves her arms!"
             * Female being called watchman is correct (career name).
             */
            pline_mon(mon, "%s angrily %s %s %s!",
                Amonnam(mon),
                nolimbs(mon->data) ? "shakes" : "waves",
                mhis(mon),
                nolimbs(mon->data) ? mbodypart(mon, HEAD)
                                   : makeplural(mbodypart(mon, ARM)));
    } else {
        if (canspotmon(mon)) {
            pline_mon(mon, "%s yells:", Amonnam(mon));
        } else {
            /* Soundeffect(se_someone_yells, 75); */
            You_hear("someone yell:");
        }
        SetVoice(mon, 0, 80, 0);
        verbalize1(shout);
    }
}

/* can monster mtmp break boulders? */
boolean
m_can_break_boulder(struct monst *mtmp)
{
    /* peaceful monsters never break boulders; the Riders and any monster
       wielding a pick may break one every turn, the rest wait out the
       mbreakboulder cooldown (mspec_used is for monster spellcasting) */
    return (!mtmp->mpeaceful
            && (is_rider(mtmp->data)
                || (MON_WEP(mtmp) && is_pick(MON_WEP(mtmp)))
                || (!mtmp->mbreakboulder
                    && (is_dprince(mtmp->data)
                        || is_dlord(mtmp->data)
                        || mtmp->isshk
                        || mtmp->ispriest
                        || mtmp->data->msound == MS_LEADER
                        || mtmp->data->msound == MS_NEMESIS
                        || mtmp->data == &mons[PM_ORACLE]))));
}

/* monster mtmp breaks boulder at x,y */
void
m_break_boulder(struct monst *mtmp, coordxy x, coordxy y)
{
    struct obj *otmp;
    boolean using_pick = (MON_WEP(mtmp) && is_pick(MON_WEP(mtmp)));

    if (m_can_break_boulder(mtmp) && ((otmp = sobj_at(BOULDER, x, y)) != 0)) {
        if (mdistu(mtmp) < 4 * 4) {
            if (using_pick) {
                if (cansee(x, y)) {
                    if (canspotmon(mtmp))
                        set_msg_xy(mtmp->mx, mtmp->my);
                    pline("%s swings %s %s.", Monnam(mtmp), mhis(mtmp),
                          simpleonames(MON_WEP(mtmp)));
                } else if (!Deaf) {
                    You_hear("a crumbling sound.");
                }
            } else if (!Deaf) {
                if (canspotmon(mtmp))
                    set_msg_xy(mtmp->mx, mtmp->my);
                pline("%s %s %s.", Monnam(mtmp),
                      rn2(2) ? "mutters" : "whispers",
                      mtmp->ispriest ? "a prayer" : "an incantation");
            }
        }
        /* the Riders never tire; unique breakers (demon bosses, nemeses,
           quest leaders, the Oracle) recover far faster than the rest */
        if (!is_rider(mtmp->data)) {
            if (unique_corpstat(mtmp->data))
                mtmp->mbreakboulder += rn1(4, 2);
            else
                mtmp->mbreakboulder += rn1(20, 10);
        }
        if (cansee(x, y)) {
            set_msg_xy(x, y);
            pline_The("boulder falls apart.");
        }

        /* boulders pushed onto shop's boundary or free spot are cases where
           an item not in hero's inventory can have its unpaid flag set;
           if the boulder isn't already on the bill, don't charge for it */
        if (otmp->unpaid) {
            /* remove original from bill + add cloned copy to used-up bill */
            bill_dummy_object(otmp);
        }
        /* fracturing keeps otmp, changing its otyp from BOULDER to ROCK */
        fracture_rock(otmp);
    }
}

staticfn void
watch_on_duty(struct monst *mtmp)
{
    coordxy x, y;

    if (mtmp->mpeaceful && in_town(u.ux + u.dx, u.uy + u.dy)
        && mtmp->mcansee && m_canseeu(mtmp) && !rn2(3)) {
        if (Race_if(PM_DRAUGR) && !Upolyd) {
            mon_yells(mtmp, "Another zombie!  Attack!");
            (void) angry_guards(!!Deaf);
            stop_occupation();
            return;
        } else if (Role_if(PM_CONVICT) && !Upolyd) {
            mon_yells(mtmp, "Hey, you're the one from the wanted poster!");
            (void) angry_guards(!!Deaf);
            stop_occupation();
            return;
        }
        if (picking_lock(&x, &y) && IS_DOOR(levl[x][y].typ)
            && (levl[x][y].doormask & D_LOCKED)) {
            if (couldsee(mtmp->mx, mtmp->my)) {
                if (levl[x][y].looted & D_WARNED) {
                    mon_yells(mtmp, "Halt, thief!  You're under arrest!");
                    (void) angry_guards(!!Deaf);
                } else {
                    mon_yells(mtmp, "Hey, stop picking that lock!");
                    levl[x][y].looted |= D_WARNED;
                }
                stop_occupation();
            }
        } else if (is_digging()) {
            /* chewing, wand/spell of digging are checked elsewhere */
            watch_dig(mtmp, svc.context.digging.pos.x,
                      svc.context.digging.pos.y, FALSE);
        }
    }
}

/* move a monster; if a threat to busy hero, stop doing whatever it is */
int
dochugw(
    struct monst *mtmp,
    boolean chug) /* True: monster is moving;
                   * False: monster was just created or has teleported
                   * so perform stop-what-you're-doing-if-close-enough-
                   * to-be-a-threat check but don't move mtmp */
{
    coordxy x = mtmp->mx, y = mtmp->my; /* 'mtmp's location before dochug() */
    /* skip canspotmon() if occupation is Null */
    boolean already_saw_mon = (chug && go.occupation) ? canspotmon(mtmp) : 0;
    int rd = chug ? dochug(mtmp) : 0;

    /*
     * A similar check is in monster_nearby() in hack.c.
     * [The two checks have a lot of differences and chances are high
     * that some of those are unintentional.]
     */

    /* check whether hero notices monster and stops current activity */
    if (go.occupation && !rd
        /* monster is hostile and can attack (or hallu distorts knowledge) */
        && (Hallucination || (!mtmp->mpeaceful && !noattacks(mtmp->data)))
        /* it's close enough to be a threat */
        && mdistu(mtmp) <= (BOLT_LIM + 1) * (BOLT_LIM + 1)
        /* and either couldn't see it before, or it was too far away */
        && (!already_saw_mon || !couldsee(x, y)
            || distu(x, y) > (BOLT_LIM + 1) * (BOLT_LIM + 1))
        /* can see it now, or sense it and would normally see it */
        && canspotmon(mtmp) && couldsee(mtmp->mx, mtmp->my)
        /* monster isn't paralyzed or afraid (scare monster/Elbereth) */
        && mtmp->mcanmove && !onscary(u.ux, u.uy, mtmp))
        stop_occupation();

    return rd;
}

boolean
onscary(coordxy x, coordxy y, struct monst *mtmp)
{
    struct engr *ep;
    /* <0,0> is used by musical scaring, and by the fear effects that
     * have no location (scare monster being read, cause fear), to
     * check for the immunities below;
     * it doesn't care about scrolls or engravings or dungeon branch */
    boolean auditory_scare = (x == 0 && y == 0);

    /* creatures who are directly resistant to any type of scaring:
     * Rodney, lawful minions, Angels, Archangels, the Riders, the
     * branch bosses, player monsters, honey badgers, wolverines,
     * beholders, neothelids, anything that is mindless, humans,
     * unique creatures (they have ascended their base monster
     * instincts), berserk monsters, shopkeepers inside their own
     * shop, priests inside their own temple */
    if (mtmp->iswiz || is_lminion(mtmp) || mtmp->data == &mons[PM_ANGEL]
        || mtmp->data == &mons[PM_ARCHANGEL]
        || mtmp->data == &mons[PM_HONEY_BADGER]
        || mtmp->data == &mons[PM_BEHOLDER]
        || mtmp->data == &mons[PM_NEOTHELID]
        || mtmp->data == &mons[PM_WOLVERINE]
        || mtmp->data == &mons[PM_DIRE_WOLVERINE]
        || mindless(mtmp->data) || is_mplayer(mtmp->data)
        || is_rider(mtmp->data)
        || mtmp->isvecna || mtmp->isvlad || mtmp->isgking
        || mtmp->istalgath || mtmp->ismichael || mtmp->mberserk
        || mtmp->data->mlet == S_HUMAN || unique_corpstat(mtmp->data)
        || (mtmp->isshk && inhishop(mtmp))
        || (mtmp->ispriest && inhistemple(mtmp)))
        return FALSE;

    if (auditory_scare)
        return TRUE;

    /* should this still be true for defiled/molochian altars? */
    if (IS_ALTAR(levl[x][y].typ)
        && (racial_vampire(mtmp) || is_vampshifter(mtmp)))
        return TRUE;

    /* conflicted monsters ignore scary things on the floor */
    if (Conflict)
        return FALSE;

    /* the scare monster scroll doesn't have any of the below
     * restrictions, being its own source of power */
    if (sobj_at(SCR_SCARE_MONSTER, x, y))
        return TRUE;

    /*
     * Creatures who don't (or can't) fear a written Elbereth:
     * all the above plus shopkeepers (even if poly'd into non-human),
     * vault guards (also even if poly'd), blind or peaceful monsters,
     * humans and elves, minotaurs and elder minotaurs.
     *
     * If the player isn't actually on the square OR the player's image
     * isn't displaced to the square, no protection is being granted.
     *
     * Elbereth doesn't work in Gehennom, the Elemental Planes, or the
     * Astral Plane; the influence of the Valar only reaches so far.
     */
    return ((ep = sengr_at("Elbereth", x, y, TRUE)) != 0
            && (u_at(x, y)
                || (Displaced && mtmp->mux == x && mtmp->muy == y)
                || (ep->guardobjects && vobj_at(x, y)))
            && !(mtmp->isshk || mtmp->isgd || !mtmp->mcansee
                 || mtmp->mpeaceful
                 || mtmp->data == &mons[PM_MINOTAUR]
                 || mtmp->data == &mons[PM_ELDER_MINOTAUR]
                 || Inhell || In_endgame(&u.uz)));
}

/* regenerate lost hit points */
void
mon_regen(struct monst *mon, boolean digest_meal)
{
    boolean mon_orcus_wield = mon_wielding_artifact(mon, ART_WAND_OF_ORCUS);

    /* a withering monster does not heal at all; only the undead can
       regenerate in the Valley of the Dead; the Wand of Orcus
       suppresses regeneration for any wielder short of a demon prince */
    if (!mon->mwither && (!mon_orcus_wield || is_dprince(mon->data))
        && (!Is_valley(&u.uz) || is_undead(r_data(mon)))
        && (svm.moves % 20 == 0 || mon_prop(mon, REGENERATION)))
        healmon(mon, 1, 0);
    if (mon->mspec_used)
        mon->mspec_used--;
    if (mon->mbreath_attk)
        mon->mbreath_attk--;
    if (mon->mtk_attk)
        mon->mtk_attk--;
    if (mon->mbindtimer)
        mon->mbindtimer--;
    if (mon->mbreakboulder)
        mon->mbreakboulder--;
    if (mon->msummoned)
        mon->msummoned--;
    if (mon->msicktime)
        mon->msicktime--;
    if (mon->mdiseasetime)
        mon->mdiseasetime--;
    if (mon->mreflecttime)
        mon->mreflecttime--;
    if (mon->mbarkskintime)
        mon->mbarkskintime--;
    if (mon->mstoneskintime)
        mon->mstoneskintime--;
    if (mon->mentangletime)
        mon->mentangletime--;
    if (mon->mlevitatetime)
        mon->mlevitatetime--;
    if (mon->mjumptime)
        mon->mjumptime--;
    if (digest_meal) {
        if (mon->meating) {
            mon->meating--;
            if (mon->meating <= 0)
                finish_meating(mon);
        }
    }
}

/*
 * Possibly awaken the given monster.  Return a 1 if the monster has been
 * jolted awake.
 */
staticfn int
disturb(struct monst *mtmp)
{
    /*
     * + Ettins are hard to surprise.
     * + Nymphs, jabberwocks, and leprechauns do not easily wake up.
     *
     * Wake up if:
     *  in direct LOS                                           AND
     *  within 10 squares                                       AND
     *  not stealthy or (mon is an ettin and 9/10)              AND
     *  (mon is not a nymph, jabberwock, or leprechaun) or 1/50 AND
     *  Aggravate or mon is (dog or human) or
     *      (1/7 and mon is not mimicking furniture or object)
     */
    if (couldsee(mtmp->mx, mtmp->my) && mdistu(mtmp) <= 100
        && (!Stealth || (mtmp->data == &mons[PM_ETTIN] && rn2(10)))
        && (!(is_nymph(mtmp->data)
              || mtmp->data == &mons[PM_JABBERWOCK]
#if 0 /* DEFERRED */
              || mtmp->data == &mons[PM_VORPAL_JABBERWOCK]
#endif
              || mtmp->data->mlet == S_LEPRECHAUN) || !rn2(50))
        && (Aggravate_monster
            || (mtmp->data->mlet == S_DOG || mtmp->data->mlet == S_HUMAN)
            || (!rn2(7) && M_AP_TYPE(mtmp) != M_AP_FURNITURE
                && M_AP_TYPE(mtmp) != M_AP_OBJECT))) {
        wake_msg(mtmp, !mtmp->mpeaceful);
        mtmp->msleeping = 0;
        return 1;
    }
    return 0;
}

/* ungrab/expel held/swallowed hero; a rider's steed may be the one
   doing the holding */
void
release_hero(struct monst *mon)
{
    struct monst *holder = ustuck_self_or_steed(mon);

    if (holder) {
        if (u.uswallow) {
            expels(holder, holder->data, TRUE);
        } else if (!sticks(gy.youmonst.data)) {
            unstuck(holder); /* let go */
            You("get released!");
        }
    }
}

/* an intelligent monster carrying the Amulet of Yendor runs for an
   escape route rather than fight; mindless and animal monsters don't
   understand the Amulet's significance, and a priest in its temple
   guards the Amulet */
boolean
m_flees_with_amulet(struct monst *mtmp)
{
    return (mon_has_amulet(mtmp)
            && !mindless(mtmp->data) && !is_animal(mtmp->data)
            && !(mtmp->ispriest && inhistemple(mtmp)));
}

struct monst *
find_pmmonst(int pm)
{
    struct monst *mtmp = 0;

    if ((svm.mvitals[pm].mvflags & G_GENOD) == 0)
        for (mtmp = fmon; mtmp; mtmp = mtmp->nmon) {
            if (DEADMONSTER(mtmp))
                continue;
            if (mtmp->data == &mons[pm])
                break;
        }

    return mtmp;
}

/* killer bee 'mon' is on a spot containing lump of royal jelly 'obj' and
   will eat it if there is no queen bee on the level; return 1: mon died,
   0: mon ate jelly and lived; -1: mon didn't eat jelly to use its move */
int
bee_eat_jelly(struct monst *mon, struct obj *obj)
{
    int m_delay;
    struct monst *mtmp = find_pmmonst(PM_QUEEN_BEE);

    /* if there's no queen on the level, eat the royal jelly and become one */
    if (!mtmp) {
        m_delay = obj->blessed ? 3 : !obj->cursed ? 5 : 7;
        if (obj->quan > 1L)
            obj = splitobj(obj, 1L);
        if (canseemon(mon))
            pline_mon(mon, "%s eats %s.", Monnam(mon), an(xname(obj)));
        delobj(obj);

        if ((int) mon->m_lev < mons[PM_QUEEN_BEE].mlevel - 1)
            mon->m_lev = (uchar) (mons[PM_QUEEN_BEE].mlevel - 1);
        /* there should be delay after eating, but that's too much
           hassle; transform immediately, then have a short delay */
        (void) grow_up(mon, (struct monst *) 0);

        if (DEADMONSTER(mon))
            return 1; /* dead; apparently queen bees have been genocided */
        mon->mfrozen = m_delay, mon->mcanmove = 0;
        mon->mtimed_sleep = 0;
        return 0; /* bee used its move */
    }
    return -1; /* a queen is already present; ordinary bee hasn't moved yet */
}

/* gelatinous cube eats something from its inventory */
static int
gelcube_digests(struct monst *mtmp)
{
    struct obj *otmp = mtmp->minvent;

    if (mtmp->meating || !mtmp->minvent)
        return -1;

    while (otmp) {
        if (is_organic(otmp) && !otmp->oartifact
            && !is_mines_prize(otmp) && !is_soko_prize(otmp))
            break;
        otmp = otmp->nobj;
    }

    if (!otmp)
        return -1;

    mtmp->meating = eaten_stat(mtmp->meating, otmp);
    extract_from_minvent(mtmp, otmp, TRUE, TRUE);
    m_consume_obj(mtmp, otmp);
    /* used a move, or its last one: a pyrolisk egg blows up when eaten */
    return DEADMONSTER(mtmp) ? 1 : 0;
}

/* FIXME: gremlins don't flee from monsters wielding Sunsword or wearing
   gold dragon scales/mail, nor from gold dragons, only from the hero */
#define flees_light(mon) \
    ((mon)->data == &mons[PM_GREMLIN]                                     \
     && ((uwep && uwep->lamplit && artifact_light(uwep)                   \
          /* a drow's Staff of the Archmagi emits darkness */             \
          && !(wielding_artifact(ART_STAFF_OF_THE_ARCHMAGI)               \
               && !Upolyd && Race_if(PM_DROW)))                           \
         || (u.twoweap && uswapwep && uswapwep->lamplit                   \
             && artifact_light(uswapwep)                                  \
             && !(wielding_artifact(ART_STAFF_OF_THE_ARCHMAGI)            \
                  && !Upolyd && Race_if(PM_DROW)))                        \
         || (uarm && uarm->lamplit && artifact_light(uarm)                \
             && !(Is_dragon_armor(uarm)                                   \
                  && Dragon_armor_to_scales(uarm)                         \
                     == SHADOW_DRAGON_SCALES))                            \
         || (uarms && uarms->lamplit && artifact_light(uarms)))           \
     /* not applicable if mon can't see or hero isn't in line of sight */ \
     && mon->mcansee && couldsee(mon->mx, mon->my))                       \
     /* doesn't matter if hero is invisible--light being emitted isn't */

/* monster begins fleeing for the specified time, 0 means untimed flee
 * if first, only adds fleetime if monster isn't already fleeing
 * if fleemsg, prints a message about new flight, otherwise, caller should */
void
monflee(
    struct monst *mtmp,
    int fleetime,
    boolean first,
    boolean fleemsg)
{
    /* shouldn't happen; maybe warrants impossible()? */
    if (DEADMONSTER(mtmp))
        return;

    /* the mindless have nothing to be scared with, and unique
       monsters have risen above it */
    if (mindless(mtmp->data) || unique_corpstat(mtmp->data))
        return;

    if (mtmp == u.ustuck)
        release_hero(mtmp); /* expels/unstuck */

    if (!first || !mtmp->mflee) {
        /* don't lose untimed scare */
        if (!fleetime)
            mtmp->mfleetim = 0;
        else if (!mtmp->mflee || mtmp->mfleetim) {
            fleetime += (int) mtmp->mfleetim;
            /* ensure monster flees long enough to visibly stop fighting */
            if (fleetime == 1)
                fleetime++;
            mtmp->mfleetim = (unsigned) min(fleetime, 127);
        }
        if (!mtmp->mflee && fleemsg && canseemon(mtmp)
            && M_AP_TYPE(mtmp) != M_AP_FURNITURE
            && M_AP_TYPE(mtmp) != M_AP_OBJECT) {
            /* unfortunately we can't distinguish between temporary
               sleep and temporary paralysis, so both conditions
               receive the same alternate message */
            if (!mtmp->mcanmove || !mtmp->data->mmove) {
                pline_mon(mtmp, "%s seems to flinch.",
                          Adjmonnam(mtmp, "immobile"));
            } else if (flees_light(mtmp)) {
                if (Unaware) {
                    /* tell the player even if the hero is unconscious */
                    pline_mon(mtmp, "%s is frightened.", Monnam(mtmp));
                } else if (rn2(10) || Deaf) {
                    const char *lsrc;

                    /* name the item emitting the light: lit body armor
                       first (unless it is shadow dragon armor, which
                       gives off darkness), then a lit shield, then
                       whichever wielded weapon is lit */
                    if (uarm && uarm->lamplit && artifact_light(uarm)
                        && !(Is_dragon_armor(uarm)
                             && Dragon_armor_to_scales(uarm)
                                == SHADOW_DRAGON_SCALES))
                        lsrc = yname(uarm);
                    else if (uarms && uarms->lamplit && artifact_light(uarms))
                        lsrc = yname(uarms);
                    else if (uwep && uwep->lamplit && artifact_light(uwep))
                        lsrc = bare_artifactname(uwep);
                    else if (u.twoweap && uswapwep && uswapwep->lamplit
                             && artifact_light(uswapwep))
                        lsrc = bare_artifactname(uswapwep);
                    else
                        lsrc = "[its imagination?]";

                    pline_mon(mtmp, "%s flees from the painful light of %s.",
                          Monnam(mtmp), lsrc);
                } else {
                    SetVoice(mtmp, 0, 80, 0);
                    verbalize("Bright light!");
                }
            } else if (!rn2(5) && !Deaf && !mindless(mtmp->data)) {
                /* some scared monsters cry out, and the noise can
                   rouse whoever sleeps nearby */
                const char *verb = 0;

                switch (mtmp->data->msound) {
                case MS_SILENT:
                case MS_HISS:
                case MS_BUZZ:
                    /* no sound */
                    break;
                case MS_BARK:
                case MS_GROWL:
                    verb = (mtmp->data->mlet == S_FELINE) ? "yowl" : "howl";
                    break;
                case MS_TRUMPET:
                    verb = "trumpet";
                    break;
                default:
                    verb = growl_sound(mtmp);
                    break;
                }
                if (verb) {
                    struct monst *mtmp2;

                    pline_mon(mtmp, "%s %s in %s!", Monnam(mtmp),
                              vtense((char *) 0, verb),
                              rn2(2) ? "fear" : "terror");
                    /* check and see who was close enough to hear it */
                    for (mtmp2 = fmon; mtmp2; mtmp2 = mtmp2->nmon) {
                        if (DEADMONSTER(mtmp2))
                            continue;
                        if (dist2(mtmp->mx, mtmp->my, mtmp2->mx, mtmp2->my)
                            < 19 && !rn2(3))
                            mtmp2->msleeping = 0;
                    }
                }
            }
            if (mtmp->mcanmove)
                pline_mon(mtmp, "%s turns to flee.", Monnam(mtmp));
        }

        if (mtmp->data == &mons[PM_VROCK] && !mtmp->mspec_used) {
            mtmp->mspec_used = 75 + rn2(25);
            (void) create_gas_cloud(mtmp->mx, mtmp->my, 5, 8, mtmp);
        }

        mtmp->mflee = 1;
    }
    /* ignore recently-stepped spaces when made to flee */
    mon_track_clear(mtmp);
}

staticfn void
distfleeck(
    struct monst *mtmp,
    int *inrange, int *nearby, int *scared) /* output */
{
    int seescaryx, seescaryy;
    boolean sawscary = FALSE, bravegremlin = (rn2(5) == 0);

    *inrange = (dist2(mtmp->mx, mtmp->my, mtmp->mux, mtmp->muy)
                <= (BOLT_LIM * BOLT_LIM));
    *nearby = *inrange && monnear(mtmp, mtmp->mux, mtmp->muy);

    /* Note: if your image is displaced, the monster sees the Elbereth
     * at your displaced position, thus never attacking your displaced
     * position, but possibly attacking you by accident.  If you are
     * invisible, it sees the Elbereth at your real position, thus never
     * running into you by accident but possibly attacking the spot
     * where it guesses you are.
     */
    if (!mtmp->mcansee || (Invis && !mon_prop(mtmp, SEE_INVIS))) {
        seescaryx = mtmp->mux;
        seescaryy = mtmp->muy;
    } else {
        seescaryx = u.ux;
        seescaryy = u.uy;
    }

    sawscary = onscary(seescaryx, seescaryy, mtmp);
    if (*nearby && (sawscary
                    || (flees_light(mtmp) && !bravegremlin)
                    || (!mtmp->mpeaceful && in_your_sanctuary(mtmp, 0, 0)))) {
        *scared = 1;
        monflee(mtmp, rnd(rn2(7) ? 10 : 100), TRUE, TRUE);
        if (u.ualign.type == A_NONE && !svc.context.coward
            && sengr_at("Elbereth", seescaryx, seescaryy, TRUE)) {
            /* followers of Moloch aren't supposed
               to hide behind other gods */
            You_feel("like a coward.");
            svc.context.coward = TRUE; /* once per move */
            adjalign(-5);
            record_abuse_event(-5, ABUSE_COWARDICE);
        }
    } else
        *scared = 0;
}

#undef flees_light

/* perform a special one-time action for a monster; returns -1 if nothing
   special happened, 0 if monster uses up its turn, 1 if monster is killed */
staticfn int
m_arrival(struct monst *mon)
{
    mon->mstrategy &= ~STRAT_ARRIVE; /* always reset */

    return -1;
}

/* a mind flayer or neothelid unleashes a mind blast  */
staticfn void
mind_blast(struct monst *mtmp)
{
    struct monst *m2, *nmon = (struct monst *) 0;

    if (canseemon(mtmp))
        pline_mon(mtmp, "%s concentrates.", Monnam(mtmp));
    /* a mindless hero (or a draugr, whose mind is long gone) offers
       nothing for the psychic blast to lock on to; the blast still
       washes over everyone else */
    if (mindless(gy.youmonst.data) || Race_if(PM_DRAUGR))
        goto blast_others;
    if (mdistu(mtmp) > BOLT_LIM * BOLT_LIM) {
        You("sense a faint wave of psychic energy.");
        return;
    }
    pline("A wave of psychic energy pours over you!");
    if (mtmp->mpeaceful
        && (!Conflict || resist_conflict(mtmp))) {
        pline("It feels quite soothing.");
    } else if (maybe_polyd(is_illithid(gy.youmonst.data),
                           Race_if(PM_ILLITHID))) {
        Your("psionic abilities shield your brain.");
    } else if (!u.uinvulnerable) {
        int dmg;
        boolean m_sen = sensemon(mtmp);

        if (m_sen || (Blind_telepat && rn2(2)) || !rn2(10)) {
            /* hiding monsters are brought out of hiding when hit by
                a psychic blast, so do the same for hiding poly'd hero */
            if (u.uundetected) {
                u.uundetected = 0;
                newsym(u.ux, u.uy);
            } else if (U_AP_TYPE != M_AP_NOTHING
                        /* hero has no way to hide as monster but
                            check for that theoretical case anyway */
                        && U_AP_TYPE != M_AP_MONSTER) {
                gy.youmonst.m_ap_type = M_AP_NOTHING;
                gy.youmonst.mappearance = 0;
                newsym(u.ux, u.uy);
            }
            pline("It locks on to your %s!",
                    m_sen ? "telepathy"
                    : Blind_telepat ? "latent telepathy"
                    : "mind"); /* note: hero is never mindless */
            dmg = rnd(15);
            if (Half_spell_damage)
                dmg = (dmg + 1) / 2;
            losehp(dmg, "psychic blast", KILLED_BY_AN);
        }
    }
 blast_others:
    for (m2 = fmon; m2; m2 = nmon) {
        nmon = m2->nmon;
        if (DEADMONSTER(m2))
            continue;
        if (m2->mpeaceful == mtmp->mpeaceful)
            continue;
        if (mindless(m2->data))
            continue;
        if (m2 == mtmp)
            continue;
        if (is_illithid(m2->data))
            continue;
        if ((has_telepathy(m2) && (rn2(2) || m2->mblinded)) || !rn2(10)) {
            int dmg = rnd(15);

            /* wake it up first, to bring hidden monster out of hiding */
            wakeup(m2, FALSE);
            if (cansee(m2->mx, m2->my))
                pline("It locks on to %s.", mon_nam(m2));
            if (mon_arti_has_spfx(m2, SPFX_HSPDAM))
                dmg = (dmg + 1) / 2;
            damage_mon(m2, dmg, AD_DRIN, FALSE);
            if (DEADMONSTER(m2)) {
                if (mtmp->mtame)
                    set_pet_killer(mtmp);
                monkilled(m2, "", AD_DRIN);
            }
        }
    }
}

/* called every turn for each living monster on the map, and the hero;
   caller makes sure that we're not called for DEADMONSTER() */
void
m_everyturn_effect(struct monst *mtmp)
{
    boolean is_u = (mtmp == &gy.youmonst) ? TRUE : FALSE;
    coordxy x = is_u ? u.ux : mtmp->mx,
            y = is_u ? u.uy : mtmp->my;

    if (mtmp->data == &mons[PM_FOG_CLOUD]) {
        /* don't leave a vapor cloud if some other gas cloud is already
           present, or when flowing under closed doors so that visibility
           changes aren't mixed with messages about doing such */
        if (!closed_door(x, y) && !visible_region_at(x, y))
            create_gas_cloud(x, y, 1, 0, mtmp); /* harmless vapor */
    }
}

/* do whatever effects monster has after moving.
   called for both monsters and polyed hero.
   for hero, called after location changes,
   to prevent spam messages for hero getting enveloped in a cloud.
   for monsters, called before location changes,
   because monsters don't have "previous location" field */
void
m_postmove_effect(struct monst *mtmp)
{
    boolean is_u = (mtmp == &gy.youmonst) ? TRUE : FALSE;
    coordxy x = is_u ? u.ux0 : mtmp->mx,
            y = is_u ? u.uy0 : mtmp->my;

    /* Hezrous create clouds of stench. This does not cost a move. A
       monster's is laid by dochug(), every move; this is the hero's */
    if (is_u && mtmp->data == &mons[PM_HEZROU]) /* stench */
        create_gas_cloud(x, y, 1, 8, mtmp);
    else if (mtmp->data == &mons[PM_STEAM_VORTEX] && !mtmp->mcan)
        create_gas_cloud(x, y, 1, 0, mtmp); /* harmless vapor */
}

/* water, sewage and lava freeze under one with cold feet (mtmp, which
   may be the hero) standing on them: water turns to ice that will melt
   again, lava to solid floor. Returns TRUE if the square changed */
boolean
maybe_freeze_underfoot(struct monst *mtmp)
{
    struct rm *lev;
    struct monst *walker;
    boolean is_you = (mtmp == &gy.youmonst), was_lava, shallow = FALSE;
    coordxy x = is_you ? u.ux : mtmp->mx, y = is_you ? u.uy : mtmp->my;
    const char *liq;

    /* the terrain first: most squares are neither */
    if (!isok(x, y) || (!is_damp_terrain(x, y) && !is_lava(x, y)))
        return FALSE;
    lev = &levl[x][y];
    /* a wall of water or of lava is not a surface to freeze */
    if (IS_WATERWALL(lev->typ) || lev->typ == LAVAWALL)
        return FALSE;
    /* nothing freezes under one who is off the ground, by its own lift
       or by that of what it rides or carries */
    if (is_you) {
        if (Flying || Levitation || u.uswallow
            || (u.usteed && (!grounded(u.usteed->data)
                             || can_fly(u.usteed)
                             || can_levitate(u.usteed))))
            return FALSE;
    } else if (!grounded(mtmp->data) || mon_airborne(mtmp)
               || mon_steed_airborne(mtmp) || mon_rider_airborne(mtmp)
               || (mtmp == u.usteed && (Flying || Levitation))) {
        return FALSE;
    }
    if (!has_cold_feet(mtmp))
        return FALSE;

    was_lava = is_lava(x, y);
    liq = was_lava ? "lava" : is_sewage(x, y) ? "sewage" : "water";

    if (lev->typ == DRAWBRIDGE_UP) {
        /* the span is raised; what lies under it is kept in the mask */
        lev->drawbridgemask &= ~DB_UNDER;
        lev->drawbridgemask |= was_lava ? DB_FLOOR : DB_ICE;
    } else {
        /* remember what the ice was so that melting restores it; the
           terrain type says what is here, never the mask, whose bits
           are shared with the drawbridge's */
        shallow = (lev->typ == PUDDLE || lev->typ == SEWAGE);
        lev->icedpool = was_lava ? 0
                        : (lev->typ == POOL) ? ICED_POOL
                          : (lev->typ == PUDDLE) ? ICED_PUDDLE
                            : (lev->typ == SEWAGE) ? ICED_SEWAGE
                              : ICED_MOAT;
        lev->typ = was_lava ? ROOM : ICE;
        /* shallow water is too thin to bury anything under */
        if (!shallow)
            bury_objs(x, y);
    }
    maybe_unhide_at(x, y);
    newsym(x, y);

    /* a rider's steed is the one standing on it; the feet are named as
       the one with the cold feet has them */
    walker = (is_you && u.usteed) ? u.usteed : mtmp;
    if (is_you || canseemon(mtmp))
        Norep("The %s %s under %s %s.", hliquid(liq),
              was_lava ? "cools and solidifies" : "crackles and freezes",
              (walker == &gy.youmonst) ? "your"
                                       : s_suffix(y_monnam(walker)),
              makeplural(mbodypart(mtmp, FOOT)));

    if (!was_lava) {
        start_melt_ice_timeout(x, y, 0L);
        obj_ice_effects(x, y, TRUE);
    }
    if (is_you) {
        disp.botl = TRUE; /* the ice condition */
        if (u.uinwater) {
            /* the water the hero was in is gone */
            leave_vanished_water();
        } else if (u.utrap && u.utraptype == TT_LAVA) {
            /* so is the lava the hero was sinking into */
            reset_utrap(TRUE);
        }
    }
    return TRUE;
}

/* returns TRUE if monster is in sewage and should be slowed;
   handles all immunity checks for sewage movement penalty */
staticfn boolean
mon_slowed_by_sewage(struct monst *mtmp)
{
    struct permonst *mdat = mtmp->data;

    if (!is_sewage(mtmp->mx, mtmp->my))
        return FALSE;
    if (is_flyer(mdat) || is_floater(mdat)
        || is_clinger(mdat) || is_swimmer(mdat)
        || passes_walls(mdat) || can_levitate(mtmp) || can_fly(mtmp)
        || can_wwalk(mtmp) || defended(mtmp, AD_SLOW)
        || resists_slow(r_data(mtmp))
        /* the hero's or a monster rider's own lift carries a walking
           steed over it, and a flying or floating steed carries its
           rider */
        || ((mtmp == u.usteed) && (Flying || Levitation))
        || mon_rider_airborne(mtmp)
        || mon_steed_airborne(mtmp))
        return FALSE;
    return TRUE;
}

/* could mtmp step from where it is to a square next to where it thinks the
   hero is, with nobody in the way? */
boolean
m_can_close_in(struct monst *mtmp)
{
    struct mfndposdata mfp;
    coordxy mux = mtmp->mux, muy = mtmp->muy;
    int i, cnt;

    if (mtmp->mtrapped || mtmp->mentangled || mtmp->mflee
        || mtmp->ridden_by || is_stationary(mtmp->data))
        return FALSE;
    /* m_move() doesn't head for the hero with one of these */
    if (mtmp->mconf || !mtmp->mcansee || (mtmp->mpeaceful && !mtmp->isshk))
        return FALSE;

    cnt = mfndpos(mtmp, &mfp, mon_allowflags(mtmp));
    /* mfndpos() gives a displaced hero away to a monster next to them;
       just asking mustn't */
    mtmp->mux = mux, mtmp->muy = muy;
    for (i = 0; i < cnt; i++)
        if (!(mfp.info[i] & (ALLOW_U | ALLOW_M | ALLOW_MDISP))
            && dist2(mfp.poss[i].x, mfp.poss[i].y, mux, muy) < 3)
            return TRUE;
    return FALSE;
}

/* is the launcher that select_rwep() or select_missile() has just put in
   gp.propellor in mtmp's hand, or another one of its type? Which of two
   copies they name is partly a roll of the dice, and mon_wield_item()
   doesn't trade one for the other unless it is better */
staticfn boolean
propellor_in_hand(struct monst *mtmp)
{
    struct obj *mwep = MON_WEP(mtmp);

    return (boolean) (mwep && gp.propellor && !Is_pseudoobj(gp.propellor)
                      && gp.propellor->otyp == mwep->otyp);
}

/* is mtmp close enough to fight the hero hand to hand, with something to do
   it with, while shooting would take a launcher it doesn't have in hand?
   Then other monsters have to wait: drawing the launcher for one of them
   costs the move, and so does putting it away again for the hero, which
   dochug() does on the next one. A pet counts as a peaceful monster here:
   it fights the hero only under Conflict */
boolean
m_keeps_melee_weapon(struct monst *mtmp)
{
    if ((mtmp->mpeaceful && !Conflict)
        || !attacktype(mtmp->data, AT_WEAP)
        /* the same reach as in dochug() */
        || dist2(mtmp->mx, mtmp->my, mtmp->mux, mtmp->muy) > 8)
        return FALSE;
    /* select_missile() sets gp.propellor */
    if (!select_missile(mtmp) || !gp.propellor || Is_pseudoobj(gp.propellor)
        || propellor_in_hand(mtmp))
        return FALSE;
    if (!monnear(mtmp, mtmp->mux, mtmp->muy) && !m_can_close_in(mtmp))
        return FALSE;
    return (boolean) (select_hwep(mtmp) != 0);
}

/* is mtmp holding a launcher with something to shoot, and wouldn't it draw
   anything else (a polearm, an aklys) for an attack from a distance? */
staticfn boolean
m_shoots_in_hand(struct monst *mtmp)
{
    /* nothing is thrown or shot on the Rogue level, see mattacku() */
    if (Is_rogue_level(&u.uz) || !m_has_launcher_and_ammo(mtmp))
        return FALSE;
    /* select_rwep() sets gp.propellor */
    return (boolean) (select_rwep(mtmp) != 0 && gp.propellor
                      && (Is_pseudoobj(gp.propellor)
                          || propellor_in_hand(mtmp)));
}

/* is the hero a step short of being next to an archer that could fight hand
   to hand as well? It doesn't back away then: it shoots a hero who has just
   moved and steps up to one who hasn't, launcher in hand, and dochug() has
   it draw the other weapon once the hero is next to it. One without such a
   weapon, or that can't step up, keeps its distance */
staticfn boolean
m_archer_closes_in(struct monst *mtmp)
{
    struct obj *hwep;

    if (dist2(mtmp->mx, mtmp->my, mtmp->mux, mtmp->muy) > 8
        || monnear(mtmp, mtmp->mux, mtmp->muy)
        || !m_shoots_in_hand(mtmp))
        return FALSE;
    /* it can't let go of a cursed launcher, and an artifact one is
       select_hwep()'s pick too */
    if ((mwelded(MON_WEP(mtmp)) && mtmp->data != &mons[PM_INFIDEL])
        || (hwep = select_hwep(mtmp)) == 0 || is_launcher(hwep))
        return FALSE;
    return m_can_close_in(mtmp);
}

/* returns 1 if monster died moving, 0 otherwise */
/* The whole dochugw/m_move/distfleeck/mfndpos section is serious spaghetti
 * code. --KAA
 */
int
dochug(struct monst *mtmp)
{
    struct permonst *mdat;
    int status = MMOVE_NOTHING;
    int inrange, nearby, scared, res;
    struct obj *otmp;
    boolean panicattk = FALSE;
    boolean held_fire = FALSE; /* the ranged scan held its fire at you */
    boolean innate_ranged; /* has breath, spit, gaze or the like ready */

    /*
     * PHASE ONE: Pre-movement adjustments
     */

    mdat = mtmp->data;

    if (mtmp->mstrategy & STRAT_ARRIVE) {
        res = m_arrival(mtmp);
        if (res >= 0)
            return res;
    }
    /* check for waitmask status change */
    if ((mtmp->mstrategy & STRAT_WAITFORU)
        && (m_canseeu(mtmp) || mtmp->mhp < mtmp->mhpmax))
        mtmp->mstrategy &= ~STRAT_WAITFORU;

    /* update quest status flags */
    quest_stat_check(mtmp);

    if (!mtmp->mcanmove || (mtmp->mstrategy & STRAT_WAITMASK)) {
        if (Hallucination)
            newsym(mtmp->mx, mtmp->my);
        if (mtmp->mcanmove && (mtmp->mstrategy & STRAT_CLOSE)
            && !mtmp->msleeping && monnear(mtmp, u.ux, u.uy)) {
            if (mtmp->data == &mons[PM_LUCIFER]) {
                if (Role_if(PM_INFIDEL))
                    com_pager("lucifer_demand_idol");
                else
                    com_pager("lucifer_demand_amulet");
                mtmp->mstrategy &= ~STRAT_WAITMASK;
            } else {
                quest_talk(mtmp); /* give the leaders a chance to speak */
            }
        }
        return 0;             /* other frozen monsters can't do anything */
    }

    /* a ridden steed follows its rider: it takes the rider's attitude
       and wakes once the rider is up and able to act, even when the
       rider fights in place and never runs update_monsteed() */
    if (mtmp->ridden_by) {
        struct monst *rider = get_mon_rider(mtmp);

        if (rider && !DEADMONSTER(rider)) {
            if (!mtmp->mtame && mtmp->mpeaceful != rider->mpeaceful) {
                mtmp->mpeaceful = rider->mpeaceful;
                set_malign(mtmp);
            }
            if (!helpless(rider)) {
                wake_msg(mtmp, FALSE);
                mtmp->msleeping = 0;
            }
        }
    }

    /* there is a chance we will wake it */
    if (mtmp->msleeping && !disturb(mtmp)) {
        if (Hallucination)
            newsym(mtmp->mx, mtmp->my);
        return 0;
    }

    /* not frozen or sleeping: wipe out texts written in the dust */
    wipe_engr_at(mtmp->mx, mtmp->my, 1, FALSE);

    /* special snark code: a snark next to the hero may turn out to be
       a boojum (one in three, fixed by m_id), and the boojum takes
       over the rest of the snark's move */
    if (mdat == &mons[PM_SNARK] && mdistu(mtmp) <= 2
        && mtmp->m_id % 3 < 1) {
        coordxy sx = mtmp->mx, sy = mtmp->my;
        struct monst *boojum;

        mongone(mtmp);
        /* adjacent-ok: should anything be left on the snark's square
           (a rider it carried), the boojum appears beside it */
        boojum = makemon(&mons[PM_BOOJUM], sx, sy,
                         MM_NOMSG | MM_ADJACENTOK);
        if (!boojum)
            return 1; /* the snark simply vanished away */
        mtmp = boojum;
        mdat = mtmp->data; /* refresh cached permonst */
        if (canseemon(mtmp))
            pline_mon(mtmp, "Oh, no, this Snark is a Boojum!");
    }

    /* confused monsters get unconfused with small probability */
    if (mtmp->mconf && !rn2(50))
        mtmp->mconf = 0;

    /* stunned monsters get un-stunned with larger probability */
    if (mtmp->mstun && !rn2(10))
        mtmp->mstun = 0;

    /* a monster that is turning to stone cures itself if it can: a
       spell, or something it carries to eat or drink */
    if (mtmp->mstone && munstone(mtmp, mtmp->mstonebyu)) {
        mtmp->mstone = 0;
        return 1; /* this is its move */
    }

    /* sewage slow effect - purely position-based */
    if (mon_slowed_by_sewage(mtmp))
        mon_adjust_speed(mtmp, -2, (struct obj *) 0);
    else
        mon_adjust_speed(mtmp, 3, (struct obj *) 0);

    /* being in midair where gravity is still in effect can be lethal;
       a flying or floating steed carries its rider, and the hero's or a
       monster rider's own flight or levitation carries its steed */
    if (is_open_air(mtmp->mx, mtmp->my)
        && !(is_flyer(mdat) || is_floater(mdat) || can_levitate(mtmp)
             || can_fly(mtmp) || is_clinger(mdat)
             || ((mtmp == u.usteed) && (Flying || Levitation))
             || mon_rider_airborne(mtmp)
             || mon_steed_airborne(mtmp))) {
        if (canseemon(mtmp))
            pline_mon(mtmp, "%s plummets several thousand feet to %s death.",
                      Monnam(mtmp), mhis(mtmp));
        /* no corpse or objects as both are now several thousand feet down */
        mongone(mtmp);
        return 1;
    }

    /* Some monsters teleport. Teleportation costs a turn. */
    if (mtmp->mflee && !rn2(40) && mon_prop(mtmp, TELEPORT) && !mtmp->iswiz
        && !noteleport_level(mtmp)) {
        if (rloc(mtmp, RLOC_MSG) && !mon_lost_in_rloc(mtmp))
            leppie_stash(mtmp);
        /* a trap where a trapped one landed can kill it or carry it off
           the level */
        return mon_lost_in_rloc(mtmp) ? 1 : 0;
    }

    /* water or lava under cold feet freezes, also for one that got here
       without walking */
    (void) maybe_freeze_underfoot(mtmp);

    /* some monsters have special abilities */
    m_respond(mtmp);
    if (DEADMONSTER(mtmp))
        return 1; /* m_respond gaze can kill medusa */

    /* fleeing monsters might regain courage */
    if (mtmp->mflee && !mtmp->mfleetim && mtmp->mhp == mtmp->mhpmax
        && !rn2(25))
        mtmp->mflee = 0;

    /* Cease conflict-induced swallow/grab if conflict has ended. Releasing
       the hero in this way uses up the monster's turn. */
    if (mtmp == u.ustuck && mtmp->mpeaceful && !mtmp->mconf && !Conflict) {
        release_hero(mtmp);
        return 0;
    }

    /*
     * PHASE TWO: Special Movements and Actions
     */

    /* The monster decides where it thinks you are. This call to set_apparxy()
       must be done after you move and before the monster does. The
       set_apparxy() call in m_move() doesn't suffice since the variables
       inrange, etc. all depend on stuff set by set_apparxy().
     */
    set_apparxy(mtmp);

    /* Monsters that want to acquire things may teleport, so do it before
       inrange is set. This costs a turn only if mstate is set.  */
    /* The Amulet prevents teleportation - skip covetous tactics */
    if (is_covetous(mdat) && !mon_has_amulet(mtmp)) {
        int tactics_result = tactics(mtmp);

        /* the close-range arm dispatches into m_move; 2 = died,
           3 = spent its whole action */
        if (tactics_result >= 2)
            return (tactics_result == 2) ? 1 : 0;
        /* tactics -> mnexto -> deal_with_overcrowding; a pending
           terrain-effect bit alone doesn't mean it left the map */
        if ((mtmp->mstate & ~TERRAIN_FALLOUT_MASK) != 0)
            return 0;
        set_apparxy(mtmp);
        /* tactics teleports can fire a polymorph trap and change
           mtmp's form; refresh the cached permonst */
        mdat = mtmp->data;
    }

    /* check distance and scariness of attacks */
    distfleeck(mtmp, &inrange, &nearby, &scared);

    /* search for and potentially use defensive or miscellaneous items. */
    if (find_defensive(mtmp, FALSE)) {
        if (use_defensive(mtmp) != 0)
            return 1;
        mdat = mtmp->data; /* the item used may have changed its form */
    } else if (find_misc(mtmp)) {
        if (use_misc(mtmp) != 0)
            return 1;
        mdat = mtmp->data;
    }

    /* Demonic Blackmail! (prison guards share MS_BRIBE for their own
       gold demands and must not act as blackmailing demons) */
    if (nearby && mdat->msound == MS_BRIBE && mtmp->mpeaceful && !mtmp->mtame
        && !u.uswallow && monsndx(mdat) != PM_PRISON_GUARD) {
        /* STRAT_APPEARMSG doubles as the one-shot bribe-offer
           tracker; once it is spent the demon lets the hero pass
           without further demands */
        if (mtmp->mstrategy & STRAT_APPEARMSG) {
            if (mtmp->mux != u.ux || mtmp->muy != u.uy) {
                pline("%s whispers at thin air.",
                      cansee(mtmp->mux, mtmp->muy) ? Monnam(mtmp) : "It");
                mtmp->mstrategy &= ~STRAT_APPEARMSG;

                if (is_demon(raceptr(&gy.youmonst))) {
                    /* "Good hunting, brother" */
                    if (!covetous_noteleport(mtmp))
                        (void) rloc(mtmp, RLOC_MSG);
                    /* rloc can fire mintrap at the destination and
                       kill mtmp or carry it off the level; stop before
                       later code derefs it */
                    if (mon_lost_in_rloc(mtmp))
                        return 1;
                } else {
                    mtmp->minvis = mtmp->perminvis = 0;
                    /* Why?  For the same reason in real demon talk */
                    if (canseemon(mtmp))
                        set_msg_xy(mtmp->mx, mtmp->my);
                    pline("%s gets angry!", Amonnam(mtmp));
                    mtmp->mpeaceful = 0;
                    set_malign(mtmp);
                    /* visible now, and no longer peaceful */
                    newsym(mtmp->mx, mtmp->my);
                    /* since no way is an image going to pay it off */
                }
            } else if (demon_talk(mtmp))
                return 1; /* you paid it off */
        } else { /* either let the player pass, or pacified somehow */
            if (!covetous_noteleport(mtmp))
                (void) rloc(mtmp, RLOC_MSG); /* either way no bribe demands */
            /* rloc can fire mintrap at the destination and kill mtmp
               or carry it off the level */
            if (mon_lost_in_rloc(mtmp))
                return 1;
            return 0;
        }
    }

    /* Prison guard extortion */
    if (nearby && (monsndx(mdat) == PM_PRISON_GUARD) && !mtmp->mpeaceful
        && !mtmp->mtame && !u.uswallow && (!mtmp->mspec_used)) {
        long gdemand = 500 * u.ulevel;
        long goffer = 0;

        if (!money_cnt(gi.invent)) { /* can't bribe with no money */
            mtmp->mspec_used = 1000;
            return 0;
        }

        pline("%s demands %ld %s to avoid re-arrest.", Amonnam(mtmp),
              gdemand, currency(gdemand));
        if ((goffer = bribe(mtmp, "How much will you offer?")) >= gdemand) {
            SetVoice(mtmp, 0, 80, 0);
            verbalize("Good.  Now beat it, scum!");
            mtmp->mpeaceful = 1;
            set_malign(mtmp);
            newsym(mtmp->mx, mtmp->my); /* enable peaceful glyph */
        } else {
            pline("I said %ld!", gdemand);
            mtmp->mspec_used = 1000;
        }
    }

    /* the watch will look around and see if you are up to no good :-) */
    if (is_watch(mdat)) {
        watch_on_duty(mtmp);
    /* mind flayers and neothelids can make psychic attacks! */
    } else if ((is_mind_flayer(mdat) || mdat == &mons[PM_NEOTHELID])
               && !rn2(20)) {
        mind_blast(mtmp);
        set_apparxy(mtmp);
        distfleeck(mtmp, &inrange, &nearby, &scared);
    }

    /* ghosts prefer turning invisible instead of moving if they can */
    if (mdat == &mons[PM_GHOST] && !mtmp->mpeaceful && !mtmp->mcan
        && !mtmp->mspec_used && !mtmp->minvis) {
        boolean sawit = canseemon(mtmp);
        /* store the monster's name as we see it now; afterwards it
           would read "The invisible Foo's ghost fades from view" */
        char nam[BUFSZ];

        Strcpy(nam, Monnam(mtmp));
        mtmp->minvis = 1;
        if (sawit && !canseemon(mtmp)) {
            pline("%s fades from view.", nam);
            newsym(mtmp->mx, mtmp->my);
        } else if (sawit && See_invisible) {
            pline("%s turns even more transparent.", nam);
            newsym(mtmp->mx, mtmp->my);
        }
        return 0;
    }

    /* drow have the innate ability to cast an aura of darkness
       around themselves, and will use it if surrounded by light */
    if (!rn2(10) && racial_drow(mtmp)
        && !mtmp->mpeaceful /* shopkeepers/temple priests */
        && !is_undead(mdat) /* drow mummies/zombies */
        && !spot_is_dark(mtmp->mx, mtmp->my)) {
        if (canseemon(mtmp))
            pline_mon(mtmp, "%s invokes an aura of darkness.",
                      Monnam(mtmp));
        litroom(FALSE, TRUE, (struct obj *) 0, mtmp->mx, mtmp->my);
        return 0;
    }

    /* aasimar have the innate ability to cast an aura of light
       around themselves, and will use it if surrounded by darkness */
    if (!rn2(10) && racial_aasimar(mtmp)
        && !mtmp->mpeaceful
        && !is_undead(mdat)
        && spot_is_dark(mtmp->mx, mtmp->my)) {
        if (canseemon(mtmp))
            pline_mon(mtmp, "%s invokes an aura of light.",
                      Monnam(mtmp));
        litroom(TRUE, TRUE, (struct obj *) 0, mtmp->mx, mtmp->my);
        /* a drow or other light-hating hero caught within the
           aura is harmed, just like a wand/scroll/spell of light */
        if (u_in_litroom_area(mtmp->mx, mtmp->my))
            (void) lightdamage((struct obj *) 0, mtmp, FALSE, 5);
        return 0;
    }

    /* If monster is nearby you, and has to wield a weapon, do so.  This
     * costs the monster a move, of course.
     */
    if ((!mtmp->mpeaceful || Conflict) && inrange
        && dist2(mtmp->mx, mtmp->my, mtmp->mux, mtmp->muy) <= 8
        && attacktype(mdat, AT_WEAP)) {
        struct obj *mw_tmp;

        /* The scared check is necessary.  Otherwise a monster that is
         * one square near the player but fleeing into a wall would keep
         * switching between pick-axe and weapon.  If monster is stuck
         * in a trap, prefer ranged weapon (wielding is done in thrwmu).
         * This may cost the monster an attack, but keeps the monster
         * from switching back and forth if carrying both.
         */
        mw_tmp = MON_WEP(mtmp);
        if (!(scared && mw_tmp && is_pick(mw_tmp))
            /* a wielded polearm stays wielded; switching to a
               hand-to-hand weapon here would oscillate */
            && !(mw_tmp && is_pole(mw_tmp))
            && mtmp->weapon_check == NEED_WEAPON
            && !((mtmp->mtrapped || mtmp->mentangled
                  || is_stationary(mdat))
                 && !nearby && select_rwep(mtmp))
            /* an archer keeps its bow until you are next to it, or
               thrwmu() would have to draw it again whenever you step back;
               one that would draw something else for an attack from here
               does so only when it can't step up to you (bars, water) */
            && !(!nearby && m_has_launcher_and_ammo(mtmp)
                 && (m_shoots_in_hand(mtmp) || !m_can_close_in(mtmp)))) {
            mtmp->weapon_check = NEED_HTH_WEAPON;
            if (mon_wield_item(mtmp) != 0)
                return 0;
        }
    }

    /* Mind flayers may use telekinesis at range */
    if (is_mind_flayer(mdat) && !mtmp->mtk_attk
        && mtmp->mlstmv != svm.moves && rn2(3)) {
        if (m_dotelekinesis(mtmp))
            return 0;
    }

    /* Look for other monsters to fight (at a distance). Intelligent
       monsters with Amulet of Yendor skip ranged attacks - escape.
       Exception: priests in their temple guard the Amulet.
       Pets skip this scan entirely; their ranged combat runs inside
       dog_move where the petstrat orders, acceptable_pet_target and
       friendly-fire gates all apply */
    innate_ranged = (((attacktype(mdat, AT_BREA) || attacktype(mdat, AT_SPIT))
                      && !mtmp->mbreath_attk)
                     || (((attacktype(mdat, AT_GAZE)
                           && mdat != &mons[PM_MEDUSA])
                          || attacktype(mdat, AT_SCRE)
                          || (attacktype(mdat, AT_MAGC)
                              && (attacktype_fordmg(mdat, AT_MAGC,
                                                    AD_ANY)->adtyp
                                  <= AD_LOUD)))
                         && !mtmp->mspec_used));
    if (!mtmp->mtame && !m_flees_with_amulet(mtmp)
        && (innate_ranged
            /* a polearm doesn't count: the hero is too close for this scan
               when one is in reach, and it never works on a monster */
            || (attacktype(mdat, AT_WEAP) && select_missile(mtmp) != 0)
            || find_offensive(mtmp))
        && mtmp->mlstmv != svm.moves) {
        struct monst *mtmp2 = mfind_target(mtmp);

        /* mattackm() uses no wands or other items, so having one is no
           reason to go for another monster here; without a spell, a
           missile or a look for it the move would be wasted; an archer
           that can fight the hero hand to hand does that first */
        if (mtmp2 && mtmp2 != &gy.youmonst && !innate_ranged
            && (m_keeps_melee_weapon(mtmp) || m_archer_closes_in(mtmp)
                || (!attacktype(mdat, AT_MAGC) && !attacktype(mdat, AT_GAZE)
                    && !attacktype(mdat, AT_SCRE)
                    && !(attacktype(mdat, AT_WEAP)
                         && select_missile(mtmp)))))
            mtmp2 = (struct monst *) 0;

        /* the > value is important here - if it's not just right,
           the attacking monster can get stuck in a loop switching
           back and forth between its melee weapon and launcher; an
           archer that has its launcher in hand and keeps it is safe */
        if (mtmp2 && mtmp2 != mtmp
            && (mtmp2 != &gy.youmonst
                || dist2(mtmp->mx, mtmp->my, mtmp->mux, mtmp->muy) > 8
                /* a hero who stands still gets it hand to hand instead */
                || (u.umoved && m_archer_closes_in(mtmp)))) {
            if (mtmp2 == &gy.youmonst) {
                /* mattacku() returns nonzero only when the attacker died */
                res = mattacku(mtmp) ? M_ATTK_AGR_DIED : M_ATTK_MISS;
            } else {
                /* mattackm()'s between-attacks re-check reads bhitpos */
                gb.bhitpos.x = mtmp2->mx, gb.bhitpos.y = mtmp2->my;
                gn.notonhead = FALSE;
                res = mattackm(mtmp, mtmp2);
            }
            if (res & M_ATTK_AGR_DIED)
                return 1; /* oops */

            /* a thrower that held its fire at a hero walking away moves
               instead; that was its ranged attack for the move */
            if (mtmp2 == &gy.youmonst && gm.mheld_fire && u.umoved
                && !m_next2u(mtmp)
                /* a digger holding a launcher that steps into rock would
                   swap pick and launcher every move; this close to you, on
                   open ground, it doesn't dig, see mon_allowflags() */
                && !(racial_tunnels(mtmp) && racial_needspick(mtmp)
                     && MON_WEP(mtmp) && is_launcher(MON_WEP(mtmp))
                     && dist2(mtmp->mx, mtmp->my,
                              mtmp->mux, mtmp->muy) > 8))
                held_fire = TRUE;
            else
                return 0; /* that was our move for the round */
        }
    }

    /* check to see if we should stash something; monsters with the
       Amulet skip stashing */
    if (!mon_has_amulet(mtmp) && m_stash_items(mtmp, FALSE))
        return 0;

    /*
     * PHASE THREE: Now the actual movement phase
     */

    /* A killer bee may eat honey in order to turn into a queen bee,
       costing it a move. */
    if (mdat == &mons[PM_KILLER_BEE]
        /* could be smarter and deliberately move to royal jelly, but
           then we'd need to scan the level for queen bee in advance;
           avoid that overhead and rely on serendipity... */
        && (otmp = sobj_at(LUMP_OF_ROYAL_JELLY, mtmp->mx, mtmp->my)) != 0
        && (res = bee_eat_jelly(mtmp, otmp)) >= 0)
        return res;

    if (mdat == &mons[PM_GELATINOUS_CUBE]
        && (res = gelcube_digests(mtmp)) >= 0)
        return res;

    /* a hezrou's stench hangs over its own square every move, whether
       or not it then goes anywhere */
    if (mtmp->data == &mons[PM_HEZROU])
        create_gas_cloud(mtmp->mx, mtmp->my, 1, 8, mtmp);

    /* A monster that passes the following checks has the opportunity
       to move. Movement itself is handled by the m_move() function. */
    if (!nearby || mtmp->mflee || scared || mtmp->mconf || mtmp->mstun
        || (mtmp->minvis && !rn2(3))
        || (mdat->mlet == S_LEPRECHAUN && !findgold(gi.invent, FALSE)
            && (findgold(mtmp->minvent, FALSE) || rn2(2)))
        || (is_wanderer(mdat) && !rn2(4)) || (Conflict && !mtmp->iswiz)
        || is_skittish(mdat) || (!mtmp->mcansee && !rn2(4))
        || mtmp->mpeaceful
        /* an Amulet carrier next to the hero moves off rather than
           stand and fight */
        || m_flees_with_amulet(mtmp)) {

        /* Possibly cast an undirected spell if not attacking you */
        /* note that most of the time castmu() will pick a directed
           spell and do nothing, so the monster moves normally */
        /* arbitrary distance restriction to keep monster far away
           from you from having cast dozens of sticks-to-snakes
           or similar spells by the time you reach it */
        if (!mtmp->mspec_used
            && dist2(mtmp->mx, mtmp->my, u.ux, u.uy) <= 49) {
            struct attack *a, *mattk;

            mattk = has_erac(mtmp) ? ERAC(mtmp)->mattk : mdat->mattk;
            for (a = &mattk[0]; a < &mattk[NATTK]; a++) {
                if (a->aatyp == AT_MAGC
                    && (a->adtyp == AD_SPEL || a->adtyp == AD_CLRC)) {
                    int cres = castmu(mtmp, a, FALSE, FALSE);

                    /* an area spell centered near the caster can
                       catch the caster in its own blast */
                    if (cres & M_ATTK_AGR_DIED)
                        return 1;
                    if (cres & M_ATTK_HIT) {
                        /* skittish casters keep moving after a
                           successful cast; others stop here */
                        if (!is_skittish(mdat))
                            status = MMOVE_DONE; /* bypass m_move() */
                        break;
                    }
                }
            }
        }

        if (!status)
            status = m_move(mtmp, 0);
        /* a polymorph trap or polymorph food during the move can
           change the monster's form; refresh the cached permonst */
        mdat = mtmp->data;
        /* drag a monster steed along to wherever its rider ended up */
        update_monsteed(mtmp);
        /* a steed carrying a monster rider is off the map on purpose */
        if (mon_offmap(mtmp) && !mtmp->ridden_by)
            return 1;
        if (status != MMOVE_DIED) {
            /* update sewage slow after movement for next turn */
            if (mon_slowed_by_sewage(mtmp))
                mon_adjust_speed(mtmp, -2, (struct obj *) 0);
            else
                mon_adjust_speed(mtmp, 3, (struct obj *) 0);
            /* a monster that can now see the hero plainly (it changed
               form or got its sight back during the move) goes by the
               hero's real spot, not an earlier guess; there is no
               random roll in that case */
            if (!mon_unsure_of_hero(mtmp))
                set_apparxy(mtmp);
            distfleeck(mtmp, &inrange, &nearby, &scared); /* recalc */
        }

        switch (status) { /* for pets, cases 0 and 3 are equivalent */
        case MMOVE_NOMOVES:
            if (scared)
                panicattk = TRUE;
            FALLTHROUGH;
            /*FALLTHRU*/
        case MMOVE_NOTHING: /* no movement, but it can still attack you */
        case MMOVE_DONE: /* absolutely no movement */
            /* vault guard might have vanished; PARKEDMONSTER(mtmp) */
            if (mtmp->isgd && (DEADMONSTER(mtmp) || mtmp->mx == 0))
                return 1; /* behave as if it died */
            /* During hallucination, monster appearance should
             * still change - even if it doesn't move.
             */
            if (Hallucination)
                newsym(mtmp->mx, mtmp->my);
            break;
        case MMOVE_MOVED: /* monster moved */
            /* if confused grabber has wandered off, let go */
            if (mtmp == u.ustuck && !m_next2u(mtmp))
                unstuck(mtmp);
            if (grounded(mdat))
                disturb_buried_zombies(mtmp->mx, mtmp->my);
            /* Maybe it stepped on a trap and fell asleep... */
            if (helpless(mtmp))
                return 0;
            /* Monsters can move and then shoot on same turn;
               our hero can't. Is that fair? Any ranged attack
               counts, whatever the monster has seen the hero resist */
            if (!nearby
                && (ranged_attk_assessed(mtmp, NULL)
                    || attacktype(mtmp->data, AT_WEAP)
                    || find_offensive(mtmp)))
                break;
            /* a monster that's digesting you can move at the
             * same time -dlc
             */
            if (engulfing_u(mtmp))
                return mattacku(mtmp);
            return 0;
        case MMOVE_DIED: /* monster died */
            return 1;
        }
    } else if (!mon_unsure_of_hero(mtmp) && !u_at(mtmp->mux, mtmp->muy)) {
        /* as above, for a monster that stood its ground; only a stale
           guess redoes the range and fear checks */
        set_apparxy(mtmp);
        distfleeck(mtmp, &inrange, &nearby, &scared);
    }

    /*
     * PHASE FOUR: Standard Attacks
     */

    /* Now, attack the player if possible - one attack set per monst */
    if (status != MMOVE_DONE && (!mtmp->mpeaceful
                                 || (Conflict && !resist_conflict(mtmp)))) {
        if (((inrange && !scared
              /* an Amulet carrier runs rather than fights, but keeps
                 its grip on a hero it has already engulfed and still
                 lashes out when cornered */
              && (!m_flees_with_amulet(mtmp) || engulfing_u(mtmp)))
             || panicattk)
            && !noattacks(mdat)
            /* the ranged scan already had this move's attack */
            && !held_fire
            /* [is this hp check really needed?] */
            && (Upolyd ? u.mh : u.uhp) > 0) {
            if (mattacku(mtmp))
                return 1; /* monster died (e.g. exploded) */
        }
        if (mtmp->wormno) {
            if (wormhitu(mtmp))
                return 1; /* worm died (poly'd hero passive counter-attack) */
        }
    }
    /* special speeches for quest monsters */
    if (!helpless(mtmp) && nearby)
        quest_talk(mtmp);
    /* extra emotional attack for vile monsters */
    if (inrange && mtmp->data->msound == MS_CUSS && !mtmp->mpeaceful
        && couldsee(mtmp->mx, mtmp->my) && !mtmp->minvis && !rn2(5))
        cuss(mtmp);
    /* the Enchantress remains chatty after being freed from her curse */
    if (inrange && mtmp->data->msound == MS_CUSS && mtmp->mpeaceful
        && mtmp->data == &mons[PM_KATHRYN_THE_ENCHANTRESS]
        && couldsee(mtmp->mx, mtmp->my) && !mtmp->minvis && !rn2(5))
        cuss(mtmp);
    /* player monsters in Purgatory */
    if (Inpurg && (distu(mtmp->mx, mtmp->my) <= 15)
        && is_mplayer(mtmp->data) && !mtmp->mpeaceful
        && couldsee(mtmp->mx, mtmp->my)
        && !mtmp->minvis && !rn2(5))
        mplayer_purg_talk(mtmp);
    /* Saint Michael the Archangel in Purgatory */
    if (Inpurg && (distu(mtmp->mx, mtmp->my) <= 15)
        && mtmp->data == &mons[PM_SAINT_MICHAEL]
        && !mtmp->mpeaceful
        && couldsee(mtmp->mx, mtmp->my)
        && !mtmp->minvis && !rn2(5))
        archangel_purg_talk(mtmp);

    /* note: can't get here when monster is dead, so this always returns 0 */
    return (status == MMOVE_DIED);
}

static NEARDATA const char practical[] = { WEAPON_CLASS, ARMOR_CLASS,
                                           GEM_CLASS, FOOD_CLASS, 0 };
static NEARDATA const char magical[] = { AMULET_CLASS, POTION_CLASS,
                                         SCROLL_CLASS, WAND_CLASS,
                                         RING_CLASS,   SPBOOK_CLASS, 0 };

/* how full mtmp's pack is, in percent; a stack's weight can reach
   LARGEST_INT, so the result is clamped at 100 (every caller treats
   that as full) and the product stays far inside an int */
staticfn int
mon_pctload(struct monst *mtmp)
{
    int curload = curr_mon_load(mtmp), maxload = max_mon_load(mtmp);

    return (curload >= maxload) ? 100 : (curload * 100) / maxload;
}

/* monster mtmp would love to take object otmp? */
boolean
mon_would_take_item(struct monst *mtmp, struct obj *otmp)
{
    int pctload = mon_pctload(mtmp);

    if (otmp == uball || otmp == uchain)
        return FALSE;
    if (mtmp->mtame && otmp->cursed)
        return FALSE; /* note: will get overridden if mtmp will eat otmp */
    if (is_unicorn(mtmp->data) && otmp->material != GEMSTONE)
        return FALSE;
    if (!mindless(mtmp->data) && !is_animal(mtmp->data) && pctload < 75
        && searches_for_item(mtmp, otmp))
        return TRUE;
    if (likes_gold(mtmp->data) && otmp->otyp == GOLD_PIECE && pctload < 95)
        return TRUE;
    if (likes_gems(mtmp->data) && otmp->oclass == GEM_CLASS
        && otmp->material != MINERAL && pctload < 85)
        return TRUE;
    if (likes_objs(mtmp->data) && strchr(practical, otmp->oclass)
        && pctload < 75)
        return TRUE;
    if (likes_magic(mtmp->data) && strchr(magical, otmp->oclass)
        && pctload < 85)
        return TRUE;
    if (racial_throws_rocks(mtmp) && otmp->otyp == BOULDER
        && pctload < 50 && !Sokoban)
        return TRUE;
    if (mtmp->data == &mons[PM_GELATINOUS_CUBE]
        && otmp->oclass != ROCK_CLASS && otmp->oclass != BALL_CLASS
        && !(otmp->otyp == CORPSE && safe_touch_petrifies(otmp->corpsenm)))
        return TRUE;

    return FALSE;
}

/* monster mtmp would love to consume object otmp, without picking it up */
boolean
mon_would_consume_item(struct monst *mtmp, struct obj *otmp)
{
    int ftyp;

    if (otmp->otyp == CORPSE && !safe_touch_petrifies(otmp->corpsenm)
        && corpse_eater(mtmp->data))
        return TRUE;

    if (mtmp->mtame && has_edog(mtmp) /* has_edog(): not guardian angel */
        && (ftyp = dogfood(mtmp, otmp)) < MANFOOD
        && (ftyp < ACCFOOD || EDOG(mtmp)->hungrytime <= svm.moves))
        return TRUE;

    return FALSE;
}

/* would mtmp go after items at all?  The leanings and load limits of
   mon_would_take_item(); only such a monster opens containers */
staticfn boolean
mon_seeks_items(struct monst *mtmp)
{
    struct permonst *ptr = mtmp->data;
    int pctload = mon_pctload(mtmp);

    return ((likes_gold(ptr) && pctload < 95)
            || (likes_gems(ptr) && pctload < 85)
            || (likes_objs(ptr) && pctload < 75)
            || (likes_magic(ptr) && pctload < 85)
            || (racial_throws_rocks(mtmp) && pctload < 50 && !Sokoban)
            || (!mindless(ptr) && !is_animal(ptr) && pctload < 75));
}

/* can mtmp get into a container at x,y to take things out of it?
   1: yes, and *unlocking is set when that takes one of its unlocking
   tools; 0: no; -1: no, and as it is locked against mtmp it isn't
   carried off whole either */
int
mon_opens_container(
    struct monst *mtmp,
    struct obj *container,
    coordxy x, coordxy y,
    boolean *unlocking)
{
    boolean handy = !(nohands(mtmp->data) || r_verysmall(mtmp));

    *unlocking = FALSE;
    if (container->olocked) {
        /* monsters never crack a safe, and don't think to use artifacts
           on either magic or crystal chests */
        if (!handy || container->otyp == IRON_SAFE
            || container->otyp == CRYSTAL_CHEST
            || ((container->otyp == HIDDEN_CHEST)
                    ? !m_carrying(mtmp, MAGIC_KEY)
                    : !(m_carrying(mtmp, SKELETON_KEY)
                        || m_carrying(mtmp, LOCK_PICK)
                        || m_carrying(mtmp, CREDIT_CARD)
                        || m_carrying(mtmp, MAGIC_KEY))))
            return -1;
    }
    if (!handy || notake(mtmp->data) || !mon_seeks_items(mtmp))
        return 0;
    /* a peaceful takes nothing (see can_carry()), so leaves boxes shut;
       an engulfer holding the hero has better things to do */
    if ((mtmp->mpeaceful && !mtmp->mtame && !mtmp->isshk)
        || engulfing_u(mtmp))
        return 0;
    /* things deep in water or lava can't be looted, as for the hero */
    if (is_pool(x, y) || is_lava(x, y))
        return 0;
    if (!Is_nonprize_container(container)
        /* the two rare bags stay shut, as in searches_for_item() */
        || container->otyp == BAG_OF_TREASURE
        || container->otyp == BAG_OF_DEVOURING
        || (Is_mbag(container) && container->cursed)
        || SchroedingersBox(container)
        || !can_touch_safely(mtmp, container)
        /* a bag it can lift is carried off whole instead */
        || (Is_allbag(container) && can_carry(mtmp, container) > 0))
        return 0;
    *unlocking = container->olocked ? TRUE : FALSE;
    return 1;
}

/* the first item in container that mtmp would take out, or null */
struct obj *
mon_wanted_content(struct monst *mtmp, struct obj *container)
{
    struct obj *otmp;

    for (otmp = container->cobj; otmp; otmp = otmp->nobj)
        if (mon_would_take_item(mtmp, otmp)
            && !mon_refuses_corpse(mtmp, otmp)
            && can_carry(mtmp, otmp) > 0) /* checks can_touch_safely() */
            return otmp;
    return (struct obj *) 0;
}

/* is a container at x,y worth going to for what is in it? A locked
   iron safe or crystal chest never is (mon_opens_container() refuses
   it); an unlocked one is a box like any other */
staticfn boolean
likes_contents(
    struct monst *mtmp,
    struct obj *container,
    coordxy x, coordxy y)
{
    boolean unlocking;

    return (mon_opens_container(mtmp, container, x, y, &unlocking) > 0
            && mon_wanted_content(mtmp, container) != 0);
}

boolean
itsstuck(struct monst *mtmp)
{
    /* holding a ridden steed holds its rider too */
    struct monst *held = ustuck_self_or_steed(mtmp);

    if (sticks(gy.youmonst.data) && held && !u.uswallow) {
        pline_mon(held, "%s cannot escape from you!", Monnam(held));
        return TRUE;
    }
    return FALSE;
}

/*
 * should_displace()
 *
 * Displacement of another monster is a last resort and only
 * used on approach. If there are better ways to get to target,
 * those should be used instead. This function does that evaluation.
 */
boolean
should_displace(
    struct monst *mtmp,
    const struct mfndposdata *data,
    coordxy ggx,
    coordxy ggy)
{
    int shortest_with_displacing = -1;
    int shortest_without_displacing = -1;
    int count_without_displacing = 0;
    int i, nx, ny;
    int ndist;

    for (i = 0; i < data->cnt; i++) {
        nx = data->poss[i].x;
        ny = data->poss[i].y;
        ndist = dist2(nx, ny, ggx, ggy);
        if (MON_AT(nx, ny) && (data->info[i] & ALLOW_MDISP) && !(data->info[i] & ALLOW_M)
            && !undesirable_disp(mtmp, nx, ny)) {
            if (shortest_with_displacing == -1
                || (ndist < shortest_with_displacing))
                shortest_with_displacing = ndist;
        } else {
            if ((shortest_without_displacing == -1)
                || (ndist < shortest_without_displacing))
                shortest_without_displacing = ndist;
            count_without_displacing++;
        }
    }
    if (shortest_with_displacing > -1
        && (shortest_with_displacing < shortest_without_displacing
            || !count_without_displacing))
        return TRUE;
    return FALSE;
}

/* have monster wield a pick-axe if it wants to dig and it has one;
   return True if it spends this move wielding one, False otherwise */
boolean
m_digweapon_check(
    struct monst *mtmp,
    coordxy nix, coordxy niy)
{
    boolean can_tunnel = FALSE;
    struct obj *mw_tmp = MON_WEP(mtmp);

    if (!Is_rogue_level(&u.uz))
        can_tunnel = racial_tunnels(mtmp);

    if (can_tunnel && racial_needspick(mtmp)
        && !(mwelded(mw_tmp) && mtmp->data != &mons[PM_INFIDEL])
        && (may_dig(nix, niy) || closed_door(nix, niy))) {
        /* may_dig() is either IS_STWALL or IS_TREE */
        if (closed_door(nix, niy)) {
            if (!mw_tmp || !is_pick(mw_tmp) || !is_axe(mw_tmp))
                mtmp->weapon_check = NEED_PICK_OR_AXE;
        } else if (IS_TREES(levl[nix][niy].typ)) {
            if (!mw_tmp || !is_axe(mw_tmp))
                mtmp->weapon_check = NEED_AXE;
        } else if (IS_STWALL(levl[nix][niy].typ)) {
            if (!mw_tmp || !is_pick(mw_tmp))
                mtmp->weapon_check = NEED_PICK_AXE;
        }
        if (mtmp->weapon_check >= NEED_PICK_AXE && mon_wield_item(mtmp))
            return TRUE;
    }
    return FALSE;
}

/* does leprechaun want to avoid the hero? */
staticfn boolean
leppie_avoidance(struct monst *mtmp)
{
    struct obj *lepgold, *ygold;

    if (mtmp->data == &mons[PM_LEPRECHAUN]
        && ((lepgold = findgold(mtmp->minvent, TRUE))
            && (lepgold->quan
                > ((ygold = findgold(gi.invent, TRUE)) ? ygold->quan : 0L))))
        return TRUE;

    return FALSE;
}

/* unseen leprechaun with gold might stash it */
staticfn void
leppie_stash(struct monst *mtmp)
{
    struct obj *gold;

    if (mtmp->data == &mons[PM_LEPRECHAUN]
        && !DEADMONSTER(mtmp)
        && !m_canseeu(mtmp)
        && !*in_rooms(mtmp->mx, mtmp->my, SHOPBASE)
        && levl[mtmp->mx][mtmp->my].typ == ROOM
        && !t_at(mtmp->mx, mtmp->my)
        && rn2(4)
        /* coins only: the burial below re-fetches via g_at(), which
           finds coin stacks, so a gold non-coin object would be
           dropped but never buried */
        && (gold = findgold(mtmp->minvent, TRUE)) != 0) {
        mdrop_obj(mtmp, gold, FALSE);
        gold = g_at(mtmp->mx, mtmp->my);
        if (gold)
            (void) bury_an_obj(gold, (boolean *) 0);
    }
}

/* does monster want to avoid you?
 *  returns the original value of appr if not.
 *  returns -1 if so.
 */
staticfn int
m_balks_at_approaching(int oldappr, struct monst *mtmp)
{
    coordxy x = mtmp->mx, y = mtmp->my, ux = mtmp->mux, uy = mtmp->muy;
    int edist = dist2(x, y, ux, uy);

    /* peaceful, far away, or can't see you */
    if (mtmp->mpeaceful || (edist >= 5 * 5) || !m_canseeu(mtmp))
        return oldappr;

    /* has ammo+launcher */
    if (m_has_launcher_and_ammo(mtmp))
        return m_archer_closes_in(mtmp) ? oldappr : -1;

    /* a distance attack, a polearm or a throw-and-return weapon earns
       no keep-away here; M3_SKITTISH, tested in m_move(), picks the
       monsters that keep their distance */
    return oldappr; /* leaves appr unchanged */
}

staticfn boolean
holds_up_web(coordxy x, coordxy y)
{
    stairway *sway;

    if (!isok(x, y)
        || IS_OBSTRUCTED(levl[x][y].typ)
        || ((levl[x][y].typ == STAIRS || levl[x][y].typ == LADDER)
            && (sway = stairway_at(x, y)) != 0 && sway->up)
        || levl[x][y].typ == IRONBARS)
        return TRUE;

    return FALSE;
}

/* returns the number of walls in the four cardinal directions that could
   hold up a web */
staticfn int
count_webbing_walls(coordxy x, coordxy y)
{
    return (holds_up_web(x, y - 1) + holds_up_web(x + 1, y)
            + holds_up_web(x, y + 1) + holds_up_web(x - 1, y));
}

/* reject webs which interfere with solving Sokoban */
staticfn boolean
soko_allow_web(struct monst *mon)
{
    stairway *stway;

    /* for a non-Sokoban level or a solved Sokoban level, no restriction */
    if (!Sokoban)
        return TRUE;
    /* not-yet-solved Sokoban level:  allow web only when spinner can see
       the stairs up [we really want 'is in same chamber as stairs up'] */
    stway = stairway_find_dir(TRUE); /* stairs up */
    if (stway && m_cansee(mon, stway->sx, stway->sy))
        return TRUE;
    return FALSE;
}

/* monster might spin a web; wild spiders do as they wander, a pet does
   not, and neither do driders or Lolth */
staticfn void
maybe_spin_web(struct monst *mtmp)
{
    struct permonst *ptr = mtmp->data;

    if (webmaker(ptr) && !mtmp->mtame
        && ptr != &mons[PM_DRIDER] && ptr != &mons[PM_LOLTH]
        && !helpless(mtmp) && !mtmp->mspec_used
        && !t_at(mtmp->mx, mtmp->my) && soko_allow_web(mtmp)) {
        struct trap *trap;
        /* the two biggest spiders spin the most */
        boolean bigspider = (ptr == &mons[PM_GIANT_SPIDER]
                             || ptr == &mons[PM_GARGANTUAN_SPIDER]);
        int prob = (((bigspider ? 15 : 5)
                     * (count_webbing_walls(mtmp->mx, mtmp->my) + 1))
                    - (3 * count_traps(WEB)));

        if (rn2(1000) < prob
            && (trap = maketrap(mtmp->mx, mtmp->my, WEB)) != 0) {
            mtmp->mspec_used = d(4, 4); /* 4..16 */
            if (cansee(mtmp->mx, mtmp->my)) {
                char mbuf[BUFSZ];

                Strcpy(mbuf, canspotmon(mtmp) ? y_monnam(mtmp) : something);
                pline_mon(mtmp, "%s spins a web.", upstart(mbuf));
                trap->tseen = 1;
            }
            if (*in_rooms(mtmp->mx, mtmp->my, SHOPBASE))
                add_damage(mtmp->mx, mtmp->my, 0L);
        }
    }
}

/* monster avoids a location nx, ny, if hero kicked that location */
boolean
m_avoid_kicked_loc(struct monst *mtmp, coordxy nx, coordxy ny)
{
    if ((mtmp->mpeaceful || mtmp->mtame)
        && mtmp->mcansee
        && !mtmp->mconf && !mtmp->mstun
        && !Conflict
        && isok(gk.kickedloc.x, gk.kickedloc.y)
        && nx == gk.kickedloc.x && ny == gk.kickedloc.y
        && next2u(nx, ny))
        return TRUE;
    return FALSE;
}

/* monster avoids a location nx, ny, if we're in sokoban, and
   there's a boulder between the location and hero */
boolean
m_avoid_soko_push_loc(struct monst *mtmp, coordxy nx, coordxy ny)
{
    if (Sokoban
        && (mtmp->mpeaceful || mtmp->mtame)
        && !mtmp->mconf && !mtmp->mstun
        && !Conflict
        && (dist2(nx, ny, u.ux, u.uy) == 4)
        && sobj_at(BOULDER, nx + sgn(u.ux - nx), ny + sgn(u.uy - ny)))
        return TRUE;
    return FALSE;
}

/* max distmin() distance for monster to look for items */
#define SQSRCHRADIUS 5

/* monster looks for items it wants nearby; *itemgoal says whether
   *ggx,*ggy was left on such an item */
staticfn boolean
m_search_items(
    struct monst *mtmp,
    coordxy *ggx, coordxy *ggy,
    int *mmoved,
    int *appr,
    boolean *itemgoal)
{
    int minr = SQSRCHRADIUS; /* not too far away */
    struct obj *otmp;
    coordxy xx, yy;
    coordxy hmx, hmy, lmx, lmy;
    struct trap *ttmp;
    coordxy omx = mtmp->mx, omy = mtmp->my;
    struct permonst *ptr = mtmp->data;
    struct monst *mtoo;
    boolean costly, mchest_here,
            mchest_lvl = (svl.level.flags.nmagicchests && gm.mchest);

    *itemgoal = FALSE;

    /* cut down the search radius if it thinks character is closer. */
    if (distmin(mtmp->mux, mtmp->muy, omx, omy) < SQSRCHRADIUS
        && !mtmp->mpeaceful)
        minr--;
    /* guards shouldn't get too distracted */
    if (!mtmp->mpeaceful && is_mercenary(ptr))
        minr = 1;

    /* in shop, usually skip */
    if (*in_rooms(omx, omy, SHOPBASE) && (rn2(25) || mtmp->isshk))
        goto finish_search;

    /* distmin() gives a rectangular area */
    hmx = min(COLNO - 1, omx + minr);
    hmy = min(ROWNO - 1, omy + minr);
    lmx = max(1, omx - minr);
    lmy = max(0, omy - minr);

    for (xx = lmx; xx <= hmx; xx++) {
        for (yy = lmy; yy <= hmy; yy++) {
            mchest_here = (mchest_lvl && IS_MAGIC_CHEST(levl[xx][yy].typ));
            /* no object here */
            if (!OBJ_AT(xx, yy) && !mchest_here)
                continue;
            /* found an object closer already */
            if (minr < distmin(omx, omy, xx, yy))
                continue;
            /* the mfndpos() test for whether to allow a move to a
               water location accepts flyers, but they can't reach
               underwater objects, so being able to move to a spot
               is insufficient for deciding whether to do so */
            if (!could_reach_item(mtmp, xx, yy))
                continue;
            /* hiders avoid hero's line of sight */
            if (hides_under(ptr) && cansee(xx, yy))
                continue;
            /* don't get stuck circling around object that's
               underneath an immobile or hidden monster;
               paralysis victims excluded */
            if ((mtoo = m_at(xx, yy)) != 0
                && (helpless(mtoo) || mtoo->mundetected
                    || (mtoo->mappearance && !mtoo->iswiz)
                    || !mtoo->data->mmove))
                continue;
            /* Don't get stuck circling an Elbereth */
            if (onscary(xx, yy, mtmp))
                continue;
            /* ignore obj if there's a trap and monster knows it */
            if ((ttmp = t_at(xx, yy)) != 0
                && mon_knows_traps(mtmp, ttmp->ttyp)) {
                if (*ggx == xx && *ggy == yy) {
                    *ggx = mtmp->mux;
                    *ggy = mtmp->muy;
                }
                continue;
            }
            /* avoid getting stuck on eg. items in niches */
            if (!m_cansee(mtmp, xx, yy))
                continue;

            costly = costly_spot(xx, yy);

            /* look through the items on this location; the shared magic
               chest comes first, and its nexthere is never valid */
            for (otmp = mchest_here ? gm.mchest : svl.level.objects[xx][yy];
                 otmp;
                 otmp = (otmp == gm.mchest) ? svl.level.objects[xx][yy]
                                            : otmp->nexthere) {
                /* monsters may pick rocks up, but won't go out of their way
                   to grab them; this might hamper sling wielders, but it cuts
                   down on move overhead by filtering out most common item */
                if (otmp->otyp == ROCK)
                    continue;
                /* avoid special items; once hero picks them up, they'll
                   cease being special */
                if (is_mines_prize(otmp) || is_soko_prize(otmp))
                    continue;
                /* skip shop merchandise */
                if (costly && !otmp->no_charge)
                    continue;

                /* skip a corpse mpickstuff() would refuse, as master's
                   search did; one underfoot would otherwise hold the
                   monster in place turn after turn. A gelatinous cube
                   still goes for one: postmov()'s meatobj() eats it
                   before any pickup. The magic chest is never taken
                   away; a container is also worth going to for what is
                   in it, with the same tests mpickstuff() opens it by,
                   so the monster doesn't stand on one it won't open */
                if ((otmp != gm.mchest
                     /* never wants an iron safe or a crystal chest for
                        itself, though a cube engulfs anything; an
                        unlocked one is still a goal for what it holds */
                     && ((otmp->otyp != IRON_SAFE
                          && otmp->otyp != CRYSTAL_CHEST)
                         || ptr == &mons[PM_GELATINOUS_CUBE])
                     && ((mon_would_take_item(mtmp, otmp)
                          && (!mon_refuses_corpse(mtmp, otmp)
                              || ptr == &mons[PM_GELATINOUS_CUBE])
                          && (can_carry(mtmp, otmp) > 0))
                         || mon_would_consume_item(mtmp, otmp))
                     && can_touch_safely(mtmp, otmp))
                    || (Is_container(otmp)
                        && likes_contents(mtmp, otmp, xx, yy))) {
                    minr = distmin(omx, omy, xx, yy);
                    /* not otmp->ox,oy: the magic chest has none */
                    *ggx = xx;
                    *ggy = yy;
                    *itemgoal = TRUE;
                    if (*ggx == omx && *ggy == omy) {
                        *mmoved = MMOVE_DONE; /* actually unnecessary */
                        return TRUE;
                    }
                    /* found an item of interest; skip the rest of the pile */
                    break;
                }
            }
        }
    }

 finish_search:
    /* a fleeing monster that found an item goes for it unless the hero
       is close; with the hero close it flees from where the hero seems
       to be whenever minr shrank, as vanilla's test did. minr can't tell
       whether an item was found, as it also shrinks for a nearby hero
       and for a hostile mercenary */
    if (*appr == -1) {
        if (distmin(omx, omy, mtmp->mux, mtmp->muy) <= 3) {
            if (*itemgoal || minr < SQSRCHRADIUS) {
                *ggx = mtmp->mux;
                *ggy = mtmp->muy;
                *itemgoal = FALSE;
            }
        } else if (*itemgoal)
            *appr = 1;
    }
    return FALSE;
}

/* whether an intelligent monster can walk to the item at tx,ty within
   SQSRCHRADIUS steps by the goal-rooted map, which stays built for
   m_move()'s steering. A longer route would carry the item out of the
   search box partway, turning the monster back toward the hero until
   it saw the item again. The monster's own square may be terrain the
   map never enters (a giant on a boulder, a swimmer in water), so the
   squares next to it are checked, one step further on */
staticfn boolean
m_item_in_reach(struct monst *mtmp, coordxy tx, coordxy ty)
{
    coordxy x, y;
    short d;

    ensure_escape_pathfind_map(tx, ty);
    for (x = mtmp->mx - 1; x <= mtmp->mx + 1; x++)
        for (y = mtmp->my - 1; y <= mtmp->my + 1; y++) {
            if (!isok(x, y))
                continue;
            d = gp.pathfind_escape_dist[x][y];
            if (d != PATHFIND_UNREACHABLE && d < SQSRCHRADIUS)
                return TRUE;
        }
    return FALSE;
}

#undef SQSRCHRADIUS

staticfn int
postmov(
    struct monst *mtmp,
    struct permonst *ptr,
    coordxy omx, coordxy omy,
    int mmoved,
    unsigned seenflgs,
    boolean can_tunnel,
    boolean can_unlock,
    boolean can_open,
    boolean getitems)
{
    coordxy nix, niy;
    int etmp, trapret;
    boolean canseeit = cansee(mtmp->mx, mtmp->my),
            didseeit = canseeit;

    notice_mon(mtmp);

    if (mmoved == MMOVE_MOVED) {
        nix = mtmp->mx, niy = mtmp->my;
        /* sequencing issue:  when monster movement decides that a
           monster can move to a door location, it moves the monster
           there before dealing with the door rather than after;
           so a vampire/bat that is going to shift to fog cloud and
           pass under the door is already there but transformation
           into fog form--and its message, when in sight--has not
           happened yet; we have to move monster back to previous
           location before performing the vamp_shift() to make the
           message happen at right time, then back to the door again
           [if we did the shift sooner, before moving the monster,
           we would need to duplicate it in dog_move()...] */
        if (is_vampshifter(mtmp) && !amorphous(mtmp->data)
            && IS_DOOR(levl[nix][niy].typ)
            && ((levl[nix][niy].doormask & (D_LOCKED | D_CLOSED)) != 0)
            && can_fog(mtmp)) {
            /* note: remove_monster()+place_monster is not right for
               long worms but they won't reach here */
            if (seenflgs) {
                remove_monster(nix, niy);
                place_monster(mtmp, omx, omy);
                newsym(nix, niy), newsym(omx, omy);
            }
            if (vamp_shift(mtmp, &mons[PM_FOG_CLOUD],
                           ((seenflgs & 1) != 0) ? TRUE : FALSE)) {
                ptr = mtmp->data; /* update cached value */
                nhUse(ptr);
            }
            if (seenflgs) {
                remove_monster(omx, omy);
                place_monster(mtmp, nix, niy);
                newsym(omx, omy), newsym(nix, niy);
            }
        }

        newsym(omx, omy); /* update the old position */
        trapret = mintrap(mtmp, NO_TRAP_FLAGS);
        if (trapret == Trap_Killed_Mon || trapret == Trap_Moved_Mon) {
            if (mtmp->mx)
                newsym(mtmp->mx, mtmp->my);
            return MMOVE_DIED; /* it died */
        } else if (mon_offmap(mtmp)) {
            return MMOVE_DONE;
        }
        ptr = mtmp->data; /* in case mintrap() caused polymorph */

        /* open a door, or crash through it, if 'mtmp' can */
        if (IS_DOOR(levl[mtmp->mx][mtmp->my].typ)
            && !passes_walls(ptr) /* doesn't need to open doors */
            && !can_tunnel) {     /* taken care of below */
            struct rm *here = &levl[mtmp->mx][mtmp->my];
            boolean btrapped = (here->doormask & D_TRAPPED) != 0,
                    /* a sokoban prize door stays as it is, whatever has
                       come to be on its square and whatever it carries */
                    prizedoor = btrapped && In_sokoban(&u.uz);

    /* used after monster 'who' has been moved to closed door spot 'where'
       which will now be changed to door state 'what' with map update */
#define UnblockDoor(where,who,what) \
    do {                                                        \
        (where)->doormask = (what);                             \
        newsym((who)->mx, (who)->my);                           \
        recalc_block_point((who)->mx, (who)->my);               \
        vision_recalc(0);                                       \
        /* update cached value since it might change */         \
        canseeit = didseeit || cansee((who)->mx, (who)->my);    \
    } while (0)

            /* if mon has MKoT, disarm door trap; no message given */
            if (btrapped && !prizedoor && has_magic_key(mtmp)) {
                /* BUG: this lets a vampire or blob or a doorbuster
                   holding the Key disarm the trap even though it isn't
                   using that Key when squeezing under or smashing the
                   door.  Not significant enough to worry about; perhaps
                   the Key's magic is more powerful for monsters? */
                here->doormask &= ~D_TRAPPED;
                btrapped = FALSE;
            }
            if ((here->doormask & (D_LOCKED | D_CLOSED)) != 0
                && amorphous(ptr)) {
                if (flags.verbose && canseemon(mtmp))
                    pline_mon(mtmp, "%s %s under the door.", YMonnam(mtmp),
                              (ptr == &mons[PM_FOG_CLOUD]
                               || ptr->mlet == S_LIGHT) ? "flows" : "oozes");
            } else if (prizedoor) {
                ; /* not opened, unlocked or broken by a monster */
            } else if ((here->doormask & D_LOCKED) != 0 && can_unlock) {
                /* like the vampshift hack, there are sequencing
                   issues when the monster is moved to the door's spot
                   first then door handling plus feedback comes after */
                boolean nuke = btrapped
                               && door_trap_destroys(mtmp->mx, mtmp->my);

                UnblockDoor(here, mtmp, nuke ? D_NODOOR : D_ISOPEN);
                if (btrapped) {
                    if (mb_trapped(mtmp, TRUE))
                        return MMOVE_DIED;
                } else {
                    Soundeffect(se_door_unlock_and_open, 50);
                    if (flags.verbose) {
                        if (canseeit && canspotmon(mtmp)) {
                            pline_mon(mtmp, "%s unlocks and opens a door.",
                                  Monnam(mtmp));
                        } else if (canseeit) {
                            You_see("a door unlock and open.");
                        } else if (!Deaf) {
                            You_hear("a door unlock and open.");
                        }
                    }
                }
            } else if (here->doormask == D_CLOSED && can_open) {
                boolean nuke = btrapped
                               && door_trap_destroys(mtmp->mx, mtmp->my);

                UnblockDoor(here, mtmp, nuke ? D_NODOOR : D_ISOPEN);
                if (btrapped) {
                    if (mb_trapped(mtmp, TRUE))
                        return MMOVE_DIED;
                } else {
                    Soundeffect(se_door_open, 100);
                    if (flags.verbose) {
                        if (canseeit && canspotmon(mtmp)) {
                            pline_mon(mtmp, "%s opens a door.", Monnam(mtmp));
                        } else if (canseeit) {
                            You_see("a door open.");
                        } else if (!Deaf) {
                            You_hear("a door open.");
                        }
                    }
                }
            } else if ((here->doormask & (D_LOCKED | D_CLOSED)) != 0) {
                /* mfndpos guarantees this must be a doorbuster */
                unsigned mask;

                mask = ((btrapped
                         || ((here->doormask & D_LOCKED) != 0 && !rn2(2)))
                        ? D_NODOOR
                        : D_BROKEN);
                UnblockDoor(here, mtmp, mask);
                if (btrapped) {
                    if (mb_trapped(mtmp, FALSE))
                        return MMOVE_DIED;
                } else {
                    Soundeffect(se_door_crash_open, 50);
                    if (flags.verbose) {
                        if (canseeit && canspotmon(mtmp)) {
                            pline_mon(mtmp, "%s smashes down a door.",
                                      Monnam(mtmp));
                        } else if (canseeit) {
                            You_see("a door crash open.");
                        } else if (!Deaf) {
                            You_hear("a door crash open.");
                        }
                    }
                }
                /* if it's a shop or temple door, schedule repair */
                if (*in_rooms(mtmp->mx, mtmp->my, SHOPBASE))
                    add_damage(mtmp->mx, mtmp->my, 0L);
                else if (temple_at_boundary(mtmp->mx, mtmp->my))
                    add_damage(mtmp->mx, mtmp->my, 0L);
            }
#undef UnblockDoor

        } else if (levl[mtmp->mx][mtmp->my].typ == IRONBARS) {
            /* 3.6.2: was using may_dig() but that doesn't handle bars;
               eats_bars() covers rust and corrosion attackers and rock
               moles, and leaves out a body of water and a xorn, which
               go through the bars without harming them */
            if (!(levl[mtmp->mx][mtmp->my].wall_info & W_NONDIGGABLE)
                && eats_bars(ptr)) {
                if (canseemon(mtmp))
                    pline_mon(mtmp, "%s eats through the iron bars.",
                              Monnam(mtmp));
                /* add_damage before terrain change so original type
                   is saved */
                if (*in_rooms(mtmp->mx, mtmp->my, SHOPBASE))
                    add_damage(mtmp->mx, mtmp->my, 0L);
                else if (temple_at_boundary(mtmp->mx, mtmp->my))
                    add_damage(mtmp->mx, mtmp->my, 0L);
                dissolve_bars(mtmp->mx, mtmp->my);
                return MMOVE_DONE;
            } else if (flags.verbose && canseemon(mtmp))
                Norep("%s %s %s the iron bars.", Monnam(mtmp),
                      /* pluralization fakes verb conjugation */
                      makeplural(locomotion(ptr, "pass")),
                      (passes_walls(ptr) || unsolid(ptr)) ? "through"
                                                          : "between");
        } /* doors and bars */

        /* water or lava it stepped onto freezes under cold feet */
        (void) maybe_freeze_underfoot(mtmp);

        /* possibly dig */
        if (can_tunnel && may_dig(mtmp->mx, mtmp->my)
            && mdig_tunnel(mtmp))
            return MMOVE_DIED; /* mon died (position already updated) */

        /* set also in domove(), hack.c */
        if (engulfing_u(mtmp) && (mtmp->mx != omx || mtmp->my != omy)) {
            /* If the monster moved, then update */
            u.ux0 = u.ux;
            u.uy0 = u.uy;
            u_on_newpos(mtmp->mx, mtmp->my);
            swallowed(0);
        } else {
            /* only call newsym() when not a vault guard moving to <0,0> */
            if (mtmp->mx)
                newsym(mtmp->mx, mtmp->my);
        }
    } /* mmoved==MMOVE_MOVED */

    if (mmoved == MMOVE_MOVED || mmoved == MMOVE_DONE) {
        /* the floor eaters below find nothing on a bare magic chest
           square; only mpickstuff() goes into the chest */
        if ((OBJ_AT(mtmp->mx, mtmp->my)
             || (gm.mchest && IS_MAGIC_CHEST(levl[mtmp->mx][mtmp->my].typ)))
            && mtmp->mcanmove) {

            /* Maybe a rock mole just ate some metal object */
            if (metallivorous(ptr)) {
                if (meatmetal(mtmp) == 2)
                    return MMOVE_DIED; /* it died */
            }

            /* Maybe a cube ate just about anything */
            if (ptr == &mons[PM_GELATINOUS_CUBE]) {
                if ((etmp = meatobj(mtmp)) >= 2)
                    return etmp; /* it died or got forced off the level */
            }
            /* Maybe a purple worm ate a corpse */
            if (corpse_eater(ptr)) {
                if ((etmp = meatcorpse(mtmp)) >= 2)
                    return etmp; /* it died or got forced off the level */
            }
            /* Maybe a honey badger raided a beehive */
            if (ptr == &mons[PM_HONEY_BADGER]) {
                if (meatjelly(mtmp) == 2)
                    return MMOVE_DIED;
            }
            /* Maybe a creeping mound ate all the food */
            if (ptr == &mons[PM_CREEPING_MOUND]) {
                if (meatfood(mtmp) == 2)
                    return MMOVE_DIED;
            }
            /* Maybe Gollum ate a corpse */
            if (ptr == &mons[PM_GOLLUM]) {
                if (gollum_eat(mtmp) == 2)
                    return MMOVE_DIED;
            }

            /* getitems is FALSE on the special-move paths (pets, whose
               pickup is dog_invent()'s, a shopkeeper, guard or priest
               making its own move, a covetous monster attacking an
               intruder or staying back to warp, leaps and blinks);
               otherwise it is m_move()'s test, which skips a monster
               closing in on the hero in line, one carrying the
               Amulet, and most peacefuls */
            if (getitems) {
                int pctload = mon_pctload(mtmp);

                /* gold is scooped up for free: it costs no move and
                   skips can_carry(), so a peaceful that passed the
                   test takes it too */
                if (likes_gold(ptr) && pctload < 95
                    && g_at(mtmp->mx, mtmp->my))
                    mpickgold(mtmp);
                if (mpickstuff(mtmp))
                    mmoved = MMOVE_DONE;
                /* a box trap it set off can kill it, or melt the ice
                   under it and drown it or move it elsewhere */
                if (DEADMONSTER(mtmp))
                    return MMOVE_DIED;
                if (mon_offmap(mtmp))
                    return MMOVE_DONE;
                ptr = mtmp->data; /* in case it came back as something else */
            }

            if (mtmp->minvis) {
                newsym(mtmp->mx, mtmp->my);
                if (mtmp->wormno)
                    see_wsegs(mtmp);
            }
        }

        maybe_spin_web(mtmp);

        if (hides_under(ptr) || ptr->mlet == S_EEL
            || ptr == &mons[PM_GIANT_LEECH]) {
            /* Always set--or reset--mundetected if it's already hidden
               (just in case the object it was hiding under went away);
               usually set mundetected unless monster can't move. */
            if (mtmp->mundetected || (!helpless(mtmp) && rn2(5)))
                (void) hideunder(mtmp);
            newsym(mtmp->mx, mtmp->my);
        }
        if (mtmp->isshk) {
            after_shk_move(mtmp);
        }
    }
    return mmoved;
}

/* Find the level's escape route for a monster carrying the Amulet:
   stairs or ladder up (or a branch stairway) in the dungeon, the magic
   portal on the Planes, the aligned altar on Astral. With a null mtmp
   (wizard-mode map display), the Astral scan uses the hero's alignment.
   Returns TRUE and sets *tx, *ty if a target was found */
boolean
mon_escape_target(struct monst *mtmp, coordxy *tx, coordxy *ty)
{
    *tx = *ty = 0;
    if (!In_endgame(&u.uz)) {
        stairway *stway, *sw_stair = 0, *sw_ladder = 0,
                 *sw_brup = 0, *sw_brdn = 0;

        /* in the dungeon: seek a way up to escape - the level's
           regular staircase up first, then a ladder up, then a branch
           stairway (such as the one leading off the dungeon's top
           level) when no regular stairs or ladder lead up */
        for (stway = gs.stairs; stway; stway = stway->next) {
            if (stway->tolev.dnum == u.uz.dnum) {
                if (stway->up) {
                    if (!stway->isladder && !sw_stair)
                        sw_stair = stway;
                    else if (stway->isladder && !sw_ladder)
                        sw_ladder = stway;
                }
            } else if (stway->up) {
                if (!sw_brup)
                    sw_brup = stway;
            } else {
                if (!sw_brdn)
                    sw_brdn = stway;
            }
        }
        stway = sw_stair ? sw_stair
                         : sw_ladder ? sw_ladder
                                     : sw_brup ? sw_brup : sw_brdn;
        if (stway) {
            *tx = stway->sx;
            *ty = stway->sy;
        }
    } else if (!Is_astralevel(&u.uz)) {
        /* on the elemental planes: seek the magic portal to the next
           plane */
        struct trap *ttrap;

        for (ttrap = gf.ftrap; ttrap; ttrap = ttrap->ntrap) {
            if (ttrap->ttyp == MAGIC_PORTAL) {
                *tx = ttrap->tx;
                *ty = ttrap->ty;
                break;
            }
        }
    } else {
        /* on Astral: seek the aligned altar to sacrifice the Amulet;
           covetous monsters use tactics(), but non-covetous
           intelligent monsters need this fallback */
        aligntyp malign = mtmp ? sgn(mon_aligntyp(mtmp))
                               : sgn(u.ualign.type);
        coordxy x, y;

        for (x = 1; x < COLNO; x++)
            for (y = 0; y < ROWNO; y++)
                if (IS_ALTAR(levl[x][y].typ) && a_align(x, y) == malign) {
                    *tx = x;
                    *ty = y;
                    goto found_altar;
                }
 found_altar:
        ;
    }
    return (boolean) (*tx && *ty);
}

/* a jumper leaps to the spot next to the hero if that lies in its
   nature, it can see the hero and knows where the hero is, and it isn't
   otherwise incapacitated in some way; returns TRUE if it leapt */
staticfn boolean
m_leap_at_u(struct monst *mtmp)
{
    struct permonst *ptr = mtmp->data;
    coordxy x, y;
    int dist;

    if (!(can_jump(mtmp) || is_jumper(ptr)) || mtmp->mpeaceful
        || !mtmp->mcansee || !m_canseeu(mtmp)
        /* fooled by displacement, or the hero is hiding or mimicking */
        || mtmp->mux != u.ux || mtmp->muy != u.uy
        || u.uundetected || U_AP_TYPE != M_AP_NOTHING
        || mtmp->mflee || mtmp->mconf || mtmp->mstun || mtmp->msleeping)
        return FALSE;
    /* as when approaching on foot, an unintelligent monster doesn't
       realize that a hiding tortle or a shapechanged Druid or Vampire
       is a creature */
    if ((Hidinshell || druid_form || vampire_form)
        && (is_animal(ptr) || mindless(ptr)))
        return FALSE;
    /* an intelligent monster with the Amulet seeks an escape route
       instead */
    if (mon_has_amulet(mtmp) && !mindless(ptr) && !is_animal(ptr))
        return FALSE;
    dist = dist2(mtmp->mx, mtmp->my, u.ux, u.uy);
    if (rn2(3) || dist > 20 || dist <= 8)
        return FALSE;

    /* land next to the hero, on the side the leap comes from */
    x = u.ux + sgn(mtmp->mx - u.ux);
    y = u.uy + sgn(mtmp->my - u.uy);
    if (!rloc_pos_ok(x, y, mtmp) || !check_mon_jump(mtmp, x, y))
        return FALSE;
    /* like mfndpos(), keep a hostile out of the hero's sanctuary */
    if (in_your_sanctuary((struct monst *) 0, x, y)
        && !*in_rooms(mtmp->mx, mtmp->my, TEMPLE)
        && !is_minion(ptr) && !is_rider(ptr))
        return FALSE;

    rloc_to(mtmp, x, y);
    if (canseemon(mtmp))
        pline_mon(mtmp, "%s leaps at you!", Monnam(mtmp));
    return TRUE;
}

/* a long worm that has failed to move loses the end of its tail, unless
   what kept it from moving is its own condition */
staticfn void
m_worm_nomove(struct monst *mtmp)
{
    if (mtmp->wormno
        && !(mtmp->mconf || mtmp->mstun || mtmp->mtrapped
             || mtmp->msleeping || mtmp->mentangled))
        worm_nomove(mtmp);
}

/* Handles the movement of a standard monster.
 * Return values:
 * 0: did not move, but can still attack and do other stuff;
 * 1: moved, possibly can attack;
 * 2: monster died;
 * 3: did not move, and can't do anything else either.
 */
int
m_move(struct monst *mtmp, int after)
{
    int appr;
    coordxy ggx, ggy, nix, niy;
    xint16 chcnt;
    boolean can_tunnel = 0;
    boolean can_open = 0, can_unlock = 0 /*, doorbuster = 0 */;
    boolean getitems = FALSE;
    boolean escape_goal_set = FALSE;
    boolean item_goal = FALSE, image_goal;
    boolean avoid = FALSE;
    boolean better_with_displacing = FALSE;
    unsigned seenflgs;
    struct permonst *ptr;
    int chi, mmoved = MMOVE_NOTHING; /* not strictly nec.: chi >= 0 will do */
    struct mfndposdata mfp;
    long flag;
    coordxy omx = mtmp->mx, omy = mtmp->my;

    if (mtmp->mtrapped) {
        int i = mintrap(mtmp, NO_TRAP_FLAGS);

        if (i == Trap_Killed_Mon) {
            newsym(mtmp->mx, mtmp->my);
            return MMOVE_DIED;
        } /* it died */
        if (i == Trap_Caught_Mon)
            return MMOVE_NOTHING; /* still in trap, so didn't move */
    }
    ptr = mtmp->data; /* mintrap() can change mtmp->data -dlc */

    /* doesn't move, but can still attack */
    if (is_stationary(ptr) || mtmp->mentangled)
        return MMOVE_NOTHING;

    /* a monster being ridden goes where its rider takes it; it can
       still attack from there */
    if (mtmp->ridden_by)
        return MMOVE_NOTHING;

    if (mtmp->meating) {
        mtmp->meating--;
        if (mtmp->meating <= 0)
            finish_meating(mtmp);
        return MMOVE_DONE; /* still eating */
    }

    /* Offering takes precedence over everything else */
    if (IS_ALTAR(levl[mtmp->mx][mtmp->my].typ)) {
        int offer = moffer(mtmp);

        if (offer != MMOVE_NOTHING)
            return offer;
    }

    /* set up pre-move visibility flags */
    seenflgs = (canseemon(mtmp) ? 1 : 0) | (canspotmon(mtmp) ? 2 : 0);

    /* Where does 'mtmp' think you are?  Not necessary if m_move() called
       from this file, but needed for other calls of m_move(). */
    set_apparxy(mtmp); /* set mtmp->mux, mtmp->muy */

    if (!Is_rogue_level(&u.uz))
        can_tunnel = racial_tunnels(mtmp);
    can_open = !(nohands(ptr) || r_verysmall(mtmp));
    can_unlock = ((can_open && monhaskey(mtmp, TRUE))
                  || mtmp->iswiz || is_rider(ptr));
    /* doorbuster = is_giant(ptr); */
    if (mtmp->wormno)
        goto not_special;
    /* my dog gets special treatment */
    if (mtmp->mtame) {
        return postmov(mtmp, ptr, omx, omy, dog_move(mtmp, after),
                       seenflgs, can_tunnel, can_unlock, can_open, FALSE);
    }

    /* and the acquisitive monsters get special treatment */
    /* Skip if holding Amulet - escaping is the priority */
    if (is_covetous(ptr)
        && !mon_has_amulet(mtmp)) { /* [should this include
                                     *  '&& mtmp->mstrategy != STRAT_NONE'?] */
        int covetousattack;
        coordxy tx = mtmp->mgoal.x,
                ty = mtmp->mgoal.y;
        struct monst *intruder = isok(tx, ty) ? m_at(tx, ty) : NULL;
        /*
         * if there's a monster on the object or in possession of it,
         * attack it.
         */
        if (intruder && intruder != mtmp
            /* 5.0: this used to use 'dist2() < 2' which meant that intended
               attack was disallowed if they were adjacent diagonally */
            && dist2(mtmp->mx, mtmp->my, tx, ty) <= 2) {
            gb.bhitpos.x = tx, gb.bhitpos.y = ty;
            gn.notonhead = (intruder->mx != tx || intruder->my != ty);
            covetousattack = mattackm(mtmp, intruder);
            /* 5.0: this used to erroneously use '== 2' (M_ATTK_DEF_DIED) */
            if (covetousattack & M_ATTK_AGR_DIED)
                return MMOVE_DIED;
            mmoved = MMOVE_MOVED;
            return postmov(mtmp, ptr, omx, omy, mmoved,
                           seenflgs, can_tunnel, can_unlock, can_open, FALSE);
        }
        /* beyond close range covetous monsters rely on their warping
           tactics rather than walking; only assume normal movement
           once near the hero */
        if (distu(mtmp->mx, mtmp->my) > 8)
            return postmov(mtmp, ptr, omx, omy, mmoved,
                           seenflgs, can_tunnel, can_unlock, can_open, FALSE);
        /* otherwise continue with normal AI routine */
    }

    /* likewise for shopkeeper, guard, or priest */
    if (mtmp->isshk || mtmp->isgd || mtmp->ispriest) {
        int xm = mtmp->isshk ? shk_move(mtmp)
                 : mtmp->isgd ? gd_move(mtmp)
                   : pri_move(mtmp);

        switch (xm) {
        case -2:
            return MMOVE_DIED;
        case -1:
            mmoved = MMOVE_NOTHING; /* shk follow hero outside shop */
            break;
        default:
            impossible("unknown shk/gd/pri_move return value (%d)", xm);
            FALLTHROUGH;
            /*FALLTHRU*/
        case 0:
        case 1:
            return postmov(mtmp, ptr, omx, omy,
                           (xm != 1) ? MMOVE_NOTHING : MMOVE_MOVED,
                           seenflgs, can_tunnel, can_unlock, can_open, FALSE);
        }
    }

#ifdef MAIL_STRUCTURES
    if (ptr == &mons[PM_MAIL_DAEMON]) {
        if (!Deaf && canseemon(mtmp)) {
            SetVoice(mtmp, 0, 80, 0);
            verbalize("I'm late!");
        }
        mongone(mtmp);
        return MMOVE_DIED;
    }
#endif

    /* jump toward the hero if that lies in our nature */
    if (m_leap_at_u(mtmp))
        return postmov(mtmp, ptr, omx, omy, MMOVE_MOVED,
                       seenflgs, can_tunnel, can_unlock, can_open, FALSE);

    /* teleport if that lies in our nature; a monster with teleport
       control may choose to land next to the hero */
    if (mon_prop(mtmp, TELEPORT)
        && !rn2(ptr == &mons[PM_TENGU] ? 5 : 85)
        && !tele_restrict(mtmp)
        && !((mtmp->isshk || mtmp->ispriest) && mtmp->mpeaceful)) {
        /* the Amulet refuses this blink, as m_tele() refuses its
           carrier's item and trap teleports; it then moves normally */
        if (mon_has_amulet(mtmp)) {
            if (canseemon(mtmp))
                pline_mon(mtmp, "%s seems disoriented for a moment.",
                          Monnam(mtmp));
        } else {
            if (!decide_to_teleport(mtmp) || rn2(2))
                (void) rloc(mtmp, RLOC_MSG);
            else
                mnexto(mtmp, RLOC_MSG);
            return postmov(mtmp, ptr, omx, omy, MMOVE_MOVED,
                           seenflgs, can_tunnel, can_unlock, can_open, FALSE);
        }
    }
 not_special:
    if (u.uswallow && !mtmp->mflee && u.ustuck != mtmp)
        return MMOVE_MOVED;
    omx = mtmp->mx;
    omy = mtmp->my;
    ggx = mtmp->mux;
    ggy = mtmp->muy;
    appr = mtmp->mflee ? -1 : 1;
    if (mtmp->mconf || engulfing_u(mtmp)) {
        appr = 0;
    } else {
        boolean should_see = (couldsee(omx, omy)
                              && (levl[ggx][ggy].lit || !levl[omx][omy].lit)
                              && (dist2(omx, omy, ggx, ggy) <= 36));

        if (!mtmp->mcansee
            || (should_see && Invis && !mon_prop(mtmp, SEE_INVIS) && rn2(11))
            || is_obj_mappear(&gy.youmonst, STRANGE_OBJECT) || u.uundetected
            || (is_obj_mappear(&gy.youmonst, GOLD_PIECE) && !likes_gold(ptr))
            || (mtmp->mpeaceful && !mtmp->isshk) /* allow shks to follow */
            || ((monsndx(ptr) == PM_STALKER || ptr->mlet == S_BAT
                 || ptr->mlet == S_LIGHT) && !rn2(3)))
            appr = 0;

        /* unintelligent monsters won't realize a hiding tortle is a
           creature from far away, and even intelligent monsters may
           overlook it occasionally */
        if (Hidinshell && (is_animal(ptr) || mindless(ptr) || !rn2(6)))
            appr = 0;

        /* same for Druids that have used wildshape to change into
           their various forms */
        if (druid_form
            && (is_animal(ptr) || mindless(ptr) || !rn2(6)))
            appr = 0;

        /* same for Vampires that have shapechanged into their
           various forms */
        if (vampire_form
            && (is_animal(ptr) || mindless(ptr) || !rn2(6)))
            appr = 0;

        /* does this monster like to play keep-away? */
        if (is_skittish(ptr) && (dist2(omx, omy, ggx, ggy) < 10)
            && !mtmp->mberserk)
            appr = -1;

        if (appr == 1 && leppie_avoidance(mtmp))
            appr = -1;

        /* hostiles with a launcher and ammo try to stay away until the
           hero is close */
        appr = m_balks_at_approaching(appr, mtmp);

        /* ... unless they are currently berserk */
        if (mtmp->mberserk)
            appr = 1;

        /* support casters hang back while the hero is healthy */
        if (is_support(ptr) && !mtmp->mpeaceful
            && dist2(mtmp->mx, mtmp->my, mtmp->mux, mtmp->muy) < 4 * 4
            && ((Upolyd ? u.mhmax : u.uhpmax)
                < 4 * (Upolyd ? u.mh : u.uhp)))
            appr = -1;

        /* any monster holding the Amulet keeps away from the hero; the
           escape goal below turns an intelligent hostile carrier toward
           its way out when the level has one */
        if (mon_has_amulet(mtmp))
            appr = -1;

        if (!should_see && can_track(ptr)) {
            coord *cp;

            cp = gettrack(omx, omy);
            if (cp) {
                ggx = cp->x;
                ggy = cp->y;
            }
        }
    }

    /* Honey badgers prioritize royal jelly over the player; a fleeing
       one runs from the hero instead, as fleeing from the jelly could
       carry it straight at the hero */
    if (ptr == &mons[PM_HONEY_BADGER] && !mtmp->mpeaceful && appr == 1) {
        struct obj *otmp;
        int best_dist = COLNO * ROWNO; /* large number */
        coordxy jx = 0, jy = 0;

        /* Scan entire level for royal jelly */
        for (otmp = fobj; otmp; otmp = otmp->nobj) {
            if (is_royaljelly(otmp)) {
                int d = dist2(omx, omy, otmp->ox, otmp->oy);
                if (d < best_dist) {
                    best_dist = d;
                    jx = otmp->ox;
                    jy = otmp->oy;
                }
            }
        }
        /* If royal jelly found, override player-seeking goal */
        if (jx && jy) {
            ggx = jx;
            ggy = jy;
        }
        /* Otherwise fall through to normal player-seeking */
    }

    /* intelligent monsters with the Amulet of Yendor seek an escape
       route; mindless and animal monsters don't understand the
       Amulet's significance */
    if (!mtmp->mpeaceful && m_flees_with_amulet(mtmp)) {
        coordxy etx, ety;

        if (mon_escape_target(mtmp, &etx, &ety)) {
            ggx = etx;
            ggy = ety;
            appr = 1; /* approach escape route, override flee tendency */
            escape_goal_set = TRUE;
        }
    }

    /* getitems gates both the search for items below and the pickup
       in passing that postmov() does at the end of the move */
    if ((!mtmp->mpeaceful || !rn2(10)) && (!Is_rogue_level(&u.uz))
        /* monsters with the Amulet don't stop to pick up objects */
        && !mon_has_amulet(mtmp)) {
        boolean in_line = (lined_up(mtmp)
             && (distmin(mtmp->mx, mtmp->my, mtmp->mux, mtmp->muy)
                 <= (racial_throws_rocks(&gy.youmonst) ? 20
                                                       : (ACURRSTR / 2 + 1))));

        if (appr != 1 || !in_line) {
            /* Monsters in combat won't pick stuff up, avoiding the
             * situation where you toss arrows at it and it has nothing
             * better to do than pick the arrows up.
             */
            getitems = TRUE;
        }
    }

    if (getitems) {
        /* the goal and approach from before the search, kept for an
           item the monster turns out to be unable to walk to */
        coordxy sgx = ggx, sgy = ggy;
        int sappr = appr;

        if (m_search_items(mtmp, &ggx, &ggy, &mmoved, &appr, &item_goal))
            return postmov(mtmp, ptr, omx, omy, mmoved, seenflgs,
                           can_tunnel, can_unlock, can_open, getitems);
        /* an intelligent monster gives up an item it has no short
           walking route to and keeps its old goal and approach, so one
           the search turned from fleeing toward the item flees on;
           animals and the mindless stay greedy */
        if (item_goal && appr == 1 && mon_uses_pathfinding(mtmp)
            && accessible(ggx, ggy) && !m_item_in_reach(mtmp, ggx, ggy)) {
            ggx = sgx, ggy = sgy;
            appr = sappr;
            item_goal = FALSE;
        }
    }

    /* an approaching intelligent monster steers for the square where it
       thinks the hero is when that isn't the hero's own (displacement,
       invisibility, being underwater). Decided before mfndpos(), which
       moves mux,muy onto the hero once it finds the hero next to the
       monster. A track point stays on the hero-rooted map */
    image_goal = (!item_goal && !escape_goal_set
                  && ggx == mtmp->mux && ggy == mtmp->muy
                  && !u_at(ggx, ggy));

    /* don't tunnel if hostile and close enough to prefer a weapon,
       unless the player is in terrain that requires digging to reach */
    if (can_tunnel && racial_needspick(mtmp)
        && ((!mtmp->mpeaceful || Conflict)
            && dist2(mtmp->mx, mtmp->my, mtmp->mux, mtmp->muy) <= 8)
        && accessible(mtmp->mux, mtmp->muy))
        can_tunnel = FALSE;

    nix = omx;
    niy = omy;
    flag = mon_allowflags(mtmp);
    {
        int i, j, nx, ny, nearer;
        int jcnt, cnt;
        int ndist, nidist;
        coord *mtrk;

        cnt = mfndpos(mtmp, &mfp, flag);
        if (cnt == 0 && !is_unicorn(mtmp->data)) {
            if (find_defensive(mtmp, TRUE) && use_defensive(mtmp))
                return MMOVE_DONE;
            /* nowhere to go is a failed move too */
            m_worm_nomove(mtmp);
            return MMOVE_NOMOVES;
        }
        chcnt = 0;
        jcnt = min(MTSZ, cnt - 1);
        chi = -1;
        nidist = dist2(nix, niy, ggx, ggy);
        /* allow monsters be shortsighted on some levels for balance */
        if (!mtmp->mpeaceful && svl.level.flags.shortsighted
            && nidist > (couldsee(nix, niy) ? 144 : 36) && appr == 1)
            appr = 0;
        if (is_unicorn(ptr) && noteleport_level(mtmp)) {
            /* on noteleport levels, perhaps we cannot avoid hero */
            for (i = 0; i < cnt; i++)
                if (!(mfp.info[i] & NOTONL))
                    avoid = TRUE;
        }
        better_with_displacing =
            should_displace(mtmp, &mfp, ggx, ggy);

        /* Check once whether this monster steers by the BFS distance
           maps, and bring the relevant map up to date before the loop
           rather than checking every iteration */
        {
            /* the goal-rooted map serves an Amulet carrier's escape
               target regardless of appr - it needs to reach the
               target - and, when approaching, an item goal or the
               square where the monster thinks the hero is; other
               approaching intelligent monsters, trackers included,
               use the player-rooted map */
            boolean use_goal_pf = (mon_uses_pathfinding(mtmp)
                                   && (escape_goal_set
                                       || ((item_goal || image_goal)
                                           && appr == 1
                                           && accessible(ggx, ggy))));
            /* don't use pathfinding if the goal is in inaccessible
               terrain (such as rock) - the BFS can't find a path
               there, so greedy movement works better for tunneling
               monsters */
            boolean use_pathfinding = (!use_goal_pf && appr == 1
                                       && mon_uses_pathfinding(mtmp)
                                       && accessible(ggx, ggy));
            /* invariant: cur_pfdist always holds the active map's
               value at the current best candidate (nix, niy) */
            short cur_pfdist = PATHFIND_UNREACHABLE;
            /* whether the current best candidate lies in mtrack;
               a non-mtrack candidate always displaces an mtrack one */
            boolean pf_best_mtrack = FALSE;

            if (use_goal_pf) {
                ensure_escape_pathfind_map(ggx, ggy);
                cur_pfdist = gp.pathfind_escape_dist[nix][niy];
            } else if (use_pathfinding) {
                ensure_pathfind_map();
                cur_pfdist = gp.pathfind_dist[nix][niy];
            }
        for (i = 0; i < cnt; i++) {
            if (avoid && (mfp.info[i] & NOTONL))
                continue;
            nx = mfp.poss[i].x;
            ny = mfp.poss[i].y;

            if (m_avoid_kicked_loc(mtmp, nx, ny))
                continue;

            if (MON_AT(nx, ny) && (mfp.info[i] & ALLOW_MDISP)
                && !(mfp.info[i] & ALLOW_M) && !better_with_displacing)
                continue;
            if (appr != 0) {
                mtrk = &mtmp->mtrack[0];
                for (j = 0; j < jcnt; mtrk++, j++)
                    if (nx == mtrk->x && ny == mtrk->y)
                        if (rn2(4 * (cnt - j)))
                            goto nxti;
            }

            /* Intelligent monsters use pathfinding when approaching:
               most steer by the BFS map rooted at the player; Amulet
               carriers, item seekers and monsters chasing the hero's
               image by the map rooted at their goal */
            if (use_pathfinding || use_goal_pf) {
                short new_pfdist = use_goal_pf
                                       ? gp.pathfind_escape_dist[nx][ny]
                                       : gp.pathfind_dist[nx][ny];

                /*
                 * Pick the reachable adjacent square with minimum
                 * distance. To prevent oscillation when backtracking
                 * around obstacles, a square outside the monster's
                 * recent movement track always beats one inside it;
                 * mtrack squares are only a fallback.
                 */
                if (new_pfdist != PATHFIND_UNREACHABLE) {
                    boolean in_mtrack = FALSE;
                    boolean dominated, should_update = FALSE;

                    /* is this square in recent movement track? */
                    mtrk = &mtmp->mtrack[0];
                    for (j = 0; j < jcnt; mtrk++, j++) {
                        if (nx == mtrk->x && ny == mtrk->y) {
                            in_mtrack = TRUE;
                            break;
                        }
                    }

                    /* is this worse than current best candidate? */
                    dominated = (cur_pfdist != PATHFIND_UNREACHABLE
                                 && new_pfdist > cur_pfdist);

                    if (in_mtrack) {
                        /* mtrack: take if first, or if no non-mtrack
                           candidate yet and not worse than current
                           best */
                        if (mmoved == MMOVE_NOTHING
                            || (pf_best_mtrack && !dominated))
                            should_update = TRUE;
                    } else {
                        /* non-mtrack: always preferred over mtrack;
                           take if replacing mtrack, first, or better */
                        if (mmoved == MMOVE_NOTHING || pf_best_mtrack
                            || !dominated)
                            should_update = TRUE;
                    }

                    if (should_update) {
                        nix = nx;
                        niy = ny;
                        cur_pfdist = new_pfdist;
                        pf_best_mtrack = in_mtrack;
                        chi = i;
                        mmoved = MMOVE_MOVED;
                    }
                } else if (mmoved == MMOVE_NOTHING) {
                    /* unreachable - fall back to greedy movement if
                       no candidate has been banked yet */
                    nearer = ((ndist = dist2(nx, ny, ggx, ggy)) < nidist);
                    if (nearer) {
                        nix = nx;
                        niy = ny;
                        nidist = ndist;
                        cur_pfdist = PATHFIND_UNREACHABLE;
                        pf_best_mtrack = FALSE;
                        chi = i;
                        mmoved = MMOVE_MOVED;
                    }
                }
            } else {
                /* original greedy behavior for non-intelligent,
                   fleeing or wandering monsters */
                nearer = ((ndist = dist2(nx, ny, ggx, ggy)) < nidist);

                if ((appr == 1 && nearer) || (appr == -1 && !nearer)
                    || (!appr && !rn2(++chcnt))
                    || (mmoved == MMOVE_NOTHING)) {
                    nix = nx;
                    niy = ny;
                    nidist = ndist;
                    chi = i;
                    mmoved = MMOVE_MOVED;
                }
            }
 nxti:
            ;
        }
        } /* end use_pathfinding/cur_pfdist scope */
    }

    if (mmoved != MMOVE_NOTHING) {
        if (mmoved == MMOVE_MOVED && !u_at(nix, niy) && itsstuck(mtmp))
            return MMOVE_DONE;

        if (mmoved == MMOVE_MOVED && m_digweapon_check(mtmp, nix, niy))
            return MMOVE_DONE;

        /* If ALLOW_U is set, either it's trying to attack you, or it
         * thinks it is.  In either case, attack this spot in preference to
         * all others.
         */
        /* Actually, this whole section of code doesn't work as you'd expect.
         * Most attacks are handled in dochug().  It calls distfleeck(), which
         * among other things sets nearby if the monster is near you--and if
         * nearby is set, we never call m_move unless it is a special case
         * (confused, stun, etc.)  The effect is that this ALLOW_U (and
         * mfndpos) has no effect for normal attacks, though it lets a
         * confused monster attack you by accident.
         */
        assert(IndexOk(chi, mfp.info));
        if (mfp.info[chi] & ALLOW_U) {
            nix = mtmp->mux;
            niy = mtmp->muy;
        }
        if (u_at(nix, niy)) {
            mtmp->mux = u.ux;
            mtmp->muy = u.uy;
            return MMOVE_NOTHING;
        }
        /* The monster may attack another based on 1 of 2 conditions:
         * 1 - It may be confused.
         * 2 - It may mistake the monster for your (displaced) image.
         * Pets get taken care of above and shouldn't reach this code.
         * Conflict gets handled even farther away (movemon()).
         */
        if ((mfp.info[chi] & ALLOW_M) != 0
            || (nix == mtmp->mux && niy == mtmp->muy))
            return m_move_aggress(mtmp, nix, niy);

        /* a hider attacks from its cover but seldom ventures out of it;
           moving from one bit of cover to another is free */
        if (hides_under(ptr) && hider_cover_at(mtmp->mx, mtmp->my)
            && !hider_cover_at(nix, niy) && rn2(10))
            return MMOVE_NOTHING;

        if ((mfp.info[chi] & ALLOW_MDISP) != 0) {
            struct monst *mtmp2;
            int mstatus;

            mtmp2 = m_at(nix, niy); /* ALLOW_MDISP implies m_at() is !Null */
            mstatus = mdisplacem(mtmp, mtmp2, FALSE);
            /*[if either dies, this reports mtmp has died; is that correct?]*/
            if (mstatus & (M_ATTK_AGR_DIED | M_ATTK_DEF_DIED))
                return MMOVE_DIED;
            if (mstatus & M_ATTK_HIT)
                return MMOVE_MOVED;
            return MMOVE_DONE;
        }

        if (!m_in_out_region(mtmp, nix, niy))
            return MMOVE_DONE;
        /* m_in_out_region transition callback may kill mtmp;
           no current region triggers this, but guard against future ones */
        if (DEADMONSTER(mtmp))
            return MMOVE_DIED;

        if ((mfp.info[chi] & ALLOW_ROCK) && m_can_break_boulder(mtmp)) {
            (void) m_break_boulder(mtmp, nix, niy);
            return MMOVE_DONE;
        }

        m_postmove_effect(mtmp);

        /* move a normal monster; for a long worm, remove_monster() and
           place_monster() only manipulate the head; they leave tail as-is */
        remove_monster(omx, omy);
        place_monster(mtmp, nix, niy);
        msg_mon_movement(mtmp, omx, omy);
        /* for a long worm, insert a new segment to reconnect the head
           with the tail; worm_move() keeps the end of the tail if worm
           is scheduled to grow, removes that for move-without-growing */
        if (mtmp->wormno)
            worm_move(mtmp);

        maybe_unhide_at(mtmp->mx, mtmp->my);

        mon_track_add(mtmp, omx, omy);

        /* Intelligent Amulet carriers immediately escape via stairs
           or portal. Exception: priests in their temple guard the
           Amulet. Update old position display before the early
           return */
        if (m_flees_with_amulet(mtmp)) {
            if (mon_escape_with_amulet(mtmp)) {
                newsym(omx, omy); /* clear the vacated spot */
                /* the monster left the level; report it the same way
                   as a death so no caller touches it afterwards */
                return MMOVE_DIED;
            }
        }
    } else {
        if (is_unicorn(ptr) && rn2(2) && !tele_restrict(mtmp)) {
            (void) rloc(mtmp, RLOC_MSG);
            return MMOVE_MOVED;
        }
        /* for a long worm, shrink it (by discarding end of tail) when
           it has failed to move */
        m_worm_nomove(mtmp);
    }
    return postmov(mtmp, ptr, omx, omy, mmoved,
                   seenflgs, can_tunnel, can_unlock, can_open, getitems);
}

/* The part of m_move that deals with a monster attacking another monster (and
 * that monster possibly retaliating).
 * Extracted into its own function so that it can be called with monsters that
 * have special move patterns (shopkeepers, priests, etc) that want to attack
 * other monsters but aren't just roaming freely around the level (so allowing
 * m_move to run fully for them could select an invalid move).
 * x and y are the coordinates mtmp wants to attack.
 * Return values are the same as for m_move, but this function only return 2
 * (mtmp died) or 3 (mtmp made its move).
 */
int
m_move_aggress(struct monst *mtmp, coordxy x, coordxy y)
{
    struct monst *mtmp2;
    int mstatus = 0; /* M_ATTK_MISS */

    mtmp2 = m_at(x, y);
    if (mtmp2) {
        gb.bhitpos.x = x, gb.bhitpos.y = y;
        gn.notonhead = (x != mtmp2->mx || y != mtmp2->my);
        mstatus = mattackm(mtmp, mtmp2);
    }

    if ((mstatus & M_ATTK_AGR_DIED) || DEADMONSTER(mtmp)) /* aggressor died */
        return MMOVE_DIED;

    if ((mstatus & (M_ATTK_HIT | M_ATTK_DEF_DIED)) == M_ATTK_HIT
        && !mon_lost_in_rloc(mtmp2) /* knocked off the level */
        && rn2(4) && mtmp2->movement > rn2(NORMAL_SPEED)) {
        if (mtmp2->movement > NORMAL_SPEED)
            mtmp2->movement -= NORMAL_SPEED;
        else
            mtmp2->movement = 0;
        gb.bhitpos.x = mtmp->mx, gb.bhitpos.y = mtmp->my;
        gn.notonhead = FALSE;
        mstatus = mattackm(mtmp2, mtmp); /* return attack */
        /* note: at this point, defender is the original (moving) aggressor */
        if (mstatus & M_ATTK_DEF_DIED)
            return MMOVE_DIED;
    }
    return MMOVE_DONE;
}

/* returns TRUE if a mon can hide under the obj */
boolean
can_hide_under_obj(struct obj *obj)
{
/* uncomment '#define NO_HIDING_UNDER_STATUES' to prevent hiding under
 * statues; that was introduced to avoid nullifying statue traps but
 * isn't needed now that hiding at any non-pit trap site is disallowed */
/* #define NO_HIDING_UNDER_STATUES */
    struct trap *t;

    if (!obj || obj->where != OBJ_FLOOR)
        return FALSE;
    /* can't hide in/on/under traps (except pits) even when there is an
       object here; since obj is on floor, its <ox,oy> are up to date */
    if ((t = t_at(obj->ox, obj->oy)) != 0 && !is_pit(t->ttyp))
        return FALSE;
    /* can't hide under small amount of coins unless non-coins are also
       present; we expect coins to be a single stack but don't assume that */
    if (obj->oclass == COIN_CLASS) {
        long coinquan = 0L;

        do {
            /* 10 coins is arbitrary amount considered enough to hide under */
            if ((coinquan += obj->quan) >= 10L)
                break; /* fall through to other checks */
            obj = obj->nexthere;
            if (!obj)
                return FALSE; /* whole pile was less than 10 coins */
        } while (obj->oclass == COIN_CLASS);
    }
#ifdef NO_HIDING_UNDER_STATUES
    /*
     * 'obj' might have been changed, but only if we've skipped coins that
     * are on the top of a pile.  However, the statue loop will clobber it.
     */
    /* can't hide under statues regardless of pile stacking order */
    while (obj) {
        if (obj->otyp == STATUE)
            return FALSE;
        obj = obj->nexthere;
    }
    /*
     * If we reach here, 'obj' is now Null but wasn't earlier so the original
     * 'obj' can be hidden beneath.
     */
#undef NO_HIDING_UNDER_STATUES
#endif
    return TRUE; /* can hide under the object */
}

/* phrase naming the terrain a hides_under monster or hero can conceal
   itself in or under when no object there serves as cover, preposition
   and article included; Null when the terrain at <x,y> conceals nothing */
const char *
terrain_cover_phrase(coordxy x, coordxy y)
{
    switch (levl[x][y].typ) {
    case GRASS:
        return "in the grass";
    case SAND:
        return "in the sand";
    case SINK:
        return "under the sink";
    case ALTAR:
        return "under the altar";
    case THRONE:
        return "under the throne";
    case LADDER:
        return "under the ladder";
    case GRAVE:
        return "under the grave";
    default:
        break;
    }
    return (const char *) 0;
}

/* can the terrain at <x,y> conceal a hides_under monster or hero? */
boolean
concealing_terrain(coordxy x, coordxy y)
{
    return (terrain_cover_phrase(x, y) != 0);
}

/* is there anything at <x,y> a hider might be under: any object, or
   concealing terrain; the loose test, for sanity checks and for keeping
   a hider hidden */
boolean
concealed_spot(coordxy x, coordxy y)
{
    return (OBJ_AT(x, y) || concealing_terrain(x, y));
}

/* is there usable cover at <x,y>: concealing terrain, or a pile that
   can_hide_under_obj() accepts; never at a non-pit trap */
boolean
hider_cover_at(coordxy x, coordxy y)
{
    struct trap *t = t_at(x, y);

    if (t && !is_pit(t->ttyp))
        return FALSE;
    return (concealing_terrain(x, y)
            || can_hide_under_obj(svl.level.objects[x][y]));
}

void
dissolve_bars(coordxy x, coordxy y)
{
    levl[x][y].typ = (levl[x][y].edge == 1) ? DOOR
        : (Is_special(&u.uz) || *in_rooms(x, y, 0)) ? ROOM : CORR;
    levl[x][y].flags = 0; /* doormask = D_NODOOR */
    newsym(x, y);
    if (u_at(x, y))
        switch_terrain();
}

boolean
closed_door(coordxy x, coordxy y)
{
    return (boolean) (IS_DOOR(levl[x][y].typ)
                      && (levl[x][y].doormask & (D_LOCKED | D_CLOSED)));
}

boolean
accessible(coordxy x, coordxy y)
{
    /* use underlying terrain in front of closed drawbridge */
    int levtyp = SURFACE_AT(x, y);

    return (boolean) (ACCESSIBLE(levtyp) && !closed_door(x, y));
}

/* decide where the monster thinks you are standing */
void
set_apparxy(struct monst *mtmp)
{
    boolean notseen, notthere, gotu;
    int displ;
    coordxy mx = mtmp->mux, my = mtmp->muy;
    long umoney = money_cnt(gi.invent);

    /*
     * do cheapest and/or most likely tests first
     */

    /* pet knows your smell; grabber, or a rider whose steed is locked
       to you, still has hold of you; monsters which know where you are
       don't suddenly forget, if you haven't moved away; a telepathic
       monster finds a telepathic hero mind to mind */
    if (mtmp->mtame || ustuck_self_or_steed(mtmp) || u_at(mx, my)
        || (has_telepathy(mtmp) && (HTelepat || ETelepat))) {
            mtmp->mux = u.ux;
            mtmp->muy = u.uy;
            return;
    }

    notseen = (!mtmp->mcansee || (Invis && !mon_prop(mtmp, SEE_INVIS)));
    notthere = (Displaced && mtmp->data != &mons[PM_DISPLACER_BEAST]);
    /* add cases as required.  eg. Displacement ... */
    if (Underwater) {
        displ = 1;
    } else if (notseen) {
        /* Xorns can smell quantities of valuable metal
           like that in solid gold coins, treat as seen */
        displ = (mtmp->data == &mons[PM_XORN] && umoney) ? 0 : 1;
    } else if (notthere) {
        displ = couldsee(mx, my) ? 2 : 1;
    } else {
        displ = 0;
    }
    /* mon_unsure_of_hero() promises an exact, roll-free placement
       whenever none of the states above holds; keep the two in step */
    if (!displ) {
        mtmp->mux = u.ux;
        mtmp->muy = u.uy;
        return;
    }

    /* without something like the following, invisibility and displacement
       are too powerful */
    gotu = notseen ? !rn2(3) : notthere ? !rn2(4) : FALSE;

    if (!gotu) {
        int try_cnt = 0;

        do {
            if (++try_cnt > 200) {
                mx = u.ux;
                my = u.uy;
                break; /* punt */
            }
            mx = u.ux - displ + rn2(2 * displ + 1);
            my = u.uy - displ + rn2(2 * displ + 1);
        } while (!isok(mx, my)
                 || (displ != 2 && mx == mtmp->mx && my == mtmp->my)
                 || ((mx != u.ux || my != u.uy) && !passes_walls(mtmp->data)
                     && !(accessible(mx, my)
                          || (closed_door(mx, my)
                              && (can_ooze(mtmp) || can_fog(mtmp)))))
                 || !couldsee(mx, my));
    } else {
        mx = u.ux;
        my = u.uy;
    }

    mtmp->mux = mx;
    mtmp->muy = my;
}

/*
 * mon-to-mon displacement is a deliberate "get out of my way" act,
 * not an accidental bump, so we don't consider mstun or mconf in
 * undesired_disp().
 *
 * We do consider many other things about the target and its
 * location however.
 */
boolean
undesirable_disp(
    struct monst *mtmp, /* barging creature */
    coordxy x,
    coordxy y) /* spot 'mtmp' is considering moving to */
{
    boolean is_pet = (mtmp->mtame && !mtmp->isminion);
    struct trap *trap = t_at(x, y);

    if (is_pet) {
        /* Pets avoid a trap if you've seen it usually,
           unless ordered to ignore harmless traps */
        if (trap && trap->tseen && rn2(40)) {
            boolean dominated = has_edog(mtmp)
                && (EDOG(mtmp)->petstrat & PETSTRAT_IGNORETRAPS)
                && (trap->ttyp == SQKY_BOARD
                    || (trap->ttyp == RUST_TRAP_SET
                        && mtmp->data != &mons[PM_IRON_GOLEM]));

            if (!dominated)
                return TRUE;
        }
        /* Pets avoid cursed locations */
        if (cursed_object_at(x, y))
            return TRUE;

    /* Monsters avoid a trap if they've seen that type before */
    } else if (trap && rn2(40)
               && mon_knows_traps(mtmp, trap->ttyp)) {
        return TRUE;
    }

    /* oversimplification:  creatures that bargethrough can't swap places
       when target monster is in rock or closed door or water (in particular,
       avoid moving to spots where mondied() won't leave a corpse; doesn't
       matter whether barger is capable of moving to such a target spot if
       it were unoccupied) */
    if (!accessible(x, y)
        /* mondied() allows is_pool() as an exception to !accessible(),
           but we'll only do that if 'mtmp' is already at a water location
           so that we don't swap a water critter onto land */
        && !(is_pool(x, y) && is_pool(mtmp->mx, mtmp->my)))
        return TRUE;

    return FALSE;
}

/*
 * Inventory prevents passage under door.
 * Used by can_ooze() and can_fog().
 */
staticfn boolean
stuff_prevents_passage(struct monst *mtmp)
{
    struct obj *chain, *obj;

    /* a vampire's fog form carries its gear merged into the mist */
    if (vampire_form && is_whirly(gy.youmonst.data))
        return FALSE;

    if (mtmp == &gy.youmonst) {
        chain = gi.invent;
    } else {
        chain = mtmp->minvent;
    }
    for (obj = chain; obj; obj = obj->nobj) {
        int typ = obj->otyp;

        if (obj->oclass == COIN_CLASS && obj->quan > 100L)
            return TRUE;
        if (obj->oclass != GEM_CLASS && !(typ >= ARROW && typ <= BOOMERANG)
            && !(typ >= DAGGER && typ <= CRYSKNIFE) && typ != SLING
            && !is_cloak(obj) && typ != FEDORA && typ != TOQUE
            && !is_gloves(obj) && typ != JACKET && typ != CREDIT_CARD
            && !is_shirt(obj)
            && !(typ == CORPSE && verysmall(&safe_mons(obj->corpsenm)))
            && typ != FORTUNE_COOKIE && typ != CANDY_BAR && typ != PANCAKE
            && typ != LEMBAS_WAFER && typ != LUMP_OF_ROYAL_JELLY
            && obj->oclass != AMULET_CLASS && obj->oclass != RING_CLASS
            && obj->oclass != VENOM_CLASS && typ != SACK
            && typ != BAG_OF_HOLDING && typ != BAG_OF_TRICKS
            && !Is_candle(obj) && typ != OILSKIN_SACK && typ != LEASH
            && typ != STETHOSCOPE && typ != BLINDFOLD && typ != TOWEL
            && typ != PEA_WHISTLE && typ != MAGIC_WHISTLE
            && typ != MAGIC_MARKER && typ != TIN_OPENER && typ != SKELETON_KEY
            && typ != LOCK_PICK)
            return TRUE;
        if (Is_container(obj) && obj->cobj)
            return TRUE;
    }
    return FALSE;
}

boolean
can_ooze(struct monst *mtmp)
{
    if (!amorphous(mtmp->data) || stuff_prevents_passage(mtmp))
        return FALSE;
    return TRUE;
}

/* monster can change form into a fog if necessary */
boolean
can_fog(struct monst *mtmp)
{
    /* a tame vampire keeps its vampire form */
    if (!(svm.mvitals[PM_FOG_CLOUD].mvflags & G_GENOD) && is_vampshifter(mtmp)
        && !Protection_from_shape_changers && !stuff_prevents_passage(mtmp)
        && !mtmp->mtame)
        return TRUE;
    return FALSE;
}

/* this is called when a vampire turns into a fog cloud in order to move
   under a closed door; if it was sensed via telepathy or seen via
   infravision, its new fog cloud shape will disappear */
staticfn int
vamp_shift(
    struct monst *mon,
    struct permonst *ptr,
    boolean domsg)
{
    int reslt = 0;

    if (mon->data == ptr) {
        /* already right shape */
        reslt = 1;
    } else if (is_vampshifter(mon)) {
        reslt = newcham(mon, ptr, domsg ? NC_SHOW_MSG : NO_NC_FLAGS);
        /* shape-change message is given when vampshifter turns into a
           fog cloud in order to move under a closed door */
        display_nhwindow(WIN_MESSAGE, FALSE);
    }
    return reslt;
}

/*monmove.c*/
