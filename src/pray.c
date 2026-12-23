/* $NHDT-Header: NetHack 5.0 pray.c 2026/06/20_22:26:43 NetHack-5.0:1.255 $ */
/* Copyright (c) Benson I. Margulies, Mike Stephenson, Steve Linhart, 1989. */
/* NetHack may be freely redistributed.  See license for details. */

#include "hack.h"

staticfn boolean mitre_inhell(void);
staticfn int prayer_done(void);
staticfn void maybe_turn_mon_iter(struct monst *);
staticfn struct obj *worst_cursed_item(void);
staticfn int in_trouble(void);
staticfn void fix_curse_trouble(struct obj *, const char *);
staticfn void fix_worst_trouble(int);
staticfn void angrygods(aligntyp);
staticfn void at_your_feet(const char *);
staticfn struct obj *dropped_gift(struct obj *);
staticfn void gpiousu(void);
staticfn void fracture_altar(void);
staticfn void gcrownu(void);
staticfn boolean gift_recently_given(short);
staticfn void record_gift(short);
staticfn struct obj *make_spellbook_gift(short);
staticfn void bestow_spellbook_gift(short, boolean);
staticfn void give_spell(void);
staticfn void pleased(aligntyp);
staticfn void fry_by_god(aligntyp, boolean);
staticfn void gods_angry(aligntyp);
staticfn void gods_upset(aligntyp);
staticfn void consume_offering(struct obj *);
staticfn void offer_too_soon(aligntyp);
staticfn void offer_real_amulet(struct obj *, aligntyp);
staticfn void offer_negative_valued(boolean, aligntyp);
staticfn void offer_fake_amulet(struct obj *, boolean, aligntyp);
staticfn void offer_different_alignment_altar(struct obj *, aligntyp);
staticfn void sacrifice_your_race(struct obj *, struct permonst *, boolean,
                                aligntyp);
staticfn boolean bestow_regular_gift(aligntyp, int);
staticfn int bestow_artifact(uchar, aligntyp, int, int);
staticfn int sacrifice_value(struct obj *);
staticfn int eval_offering(struct obj *, aligntyp);
staticfn void offer_corpse(struct obj *, boolean, aligntyp);
staticfn void resolve_offering(struct obj *, int, boolean, aligntyp);
staticfn void offer_vecna_eye(struct obj *, boolean, aligntyp);
staticfn boolean pray_revive(void);
staticfn boolean water_prayer(boolean);
staticfn boolean blocked_boulder(int, int);

/* simplify a few tests */
#define Cursed_obj(obj, typ) \
    ((obj) && (obj)->otyp == (typ) && cursed(obj, TRUE))

/*
 * Logic behind deities and altars and such:
 * + prayers are made to your god if not on an altar, and to the altar's god
 *   if you are on an altar
 * + If possible, your god answers all prayers, which is why bad things happen
 *   if you try to pray on another god's altar
 * + sacrifices work basically the same way, but the other god may decide to
 *   accept your allegiance, after which they are your god.  If rejected,
 *   your god takes over with your punishment.
 * + if you're in Gehennom, all messages come from Moloch
 */

/*
 *      Moloch, who dwells in Gehennom, is the "renegade" cruel god
 *      responsible for the theft of the Amulet from Marduk, the Creator.
 *      Moloch is unaligned.
 */
static const char *const Moloch = "Moloch";

static const char *const godvoices[] = {
    "booms out", "thunders", "rings out", "booms",
};

#define PIOUS 20
#define DEVOUT 14
#define FERVENT 9
#define STRIDENT 4

/*
 * The actual trouble priority is determined by the order of the
 * checks performed in in_trouble() rather than by these numeric
 * values, so keep that code and these values synchronized in
 * order to have the values be meaningful.
 */

#define TROUBLE_STONED 15
#define TROUBLE_SLIMED 14
#define TROUBLE_STRANGLED 13
#define TROUBLE_LAVA 12
#define TROUBLE_SICK 11
#define TROUBLE_WITHERING 10
#define TROUBLE_STARVING 9
#define TROUBLE_REGION 8 /* stinking cloud */
#define TROUBLE_HIT 7
#define TROUBLE_LYCANTHROPE 6
#define TROUBLE_COLLAPSING 5
#define TROUBLE_STUCK_IN_WALL 4
#define TROUBLE_CURSED_LEVITATION 3
#define TROUBLE_UNUSEABLE_HANDS 2
#define TROUBLE_CURSED_BLINDFOLD 1

#define TROUBLE_PUNISHED (-1)
#define TROUBLE_FUMBLING (-2)
#define TROUBLE_CURSED_ITEMS (-3)
#define TROUBLE_SADDLE (-4)
#define TROUBLE_BLIND (-5)
#define TROUBLE_POISONED (-6)
#define TROUBLE_WOUNDED_LEGS (-7)
#define TROUBLE_HUNGRY (-8)
#define TROUBLE_STUNNED (-9)
#define TROUBLE_CONFUSED (-10)
#define TROUBLE_HALLUCINATION (-11)

#define ugod_is_angry() (u.ualign.record < 0)
#define on_altar() IS_ALTAR(levl[u.ux][u.uy].typ)
#define on_shrine() ((levl[u.ux][u.uy].altarmask & AM_SHRINE) != 0)

/* used by turn undead iteration function; always reinitialized
   before iterating that, so don't need to be globals */
static int turn_undead_range;
static int turn_undead_msg_cnt;

/* TRUE if in Gehennom and not wearing Mitre,
   which allows praying inside Gehennom */
staticfn boolean
mitre_inhell(void)
{
    if (!Inhell)
        return FALSE;
    if (uarmh && uarmh->oartifact == ART_MITRE_OF_HOLINESS)
        return FALSE;
    return TRUE;
}

/* critically low hit points if hp <= 5 or hp <= maxhp/N for some N */
boolean
critically_low_hp(
    boolean only_if_injured) /* determines whether maxhp <= 5 matters */
{
    int divisor, hplim,
        curhp = Upolyd ? u.mh : u.uhp,
        maxhp = Upolyd ? u.mhmax : u.uhpmax;

    if (only_if_injured && !(curhp < maxhp))
        return FALSE;
    /* if maxhp is extremely high, use lower threshold for the division test
       (golden glow cuts off at 11+5*lvl, nurse interaction at 25*lvl; this
       ought to use monster hit dice--and a smaller multiplier--rather than
       ulevel when polymorphed, but polyself doesn't maintain that) */
    hplim = 15 * u.ulevel;
    if (maxhp > hplim)
        maxhp = hplim;
    /* 7 used to be the unconditional divisor */
    switch (xlev_to_rank(u.ulevel)) { /* maps 1..30 into 0..8 */
    case 0:
    case 1:
        divisor = 5;
        break; /* explvl 1 to 5 */
    case 2:
    case 3:
        divisor = 6;
        break; /* explvl 6 to 13 */
    case 4:
    case 5:
        divisor = 7;
        break; /* explvl 14 to 21 */
    case 6:
    case 7:
        divisor = 8;
        break; /* explvl 22 to 29 */
    default:
        divisor = 9;
        break; /* explvl 30+ */
    }
    /* 5 is a magic number in TROUBLE_HIT handling below */
    return (boolean) (curhp <= 5 || curhp * divisor <= maxhp);
}

/* return True if surrounded by impassible rock, regardless of the state
   of your own location (for example, inside a doorless closet) */
boolean
stuck_in_wall(void)
{
    int i, j, x, y, count = 0;

    if (Passes_walls)
        return FALSE;
    for (i = -1; i <= 1; i++) {
        x = u.ux + i;
        for (j = -1; j <= 1; j++) {
            if (!i && !j)
                continue;
            y = u.uy + j;
            if (!isok(x, y)
                || (IS_OBSTRUCTED(levl[x][y].typ)
                    && (levl[x][y].typ != SDOOR && levl[x][y].typ != SCORR))
                || (blocked_boulder(i, j)
                    && !racial_throws_rocks(&gy.youmonst)))
                ++count;
        }
    }
    return (count == 8) ? TRUE : FALSE;
}

/*
 * Return 0 if nothing particular seems wrong, positive numbers for
 * serious trouble, and negative numbers for comparative annoyances.
 * This returns the worst problem. There may be others, and the gods
 * may fix more than one.
 *
 * This could get as bizarre as noting surrounding opponents, (or
 * hostile dogs), but that's really hard.
 *
 * We could force rehumanize of polyselfed people, but we can't tell
 * unintentional shape changes from the other kind. Oh well.
 * 3.4.2: make an exception if polymorphed into a form which lacks
 * hands; that's a case where the ramifications override this doubt.
 */
staticfn int
in_trouble(void)
{
    struct obj *otmp;
    int i;

    /*
     * major troubles
     */
    if (Stoned)
        return TROUBLE_STONED;
    if (Slimed)
        return TROUBLE_SLIMED;
    if (Strangled)
        return TROUBLE_STRANGLED;
    if (u.utrap && u.utraptype == TT_LAVA)
        return TROUBLE_LAVA;
    if (Sick)
        return TROUBLE_SICK;
    if (HWithering && !BWithering)
        return TROUBLE_WITHERING;
    if (u.uhs >= WEAK)
        return TROUBLE_STARVING;
    if (region_danger())
        return TROUBLE_REGION;
    if ((!Upolyd || Unchanging) && critically_low_hp(FALSE))
        return TROUBLE_HIT;
    if (ismnum(u.ulycn))
        return TROUBLE_LYCANTHROPE;
    if (near_capacity() >= EXT_ENCUMBER && AMAX(A_STR) - ABASE(A_STR) > 3)
        return TROUBLE_COLLAPSING;
    if (stuck_in_wall())
        return TROUBLE_STUCK_IN_WALL;
    if (Cursed_obj(uarmf, LEVITATION_BOOTS)
        || stuck_ring(uleft, RIN_LEVITATION)
        || stuck_ring(uright, RIN_LEVITATION))
        return TROUBLE_CURSED_LEVITATION;
    if (nohands(gy.youmonst.data) || !freehand()) {
        /* for bag/box access [cf use_container()]...
           make sure it's a case that we know how to handle;
           otherwise "fix all troubles" would get stuck in a loop */
        if (welded(uwep))
            return TROUBLE_UNUSEABLE_HANDS;
        if (Upolyd && nohands(gy.youmonst.data)
            && !(druid_form || vampire_form)
            && (!Unchanging
                || ((otmp = unchanger()) != 0 && cursed(otmp, TRUE))))
            return TROUBLE_UNUSEABLE_HANDS;
    }
    if (Blindfolded && cursed(ublindf, TRUE))
        return TROUBLE_CURSED_BLINDFOLD;

    /*
     * minor troubles...
     * Cavepersons get another flavor kick: their god is
     * also a bit primitive, so they get a 10% chance of
     * their god being asleep at the switch if they've
     * abused their alignment
     */
    if (!rn2(10) && (u.ualign.abuse != 0)
        && Role_if(PM_CAVE_DWELLER))
        return 0;
    if (Punished || u_tethered())
        return TROUBLE_PUNISHED;
    if (Cursed_obj(uarmg, GAUNTLETS_OF_FUMBLING)
        || Cursed_obj(uarmf, FUMBLE_BOOTS))
        return TROUBLE_FUMBLING;
    if (worst_cursed_item())
        return TROUBLE_CURSED_ITEMS;
    if (u.usteed) { /* can't voluntarily dismount from a cursed saddle */
        otmp = which_armor(u.usteed, W_SADDLE);
        if (Cursed_obj(otmp, SADDLE))
            return TROUBLE_SADDLE;
    }

    if (BlindedTimeout > 1L && !(HBlinded & ~TIMEOUT)
        && (!u.uswallow
            || !attacktype_fordmg(u.ustuck->data, AT_ENGL, AD_BLND)))
        return TROUBLE_BLIND;
    /* deafness isn't its own trouble; healing magic cures deafness
       when it cures blindness, so do the same with trouble repair */
    if ((HDeaf & TIMEOUT) > 1L)
        return TROUBLE_BLIND;

    for (i = 0; i < A_MAX; i++)
        if (ABASE(i) < AMAX(i))
            return TROUBLE_POISONED;
    if (Wounded_legs && !u.usteed)
        return TROUBLE_WOUNDED_LEGS;
    if (u.uhs >= HUNGRY)
        return TROUBLE_HUNGRY;
    if (HStun & TIMEOUT)
        return TROUBLE_STUNNED;
    if (HConfusion & TIMEOUT)
        return TROUBLE_CONFUSED;
    if (HHallucination & TIMEOUT)
        return TROUBLE_HALLUCINATION;
    return 0;
}

/* select an item for TROUBLE_CURSED_ITEMS */
staticfn struct obj *
worst_cursed_item(void)
{
    struct obj *otmp;

    /* Infidels are immune to curses, but a cursed luckstone is still bad */
    if (Role_if(PM_INFIDEL)) {
        for (otmp = gi.invent; otmp; otmp = otmp->nobj)
            if (confers_luck(otmp) && otmp->cursed)
                return otmp;
        return (struct obj *) 0;
    }

    /* if strained or worse, check for loadstone first */
    if (near_capacity() >= HVY_ENCUMBER) {
        for (otmp = gi.invent; otmp; otmp = otmp->nobj)
            if (Cursed_obj(otmp, LOADSTONE))
                return otmp;
    }
    /* weapon takes precedence if it is interfering
       with taking off a ring or putting on a shield */
    if (welded(uwep) && (uright || bimanual(uwep))) { /* weapon */
        otmp = uwep;
    /* gloves come next, due to rings */
    } else if (uarmg && uarmg->cursed) { /* gloves */
        otmp = uarmg;
    /* then shield due to two handed weapons and spells */
    } else if (uarms && uarms->cursed) { /* shield */
        otmp = uarms;
    /* then cloak due to body armor */
    } else if (uarmc && uarmc->cursed) { /* cloak */
        otmp = uarmc;
    } else if (uarm && uarm->cursed) { /* suit */
        otmp = uarm;
    /* if worn helmet of opposite alignment is making you an adherent
       of the current god, he/she/it won't uncurse that for you */
    } else if (uarmh && uarmh->cursed /* helmet */
               && uarmh->otyp != HELM_OF_OPPOSITE_ALIGNMENT) {
        otmp = uarmh;
    } else if (uarmf && uarmf->cursed) { /* boots */
        otmp = uarmf;
    } else if (uarmu && uarmu->cursed) { /* shirt */
        otmp = uarmu;
    } else if (uamul && uamul->cursed) { /* amulet */
        otmp = uamul;
    } else if (uleft && uleft->cursed) { /* left ring */
        otmp = uleft;
    } else if (uright && uright->cursed) { /* right ring */
        otmp = uright;
    } else if (ublindf && ublindf->cursed) { /* eyewear */
        otmp = ublindf; /* must be non-blinding lenses */
    /* if weapon wasn't handled above, do it now */
    } else if (welded(uwep)) { /* weapon */
        otmp = uwep;
    /* active secondary weapon even though it isn't welded */
    } else if (uswapwep && uswapwep->cursed && u.twoweap) {
        otmp = uswapwep;
    /* all worn items ought to be handled by now */
    } else {
        for (otmp = gi.invent; otmp; otmp = otmp->nobj) {
            if (!otmp->cursed)
                continue;
            if (otmp->otyp == LOADSTONE || confers_luck(otmp))
                break;
        }
    }
    return otmp;
}

staticfn void
fix_curse_trouble(struct obj *otmp, const char *what)
{
    if (!otmp) {
        impossible("fix_curse_trouble: nothing to uncurse.");
        return;
    }
    if (otmp == uarmg && Glib) {
        make_glib(0);
        Your("%s are no longer slippery.", gloves_simple_name(uarmg));
        if (!cursed(otmp, TRUE))
            return;
    }
    if (!Blind || (otmp == ublindf && Blindfolded_only)) {
        pline("%s %s.",
                what ? what : (const char *) Yobjnam2(otmp, "softly glow"),
                hcolor(NH_AMBER));
        iflags.last_msg = PLNMSG_OBJ_GLOWS;
        otmp->bknown = !Hallucination; /* ok to skip set_bknown() */
    }
    uncurse(otmp);
    update_inventory();
}

