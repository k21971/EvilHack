/* $NHDT-Header: NetHack 5.0 polyself.c 2026/06/20_22:26:43 NetHack-5.0:1.235 $ */
/*      Copyright (C) 1987, 1988, 1989 by Ken Arromdee */
/* NetHack may be freely redistributed.  See license for details. */

/*
 * Polymorph self routine.
 *
 * Note:  the light source handling code assumes that gy.youmonst.m_id
 * always remains 1 and gy.youmonst.mx will always remain 0 when it handles
 * the case of the player polymorphed into a light-emitting monster.
 *
 * Transformation sequences:
 *              /-> polymon                 poly into monster form
 *    polyself =
 *              \-> newman -> polyman       fail to poly, get human form
 *
 *    rehumanize -> polyman                 return to original form
 *
 *    polymon (called directly)             usually golem petrification
 */

#include "hack.h"

staticfn void check_strangling(boolean, boolean);
staticfn void polyman(const char *, const char *);
staticfn struct obj **dragon_merge_slot(void);
staticfn void dropp(struct obj *);
staticfn void useupp(struct obj *, unsigned);
staticfn void break_armor(void);
staticfn void drop_weapon(int);
staticfn void newman(void);
staticfn void polysense(void);
staticfn unsigned long form_seenres(void);
staticfn void uasmon_light(int);
staticfn void note_uasmon_install(void);

/* uasmon_generation moved to decl.h, decl.c
 * as gu.uasmon_generation for potential play_again initialization
 * support.
 */
//static unsigned long gu.uasmon_generation;
#ifdef UASMON_COUNTING_PER_MOVELOOP
static unsigned long uasmon_generation_delta,
    largest_uasmon_generation_delta = 0UL;
#endif

/* Every completed semantic hero-form installation gets a distinct serial.
   Overflow must not make a new generation look like an old one. */
staticfn void
note_uasmon_install(void)
{
#ifdef UASMON_COUNTING_PER_MOVELOOP
    uasmon_generation_delta =
        gu.uasmon_generation - gu.uasmon_top_of_moveloop;
    if (uasmon_generation_delta > largest_uasmon_generation_delta)
        largest_uasmon_generation_delta = uasmon_generation_delta;
#endif

    if (++gu.uasmon_generation == 0UL)
        panic("hero form generation overflow");
}

static const char no_longer_petrify_resistant[] =
    "No longer petrify-resistant, you";

/* the M_SEEN_foo bits for the resistances the hero's form grants */
staticfn unsigned long
form_seenres(void)
{
    unsigned long seenres = M_SEEN_NOTHING;
    int prop;

    for (prop = 1; prop <= LAST_PROP; prop++)
        if (u.uprops[prop].intrinsic & FROMFORM)
            seenres |= cvt_prop_to_mseenres((uchar) prop);
    return seenres;
}

/* update the gy.youmonst.data structure pointer and intrinsics */
void
set_uasmon(void)
{
    struct permonst *mdat = &mons[u.umonnum];
    struct permonst *racedat; /* the race's entry while unpolymorphed */
    boolean was_vampshifter = valid_vampshiftform(gy.youmonst.cham, u.umonnum);
    unsigned long old_seenres = form_seenres();

    /* large playable races adjust the size, weight, and speed of the
       hero's base monster entry; the undead races shamble along more
       slowly than the living; mons[] is writable on this fork and
       only reset at program startup, so reapply on each form change
       to cover new games, restores, and returns from polymorph */
    if (!Upolyd) {
        if (Race_if(PM_GIANT) || Race_if(PM_CENTAUR)) {
            mdat->cwt = 2200;
            mdat->mmove = Race_if(PM_GIANT) ? 10 : 18;
            mdat->msize = Race_if(PM_GIANT) ? MZ_HUGE : MZ_LARGE;
        } else if (Race_if(PM_TORTLE)) {
            mdat->cwt = 1600;
            mdat->mmove = 10;
            mdat->msize = MZ_LARGE;
        } else if (Race_if(PM_DRAUGR)) {
            mdat->mmove = 10;
        } else if (Race_if(PM_VAMPIRE)) {
            mdat->mmove = 15;
        }
    }

    set_mon_data(&gy.youmonst, mdat);
    /* raceptr(&gy.youmonst), without its const: immune_death_magic()
       hands the pointer to dmgtype() */
    racedat = Upolyd ? mdat : &mons[gu.urace.mnum];
    gy.youmonst.m_id = 1;

    if (Protection_from_shape_changers)
        gy.youmonst.cham = NON_PM;
    else if (is_vampire(gy.youmonst.data))
        gy.youmonst.cham = gy.youmonst.mnum;
    /* assume hero-as-chameleon/doppelganger/sandestin doesn't change shape */
    else if (!was_vampshifter)
        gy.youmonst.cham = NON_PM;
    u.mcham = gy.youmonst.cham; /* for save/restore since youmonst isn't */

#define PROPSET(PropIndx, ON)                          \
    do {                                               \
        if (ON)                                        \
            u.uprops[PropIndx].intrinsic |= FROMFORM;  \
        else                                           \
            u.uprops[PropIndx].intrinsic &= ~FROMFORM; \
    } while (0)
#define resist_from_form(MRtyp) \
    (((gy.youmonst.data->mresists | gy.youmonst.mintrinsics) & (MRtyp)) != 0)

    /* a skeletal dragon is immune to its own fixed breath element;
       gy.youmonst.mintrinsics is otherwise unused for the hero, so
       drive the resist_from_form() checks below through it, cleared
       on each form change so the immunity cannot outlast the form */
    gy.youmonst.mintrinsics &= ~(unsigned long) (MR_FIRE | MR_COLD | MR_SLEEP
                                                 | MR_DISINT | MR_ELEC
                                                 | MR_POISON | MR_ACID);
    if (mdat == &mons[PM_SKELETAL_DRAGON])
        gy.youmonst.mintrinsics |=
            sd_breath_resist((int) gy.youmonst.mbreathtyp);

    PROPSET(FIRE_RES, resist_from_form(MR_FIRE));
    PROPSET(COLD_RES, resist_from_form( MR_COLD));
    PROPSET(SLEEP_RES, resist_from_form(MR_SLEEP));
    PROPSET(DISINT_RES, resist_from_form(MR_DISINT));
    PROPSET(SHOCK_RES, resist_from_form(MR_ELEC));
    PROPSET(POISON_RES, resist_from_form(MR_POISON));
    PROPSET(ACID_RES, resist_from_form(MR_ACID));
    PROPSET(STONE_RES, resist_from_form(MR_STONE));
    PROPSET(PSYCHIC_RES, resist_from_form(MR_PSYCHIC));

    /* vulnerabilities; the stamped FROMFORM bit only feeds from_what()
       attribution - the Vulnerable_* macros mask it out and re-derive
       the form's vulnerability live through vulnerable_to() */
    PROPSET(VULN_FIRE, vulnerable_to(&gy.youmonst, AD_FIRE));
    PROPSET(VULN_COLD, vulnerable_to(&gy.youmonst, AD_COLD));
    PROPSET(VULN_ELEC, vulnerable_to(&gy.youmonst, AD_ELEC));
    PROPSET(VULN_ACID, vulnerable_to(&gy.youmonst, AD_ACID));
    /* species-level drain and magic resistance; the instance-level
       resists_drli() and resists_magm() would also count worn gear;
       a lycanthrope is drain resistant in human form too (is_were()
       only sees the beast form), which set_ulycn() relies on */
    PROPSET(DRAIN_RES, resists_drain(racedat) || ismnum(u.ulycn));
    PROPSET(STUN_RES, mon_resists_stun(&gy.youmonst));
    PROPSET(ANTIMAGIC, resists_mgc(mdat));
    PROPSET(SICK_RES, ptr_resists_sick(mdat));
    PROPSET(DEATH_RES, immune_death_magic(racedat));
    PROPSET(WERE_RES, resists_lycan(mdat));

    /* bat forms flit about stunned, except the vampire bat, which is
       one of a vampire hero's shapechange forms */
    PROPSET(STUNNED, (mdat == &mons[PM_STALKER]
                      || (is_bat(mdat) && mdat != &mons[PM_VAMPIRE_BAT])));
    PROPSET(HALLUC_RES, dmgtype(mdat, AD_HALU));
    PROPSET(SEE_INVIS, perceives(mdat));
    PROPSET(TELEPAT, telepathic(mdat));
    /* note that Infravision and Ultravision use mons[race] rather than
       usual mons[role] */
    PROPSET(INFRAVISION, infravision(racedat));
    PROPSET(ULTRAVISION, ultravision(racedat));
    PROPSET(INVIS, pm_invisible(mdat));
    PROPSET(TELEPORT, can_teleport(mdat));
    PROPSET(TELEPORT_CONTROL, control_teleport(mdat));
    PROPSET(LEVITATION, is_floater(mdat));
    PROPSET(JUMPING, is_jumper(mdat));
    /* floating eye is the only 'floater'; it is also flagged as a 'flyer';
       suppress flying for it so that enlightenment doesn't confusingly
       show latent flight capability always blocked by levitation; this
       property also checks race instead of role, so a crowned Infidel's
       demon wings fly (check_wings() below folds them under hard armor) */
    PROPSET(FLYING, (is_flyer(racedat) && !is_floater(racedat)));
    /* preserve racial flying for races that gain it at certain levels
       (illithids and vampires at level 12, aasimar at level 15); an
       aasimar's is its angelic wings, dormant while polymorphed (see
       HFlying_usable) */
    if ((Race_if(PM_ILLITHID) || Race_if(PM_VAMPIRE))
        && u.ulevel >= 12)
        HFlying |= FROMRACE;
    if (Race_if(PM_AASIMAR) && u.ulevel >= 15
        && u.ualign.abuse == 0)
        HFlying |= FROMRACE;
    if (!program_state.restoring) /* if loading, defer wings check
                                     until we have a steed */
        check_wings(TRUE);
    PROPSET(SWIMMING, is_swimmer(mdat));
    /* [don't touch MAGICAL_BREATHING here; both Amphibious and Breathless
       key off of it but include different monster forms...] */
    PROPSET(PASSES_WALLS, passes_walls(mdat));
    PROPSET(REGENERATION, regenerates(mdat));
    PROPSET(REFLECTING, (mdat == &mons[PM_SILVER_DRAGON]));
    PROPSET(DISPLACED, is_displaced(mdat));
    PROPSET(BLINDED, !haseyes(mdat));
    PROPSET(BLND_RES, (dmgtype_fromattack(mdat, AD_BLND, AT_EXPL)
                       || dmgtype_fromattack(mdat, AD_BLND, AT_GAZE)));
#undef PROPSET
#undef resist_from_form

    /* once the hero loses a form's resistance, monsters watching will
       try that element again, as for an item's base property in
       setworn(); nobody watches a game being restored */
    if (!program_state.restoring)
        monstunseesu(old_seenres & ~form_seenres());

    /* nonliving monster forms and the undead by race cannot wither */
    if (nonliving(mdat) || racial_zombie(&gy.youmonst)
        || racial_vampire(&gy.youmonst))
        BWithering |= FROMFORM;
    else
        BWithering &= ~FROMFORM;

    /* whether the player is flying/floating depends on their steed,
       which won't be known during the restore process: but BFlying
       and BStealth should be set correctly already in that case, so
       there's nothing to do; nor is there a wielded weapon to drop,
       since inventory is read back after this */
    if (!program_state.restoring) {
        /* the new form may not be able to hold what the old one did */
        drop_weapon(1);
        float_vs_flight(); /* maybe toggle (BFlying & I_SPECIAL) */
    }
    polysense();

#ifdef STATUS_HILITES
    if (VIA_WINDOWPORT())
        status_initialize(REASSESS_ONLY);
#endif
    note_uasmon_install();
    /* we can reset this now, having just done what it is meant to trigger */
    gw.were_changes = 0L;
}

/* is the hero held in or on the floor, so that no lift (the hero's own or
   a steed's) can raise the hero? A pit lets lift through */
boolean
u_held_down(void)
{
    /* a hold lasts until set_utrap() or reset_utrap() clears its type:
       an escape that counts u.utrap down to 0 tells of it before calling
       reset_utrap(), and the status update for that message must not
       lift the block before reset_utrap() can report the change */
    return (u.utraptype != TT_NONE
            /* a buried ball's chain waiting behind a pit still holds the
               hero down */
            && (u.utraptype != TT_PIT || u.utether_pending));
}

/* Levitation overrides Flying; set or clear BFlying|I_SPECIAL */
void
float_vs_flight(void)
{
    boolean stuck_in_floor = u_held_down();

    /* floating overrides flight; so does being trapped in the floor,
       which also keeps a flying or floating steed and its rider down, so
       the block is set whether or not the hero has flight of their own */
    if ((HLevitation || ELevitation) || stuck_in_floor)
        BFlying |= I_SPECIAL;
    else
        BFlying &= ~I_SPECIAL;
    /* being trapped on the ground (bear trap, web, molten lava survived
       with fire resistance, former lava solidified via cold, tethered
       to a buried iron ball) overrides floating--the floor is reachable */
    if ((HLevitation || ELevitation) && stuck_in_floor)
        BLevitation |= I_SPECIAL;
    else
        BLevitation &= ~I_SPECIAL;

    /* riding blocks stealth unless hero+steed fly, so a change in flying
       might cause a change in stealth */
    steed_vs_stealth();

    disp.botl = TRUE;
}

/* would the hero float or fly if no hold (u.utrap) kept the lift down?
   float_vs_flight() is the only setter of the I_SPECIAL block bits */
boolean
u_lift_unheld(void)
{
    long save_BLev = BLevitation, save_BFly = BFlying;
    boolean res;

    BLevitation &= ~I_SPECIAL;
    /* floating still overrides flight */
    if (!(HLevitation || ELevitation))
        BFlying &= ~I_SPECIAL;
    res = (Levitation || Flying);
    BLevitation = save_BLev;
    BFlying = save_BFly;
    return res;
}

/* would the hero float or fly once out of terrain that blocks the lift
   (solid rock or a tree being phased through, a closed door, a wall of
   water or lava)? switch_terrain() is the only setter of the
   FROMOUTSIDE block bits and clears them on stepping onto different
   terrain that does not block; holds (I_SPECIAL) still keep the hero
   down */
boolean
u_lift_unenclosed(void)
{
    long save_BLev = BLevitation, save_BFly = BFlying;
    boolean res;

    BLevitation &= ~FROMOUTSIDE;
    BFlying &= ~FROMOUTSIDE;
    res = (Levitation || Flying);
    BLevitation = save_BLev;
    BFlying = save_BFly;
    return res;
}

/* would the hero fly without the steed's own flight or floating? */
boolean
u_flies_unmounted(void)
{
    struct monst *steed = u.usteed;
    boolean res;

    u.usteed = (struct monst *) 0; /* the Flying test reads the steed */
    res = (Flying != 0);
    u.usteed = steed;
    return res;
}

/* riding blocks stealth unless hero+steed fly */
void
steed_vs_stealth(void)
{
    if (u.usteed && !Flying && !Levitation)
        BStealth |= FROMOUTSIDE;
    else
        BStealth &= ~FROMOUTSIDE;
}