staticfn void
fix_worst_trouble(int trouble)
{
    int i, maxhp;
    struct obj *otmp = 0;
    const char *what = (const char *) 0;
    static NEARDATA const char leftglow[] = "Your left ring softly glows",
                               rightglow[] = "Your right ring softly glows";

    switch (trouble) {
    case TROUBLE_STONED:
        make_stoned(0L, "You feel more limber.", 0, (char *) 0);
        break;
    case TROUBLE_SLIMED:
        make_slimed(0L, "The slime disappears.");
        break;
    case TROUBLE_STRANGLED:
        if (uamul && uamul->otyp == AMULET_OF_STRANGULATION) {
            Your("amulet vanishes!");
            useup(uamul);
        }
        You("can breathe again.");
        Strangled = 0;
        disp.botl = TRUE;
        break;
    case TROUBLE_LAVA:
        /* teleport should always succeed, but if not, just untrap them;
           any lift the lava kept down is told after the rescue */
        if (!safe_teleds(TELEDS_NO_FLAGS))
            reset_utrap_deferred();
        rescued_from_terrain(DISSOLVED); /* DISSOLVED: pending cause of death
                                          * if trouble didn't get cured */
        lift_msg_deferred();
        break;
    case TROUBLE_STARVING:
        /* temporarily lost strength recovery now handled by init_uhunger() */
        FALLTHROUGH;
        /* FALLTHRU*/
    case TROUBLE_HUNGRY:
        Your("%s feels content.", body_part(STOMACH));
        init_uhunger();
        disp.botl = TRUE;
        break;
    case TROUBLE_SICK:
        You_feel("better.");
        make_sick(0L, (char *) 0, FALSE, SICK_ALL);
        break;
    case TROUBLE_WITHERING:
        set_itimeout(&HWithering, (long) 0);
        disp.botl = TRUE;
        if (!Withering)
            You("stop withering.");
        else
            You_feel("a little less dessicated.");
        break;
    case TROUBLE_REGION:
        /* stinking cloud, with hero vulnerable to HP loss */
        region_safety();
        break;
    case TROUBLE_HIT:
        /* "fix all troubles" will keep trying if hero has
           5 or less hit points, so make sure they're always
           boosted to be more than that */
        You_feel("much better.");
        if (Upolyd) {
            maxhp = u.mhmax + rnd(5);
            setuhpmax(max(maxhp, 5 + 1), FALSE); /* acts as setmhmax() */
            u.mh = u.mhmax;
        }
        maxhp = u.uhpmax;
        if (maxhp < u.ulevel * 5 + 11)
            maxhp += rnd(5);
        /* True: update u.uhpmax even if currently poly'd */
        setuhpmax(max(maxhp, 5 + 1), TRUE);
        u.uhp = u.uhpmax; /* setuhpmax() will do this when u.uhp is higher
                           * than u.uhpmax; prayer also does this if lower */
        disp.botl = TRUE;
        break;
    case TROUBLE_COLLAPSING:
        /* override Fixed_abil; uncurse that if feasible */
        You_feel("%sstronger.",
                 (AMAX(A_STR) - ABASE(A_STR) > 6) ? "much " : "");
        ABASE(A_STR) = AMAX(A_STR);
        disp.botl = TRUE;
        if (Fixed_abil) {
            if ((otmp = stuck_ring(uleft, RIN_SUSTAIN_ABILITY)) != 0) {
                if (otmp == uleft)
                    what = leftglow;
            } else if ((otmp = stuck_ring(uright, RIN_SUSTAIN_ABILITY))
                       != 0) {
                if (otmp == uright)
                    what = rightglow;
            }
            if (otmp) {
                fix_curse_trouble(otmp, what);
                break;
            }
        }
        break;
    case TROUBLE_STUCK_IN_WALL:
        /* no control, but works on no-teleport levels */
        if (safe_teleds(TELEDS_NO_FLAGS)) {
            Your("surroundings change.");
        } else {
            /* safe_teleds() couldn't find a safe place; perhaps the
               level is completely full.  As a last resort, confer
               intrinsic wall/rock-phazing.  Hero might get stuck
               again fairly soon....
               Without something like this, fix_all_troubles can get
               stuck in an infinite loop trying to fix STUCK_IN_WALL
               and repeatedly failing. */
            set_itimeout(&HPasses_walls, (long) (d(4, 4) + 4)); /* 8..20 */
            disp.botl = TRUE; /* show the Phasing status condition */
            /* how else could you move between packed rocks or among
               lattice forming "solid" rock? */
            You_feel("much slimmer.");
        }
        break;
    case TROUBLE_CURSED_LEVITATION:
        if (Cursed_obj(uarmf, LEVITATION_BOOTS)) {
            otmp = uarmf;
        } else if ((otmp = stuck_ring(uleft, RIN_LEVITATION)) != 0) {
            if (otmp == uleft)
                what = leftglow;
        } else if ((otmp = stuck_ring(uright, RIN_LEVITATION)) != 0) {
            if (otmp == uright)
                what = rightglow;
        }
        fix_curse_trouble(otmp, what);
        break;
    case TROUBLE_UNUSEABLE_HANDS:
        if (welded(uwep)) {
            otmp = uwep;
            fix_curse_trouble(otmp, what);
            break;
        }
        if (Upolyd && nohands(gy.youmonst.data)
            && !(druid_form || vampire_form)) {
            if (!Unchanging) {
                Your("shape becomes uncertain.");
                rehumanize(); /* "You return to {normal} form." */
            } else if ((otmp = unchanger()) != 0 && cursed(otmp, TRUE)) {
                /* otmp is an amulet of unchanging */
                fix_curse_trouble(otmp, what);
                break;
            }
        }
        if (nohands(gy.youmonst.data) || !freehand())
            impossible("fix_worst_trouble: couldn't cure hands.");
        break;
    case TROUBLE_CURSED_BLINDFOLD:
        otmp = ublindf;
        fix_curse_trouble(otmp, what);
        break;
    case TROUBLE_LYCANTHROPE:
        you_unwere(TRUE);
        break;
    /*
     */
    case TROUBLE_PUNISHED:
        Your("chain disappears.");
        if (u_tethered())
            buried_ball_to_freedom(TRUE);
        else
            unpunish();
        break;
    case TROUBLE_FUMBLING:
        if (Cursed_obj(uarmg, GAUNTLETS_OF_FUMBLING))
            otmp = uarmg;
        else if (Cursed_obj(uarmf, FUMBLE_BOOTS))
            otmp = uarmf;
        fix_curse_trouble(otmp, what);
        break;
    case TROUBLE_CURSED_ITEMS:
        otmp = worst_cursed_item();
        if (otmp == uright)
            what = rightglow;
        else if (otmp == uleft)
            what = leftglow;
        fix_curse_trouble(otmp, what);
        break;
    case TROUBLE_POISONED:
        /* override Fixed_abil; ignore items which confer that */
        if (Hallucination)
            pline("There's a tiger in your tank.");
        else
            You_feel("in good health again.");
        for (i = 0; i < A_MAX; i++) {
            if (ABASE(i) < AMAX(i)) {
                ABASE(i) = AMAX(i);
                disp.botl = TRUE;
            }
        }
        encumber_msg();
        break;
    case TROUBLE_BLIND: { /* handles deafness as well as blindness */
        char msgbuf[BUFSZ];
        const char *eyes = body_part(EYE);
        boolean cure_deaf = (HDeaf & TIMEOUT) ? TRUE : FALSE;

        msgbuf[0] = '\0';
        /* the timer, not Blinded: a blindness the Eyes of the Overworld
           are overriding is still the trouble in_trouble() reported, and
           it has to be gone when this returns */
        if (BlindedTimeout) {
            if (eyecount(gy.youmonst.data) != 1)
                eyes = makeplural(eyes);
            Sprintf(msgbuf, "Your %s %s better", eyes, vtense(eyes, "feel"));
            u.ucreamed = 0;
            make_blinded(0L, FALSE);
        }
        if (cure_deaf) {
            make_deaf(0L, FALSE);
            if (!Deaf)
                Sprintf(eos(msgbuf), "%s can hear again",
                        !*msgbuf ? "You" : " and you");
        }
        if (*msgbuf)
            pline("%s.", msgbuf);
        break;
    }
    case TROUBLE_WOUNDED_LEGS:
        heal_legs(0);
        break;
    case TROUBLE_STUNNED:
        make_stunned(0L, TRUE);
        break;
    case TROUBLE_CONFUSED:
        make_confused(0L, TRUE);
        break;
    case TROUBLE_HALLUCINATION:
        /* only the timed part is fixed; the hallucinating option's
           permanent state stays */
        if (!u.uroleplay.hallu)
            pline("Looks like you are back in Kansas.");
        (void) make_hallucinated(0L, FALSE, 0L);
        break;
    case TROUBLE_SADDLE:
        otmp = which_armor(u.usteed, W_SADDLE);
        /* the saddle can come off between in_trouble() and here */
        if (!otmp)
            break;
        if (!Blind) {
            pline("%s %s.", Yobjnam2(otmp, "softly glow"), hcolor(NH_AMBER));
            set_bknown(otmp, 1);
        }
        uncurse(otmp);
        break;
    }
}

/* "I am sometimes shocked by... the nuns who never take a bath without
 * wearing a bathrobe all the time.  When asked why, since no man can see them,
 * they reply 'Oh, but you forget the good God'.  Apparently they conceive of
 * the Deity as a Peeping Tom, whose omnipotence enables Him to see through
 * bathroom walls, but who is foiled by bathrobes." --Bertrand Russell, 1943
 * Divine wrath, dungeon walls, and armor follow the same principle.
 */
void
god_zaps_you(aligntyp resp_god)
{
    if (u.uswallow) {
        pline(
          "Suddenly a bolt of lightning comes down at you from the heavens!");
        pline("It strikes %s!", mon_nam(u.ustuck));
        if (!resists_elec(u.ustuck)) {
            pline("%s fries to a crisp!", Monnam(u.ustuck));
            /* Yup, you get experience.  It takes guts to successfully
             * pull off this trick on your god, anyway.
             * Other credit/blame applies (luck or alignment adjustments),
             * but not direct kill count (pacifist conduct).
             */
            xkilled(u.ustuck, XKILL_NOMSG | XKILL_NOCONDUCT);
        } else
            pline("%s seems unaffected.", Monnam(u.ustuck));
    } else {
        pline("Suddenly, a bolt of lightning strikes you!");
        if (Reflecting) {
            shieldeff(u.ux, u.uy);
            if (Blind)
                pline("For some reason you're unaffected.");
            else
                (void) ureflects("%s reflects from your %s.", "It");
            monstseesu(M_SEEN_REFL);
        } else if (how_resistant(SHOCK_RES) == 100) {
            shieldeff(u.ux, u.uy);
            pline("It seems not to affect you.");
            monstseesu(M_SEEN_ELEC);
            monstunseesu(M_SEEN_REFL);
        } else {
            fry_by_god(resp_god, FALSE);
            monstunseesu(M_SEEN_REFL | M_SEEN_ELEC);
        }
    }

    pline("%s is not deterred...", align_gname(resp_god));
    if (u.uswallow) {
        pline("A wide-angle disintegration beam aimed at you hits %s!",
              mon_nam(u.ustuck));
        if (!resists_disint(u.ustuck)) {
            pline("%s disintegrates into a pile of dust!", Monnam(u.ustuck));
            xkilled(u.ustuck, XKILL_NOMSG | XKILL_NOCORPSE | XKILL_NOCONDUCT);
        } else
            pline("%s seems unaffected.", Monnam(u.ustuck));
    } else {
        pline("A wide-angle disintegration beam hits you!");

        /* disintegrate shield and body armor before disintegrating
         * the impudent mortal, like black dragon breath -3.
         */
        if (uarms && !(EReflecting & W_ARMS)
            && !(EDisint_resistance & W_ARMS))
            (void) disintegrate_arm(uarms);
        if (uarmc && !(EReflecting & W_ARMC)
            && !(EDisint_resistance & W_ARMC))
            (void) disintegrate_arm(uarmc);
        if (uarm && !(EReflecting & W_ARM) && !(EDisint_resistance & W_ARM)
            && !uarmc)
            (void) disintegrate_arm(uarm);
        if (uarmu && !uarm && !uarmc)
            (void) disintegrate_arm(uarmu);
        if (how_resistant(DISINT_RES) < 100) {
            fry_by_god(resp_god, TRUE);
            monstunseesu(M_SEEN_DISINT);
        } else {
            You("bask in its %s glow for a minute...", NH_BLACK);
            godvoice(resp_god, "I believe it not!");
            monstseesu(M_SEEN_DISINT);
        }
        if (Is_astralevel(&u.uz) || Is_sanctum(&u.uz)) {
            /* one more try for high altars */
            SetVoice((struct monst *) 0, 0, 80, voice_deity);
            verbalize("Thou cannot escape my wrath, mortal!");
            summon_minion(resp_god, FALSE);
            summon_minion(resp_god, FALSE);
            summon_minion(resp_god, FALSE);
            SetVoice((struct monst *) 0, 0, 80, voice_deity);
            verbalize("Destroy %s, my servants!", uhim());
        }
    }
}

staticfn void
fry_by_god(aligntyp resp_god, boolean via_disintegration)
{
    You("%s!", !via_disintegration ? "fry to a crisp"
                                   : "disintegrate into a pile of dust");
    svk.killer.format = KILLED_BY;
    Sprintf(svk.killer.name, "the wrath of %s", align_gname(resp_god));
    done(DIED);
}

staticfn void
angrygods(aligntyp resp_god)
{
    int maxanger, new_ublesscnt;

    if (mitre_inhell())
        resp_god = A_NONE;
    u.ublessed = 0; /* lose divine protection */

    /* changed from tmp = u.ugangr + abs (u.uluck) -- rph */
    /* added test for alignment diff -dlc */
    if (resp_god != u.ualign.type)
        maxanger = u.ualign.record / 2 + (Luck > 0 ? -Luck / 3 : -Luck);
    else
        maxanger = 3 * u.ugangr + ((Luck > 0 || u.ualign.record >= STRIDENT)
                                   ? -Luck / 3
                                   : -Luck);
    if (maxanger < 1)
        maxanger = 1; /* possible if bad align & good luck */
    else if (maxanger > 15)
        maxanger = 15; /* be reasonable */

    switch (rn2(maxanger)) {
    case 0:
    case 1:
        You_feel("that %s is %s.", align_gname(resp_god),
                 Hallucination ? "bummed" : "displeased");
        break;
    case 2:
    case 3:
        godvoice(resp_god, (char *) 0);
        pline("\"Thou %s, %s.\"",
              (ugod_is_angry() && resp_god == u.ualign.type)
                  ? "hast strayed from the path"
                  : "art arrogant",
              gy.youmonst.data->mlet == S_HUMAN ? "mortal" : "creature");
        SetVoice((struct monst *) 0, 0, 80, voice_deity);
        verbalize("Thou must relearn thy lessons!");
        (void) adjattrib(A_WIS, -1, FALSE);
        losexp((char *) 0);
        break;
    case 6:
        /* a chain to a buried ball counts as punishment already */
        if (!Punished && !u_tethered()) {
            gods_angry(resp_god);
            punish((struct obj *) 0);
            break;
        }
        FALLTHROUGH;
        /* FALLTHRU */
    case 4:
    case 5:
        gods_angry(resp_god);
        if (!Blind && !Antimagic)
            pline("%s glow surrounds you.", An(hcolor(NH_BLACK)));
        if (rn2(2) || !attrcurse())
            rndcurse();
        break;
    case 7:
    case 8:
        godvoice(resp_god, (char *) 0);
        SetVoice((struct monst *) 0, 0, 80, voice_deity);
        verbalize("Thou durst %s me?",
                  (on_altar() && (a_align(u.ux, u.uy) != resp_god))
                      ? "scorn"
                      : "call upon");
        /* [why isn't this using verbalize()?] */
        pline("\"Then die, %s!\"",
              (gy.youmonst.data->mlet == S_HUMAN) ? "mortal" : "creature");
        summon_minion(resp_god, FALSE);
        break;

    default:
        gods_angry(resp_god);
        god_zaps_you(resp_god);
        break;
    }
    /* even though this might not be in response to prayer, set pray timer */
    new_ublesscnt = rnz(300);
    if (new_ublesscnt > u.ublesscnt)
        u.ublesscnt = new_ublesscnt;
    return;
}

/* helper to print "str appears at your feet", or appropriate */
staticfn void
at_your_feet(const char *str)
{
    if (Blind)
        str = Something;
    if (u.uswallow) {
        /* barrier between you and the floor */
        pline("%s %s into %s %s.", str, vtense(str, "drop"),
              s_suffix(mon_nam(u.ustuck)), mbodypart(u.ustuck, STOMACH));
    } else {
        pline("%s %s %s your %s!", str,
              vtense(str, Blind ? "land" : "appear"),
              Levitation ? "beneath" : "at",
              makeplural(body_part(FOOT)));
    }
}

/* the #wizpious command */
int
wiz_pious(void)
{
    You("are now piously aligned.");
    gpiousu();
    return ECMD_OK;
}

/* the #wizcrown command */
int
wiz_crown(void)
{
    Your("crown, my %s.", flags.female ? "queen" : "king");
    gcrownu();
    return ECMD_OK;
}

/* set the alignment record to the top of the 'pious' band */
staticfn void
gpiousu(void)
{
    u.ualign.record = PIOUS;
}

/* a crowning gift was dropped at the hero's feet; dropy()'s flooreffects
   can destroy it or carry it elsewhere (and an engulfer can eat it);
   dropy()'s return reports the same thing, and so does the object's
   location, which is checked here so the caller does not keep blessing
   or discovering a gift that no longer sits on the floor */
staticfn struct obj *
dropped_gift(struct obj *obj)
{
    if (obj->where == OBJ_DELETED
        || (!u.uswallow && obj->where != OBJ_FLOOR))
        return (struct obj *) 0;
    return obj;
}

/* a divine event has 'used up' the altar the hero is standing on:
   crowning, conversion and artifact gifts crack it, and a fractured
   altar no longer yields artifact gifts */
staticfn void
fracture_altar(void)
{
    levl[u.ux][u.uy].frac_altar = 1;
    if (!Blind)
        pline("A bolt of lightning from above strikes the altar,"
              " nearly splitting it in two!");
    else
        You("feel a surge of energy as the altar you're standing on"
            " shudders violently!");
}