/* for changing into form that's immune to strangulation */
staticfn void
check_strangling(boolean on, boolean noisy)
{
    /* suffocating due to being engulfed by something with a suffocation
       attack, versus due to wearing an amulet of strangulation; we assume
       that suffocation isn't actually strangulation, and the hero is OK
       if it can breathe in there (breathless, or amphibious inside a
       watery engulfer) */
    boolean from_mon = (u.uswallow && u.ustuck
                        && attacktype_fordmg(u.ustuck->data,
                                             AT_ENGL, AD_WRAP));
    boolean from_amul = (uamul && uamul->otyp == AMULET_OF_STRANGULATION);

    /* on -- maybe resume strangling */
    if (on) {
        boolean was_strangled = (Strangled != 0L);
        /* a suffocating engulfer the hero can't breathe inside owns a
           countdown that a change of form doesn't restart */
        boolean engulf_chokes = (from_mon && !engulf_air_ok(u.ustuck));

        /* when Strangled is already set, polymorphing from one
           vulnerable form into another causes the counter to be reset,
           except that a choking engulfer's shorter count runs on */
        if (from_amul && can_be_strangled(&gy.youmonst)) {
            if (!engulf_chokes || !Strangled || Strangled > 6L)
                Strangled = 6L;
            disp.botl = TRUE;
            Your("%s %s your %s!", simpleonames(uamul),
                 was_strangled ? "still constricts" : "begins constricting",
                 body_part(NECK)); /* "throat" */
            makeknown(AMULET_OF_STRANGULATION);
        } else if (engulf_chokes) {
            if (!Strangled) {
                Strangled = 6L;
                disp.botl = TRUE;
                if (noisy)
                    You("can't breathe in here!");
            } else if (noisy) {
                You("still can't breathe!");
            }
        }

    /* off -- maybe block strangling */
    } else if (Strangled) {
        /* an amulet that can still choke the new form keeps its clock
           running, so the on arm says it "still constricts" */
        if (from_mon && engulf_air_ok(u.ustuck)
            && !(from_amul && can_be_strangled(&gy.youmonst))) {
            Strangled = 0L;
            disp.botl = TRUE;
            if (noisy)
                You("don't seem to need air anymore.");
        }
        /* the engulf arms above own a suffocating engulfer's countdown;
           every other source (the amulet, being buried) ends with a form
           that cannot be strangled */
        if (!from_mon && Strangled && !can_be_strangled(&gy.youmonst)) {
            Strangled = 0L;
            disp.botl = TRUE;
            You("are no longer being strangled.");
        }
    }
}

/* update the hero's light source to match the form u.umonnum names;
   'old_light' is emits_light() for the form being replaced.
   Every place which changes the hero's form calls this just ahead of
   set_uasmon(), so that "the form emits light" and "a light source
   exists" can never disagree -- not even for the duration of a
   re-entrant callback: set_uasmon() drops what the new form can't hold,
   which can end in a fall that reverts the form, and that revert has
   to find the light source of the form it replaces. */
staticfn void
uasmon_light(int old_light)
{
    int new_light = emits_light(&mons[u.umonnum]);

    if (old_light != new_light) {
        if (old_light)
            del_light_source(LS_MONSTER, monst_to_any(&gy.youmonst));
        if (new_light == 1)
            ++new_light; /* otherwise it's undetectable */
        if (new_light)
            new_light_source(u.ux, u.uy, new_light, LS_MONSTER,
                             monst_to_any(&gy.youmonst));
    }
}

DISABLE_WARNING_FORMAT_NONLITERAL

/* make a (new) human out of the player */
staticfn void
polyman(const char *fmt, const char *arg)
{
    boolean sticking = (sticks(gy.youmonst.data) && u.ustuck && !u.uswallow),
            was_mimicking = (U_AP_TYPE != M_AP_NOTHING);
    boolean was_blind = !!Blind,
            had_see_invis = !!See_invisible,
            /* the normal form can start or stop underwater vision */
            old_uwvis = (Underwater && See_underwater);
    /* the form's wings while polymorphed, else the normal body's */
    boolean had_wings = u_big_wings(), wings_news;
    int old_light = emits_light(gy.youmonst.data);

    /* the normal form may neither fly nor float, and a revert can come
       deep inside an attack (rehumanize() from losehp()); ask moveloop
       for a landing, which the pool arm below may well make first */
    if (Levitation || Flying)
        defer_landing(Levitation ? LANDING_FLOAT : LANDING_FLY);

    if (Upolyd) {
        u.acurr = u.macurr; /* restore old attribs */
        u.amax = u.mamax;
        u.umonnum = u.umonster;
        flags.female = u.mfemale;
    }

    /* ahead of set_uasmon(), whose drop_weapon() may have more to say */
    urgent_pline(fmt, arg);

    uasmon_light(old_light);
    set_uasmon();

    u.mh = u.mhmax = 0;
    u.mtimedone = 0;
    skinback(FALSE);
    /* set_uasmon() checked the wings while a merged dragon-scaled suit
       was still the skin; it is body armor again */
    check_wings(TRUE);
    u.uundetected = 0;

    if (sticking)
        uunstick(TRUE);
    find_ac();
    if (was_mimicking) {
        if (gm.multi < 0)
            unmul("");
        gy.youmonst.m_ap_type = M_AP_NOTHING;
        gy.youmonst.mappearance = 0;
    }

    newsym(u.ux, u.uy);

    /* a winged race's wings (a crowned Infidel's demonic ones, an
       aasimar's angelic ones) come back with the normal form; angelic
       wings sprouting for the first time are told below instead */
    wings_news = aasimar_wings_pending();
    if (!had_wings && u_big_wings() && !wings_news) {
        Your("%s wings unfurl from your back.",
             Race_if(PM_AASIMAR) ? "angelic" : "demonic");
        if (BFlying & W_ARM)
            You("fold your wings under your suit.");
    }

    /* an aasimar's penalty and grant changes made in the form went
       untold; tell them now that the armor is back in place */
    aasimar_announce_pending();

    /* check whether player foolishly genocided self while poly'd */
    if (ugenocided()) {
        /* intervening activity might have clobbered genocide info */
        struct kinfo *kptr = find_delayed_killer(POLYMORPH);

        if (kptr != (struct kinfo *) 0 && kptr->name[0]) {
            svk.killer.format = kptr->format;
            Strcpy(svk.killer.name, kptr->name);
        } else {
            svk.killer.format = KILLED_BY;
            Strcpy(svk.killer.name, "self-genocide");
        }
        dealloc_killer(kptr);
        done(GENOCIDED);
    }

    if (!!See_invisible ^ had_see_invis)
        set_mimic_blocking(); /* See_invisible just toggled */

    if (u.twoweap && !could_twoweap(gy.youmonst.data))
        untwoweapon();

    if (u.utrap && u.utraptype == TT_PIT) {
        set_utrap(rn1(6, 2), TT_PIT); /* time to escape resets */
    }
    if (was_blind && !Blind) { /* reverting from eyeless */
        set_itimeout(&HBlinded, 1L);
        make_blinded(0L, TRUE); /* remove blindness */
    }
    /* as polymon() does: the normal form may need no air inside a
       suffocating engulfer (a draugr, a vampire, a tortle in a watery
       one), so stop first, then maybe resume */
    check_strangling(FALSE, FALSE); /* maybe stop strangling */
    check_strangling(TRUE, TRUE);

    if (!Levitation && !u.ustuck && is_pool_or_lava(u.ux, u.uy))
        spoteffects(TRUE);

    /* as in polymon(): redraw for a change in underwater sight */
    if (old_uwvis != (Underwater && See_underwater)) {
        vision_reset();
        docrt();
    }
    see_monsters();
}

RESTORE_WARNING_FORMAT_NONLITERAL

void
change_sex(void)
{
    /* Some monsters are always of one sex and their sex can't be changed;
     * Succubi/incubi can change, but are handled below.
     *
     * !Upolyd check necessary because is_male() and is_female()
     * may be true for certain roles
     */
    if (!Upolyd
        || (!is_male(gy.youmonst.data) && !is_female(gy.youmonst.data)
            && !is_neuter(gy.youmonst.data)))
        flags.female = !flags.female;
    if (Upolyd) /* poly'd: also change saved sex */
        u.mfemale = !u.mfemale;
    max_rank_sz(); /* [this appears to be superfluous] */
    if ((Upolyd ? u.mfemale : flags.female) && gu.urole.name.f)
        Strcpy(svp.pl_character, gu.urole.name.f);
    else
        Strcpy(svp.pl_character, gu.urole.name.m);
    if (!Upolyd) {
        u.umonnum = u.umonster;
    } else if (u.umonnum == PM_AMOROUS_DEMON) {
        flags.female = !flags.female;
#if 0
        /* change monster type to match new sex; disabled with
           PM_AMOROUS_DEMON */
        u.umonnum = (u.umonnum == PM_SUCCUBUS) ? PM_INCUBUS : PM_SUCCUBUS;
#endif
        set_uasmon();
    }
}

/* log a message if non-poly'd hero's gender has changed */
void
livelog_newform(boolean viapoly, int oldgend, int newgend)
{
    char buf[BUFSZ];
    const char *oldrole, *oldrank, *newrole, *newrank;

    /*
     * TODO?
     *  Give other logging feedback here instead of in newman().
     */

    if (!Upolyd) {
        if (newgend != oldgend) {
            oldrole = (oldgend && gu.urole.name.f) ? gu.urole.name.f
                                                  : gu.urole.name.m;
            newrole = (newgend && gu.urole.name.f) ? gu.urole.name.f
                                                  : gu.urole.name.m;
            oldrank = rank_of(u.ulevel, Role_switch, oldgend);
            newrank = rank_of(u.ulevel, Role_switch, newgend);
            Sprintf(buf, "%.10s %.30s", genders[flags.female].adj, newrank);
            livelog_printf(LL_MINORAC, "%s into %s",
                           viapoly ? "polymorphed" : "transformed",
                           an(strcmp(newrole, oldrole) ? newrole
                              : strcmp(newrank, oldrank) ? newrank
                                : buf));
        }
    }
}

staticfn void
newman(void)
{
    const char *newform;
    int i, oldlvl, newlvl, oldgend, newgend, hpmax, enmax;

    oldlvl = u.ulevel;
    newlvl = oldlvl + rn1(5, -2);     /* new = old + {-2,-1,0,+1,+2} */
    if (newlvl > 127 || newlvl < 1) { /* level went below 0? */
        goto dead; /* old level is still intact (in case of lifesaving) */
    }
    if (newlvl > MAXULEV)
        newlvl = MAXULEV;
    /* If your level goes down, your peak level goes down by
       the same amount so that you can't simply use blessed
       full healing to undo the decrease.  But if your level
       goes up, your peak level does *not* undergo the same
       adjustment; you might end up losing out on the chance
       to regain some levels previously lost to other causes. */
    if (newlvl < oldlvl)
        u.ulevelmax -= (oldlvl - newlvl);
    if (u.ulevelmax < newlvl)
        u.ulevelmax = newlvl;
    u.ulevel = newlvl;

    oldgend = poly_gender();
    if (gs.sex_change_ok && !rn2(10))
        change_sex();

    adjabil(oldlvl, (int) u.ulevel);

    /* random experience points for the new experience level */
    u.uexp = rndexp(FALSE);

    /* set up new attribute points (particularly Con) */
    redist_attr();

    /*
     * New hit points:
     *  remove "level gain"-based HP from any extra HP accumulated
     *  (the "extra" might actually be negative);
     *  modify the extra, retaining {80%, 90%, 100%, or 110%};
     *  add in newly generated set of level-gain HP.
     *
     * (This used to calculate new HP in direct proportion to old HP,
     * but that was subject to abuse:  accumulate a large amount of
     * extra HP, drain level down to 1, then polyself to level 2 or 3
     * [lifesaving capability needed to handle level 0 and -1 cases]
     * and the extra got multiplied by 2 or 3.  Repeat the level
     * drain and polyself steps until out of lifesaving capability.)
     */
    hpmax = u.uhpmax;
    for (i = 0; i < oldlvl; i++)
        hpmax -= (int) u.uhpinc[i];
    /* hpmax * rn1(4,8) / 10; 0.95*hpmax on average */
    hpmax = rounddiv((long) hpmax * (long) rn1(4, 8), 10);
    for (i = 0; (u.ulevel = i) < newlvl; i++)
        hpmax += newhp();
    if (hpmax < u.ulevel)
        hpmax = u.ulevel; /* min of 1 HP per level */
    /* retain same proportion for current HP; u.uhp * hpmax / u.uhpmax */
    u.uhp = rounddiv((long) u.uhp * (long) hpmax, u.uhpmax);
    setuhpmax(hpmax, TRUE); /* might reduce u.uhp */
    /*
     * Do the same for spell power.
     */
    enmax = u.uenmax;
    for (i = 0; i < oldlvl; i++)
        enmax -= (int) u.ueninc[i];
    enmax = rounddiv((long) enmax * (long) rn1(4, 8), 10);
    for (i = 0; (u.ulevel = i) < newlvl; i++)
        enmax += newpw();
    if (enmax < u.ulevel)
        enmax = u.ulevel;
    u.uen = rounddiv((long) u.uen * (long) enmax,
                     ((u.uenmax < 1) ? 1 : u.uenmax));
    u.uenmax = enmax;
    /* [should alignment record be tweaked too?] */

    u.uhunger = rn1(500, 500);
    if (Sick)
        make_sick(0L, (char *) 0, FALSE, SICK_ALL);
    if (Stoned)
        make_stoned(0L, (char *) 0, 0, (char *) 0);
    if (u.uhp <= 0) {
        if (Polymorph_control) { /* even when Stunned || Unaware */
            if (u.uhp <= 0)
                u.uhp = 1;
        } else {
 dead:      /* we come directly here if experience level went to 0 or less */
            urgent_pline(
                     "Your new form doesn't seem healthy enough to survive.");
            svk.killer.format = KILLED_BY_AN;
            Strcpy(svk.killer.name, "unsuccessful polymorph");
            done(DIED);
            /* must have been life-saved to get here */
            newuhs(FALSE);
            encumber_msg(); /* used to be done by redist_attr() */
            return; /* lifesaved */
        }
    }
    newuhs(FALSE);
    /* use saved gender we're about to revert to, not current */
    newform = ((Upolyd ? u.mfemale : flags.female) && gu.urace.individual.f)
                ? gu.urace.individual.f
                : (gu.urace.individual.m)
                   ? gu.urace.individual.m
                   : gu.urace.noun;
    polyman("You feel like a new %s!", newform);
    /* when this ends a polymorph, the original form may not fit what
       the polymorphed one wore */
    break_armor();
    drop_weapon(1);

    newgend = poly_gender();
    /* note: newman() bypasses achievements for new ranks attained and
       doesn't log "new <form>" when that isn't accompanied by level change */
    if (newlvl != oldlvl)
        livelog_printf(LL_MINORAC, "became experience level %d as a new %s",
                       newlvl, newform);
    else
        livelog_newform(TRUE, oldgend, newgend);

    if (Slimed) {
        Your("body transforms, but there is still slime on you.");
        make_slimed(10L, (const char *) 0);
    }

    disp.botl = TRUE;
    see_monsters();
    encumber_msg();

    retouch_equipment(2);
    if (!uarmg)
        selftouch(no_longer_petrify_resistant);
}

/* #wildshape menu for Druid heroes; pick one of the druid forms
   available at the hero's experience level and transform via
   polymon() */
void
druid_wildshape(void)
{
    winid win;
    menu_item *selected;
    anything any;
    int i, n;
    /* how much alignment abuse (or the lack of it) affects the
       cooldown between wildshape uses */
    int abuse = ((u.ualign.abuse == 0) ? -1000
                 : (u.ualign.abuse < 5) ? 100
                   : (u.ualign.abuse < 15) ? 200
                     : (u.ualign.abuse < 30) ? 500
                       : (u.ualign.abuse < 50) ? 1000
                         : 2000);

    if (Unchanging) {
        You("fail to transform!");
        return;
    }

    /* polymon() ends a tortle's shell once a form is picked; backing
       out of the menu leaves a hidden hero hidden */
    win = create_nhwindow(NHW_MENU);
    start_menu(win, MENU_BEHAVE_STANDARD);
    any = cg.zeroany;

    for (i = LOW_PM; i < NUMMONS; i++) {
        if (u.ulevel >= 20) {
            if (!all_druid_forms(i))
                continue;
        } else if (u.ulevel >= 14) {
            if (!druid_form_A(i)
                && !druid_form_B(i)
                && !druid_form_C(i))
                continue;
        } else if (u.ulevel >= 8) {
            if (!druid_form_A(i)
                && !druid_form_B(i))
                continue;
        } else if (u.ulevel >= 3) {
            if (!druid_form_A(i))
                continue;
        } else {
            /* extra guard, otherwise potentially
               all monsters become available */
            continue;
        }
        any.a_int = i;
        add_menu(win, &nul_glyphinfo, &any, 0, 0, ATR_NONE, NO_COLOR,
                 mons[i].pmnames[NEUTRAL], MENU_ITEMFLAGS_NONE);
    }
    end_menu(win, "Pick a form to change into.");
    n = select_menu(win, PICK_ONE, &selected);
    destroy_nhwindow(win);
    if (n > 0) {
        i = selected[0].item.a_int;
        free((genericptr_t) selected);
        /* set timer for next allowed use of wildshape only if
           the transformation actually took place; polymon()
           returns 0 if the chosen form was genocided.
           3600-4000 turns approximates Druids being able to
           use wildshape three times a day (ad&d rules); how
           alignment is abused (or not abused) can affect the
           amount of turns needed to wait between wildshape
           uses */
        if (polymon(i))
            u.uwildshape += rn1((u.ualign.abuse == 0) ? 201 : 401,
                                (3600 + abuse));
    } else {
        /* player hit ESC/did not make a selection */
        return;
    }
    return;
}

/* #shapechange menu for vampire heroes; pick one of the vampire
   shift forms and transform via polymon() */
void
vampire_shapechange(void)
{
    winid win;
    menu_item *selected;
    anything any;
    int i, n;
    /* how much alignment abuse (or the lack of it) affects the
       cooldown between shapechange uses */
    int abuse = ((u.ualign.abuse == 0) ? -1000
                 : (u.ualign.abuse < 5) ? 100
                   : (u.ualign.abuse < 15) ? 200
                     : (u.ualign.abuse < 30) ? 500
                       : (u.ualign.abuse < 50) ? 1000
                         : 2000);

    if (Unchanging) {
        You("fail to transform!");
        return;
    }

    win = create_nhwindow(NHW_MENU);
    start_menu(win, MENU_BEHAVE_STANDARD);
    any = cg.zeroany;

    for (i = LOW_PM; i < NUMMONS; i++) {
        if (u.ulevel >= 1) {
            if (!all_vampire_forms(i))
                continue;
        } else {
            /* extra guard, otherwise potentially
               all monsters become available */
            continue;
        }
        any.a_int = i;
        add_menu(win, &nul_glyphinfo, &any, 0, 0, ATR_NONE, NO_COLOR,
                 mons[i].pmnames[NEUTRAL], MENU_ITEMFLAGS_NONE);
    }
    end_menu(win, "Pick a form to change into.");
    n = select_menu(win, PICK_ONE, &selected);
    destroy_nhwindow(win);
    if (n > 0) {
        i = selected[0].item.a_int;
        free((genericptr_t) selected);
        /* set timer for next allowed use of shapechange only
           if the transformation actually took place; polymon()
           returns 0 if the chosen form was genocided.
           3600-4000 turns; how alignment is abused (or not
           abused) can affect the amount of turns needed to
           wait between shapechange uses */
        if (polymon(i))
            u.uvampireshape += rn1((u.ualign.abuse == 0) ? 201 : 401,
                                   (3600 + abuse));
    } else {
        /* player hit ESC/did not make a selection */
        return;
    }

    /* only remove racial flying if we're polymorphed and the new form
       can't fly, but preserve it for vampires that naturally gain
       flying at level twelve */
    if ((HFlying & FROMRACE) && !is_flyer(gy.youmonst.data)) {
        /* Don't remove racial flying if we're in our natural form and
           should have it */
        if (!(Race_if(PM_VAMPIRE) && u.ulevel >= 12)) {
            HFlying &= ~FROMRACE;
            disp.botl = TRUE;
            You_feel("gravity's pull!");
            spoteffects_in_place(TRUE);
        }
    }
    return;
}

/* the worn slot holding the dragon armor a polymorph merges the hero
   with: a dragon-scaled suit, else bare scales worn as a cloak (giants
   can wear them with no suit under); null when there is none */
staticfn struct obj **
dragon_merge_slot(void)
{
    if (uarm && Is_dragon_scaled_armor(uarm))
        return &uarm;
    if (uarmc && Is_dragon_scales(uarmc))
        return &uarmc;
    return (struct obj **) 0;
}

void
polyself(int psflags)
{
    char buf[BUFSZ];
    int mntmp, class, tryct, gvariant = NEUTRAL;
    int old_wither, new_wither;
    boolean forcecontrol = ((psflags & POLY_CONTROLLED) != 0),
            low_control = ((psflags & POLY_LOW_CTRL) != 0),
            monsterpoly = ((psflags & POLY_MONSTER) != 0),
            formrevert = ((psflags & POLY_REVERT) != 0),
            draconian = (!uskin && armor_to_dragon(&gy.youmonst) != NON_PM),
            draconian_only = ((psflags & POLY_DRACONIAN) != 0),
            iswere = (ismnum(u.ulycn)),
            isvamp = (is_vampire(gy.youmonst.data)
                      || is_vampshifter(&gy.youmonst)
                      || (!Upolyd && Race_if(PM_VAMPIRE))),
            controllable_poly = Polymorph_control && !(Stunned || Unaware);

    if (Unchanging) {
        You("fail to transform!");
        return;
    }
    /* being Stunned|Unaware doesn't negate this aspect of Poly_control */
    if (!Polymorph_control && !forcecontrol && !draconian && !iswere
        && !isvamp) {
        if (rn2(20) > ACURR(A_CON)) {
            You1(shudder_for_moment);
            losehp(rnd(30), "system shock", KILLED_BY_AN);
            exercise(A_CON, FALSE);
            return;
        }
    }
    old_wither = Withering;
    mntmp = NON_PM;

    /* a tortle's shell doesn't come along to a new form */
    leave_shell();

    if (formrevert) {
        mntmp = gy.youmonst.cham;
        monsterpoly = TRUE;
        controllable_poly = FALSE;
    }

    if (forcecontrol && low_control
        && (draconian || monsterpoly || isvamp || iswere))
        forcecontrol = FALSE;

    if (monsterpoly && isvamp)
        goto do_vampyr;
    if (draconian_only)
        goto do_merge;

    if (controllable_poly || forcecontrol) {
        buf[0] = '\0';
        tryct = 5;

        do {
            mntmp = NON_PM;
            getlin("Become what kind of monster? [type the name]", buf);
            (void) mungspaces(buf);
            if (*buf == '\033') {
                /* user is cancelling controlled poly */
                if (forcecontrol) { /* wizard mode #polyself */
                    pline1(Never_mind);
                    return;
                }
                Strcpy(buf, "*"); /* resort to random */
            }
            if (!strcmp(buf, "*") || !strcmp(buf, "random")) {
                /* explicitly requesting random result */
                tryct = 0; /* will skip thats_enough_tries */
                continue;  /* end do-while(--tryct > 0) loop */
            }
            class = 0;
            mntmp = name_to_mon(buf, &gvariant);
            if (mntmp < LOW_PM) {
 by_class:
                class = name_to_monclass(buf, &mntmp);
                if (class && mntmp == NON_PM)
                    mntmp = (draconian && class == S_DRAGON)
                            ? armor_to_dragon(&gy.youmonst)
                            : mkclass_poly(class);

            /* placeholder monsters are for corpses and all flagged
               M2_NOPOLY but they are reasonable polymorph targets;
               pick a suitable substitute (which might be geno'd) */
            } else if (is_placeholder(&mons[mntmp])
                       /* when your own race, fall to !polyok() case */
                       && !your_race(&mons[mntmp])
                       /* same for generic human, even if hero isn't human */
                       && mntmp != PM_HUMAN) {
                /* far less general than mkclass() */
                if (mntmp == PM_ORC)
                    mntmp = rn2(3) ? PM_HILL_ORC : PM_MORDOR_ORC;
                else if (mntmp == PM_ELF)
                    mntmp = rn2(3) ? PM_GREEN_ELF : PM_GREY_ELF;
                else if (mntmp == PM_GIANT)
                    mntmp = rn2(3) ? PM_STONE_GIANT : PM_HILL_GIANT;
                /* the other race placeholders (dwarf, gnome, centaur,
                   illithid, nymph, drow, aasimar, draugr, vampire, demon,
                   tortle) have no substitute here and fall through with
                   mntmp unchanged to the !polyok() refusal below, as
                   PM_HUMAN does */
            }

            if (mntmp < LOW_PM) {
                if (!class)
                    pline("I've never heard of such monsters.");
                else
                    You_cant("polymorph into any of those.");
            } else if (wizard && Upolyd
                       && (mntmp == u.umonster
                           /* "priest" and "priestess" match the monster
                              rather than the role; override that unless
                              the text explicitly contains "aligned" */
                           || (u.umonster == PM_CLERIC
                               && mntmp == PM_ALIGNED_PRIEST
                               && !strstri(buf, "aligned")))) {
                /* in wizard mode, picking own role while poly'd reverts to
                   normal without newman()'s chance of level or sex change */
                rehumanize();
                goto made_change;
            } else if (iswere && (were_beastie(mntmp) == u.ulycn
                                  || mntmp == counter_were(u.ulycn)
                                  || (Upolyd && mntmp == PM_HUMAN))) {
                goto do_shift;
            } else if (!polyok(&mons[mntmp])
                       /* Note:  humans are illegal as monsters, but an
                          illegal monster forces newman(), which is what
                          we want if they specified a human.... (unless
                          they specified a unique monster) */
                       && !(mntmp == PM_HUMAN
                            || (your_race(&mons[mntmp])
                                && (mons[mntmp].geno & G_UNIQ) == 0)
                            || mntmp == gu.urole.mnum)) {
                const char *pm_name;

                /* mkclass_poly() can pick a !polyok()
                   candidate; if so, usually try again */
                if (class) {
                    if (rn2(3) || --tryct > 0)
                        goto by_class;
                    /* no retries left; put one back on counter
                       so that end of loop decrement will yield
                       0 and trigger thats_enough_tries message */
                    ++tryct;
                }
                pm_name = pmname(&mons[mntmp], flags.female ? FEMALE : MALE);
                if (the_unique_pm(&mons[mntmp]))
                    pm_name = the(pm_name);
                else if (!type_is_pname(&mons[mntmp]))
                    pm_name = an(pm_name);
                You_cant("polymorph into %s.", pm_name);
            } else
                break;
        } while (--tryct > 0);

        if (!tryct)
            pline1(thats_enough_tries);
        /* allow skin merging, even when polymorph is controlled */
        if (draconian
            && (tryct <= 0 || mntmp == armor_to_dragon(&gy.youmonst)))
            goto do_merge;
        if (isvamp && (tryct <= 0 || mntmp == PM_WOLF || mntmp == PM_FOG_CLOUD
                       || is_bat(&mons[mntmp])))
            goto do_vampyr;
    } else if (draconian || iswere || isvamp) {
        /* special changes that don't require polyok() */
        if (draconian) {
 do_merge:
            /* armor_to_dragon() reads uskin first, so a hero who became
               a dragon by merging with armor can't be wearing other
               dragon armor while polymorphed */
            mntmp = armor_to_dragon(&gy.youmonst);
            if (mntmp == NON_PM) {
                impossible("polyself: no dragon armor to merge with?");
                return;
            }
            if (controllable_poly) {
                Sprintf(buf, "Become %s?",
                        an(pmname(&mons[mntmp], gvariant)));
                if (y_n(buf) != 'y')
                    return;
            }
            if (!(svm.mvitals[mntmp].mvflags & G_GENOD)) {
                struct obj **mergarm = dragon_merge_slot();
                struct obj *mergobj;
                unsigned was_lit;
                int arm_light;

                if (uskin) {
                    impossible("Already merged with some armor!");
                    return;
                } else if (!mergarm) {
                    impossible("No dragon armor / dragon cloak to merge?");
                    return;
                }
                /* the armor leaves its slot without setworn() and
                   skinback() will return it as worn, so settle a put-on
                   or take-off still under way for it: a piece going on
                   gets its effects now and one coming off stays on */
                mergobj = *mergarm;
                /* finishing a hard suit folds big wings, but the suit is
                   skin again a moment later: hold the landing for the
                   move loop, which skips a hero who is aloft again */
                iflags.in_lava_effects++;
                settle_don(mergobj);
                iflags.in_lava_effects--;
                /* a put-on's last step can still take the armor away
                   again (the scales' light ending a light-hating form):
                   merge only with the piece that was settled */
                if (uskin || dragon_merge_slot() != mergarm
                    || *mergarm != mergobj)
                    return;
                /* read after the put-on has finished: its last step is
                   what lights the scales */
                was_lit = (*mergarm)->lamplit;
                arm_light = artifact_light(*mergarm)
                                ? arti_light_radius(*mergarm) : 0;
                /* allow G_EXTINCT */
                You("merge with your scaly armor.");
                /* dragon scales remain intact as uskin */
                uskin = *mergarm;
                *mergarm = (struct obj *) 0;
                /* save/restore hack */
                uskin->owornmask |= I_SPECIAL;
                if (was_lit)
                    maybe_adjust_light(uskin, arm_light);
                update_inventory();
            }
        } else if (iswere) {
 do_shift:
            if (Upolyd && were_beastie(mntmp) != u.ulycn)
                mntmp = PM_HUMAN; /* Illegal; force newman() */
            else
                mntmp = u.ulycn;
        } else if (isvamp) {
 do_vampyr:
            if (mntmp < LOW_PM || (mons[mntmp].geno & G_UNIQ)) {
                /* the lowest vampires can't become wolves; when the
                   hero is already shifted, 'cham' tells which kind */
                int vamp = ismnum(gy.youmonst.cham) ? gy.youmonst.cham
                                                    : u.umonnum;

                mntmp = (vamp != PM_VAMPIRE_SOVEREIGN
                         && !rn2(10)) ? PM_WOLF
                                      : !rn2(4) ? PM_FOG_CLOUD
                                                : PM_VAMPIRE_BAT;
                if (ismnum(gy.youmonst.cham)
                    && !is_vampire(gy.youmonst.data) && !rn2(2))
                    mntmp = gy.youmonst.cham;
            }
            if (controllable_poly) {
                Sprintf(buf, "Become %s?",
                        an(pmname(&mons[mntmp], gvariant)));
                if (y_n(buf) != 'y')
                    return;
            }
        }
        /* if polymon fails, "you feel" message has been given
           so don't follow up with another polymon or newman;
           sex_change_ok left disabled here */
        if (mntmp == PM_HUMAN)
            newman(); /* werecritter */
        else
            (void) polymon(mntmp);
        goto made_change; /* maybe not, but this is right anyway */
    }

    if (mntmp < LOW_PM) {
        tryct = 200;
        do {
            /* randomly pick an "ordinary" monster */
            mntmp = rn1(SPECIAL_PM - LOW_PM, LOW_PM);
            if (polyok(&mons[mntmp]) && !is_placeholder(&mons[mntmp]))
                break;
        } while (--tryct > 0);
    }

    /* The below polyok() fails either if everything is genocided, or if
     * we deliberately chose something illegal to force newman().
     */
    gs.sex_change_ok++;
    {
        boolean yourrace = your_race(&mons[mntmp]);

        /* for polymorphing, (fire, frost, hill, stone, storm) giants
           are not the same race as a giant player and should not
           cause newman(); same goes for centaurs */
        if (Race_if(PM_GIANT))
            yourrace = (mntmp == PM_GIANT);
        if (Race_if(PM_CENTAUR))
            yourrace = (mntmp == PM_CENTAUR);
        if (!polyok(&mons[mntmp]) || (!forcecontrol && !rn2(5))
            || yourrace) {
            newman();
        } else {
            (void) polymon(mntmp);
        }
    }
    gs.sex_change_ok--; /* reset */

 made_change:
    /* the light source follows the form in polyman() and polymon() */
    new_wither = Withering;
    if (old_wither && !new_wither) {
        You("are no longer withering away.");
        /* currently the only way to have BWithering is to be nonliving,
           but another source of BWithering might not necessarily cure
           it, hence this arbitrary distinction */
        if (nonliving(gy.youmonst.data))
            /* intrinsic withering has no foothold on a dead body */
            set_itimeout(&HWithering, (long) 0);
    } else if (!old_wither && new_wither) {
        /* only happens with extrinsic withering */
        You("begin to wither away!");
    }
    /* only remove racial flying if the new form can't fly, and
       preserve it for races that naturally gain flight at certain
       experience levels (illithids and vampires at level 12,
       aasimar at level 15) */
    if ((HFlying & FROMRACE) && !is_flyer(gy.youmonst.data)
        && !((Race_if(PM_ILLITHID) || Race_if(PM_VAMPIRE))
             && u.ulevel >= 12)
        && !(Race_if(PM_AASIMAR) && u.ulevel >= 15
             && u.ualign.abuse == 0)) {
        HFlying &= ~FROMRACE;
        disp.botl = TRUE;
        You_feel("gravity's pull!");
        spoteffects_in_place(TRUE);
    }
}