staticfn void
gcrownu(void)
{
    struct obj *obj, *in_hand;
    const char *what;
    boolean already_exists;
    short class_gift;
#define ok_wep(o) ((o) && ((o)->oclass == WEAPON_CLASS || is_weptool(o)))

    /* Moloch-worshippers get intrinsics from becoming a demon */
    if (u.ualign.type != A_NONE) {
        incr_resistance(&HFire_resistance, 100);
        incr_resistance(&HCold_resistance, 100);
        incr_resistance(&HShock_resistance, 100);
        incr_resistance(&HSleep_resistance, 100);
        incr_resistance(&HPoison_resistance, 100);
        HSee_invisible |= FROMOUTSIDE;
        /* small chance to obtain sick resistance, but not
           this way if infidel (see below) */
        if (!rn2(10))
            HSick_resistance |= FROMOUTSIDE;

        monstseesu(M_SEEN_FIRE | M_SEEN_COLD | M_SEEN_ELEC
                   | M_SEEN_SLEEP | M_SEEN_POISON);
    }

    /* Aasimar with unblemished alignment gain death resistance
       when crowned - a reward for celestial purity.
       Uses FROMRACE so it can be revoked/restored by abuse */
    if (Race_if(PM_AASIMAR) && u.ualign.abuse == 0) {
        HDeath_resistance |= FROMRACE;
        You("are blessed with the gift of immortality!");
    }

    godvoice(u.ualign.type, (char *) 0);

    class_gift = STRANGE_OBJECT;
    /* 3.3.[01] had this in the A_NEUTRAL case,
       preventing chaotic wizards from receiving a spellbook */
    if (Role_if(PM_WIZARD)
        && !wielding_artifact(ART_VORPAL_BLADE)
        && !wielding_artifact(ART_STORMBRINGER)
        && !carrying(SPE_POWER_WORD_KILL)) {
        class_gift = SPE_POWER_WORD_KILL;
    } else if (Role_if(PM_DRUID)
               && !wielding_artifact(ART_VORPAL_BLADE)
               && !carrying(SPE_FINGER_OF_DEATH)) {
        class_gift = SPE_FINGER_OF_DEATH;
    } else if (Role_if(PM_MONK) && (!uwep || !uwep->oartifact)
               && !(u.twoweap && uswapwep && uswapwep->oartifact)
               && !carrying(SPE_RESTORE_ABILITY)) {
        /* monks rarely wield a weapon; draugr can't read spellbooks
           so they receive armor instead */
        if (!Race_if(PM_DRAUGR))
            class_gift = SPE_RESTORE_ABILITY;
        else
            class_gift = GAUNTLETS_OF_PROTECTION;
    }

    obj = ok_wep(uwep) ? uwep : 0;
    already_exists = FALSE; /* lint suppression */
    /* the crowning artifact when the hero already wields it, which may
       be as the off-hand weapon while two-weaponing */
    in_hand = (struct obj *) 0;
    switch (u.ualign.type) {
    case A_LAWFUL:
        u.uevent.uhand_of_elbereth = 1;
        if (Role_if(PM_CLERIC))
            in_hand = wielded_artifact(ART_MJOLLNIR);
        else if (Role_if(PM_CAVE_DWELLER))
            in_hand = wielded_artifact(Race_if(PM_GIANT) ? ART_KEOLEWA
                                                         : ART_GIANTSLAYER);
        else
            in_hand = wielded_artifact(ART_EXCALIBUR);
        SetVoice((struct monst *) 0, 0, 80, voice_deity);
        verbalize("I crown thee...  The Hand of Elbereth!");
        learn_elbereth();
        livelog_printf(LL_DIVINEGIFT,
                       "was crowned \"The Hand of Elbereth\" by %s",
                       u_gname());
        if (on_altar() && levl[u.ux][u.uy].frac_altar == 0)
            fracture_altar();
        break;
    case A_NEUTRAL:
        u.uevent.uhand_of_elbereth = 2;
        /* priests aren't supposed to use edged weapons */
        if (Role_if(PM_CLERIC)) {
            in_hand = wielded_artifact(ART_MJOLLNIR);
            already_exists = exist_artifact(HEAVY_WAR_HAMMER,
                                            artiname(ART_MJOLLNIR));
        } else if (Role_if(PM_CAVE_DWELLER)) {
            if (Race_if(PM_GIANT)) {
                in_hand = wielded_artifact(ART_KEOLEWA);
                already_exists = exist_artifact(CLUB,
                                                artiname(ART_KEOLEWA));
            } else {
                in_hand = wielded_artifact(ART_GIANTSLAYER);
                already_exists = exist_artifact(SPEAR,
                                                artiname(ART_GIANTSLAYER));
            }
        } else {
            in_hand = wielded_artifact(ART_VORPAL_BLADE);
            already_exists = exist_artifact(LONG_SWORD,
                                            artiname(ART_VORPAL_BLADE));
        }
        SetVoice((struct monst *) 0, 0, 80, voice_deity);
        verbalize("Thou shalt be my Envoy of Balance!");
        livelog_printf(LL_DIVINEGIFT, "became %s Envoy of Balance",
                       s_suffix(u_gname()));
        if (on_altar() && levl[u.ux][u.uy].frac_altar == 0)
            fracture_altar();
        break;
    case A_CHAOTIC:
        u.uevent.uhand_of_elbereth = 3;
        /* priests aren't supposed to use edged weapons */
        if (Role_if(PM_CLERIC)) {
            in_hand = wielded_artifact(ART_MJOLLNIR);
            already_exists = exist_artifact(HEAVY_WAR_HAMMER,
                                            artiname(ART_MJOLLNIR));
        } else {
            in_hand = wielded_artifact(ART_STORMBRINGER);
            already_exists = exist_artifact(RUNESWORD,
                                            artiname(ART_STORMBRINGER));
        }
        if (Role_if(PM_CLERIC))
            what = "take lives";
        else
            what = (((already_exists && !in_hand)
                     || class_gift != STRANGE_OBJECT)
                    ? "take lives"
                    : "steal souls");
        SetVoice((struct monst *) 0, 0, 80, voice_deity);
        verbalize("Thou art chosen to %s for My Glory!", what);
        livelog_printf(LL_DIVINEGIFT, "was chosen to %s for the Glory of %s",
                       what, u_gname());
        if (on_altar() && levl[u.ux][u.uy].frac_altar == 0)
            fracture_altar();
        break;
    case A_NONE:
        u.uevent.uhand_of_elbereth = 4;
        if (Role_if(PM_INFIDEL)) {
            SetVoice((struct monst *) 0, 0, 80, voice_deity);
            verbalize("Thou shalt be my vassal of suffering and terror!");
            livelog_printf(LL_DIVINEGIFT, "became the Emissary of Moloch");
            unrestrict_weapon_skill(P_TRIDENT);
            P_MAX_SKILL(P_TRIDENT) = P_EXPERT;
            /* unlock riding if restricted (e.g. centaur).
               infidels can get to skilled, so don't just unrestrict it */
            if (P_RESTRICTED(P_RIDING)) {
                P_SKILL(P_RIDING) = P_UNSKILLED;
                P_MAX_SKILL(P_RIDING) = P_SKILLED;
                P_ADVANCE(P_RIDING) = 0;
            }
            if (Race_if(PM_DRAUGR)) {
                in_hand = wielded_artifact(ART_ANGELSLAYER);
                already_exists =
                    exist_artifact(TRIDENT, artiname(ART_ANGELSLAYER));
                incr_resistance(&HShock_resistance, 100);
                HSee_invisible |= FROMOUTSIDE;
                monstseesu(M_SEEN_ELEC);
            } else {
                int maxint, maxwis;

                if (Upolyd)
                    rehumanize(); /* return to original form -- not a
                                   * demon yet */
                class_gift = SPE_FIREBALL; /* no special weapon */
                /* lose ALL old racial abilities */
                adjabil(u.ulevel, 0);
                maxint = gu.urace.attrmax[A_INT];
                maxwis = gu.urace.attrmax[A_WIS];
                gu.urace = race_demon;
                /* mental faculties are not changed by demonization */
                gu.urace.attrmax[A_INT] = maxint;
                gu.urace.attrmax[A_WIS] = maxwis;
                /* in case we started out as a giant */
                gy.youmonst.data->msize = MZ_HUMAN;
                /* gain demonic resistances */
                adjabil(0, u.ulevel);
                /* resistances - not shock res because that can be
                   gained by leveling up, and not cold res because
                   demons and cold typically don't mix */
                incr_resistance(&HSleep_resistance, 100);
                /* move this line so adjabil doesn't flash e.g. warning
                   on and off */
                pline1(
                 "Wings sprout from your back and you grow a barbed tail!");
                set_uasmon();
                newsym(u.ux, u.uy);
                retouch_equipment(2); /* silver */
                monstseesu(M_SEEN_FIRE | M_SEEN_POISON | M_SEEN_SLEEP);
            }
            if (on_altar() && levl[u.ux][u.uy].frac_altar == 0)
                fracture_altar();
        }
        break;
    }

    if (objects[class_gift].oc_class == SPBOOK_CLASS) {
        if (!u.uconduct.literate
            && known_spell(class_gift) == spe_Unknown) {
            /* an illiterate hero who never learned the spell has it put
               straight into their mind instead of receiving the book */
            boolean learned = (force_learn_spell(class_gift) != '\0');

            if (learned)
                pline("Divine knowledge of the spell '%s' fills your mind!",
                      OBJ_NAME(objects[class_gift]));
            /* no book; obj may still hold uwep from above, which is
               enhanced below only once the spell is known */
            obj = (struct obj *) 0;
            u.ugifts++;
            if (learned)
                livelog_printf(LL_DIVINEGIFT | LL_ARTIFACT,
                               "had divine knowledge of the spell '%s'"
                               " bestowed upon %s by %s",
                               OBJ_NAME(objects[class_gift]), uhim(),
                               u_gname());
        } else {
            char bbuf[BUFSZ];

            obj = mksobj(class_gift, TRUE, FALSE);
            /* get book type before dropping (don't think that could
               destroy the book because we need to be on an altar in
               order to become crowned, but be paranoid about it) */
            Strcpy(bbuf, actualoname(obj)); /* for livelog; "spellbook of
                                             * <foo>" even if hero doesn't
                                             * know book */
            bless(obj);
            obj->bknown = 1; /* ok to skip set_bknown() */
            observe_object(obj);
            at_your_feet(upstart(ansimpleoname(obj)));
            dropy(obj);
            obj = dropped_gift(obj);
            u.ugifts++;
            /* not an artifact, but treat like one for this situation;
               classify as a spoiler in case player hasn't IDed the book
               yet */
            livelog_printf(LL_DIVINEGIFT | LL_ARTIFACT | LL_SPOILER,
                           "was bestowed with %s", bbuf);
        }

        /* when the spell is known (already, or just now), enhance the
           currently wielded weapon rather than the book */
        if (known_spell(class_gift) != spe_Unknown && ok_wep(uwep))
            obj = uwep; /* to be blessed,&c */
    } else if (objects[class_gift].oc_class == ARMOR_CLASS) {
        char abuf[BUFSZ];

        /* draugr Monk crowning gift is armor rather than a spellbook */
        obj = mksobj(class_gift, TRUE, FALSE);
        if (obj->spe < 0)
            obj->spe = 0; /* a divine gift is never damaged goods */
        Strcpy(abuf, actualoname(obj)); /* for livelog; "gauntlets of
                                         * protection" even if hero
                                         * doesn't know the armor */
        bless(obj);
        obj->bknown = 1; /* ok to skip set_bknown() */
        observe_object(obj);
        at_your_feet(upstart(ansimpleoname(obj)));
        dropy(obj);
        obj = dropped_gift(obj);
        u.ugifts++;
        /* not an artifact, but treat like one for this situation;
           classify as a spoiler in case player hasn't IDed the armor */
        livelog_printf(LL_DIVINEGIFT | LL_ARTIFACT | LL_SPOILER,
                       "was bestowed with %s", abuf);
    }

    switch (u.ualign.type) {
    case A_LAWFUL:
        if (class_gift != STRANGE_OBJECT) {
            ; /* already got bonus above */
        } else if (in_hand) {
            /* already wielding it; enhance it below rather than the
               primary weapon it may be held second to */
            obj = in_hand;
        } else if (obj && obj->otyp == LONG_SWORD && !obj->oartifact
                   && !(Role_if(PM_CLERIC) || Role_if(PM_CAVE_DWELLER))) {
            char lbuf[BUFSZ];

            Strcpy(lbuf, simpleonames(obj)); /* before transformation */
            if (!Blind)
                Your("sword shines brightly for a moment.");
            obj = oname(obj, artiname(ART_EXCALIBUR),
                        ONAME_GIFT | ONAME_KNOW_ARTI);
            if (is_art(obj, ART_EXCALIBUR)) {
                u.ugifts++;
                u.uconduct.artitouch++;
                livelog_printf(LL_DIVINEGIFT | LL_ARTIFACT,
                               "had %s wielded %s transformed into %s",
                               uhis(), lbuf, artiname(ART_EXCALIBUR));
            }
        } else if (obj && obj->otyp == HEAVY_WAR_HAMMER && !obj->oartifact
                   && Role_if(PM_CLERIC)) {
            char lbuf[BUFSZ];

            Strcpy(lbuf, simpleonames(obj)); /* before transformation */
            if (!Blind)
                Your("hammer shines brightly for a moment.");
            obj = oname(obj, artiname(ART_MJOLLNIR),
                        ONAME_GIFT | ONAME_KNOW_ARTI);
            if (is_art(obj, ART_MJOLLNIR)) {
                u.ugifts++;
                u.uconduct.artitouch++;
                livelog_printf(LL_DIVINEGIFT | LL_ARTIFACT,
                               "had %s wielded %s transformed into %s",
                               uhis(), lbuf, artiname(ART_MJOLLNIR));
            }
        } else if (Role_if(PM_CAVE_DWELLER)) {
            if (Race_if(PM_GIANT)) {
                if (obj && obj->otyp == CLUB && !obj->oartifact) {
                    char lbuf[BUFSZ];

                    Strcpy(lbuf, simpleonames(obj)); /* before transform */
                    if (!Blind)
                        Your("club shines brightly for a moment.");
                    obj = oname(obj, artiname(ART_KEOLEWA),
                                ONAME_GIFT | ONAME_KNOW_ARTI);
                    if (is_art(obj, ART_KEOLEWA)) {
                        u.ugifts++;
                        u.uconduct.artitouch++;
                        livelog_printf(LL_DIVINEGIFT | LL_ARTIFACT,
                                       "had %s wielded %s transformed into %s",
                                       uhis(), lbuf, artiname(ART_KEOLEWA));
                    }
                }
            } else {
                if (obj && obj->otyp == SPEAR && !obj->oartifact) {
                    char lbuf[BUFSZ];

                    Strcpy(lbuf, simpleonames(obj)); /* before transform */
                    if (!Blind)
                        Your("spear shines brightly for a moment.");
                    obj = oname(obj, artiname(ART_GIANTSLAYER),
                                ONAME_GIFT | ONAME_KNOW_ARTI);
                    if (is_art(obj, ART_GIANTSLAYER)) {
                        u.ugifts++;
                        u.uconduct.artitouch++;
                        livelog_printf(LL_DIVINEGIFT | LL_ARTIFACT,
                                       "had %s wielded %s transformed into %s",
                                       uhis(), lbuf,
                                       artiname(ART_GIANTSLAYER));
                    }
                }
            }
        }
        /* acquire Excalibur's skill regardless of weapon or gift
           (non-priests/non-cavepersons only) */
        if (!(Role_if(PM_CLERIC) || Role_if(PM_CAVE_DWELLER)))
            unrestrict_weapon_skill(P_LONG_SWORD);
        if (is_art(obj, ART_EXCALIBUR))
            discover_artifact(ART_EXCALIBUR);
        if (is_art(obj, ART_MJOLLNIR))
            discover_artifact(ART_MJOLLNIR);
        if (is_art(obj, ART_KEOLEWA))
            discover_artifact(ART_KEOLEWA);
        if (is_art(obj, ART_GIANTSLAYER))
            discover_artifact(ART_GIANTSLAYER);
        break;
    case A_NEUTRAL:
        if (class_gift != STRANGE_OBJECT) {
            ; /* already got bonus above */
        } else if (in_hand) {
            obj = in_hand;
            if (!(Role_if(PM_CLERIC) || Role_if(PM_CAVE_DWELLER)))
                Your("%s goes snicker-snack!", xname(obj));
            observe_object(obj);
        } else if (!already_exists) {
            if (Role_if(PM_CLERIC)) {
                obj = mksobj(HEAVY_WAR_HAMMER, FALSE, FALSE);
                obj = oname(obj, artiname(ART_MJOLLNIR),
                            ONAME_GIFT | ONAME_KNOW_ARTI);
                obj->spe = 1;
                at_your_feet("A hammer");
                dropy(obj);
                obj = dropped_gift(obj);
                u.ugifts++;
                livelog_printf(LL_DIVINEGIFT | LL_ARTIFACT,
                               "was bestowed with %s",
                               artiname(ART_MJOLLNIR));
            } else if (Role_if(PM_CAVE_DWELLER)) {
                if (Race_if(PM_GIANT)) {
                    obj = mksobj(CLUB, FALSE, FALSE);
                    obj = oname(obj, artiname(ART_KEOLEWA),
                                ONAME_GIFT | ONAME_KNOW_ARTI);
                    obj->spe = 1;
                    at_your_feet("A club");
                    dropy(obj);
                    obj = dropped_gift(obj);
                    u.ugifts++;
                    livelog_printf(LL_DIVINEGIFT | LL_ARTIFACT,
                                   "was bestowed with %s",
                                   artiname(ART_KEOLEWA));
                } else {
                    obj = mksobj(SPEAR, FALSE, FALSE);
                    obj = oname(obj, artiname(ART_GIANTSLAYER),
                                ONAME_GIFT | ONAME_KNOW_ARTI);
                    obj->spe = 1;
                    at_your_feet("A spear");
                    dropy(obj);
                    obj = dropped_gift(obj);
                    u.ugifts++;
                    livelog_printf(LL_DIVINEGIFT | LL_ARTIFACT,
                                   "was bestowed with %s",
                                   artiname(ART_GIANTSLAYER));
                }
            } else {
                obj = mksobj(LONG_SWORD, FALSE, FALSE);
                obj = oname(obj, artiname(ART_VORPAL_BLADE),
                            ONAME_GIFT | ONAME_KNOW_ARTI);
                obj->spe = 1;
                at_your_feet("A sword");
                dropy(obj);
                obj = dropped_gift(obj);
                u.ugifts++;
                livelog_printf(LL_DIVINEGIFT | LL_ARTIFACT,
                               "was bestowed with %s",
                               artiname(ART_VORPAL_BLADE));
            }
        }
        /* acquire Vorpal Blade's skill regardless of weapon or gift
           (non-priests/non-cavepersons only) */
        if (!(Role_if(PM_CLERIC) || Role_if(PM_CAVE_DWELLER)))
            unrestrict_weapon_skill(P_LONG_SWORD);
        if (is_art(obj, ART_VORPAL_BLADE))
            discover_artifact(ART_VORPAL_BLADE);
        if (is_art(obj, ART_MJOLLNIR))
            discover_artifact(ART_MJOLLNIR);
        if (is_art(obj, ART_KEOLEWA))
            discover_artifact(ART_KEOLEWA);
        if (is_art(obj, ART_GIANTSLAYER))
            discover_artifact(ART_GIANTSLAYER);
        break;
    case A_CHAOTIC: {
        char swordbuf[BUFSZ];

        Sprintf(swordbuf, "%s sword", hcolor(NH_BLACK));
        if (class_gift != STRANGE_OBJECT) {
            ; /* already got bonus above */
        } else if (in_hand) {
            obj = in_hand;
            if (!Role_if(PM_CLERIC))
                Your("%s hums ominously!", swordbuf);
            observe_object(obj);
        } else if (!already_exists) {
            if (Role_if(PM_CLERIC)) {
                obj = mksobj(HEAVY_WAR_HAMMER, FALSE, FALSE);
                obj = oname(obj, artiname(ART_MJOLLNIR),
                            ONAME_GIFT | ONAME_KNOW_ARTI);
                obj->spe = 1;
                at_your_feet("A hammer");
                dropy(obj);
                obj = dropped_gift(obj);
                u.ugifts++;
                livelog_printf(LL_DIVINEGIFT | LL_ARTIFACT,
                               "was bestowed with %s",
                               artiname(ART_MJOLLNIR));
            } else {
                obj = mksobj(RUNESWORD, FALSE, FALSE);
                obj = oname(obj, artiname(ART_STORMBRINGER),
                            ONAME_GIFT | ONAME_KNOW_ARTI);
                obj->spe = 1;
                at_your_feet(An(swordbuf));
                dropy(obj);
                obj = dropped_gift(obj);
                u.ugifts++;
                livelog_printf(LL_DIVINEGIFT | LL_ARTIFACT,
                               "was bestowed with %s",
                               artiname(ART_STORMBRINGER));
            }
        }
        /* acquire Stormbringer's skill regardless of weapon or gift */
        if (!Role_if(PM_CLERIC))
            unrestrict_weapon_skill(P_BROAD_SWORD);
        if (is_art(obj, ART_STORMBRINGER))
            discover_artifact(ART_STORMBRINGER);
        if (is_art(obj, ART_MJOLLNIR))
            discover_artifact(ART_MJOLLNIR);
        break;
    }
    case A_NONE:
        if (Race_if(PM_DRAUGR)) {
            if (class_gift != STRANGE_OBJECT) {
                ; /* already got bonus above */
            } else if (in_hand) {
                obj = in_hand;
                if (!Blind)
                    Your("%s briefly flares with an eldritch glow.",
                         xname(obj));
                observe_object(obj);
            } else if (!already_exists) {
                obj = mksobj(TRIDENT, FALSE, FALSE);
                obj = oname(obj, artiname(ART_ANGELSLAYER),
                            ONAME_GIFT | ONAME_KNOW_ARTI);
                obj->spe = 1;
                at_your_feet("A trident");
                dropy(obj);
                obj = dropped_gift(obj);
                u.ugifts++;
                livelog_printf(LL_DIVINEGIFT | LL_ARTIFACT,
                               "was bestowed with %s",
                               artiname(ART_ANGELSLAYER));
            }
            if (is_art(obj, ART_ANGELSLAYER))
                discover_artifact(ART_ANGELSLAYER);
        } else {
            /* OK, we don't get an artifact, but surely Moloch
               can at least offer His own blessing? */
            obj = uwep;
            if (ok_wep(obj) && !obj->oartifact
                && obj->quan == 1L
                && (obj->oprops & ITEM_PROP_MASK) == 0L) {
                Your("%s is wreathed in hellfire!",
                     simple_typename(obj->otyp));
                obj->oprops |= ITEM_FIRE;
                obj->oprops_known |= ITEM_FIRE;
            }
        }
        break;
    default:
        obj = 0; /* lint */
        break;
    }

    /* enhance weapon regardless of alignment or artifact status */
    if (ok_wep(obj)) {
        maybe_erodeproof(obj, 1);
        obj->oeroded = obj->oeroded2 = 0;
        obj->forged_qual = FQ_NORMAL;
        obj->bknown = obj->rknown = 1; /* ok to skip set_bknown() */
        if (obj->spe < 1)
            obj->spe = 1;
        /* acquire skill in this weapon */
        unrestrict_weapon_skill(weapon_type(obj));
        /* last, because cursing a weapon held in the off hand while
           two-weaponing makes the hero drop it */
        if (u.ualign.type == A_NONE)
            curse(obj);
        else
            bless(obj);
    } else if (class_gift == STRANGE_OBJECT) {
        /* opportunity knocked, but there was nobody home... */
        You_feel("unworthy.");
    }
    update_inventory();

    /* lastly, confer an extra skill slot/credit beyond the
       up-to-29 you can get from gaining experience levels */
    add_weapon_skill(1);
    return;
}