/* (try to) make a mntmp monster out of the player; return 1 if successful */
int
polymon(int mntmp)
{
    char buf[BUFSZ], ustuckNam[BUFSZ];
    boolean sticking = sticks(gy.youmonst.data) && u.ustuck && !u.uswallow,
            was_blind = !!Blind, dochange = FALSE, was_expelled = FALSE,
            was_hiding_under = u.uundetected && hides_under(gy.youmonst.data),
            /* a form change can start or stop underwater vision */
            old_uwvis = (Underwater && See_underwater);
    int mlvl, newMaxStr, old_light;
    unsigned long my_generation, gen0;

    if (svm.mvitals[mntmp].mvflags & G_GENOD) { /* allow G_EXTINCT */
        You_feel("rather %s-ish.",
                 pmname(&mons[mntmp], flags.female ? FEMALE : MALE));
        exercise(A_WIS, TRUE);
        return 0;
    }

    /* a tortle's shell doesn't come along to a new form */
    leave_shell();

    /* exercise used to be at the very end but only Wis was affected
       there since the polymorph was always in effect by then */
    exercise(A_CON, FALSE);
    exercise(A_WIS, TRUE);

    if (!Upolyd) {
        /* Human to monster; save human stats */
        u.macurr = u.acurr;
        u.mamax = u.amax;
        u.mfemale = flags.female;
    } else {
        /* Monster to monster; restore human stats, to be
         * immediately changed to provide stats for the new monster
         */
        u.acurr = u.macurr;
        u.amax = u.mamax;
        flags.female = u.mfemale;
    }

    /* if stuck mimicking gold, stop immediately */
    if (gm.multi < 0 && U_AP_TYPE == M_AP_OBJECT
        && gy.youmonst.data->mlet != S_MIMIC)
        unmul("");
    /* if becoming a non-mimic, stop mimicking anything */
    if (mons[mntmp].mlet != S_MIMIC) {
        /* as in polyman() */
        gy.youmonst.m_ap_type = M_AP_NOTHING;
        gy.youmonst.mappearance = 0;
    }
    if (is_male(&mons[mntmp])) {
        if (flags.female)
            dochange = TRUE;
    } else if (is_female(&mons[mntmp])) {
        if (!flags.female)
            dochange = TRUE;
    } else if (!is_neuter(&mons[mntmp]) && mntmp != u.ulycn) {
        if (gs.sex_change_ok && !rn2(10))
            dochange = TRUE;
    }

    Strcpy(ustuckNam, u.ustuck ? Some_Monnam(u.ustuck) : "");

    Strcpy(buf, (u.umonnum != mntmp) ? "" : "new ");
    if (dochange) {
        flags.female = !flags.female;
        /* a form whose name tells the sex (dwarf lady) needs no prefix */
        Strcat(buf, (is_male(&mons[mntmp]) || is_female(&mons[mntmp])
                     || mons[mntmp].pmnames[flags.female ? FEMALE : MALE])
                       ? "" : flags.female ? "female " : "male ");
    }
    Strcat(buf, pmname(&mons[mntmp], flags.female ? FEMALE : MALE));
    You("%s %s!", (u.umonnum != mntmp) ? "turn into" : "feel like", an(buf));

    /* KMH, conduct; logged once the sex is settled so that it names
       the form just announced */
    if (!u.uconduct.polyselfs++)
        livelog_printf(LL_CONDUCT,
                       "changed form for the first time, becoming %s",
                       an(pmname(&mons[mntmp], flags.female ? FEMALE : MALE)));

    if (Stoned && poly_when_stoned(&mons[mntmp])) {
        /* poly_when_stoned() already checked the stone form's genocide */
        mntmp = stoned_form(&mons[mntmp]);
        make_stoned(0L, "You turn to stone!", 0, (char *) 0);
    }

    /* Druids can stay in their chosen polyform much longer
       than other roles: 2500-3000 turns vs 500-999 turns */
    if (Role_if(PM_DRUID))
        u.mtimedone = rn1(501, 2500);
    else
        u.mtimedone = rn1(500, 500);
    /* the new form may neither fly nor float, and polymon() can run deep
       inside an attack, a pickup or a timeout; ask moveloop for a landing,
       which the pool arm below, expels(), break_armor() or
       dismount_steed() may well make first. Asked before u.umonnum
       changes, since that alone puts an aasimar's wings to sleep */
    if (Levitation || Flying)
        defer_landing(Levitation ? LANDING_FLOAT : LANDING_FLY);
    old_light = emits_light(gy.youmonst.data);
    u.umonnum = mntmp;
    /* a skeletal dragon's breath is fixed per individual; reroll it
       for every new change, before set_uasmon() derives the form's
       resistances (including immunity to that breath element) */
    if (mntmp == PM_SKELETAL_DRAGON)
        gy.youmonst.mbreathtyp = (uchar) sd_random_breath();
    gen0 = gu.uasmon_generation;
    uasmon_light(old_light);
    set_uasmon();
    my_generation = gu.uasmon_generation;
    /* set_uasmon() drops what the new form can't hold, and letting go of
       an artifact whose invoked levitation was keeping the hero up, or
       of a boulder in a pit, can end in a hurt that reverts the form
       before the generation above was taken; a second installation
       since gen0 says that happened */
    if (my_generation != gen0 + 1)
        goto form_superseded;

    /* New stats for monster, to last only as long as polymorphed.
     * Currently only strength gets changed.
     */
    newMaxStr = uasmon_maxStr();
    if (strongmonst(&mons[mntmp])) {
        ABASE(A_STR) = AMAX(A_STR) = (schar) newMaxStr;
    } else {
        /* not a strongmonst(); cap strength at the form's race's maximum
           (18 otherwise), which removes exceptional strength from most
           forms and clips the forms of a weak race (illithid, hobbit)
           lower still (note: this is temporary until returning to
           original form); we don't attempt to enforce lower maximum for
           other wimpy forms; unlike for strongmonst, current strength does
           not get set to max */
        AMAX(A_STR) = (schar) newMaxStr;
        /* make sure current is not higher than max (strip exceptional Str) */
        if (ABASE(A_STR) > AMAX(A_STR))
            ABASE(A_STR) = AMAX(A_STR);
    }

    if (Stone_resistance && Stoned) { /* parnes@eniac.seas.upenn.edu */
        make_stoned(0L, "You no longer seem to be petrifying.", 0,
                    (char *) 0);
    }
    if (Sick_resistance && Sick) {
        make_sick(0L, (char *) 0, FALSE, SICK_ALL);
        You("no longer feel sick.");
    }
    if (Slimed) {
        if (flaming(gy.youmonst.data)) {
            make_slimed(0L, "The slime burns away!");
        } else if (mntmp == PM_GREEN_SLIME) {
            /* do it silently */
            make_slimed(0L, (char *) 0);
        }
    }
    check_strangling(FALSE, FALSE); /* maybe stop strangling */
    if (nohands(gy.youmonst.data))
        make_glib(0);

    /* no magic resistance conduct */
    if (resists_mgc(gy.youmonst.data))
        u.uconduct.antimagic++;

    /* no reflection conduct; a silver dragon is the only form with
       reflection, as in set_uasmon() */
    if (gy.youmonst.data == &mons[PM_SILVER_DRAGON])
        u.uconduct.reflection++;

    /*
    mlvl = adj_lev(&mons[mntmp]);
     * We can't do the above, since there's no such thing as an
     * "experience level of you as a monster" for a polymorphed character.
     */
    mlvl = (int) mons[mntmp].mlevel;
    u.mhmax = monmaxhp(&mons[mntmp], mlvl);
    /* Druid assumes #wildshape form, or a vampire uses #shapechange;
       hit points/max hit points either stays the same as if they
       did not change shape (u.uhp/u.uhpmax), or becomes that of
       the monster they #wildshape or #shapechange into (u.mh/u.umhmax),
       whichever is greater */
    if ((druid_form || vampire_form) && u.mhmax < u.uhpmax)
        u.mhmax = u.uhpmax;
    u.mh = u.mhmax;

    if (u.ulevel < mlvl && !(druid_form || vampire_form)) {
        /* Low level characters can't become high level monsters for
           long; Druids using #wildshape and vampires using
           #shapechange are the exception */
#ifdef DUMB
        /* DRS/NS 2.2.6 messes up -- Peter Kendell */
        int mtd = u.mtimedone, ulv = u.ulevel;

        u.mtimedone = mtd * ulv / mlvl;
#else
        u.mtimedone = u.mtimedone * u.ulevel / mlvl;
#endif
    }

    if (uskin && mntmp != armor_to_dragon(&gy.youmonst)) {
        skinback(FALSE);
        /* as in polyman(): set_uasmon() checked the wings while the
           suit was still the skin */
        check_wings(TRUE);
    }
    break_armor();
    drop_weapon(1);
    /* druids in wildshape form will automatically
       drop any carried boulder in inventory if they
       change into a form that can't toss boulders */
    if (druid_form) {
        struct obj *bigrock = carrying(BOULDER);

        if (bigrock && !throws_rocks(gy.youmonst.data)) {
            /* do the relevant parts of do.c drop(), which has
               become a static command handler */
            if (bigrock == uwep)
                setuwep((struct obj *) 0);
            else if (bigrock == uswapwep)
                setuswapwep((struct obj *) 0);
            else if (bigrock == uquiver)
                setuqwep((struct obj *) 0);
            if (!u.uswallow)
                sokoban_boulder_guilt();
            You("drop %s.", doname(bigrock));
            dropx(bigrock);
        }
    }
    /* Several of the calls between set_uasmon() above and the end of this
       function can re-enter code which changes the hero's form again --
       rehumanize() through losehp(), or another polymon() through
       petrification.  Once that has happened, everything below is
       configuring a form the hero no longer has, and worse, it redoes
       cleanup (encumber_msg(), retouch_equipment()) which the nested
       change has already performed.  Stop at each such boundary.
       break_armor() -> Boots_off() -> spoteffects() and drop_weapon()
       losing an invoked levitation artifact are both documented in the
       comments of those functions.  (The boulder drop above asks about
       the form the hero has now, and dropping one into a pit the hero
       is in hurts, so this first stop comes after it.) */
    if (gu.uasmon_generation != my_generation)
        goto form_superseded;
    find_ac(); /* (repeated below) */
    /* if hiding under something and can't hide anymore, unhide now;
       but don't auto-hide when not already hiding-under */
    if (was_hiding_under)
        (void) hideunder(&gy.youmonst);

    if (u.utrap && u.utraptype == TT_PIT) {
        set_utrap(rn1(6, 2), TT_PIT); /* time to escape resets */
    }
    if (was_blind && !Blind) { /* previous form was eyeless */
        set_itimeout(&HBlinded, 1L);
        make_blinded(0L, TRUE); /* remove blindness */
    }
    newsym(u.ux, u.uy); /* Change symbol */

    /* you now know what an egg of your type looks like; [moved from
       below in case expels() -> spoteffects() drops hero onto any eggs] */
    if (lays_eggs(gy.youmonst.data)) {
        if (u.umonnum == PM_QUEEN_ANT) {
            /* a queen ant lays the eggs of all three worker types and
               none of its own kind */
            learn_egg_type(PM_GIANT_ANT);
            learn_egg_type(PM_FIRE_ANT);
            learn_egg_type(PM_SOLDIER_ANT);
        } else {
            learn_egg_type(u.umonnum);
            /* make queen bees recognize killer bee eggs */
            learn_egg_type(egg_type_from_parent(u.umonnum, TRUE));
        }
    }

    if (u.uswallow) {
        uchar usiz;

        /* if new form can't be swallowed, make engulfer expel hero */
        if (unsolid(gy.youmonst.data)
            /* subset of engulf_target() */
            || (usiz = gy.youmonst.data->msize) >= MZ_HUGE
            || (u.ustuck->data->msize < usiz && !is_whirly(u.ustuck->data))) {
            boolean expels_mesg = TRUE;

            if (unsolid(gy.youmonst.data)) {
                if (canspotmon(u.ustuck)) /* [see below for explanation] */
                    Strcpy(ustuckNam, Monnam(u.ustuck));
                pline("%s can no longer contain you.", ustuckNam);
                expels_mesg = FALSE;
            }
            expels(u.ustuck, u.ustuck->data, expels_mesg);
            was_expelled = TRUE;
            /* expels() ends in spoteffects(), which can revert the hero */
            if (gu.uasmon_generation != my_generation)
                goto form_superseded;
        }

    /* [note:  this 'sticking' handling is only sufficient for changing from
       grabber to engulfer or vice versa because engulfing by poly'd hero
       always ends immediately so won't be in effect during a polymorph] */
    } else if (u.ustuck && !sticking /* && !u.uswallow */
               /* being held; if now capable of holding, make holder
                  release so that hero doesn't automagically start holding
                  it; or, release if no longer capable of being held */
               && (sticks(gy.youmonst.data) || unsolid(gy.youmonst.data))) {
        /* u.ustuck name was saved above in case we're changing from can-see
           to can't-see; but might have changed from can't-see to can-see so
           override here if hero knows who u.ustuck is */
        if (canspotmon(u.ustuck))
            Strcpy(ustuckNam, Monnam(u.ustuck));
        set_ustuck((struct monst *) 0);
        pline("%s loses its grip on you.", ustuckNam);
    } else if (sticking && !sticks(gy.youmonst.data)) {
        /* was holding onto u.ustuck but no longer capable of that */
        uunstick(TRUE);
    }

    if (u.usteed) {
        if (touch_petrifies(u.usteed->data) && !Stone_resistance && rnl(3)) {
            pline("%s touch %s.", no_longer_petrify_resistant,
                  mon_nam(u.usteed));
            Sprintf(buf, "riding %s",
                    an(pmname(u.usteed->data, Mgender(u.usteed))));
            instapetrify(buf);
        }
        if (!can_ride(u.usteed))
            dismount_steed(DISMOUNT_POLY);
    }
    /* dismount_steed() -> teleds() -> spoteffects(), and instapetrify()
       above can call polymon() directly */
    if (gu.uasmon_generation != my_generation)
        goto form_superseded;

    find_ac();
    if (((!Levitation && !u.ustuck && !Flying && is_pool_or_lava(u.ux, u.uy))
         || (Underwater && !Swimming))
        /* if expelled above, expels() already called spoteffects() */
        && !was_expelled) {
        spoteffects(TRUE);
        if (gu.uasmon_generation != my_generation)
            goto form_superseded;
    }
    /* a buried ball's chain waiting behind another hold goes first, so
       that the floor letting go below can't hand the hero to it */
    if (Passes_walls && u.utether_pending) {
        pline_The("buried ball is no longer bound to you.");
        buried_ball_to_freedom(TRUE);
    }
    if (Passes_walls && u.utrap
        && (u.utraptype == TT_INFLOOR || u.utraptype == TT_BURIEDBALL)) {
        if (u.utraptype == TT_INFLOOR) {
            pline_The("rock seems to no longer trap you.");
        } else {
            pline_The("buried ball is no longer bound to you.");
            buried_ball_to_freedom(TRUE);
        }
        reset_utrap(TRUE);
    } else if (likes_lava(gy.youmonst.data) && u.utrap
               && u.utraptype == TT_LAVA) {
        pline_The("%s now feels soothing.", hliquid("lava"));
        reset_utrap(TRUE);
    }
    /* a chain can't hold a form with nothing to shackle it to */
    if (amorphous(gy.youmonst.data) || is_whirly(gy.youmonst.data)
        || unsolid(gy.youmonst.data) || nolimbs(gy.youmonst.data)) {
        if (Punished) {
            You("%s out of the iron chain.",
                (nolimbs(gy.youmonst.data)
                 && gy.youmonst.data->msize > MZ_MEDIUM) ? "break" : "slip");
            unpunish();
        } else if (u_tethered()) {
            You("slip free of the buried ball and chain.");
            buried_ball_to_freedom(TRUE);
        }
    }
    if (u.utrap && (u.utraptype == TT_WEB || u.utraptype == TT_BEARTRAP)
        && (amorphous(gy.youmonst.data) || is_whirly(gy.youmonst.data)
            || unsolid(gy.youmonst.data)
            || (gy.youmonst.data->msize <= MZ_SMALL
                && u.utraptype == TT_BEARTRAP))) {
        You("are no longer stuck in the %s.",
            u.utraptype == TT_WEB ? "web" : "bear trap");
        /* probably should burn webs too if PM_FIRE_ELEMENTAL */
        reset_utrap(TRUE);
    }
    /* entangling vegetation can't hold a form that it could not have
       caught (cast_entangle()) */
    if (u.utrap && u.utraptype == TT_ENTANGLED
        && (amorphous(gy.youmonst.data) || is_whirly(gy.youmonst.data)
            || unsolid(gy.youmonst.data)
            || passes_walls(gy.youmonst.data))) {
        /* a tree's branches may have held the hero over a drop */
        boolean held_over_drop = u_over_drop();

        You("slip free of the %s.",
            nexttotree(u.ux, u.uy) ? "tree's grip" : "vegetation");
        reset_utrap(TRUE);
        /* a new form with no lift falls once polymon() is done */
        release_over_drop(held_over_drop);
    }
    if ((webmaker(gy.youmonst.data)
         || maybe_polyd(is_drow(gy.youmonst.data), Race_if(PM_DROW)))
        && u.utrap && u.utraptype == TT_WEB) {
        You("orient yourself on the web.");
        reset_utrap(TRUE);
    }
    check_strangling(TRUE, TRUE); /* maybe start strangling */

    disp.botl = TRUE;
    gv.vision_full_recalc = 1;
    /* gaining or losing underwater sight switches the map between the
       submerged three-by-three and the ordinary view; a recursive call
       below redraws for its own change */
    if (old_uwvis != (Underwater && See_underwater)) {
        vision_reset();
        docrt();
    }
    see_monsters();
    encumber_msg();

    retouch_equipment(2);
    /* this might trigger a recursive call to polymon() [stone golem
       wielding cockatrice corpse and hit by stone-to-flesh, becomes
       flesh golem above, now gets transformed back into stone golem;
       fortunately neither form uses #monster] -- and a cross-aligned
       artifact blast here can take u.mh below 1 and rehumanize() */
    if (gu.uasmon_generation != my_generation)
        return 1;
    if (!uarmg)
        selftouch(no_longer_petrify_resistant);
    /* worn armor merges with a druid's or vampire's form */
    update_inventory();

    /* the explanation of '#monster' used to be shown sooner, but there are
       possible fatalities above and it isn't useful unless hero survives */
    if (flags.verbose) {
        static const char use_thec[] = "Use the command #%s to %s.";
        static const char monsterc[] = "monster";
        struct permonst *uptr = gy.youmonst.data;
        boolean might_hide = (is_hider(uptr) || hides_under(uptr));
        /* #monster spits before it would spin, so a web-maker that
           spits, the drider, is not told about webs */
        boolean can_spin = (webmaker(uptr) && !attacktype(uptr, AT_SPIT));

        if (can_breathe(uptr))
            pline(use_thec, monsterc, "use your breath weapon");
        if (attacktype(uptr, AT_SPIT))
            pline(use_thec, monsterc, "spit venom");
        if (is_nymph(uptr))
            pline(use_thec, monsterc, "remove an iron ball");
        if (attacktype(uptr, AT_GAZE))
            pline(use_thec, monsterc, "gaze at monsters");
        if (might_hide && can_spin)
            pline(use_thec, monsterc, "hide or to spin a web");
        else if (might_hide)
            pline(use_thec, monsterc, "hide");
        else if (can_spin)
            pline(use_thec, monsterc, "spin a web");
        if (is_were(uptr))
            pline(use_thec, monsterc, "summon help");
        if (u.umonnum == PM_GREMLIN)
            pline(use_thec, monsterc, "multiply in a fountain");
        if (u.umonnum == PM_LAVA_GREMLIN)
            pline(use_thec, monsterc, "multiply in a forge");
        if (is_unicorn(uptr))
            pline(use_thec, monsterc, "use your horn");
        if (is_mind_flayer(uptr))
            pline(use_thec, monsterc, "emit a mental blast");
        if (uptr->msound == MS_SHRIEK) /* worthless, actually */
            pline(use_thec, monsterc, "shriek");
        if (is_vampire(uptr) || is_vampshifter(&gy.youmonst))
            pline(use_thec, monsterc, "change shape");

        if (lays_eggs(uptr) && flags.female
            && !(uptr == &mons[PM_GIANT_EEL]
                 || uptr == &mons[PM_ELECTRIC_EEL]))
            pline(use_thec, "sit",
                  eggs_in_water(uptr) ? "spawn in the water" : "lay an egg");
    }
    return 1;

 form_superseded:
    /* a nested change of form has set up the form the hero has now; all
       that is left of this one is the switch between the submerged view
       and the ordinary one, which the nested change judged against the
       form installed here rather than the one this call replaced */
    if (old_uwvis != (Underwater && See_underwater)) {
        vision_reset();
        docrt();
    }
    /* likewise a monster the replaced form was holding, when the form
       installed here could not have held it */
    if (sticking && u.ustuck && !u.uswallow && !sticks(gy.youmonst.data))
        uunstick(TRUE);
    return 1;
}

/* determine hero's temporary strength value used while polymorphed;
   a form of a player race's kind gets that race's maximum strength
   (with a few exceptions noted below), any other M2_STRONG form gets
   18/100 and any other form gets 18 */
schar
uasmon_maxStr(void)
{
    const struct Race *R;
    int newMaxStr;
    int mndx = u.umonnum;
    struct permonst *ptr = &mons[mndx];

    /* map the form to its player race for character_race(); a zombie
       or mummy maps through its living race's flag (undead giants
       excepted) and draugr isn't used for zombies; demons stay
       unmapped because race_demon isn't part of races[] */
    if (is_orc(ptr)) {
        /* orc captains and Uruk-hai keep 18/100 */
        if (mndx != PM_URUK_HAI && mndx != PM_ORC_CAPTAIN)
            mndx = PM_ORC;
    } else if (is_elf(ptr)) {
        mndx = PM_ELF;
    } else if (is_dwarf(ptr)) {
        mndx = PM_DWARF;
    } else if (is_gnome(ptr)) {
        mndx = PM_GNOME;
    } else if (is_giant(ptr)) {
        /* giant mummies and giant zombies keep the 18/100 throttle */
        if (!is_undead(ptr))
            mndx = PM_GIANT;
    } else if (is_hobbit(ptr)) {
        mndx = PM_HOBBIT;
    } else if (is_centaur(ptr)) {
        mndx = PM_CENTAUR;
    } else if (is_illithid(ptr)) {
        mndx = PM_ILLITHID;
    } else if (is_tortle(ptr)) {
        mndx = PM_TORTLE;
    } else if (is_drow(ptr)) {
        mndx = PM_DROW;
    } else if (is_vampire(ptr)) {
        mndx = PM_VAMPIRE;
    } else if (is_aasimar(ptr)) {
        mndx = PM_AASIMAR;
#if 0   /* use the mons[] value for humans */
    } else if (is_human(ptr)) {
        mndx = PM_HUMAN;
#endif
    }
    R = character_race(mndx);

    if (strongmonst(ptr)) {
        /* a strong form of a mapped race gets that race's maximum,
           which polymon() also sets as its current strength (18/50
           for most orcs, 18 for elves and drow, 25 for living giants);
           orc captains, Uruk-hai, undead giants and strong forms of no
           player race (ettins, titans, minotaurs) get 18/100 */
        newMaxStr = R ? R->attrmax[A_STR] : STR18(100);
    } else {
        newMaxStr = R ? R->attrmax[A_STR] : 18; /* 18 is same as STR18(0) */
    }
    return (schar) newMaxStr;
}

/* dropx() jacket for break_armor() */
staticfn void
dropp(struct obj *obj)
{
    struct obj *otmp;

    /*
     * Dropping worn armor while polymorphing might put hero into water
     * (loss of levitation boots or water walking boots that the new
     * form can't wear), where emergency_disrobe() could remove it from
     * inventory.  Without this, dropx() could trigger an 'object lost'
     * panic.  Right now, boots are the only armor which might encounter
     * this situation, but handle it for all armor.
     *
     * Hypothetically, 'obj' could have merged with something (not
     * applicable for armor) and no longer be a valid pointer, so scan
     * inventory for it instead of trusting obj->where.
     */
    for (otmp = gi.invent; otmp; otmp = otmp->nobj) {
        if (otmp == obj) {
            dropx(obj);
            /* Note that otmp->nobj is pointing at fobj now,
             * as a result of:
             * dropx() -> dropy() -> dropz() -> place_object(),
             * and no longer pointing at the next obj in inventory.
             * That would be an issue if this loop were allowed
             * to continue, but the break statement that
             * follows prevents the loop from continuing on with
             * objects on the floor.
             */
            break;
        }
    }
}

/* useup() jacket for break_armor(); the xxx_off() call ahead of it can
   reach drown() or lava_effects(), whose item damage may already have
   destroyed obj, so look it up by o_id instead of trusting the pointer
   (compare wornarm_destroyed()) */
staticfn void
useupp(struct obj *obj, unsigned oid)
{
    if (o_on(oid, gi.invent) == obj)
        useup(obj);
}

staticfn void
break_armor(void)
{
    struct obj *otmp;
    struct permonst *uptr = gy.youmonst.data;
    unsigned long my_generation = gu.uasmon_generation;

    /* taking something off below can drown, burn or drop the hero
       (scaled armor losing flight or water walking, levitation boots)
       and rehumanize() them; that runs its own pass of this for the new
       form, so each generation check below stops this one */

    if (breakarm(&gy.youmonst)) {
        if ((otmp = uarm) != 0) {
            if (otmp->otyp == LARGE_SPLINT_MAIL && humanoid(uptr)
                && uptr->msize >= MZ_HUGE) {
                ; /* the outsized suit still fits a huge humanoid */
            } else {
                unsigned oid = otmp->o_id;

                if (donning(otmp))
                    cancel_don();
                /* for gold DSM, we don't want Armor_gone() to report that
                   it stops shining _after_ we've been told that it is
                   destroyed */
                if (otmp->lamplit)
                    end_burn(otmp, FALSE);
                if (otmp->otyp == LARGE_SPLINT_MAIL
                    || is_art(otmp, ART_ARMOR_OF_RETRIBUTION)) {
                    /* outsized or unbreakable: it comes off whole */
                    Your("armor falls off!");
                    (void) Armor_gone();
                    dropp(otmp);
                } else {
                    You("break out of your armor!");
                    exercise(A_STR, FALSE);
                    /* the off arms of scaled armor can reach drown() and
                       spoteffects(); keep emergency_disrobe() from
                       dropping the suit before it is used up */
                    otmp->in_use = 1;
                    (void) Armor_gone();
                    useupp(otmp, oid);
                }
            }
        }
        if (gu.uasmon_generation != my_generation)
            return;
        if ((otmp = uarmc) != 0
            /* mummy wrapping adapts to small and very big sizes */
            && (otmp->otyp != MUMMY_WRAPPING || !WrappingAllowed(uptr))) {
            if (otmp->oartifact) {
                if (donning(otmp))
                    cancel_don();
                Your("%s falls off!", cloak_simple_name(otmp));
                (void) Cloak_off();
                dropp(otmp);
            } else if (otmp->otyp == CHROMATIC_DRAGON_SCALES
                       && humanoid(uptr) && uptr->msize >= MZ_HUGE) {
                ; /* the scales just fit a huge humanoid: still worn */
            } else {
                unsigned oid = otmp->o_id;

                if (donning(otmp))
                    cancel_don();
                /* end any light first so "stops shining" cannot follow
                   the destruction message */
                if (otmp->lamplit)
                    end_burn(otmp, FALSE);
                Your("%s tears apart!", cloak_simple_name(otmp));
                /* celestial scales' loss of flight can reach spoteffects()
                   and drown(); keep emergency_disrobe() from dropping the
                   cloak before it is used up */
                otmp->in_use = 1;
                (void) Cloak_off();
                useupp(otmp, oid);
            }
        }
        if (gu.uasmon_generation != my_generation)
            return;
        if ((otmp = uarmu) != 0) {
            if (otmp->oartifact) {
                Your("shirt falls off!");
                (void) Shirt_off();
                dropp(otmp);
            } else {
                Your("shirt rips to shreds!");
                (void) Shirt_off();
                useup(otmp);
            }
        }
    } else if (sliparm(&gy.youmonst)) {
        if ((otmp = uarm) != 0 && racial_exception(&gy.youmonst, otmp) < 1) {
            if (donning(otmp))
                cancel_don();
            Your("armor falls around you!");
            /* [note: _gone() instead of _off() dates to when life-saving
               could force fire resisting armor back on if hero burned in
               hell (3.0, predating Gehennom); the armor isn't actually
               gone here but also isn't available to be put back on] */
            (void) Armor_gone();
            dropp(otmp);
        }
        if (gu.uasmon_generation != my_generation)
            return;
        if ((otmp = uarmc) != 0
            /* mummy wrapping adapts to small and very big sizes */
            && (otmp->otyp != MUMMY_WRAPPING || !WrappingAllowed(uptr))) {
            if (donning(otmp))
                cancel_don();
            if (is_whirly(uptr))
                Your("%s falls, unsupported!", cloak_simple_name(otmp));
            else
                You("shrink out of your %s!", cloak_simple_name(otmp));
            (void) Cloak_off();
            dropp(otmp);
        }
        if (gu.uasmon_generation != my_generation)
            return;
        if ((otmp = uarmu) != 0) {
            if (is_whirly(uptr))
                You("seep right through your shirt!");
            else
                You("become much too small for your shirt!");
            (void) Shirt_off();
            dropp(otmp);
        }
    /* catch what breakarm() and sliparm() don't handle */
    } else if (uptr->msize <= MZ_LARGE) {
        if ((otmp = uarm) != 0 && otmp->otyp == LARGE_SPLINT_MAIL) {
            if (donning(otmp))
                cancel_don();
            Your("armor falls around you!");
            (void) Armor_gone();
            dropp(otmp);
        }
    }
    if (gu.uasmon_generation != my_generation)
        return;
    if (has_horns(uptr) && !druid_form) {
        if ((otmp = uarmh) != 0) {
            if (is_flimsy(otmp) && !donning(otmp)) {
                char hornbuf[BUFSZ];

                /* Future possibilities: This could damage/destroy helmet */
                Sprintf(hornbuf, "%s%s",
                        has_antlers(uptr) ? "antler" : "horn",
                        plur(num_horns(uptr)));
                Your("%s %s through %s.", hornbuf, vtense(hornbuf, "pierce"),
                     yname(otmp));
            } else {
                if (donning(otmp))
                    cancel_don();
                Your("%s falls to the %s!", helm_simple_name(otmp),
                     surface(u.ux, u.uy));
                (void) Helmet_off();
                dropp(otmp);
            }
        }
    }
    if (nohands(uptr) || verysmall(uptr) || is_ent(uptr)) {
        if (!(druid_form || vampire_form) && (otmp = uarmg) != 0) {
            /* Drop weapon along with gloves */
            if (uarmg->oartifact == ART_HAND_OF_VECNA) {
                /* the Hand stays on, so finish putting it on */
                if (donning(otmp))
                    finish_don();
                if (uwep) {
                    You("drop your weapon!");
                    drop_weapon(0);
                }
            } else {
                if (donning(otmp))
                    cancel_don();
                You("drop your gloves%s!", uwep ? " and weapon" : "");
                drop_weapon(0);
                (void) Gloves_off();
                /* Glib manipulation (ends immediately) handled by
                   Gloves_off */
                dropp(otmp);
            }
        }
        /* drop_weapon() above can release an artifact whose #invoked
           levitation is keeping the hero up; freeinv() then ends it and
           float_down() can land the hero in water or lava, whose damage
           reverts the form through losehp() -> rehumanize().  Every test
           below asks about 'uptr' -- the form the hero no longer has --
           so stop here rather than strip a human's gear by a monster's
           rules.  (Checked at sub-block boundaries so that no item is
           left half-removed.) */
        if (gu.uasmon_generation != my_generation)
            return;
        if ((otmp = uarms) != 0) {
            if ((druid_form || vampire_form) && !is_bracer(uarms))
                You("can no longer hold your shield!");
            else if (!(druid_form || vampire_form))
                You("can no longer %s!",
                    is_bracer(uarms) ? "wear your bracers"
                                     : "hold your shield");
            if ((druid_form || vampire_form) && is_bracer(uarms)) {
                ; /* do nothing */
            } else {
                if (otmp->lamplit)
                    end_burn(otmp, FALSE);
                (void) Shield_off();
                if (!(druid_form || vampire_form))
                    dropp(otmp);
            }
        }
        if (!(druid_form || vampire_form) && (otmp = uarmh) != 0) {
            if (donning(otmp))
                cancel_don();
            Your("%s falls to the %s!", helm_simple_name(otmp),
                 surface(u.ux, u.uy));
            (void) Helmet_off();
            dropp(otmp);
        }
    }
    if (gu.uasmon_generation != my_generation)
        return; /* as above */
    if ((nohands(uptr) || verysmall(uptr)
         || slithy(uptr) || racial_centaur(&gy.youmonst)
         || racial_tortle(&gy.youmonst) || is_ent(uptr) || is_satyr(uptr))
        && !(druid_form || vampire_form)) {
        if ((otmp = uarmf) != 0) {
            if (donning(otmp))
                cancel_don();
            if (is_whirly(uptr))
                Your("boots fall away!");
            else
                Your("boots %s off your feet!",
                     verysmall(uptr) ? "slide" : "are pushed");
            (void) Boots_off();
            dropp(otmp);
        }
    }
    /* not armor, but eyewear shouldn't stay worn without a head to wear
       it/them on (should also come off if head is too tiny or too huge,
       but putting accessories on doesn't reject those cases [yet?]);
       amulet stays worn */
    if (gu.uasmon_generation != my_generation)
        return; /* as above; Boots_off() -> spoteffects() is another
                   re-entrant boundary */
    if ((otmp = ublindf) != 0 && !has_head(uptr)) {
        int l;
        const char *eyewear =
            simpleonames(otmp); /* blindfold|towel|lenses|goggles */

        if (!strncmp(eyewear, "pair of ", l = 8)) /* lenses, goggles */
            eyewear += l;
        Your("%s %s off!", eyewear, vtense(eyewear, "fall"));
        (void) Blindf_off((struct obj *) 0); /* Null: skip usual off mesg */
        dropp(otmp);
    }
    /* rings stay worn even when no hands */
}