/* Check if object type was recently given as a gift */
staticfn boolean
gift_recently_given(short otyp)
{
    int i;

    for (i = 0; i < MAX_GIFT_HISTORY; i++)
        if (u.ugift_history[i] == otyp)
            return TRUE;
    return FALSE;
}

/* Record a gift in the circular history buffer */
staticfn void
record_gift(short otyp)
{
    u.ugift_history[u.ugift_hist_idx] = otyp;
    u.ugift_hist_idx = (u.ugift_hist_idx + 1) % MAX_GIFT_HISTORY;
}

/* Generate a divine spellbook gift for prayer rewards or sacrifice
   gifts. max_spell: SPE_SUMMON_ELEMENTAL for druids, SPE_ORB_OF_FROST
   otherwise. Returns object or NULL on failure */
staticfn struct obj *
make_spellbook_gift(short max_spell)
{
    struct obj *otmp;
    int trycnt = u.ulevel + 1;

    otmp = mkobj(SPBOOK_no_NOVEL, TRUE);
    if (!otmp)
        return (struct obj *) 0;

    while (--trycnt > 0) {
        if (otmp->otyp != SPE_BLANK_PAPER) {
            /* a forgotten spell counts as known, as for crowning */
            if (known_spell(otmp->otyp) == spe_Unknown
                && !P_RESTRICTED(spell_skilltype(otmp->otyp))
                && !gift_recently_given((short) otmp->otyp))
                break; /* usable, not yet known, not recently gifted */
        } else {
            if ((!objects[SPE_BLANK_PAPER].oc_name_known
                 || carrying(MAGIC_MARKER)) && u.uconduct.literate
                && !gift_recently_given((short) otmp->otyp))
                break;
        }
        otmp->otyp = rnd_class(svb.bases[SPBOOK_CLASS], max_spell);
        set_material(otmp, objects[otmp->otyp].oc_material);
    }
    return otmp;
}

/* create and bestow a spellbook gift; shared by the prayer reward and
   the sacrifice spellbook arms (an illiterate hero has the spell put
   directly into their mind instead of receiving the book). The
   sacrifice flag adds that path's extras */
staticfn void
bestow_spellbook_gift(short max_spell, boolean sacrifice)
{
    struct obj *otmp;
    short gift_otyp;
    boolean learned;

    otmp = make_spellbook_gift(max_spell);
    if (!otmp)
        return;

    gift_otyp = otmp->otyp; /* save before potential obfree */

    if (!u.uconduct.literate && otmp->otyp != SPE_BLANK_PAPER
        && known_spell(otmp->otyp) == spe_Unknown) {
        learned = (force_learn_spell(otmp->otyp) != '\0');
        if (learned)
            pline("Divine knowledge of the spell '%s' fills your mind!",
                  OBJ_NAME(objects[otmp->otyp]));
        obfree(otmp, (struct obj *) 0);
        otmp = (struct obj *) 0;
        if (learned)
            livelog_printf(LL_DIVINEGIFT | (sacrifice ? LL_ARTIFACT : 0L),
                           "had divine knowledge of the spell '%s' bestowed upon %s by %s",
                           OBJ_NAME(objects[gift_otyp]), uhim(), u_gname());
    } else {
        bless(otmp);
        otmp->oeroded = otmp->oeroded2 = 0;
        at_your_feet("A spellbook");
        place_object(otmp, u.ux, u.uy);
        newsym(u.ux, u.uy);
        livelog_printf(LL_DIVINEGIFT | (sacrifice ? LL_ARTIFACT : 0L),
                       "had %s given to %s by %s",
                       an(xname(otmp)), uhim(), u_gname());
        if (!Hallucination && !Blind) {
            otmp->dknown = 1;
            makeknown(otmp->otyp);
        }
    }
    if (sacrifice) {
        godvoice(u.ualign.type, "Use this gift skillfully!");
        if (!otmp || is_magic(otmp))
            u.ugifts++;
        u.ublesscnt = rnz(300 + (50 * u.ugifts));
        exercise(A_WIS, TRUE);
    }
    record_gift(gift_otyp);
}

staticfn void
give_spell(void)
{
    /* cavepersons or those of the draugr race don't mess around
       with spells, so do nothing */
    if (Role_if(PM_CAVE_DWELLER) || Race_if(PM_DRAUGR))
        return;

    /* not yet known spells are given preference over already known
       ones; also, try to grant a spell for which there is a skill
       slot. Druids get access to druid-specific spells */
    bestow_spellbook_gift(Role_if(PM_DRUID) ? SPE_SUMMON_ELEMENTAL
                                            : SPE_ORB_OF_FROST,
                          FALSE);
}

staticfn void
pleased(aligntyp g_align)
{
    /* don't use p_trouble, worst trouble may get fixed while praying */
    int trouble = in_trouble(); /* what's your worst difficulty? */
    int pat_on_head = 0, kick_on_butt;

    You_feel("that %s is %s.", align_gname(g_align),
             (u.ualign.record >= DEVOUT)
                 ? Hallucination ? "pleased as punch" : "well-pleased"
                 : (u.ualign.record >= STRIDENT)
                       ? Hallucination ? "ticklish" : "pleased"
                       : Hallucination ? "full" : "satisfied");

    /* not your deity */
    if (on_altar() && gp.p_aligntyp != u.ualign.type) {
        You_feel("guilty.");
        adjalign(-1);
        record_abuse_event_dtl(-1, ABUSE_WRONG_ALTAR,
                               Align2amask(gp.p_aligntyp) + 1, 0);
        return;
    } else if (u.ualign.record < 2 && trouble <= 0)
        adjalign(1);

    /*
     * Depending on your luck & align level, the god you prayed to will:
     *  - fix your worst problem if it's major;
     *  - fix all your major problems;
     *  - fix your worst problem if it's minor;
     *  - fix all of your problems;
     *  - do you a gratuitous favor.
     *
     * If you make it to the last category, you roll randomly again
     * to see what they do for you.
     *
     * If your luck is at least 0, then you are guaranteed rescued from
     * your worst major problem.
     */
    if (!trouble && u.ualign.record >= DEVOUT) {
        /* if hero was in trouble, but got better, no special favor */
        if (gp.p_trouble == 0)
            pat_on_head = 1;
    } else {
        int action, prayer_luck;
        int tryct = 0;

        /* Negative luck is normally impossible here (can_pray() forces
           prayer failure in that situation), but it's possible for
           Luck to drop during the period of prayer occupation and
           become negative by the time we get here.  [Reported case
           was lawful character whose stinking cloud caused a delayed
           killing of a peaceful human, triggering the "murderer"
           penalty while successful prayer was in progress.  It could
           also happen due to inconvenient timing on Friday 13th, but
           the magnitude there (-1) isn't big enough to cause trouble.]
           We don't bother remembering start-of-prayer luck, just make
           sure it's at least -1 so that Luck+2 is big enough to avoid
           a divide by zero crash when generating a random number.  */
        prayer_luck = max(Luck, -1); /* => (prayer_luck + 2 > 0) */
        action = rn1(prayer_luck + (on_altar() ? 3 + on_shrine() : 2), 1);
        if (!on_altar())
            action = min(action, 3);
        if (u.ualign.record < STRIDENT)
            action = (u.ualign.record > 0 || !rnl(2)) ? 1 : 0;

        switch (min(action, 5)) {
        case 5:
            pat_on_head = 1;
            FALLTHROUGH;
            /*FALLTHRU*/
        case 4:
            do
                fix_worst_trouble(trouble);
            /* allow more tries than there are troubles */
            while ((trouble = in_trouble()) != 0 && ++tryct < 30);
            break;

        case 3:
            /* up to 10 troubles */
            fix_worst_trouble(trouble);
            FALLTHROUGH;
            /*FALLTHRU*/
        case 2:
            /* up to 9 troubles */
            while ((trouble = in_trouble()) > 0 && (++tryct < 20))
                fix_worst_trouble(trouble);
            break;

        case 1:
            if (trouble > 0)
                fix_worst_trouble(trouble);
            break;
        case 0:
            break; /* your god blows you off, too bad */
        }
    }

    /* note: can't get pat_on_head unless all troubles have just been
       fixed or there were no troubles to begin with; hallucination
       won't be in effect so special handling for it is superfluous.
       Cavepersons are sometimes ignored by their god if they've
       abused their alignment */
    if (pat_on_head
        && ((Role_if(PM_CAVE_DWELLER)
             && (u.ualign.abuse != 0)) ? rn2(10) : 1)) {
        /* Luck can drop below -1 during prayer occupation; clamp the
           divisor so rn2(0) does not crash. Low luck falls through
           case 0 (no extra gift) */
        int gift_slot = (Luck + 6) >> 1;

        if (gift_slot < 1)
            gift_slot = 1;
        switch (rn2(gift_slot)) {
        case 0:
            break;
        case 1:
            if (uwep && (welded(uwep) || uwep->oclass == WEAPON_CLASS
                         || is_weptool(uwep))) {
                char repair_buf[BUFSZ];

                *repair_buf = '\0';
                if (uwep->oeroded || uwep->oeroded2)
                    Sprintf(repair_buf, " and %s now as good as new",
                            otense(uwep, "are"));

                if (uwep->cursed) {
                    if (!Blind) {
                        pline("%s %s%s.", Yobjnam2(uwep, "softly glow"),
                              (g_align == A_NONE ? hcolor(NH_BLACK)
                                                 : hcolor(NH_AMBER)),
                              repair_buf);
                        iflags.last_msg = PLNMSG_OBJ_GLOWS;
                    } else
                        You_feel("the power of %s over %s.", u_gname(),
                                 yname(uwep));
                    if (g_align == A_NONE)
                        ; /* already cursed */
                    else
                        uncurse(uwep);
                    uwep->bknown = 1; /* ok to bypass set_bknown() */
                    *repair_buf = '\0';
                } else if (!uwep->blessed) {
                    if (!Blind) {
                        pline("%s with %s aura%s.",
                              Yobjnam2(uwep, "softly glow"),
                              (g_align == A_NONE
                               ? an(hcolor(NH_BLACK))
                               : an(hcolor(NH_LIGHT_BLUE))), repair_buf);
                        iflags.last_msg = PLNMSG_OBJ_GLOWS;
                    } else
                        You_feel("the %s of %s over %s.",
                                 (g_align == A_NONE ? "power" : "blessing"),
                                 u_gname(), yname(uwep));
                    if (g_align == A_NONE)
                        curse(uwep);
                    else
                        bless(uwep);
                    uwep->bknown = 1; /* ok to bypass set_bknown() */
                    *repair_buf = '\0';
                }

                /* fix any rust/burn/rot damage, but don't protect
                   against future damage */
                if (uwep->oeroded || uwep->oeroded2) {
                    uwep->oeroded = uwep->oeroded2 = 0;
                    /* only give this message if we didn't just bless
                       or uncurse (which has already given a message) */
                    if (*repair_buf)
                        pline("%s as good as new!",
                              Yobjnam2(uwep, Blind ? "feel" : "look"));
                }
                update_inventory();
            }
            break;
        case 3:
            /* takes 2 hints to get the music to enter the stronghold;
               skip if you've solved it via mastermind or destroyed the
               drawbridge (both set uopened_dbridge) or if you've already
               travelled past the Valley of the Dead (gehennom_entered) */
            if (!u.uevent.uopened_dbridge && !u.uevent.gehennom_entered) {
                if (u.uevent.uheard_tune < 1) {
                    godvoice(g_align, (char *) 0);
                    SetVoice((struct monst *) 0, 0, 80, voice_deity);
                    verbalize("Hark, %s!", is_human(gy.youmonst.data)
                                               ? "mortal"
                                               : "creature");
                    SetVoice((struct monst *) 0, 0, 80, voice_deity);
                    verbalize(
                       "To enter the castle, thou must play the right tune!");
                    u.uevent.uheard_tune++;
                    break;
                } else if (u.uevent.uheard_tune < 2) {
                    Soundeffect(se_divine_music, 50);
                    You_hear("a divine music...");
                    pline("It sounds like:  \"%s\".", svt.tune);
                    u.uevent.uheard_tune++;
                    record_achievement(ACH_TUNE);
                    break;
                }
            }
            FALLTHROUGH;
            /*FALLTHRU*/
        case 2:
            if (!Blind)
                You("are surrounded by %s %s.",
                    (g_align == A_NONE ? an(hcolor(NH_BLACK))
                                       : an(hcolor(NH_GOLDEN))),
                    (g_align == A_NONE ? "mist" : "glow"));
            /* if any levels have been lost (and not yet regained),
               treat this effect like blessed full healing */
            if (u.ulevel < u.ulevelmax) {
                u.ulevelmax -= 1; /* see potion.c */
                pluslvl(FALSE);
            } else {
                u.uhpmax += 5;
                if (u.uhpmax > u.uhppeak)
                    u.uhppeak = u.uhpmax;
                if (Upolyd)
                    u.mhmax += 5;
            }
            u.uhp = u.uhpmax;
            if (Upolyd)
                u.mh = u.mhmax;
            if (ABASE(A_STR) < AMAX(A_STR)) {
                ABASE(A_STR) = AMAX(A_STR);
                disp.botl = TRUE; /* before potential message */
                encumber_msg();
            }
            if (u.uhunger < 900)
                init_uhunger();
            /* luck couldn't have been negative at start of prayer because
               the prayer would have failed, but might have been decremented
               due to a timed event (delayed death of peaceful monster hit
               by hero-created stinking cloud) during the praying interval */
            if (u.uluck < 0)
                u.uluck = 0;
            /* superfluous; if hero was blinded we'd be handling trouble
               rather than issuing a pat-on-head */
            u.ucreamed = 0;
            make_blinded(0L, TRUE);
            disp.botl = TRUE;
            break;
        case 4: {
            struct obj *otmp, *nextobj;
            int any = 0;

            if (Blind)
                You_feel("the power of %s.", u_gname());
            else
                You("are surrounded by %s aura.",
                    (g_align == A_NONE ? an(hcolor(NH_BLACK))
                                       : an(hcolor(NH_LIGHT_BLUE))));
            for (otmp = gi.invent; otmp; otmp = nextobj) {
                nextobj = otmp->nobj;
                if (otmp->cursed && g_align != A_NONE
                    && (otmp != uarmh /* [see worst_cursed_item()] */
                        || uarmh->otyp != HELM_OF_OPPOSITE_ALIGNMENT)
                    /* drow benefit from lit cursed magic lamps
                       (permanent darkness) */
                    && !(Race_if(PM_DROW) && otmp->otyp == MAGIC_LAMP
                         && otmp->lamplit)) {
                    if (!Blind) {
                        pline("%s %s.", Yobjnam2(otmp, "softly glow"),
                              hcolor(NH_AMBER));
                        iflags.last_msg = PLNMSG_OBJ_GLOWS;
                        otmp->bknown = 1; /* ok to bypass set_bknown() */
                        ++any;
                    }
                    uncurse(otmp);
                /* Moloch will curse any blessed/uncursed piece of
                   armor or weapon */
                } else if (!otmp->cursed && g_align == A_NONE
                           && (otmp->oclass == ARMOR_CLASS
                               || otmp->oclass == WEAPON_CLASS)) {
                    if (!Blind) {
                        pline("%s %s.", Yobjnam2(otmp, "softly glow"),
                              hcolor(NH_BLACK));
                        iflags.last_msg = PLNMSG_OBJ_GLOWS;
                        otmp->bknown = 1; /* ok to bypass set_bknown() */
                        ++any;
                    }
                    curse(otmp);
                }
            }
            if (any)
                update_inventory();
            break;
        }
        case 5: {
            static NEARDATA const char msg[] =
                "\"and thus I grant thee the gift of %s!\"";

            godvoice(u.ualign.type,
                     "Thou hast pleased me with thy progress,");
            if (!(HTelepat & INTRINSIC) && !Race_if(PM_DRAUGR)) {
                HTelepat |= FROMOUTSIDE;
                pline(msg, "Telepathy");
                /* telepathic monsters show up even when not blind */
                see_monsters();
            } else if (!(HFast & INTRINSIC)) {
                HFast |= FROMOUTSIDE;
                pline(msg, "Speed");
            } else if (!(HStealth & INTRINSIC)) {
                HStealth |= FROMOUTSIDE;
                pline(msg, "Stealth");
            } else {
                if (!(HProtection & INTRINSIC)) {
                    HProtection |= FROMOUTSIDE;
                    if (!u.ublessed)
                        u.ublessed = rn1(3, 2);
                } else
                    u.ublessed++;
                pline(msg, "my protection");
            }
            SetVoice((struct monst *) 0, 0, 80, voice_deity);
            verbalize("Use it wisely in my name!");
            break;
        }
        case 7:
        case 8:
            if (u.ualign.record >= PIOUS && !u.uevent.uhand_of_elbereth) {
                gcrownu();
                break;
            }
            FALLTHROUGH;
            /*FALLTHRU*/
        case 6:
            give_spell();
            break;
        default:
            impossible("Confused deity!");
            break;
        }
    } else if (pat_on_head) {
        You_feel("that %s is not entirely paying attention.",
                 align_gname(g_align));
    }

    u.ublesscnt = rnz(350);
    kick_on_butt = u.uevent.udemigod ? 1 : 0;
    if (u.uevent.uhand_of_elbereth)
        kick_on_butt++;
    if (kick_on_butt)
        u.ublesscnt += kick_on_butt * rnz(1000);

    /* Avoid games that go into infinite loops of copy-pasted commands
       with no human interaction; this is a DoS vector against the
       computer running NetHack. Once the turn counter is over 100000,
       every additional 100 turns increases the prayer timeout by 1,
       thus eventually hunger prayers will fail and some other source
       of nutrition will be required. The increase gets throttled at
       LARGEST_INT so that the int timeout cannot overflow */
    if (svm.moves > 100000L) {
        long incr = (svm.moves - 100000L) / 100L,
             largest_ublesscnt_incr = (long) (LARGEST_INT - u.ublesscnt);

        if (incr > largest_ublesscnt_incr)
            incr = largest_ublesscnt_incr;
        u.ublesscnt += (int) incr;
    }

    return;
}

/* either blesses or curses water on the altar,
 * returns true if it found any water here.
 */
staticfn boolean
water_prayer(boolean bless_water)
{
    struct obj *otmp;
    long changed = 0;
    boolean other = FALSE, bc_known = !(Blind || Hallucination);

    for (otmp = svl.level.objects[u.ux][u.uy]; otmp; otmp = otmp->nexthere) {
        /* turn water into (un)holy water */
        if (otmp->otyp == POT_WATER
            && (bless_water ? !otmp->blessed : !otmp->cursed)) {
            otmp->blessed = bless_water;
            otmp->cursed = !bless_water;
            otmp->bknown = bc_known; /* ok to bypass set_bknown() */
            changed += otmp->quan;
        } else if (otmp->oclass == POTION_CLASS)
            other = TRUE;
    }
    if (!Blind && changed) {
        pline("%s potion%s on the altar glow%s %s for a moment.",
              ((other && changed > 1L) ? "Some of the"
                                       : (other ? "One of the" : "The")),
              ((other || changed > 1L) ? "s" : ""), (changed > 1L ? "" : "s"),
              (bless_water ? hcolor(NH_LIGHT_BLUE) : hcolor(NH_BLACK)));
    }
    return (boolean) (changed > 0L);
}