staticfn void
drop_weapon(int alone)
{
    struct obj *otmp;
    const char *what, *which, *whichtoo;
    boolean candropwep, candropswapwep, updateinv = TRUE;

    if (uwep) {
        /* !alone check below is currently superfluous but in the
         * future it might not be so if there are monsters which cannot
         * wear gloves but can wield weapons
         *
         * form_cantwield(), not cantwield(): set_uasmon() comes here
         * for a change of lycanthropy too, and a tortle hiding in the
         * shell still has the weapon in hand
         */
        if (!alone || form_cantwield(gy.youmonst.data)) {
            candropwep = canletgo(uwep, "");
            candropswapwep = !u.twoweap || canletgo(uswapwep, "");
            if (alone) {
                what = (candropwep && candropswapwep) ? "drop" : "release";
                which = is_sword(uwep) ? "sword" : weapon_descr(uwep);
                if (u.twoweap) {
                    whichtoo =
                        is_sword(uswapwep) ? "sword" : weapon_descr(uswapwep);
                    if (strcmp(which, whichtoo))
                        which = "weapon";
                }
                if (uwep->quan != 1L || u.twoweap)
                    which = makeplural(which);

                You("find you must %s %s %s!",
                    (druid_form || vampire_form) ? "release" : what,
                    the_your[!!strncmp(which, "corpse", 6)], which);
            }
            /* if either uwep or wielded uswapwep is flagged as 'in_use'
               then don't drop it or explicitly update inventory; leave
               those actions to caller (or caller's caller, &c); a
               druid or vampire shift form releases the grip but the
               weapons stay merged with the form rather than dropping */
            if (u.twoweap) {
                otmp = uswapwep;
                uswapwepgone();
                if (otmp->in_use)
                    updateinv = FALSE;
                else if (candropswapwep
                         && !(druid_form || vampire_form))
                    dropx(otmp);
            }
            otmp = uwep;
            uwepgone();
            if (otmp->in_use)
                updateinv = FALSE;
            else if (candropwep && !(druid_form || vampire_form))
                dropx(otmp);
            /* [note: dropp vs dropx -- if heart of ahriman is wielded, we
               might be losing levitation by dropping it; but that won't
               happen until the drop, unlike Boots_off() dumping hero into
               water and triggering emergency_disrobe() before dropx()] */

            if (updateinv)
                update_inventory();
        } else if ((u.twoweap && (bimanual(uwep) || bimanual(uswapwep)))
                   || (bimanual(uwep) && uarms && !is_bracer(uarms))) {
            /* only a giant can hold a two-hander in one hand */
            otmp = bimanual(uwep) ? uwep : uswapwep;
            which = is_sword(otmp) ? "sword" : weapon_descr(otmp);
            if (otmp->quan != 1L)
                which = makeplural(which);
            if (u.twoweap && bimanual(uwep) && bimanual(uswapwep))
                which = "weapons";
            You("can no longer wield your %s with one %s.", which,
                body_part(HAND));
            if (u.twoweap) {
                /* skip untwoweapon()'s own message, but let it reseat
                   the off-hand weapon */
                set_twoweap(FALSE);
                untwoweapon();
                You("switch to your primary weapon.");
            /* try to avoid unwielding a cursed weapon */
            } else if (!uwep->cursed || uarms->cursed) {
                setuwep((struct obj *) 0);
                You("let it go.");
            } else {
                (void) Shield_off();
                You("let go of your shield.");
            }
            update_inventory();
        /* must follow the bimanual check, since that never leaves you
           two-weaponing but this block might leave you wielding a
           two-hander and wearing a shield */
        } else if (!could_twoweap(gy.youmonst.data)) {
            untwoweapon();
        }
    }
}

/* return to original form, usually either due to polymorph timing out
   or dying from loss of hit points while being polymorphed */
void
rehumanize(void)
{
    boolean was_flying = (Flying != 0),
            was_not_flying = !was_flying;

    /* You can't revert back while unchanging */
    if (Unchanging) {
        if (u.mh < 1) {
            urgent_pline("You die...");
            svk.killer.format = NO_KILLER_PREFIX;
            Strcpy(svk.killer.name, "killed while stuck in creature form");
            done(DIED);
            /* can get to here if declining to die in explore or wizard
               mode, after a draugr's innate revival, or when an amulet of
               life-saving saves a hero stuck in the living form they
               rose from the grave as (an amulet of unchanging and one of
               life-saving can't both be worn) */
            return; /* don't rehumanize after all */
        } else if (uamul && uamul->otyp == AMULET_OF_UNCHANGING) {
            Your("%s %s!", simpleonames(uamul), otense(uamul, "fail"));
            observe_object(uamul);
            makeknown(AMULET_OF_UNCHANGING);
        }
    }

    /*
     * Right now, dying while being a shifted vampire (bat, cloud, wolf)
     * reverts to human rather than to vampire.
     */

    /* if a Druid dies while using wildshape,
       extra turns are added to the cooldown
       timer before they can use it again */
    if (u.uwildshape && u.mh < 1)
        u.uwildshape += 1000;

    /* same for vampires */
    if (u.uvampireshape && u.mh < 1)
        u.uvampireshape += 1000;

    /* the form's shell ends with the form, before polyman() and
       drop_weapon() judge a hero who is still inside it */
    leave_shell();

    polyman("You return to %s form!", gu.urace.adj);
    /* reset FROMHUNGER conditions in case player was polyd
       as a vampire, starving, and reverted back to normal
       form (livesaved or otherwise) */
    if (HBlinded & FROMHUNGER) {
        HBlinded &= ~FROMHUNGER;
        toggle_blindness();
    }
    if (HSlow & FROMHUNGER)
        HSlow &= ~FROMHUNGER;
    if (HDeaf & FROMHUNGER)
        HDeaf &= ~FROMHUNGER;

    /* the original form may not fit what the polymorphed one wore */
    break_armor();
    drop_weapon(1);

    if (u.uhp < 1) {
        /* can only happen if some bit of code reduces u.uhp
           instead of u.mh while poly'd */
        Your("old form was not healthy enough to survive.");
        Sprintf(svk.killer.name, "reverting to unhealthy %s form",
                gu.urace.adj);
        svk.killer.format = KILLED_BY;
        done(DIED);
    }
    nomul(0);

    disp.botl = TRUE;
    gv.vision_full_recalc = 1;
    encumber_msg();
    update_inventory();
    /* if the original form had intrinsic flying, give it back; the
       current races that fly without wings do so only from a certain
       experience level on, so check against that; say so only if the
       hero now flies (levitation, being trapped in the floor or the
       surroundings can still block it); polyman() told of an
       aasimar's wings */
    if (was_not_flying
        && (Race_if(PM_ILLITHID) || Race_if(PM_VAMPIRE))
        && u.ulevel >= 12) {
        HFlying |= FROMRACE;
        if (Flying)
            You_feel("lighter than air!");
    }
    if (was_flying && !Flying && u.usteed) {
        You("and %s return gently to the %s.",
            mon_nam(u.usteed), surface(u.ux, u.uy));
        /* that was the landing's news; the deferred landing (polyman())
           only meets the spot */
        if (gp.pending_landing == LANDING_FLY)
            gp.pending_landing = LANDING_SPOT;
    }
    retouch_equipment(2);
    if (!uarmg)
        selftouch(no_longer_petrify_resistant);
}

int
dobreathe(void)
{
    struct attack *mattk;

    if (Strangled) {
        You_cant("breathe.  Sorry.");
        return ECMD_OK;
    }
    if (u.uen < 15) {
        You("don't have enough energy to breathe!");
        return ECMD_OK;
    }
    u.uen -= 15;
    disp.botl = TRUE;

    if (!getdir((char *) 0))
        return ECMD_CANCEL;

    mattk = attacktype_fordmg(gy.youmonst.data, AT_BREA, AD_ANY);
    if (!mattk) {
        impossible("bad breath attack?"); /* mouthwash needed... */
    } else {
        struct attack brattk;

        /* resolve a concrete damage type: a skeletal dragon (or any
           AD_RBRE form) must not feed AD_RBRE into the beam machinery */
        brattk = *mattk;
        brattk.adtyp = (uchar) breath_adtyp(&gy.youmonst, mattk);
        if (!u.dx && !u.dy && !u.dz)
            ubreatheu(&brattk);
        else
            ubuzz(BZ_U_BREATH(BZ_OFS_AD(brattk.adtyp)), (int) brattk.damn);
    }
    return ECMD_TIME;
}

int
dospit(void)
{
    struct obj *otmp;
    struct attack *mattk;

    if (!getdir((char *) 0))
        return ECMD_CANCEL;
    mattk = attacktype_fordmg(gy.youmonst.data, AT_SPIT, AD_ANY);
    if (!mattk) {
        impossible("bad spit attack?");
    } else {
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
            otmp = mksobj(BALL_OF_WEBBING, TRUE, FALSE);
            break;
        default:
            impossible("bad attack type in dospit");
            FALLTHROUGH;
            /*FALLTHRU*/
        case AD_ACID:
            otmp = mksobj(ACID_VENOM, TRUE, FALSE);
            break;
        }
        otmp->spe = 1; /* to indicate it's yours */
        throwit(otmp, 0L, FALSE, (struct obj *) 0);
    }
    return ECMD_TIME;
}

int
doremove(void)
{
    if (!Punished) {
        if (u_tethered()) {
            pline_The("ball and chain are buried firmly in the %s.",
                      surface(u.ux, u.uy));
            return ECMD_OK;
        }
        You("are not chained to anything!");
        return ECMD_OK;
    }
    unpunish();
    return ECMD_TIME;
}

int
dospinweb(void)
{
    coordxy x = u.ux, y = u.uy;
    struct trap *ttmp = t_at(x, y);
    /* disallow webs on water, lava, air & cloud */
    boolean reject_terrain = (is_pool_or_lava(x, y) || IS_AIR(levl[x][y].typ)
                              || is_puddle(x, y) || is_sewage(x, y));

    /* [at the time this was written, it was not possible to be both a
       webmaker and a flyer, but with the advent of amulet of flying that
       became a possibility; at present hero can spin a web while flying] */
    if (Levitation || reject_terrain) {
        You("must be on %s ground to spin a web.",
            reject_terrain ? "solid" : "the");
        return ECMD_OK;
    }
    if (u.uswallow) {
        You("release web fluid inside %s.", mon_nam(u.ustuck));
        if (digests(u.ustuck->data)) {
            expels(u.ustuck, u.ustuck->data, TRUE);
            return ECMD_OK;
        }
        if (is_whirly(u.ustuck->data)) {
            int i;

            for (i = 0; i < NATTK; i++)
                if (u.ustuck->data->mattk[i].aatyp == AT_ENGL)
                    break;
            if (i == NATTK)
                impossible("Swallower has no engulfing attack?");
            else {
                char sweep[30];

                sweep[0] = '\0';
                switch (u.ustuck->data->mattk[i].adtyp) {
                case AD_FIRE:
                    Strcpy(sweep, "ignites and ");
                    break;
                case AD_ELEC:
                    Strcpy(sweep, "fries and ");
                    break;
                case AD_COLD:
                    Strcpy(sweep, "freezes, shatters and ");
                    break;
                }
                pline_The("web %sis swept away!", sweep);
            }
            return ECMD_OK;
        } /* default: a nasty jelly-like creature */
        pline_The("web dissolves into %s.", mon_nam(u.ustuck));
        return ECMD_OK;
    }
    if (u.utrap) {
        You("cannot spin webs while stuck in a trap.");
        return ECMD_OK;
    }
    exercise(A_DEX, TRUE);
    if (ttmp) {
        switch (ttmp->ttyp) {
        case PIT:
        case SPIKED_PIT:
            You("spin a web, covering up the pit.");
            deltrap(ttmp);
            bury_objs(x, y);
            newsym(x, y);
            return ECMD_TIME;
        case SQKY_BOARD:
            pline_The("squeaky board is muffled.");
            deltrap(ttmp);
            newsym(x, y);
            return ECMD_TIME;
        case TELEP_TRAP_SET:
        case LEVEL_TELEP:
        case MAGIC_PORTAL:
        case VIBRATING_SQUARE:
            Your("webbing vanishes!");
            return ECMD_OK;
        case WEB:
            You("make the web thicker.");
            return ECMD_TIME;
        case HOLE:
        case TRAPDOOR:
            You("web over the %s.",
                (ttmp->ttyp == TRAPDOOR) ? "trap door" : "hole");
            deltrap(ttmp);
            newsym(x, y);
            return ECMD_TIME;
        case ROLLING_BOULDER_TRAP:
            You("spin a web, jamming the trigger.");
            deltrap(ttmp);
            newsym(x, y);
            return ECMD_TIME;
        case SPEAR_TRAP_SET:
            You("spin a web, jamming the mechanism.");
            deltrap_with_ammo(ttmp, DELTRAP_DESTROY_AMMO);
            newsym(x, y);
            return ECMD_TIME;
        case ARROW_TRAP_SET:
        case BOLT_TRAP_SET:
        case DART_TRAP_SET:
        case BEAR_TRAP:
        case ROCKTRAP:
        case FIRE_TRAP_SET:
        case ICE_TRAP_SET:
        case LANDMINE:
        case SLP_GAS_TRAP_SET:
        case RUST_TRAP_SET:
        case MAGIC_TRAP_SET:
        case ANTI_MAGIC:
        case POLY_TRAP_SET:
        case MAGIC_BEAM_TRAP_SET:
            You("have triggered a trap!");
            dotrap(ttmp, NO_TRAP_FLAGS);
            return ECMD_TIME;
        default:
            impossible("Webbing over trap type %d?", ttmp->ttyp);
            return ECMD_OK;
        }
    } else if (On_stairs(x, y)) {
        /* cop out: don't let them hide the stairs */
        Your("web fails to impede access to the %s.",
             (levl[x][y].typ == STAIRS) ? "stairs" : "ladder");
        return ECMD_TIME;
    }
    ttmp = maketrap(x, y, WEB);
    if (ttmp) {
        You("spin a web.");
        ttmp->madeby_u = 1;
        feeltrap(ttmp);
        if (*in_rooms(x, y, SHOPBASE))
            add_damage(x, y, SHOP_WEB_COST);
    }
    return ECMD_TIME;
}