int
moffer(struct monst *mtmp)
{
    struct obj *otmp, *nextobj;

    /* loop based on select_hwep */
    for (otmp = mtmp->minvent; otmp; otmp = nextobj) {
        nextobj = otmp->nobj;
        if (otmp->otyp == AMULET_OF_YENDOR && In_endgame(&u.uz)
            && !mtmp->mpeaceful && !mindless(mtmp->data)
            && !is_animal(mtmp->data)
            && a_align(mtmp->mx, mtmp->my) == sgn(mon_aligntyp(mtmp))) {
            if (canseemon(mtmp))
                pline("%s raises the Amulet of Yendor high above the altar!",
                      Monnam(mtmp));
            else
                You("sense a disturbance in the natural order of things.  "
                    "The Amulet of Yendor has been sacrificed!");
            /* game is now unwinnable... oops */
            m_useup(mtmp, otmp);
            livelog_printf(LL_ARTIFACT,
                           "failed their quest! %s has sacrificed "
                           "the Amulet of Yendor, ascending",
                           upstart(x_monnam(mtmp, ARTICLE_THE, (char *) 0,
                                            SUPPRESS_IT, TRUE)));
            if (is_demon(mtmp->data) || mtmp->iswiz) {
                if (canseemon(mtmp))
                    pline("%s gains ultimate power, %s, and erases you "
                          "from existence.",
                          Monnam(mtmp),
                          Deaf ? "smirks at you" : "laughs fiendishly");
                else
                    You("have been erased from existence.");
                Sprintf(svk.killer.name, "%s wrath",
                        s_suffix(x_monnam(mtmp, ARTICLE_A, (char *) 0,
                                          SUPPRESS_IT, FALSE)));
                svk.killer.format = KILLED_BY;
                done(DIED);
            } else {
                if (canseemon(mtmp))
                    pline("%s accepts the Amulet and gains dominion over "
                          "the gods, and %s ascends to demigodhood!",
                          a_gname_at(mtmp->mx, mtmp->my), mon_nam(mtmp));
                else
                    You("sense that %s has gained dominion over the gods "
                        "as its vassal ascends to demigodhood.",
                        a_gname_at(mtmp->mx, mtmp->my));
                if (Luck >= 10) {
                    if (canseemon(mtmp))
                        pline("Luckily for you, %s does not smite you with "
                              "their newfound power, and you are allowed "
                              "to live.",
                              mon_nam(mtmp));
                    else
                        pline("Somehow, you are allowed to live.");
                    pline("However, your quest ends here...");
                    done(ESCAPED);
                } else {
                    if (canseemon(mtmp))
                        pline("The Demigod of %s looks down upon you, and "
                              "squashes you like the ant that you are.",
                              a_gname_at(mtmp->mx, mtmp->my));
                    else
                        You("are squashed like an insect!");
                    Sprintf(svk.killer.name, "%s indifference",
                            s_suffix(x_monnam(mtmp, ARTICLE_A, (char *) 0,
                                              SUPPRESS_IT, FALSE)));
                    svk.killer.format = KILLED_BY;
                    done(DIED);
                }
            }
            return MMOVE_DONE;
        }
    }
    return MMOVE_NOTHING;
}

void
godvoice(aligntyp g_align, const char *words)
{
    const char *quot = "";

    if (words)
        quot = "\"";
    else
        words = "";

    pline_The("voice of %s %s: %s%s%s", align_gname(g_align),
              ROLL_FROM(godvoices), quot, words, quot);
}

staticfn void
gods_angry(aligntyp g_align)
{
    godvoice(g_align, "Thou hast angered me.");
}

/* The g_align god is upset with you. */
staticfn void
gods_upset(aligntyp g_align)
{
    if (g_align == u.ualign.type)
        u.ugangr++;
    else if (u.ugangr)
        u.ugangr--;
    angrygods(g_align);
}

staticfn void
consume_offering(struct obj *otmp)
{
    if (Hallucination)
        switch (rn2(3)) {
        case 0:
            Your("sacrifice sprouts wings and a propeller and roars away!");
            break;
        case 1:
            Your("sacrifice puffs up, swelling bigger and bigger, and pops!");
            break;
        case 2:
            Your(
     "sacrifice collapses into a cloud of dancing particles and fades away!");
            break;
        }
    else if (Blind && u.ualign.type == A_LAWFUL)
        Your("sacrifice disappears!");
    else
        Your("sacrifice is consumed in a %s!",
             (u.ualign.type == A_LAWFUL)
                ? "flash of light"
                : (u.ualign.type == A_NEUTRAL)
                    ? "plume of smoke"
                    : (u.ualign.type == A_NONE)
                        ? "torrent of hellfire"
                        : "burst of flame");
    if (carried(otmp))
        useup(otmp);
    else
        useupf(otmp, 1L);
    exercise(A_WIS, TRUE);
}

/* feedback when attempting to offer the Amulet on a "low altar" (not one of
   the high altars in the temples on the Astral Plane or Moloch's Sanctum) */
staticfn void
offer_too_soon(aligntyp altaralign)
{
    if (altaralign == A_NONE && u.ualign.type != A_NONE && Inhell) {
        /* offering on an unaligned altar in Gehennom;
           hero has left Moloch's Sanctum (caller handles that)
           so is in the process of getting away with the Amulet;
           for any unaligned altar outside of Gehennom, give the
           "you feel ashamed" feedback for wrong alignment below;
           an Infidel serves Moloch and falls through to the
           "urge to descend deeper" hint instead */
        gods_upset(A_NONE); /* Moloch becomes angry */
        return;
    }
    You_feel("%s.", Hallucination
                    ? "homesick"
                    /* if on track, give a big hint */
                    : (altaralign == u.ualign.type)
                        ? (Role_if(PM_INFIDEL)
                           ? "an urge to descend deeper"
                           : "an urge to return to the surface")
                        /* else headed towards celestial disgrace */
                        : "ashamed");
}

void
desecrate_altar(boolean highaltar, aligntyp altaralign)
{
    char gvbuf[BUFSZ];

    /*
     * REAL BAD NEWS!!! High altars cannot be converted.  Even an attempt
     * gets the god who owns it truly pissed off.  The same effect for
     * deliberately destroying a normal altar.
     */
    /* if you did this to your own altar, your god will hold a grudge... */
    if (altaralign == u.ualign.type) {
        adjalign(-20);
        u.ugangr += 5;
    }
    You_feel("the air around you grow charged...");
    pline("Suddenly, you realize that %s has noticed you...",
          align_gname(altaralign));
    Sprintf(gvbuf, "So, mortal!  You dare desecrate my %s!",
            highaltar ? "High Temple" : "altar");
    godvoice(altaralign, gvbuf);
    /* Throw everything we have at the player */
    god_zaps_you(altaralign);
}

/* offering the Amulet on a high altar (checked by caller) ends the game;
   we don't declare this 'NORETURN' because done() can return (if called
   with some reasons other than ASCENDED and ESCAPED) */
staticfn void
offer_real_amulet(struct obj *otmp, aligntyp altaralign)
{
    static NEARDATA const char
        cloud_of_smoke[] = "A cloud of %s smoke surrounds you...";

    if (!rn2(3) && Is_astralevel(&u.uz)
        && uarmh && uarmh->otyp == HELM_OF_OPPOSITE_ALIGNMENT) {
        /* just got caught trying to be sneaky */
        You(
 "offer the Amulet of Yendor to %s... but %s has noticed your deception!",
            a_gname(), align_gname(u.ualignbase[A_CURRENT]));
        /* your god isn't thrilled about it */
        godvoice(u.ualignbase[A_CURRENT],
                 "Thou shall pay for thy trickery, mortal!");
        godvoice(u.ualignbase[A_CURRENT],
                 "Bring unto me what is rightfully mine!");
        /* say goodbye to the HoOA */
        pline("Your %s turns to dust and is blown away!",
              helm_simple_name(uarmh));
        wornarm_destroyed(uarmh);
        change_luck(-5);
        adjalign(-5);
        record_abuse_event(-5, ABUSE_DECEPTION);
        /* and forget about ever being able to pray.
           at least the hero is able to continue and
           perhaps redeem themselves */
        gods_upset(u.ualignbase[A_CURRENT]);
        return;
    }

    /* The final Test.  Did you win? */
    if (uamul == otmp)
        Amulet_off();
    if (carried(otmp))
        useup(otmp); /* well, it's gone now */
    else
        useupf(otmp, 1L);

    You("offer the Amulet of Yendor to %s...", a_gname());

    if (altaralign == A_NONE) {
        /* Moloch's high altar at the bottom of Gehennom. */
        if (Role_if(PM_INFIDEL)) {
            /* Infidels still have an ascension run,
               they just carry a different McGuffin */
            otmp = find_quest_artifact(1 << OBJ_INVENT);
            godvoice(A_NONE, (char *) 0);
            if (!otmp) {
                qt_pager("moloch_offer_no_idol");
            } else {
                qt_pager("moloch_offer_idol");
                if (otmp->where == OBJ_CONTAINED) {
                    /* the Idol cannot be contained now,
                       so we have to remove it */
                    obj_extract_self(otmp);
                    otmp = hold_another_object(otmp, "Oops!",
                                               (const char *) 0,
                                               (const char *) 0);
                }
                if (otmp) {
                    You_feel("strange energies envelop %s.",
                             the(xname(otmp)));
                    /* the imbue is recorded on the hero, not in the
                       Idol's spe: that is a figurine's gender */
                    u.uevent.uimbued_idol = 1;
                    if (otmp->where == OBJ_INVENT) {
                        u.uhave.amulet = 1;
                        u.uamulet_on_planes = 0;
                        record_achievement(ACH_AMUL);
                        mkgate();
                    }
                }
                livelog_printf(LL_ACHIEVE, "imbued the Idol of Moloch");
            }
            return;
        }
        if (u.ualign.record > -99)
            u.ualign.record = -99;
        pline("An invisible choir chants, and you are bathed in darkness...");
        /*[apparently shrug/snarl can be sensed without being seen]*/
        pline("%s shrugs and retains dominion over %s,", Moloch, u_gname());
        pline("then mercilessly snuffs out your life.");
        Sprintf(svk.killer.name, "%s indifference", s_suffix(Moloch));
        svk.killer.format = KILLED_BY;
        done(DIED);
        /* life-saved (or declined to die in wizard/explore mode) */
        pline("%s snarls and tries again...", Moloch);
        fry_by_god(A_NONE, TRUE); /* wrath of Moloch */
        /* declined to die in wizard or explore mode */
        pline(cloud_of_smoke, hcolor(NH_BLACK));
        done(ESCAPED);
        /*NOTREACHED*/
    } else if (u.ualign.type != altaralign) {
        /* And the opposing team picks you up and carries you off
           on their shoulders. */
        adjalign(-99);
        record_abuse_event(-99, ABUSE_AMULET_BETRAYAL);
        pline("%s accepts your gift, and gains dominion over %s...",
              a_gname(), u_gname());
        pline("%s is enraged...", u_gname());
        pline("Fortunately, %s permits you to live...", a_gname());
        pline(cloud_of_smoke, hcolor(NH_ORANGE));
        done(ESCAPED);
        /*NOTREACHED*/
    } else {
        /* You've won the game!  Feedback-wise, it's a bit of a let down. */
        u.uevent.ascended = 1;
        adjalign(10);
        pline("An invisible choir sings, and you are bathed in radiance...");
        godvoice(altaralign, "Mortal, thou hast done well!");
        display_nhwindow(WIN_MESSAGE, FALSE);
        SetVoice((struct monst *) 0, 0, 80, voice_deity);
        verbalize(
          "In return for thy service, I grant thee the gift of Immortality!");
        You("ascend to the status of Demigod%s...",
            flags.female ? "dess" : "");
        done(ASCENDED);
        /*NOTREACHED*/
    }
    /*NOTREACHED*/
}

staticfn void
offer_negative_valued(boolean highaltar, aligntyp altaralign)
{
    if (altaralign != u.ualign.type && highaltar) {
        desecrate_altar(highaltar, altaralign);
    } else {
        gods_upset(altaralign);
    }
}

staticfn void
offer_fake_amulet(
    struct obj *otmp,
    boolean highaltar,
    aligntyp altaralign)
{
    if (!highaltar && !otmp->known) {
        offer_too_soon(altaralign);
        return;
    }
    Soundeffect(se_thunderclap, 100);
    You_hear("a nearby thunderclap.");
    if (!otmp->known) {
        You("realize you have made a %s.",
            Hallucination ? "boo-boo" : "mistake");
        otmp->known = TRUE;
        change_luck(-1);
    } else {
        /* don't you dare try to fool the gods */
        if (Deaf)
            pline("Oh, no."); /* didn't hear thunderclap */
        change_luck(-3);
        if (u.ualign.type != A_NONE) {
            adjalign(-1);
            record_abuse_event(-1, ABUSE_DECEPTION);
            u.ugangr += 3;
        }
        offer_negative_valued(highaltar, altaralign);
    }
}

/* possibly convert an altar's alignment or the hero's alignment */
staticfn void
offer_different_alignment_altar(
    struct obj *otmp,
    aligntyp altaralign)
{
    /* Is this a conversion ? */
    /* An unaligned altar in Gehennom will always elicit rejection. */
    /* Infidels will also never be accepted */
    if (ugod_is_angry() || (altaralign == A_NONE && Inhell)) {
        if (u.ualignbase[A_CURRENT] == u.ualignbase[A_ORIGINAL]
            && altaralign != A_NONE && !Role_if(PM_INFIDEL)) {
            You("have a strong feeling that %s is angry...", u_gname());
            /* an aasimar who reaches this permaconversion
               chokepoint has deliberately forsaken their faith;
               the spurned deity rebukes them at once */
            if (Race_if(PM_AASIMAR)) {
                SetVoice((struct monst *) 0, 0, 80, voice_deity);
                verbalize("Thou hast forsaken Me!");
            }
            consume_offering(otmp);
            pline("%s accepts your allegiance.", a_gname());

            uchangealign(altaralign, A_CG_CONVERT);
            /* the betrayal strips the aasimar's celestial blood,
               leaving a mere mortal human (one-way), and inflicts
               a heavy alignment penalty */
            if (Race_if(PM_AASIMAR)) {
                Your("bond with the heavens is severed.");
                aasimar_lose_celestial_blood();
                You("are but a mortal human now.");
                adjalign(-30);
                record_abuse_event(-30, ABUSE_FORSAKE_DEITY);
            }
            /* Beware, Conversion is costly */
            change_luck(-3);
            u.ublesscnt += 300;
            fracture_altar();
        } else {
            u.ugangr += 3;
            adjalign(-5);
            record_abuse_event(-5, ABUSE_SAC_REJECTED);
            pline("%s rejects your sacrifice!", a_gname());
            godvoice(altaralign, "Suffer, infidel!");
            change_luck(-5);
            (void) adjattrib(A_WIS, -2, TRUE);
            if (!Inhell)
                angrygods(u.ualign.type);
        }
    } else {
        consume_offering(otmp);
        You("sense a conflict between %s and %s.", u_gname(), a_gname());
        if (rn2(8 + u.ulevel) > 5
            /* Infidels have difficulty converting altars until their
               quest artifact carries Moloch's attention */
            && !(u.ualign.type == A_NONE
                 && !(Role_if(PM_INFIDEL) && u.uhave.questart)
                 && depth(&u.uz) < depth(&valley_level) && rn2(5))) {
            struct monst *pri;
            boolean shrine;

            You_feel("the power of %s increase.", u_gname());
            exercise(A_WIS, TRUE);
            change_luck(1);
            shrine = on_shrine();
            levl[u.ux][u.uy].altarmask = Align2amask(u.ualign.type);
            if (shrine)
                levl[u.ux][u.uy].altarmask |= AM_SHRINE;
            newsym(u.ux, u.uy); /* in case Invisible to self */
            if (!Blind)
                pline_The("altar glows %s.",
                          hcolor((u.ualign.type == A_LAWFUL) ? NH_WHITE
                                 : (u.ualign.type == A_NONE) ? NH_RED
                                   : u.ualign.type ? NH_BLACK
                                     : (const char *) "gray"));

            /* the altar's god often sends a minion after the convert:
               the higher the hero's level the more likely, and an
               altar in a temple counts as level 12 */
            if (u.ualign.record > 0
                && rnd(u.ualign.record)
                   > (3 * ALIGNLIM) / (temple_occupied(u.urooms)
                                       ? 12 : u.ulevel))
                summon_minion(altaralign, TRUE);
            /* very small chance fracturing an altar after conversion */
            if (!rn2(100))
                fracture_altar();
            /* anger priest; test handles bones files */
            if ((pri = findpriest(temple_occupied(u.urooms)))
                && !p_coaligned(pri))
                angry_priest();
        } else {
            pline("Unluckily, you feel the power of %s decrease.", u_gname());
            change_luck(-1);
            exercise(A_WIS, FALSE);
            if (rnl(u.ulevel) > 6 && u.ualign.record > 0
                && rnd(u.ualign.record) > (7 * ALIGNLIM) / 8)
                summon_minion(altaralign, TRUE);
        }
    }
}

staticfn void
sacrifice_your_race(
    struct obj *otmp,
    struct permonst *ptr, /* the victim's race, as offer_corpse() saw it */
    boolean highaltar,
    aligntyp altaralign)
{
    int pm;
    const char *kinadj;

    if (is_demon(raceptr(&gy.youmonst))) {
        You("find the idea very satisfying.");
        exercise(A_WIS, TRUE);
    } else if (u.ualign.type > A_CHAOTIC) {
        pline("You'll regret this infamous offense!");
        exercise(A_WIS, FALSE);
    }

    /* the blood, or the bloodless corpse, is named after the victim's
       own race where the kin rule reaches beyond the hero's race */
    if (Race_if(PM_DROW) && is_elf(ptr))
        kinadj = "elven";
    else if (Race_if(PM_ELF) && is_drow(ptr))
        kinadj = "dark elven";
    else if (Race_if(PM_VAMPIRE) && is_human(ptr))
        kinadj = "human";
    else
        kinadj = gu.urace.adj;

    if (highaltar
        && (altaralign != A_CHAOTIC || u.ualign.type != A_CHAOTIC)
        && (altaralign != A_NONE || u.ualign.type != A_NONE)) {
        desecrate_altar(highaltar, altaralign);
        return;
    } else if (altaralign != A_CHAOTIC && altaralign != A_NONE) {
        /* curse the lawful/neutral altar */
        if (otmp->odrained)
            pline_The("bloodless %s corpse is consumed in flames!", kinadj);
        else
            pline_The("altar is stained with %s blood.", kinadj);
        levl[u.ux][u.uy].altarmask = (u.ualign.type == A_NONE)
                                      ? AM_NONE : AM_CHAOTIC;
        newsym(u.ux, u.uy); /* in case Invisible to self */
        angry_priest();
    } else {
        struct monst *dmon;
        const char *demonless_msg;

        /* Human sacrifice on a chaotic or unaligned altar */
        /* is equivalent to demon summoning */
        if (altaralign == A_CHAOTIC && u.ualign.type != A_CHAOTIC) {
            if (otmp->odrained)
                pline_The("bloodless %s corpse and the altar vanish"
                          " in %s cloud!",
                          kinadj, an(hcolor(NH_BLACK)));
            else
                pline_The("blood floods the altar,"
                          " which vanishes in %s cloud!",
                          an(hcolor(NH_BLACK)));
            levl[u.ux][u.uy].typ = ROOM;
            levl[u.ux][u.uy].altarmask = 0;
            /* a hidden hero can no longer hide under it */
            maybe_unhide_at(u.ux, u.uy);
            newsym(u.ux, u.uy);
            angry_priest();
            demonless_msg = "cloud dissipates";
        } else {
            /* either you're chaotic or altar is Moloch's or both */
            if (otmp->odrained)
                pline_The("bloodless %s corpse is consumed in flames!",
                          kinadj);
            else
                pline_The("blood covers the altar!");
            change_luck(altaralign == u.ualign.type ? 2 : -2);
            demonless_msg = otmp->odrained ? "ashes scatter"
                                           : "blood coagulates";
        }
        if ((pm = ndemon(altaralign)) != NON_PM
            && (dmon = makemon(&mons[pm], u.ux, u.uy, MM_NOMSG))
                    != 0) {
            char dbuf[BUFSZ];

            Strcpy(dbuf, a_monnam(dmon));
            if (!strcmpi(dbuf, "it"))
                Strcpy(dbuf, "something dreadful");
            else
                dmon->mstrategy &= ~STRAT_APPEARMSG;
            You("have summoned %s!", dbuf);
            if (sgn(u.ualign.type) == sgn(mon_aligntyp(dmon))) {
                /* demons resent being summoned; one in five answers
                   the call in anger */
                if (rn2(5)) {
                    dmon->mpeaceful = TRUE;
                } else {
                    dmon->mpeaceful = FALSE;
                    if (!Deaf) {
                        SetVoice(dmon, 0, 80, 0);
                        verbalize("Who dares summon me?");
                    }
                }
                set_malign(dmon);
                newsym(dmon->mx, dmon->my); /* show the right glyph */
            }
            You("are terrified, and unable to move.");
            nomul(-3);
            gm.multi_reason = "being terrified of a demon";
            gn.nomovemsg = 0;
        } else
            pline_The("%s.", demonless_msg);
    }

    if (u.ualign.type > A_CHAOTIC) {
        You_feel("guilty.");
        adjalign(-5);
        record_abuse_event(-5, ABUSE_SAC_SAME_RACE);
        u.ugangr += 3;
        (void) adjattrib(A_WIS, -1, TRUE);
        if (!mitre_inhell())
            angrygods(u.ualign.type);
        change_luck(-5);
    } else
        adjalign(5);
    if (carried(otmp))
        useup(otmp);
    else
        useupf(otmp, 1L);

    /* create Dirge from player's longsword here if possible */
    if (u.ualign.type == A_CHAOTIC && Role_if(PM_KNIGHT)
        && !u.ugangr && u.ualign.record > 0
        && levl[u.ux][u.uy].frac_altar == 0
        && uwep && (uwep->otyp == LONG_SWORD
                    || uwep->otyp == ELVEN_LONG_SWORD
                    || uwep->otyp == ORCISH_LONG_SWORD
                    || uwep->otyp == DARK_ELVEN_LONG_SWORD)
        && !uwep->oartifact
        && !(uarmh && uarmh->otyp == HELM_OF_OPPOSITE_ALIGNMENT)
        && !exist_artifact(LONG_SWORD, artiname(ART_DIRGE))) {
        Your("sword melts in your hand and transforms into something new!");
        strip_oprops(uwep);
        uwep->otyp = LONG_SWORD;
        uwep = oname(uwep, artiname(ART_DIRGE), ONAME_GIFT | ONAME_KNOW_ARTI);
        discover_artifact(ART_DIRGE);
        bless(uwep);
        if (uwep->spe < 0)
            uwep->spe = 0;
        uwep->oeroded = uwep->oeroded2 = 0;
        (void) maybe_erodeproof(uwep, 1);
        exercise(A_WIS, TRUE);
        u.uconduct.artitouch++;
        /* sacrifice to obtain an artifact 'uses up'
           the altar */
        fracture_altar();
        livelog_printf(LL_DIVINEGIFT | LL_ARTIFACT,
                       "had Dirge gifted to %s by the grace of %s",
                       uhim(), align_gname(u.ualign.type));
        update_inventory();
    }
}

/* master's SporkHack-derived regular (non-artifact) sacrifice gift: a
   blessed, enchanted, erosion-proofed plain weapon, piece of armor or
   spellbook suited to the hero's role and race. Returns TRUE if a
   gift was bestowed */
staticfn boolean
bestow_regular_gift(aligntyp altaralign, int enchantment)
{
    struct obj *otmp;
    int typ, ncount = 0, iter = 0;
    boolean force_weapon = FALSE;
    boolean force_nonweapon = FALSE;
    boolean primary_casters, primary_casters_druid,
            primary_casters_priest, primary_casters_wizard,
            any_primary_caster;

    /* Primary casting roles */
    primary_casters = (Role_if(PM_HEALER) || Role_if(PM_INFIDEL));
    primary_casters_druid = Role_if(PM_DRUID);
    primary_casters_priest = Role_if(PM_CLERIC);
    primary_casters_wizard = Role_if(PM_WIZARD);
    any_primary_caster = (primary_casters || primary_casters_druid
                          || primary_casters_priest
                          || primary_casters_wizard);

    /* streak-breaking: if last 2 regular gifts were
       the same category, force the other category */
    {
        int pidx1 = (u.ugift_hist_idx - 1 + MAX_GIFT_HISTORY)
                    % MAX_GIFT_HISTORY;
        int pidx2 = (u.ugift_hist_idx - 2 + MAX_GIFT_HISTORY)
                    % MAX_GIFT_HISTORY;
        short g1 = u.ugift_history[pidx1];
        short g2 = u.ugift_history[pidx2];

        if (g1 != STRANGE_OBJECT && g2 != STRANGE_OBJECT) {
            boolean g1w = (objects[g1].oc_class == WEAPON_CLASS);
            boolean g2w = (objects[g2].oc_class == WEAPON_CLASS);

            if (g1w && g2w)
                force_nonweapon = TRUE;
            else if (!g1w && !g2w)
                force_weapon = TRUE;
        }
    }

    if (force_weapon
        || (!force_nonweapon && rn2(100) >= 50)) { /* Making a weapon */
        do {
            iter++;
            /* Don't give unicorn horns or anything the player's
               restricted in. Lets also try to dish out suitable
               gear based on the player's role */
            if (primary_casters) {
                typ = (rn2(100) >= 50) ? rnd_class(DAGGER, ATHAME)
                                       : rnd_class(MACE, FLAIL);
            } else if (primary_casters_priest) {
                typ = rnd_class(MACE, FLAIL);
            } else if (primary_casters_druid) {
                typ = (rn2(100) >= 60)
                        ? rnd_class(MACE, FLAIL)
                        : !rn2(6) ? rnd_class(DAGGER, ATHAME)
                                  : rn2(3) ? SCIMITAR : SABER;
            } else if (Role_if(PM_MONK)) {
                if (!u.uconduct.weaphit)
                    typ = SHURIKEN;
                else
                    typ = (rn2(100) >= 25)
                            ? rnd_class(QUARTERSTAFF, STAFF_OF_EVOCATION)
                            : BROADSWORD;
            } else if (primary_casters_wizard) {
                if (!u.uconduct.weaphit) {
                    /* Making a spellbook; Druid/evocation spells
                       purposely omitted */
                    bestow_spellbook_gift(SPE_ORB_OF_FROST, TRUE);
                    return TRUE;
                } else {
                    typ = (rn2(100) >= 50)
                            ? rnd_class(QUARTERSTAFF, STAFF_OF_EVOCATION)
                            : rnd_class(DAGGER, ATHAME);
                }
            } else { /* remaining roles */
                typ = rnd_class(SPEAR, KATANA);
            }

            /* apply starting inventory subs - so we'll get racial
               gear if possible */
            typ = racial_inv_substitution(gu.urace.mnum, (short) typ);

            /* The issue here is it blocks elves from getting
               basically anything, since most (non-elven) weapons are
               base mat iron... if we have the WRONG race, then let's
               not do that */
            otmp = mksobj(typ, FALSE, FALSE);
            if (is_elven_obj(otmp) && !Race_if(PM_ELF))
                typ = 0;
            else if (is_drow_obj(otmp) && !Race_if(PM_DROW))
                typ = 0;
            else if (is_orcish_obj(otmp) && !Race_if(PM_ORC))
                typ = 0;

            obfree(otmp, (struct obj *) 0);
            otmp = (struct obj *) 0;

            if (typ && !P_RESTRICTED(objects[typ].oc_skill)) {
                /* prefer novel gifts, but accept duplicates after
                   many tries; ncount tracks valid (non-restricted)
                   weapon attempts only */
                ncount++;
                if (!gift_recently_given((short) typ) || ncount > 200)
                    break;
            }
            /* iter provides a safety limit in case all weapons are
               rejected by racial checks or skill restrictions */
        } while (ncount < 1000 && iter < 10000);
    } else if (any_primary_caster && !Race_if(PM_DRAUGR) && !rn2(3)) {
        /* Making a spellbook */
        bestow_spellbook_gift(primary_casters_druid ? SPE_SUMMON_ELEMENTAL
                                                    : SPE_ORB_OF_FROST,
                              TRUE);
        return TRUE;
    } else { /* Making armor */
        iter = 0; /* reset safety counter for armor loop */
        do {
            iter++;
            /* even chance for each slot
               giants and tortles are evenly distributed among armor
               they can wear. monks and centaurs end up more likely
               to receive certain kinds, but them's the breaks */
            switch (Race_if(PM_GIANT) ? rn1(4, 2)
                                      : Race_if(PM_TORTLE) ? rn1(3, 3)
                                                           : rn2(6)) {
            case 0:
                /* body armor (inc. shirts) */
                if (any_primary_caster) {
                    typ = (rn2(100) >= 50)
                            ? rnd_class(ARMOR, JACKET)
                            : (rn2(100) >= 16)
                                ? STUDDED_ARMOR
                                : CRYSTAL_PLATE_MAIL;
                } else {
                    typ = rnd_class(PLATE_MAIL, T_SHIRT);
                }
                if (!Role_if(PM_MONK)
                    || (typ == T_SHIRT || typ == HAWAIIAN_SHIRT)) {
                    break; /* monks only can have shirts */
                } /* monks have (almost) double chance for cloaks */
                FALLTHROUGH;
                /* FALLTHRU */
            case 1:
                /* cloak */
                typ = rnd_class(MUMMY_WRAPPING, CLOAK_OF_DISPLACEMENT);
                break;
            case 2:
                /* boots */
                if (any_primary_caster) {
                    typ = (rn2(100) >= 66)
                            ? LOW_BOOTS
                            : rnd_class(HIGH_BOOTS, LEVITATION_BOOTS);
                } else {
                    typ = rnd_class(LOW_BOOTS, LEVITATION_BOOTS);
                }
                if (!Race_if(PM_CENTAUR)) {
                    break;
                } /* centaurs have double chances to get a shield */
                FALLTHROUGH;
                /* FALLTHRU */
            case 3:
                /* shield */
                if (primary_casters || primary_casters_priest
                    || primary_casters_wizard) {
                    if (Race_if(PM_DROW)) {
                        typ = (rn2(100) >= 12)
                                ? DARK_ELVEN_BRACERS
                                : (rn2(100) >= 50)
                                    ? SHIELD_OF_REFLECTION
                                    : SHIELD_OF_MOBILITY;
                    } else {
                        typ = (rn2(100) >= 12)
                                ? SMALL_SHIELD
                                : rnd_class(SHIELD_OF_REFLECTION,
                                            SHIELD_OF_MOBILITY);
                    }
                } else if (primary_casters_druid) {
                    typ = (rn2(100) >= 34)
                            ? BRACERS
                            : SMALL_SHIELD;
                } else {
                    if (Race_if(PM_DROW))
                        typ = rnd_class(SMALL_SHIELD,
                                        SHIELD_OF_REFLECTION);
                    else
                        typ = rnd_class(SMALL_SHIELD,
                                        SHIELD_OF_MOBILITY);
                }
                if (!Role_if(PM_MONK)) {
                    break;
                } /* monks have double chances to get gloves */
                FALLTHROUGH;
                /* FALLTHRU */
            case 4:
                /* gloves */
                if (any_primary_caster) {
                    typ = (rn2(100) >= 33)
                            ? GLOVES
                            : rnd_class(GAUNTLETS_OF_POWER,
                                        GAUNTLETS_OF_DEXTERITY);
                } else {
                    typ = rnd_class(GLOVES, GAUNTLETS_OF_DEXTERITY);
                }
                break;
            case 5:
                /* helm */
                if (any_primary_caster) {
                    if (Role_if(PM_WIZARD)) {
                        typ = (rn2(100) >= 50)
                                ? rnd_class(CORNUTHAUM, DARK_ELVEN_HELM)
                                : rnd_class(HELM_OF_BRILLIANCE,
                                            HELM_OF_TELEKINESIS);
                        if (typ == HELMET)
                            typ = CORNUTHAUM;
                    } else {
                        typ = (rn2(100) >= 50)
                                ? rnd_class(FEDORA, ELVEN_HELM)
                                : rnd_class(HELM_OF_BRILLIANCE,
                                            HELM_OF_TELEKINESIS);
                        if (typ == HELMET)
                            typ = TOQUE;
                    }
                } else {
                    typ = rnd_class(ELVEN_HELM, HELM_OF_TELEKINESIS);
                }
                break;
            default:
                typ = HAWAIIAN_SHIRT; /* Ace Ventura approved. Alrighty
                                         then */
                break;
            }

            /* Same as weapons, apply racial gear substitutions */
            typ = racial_inv_substitution(gu.urace.mnum, (short) typ);

            /* if we have the WRONG object, then let's not do that */
            otmp = mksobj(typ, FALSE, FALSE);
            if (is_elven_armor(otmp) && !Race_if(PM_ELF))
                typ = 0;
            else if (is_drow_armor(otmp) && !Race_if(PM_DROW))
                typ = 0;
            else if (is_orcish_armor(otmp) && !Race_if(PM_ORC))
                typ = 0;
            else if (is_dwarvish_armor(otmp) && !Race_if(PM_DWARF))
                typ = 0;
            else if (otmp->otyp == LARGE_SPLINT_MAIL && !Race_if(PM_GIANT)
                     && !Role_if(PM_SAMURAI))
                typ = 0;
            else if (otmp->otyp == HELM_OF_OPPOSITE_ALIGNMENT)
                typ = 0;

            obfree(otmp, (struct obj *) 0);
            otmp = (struct obj *) 0;

            /* prefer novel gifts, but accept duplicates after many
               tries; ncount tracks valid (non-restricted) armor
               attempts only */
            if (typ) {
                ncount++;
                if (gift_recently_given((short) typ) && ncount <= 200)
                    typ = 0;
            }
            /* iter provides a safety limit in case all armor is
               rejected by racial checks */
        } while (ncount < 1000 && !typ && iter < 10000);
    }

    if (typ) {
        ncount = 0;
        otmp = mksobj(typ, FALSE, FALSE);
        while ((((Race_if(PM_ELF) || Race_if(PM_DROW))
                 && otmp->material == IRON)
                || (Race_if(PM_ORC) && otmp->material == MITHRIL)
                || (Race_if(PM_ILLITHID) && is_helmet(otmp)
                    && is_heavy_metallic(otmp))
                || (Role_if(PM_INFIDEL) && otmp->material == SILVER)
                || (Race_if(PM_VAMPIRE) && otmp->material == SILVER)
                || (Role_if(PM_DRUID) && is_metallic(otmp)
                    && (is_helmet(otmp) || is_shield(otmp)
                        || is_bracer(otmp) || is_boots(otmp)
                        || is_gloves(otmp) || is_suit(otmp))))
               && ncount++ < 500) {
            obfree(otmp, (struct obj *) 0);
            otmp = mksobj(typ, FALSE, FALSE);
        }

        if (otmp) {
            if (otmp->otyp == SHURIKEN)
                otmp->quan = (long) rn1(7, 14); /* 14-20 count */
            if (!rn2((u.ualign.abuse == 0) ? 4 : 8)
                && !objects[otmp->otyp].oc_magic)
                otmp = create_oprop(otmp, FALSE);
            if (altaralign == A_NONE) {
                curse(otmp);
            } else {
                if (u.ualign.abuse < 30)
                    bless(otmp);
                else
                    otmp->blessed = otmp->cursed = 0;
            }
            otmp->spe = enchantment;
            if (u.ualign.abuse < 30)
                maybe_erodeproof(otmp, 1);
            otmp->oeroded = otmp->oeroded2 = 0;
            if (!rn2((u.ualign.abuse == 0) ? 4 : 8)
                && !objects[otmp->otyp].oc_magic
                && (is_metallic(otmp) || is_crystal(otmp)))
                otmp->forged_qual = rn2(4) ? FQ_SUPERIOR
                                           : FQ_EXCEPTIONAL;
            if (altaralign > A_CHAOTIC
                && otmp->oclass == WEAPON_CLASS) {
                /* lawful or neutral altar */
                otmp->opoisoned = otmp->otainted = 0;
                if (otmp->oprops & ITEM_VENOM) {
                    otmp->oprops = 0L;
                    if (rn2(2))
                        otmp->oprops |= ITEM_FIRE;
                    else
                        otmp->oprops |= ITEM_FROST;
                }
            }
            otmp->owt = weight(otmp);
            at_your_feet(otmp->quan > 1L ? "Some objects"
                                         : "An object");
            place_object(otmp, u.ux, u.uy);
            stackobj(otmp);
            newsym(u.ux, u.uy);
            if (altaralign == A_NONE)
                godvoice(u.ualign.type, "Use this gift ominously!");
            else
                godvoice(u.ualign.type, "Use this gift valorously!");
            if (is_magic(otmp))
                u.ugifts++;
            u.ublesscnt = rnz(300 + (50 * u.ugifts));
            exercise(A_WIS, TRUE);
            if (!Hallucination && !Blind) {
                otmp->dknown = 1;
                makeknown(otmp->otyp);
            }
            livelog_printf(LL_DIVINEGIFT | LL_ARTIFACT,
                           "had %s entrusted to %s by %s",
                           doname(otmp), uhim(), u_gname());
            record_gift((short) otmp->otyp);
            return TRUE;
        }
    }
    return FALSE;
}

staticfn int
bestow_artifact(uchar max_giftvalue, aligntyp altaralign,
                int arti_gift_odds, int enchantment)
{
    boolean do_bestow;

    /* you were already in pretty good standing */
    /* The player can gain an artifact */
    /* The chance goes down as the number of gifts and artifact
       wishes goes up */
    if (wizard)
        do_bestow = y_n("Gift an artifact?") == 'y';
    else
        do_bestow = !rn2(arti_gift_odds);

    if (do_bestow) {
        struct obj *otmp;
        /* mk_artifact() with NULL obj and a_align() arg can return NULL;
           spe is set from the alignment-abuse ladder below, so skip the
           adjust_spe pass */
        otmp = mk_artifact((struct obj *) 0, a_align(u.ux, u.uy),
                           max_giftvalue, FALSE);
        if (otmp) {
            char buf[BUFSZ];

            artifact_origin(otmp, ONAME_GIFT | ONAME_KNOW_ARTI);
            if (altaralign == A_NONE) {
                curse(otmp);
            } else {
                if (u.ualign.abuse < 30)
                    bless(otmp);
                else
                    otmp->blessed = otmp->cursed = 0;
            }
            otmp->spe = enchantment;
            if (u.ualign.abuse < 30)
                maybe_erodeproof(otmp, 1);
            otmp->forged_qual = FQ_NORMAL;
            if (altaralign > A_CHAOTIC) /* lawful or neutral altar */
                otmp->opoisoned = otmp->otainted = 0;
            Strcpy(buf, (Hallucination ? "a doodad"
                            : Blind ? "an object"
                            : ansimpleoname(otmp)));
            if (!Blind)
                Sprintf(eos(buf), " named %s",
                        bare_artifactname(otmp));
            at_your_feet(upstart(buf));
            dropy(otmp);
            godvoice(u.ualign.type, "Use my gift wisely!");
            u.ugifts++;
            u.ublesscnt = rnz(300 + (50 * u.ugifts));
            exercise(A_WIS, TRUE);
            /* altar has now been 'used up', sacrificing for
               artifact gifts cannot happen from this specific
               altar anymore.

               TODO: figure a way to exempt a roles' guaranteed
               sacrifice gift */
            fracture_altar();
            livelog_printf (LL_DIVINEGIFT | LL_ARTIFACT,
                            "was bestowed with %s by %s",
                            artiname(otmp->oartifact),
                            align_gname(u.ualign.type));
            /* make sure we can use this weapon */
            unrestrict_weapon_skill(weapon_type(otmp));
            if (!Hallucination && !Blind) {
                observe_object(otmp);
                makeknown(otmp->otyp);
                discover_artifact(otmp->oartifact);
            }
            return TRUE;
        }
    }
    return FALSE;
}