int
dosummon(void)
{
    int placeholder;
    if (u.uen < 10) {
        You("lack the energy to send forth a call for help!");
        return ECMD_OK;
    }
    u.uen -= 10;
    disp.botl = TRUE;

    You("call upon your brethren for help!");
    exercise(A_WIS, TRUE);
    if (!were_summon(gy.youmonst.data, TRUE, &placeholder, (char *) 0))
        pline("But none arrive.");
    return ECMD_TIME;
}

int
dogaze(void)
{
    struct monst *mtmp;
    int looked = 0;
    char qbuf[QBUFSZ];
    int i;
    uchar adtyp = 0;

    for (i = 0; i < NATTK; i++) {
        if (gy.youmonst.data->mattk[i].aatyp == AT_GAZE) {
            adtyp = gy.youmonst.data->mattk[i].adtyp;
            break;
        }
    }
    if (adtyp != AD_CONF && adtyp != AD_FIRE) {
        /* polyform has an AT_GAZE attack but its adtyp isn't one
           of the player-usable kinds (umber hulk's AD_CONF or
           pyrolisk's AD_FIRE). Reachable for wizard-mode polyforms
           that bypass M2_NOPOLY (Archon AD_BLND, Medusa AD_STON,
           etc) and for the random-attack shambling horror if it
           ever stops being M2_NOPOLY. Pline gracefully rather
           than panic; sibling site gazemu() in mhitu.c handles the
           broader adtyp set on the receive side */

        /* TODO: add support for the other gaze AD_* damage types */
        You_cant("use a gaze attack in this form.");
        return ECMD_OK;
    }

    if (Blind) {
        You_cant("see anything to gaze at.");
        return ECMD_OK;
    } else if (Hallucination) {
        You_cant("gaze at anything you can see.");
        return ECMD_OK;
    }
    if (u.uen < 15) {
        You("lack the energy to use your special gaze!");
        return ECMD_OK;
    }
    u.uen -= 15;
    disp.botl = TRUE;

    for (mtmp = fmon; mtmp; mtmp = mtmp->nmon) {
        if (DEADMONSTER(mtmp))
            continue;
        if (canseemon(mtmp) && couldsee(mtmp->mx, mtmp->my)) {
            looked++;
            if (Invis && !mon_prop(mtmp, SEE_INVIS)) {
                pline("%s seems not to notice your gaze.", Monnam(mtmp));
            } else if (mtmp->minvis && !See_invisible) {
                You_cant("see where to gaze at %s.", Monnam(mtmp));
            } else if (M_AP_TYPE(mtmp) == M_AP_FURNITURE
                       || M_AP_TYPE(mtmp) == M_AP_OBJECT) {
                looked--;
                continue;
            } else if (flags.safe_dog && mtmp->mtame && !Confusion) {
                You("avoid gazing at %s.", y_monnam(mtmp));
            } else {
                if (flags.confirm && mtmp->mpeaceful && !Confusion) {
                    Sprintf(qbuf, "Really %s %s?",
                            (adtyp == AD_CONF) ? "confuse" : "attack",
                            mon_nam(mtmp));
                    if (y_n(qbuf) != 'y')
                        continue;
                }
                setmangry(mtmp, TRUE);
                if (helpless(mtmp) || mtmp->mstun
                    || !mtmp->mcansee || !haseyes(mtmp->data)) {
                    looked--;
                    continue;
                }
                /* No reflection check for consistency with when a monster
                 * gazes at *you*--only medusa gaze gets reflected then.
                 */
                if (adtyp == AD_CONF) {
                    if (!mtmp->mconf)
                        Your("gaze confuses %s!", mon_nam(mtmp));
                    else
                        pline("%s is getting more and more confused.",
                              Monnam(mtmp));
                    mtmp->mconf = 1;
                } else if (adtyp == AD_FIRE) {
                    int dmg = d(2, 6), orig_dmg = dmg, lev = (int) u.ulevel;

                    You("attack %s with a fiery gaze!", mon_nam(mtmp));
                    if (resists_fire(mtmp) || defended(mtmp, AD_FIRE)) {
                        pline_The("fire doesn't burn %s!", mon_nam(mtmp));
                        dmg = 0;
                    }
                    if (lev > rn2(20)) {
                        dmg += destroy_items(mtmp, AD_FIRE, orig_dmg);
                        ignite_items(mtmp->minvent);
                    }
                    if (dmg)
                        (void) damage_mon(mtmp, dmg, AD_FIRE, TRUE);
                    if (DEADMONSTER(mtmp))
                        killed(mtmp);
                }
                /* For consistency with passive() in uhitm.c, this only
                 * affects you if the monster is still alive.
                 */
                if (DEADMONSTER(mtmp))
                    continue;

                if (mtmp->data == &mons[PM_FLOATING_EYE] && !mtmp->mcan) {
                    if (!Free_action) {
                        You("are frozen by %s gaze!",
                            s_suffix(mon_nam(mtmp)));
                        nomul((u.ulevel > 6 || rn2(4))
                                  ? -d((int) mtmp->m_lev + 1,
                                       (int) mtmp->data->mattk[0].damd)
                                  : -200);
                        gm.multi_reason = "frozen by a monster's gaze";
                        gn.nomovemsg = 0;
                        return ECMD_TIME;
                    } else
                        You("stiffen momentarily under %s gaze.",
                            s_suffix(mon_nam(mtmp)));
                }
                /* Technically this one shouldn't affect you at all because
                 * the Medusa gaze is an active monster attack that only
                 * works on the monster's turn, but for it to *not* have an
                 * effect would be too weird.
                 */
                if (mtmp->data == &mons[PM_MEDUSA] && !mtmp->mcan) {
                    pline("Gazing at the awake %s is not a very good idea.",
                          l_monnam(mtmp));
                    /* as if gazing at a sleeping anything is fruitful... */
                    urgent_pline("You turn to stone...");
                    svk.killer.format = KILLED_BY;
                    Strcpy(svk.killer.name,
                           "deliberately meeting Medusa's gaze");
                    done(STONING);
                }
            }
        }
    }
    if (!looked)
        You("gaze at no place in particular.");
    return ECMD_TIME;
}

/* tortle hero withdraws into or emerges from their shell; also the
   occupation callback that finishes a delayed shell toggle */
int
toggleshell(void)
{
    boolean was_blind = Blind, was_hiding = Hidinshell;

    /* maximum of 200 turns our hero can stay inside their shell,
       and then 300-400 turns before they can hide in it again
       after emerging from it */
    u.uinshell = was_hiding ? -rn1(100, 300) : 200;

    /* the shell absorbs half of all physical punishment */
    if (!was_hiding)
        HHalf_physical_damage |= FROMOUTSIDE;
    else
        HHalf_physical_damage &= ~FROMOUTSIDE;

    find_ac();
    disp.botl = TRUE;
    if (was_blind ^ Blind)
        toggle_blindness();

    return 1;
}

/* called by domonability() for #monster */
int
dohide(void)
{
    boolean ismimic = gy.youmonst.data->mlet == S_MIMIC,
            on_ceiling = is_clinger(gy.youmonst.data) || Flying;

    /* can't hide while being held (or holding) or while trapped
       (except for floor hiders [trapper or mimic] in pits) */
    if (u.ustuck || (u.utrap && (u.utraptype != TT_PIT || on_ceiling))) {
        You_cant("hide while you're %s.",
                 !u.ustuck ? "trapped"
                   : u.uswallow ? (digests(u.ustuck->data) ? "swallowed"
                                                           : "engulfed")
                     : !sticks(gy.youmonst.data) ? "being held"
                       : (humanoid(u.ustuck->data) ? "holding someone"
                                                   : "holding that creature"));
        if (u.uundetected || (ismimic && U_AP_TYPE != M_AP_NOTHING)) {
            u.uundetected = 0;
            gy.youmonst.m_ap_type = M_AP_NOTHING;
            newsym(u.ux, u.uy);
        }
        return ECMD_OK;
    }
    /* note: hero-as-eel handling is incomplete but unnecessary;
       such critters aren't offered the option of hiding via #monster */
    if (gy.youmonst.data->mlet == S_EEL
        && !(is_pool(u.ux, u.uy) || is_puddle(u.ux, u.uy))) {
        if (IS_FOUNTAIN(levl[u.ux][u.uy].typ))
            pline_The("fountain is not deep enough to hide in.");
        else
            There("is no %s to hide in here.", hliquid("water"));
        u.uundetected = 0;
        return ECMD_OK;
    }
    if (gy.youmonst.data == &mons[PM_GIANT_LEECH]
        && !is_sewage(u.ux, u.uy)) {
        if (IS_FOUNTAIN(levl[u.ux][u.uy].typ)
            || IS_PUDDLE(levl[u.ux][u.uy].typ))
            pline_The("water here is too clean to hide in.");
        else
            There("isn't any raw sewage to hide in here.");
        u.uundetected = 0;
        return ECMD_OK;
    }
    if (hides_under(gy.youmonst.data)) {
        long ct = 0L;
        struct obj *otmp, *otop = svl.level.objects[u.ux][u.uy];
        /* grass, sand and some furniture conceal a hider too */
        boolean terrain = concealing_terrain(u.ux, u.uy);

        if (!otop && !terrain) {
            There("is nothing to hide under here.");
            u.uundetected = 0;
            return ECMD_OK;
        }
        for (otmp = otop;
             otmp && otmp->otyp == CORPSE
                  && safe_touch_petrifies(otmp->corpsenm);
             otmp = otmp->nexthere)
            ct += otmp->quan;
        /* otmp will be Null iff the entire pile consists of 'trice corpses
           (or there is no pile); concealing terrain lets the hero hide
           without touching them */
        if (otop && !otmp && !Stone_resistance && !terrain) {
            char kbuf[BUFSZ];
            const char *corpse_name = cxname(otop);

            /* for the plural case, we'll say "cockatrice corpses" or
               "chickatrice corpses" depending on the top of the pile
               even if both types are present */
            if (ct == 1)
                corpse_name = an(corpse_name);
            /* no need to check poly_when_stoned(); no hide-underers can
               turn into stone golems instead of becoming petrified */
            pline("Hiding under %s%s is a fatal mistake...",
                  corpse_name, plur(ct));
            Sprintf(kbuf, "hiding under %s%s", corpse_name, plur(ct));
            instapetrify(kbuf);
            /* only reach here if life-saved */
            u.uundetected = 0;
            return ECMD_TIME;
        }
    }
    /* Planes of Air and Water */
    if (on_ceiling && !has_ceiling(&u.uz)) {
        There("is nowhere to hide above you.");
        u.uundetected = 0;
        return ECMD_OK;
    }
    if ((is_hider(gy.youmonst.data) && !Flying) /* floor hider */
        && (Is_airlevel(&u.uz) || Is_waterlevel(&u.uz))) {
        There("is nowhere to hide beneath you.");
        u.uundetected = 0;
        return ECMD_OK;
    }
    /* TODO? inhibit floor hiding at furniture locations, or
     * else make youhiding() give smarter messages at such spots.
     */

    if (u.uundetected || (ismimic && U_AP_TYPE != M_AP_NOTHING)) {
        youhiding(FALSE, 1); /* "you are already hiding" */
        return ECMD_OK;
    }

    if (ismimic) {
        /* should bring up a dialog "what would you like to imitate?" */
        gy.youmonst.m_ap_type = M_AP_OBJECT;
        gy.youmonst.mappearance = STRANGE_OBJECT;
    } else
        u.uundetected = 1;
    newsym(u.ux, u.uy);
    youhiding(FALSE, 0); /* "you are now hiding" */
    return ECMD_TIME;
}

int
dopoly(void)
{
    struct permonst *savedat = gy.youmonst.data;

    if (is_vampire(gy.youmonst.data) || is_vampshifter(&gy.youmonst)) {
        polyself(POLY_MONSTER);
        if (savedat != gy.youmonst.data) {
            You("transform into %s.",
                an(pmname(gy.youmonst.data, Ugender)));
            newsym(u.ux, u.uy);
        }
    }
    return ECMD_TIME;
}

/* #monster for hero-as-mind_flayer giving psychic blast */
/* #monster for an unpolymorphed drow: invoke an aura of darkness */
int
dodarkness(void)
{
    int energy = 10;
    const char *fail_invoke = 0;

    if (Confusion || Stunned)
        fail_invoke = "are unable";
    else if (u.uhunger <= 10)
        fail_invoke = "are too weak from hunger";
    else if (ACURR(A_STR) < 4)
        fail_invoke = "lack the strength";
    else if (energy > u.uen)
        fail_invoke = "lack the energy";

    if (fail_invoke) {
        You("%s to invoke an aura of darkness.", fail_invoke);
        return ECMD_OK;
    }

    exercise(A_WIS, TRUE);
    u.uen -= energy;
    disp.botl = TRUE;
    You("invoke an aura of darkness.");
    litroom(FALSE, TRUE, (struct obj *) 0, u.ux, u.uy);

    return ECMD_TIME;
}

/* #monster for an unpolymorphed aasimar: invoke an aura of light */
int
dolight(void)
{
    int energy = 10;
    const char *fail_invoke = 0;

    if (Confusion || Stunned)
        fail_invoke = "are unable";
    else if (u.uhunger <= 10)
        fail_invoke = "are too weak from hunger";
    else if (ACURR(A_STR) < 4)
        fail_invoke = "lack the strength";
    else if (energy > u.uen)
        fail_invoke = "lack the energy";

    if (fail_invoke) {
        You("%s to invoke an aura of light.", fail_invoke);
        return ECMD_OK;
    }

    exercise(A_WIS, TRUE);
    u.uen -= energy;
    disp.botl = TRUE;
    You("invoke an aura of light.");
    litroom(TRUE, TRUE, (struct obj *) 0, u.ux, u.uy);
    (void) lightdamage((struct obj *) 0, (struct monst *) 0, FALSE, 5);

    return ECMD_TIME;
}