staticfn int
sacrifice_value(struct obj *otmp)
{
    int value = 0;

    if (otmp->corpsenm == PM_ACID_BLOB
        || (svm.moves <= peek_at_iced_corpse_age(otmp) + 50)) {
        value = safe_mons(otmp->corpsenm).difficulty + 1;
        if (otmp->oeaten)
            value = eaten_stat(value, otmp);
    }
    return value;
}

/* the #offer command - sacrifice something to the gods */
int
dosacrifice(void)
{
    struct obj *otmp;
    boolean highaltar;
    aligntyp altaralign = a_align(u.ux, u.uy);

    if (!on_altar() || u.uswallow) {
        You("are not %s an altar.",
            (Levitation || Flying) ? "over" : "on");
        return ECMD_FAIL;
    } else if (Confusion || Stunned) {
        You("are too impaired to perform the rite.");
        return ECMD_FAIL;
    } else if (Hidinshell) {
        You_cant("offer a sacrifice while hiding in your shell.");
        return ECMD_FAIL;
    }
    highaltar = (levl[u.ux][u.uy].altarmask & AM_SANCTUM);

    otmp = floorfood("sacrifice", 1);
    if (!otmp)
        return ECMD_OK;

    if (otmp->otyp == AMULET_OF_YENDOR) {
        if (!highaltar) {
            offer_too_soon(altaralign);
        } else {
            /* ends the game, except for an Infidel imbuing the Idol
               of Moloch or a hero caught wearing a helm of opposite
               alignment */
            offer_real_amulet(otmp, altaralign);
        }
        return ECMD_TIME;
    } /* real Amulet */

    if (otmp->otyp == FAKE_AMULET_OF_YENDOR) {
        offer_fake_amulet(otmp, highaltar, altaralign);
        return ECMD_TIME;
    } /* fake Amulet */

    if (is_art(otmp, ART_EYE_OF_VECNA)) {
        offer_vecna_eye(otmp, highaltar, altaralign);
        return ECMD_TIME;
    }

    if (otmp->otyp == CORPSE) {
        offer_corpse(otmp, highaltar, altaralign);
        return ECMD_TIME;
    }

    pline1(nothing_happens);
    return ECMD_TIME;
}

staticfn int
eval_offering(struct obj *otmp, aligntyp altaralign)
{
    struct permonst *ptr;
    int value;

    value = sacrifice_value(otmp);

    if (!value)
        return 0;

    /* prefer the ancestral race for race/alignment checks */
    if (has_omonst(otmp) && has_erac(OMONST(otmp))
        && ismnum(ERAC(OMONST(otmp))->rmnum))
        ptr = &mons[ERAC(OMONST(otmp))->rmnum];
    else
        ptr = &safe_mons(otmp->corpsenm);

    if (is_undead(ptr)) { /* Not demons--no demon corpses */
        /* most undead that leave a corpse yield 'human' (or other race)
           corpse so won't get here; the exception is wraith; lawful
           and neutral heroes get the bonus for any undead; give it
           for wraith to chaotic and unaligned heroes too because they
           are sacrificing something valuable (unless hero refuses to
           eat such things) */
        if (u.ualign.type > A_CHAOTIC
            /* reaching this side of the 'or' means hero is chaotic
               or unaligned */
            || (ptr == &mons[PM_WRAITH] && u.uconduct.unvegetarian))
            value += 1;
    } else if (is_unicorn(ptr)) {
        int unicalign = sgn(ptr->maligntyp);

        if (unicalign == altaralign) {
            /* When same as altar, always a very bad action.
             */
            pline("Such an action is an insult to %s!",
                  (unicalign == A_CHAOTIC) ? "chaos"
                     : unicalign ? "law" : "balance");
            (void) adjattrib(A_WIS, -1, TRUE);
            return -1;
        } else if (u.ualign.type == altaralign) {
            /* When different from altar, and altar is same as yours,
             * it's a very good action.
             */
            if (u.ualign.record < ALIGNLIM)
                You_feel("appropriately %s.", align_str(u.ualign.type));
            else
                You_feel("you are thoroughly on the right path.");
            adjalign(5);
            value += 3;
        } else if (unicalign == u.ualign.type) {
            /* When sacrificing unicorn of your alignment to altar not of
             * your alignment, your god gets angry and it's a conversion.
             */
            u.ualign.record = -1;
            value = 1;
        } else {
            /* Otherwise, unicorn's alignment is different from yours
             * and different from the altar's.  It's an ordinary (well,
             * with a bonus) sacrifice on a cross-aligned altar.
             */
            value += 3;
        }
    }
    /* an offering made with Secespita in hand is worth half again as
       much; the integer half leaves a conversion's token 1 at 1 */
    if (value > 0 && wielding_artifact(ART_SECESPITA))
        value += value / 2;
    return value;
}

staticfn void
offer_corpse(struct obj *otmp, boolean highaltar, aligntyp altaralign)
{
    int value;
    struct permonst *ptr;
    struct monst *mtmp;

    /*
     * Was based on nutritional value and aging behavior (< 50 moves).
     * Sacrificing a food ration got you max luck instantly, making the
     * gods as easy to please as an angry dog!
     *
     * Now only accepts corpses, based on the game's evaluation of their
     * toughness.  Human and pet sacrifice, as well as sacrificing unicorns
     * of your alignment, is strongly discouraged.
     */
#define MAXVALUE 24 /* Highest corpse value (besides Wiz) */

    /* the ancestral race and the corpse's own type can both be invalid
       only through save corruption; say so and stop, rather than let
       the lookups below treat the corpse as a human's */
    if (!(has_omonst(otmp) && has_erac(OMONST(otmp))
          && ismnum(ERAC(OMONST(otmp))->rmnum))
        && !ismnum(otmp->corpsenm)) {
        impossible("offer_corpse: corpse with invalid corpsenm/erac");
        pline1(nothing_happens);
        return;
    }

    /* KMH, conduct */
    if (!u.uconduct.gnostic++)
        livelog_printf(LL_CONDUCT, "rejected atheism"
                                   " by offering %s on an altar of %s",
                       corpse_xname(otmp, (const char *) 0, CXN_ARTICLE),
                       a_gname());

    /* you're handling this corpse, even if it was killed upon the altar
     */
    feel_cockatrice(otmp, TRUE);
    if (rider_corpse_revival(otmp, FALSE))
        return;

    /* prefer the ancestral race for race/alignment checks */
    if (has_omonst(otmp) && has_erac(OMONST(otmp))
        && ismnum(ERAC(OMONST(otmp))->rmnum))
        ptr = &mons[ERAC(OMONST(otmp))->rmnum];
    else
        ptr = &safe_mons(otmp->corpsenm);

    /* even cross-aligned sacrifices will count, as long as they're
       ultimately to Moloch; run this before the same-race dispatch
       so own-race offerings extend the deadline too */
    if (u.ualign.type == A_NONE
        && !(ugod_is_angry() && !your_race(ptr)
             && u.ualign.type != altaralign)) {
        int mval = sacrifice_value(otmp);

        /* a corpse of the hero's own race counts however old it is */
        if (!mval && your_race(ptr)) {
            mval = safe_mons(otmp->corpsenm).difficulty + 1;
            if (otmp->oeaten)
                mval = eaten_stat(mval, otmp);
        }
        if (mval > 0) {
            long new_timeout;

            /* a wraith given up by a hero who would have eaten it is
               worth more, as eval_offering() reckons it */
            if (ptr == &mons[PM_WRAITH] && u.uconduct.unvegetarian)
                mval += 1;
            if (is_unicorn(ptr))
                mval += 3;
            if (wielding_artifact(ART_SECESPITA))
                mval += mval / 2;
            new_timeout = svm.moves + (long) mval * 500L;
            if (svc.context.next_moloch_offering < new_timeout)
                svc.context.next_moloch_offering = new_timeout;
        }
    }

    /* same race or former pet results apply even if the corpse is
       too old (value==0) */
    if (your_race(ptr)
        /* elves and drow are close enough kin to count */
        || (Race_if(PM_ELF) && is_drow(ptr))
        || (Race_if(PM_DROW) && is_elf(ptr))
        /* vampires were human once, and still look the part */
        || (Race_if(PM_VAMPIRE) && is_human(ptr))
        /* draugr consider all zombies to be their kin */
        || (Race_if(PM_DRAUGR) && otmp->zombie_corpse)) {
        sacrifice_your_race(otmp, ptr, highaltar, altaralign);
        return;
    }
    if (has_omonst(otmp)
               && (mtmp = get_mtraits(otmp, FALSE)) != 0
               && mtmp->mtame
               /* Moloch is OK with sacrificing pets,
                  but make sure we're offering to him */
               && (u.ualign.type != A_NONE
                   || (ugod_is_angry() && !your_race(ptr)
                       && u.ualign.type != altaralign))) {
            /* mtmp is a temporary pointer to a tame monster's attributes,
             * not a real monster */
        pline("So this is how you repay loyalty?");
        adjalign(-3);
        /* mtmp here is only a copy of the pet's attributes, so
           take the species from the corpse itself */
        record_abuse_event_dtl(-3, ABUSE_SAC_PET,
                               (otmp->corpsenm >= LOW_PM)
                                   ? otmp->corpsenm + 1 : 0, 0);
        HAggravate_monster |= FROMOUTSIDE;
        offer_negative_valued(highaltar, altaralign);
        return;
    }

    value = eval_offering(otmp, altaralign);
    resolve_offering(otmp, value, highaltar, altaralign);
}

/* the shared half of an offering that follows valuation: the rejection
   cases, then the brownie-point ladder. reached from offer_corpse() and
   from the Eye of Vecna, which is no corpse but carries a fixed value */
staticfn void
resolve_offering(struct obj *otmp, int value, boolean highaltar,
                 aligntyp altaralign)
{
    if (value == 0) {
        /* too old; don't give undead or unicorn bonus or penalty */
        pline1(nothing_happens);
        return;
    }
    if (value < 0) {
        offer_negative_valued(highaltar, altaralign);
        return;
    }

    if (altaralign != u.ualign.type && highaltar) {
        desecrate_altar(highaltar, altaralign);
        return;
    }
    if (u.ualign.type != altaralign) {
        /* Sacrificing at an altar of a different alignment */
        offer_different_alignment_altar(otmp, altaralign);
        return;
    }
    consume_offering(otmp);
    /* OK, you get brownie points. */
    if (u.ugangr) {
        int saved_anger = u.ugangr;
        u.ugangr -= ((value * (u.ualign.type == A_NONE ? 3
                               : u.ualign.type == A_CHAOTIC ? 4 : 6))
                     / (MAXVALUE * 2));
        if (u.ugangr < 0)
            u.ugangr = 0;
        if (u.ugangr != saved_anger) {
            if (u.ugangr) {
                pline("%s seems %s.", u_gname(),
                      Hallucination ? "groovy" : "slightly mollified");

                if ((int) u.uluck < 0)
                    change_luck(1);
            } else {
                pline("%s seems %s.", u_gname(),
                      Hallucination ? "cosmic (not a new fact)"
                                    : "mollified");

                if ((int) u.uluck < 0)
                    u.uluck = 0;
            }
        } else { /* not satisfied yet */
            if (Hallucination)
                pline_The("gods seem tall.");
            else
                You("have a feeling of inadequacy.");
        }
    } else if (ugod_is_angry()) {
        if (value > MAXVALUE)
            value = MAXVALUE;
        if (value > -u.ualign.record)
            value = -u.ualign.record;
        adjalign(value);
        You_feel("partially absolved.");
    } else if (u.ublesscnt > 0) {
        int saved_cnt = u.ublesscnt;
        u.ublesscnt -= ((value * (u.ualign.type <= A_CHAOTIC ? 500 : 300))
                        / MAXVALUE);
        if (u.ublesscnt < 0)
            u.ublesscnt = 0;
        if (u.ublesscnt != saved_cnt) {
            if (u.ublesscnt) {
                if (Hallucination)
                    You("realize that the gods are not like you and I.");
                else
                    You("have a hopeful feeling.");
                if ((int) u.uluck < 0)
                    change_luck(1);
            } else {
                if (Hallucination)
                    pline("Overall, there is a smell of fried onions.");
                else
                    You("have a feeling of reconciliation.");
                if ((int) u.uluck < 0)
                    u.uluck = 0;
            }
        }
    } else {
        int orig_luck, luck_increase;
        int nchance = u.ulevel + 12;
        /* having never abused your alignment slightly increases
           the odds of receiving a gift from your deity.
           the more artifacts the player wishes for, the lower
           the chances of receiving an artifact gift via sacrifice */
        int reg_gift_odds  = ((u.ualign.abuse == 0) ? 5 : 6)
                             + (2 * u.ugifts);
        int arti_gift_odds = ((u.ualign.abuse == 0) ? 6 : 10)
                             + (2 * u.ugifts)
                             + (2 * u.uconduct.wisharti);
        /* how much alignment has been abused can determine the
           amount of enchantment on gifted weapons and armor */
        int enchantment =
            ((u.ualign.abuse == 0) ? (rn2(3) + 3)          /* +3 to +5 */
             : (u.ualign.abuse < 5) ? (rn2(2) + 2)         /* +2 to +3 */
               : (u.ualign.abuse < 15) ? (rn2(2) + 1)      /* +1 to +2 */
                 : (u.ualign.abuse < 30) ? 0               /* +0 to +0 */
                   : (u.ualign.abuse < 50) ? (rn2(2) - 1)  /* +0 to -1 */
                     : (rn2(3) - 3));                      /* -1 to -3 */

        /* you were already in pretty good standing
         *
         * The player can gain an artifact;
         * The chance goes down as the number of wishes for an artifact
         * goes up.
         *
         * From SporkHack (heavily modified):
         * The player can also get handed just a plain old hunk of
         * weaponry or piece of armor, but it will be blessed, +3 to +5,
         * fire/rustproof, and if it's a weapon, it'll be in one of the
         * player's available skill slots. The lower level you are, the
         * more likely it is that you'll get a hunk of ordinary 'junk'
         * rather than an artifact.
         *
         * Note that no artifact is guaranteed; it's still subject to the
         * chances of generating one of those in the first place. These
         * are just the chances that an artifact will even be considered
         * as a gift.
         *
         * If your role has a guaranteed first sacrifice gift, you will
         * not receive a non-artifact item as a gift until you've gotten
         * your guaranteed artifact. You must be experience level 4 or
         * greater to receive an artifact gift (guaranteed or not).
         *
         * [revamped as of version 0.9.0]
         * level  4: 20% chance level  6: 30% chance level  8: 40% chance
         * level 11: 50% chance level 13: 60% chance level 15: 70% chance
         * level 17: 80% chance level 18: 90% chance
         * level 20 or greater: 100% chance
         */
        if ((!awaiting_guaranteed_gift() || u.ulevel <= 3)
            && (rn2(10) >= (int) ((nchance * nchance) / 100)
                || levl[u.ux][u.uy].frac_altar == 1)) {
            if (u.uluck >= 0 && !rn2(reg_gift_odds)
                && bestow_regular_gift(altaralign, enchantment))
                return;
        } else if (u.ulevel >= 4 && u.uluck >= 0
                   && levl[u.ux][u.uy].frac_altar == 0
                   && bestow_artifact(value, altaralign, arti_gift_odds,
                                      enchantment))
            return;

        orig_luck = u.uluck;
        luck_increase = (value * LUCKMAX) / (MAXVALUE * 2);

        /* sacrificing can't increase non-bonus Luck to above the value of the
           sacrifice; this prevents players immediately maxing their Luck as
           soon as they find an altar and a few rations via sacrificing lots
           of low-valued corpses, which can unbalance the early game */
        if (orig_luck > value)
            luck_increase = 0;
        else if (orig_luck + luck_increase > value)
            luck_increase = value - orig_luck;

        change_luck(luck_increase);
        if ((int) u.uluck < 0)
            u.uluck = 0;
        if (u.uluck != orig_luck) {
            if (Blind)
                You("think %s brushed your %s.", something,
                    body_part(FOOT));
            else
                You(Hallucination
                ? "see crabgrass at your %s.  A funny thing in a dungeon."
                        : "glimpse a four-leaf clover at your %s.",
                    makeplural(body_part(FOOT)));
        }
    }
}

/* sacrificing the Eye of Vecna is a special case - it is no corpse, but
   the gods prize the destruction of an unholy relic above any of them */
staticfn void
offer_vecna_eye(struct obj *otmp, boolean highaltar, aligntyp altaralign)
{
    You("offer this evil abomination to %s...", a_gname());
    /* KMH, conduct */
    if (!u.uconduct.gnostic++)
        livelog_printf(LL_CONDUCT, "rejected atheism"
                                   " by offering %s on an altar of %s",
                       The(xname(otmp)), a_gname());

    resolve_offering(otmp, MAXVALUE, highaltar, altaralign);
}

/* determine prayer results in advance; also used for enlightenment */
boolean
can_pray(boolean praying) /* false means no messages should be given */
{
    int alignment;

    gp.p_aligntyp = on_altar() ? a_align(u.ux, u.uy) : u.ualign.type;
    gp.p_trouble = in_trouble();

    if (is_demon(raceptr(&gy.youmonst)) /* ok if chaotic or none (Moloch) */
        && gp.p_aligntyp > A_CHAOTIC) {
        if (praying)
            pline_The("very idea of praying to a %s god is repugnant to you.",
                      gp.p_aligntyp ? "lawful" : "neutral");
        return FALSE;
    }

    if (praying)
        You("begin praying to %s.", align_gname(gp.p_aligntyp));

    if (u.ualign.type && u.ualign.type == -gp.p_aligntyp)
        alignment = -u.ualign.record; /* Opposite alignment altar */
    else if (u.ualign.type != gp.p_aligntyp)
        alignment = u.ualign.record / 2; /* Different alignment altar */
    else
        alignment = u.ualign.record;

    if ((gp.p_trouble > 0) ? (u.ublesscnt > 200)        /* big trouble */
             : (gp.p_trouble < 0) ? (u.ublesscnt > 100) /* minor difficulty */
               : (u.ublesscnt > 0))                     /* not in trouble */
        gp.p_type = 0;                     /* too soon... */
    else if ((int) Luck < 0 || u.ugangr || alignment < 0)
        gp.p_type = 1; /* too naughty... */
    else /* alignment >= 0 */ {
        if (on_altar() && u.ualign.type != gp.p_aligntyp)
            gp.p_type = 2;
        else
            gp.p_type = 3;
    }

    if (is_undead(gy.youmonst.data) && !mitre_inhell()
        && (gp.p_aligntyp == A_LAWFUL
            || (gp.p_aligntyp == A_NEUTRAL && !rn2(10))))
        gp.p_type = -1;
    /* Note:  when !praying, the random factor for neutrals makes the
       return value a non-deterministic approximation for enlightenment.
       This case should be uncommon enough to live with... */

    /* Moloch mostly listens near his own domain; the imbued
       quest artifact of his emissary carries his attention */
    if (gp.p_aligntyp == A_NONE && !on_altar()
        && depth(&u.uz) < depth(&valley_level)
        && !(Role_if(PM_INFIDEL) && u.uhave.questart) && praying && rn2(5))
        gp.p_type = -2; /* Moloch can't hear you */

    return !praying
           ? (boolean) (gp.p_type == 3
                        && (!mitre_inhell() || u.ualign.type == A_NONE))
           : TRUE;
}