int
domindblast(void)
{
    struct monst *mtmp, *nmon;
    int dmg;

    if (u.uen < 10) {
        You("concentrate but lack the energy to maintain doing so.");
        return ECMD_OK;
    }
    u.uen -= 10;
    disp.botl = TRUE;

    You("concentrate.");
    pline("A wave of psychic energy pours out.");
    for (mtmp = fmon; mtmp; mtmp = nmon) {
        int u_sen;

        nmon = mtmp->nmon;
        if (DEADMONSTER(mtmp))
            continue;
        if (mdistu(mtmp) > BOLT_LIM * BOLT_LIM)
            continue;
        if (mtmp->mpeaceful)
            continue;
        if (mindless(mtmp->data))
            continue;
        u_sen = has_telepathy(mtmp) && !mtmp->mcansee;
        if (u_sen || (has_telepathy(mtmp) && rn2(2)) || !rn2(10)) {
            dmg = rnd(15);
            /* wake it up first, to bring hidden monster out of hiding;
               but in case it is currently peaceful, don't make it hostile
               unless it will survive the psychic blast, otherwise hero
               would avoid the penalty for killing it while peaceful */
            wakeup(mtmp, (dmg > mtmp->mhp) ? TRUE : FALSE);
            You("lock in on %s %s.", s_suffix(mon_nam(mtmp)),
                u_sen ? "telepathy"
                : has_telepathy(mtmp) ? "latent telepathy"
                  : "mind");
            damage_mon(mtmp, dmg, AD_DRIN, TRUE);
            if (DEADMONSTER(mtmp))
                killed(mtmp);
        }
    }
    return ECMD_TIME;
}

/* end a hold between the hero and u.ustuck, saying which of the two
   had been doing the holding */
void
uunstick(boolean player_was_holder)
{
    struct monst *mtmp = u.ustuck;

    if (!mtmp) {
        impossible("uunstick: no ustuck?");
        return;
    }
    set_ustuck((struct monst *) 0); /* before pline() */
    if (player_was_holder)
        pline("%s is no longer in your clutches.", Monnam(mtmp));
    else
        You("are no longer held by %s.", mon_nam(mtmp));
}

void
skinback(boolean silently)
{
    if (uskin) {
        /* bare scales go back to the cloak slot, a dragon-scaled suit
           to the body slot */
        struct obj **slot = (uskin->owornmask & W_ARMC) ? &uarmc : &uarm;
        int old_light = arti_light_radius(uskin);

        if (!silently)
            Your("skin returns to its original form.");
        if (*slot)
            impossible("skinback: %s slot already holds %s",
                       (slot == &uarmc) ? "cloak" : "suit",
                       simpleonames(*slot));
        *slot = uskin;
        uskin = (struct obj *) 0;
        /* undo save/restore hack */
        (*slot)->owornmask &= ~I_SPECIAL;

        if (artifact_light(*slot))
            maybe_adjust_light(*slot, old_light);
    }
}

const char *
mbodypart(struct monst *mon, int part)
{
    static NEARDATA const char
        *humanoid_parts[] = { "arm",       "eye",  "face",         "finger",
                              "fingertip", "foot", "hand",         "handed",
                              "head",      "leg",  "light headed", "neck",
                              "spine",     "toe",  "hair",         "blood",
                              "lung",      "nose", "stomach",      "skin" },
        *jelly_parts[] = { "pseudopod", "dark spot", "front",
                           "pseudopod extension", "pseudopod extremity",
                           "pseudopod root", "grasp", "grasped",
                           "cerebral area", "lower pseudopod", "viscous",
                           "middle", "surface", "pseudopod extremity",
                           "ripples", "juices", "surface", "sensor",
                           "stomach", "surface" },
        *animal_parts[] = { "forelimb",  "eye",           "face",
                            "foreclaw",  "claw tip",      "rear claw",
                            "foreclaw",  "clawed",        "head",
                            "rear limb", "light headed",  "neck",
                            "spine",     "rear claw tip", "fur",
                            "blood",     "lung",          "nose",
                            "stomach",   "hide" },
        *bird_parts[] = { "wing",     "eye",  "face",         "wing",
                          "wing tip", "foot", "wing",         "winged",
                          "head",     "leg",  "light headed", "neck",
                          "spine",    "toe",  "feathers",     "blood",
                          "lung",     "bill", "stomach",      "skin" },
        *horse_parts[] = { "foreleg",  "eye",           "face",
                           "forehoof", "hoof tip",      "rear hoof",
                           "forehoof", "hooved",        "head",
                           "rear leg", "light headed",  "neck",
                           "backbone", "rear hoof tip", "mane",
                           "blood",    "lung",          "nose",
                           "stomach",  "hide" },
        *sphere_parts[] = { "appendage", "optic nerve", "body", "tentacle",
                            "tentacle tip", "lower appendage", "tentacle",
                            "tentacled", "body", "lower tentacle",
                            "rotational", "equator", "body",
                            "lower tentacle tip", "cilia", "life force",
                            "retina", "olfactory nerve", "interior", "skin" },
        *fungus_parts[] = { "mycelium", "visual area", "front",
                            "hypha",    "hypha",       "root",
                            "strand",   "stranded",    "cap area",
                            "rhizome",  "sporulated",  "stalk",
                            "root",     "rhizome tip", "spores",
                            "juices",   "gill",        "gill",
                            "interior", "spores" },
        *vortex_parts[] = { "region",        "eye",           "front",
                            "minor current", "minor current", "lower current",
                            "swirl",         "swirled",       "central core",
                            "lower current", "addled",        "center",
                            "currents",      "edge",          "currents",
                            "life force",    "center",        "leading edge",
                            "interior",      "exterior" },
        *snake_parts[] = { "vestigial limb", "eye", "face", "large scale",
                           "large scale tip", "rear region", "scale gap",
                           "scale gapped", "head", "rear region",
                           "light headed", "neck", "length", "rear scale",
                           "scales", "blood", "lung", "forked tongue",
                           "stomach", "scales" },
        *worm_parts[] = { "anterior segment", "light sensitive cell",
                          "clitellum", "setae", "setae", "posterior segment",
                          "segment", "segmented", "anterior segment",
                          "posterior", "over stretched", "clitellum",
                          "length", "posterior setae", "setae", "blood",
                          "skin", "prostomium", "stomach", "skin" },
        *spider_parts[] = { "pedipalp", "eye", "face", "pedipalp", "pedipalp",
                            "tarsus", "pedipalp", "palped", "cephalothorax",
                            "leg", "spun out", "cephalothorax", "abdomen",
                            "claw", "hair", "hemolymph", "book lung",
                            "labrum", "digestive tract", "cuticle" },
        *fish_parts[] = { "fin", "eye", "premaxillary", "pelvic axillary",
                          "pelvic fin", "anal fin", "pectoral fin", "finned",
                          "head", "peduncle", "played out", "gills",
                          "dorsal fin", "caudal fin", "scales", "blood",
                          "gill", "nostril", "stomach", "scales" },
        *tree_parts[] = { "branch",    "eye",      "face",     "twig",
                          "bud",       "taproot",  "claw",     "clawed",
                          "crown",     "root",     "addled",   "neck",
                          "bole",      "bud",      "leaves",   "sap",
                          "stomata",   "nose",     "interior", "bark" },
        *plant_parts[] = { "branch",     "visual area", "front",  "leaf",
                           "leaftip",    "taproot",     "twig",   "twigged",
                           "apical bud", "root",        "addled", "stem",
                           "stem",       "root-tip",    "leaves", "sap",
                           "stomata",    "stomata",     "xylem",  "epidermis" };
    struct permonst *mptr = mon->data;

    if (part <= NO_PART) {
        impossible("mbodypart: bad part %d", part);
        return "mystery part";
    }

    /* some special cases */
    if (mptr->mlet == S_DOG || mptr->mlet == S_FELINE
        || mptr->mlet == S_RODENT || mptr == &mons[PM_OWLBEAR]
        || mptr == &mons[PM_CAVE_BEAR]
        || mptr == &mons[PM_GRIZZLY_BEAR]) {
        switch (part) {
        case HAND:
            return "paw";
        case HANDED:
            return "pawed";
        case FOOT:
            return "rear paw";
        case ARM:
        case LEG:
            return horse_parts[part]; /* "foreleg", "rear leg" */
        default:
            break; /* for other parts, use animal_parts[] below */
        }
    } else if (mptr->mlet == S_YETI) { /* excl. owlbear due to 'if' above */
        /* opposable thumbs, hence "hands", "arms", "legs", &c */
        return humanoid_parts[part]; /* yeti/sasquatch, monkey/ape */
    }
    if ((part == HAND || part == HANDED)
        && ((humanoid(mptr) && (has_claws(mptr) || has_claws_undead(mptr)))
            || (mon == &gy.youmonst && !Upolyd
                && (Race_if(PM_DEMON) || Race_if(PM_TORTLE)
                    || Race_if(PM_ILLITHID) || Race_if(PM_DRAUGR)
                    || Race_if(PM_VAMPIRE)))))
        return (part == HAND) ? "claw" : "clawed";
    if ((mptr == &mons[PM_MUMAK] || mptr == &mons[PM_MASTODON]
         || mptr == &mons[PM_WOOLLY_MAMMOTH])
        && part == NOSE)
        return "trunk";
    if (mptr == &mons[PM_SHARK] && part == HAIR)
        return "skin"; /* sharks don't have scales */
    if (is_skeleton(mptr) && part == SKIN)
        return "bones"; /* skeletons don't have skin */
    if ((mptr == &mons[PM_JELLYFISH] || mptr == &mons[PM_KRAKEN])
        && (part == ARM || part == FINGER || part == HAND || part == FOOT
            || part == TOE || part == FINGERTIP))
        return "tentacle";
    if (mptr == &mons[PM_FLOATING_EYE] && part == EYE)
        return "cornea";
    if (humanoid(mptr) && (part == ARM || part == FINGER || part == FINGERTIP
                           || part == HAND || part == HANDED))
        return humanoid_parts[part];
    if (mptr->mlet == S_COCKATRICE)
        return (part == HAIR) ? snake_parts[part] : bird_parts[part];
    if (is_bird(mptr))
        return bird_parts[part];
    if (has_beak(mptr) && part == NOSE)
        return "beak";
    /* racial_centaur() also covers an unpolymorphed centaur hero (whose
       data is the role monster) and a centaur-race monster; arms and
       hands stay human through the humanoid test above */
    if (is_centaur(mptr) || racial_centaur(mon) || mptr->mlet == S_UNICORN
        || mptr == &mons[PM_KI_RIN]
        || mptr == &mons[PM_ELDRITCH_KI_RIN]
        || (mptr == &mons[PM_ROTHE] && part != HAIR))
        return horse_parts[part];
    if (mptr->mlet == S_LIGHT) {
        if (part == HANDED)
            return "rayed";
        else if (part == ARM || part == FINGER || part == FINGERTIP
                 || part == HAND)
            return "ray";
        else
            return "beam";
    }
    if (mptr == &mons[PM_STALKER] && part == HEAD)
        return "head";
    if (mptr->mlet == S_EEL && mptr != &mons[PM_JELLYFISH]
        && mptr != &mons[PM_MIND_FLAYER_LARVA])
        return fish_parts[part];
    if (mptr->mlet == S_WORM)
        return worm_parts[part];
    if (mptr->mlet == S_SPIDER)
        return spider_parts[part];
    if (slithy(mptr) || (mptr->mlet == S_DRAGON
                         && (part == HAIR || part == SKIN)))
        return snake_parts[part];
    if (mptr->mlet == S_EYE)
        return sphere_parts[part];
    if (mptr->mlet == S_JELLY || mptr->mlet == S_PUDDING
        || mptr->mlet == S_BLOB || mptr == &mons[PM_JELLYFISH])
        return jelly_parts[part];
    if (mptr->mlet == S_VORTEX || mptr->mlet == S_ELEMENTAL)
        return vortex_parts[part];
    if (mptr->mlet == S_FUNGUS)
        return fungus_parts[part];
    if (mptr->mlet == S_ENT)
        return tree_parts[part];
    if (mptr->mlet == S_PLANT)
        return plant_parts[part];
    if (is_satyr(mptr) && part == FOOT)
        return "hoof";
    if (humanoid(mptr))
        return humanoid_parts[part];
    return animal_parts[part];
}

const char *
body_part(int part)
{
    return mbodypart(&gy.youmonst, part);
}

int
poly_gender(void)
{
    /* Returns gender of polymorphed player;
     * 0/1=same meaning as flags.female, 2=none.
     */
    if (is_neuter(gy.youmonst.data) || !humanoid(gy.youmonst.data))
        return 2;
    return flags.female;
}

void
ugolemeffects(int damtype, int dam)
{
    int heal = 0;

    /* We won't bother with "slow"/"haste" since players do not
     * have a monster-specific slow/haste so there is no way to
     * restore the old velocity once they are back to human.
     */
    if (u.umonnum != PM_FLESH_GOLEM && u.umonnum != PM_IRON_GOLEM)
        return;
    switch (damtype) {
    case AD_ELEC:
        if (u.umonnum == PM_FLESH_GOLEM)
            heal = (dam + 5) / 6; /* Approx 1 per die */
        break;
    case AD_FIRE:
        if (u.umonnum == PM_IRON_GOLEM)
            heal = dam;
        break;
    }
    if (heal && (u.mh < u.mhmax)) {
        u.mh += heal;
        if (u.mh > u.mhmax)
            u.mh = u.mhmax;
        disp.botl = TRUE;
        pline("Strangely, you feel better than before.");
        exercise(A_STR, TRUE);
    }
}

/* the dragon a hero or monster would become through worn dragon armor:
   embedded scales first, then the suit, then the cloak; NON_PM if none */
int
armor_to_dragon(struct monst *mon)
{
    struct obj *array[3]; /* skin, body, cloak */
    int i;

    if (mon == &gy.youmonst) {
        array[0] = uskin;
        array[1] = uarm;
        array[2] = uarmc;
    } else {
        array[0] = (struct obj *) 0;
        array[1] = which_armor(mon, W_ARM);
        array[2] = which_armor(mon, W_ARMC);
    }

    for (i = 0; i < 3; ++i) {
        if (array[i] && Is_dragon_armor(array[i])) {
            int pm = Dragon_armor_to_pm(array[i]);

            if (pm == PM_CHROMATIC_DRAGON)
                return PM_RED_DRAGON;
            else if (pm == PM_CELESTIAL_DRAGON)
                /* their scales grant shock resistance... */
                return PM_BLUE_DRAGON;
            /* catchall for nopoly cases that aren't handled above */
            else if (!polyok(&mons[pm]))
                return PM_RED_DRAGON;
            else
                return pm;
        }
    }
    return NON_PM;
}

/* some species have awareness of other species */
staticfn void
polysense(void)
{
    short warnidx = NON_PM;

    svc.context.warntype.speciesidx = NON_PM;
    svc.context.warntype.species = 0;
    svc.context.warntype.polyd = 0;
    HWarn_of_mon &= ~FROMRACE;

    switch (u.umonnum) {
    case PM_PURPLE_WORM:
    case PM_BABY_PURPLE_WORM:
        warnidx = PM_SHRIEKER;
        break;
    case PM_VAMPIRE:
    case PM_VAMPIRE_SOVEREIGN:
    case PM_VAMPIRE_NOBLE:
    case PM_VAMPIRE_ROYAL:
    case PM_VAMPIRE_MAGE:
        svc.context.warntype.polyd = MH_HUMAN | MH_ELF;
        HWarn_of_mon |= FROMRACE;
        return;
    }
    if (ismnum(warnidx)) {
        svc.context.warntype.speciesidx = warnidx;
        svc.context.warntype.species = &mons[warnidx];
        HWarn_of_mon |= FROMRACE;
    }
}

/* True iff hero's role or race has been genocided */
boolean
ugenocided(void)
{
    return ((svm.mvitals[gu.urole.mnum].mvflags & G_GENOD)
            || (svm.mvitals[gu.urace.mnum].mvflags & G_GENOD));
}

/* how hero feels "inside" after self-genocide of role or race */
const char *
udeadinside(void)
{
    /* self-genocide used to always say "you feel dead inside" but that
       seems silly when you're polymorphed into something undead;
       monkilled() distinguishes between living (killed) and non (destroyed)
       for monster death message; we refine the nonliving aspect a bit */
    return !nonliving(gy.youmonst.data)
             ? "dead"          /* living, including demons */
             : !weirdnonliving(gy.youmonst.data)
                 ? "condemned" /* undead plus manes */
                 : "empty";    /* golems plus vortices */
}

/*polyself.c*/