/* return TRUE if praying revived a pet corpse */
staticfn boolean
pray_revive(void)
{
    struct obj *otmp;

    for (otmp = svl.level.objects[u.ux][u.uy]; otmp; otmp = otmp->nexthere)
        if ((otmp->otyp == CORPSE || otmp->otyp == STATUE)
            && has_omonst(otmp)
            && OMONST(otmp)->mtame && !OMONST(otmp)->isminion)
            break;

    if (!otmp)
        return FALSE;

    if (otmp->otyp == CORPSE)
        return (revive(otmp, TRUE) != NULL);
    else {
        return (animate_statue(otmp, u.ux, u.uy, ANIMATE_SPELL, NULL) != NULL);
    }
}

/* #pray command */
int
dopray(void)
{
    boolean ok;

    /*
     * If ParanoidPray is set, confirm prayer to avoid accidental slips
     * of Alt+p.  If ParanoidConfirm is also set, require "yes" rather
     * than just "y" (will also require "no" to decline).
     */
    if (ParanoidPray) {
        ok = paranoid_query(ParanoidConfirm,
                            "Are you sure you want to pray?");
#if 0
        /* clear command recall buffer; otherwise ^A to repeat p(ray) would
           do so without confirmation (if 'ok') or do nothing (if '!ok') */
        cmdq_clear(CQ_REPEAT);
        cmdq_add_ec(CQ_REPEAT, dopray);
#endif
        if (!ok) /* declined the "are you sure?" confirmation */
            return ECMD_OK;
    }

    if (!u.uconduct.gnostic++)
        /* breaking conduct should probably occur in can_pray() at
         * "You begin praying to %s", as demons who find praying repugnant
         * should not break conduct.  Also we can add more detail to the
         * livelog message as p_aligntyp will be known.
         */
        livelog_printf(LL_CONDUCT, "rejected atheism with a prayer");

    /* set up p_type and p_alignment */
    if (!can_pray(TRUE))
        return ECMD_OK;

    u.ulastprayed = (int) svm.moves;

    if (wizard && gp.p_type >= 0) {
        static const char forcesuccess[] = "Force the gods to be pleased?";

        /* if we asked "are you sure?" above we suppressed the response
           from the do-again buffer, so need to suppress this response too;
           otherwise subsequent ^A would use this answer for "are you sure?"
           and bypass confirmation */
        if (ParanoidPray) {
            boolean save_doagain = gi.in_doagain;

            gi.in_doagain = FALSE;
            ok = (YN(forcesuccess) == 'y');
            gi.in_doagain = save_doagain;
        } else {
            ok = (y_n(forcesuccess) == 'y');
        }
        if (ok) {
            u.ublesscnt = 0;
            if (u.uluck < 0)
                u.uluck = 0;
            if (u.ualign.record <= 0)
                u.ualign.record = 1;
            u.ugangr = 0;
            if (gp.p_type < 2)
                gp.p_type = 3;
        }
    }
    nomul(-3);
    gm.multi_reason = "praying";
    gn.nomovemsg = "You finish your prayer.";
    ga.afternmv = prayer_done;

    if (gp.p_type == 3 && (!mitre_inhell() || u.ualign.type == A_NONE)) {
        /* if you've been true to your god you can't die while you pray */
        if (!Blind) {
            if (u.ualign.type == A_NONE)
                You("are surrounded by an ominous crimson glow.");
            else if (Race_if(PM_DROW))
                You("are surrounded by swirling shadows.");
            else
                You("are surrounded by a shimmering light.");
        }
        u.uinvulnerable = TRUE;
    }

    return ECMD_TIME;
}

staticfn int
prayer_done(void) /* M. Stephenson (1.0.3b) */
{
    aligntyp alignment = gp.p_aligntyp;
    boolean risen;

    u.uinvulnerable = FALSE;
    if (gp.p_type == -2) {
        /* Moloch is out of earshot */
        pline("Unfortunately, this close to the surface %s can't hear you.",
              align_gname(alignment));
        /* no further effects */
        return 0;
    } else if (gp.p_type == -1) {
        /* praying while poly'd into an undead creature while non-chaotic */
        godvoice(alignment,
                 (alignment == A_LAWFUL)
                    ? "Vile creature, thou durst call upon me?"
                    : "Walk no more, perversion of nature!");
        You_feel("like you are falling apart.");
        /* KMH -- Gods have mastery over unchanging, but not over a
           hero who rose from the grave in this form: that one is
           destroyed; read the state first, since surviving the death
           clears it */
        risen = (HUnchanging != 0L);
        if (risen)
            u.mh = 0; /* rehumanize() ends a hero stuck in the form */
        rehumanize();
        if (!risen) {
            /* no Half_physical_damage adjustment here */
            losehp(rnd(20), "residual undead turning effect", KILLED_BY_AN);
            exercise(A_CON, FALSE);
        }
        return 1;
    }
    if (mitre_inhell() && u.ualign.type != A_NONE) {
        pline("Since you are in Gehennom, %s can't help you.",
              align_gname(alignment));
        /* haltingly aligned is least likely to anger */
        if (u.ualign.record <= 0 || rnl(u.ualign.record))
            angrygods(u.ualign.type);
        return 0;
    }

    if (gp.p_type == 0) {
        if (on_altar() && u.ualign.type != alignment)
            (void) water_prayer(FALSE);
        u.ublesscnt += rnz(250);
        change_luck(-3);
        gods_upset(u.ualign.type);
    } else if (gp.p_type == 1) {
        if (on_altar() && u.ualign.type != alignment)
            (void) water_prayer(FALSE);
        angrygods(u.ualign.type); /* naughty */
    } else if (gp.p_type == 2) {
        if (water_prayer(FALSE)) {
            /* attempted water prayer on a non-coaligned altar */
            u.ublesscnt += rnz(250);
            change_luck(-3);
            gods_upset(u.ualign.type);
        } else
            pleased(alignment);
    } else {
        /* coaligned; Moloch curses water instead of blessing it */
        if (alignment == A_NONE) {
            if (on_altar())
                (void) water_prayer(FALSE);
        } else if (on_altar()) {
            (void) pray_revive();
            (void) water_prayer(TRUE);
        }
        pleased(alignment); /* nice */
    }
    return 1;
}

/* iterable for undead turning by priest/knight */
staticfn void
maybe_turn_mon_iter(struct monst *mtmp)
{
    /* 3.6.3: used to use cansee() here but the purpose is to prevent
       #turn operating through walls, not to require that the hero be
       able to see the target location */
    if (!couldsee(mtmp->mx, mtmp->my)
        || mdistu(mtmp) > turn_undead_range)
        return;

    if (!mtmp->mpeaceful
        && (is_undead(mtmp->data) || is_vampshifter(mtmp)
            || (is_demon(mtmp->data) && (u.ulevel > (MAXULEV / 2))))) {
        mtmp->msleeping = 0;
        if (Confusion) {
            if (!turn_undead_msg_cnt++)
                pline("Unfortunately, your voice falters.");
            mtmp->mflee = 0;
            mtmp->mfrozen = 0;
            if (!mtmp->mstone || mtmp->mstone > 2)
                mtmp->mcanmove = 1;
        } else if (!resist(mtmp, '\0', 0, TELL)) {
            int xlev = 6;

            switch (mtmp->data->mlet) {
                /* this is intentional, lichs are tougher
                   than zombies. */
            case S_LICH:
            case S_HUMANOID: /* alhoon */
                xlev += 2;
                FALLTHROUGH;
                /*FALLTHRU*/
            case S_GHOST:
                xlev += 2;
                FALLTHROUGH;
                /*FALLTHRU*/
            case S_VAMPIRE:
                xlev += 2;
                FALLTHROUGH;
                /*FALLTHRU*/
            case S_WRAITH:
                xlev += 2;
                FALLTHROUGH;
                /*FALLTHRU*/
            case S_MUMMY:
                xlev += 2;
                FALLTHROUGH;
                /*FALLTHRU*/
            case S_SKELETON:
                xlev += 2;
                FALLTHROUGH;
                /*FALLTHRU*/
            case S_ZOMBIE:
                if (u.ulevel >= xlev && !resist(mtmp, '\0', 0, NOTELL)) {
                    if (u.ualign.type == A_CHAOTIC) {
                        mtmp->mpeaceful = 1;
                        set_malign(mtmp);
                        newsym(mtmp->mx, mtmp->my); /* enable peaceful glyph */
                    } else { /* damn them */
                        killed(mtmp);
                    }
                    break;
                } /* else flee */
                FALLTHROUGH;
                /*FALLTHRU*/
            default:
                monflee(mtmp, 0, FALSE, TRUE);
                break;
            }
        }
    }
}

/* #turn command */
int
doturn(void)
{
    /* Knights & Priest(esse)s only please */
    const char *Gname;

    if (!Role_if(PM_CLERIC) && !Role_if(PM_KNIGHT)) {
        /* Try to use the "turn undead" spell. */
        if (known_spell(SPE_TURN_UNDEAD))
            return spelleffects(SPE_TURN_UNDEAD, FALSE, FALSE);
        You("don't know how to turn undead!");
        return ECMD_OK;
    }
    if (Hidinshell) {
        You_cant("turn undead while hiding in your shell!");
        return ECMD_OK;
    }
    if (!u.uconduct.gnostic++)
        livelog_printf(LL_CONDUCT, "rejected atheism by turning undead");

    Gname = halu_gname(u.ualign.type);

    /* [What about needing free hands (does #turn involve any gesturing)?] */
    if (!can_chant(&gy.youmonst)) {
        /* "evilness": "demons and undead" is too verbose and too precise */
        You("are %s upon %s to turn aside evilness.",
            Strangled ? "not able to call" : "incapable of calling", Gname);
        /* violates agnosticism due to intent; conduct tracking is not
           supposed to affect play but we make an exception here:  use a
           move if this is the first time agnostic conduct has been broken */
        return (u.uconduct.gnostic == 1) ? ECMD_TIME : ECMD_OK;
    }

    if ((u.ualign.type != A_CHAOTIC
         && (is_demon(raceptr(&gy.youmonst))
             || is_undead(gy.youmonst.data) || is_vampshifter(&gy.youmonst)))
        || u.ugangr > 6) { /* "Die, mortal!" */
        pline("For some reason, %s seems to ignore you.", Gname);
        aggravate();
        exercise(A_WIS, FALSE);
        return ECMD_TIME;
    }
    if (mitre_inhell()) {
        pline("Since you are in Gehennom, %s %s help you.",
              /* not actually calling upon Moloch but use alternate
                 phrasing anyway if hallucinatory feedback says it's him */
              Gname, !strcmp(Gname, Moloch) ? "won't" : "can't");
        aggravate();
        return ECMD_TIME;
    }
    pline("Calling upon %s, you chant an arcane formula.", Gname);
    exercise(A_WIS, TRUE);

    /* note: does not perform unturn_dead() on victims' inventories */
    turn_undead_range = BOLT_LIM + (u.ulevel / 5); /* 8 to 14 */
    turn_undead_range *= turn_undead_range;
    turn_undead_msg_cnt = 0;

    iter_mons(maybe_turn_mon_iter);

    /*
     *  There is no detrimental effect on self for successful #turn
     *  while in demon or undead form.  That can only be done while
     *  chaotic oneself (see "For some reason" above) and chaotic
     *  turning only makes targets peaceful.
     *
     *  Paralysis duration probably ought to be based on the strength
     *  of turned creatures rather than on turner's level.
     *  Why doesn't this honor Free_action?  [Because being able to
     *  repeat #turn every turn would be too powerful.  Maybe instead
     *  of nomul(-N) we should add the equivalent of mon->mspec_used
     *  for the hero and refuse to #turn when it's non-zero?  Or have
     *  both and u.uspec_used only matters when Free_action prevents
     *  the brief paralysis?]
     */
    nomul(-(5 - ((u.ulevel - 1) / 6))); /* -5 .. -1 */
    gm.multi_reason = "trying to turn the monsters";
    gn.nomovemsg = You_can_move_again;
    return ECMD_TIME;
}

int
altarmask_at(coordxy x, coordxy y)
{
    int res = 0;

    if (isok(x, y)) {
        struct monst *mon = m_at(x, y);

        if (mon && M_AP_TYPE(mon) == M_AP_FURNITURE
            && mon->mappearance == S_altar)
            res = has_mcorpsenm(mon) ? MCORPSENM(mon) : 0;
        else if (IS_ALTAR(levl[x][y].typ))
            res = levl[x][y].altarmask;
    }
    return res;
}

const char *
a_gname(void)
{
    return a_gname_at(u.ux, u.uy);
}

/* returns the name of an altar's deity */
const char *
a_gname_at(coordxy x, coordxy y)
{
    if (!IS_ALTAR(levl[x][y].typ))
        return (char *) 0;

    return align_gname(a_align(x, y));
}

/* returns the name of the hero's deity */
const char *
u_gname(void)
{
    return align_gname(u.ualign.type);
}

const char *
align_gname(aligntyp alignment)
{
    const char *gnam;

    switch (alignment) {
    case A_NONE:
        gnam = Moloch;
        break;
    case A_LAWFUL:
        gnam = gu.urole.lgod;
        break;
    case A_NEUTRAL:
        gnam = gu.urole.ngod;
        break;
    case A_CHAOTIC:
        gnam = gu.urole.cgod;
        break;
    default:
        impossible("unknown alignment.");
        gnam = "someone";
        break;
    }
    if (*gnam == '_')
        ++gnam;
    return gnam;
}

static const char *const hallu_gods[] = {
    "the Flying Spaghetti Monster", /* Church of the FSM */
    "Eris",                         /* Discordianism */
    "the Martians",                 /* every science fiction ever */
    "Xom",                          /* Crawl */
    "AnDoR dRaKoN",                 /* ADOM */
    "the Central Bank of Yendor",   /* economics */
    "Tooth Fairy",                  /* real world(?) */
    "Om",                           /* Discworld */
    "Yawgmoth",                     /* Magic: the Gathering */
    "Morgoth",                      /* LoTR */
    "Cthulhu",                      /* Lovecraft */
    "the Ori",                      /* Stargate */
    "destiny",                      /* why not? */
    "your Friend the Computer",     /* Paranoia */
};

/* hallucination handling for priest/minion names: select a random god
   iff character is hallucinating */
const char *
halu_gname(aligntyp alignment)
{
    const char *gnam = NULL;
    int which;

    if (!Hallucination)
        return align_gname(alignment);

    /* Some roles (Priest) don't have a pantheon unless we're playing as
       that role, so keep trying until we get a role which does have one.
       [If playing a Priest, the current pantheon will be twice as likely
       to get picked as any of the others.  That's not significant enough
       to bother dealing with.] */
    do
        which = randrole(TRUE);
    while (!roles[which].lgod);

    switch (rn2_on_display_rng(9)) {
    case 0:
    case 1:
        gnam = roles[which].lgod;
        break;
    case 2:
    case 3:
        gnam = roles[which].ngod;
        break;
    case 4:
    case 5:
        gnam = roles[which].cgod;
        break;
    case 6:
    case 7:
        gnam = hallu_gods[rn2_on_display_rng(SIZE(hallu_gods))];
        break;
    case 8:
        gnam = Moloch;
        break;
    default:
        impossible("rn2 broken in halu_gname?!?");
    }
    if (!gnam) {
        impossible("No random god name?");
        gnam = "your Friend the Computer"; /* Paranoia */
    }
    if (*gnam == '_')
        ++gnam;
    return gnam;
}

/* deity's title */
const char *
align_gtitle(aligntyp alignment)
{
    const char *gnam, *result = "god";

    switch (alignment) {
    case A_LAWFUL:
        gnam = gu.urole.lgod;
        break;
    case A_NEUTRAL:
        gnam = gu.urole.ngod;
        break;
    case A_CHAOTIC:
        gnam = gu.urole.cgod;
        break;
    default:
        gnam = 0;
        break;
    }
    if (gnam && *gnam == '_')
        result = "goddess";
    return result;
}

/* return an alignment from a (lawful, neutral, chaotic) permutation
   randomly chosen at game start; only relevant to Infidels */
aligntyp
inf_align(int num) /* 1..3 */
{
    aligntyp first, other;

    first = svc.context.inf_aligns % 3 - 1;
    if (num == 1)
        return first;
    other = (svc.context.inf_aligns + num) % 2;
    if (other <= first)
        other--;
    return other;
}

void
altar_wrath(coordxy x, coordxy y)
{
    aligntyp altaralign = a_align(x, y);

    if (u.ualign.type == altaralign && u.ualign.record > -rn2(4)) {
        godvoice(altaralign, "How darest thou desecrate my altar!");
        (void) adjattrib(A_WIS, -1, FALSE);
        u.ualign.record--;
    } else {
        pline("%s %s%s:",
              !Deaf ? "A voice (could it be"
                    : "Despite your deafness, you seem to hear",
              align_gname(altaralign),
              !Deaf ? "?) whispers" : " say");
        SetVoice((struct monst *) 0, 0, 80, voice_deity);
        verbalize("Thou shalt pay, infidel!");
        /* higher luck is more likely to be reduced; as it approaches -5
           the chance to lose another point drops down, eventually to 0 */
        if (Luck > -5 && rn2(Luck + 6))
            change_luck(rn2(20) ? -1 : -2);
    }
}

/* assumes isok() at one space away, but not necessarily at two */
staticfn boolean
blocked_boulder(int dx, int dy)
{
    struct obj *otmp;
    int nx, ny;
    long count = 0L;

    for (otmp = svl.level.objects[u.ux + dx][u.uy + dy]; otmp;
         otmp = otmp->nexthere) {
        if (otmp->otyp == BOULDER)
            count += otmp->quan;
    }

    nx = u.ux + 2 * dx, ny = u.uy + 2 * dy; /* next spot beyond boulder(s) */
    switch (count) {
    case 0:
        /* no boulders--not blocked */
        return FALSE;
    case 1:
        /* possibly blocked depending on if it's pushable */
        break;
    case 2:
        /* this is only approximate since multiple boulders might sink */
        if (is_pool_or_lava(nx, ny)) /* does its own isok() check */
            break; /* still need Sokoban check below */
        FALLTHROUGH;
        /*FALLTHRU*/
    default:
        /* more than one boulder--blocked after they push the top one;
           don't force them to push it first to find out */
        return TRUE;
    }

    if (dx && dy && Sokoban) /* can't push boulder diagonally in Sokoban */
        return TRUE;
    if (!isok(nx, ny))
        return TRUE;
    if (IS_OBSTRUCTED(levl[nx][ny].typ))
        return TRUE;
    if (sobj_at(BOULDER, nx, ny))
        return TRUE;

    return FALSE;
}

/*pray.c*/
