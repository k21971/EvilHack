/* $NHDT-Header: NetHack 5.0 potion.c 2026/06/20_22:26:43 NetHack-5.0:1.290 $ */
/* Copyright (c) Stichting Mathematisch Centrum, Amsterdam, 1985. */
/*-Copyright (c) Robert Patrick Rankin, 2013. */
/* NetHack may be freely redistributed.  See license for details. */

#include "hack.h"

staticfn long itimeout(long);
staticfn long itimeout_incr(long, int);
staticfn int own_resistance(int);
staticfn void ghost_from_bottle(void);
staticfn int drink_ok(struct obj *);
staticfn void peffect_restore_ability(struct obj *);
staticfn void peffect_hallucination(struct obj *);
staticfn void peffect_water(struct obj *);
staticfn void peffect_booze(struct obj *);
staticfn void peffect_enlightenment(struct obj *);
staticfn void peffect_invisibility(struct obj *);
staticfn void peffect_see_invisible(struct obj *);
staticfn void peffect_paralysis(struct obj *);
staticfn void peffect_sleeping(struct obj *);
staticfn int peffect_monster_detection(struct obj *);
staticfn int peffect_object_detection(struct obj *);
staticfn void peffect_sickness(struct obj *);
staticfn void peffect_drow_poison(struct obj *);
staticfn void peffect_confusion(struct obj *);
staticfn void peffect_gain_ability(struct obj *);
staticfn void peffect_speed(struct obj *);
staticfn void peffect_blindness(struct obj *);
staticfn void peffect_gain_level(struct obj *);
staticfn void peffect_healing(struct obj *);
staticfn void peffect_extra_healing(struct obj *);
staticfn void peffect_full_healing(struct obj *);
staticfn void peffect_levitation(struct obj *);
staticfn void peffect_gain_energy(struct obj *);
staticfn void peffect_oil(struct obj *);
staticfn void peffect_acid(struct obj *);
staticfn void peffect_polymorph(struct obj *);
staticfn void peffect_blood(struct obj *);
staticfn boolean H2Opotion_dip(struct obj *, struct obj *, boolean,
                             const char *);
staticfn short mixtype(struct obj *, struct obj *);
staticfn int dip_ok(struct obj *);
staticfn int dip_hands_ok(struct obj *);
staticfn void hold_potion(struct obj *, const char *, const char *,
                        const char *);
staticfn void poof(struct obj *);
staticfn boolean dip_potion_explosion(struct obj *, int);
staticfn int potion_dip(struct obj *obj, struct obj *potion);

/* used to indicate whether quaff or dip has skipped an opportunity to
   use a fountain or such, in order to vary the feedback if hero lacks
   any potions [reinitialized every time it's used so does not need to
   be placed in struct instance_globals gd] */
static int drink_ok_extra = 0;

/* force `val' to be within valid range for intrinsic timeout value */
staticfn long
itimeout(long val)
{
    if (val >= TIMEOUT)
        val = TIMEOUT;
    else if (val < 1L)
        val = 0L;

    return val;
}

/* increment `old' by `incr' and force result to be valid intrinsic timeout */
staticfn long
itimeout_incr(long old, int incr)
{
    return itimeout((old & TIMEOUT) + (long) incr);
}

/* set the timeout field of intrinsic `which' */
void
set_itimeout(long *which, long val)
{
    *which &= ~TIMEOUT;
    *which |= itimeout(val);
}

/* increment the timeout field of intrinsic `which' */
void
incr_itimeout(long *which, int incr)
{
    set_itimeout(which, itimeout_incr(*which, incr));
}

/* increase a partial-resistance intrinsic by XX%
 * ...will automatically cap at 100% */
void
incr_resistance(long *which, int incr)
{
    /* the TIMEOUT field is dual-purpose: without HAVEPARTIAL it holds
       the turn count of a timed full-strength grant, not a percentage;
       folding that count in would turn the live grant into a small
       permanent partial, so the new partial replaces the grant instead */
    long oldval = (*which & HAVEPARTIAL) ? (*which & TIMEOUT) : 0L;

    if (oldval + incr > 100)
        oldval = 100;
    else
        oldval += incr;

    *which &= ~TIMEOUT;
    *which |= (oldval | HAVEPARTIAL);
}

/* decrease a partial-resistance intrinsic by XX% */
void
decr_resistance(long *which, int incr)
{
    /* same dual-purpose TIMEOUT field as incr_resistance(): a timed
       full-strength grant stores turns, and reading them as a
       percentage could even promote a long grant into a permanent
       partial; a strip during a grant clears it outright instead */
    long oldval = (*which & HAVEPARTIAL) ? (*which & TIMEOUT) : 0L;

    if (oldval - incr < 0)
        oldval = 0;
    else
        oldval -= incr;

    *which &= ~TIMEOUT;
    if (oldval < 1)
        /* fully spent: drop the marker too, or the leftover bit keeps
           the property word nonzero and it reads as still-resistant */
        *which &= ~HAVEPARTIAL;
    else
        *which |= (oldval | HAVEPARTIAL);
}

/* the percentage of a resistance the hero's own intrinsic layers give,
   leaving out worn or wielded gear and the grant of the hero's form
   (a polymorph form, or the role monster while unpolymorphed) */
staticfn int
own_resistance(int which)
{
    long *word = &u.uprops[which].intrinsic;
    int val;

    /* level and race based intrinsics always provide 100%, as do
       permanent external grants */
    if (*word & (FROMEXPER | FROMRACE | FROMOUTSIDE)) {
        val = 100;
    } else if (*word & HAVEPARTIAL) {
        val = (int) (*word & TIMEOUT);

        if ((Race_if(PM_DRAUGR) || Race_if(PM_VAMPIRE))
            && which == FIRE_RES && val > 50) {
            val = 50; /* Draugr/Vampires intrinsic fire res capped at 50% */
            *word &= ~TIMEOUT;
            *word |= (val | HAVEPARTIAL);
        } else if (val > 100) {
            val = 100;
            *word &= ~TIMEOUT;
            *word |= (val | HAVEPARTIAL);
        }
    } else {
        /* the TIMEOUT bits only hold a percentage when HAVEPARTIAL is
           set; otherwise a nonzero value is a timed full-strength
           grant (lava-escape fire resistance, mid-meal acid or stone
           resistance) that expires on its own */
        val = (*word & TIMEOUT) ? 100 : 0;
    }
    return val;
}

/* strip the hero's own layers of a partial-capable resistance: level
   and race grants go, a partial drops by 'amount' and a timed grant
   ends; a permanent external grant (an eaten amulet versus poison)
   stays, and so do worn gear and the form's grant, which the read
   leaves out; TRUE when the hero's own share went down, so a strip
   that moved nothing is not reported as a loss */
boolean
strip_resistance(int which, int amount)
{
    long *word = &u.uprops[which].intrinsic;
    int before = own_resistance(which);

    *word &= ~(FROMEXPER | FROMRACE);
    decr_resistance(word, amount);
    return (own_resistance(which) < before);
}

/* return the percentage that the hero resists the given property */
int
how_resistant(int which)
{
    int val;

    /* extrinsics and form based intrinsics always provide 100% */
    if (u.uprops[which].extrinsic
        || (u.uprops[which].intrinsic & FROMFORM))
        val = 100;
    else
        val = own_resistance(which);

    /* vulnerability lowers the effective resistance */
    switch (which) {
    case FIRE_RES:
        if (Vulnerable_fire)
            val -= 50;
        break;
    case COLD_RES:
        if (Vulnerable_cold)
            val -= 50;
        break;
    case SHOCK_RES:
        if (Vulnerable_elec)
            val -= 50;
        break;
    case ACID_RES:
        if (Vulnerable_acid)
            val -= 50;
        break;
    default:
        break;
    }
    return val;
}

/* Handles the damage-reduction shuffle necessary to
   convert 80% resistance into 20% damage (and keeps
   the floating-point silliness out of the main lines) */
int
resist_reduce(int amount, int which)
{
    float tmp = (float) (100 - how_resistant(which));

    tmp /= 100;

    /* Draugr/Vampires, as most undead, are vulnerable
       to fire, and take 1.5 times the amount of damage */
    if (((!Upolyd && Race_if(PM_DRAUGR))
         || (!Upolyd && Race_if(PM_VAMPIRE)))
        && which == FIRE_RES)
        amount = ((amount * 3) + 1) / 2;

    return (int) ((float) amount * tmp);
}

void
make_confused(long xtime, boolean talk)
{
    long old = HConfusion;

    if (Unaware)
        talk = FALSE;

    if (!xtime && old) {
        if (talk)
            You_feel("less %s now.", Hallucination ? "trippy" : "confused");
    }
    if ((xtime && !old) || (!xtime && old))
        disp.botl = TRUE;

    set_itimeout(&HConfusion, xtime);
}

void
make_stunned(long xtime, boolean talk)
{
    long old = HStun;

    if (Unaware)
        talk = FALSE;

    if (!xtime && old) {
        if (talk)
            You_feel("%s now.",
                     Hallucination ? "less wobbly" : "a bit steadier");
    }
    if (xtime && !old) {
        if (Stun_resistance || wielding_artifact(ART_TEMPEST)) {
            You_feel("a slight itch.");
            return;
        }
        if (talk) {
            if (u.usteed)
                You("wobble in the saddle.");
            else
                You("%s...", stagger(gy.youmonst.data, "stagger"));
        }
    }
    if ((!xtime && old) || (xtime && !old))
        disp.botl = TRUE;

    set_itimeout(&HStun, xtime);
}

/* Sick is overloaded with both fatal illness and food poisoning (via
   u.usick_type bit mask), but delayed killer can only support one or
   the other at a time.  They should become separate intrinsics.... */
void
make_sick(long xtime,
          const char *cause, /* sickness cause */
          boolean talk,
          int type)
{
    struct kinfo *kptr;
    long old = Sick;

#if 0   /* tell player even if hero is unconscious */
    if (Unaware)
        talk = FALSE;
#endif
    if (xtime > 0L) {
        if (Sick_resistance)
            return;
        if (!old) {
            /* newly sick */
            You_feel("deathly sick.");
        } else {
            /* already sick */
            if (talk)
                You_feel("%s worse.", xtime <= Sick / 2L ? "much" : "even");
        }
        set_itimeout(&Sick, xtime);
        u.usick_type |= type;
        disp.botl = TRUE;
    } else if (old && (type & u.usick_type)) {
        /* was sick, now not */
        u.usick_type &= ~type;
        if (u.usick_type) { /* only partly cured */
            if (talk)
                You_feel("somewhat better.");
            set_itimeout(&Sick, Sick * 2); /* approximation */
        } else {
            if (talk)
                You_feel("cured.  What a relief!");
            Sick = 0L; /* set_itimeout(&Sick, 0L) */
        }
        disp.botl = TRUE;
    }

    kptr = find_delayed_killer(SICK);
    if (Sick) {
        exercise(A_CON, FALSE);
        /* setting delayed_killer used to be unconditional, but that's
           not right when make_sick(0) is called to cure food poisoning
           if hero was also fatally ill; this is only approximate */
        if (xtime || !old || !kptr) {
            int kpfx = ((cause && !strcmp(cause, "#wizintrinsic"))
                        ? KILLED_BY : KILLED_BY_AN);

            delayed_killer(SICK, kpfx, cause);
        }
    } else
        dealloc_killer(kptr);
}

void
make_slimed(long xtime, const char *msg)
{
    long old = Slimed;

#if 0   /* tell player even if hero is unconscious */
    if (Unaware)
        msg = 0;
#endif
    set_itimeout(&Slimed, xtime);
    if ((xtime != 0L) ^ (old != 0L)) {
        disp.botl = TRUE;
        if (msg)
            pline("%s", msg);
    }
    if (!Slimed) {
        dealloc_killer(find_delayed_killer(SLIMED));
        /* fake appearance is set late in turn-to-slime countdown */
        if (U_AP_TYPE == M_AP_MONSTER
            && gy.youmonst.mappearance == PM_GREEN_SLIME) {
            gy.youmonst.m_ap_type = M_AP_NOTHING;
            gy.youmonst.mappearance = 0;
        }
    }
}

/* start or stop petrification */
void
make_stoned(long xtime, const char *msg, int killedby, const char *killername)
{
    long old = Stoned;

#if 0   /* tell player even if hero is unconscious */
    if (Unaware)
        msg = 0;
#endif
    set_itimeout(&Stoned, xtime);
    if ((xtime != 0L) ^ (old != 0L)) {
        disp.botl = TRUE;
        if (msg)
            pline("%s", msg);
    }
    if (!Stoned)
        dealloc_killer(find_delayed_killer(STONED));
    else if (!old)
        delayed_killer(STONED, killedby, killername);
}

void
make_vomiting(long xtime, boolean talk)
{
    long old = Vomiting;

    if (Unaware)
        talk = FALSE;

    set_itimeout(&Vomiting, xtime);
    disp.botl = TRUE;
    if (!xtime && old)
        if (talk)
            You_feel("much less nauseated now.");
}

static const char vismsg[] = "vision seems to %s for a moment but is %s now.";
static const char eyemsg[] = "%s momentarily %s.";

void
make_blinded(long xtime, boolean talk)
{
    long old = BlindedTimeout;
    boolean u_could_see, can_see_now;
    const char *eyes;

    /* we probe ahead in case the Eyes of the Overworld
       are or will be overriding blindness */
    u_could_see = !Blind;
    set_itimeout(&HBlinded, xtime ? 1L : 0L);
    can_see_now = !Blind;
    set_itimeout(&HBlinded, old);

    if (Unaware)
        talk = FALSE;

    if (can_see_now && !u_could_see) { /* regaining sight */
        if (talk) {
            if (Hallucination)
                pline("Far out!  Everything is all cosmic again!");
            else
                You("can see again.");
        }
    } else if (old && !xtime) {
        /* clearing temporary blindness without toggling blindness */
        if (talk) {
            if (!haseyes(gy.youmonst.data) || PermaBlind) {
                strange_feeling((struct obj *) 0, (char *) 0);
            } else if (Blindfolded) {
                eyes = body_part(EYE);
                if (eyecount(gy.youmonst.data) != 1)
                    eyes = makeplural(eyes);
                Your(eyemsg, eyes, vtense(eyes, "itch"));
            } else { /* Eyes of the Overworld */
                Your(vismsg, "brighten", Hallucination ? "sadder" : "normal");
            }
        }
    }

    if (u_could_see && !can_see_now) { /* losing sight */
        if (talk) {
            if (Hallucination)
                pline("Oh, bummer!  Everything is dark!  Help!");
            else
                pline("A cloud of darkness falls upon you.");
        }
        /* Before the hero goes blind, set the ball&chain variables. */
        if (Punished) {
            /* need to be careful here; can't assume that uchain
             * or the ball are on the floor, because we can get
             * here while falling down the stairs.
             * Check that first.
             */
            if (uchain && uchain->where == OBJ_FLOOR)
                set_bc(0);
        }
    } else if (!old && xtime) {
        /* setting temporary blindness without toggling blindness */
        if (talk) {
            if (!haseyes(gy.youmonst.data) || PermaBlind) {
                strange_feeling((struct obj *) 0, (char *) 0);
            } else if (Blindfolded) {
                eyes = body_part(EYE);
                if (eyecount(gy.youmonst.data) != 1)
                    eyes = makeplural(eyes);
                Your(eyemsg, eyes, vtense(eyes, "twitch"));
            } else { /* Eyes of the Overworld */
                Your(vismsg, "dim", Hallucination ? "happier" : "normal");
            }
        }
    }

    set_itimeout(&HBlinded, xtime);

    if (u_could_see ^ can_see_now) { /* one or the other but not both */
        toggle_blindness();
    }
}

/* blindness has just started or just ended--caller enforces that;
   called by Blindf_on(), Blindf_off(), and make_blinded() */
void
toggle_blindness(void)
{
    /* blindness has just been toggled */
    disp.botl = TRUE; /* status conditions need update */
    gv.vision_full_recalc = 1; /* vision has changed */
    /* this vision recalculation used to be deferred until moveloop(),
       but that made it possible for vision irregularities to occur
       (cited case was force bolt hitting an adjacent potion of blindness
       and then a secret door; hero was blinded by vapors but then got the
       message "a door appears in the wall" because wall spot was IN_SIGHT) */
    vision_recalc(0);
    if (Blind_telepat || Infravision || Ultravision
        || svc.context.warntype.obj)
        see_monsters(); /* also counts EWarn_of_mon monsters */
    /*
     * Avoid either of the sequences
     * "Sting starts glowing", [become blind], "Sting stops quivering" or
     * "Sting starts quivering", [regain sight], "Sting stops glowing"
     * by giving "Sting is quivering" when becoming blind or
     * "Sting is glowing" when regaining sight so that the eventual
     * "stops" message matches the most recent "Sting is ..." one.
     */
    blind_glow_warnings();
    /* update dknown flag for inventory picked up while blind */
    if (!Blind)
        learn_unseen_invent();
}

DISABLE_WARNING_FORMAT_NONLITERAL

boolean
make_hallucinated(
    long xtime,   /* nonzero if this is an attempt to turn on hallucination */
    boolean talk,
    long mask)    /* nonzero if resistance status should change by mask */
{
    long old = HHallucination;
    boolean changed = 0;
    const char *message, *verb;

    if (Unaware)
        talk = FALSE;

    message = (!xtime) ? "Everything %s SO boring now."
                       : "Oh wow!  Everything %s so cosmic!";
    verb = (!Blind) ? "looks" : "feels";

    if (mask) {
        boolean was_hallu = !!Hallucination;

        if (!xtime)
            EHalluc_resistance |= mask;
        else
            EHalluc_resistance &= ~mask;
        /* nothing changes when the resistance comes from elsewhere as well,
           or when this slot wasn't giving any: an off-hand weapon is torn
           down on every reseat, whether or not it was */
        changed = (was_hallu != !!Hallucination);
    } else {
        if (!Halluc_resistance && (!!HHallucination != !!xtime))
            changed = TRUE;
        set_itimeout(&HHallucination, xtime);

        /* clearing temporary hallucination without toggling vision */
        if (!changed && !HHallucination && old && talk) {
            if (!haseyes(gy.youmonst.data)) {
                strange_feeling((struct obj *) 0, (char *) 0);
            } else if (Blind) {
                const char *eyes = body_part(EYE);

                if (eyecount(gy.youmonst.data) != 1)
                    eyes = makeplural(eyes);
                Your(eyemsg, eyes, vtense(eyes, "itch"));
            } else { /* Grayswandir */
                Your(vismsg, "flatten", "normal");
            }
        }
    }

    if (changed) {
        /* in case we're mimicking an orange (hallucinatory form
           of mimicking gold) update the mimicking's-over message */
        if (!Hallucination)
            eatmupdate();

        if (u.uswallow) {
            swallowed(0); /* redraw swallow display */
        } else {
            /* The see_* routines should be called *before* the pline. */
            see_monsters();
            see_objects();
            see_traps();
        }

        /* for perm_inv and anything similar
        (eg. Qt windowport's equipped items display) */
        update_inventory();

        disp.botl = TRUE;
        /* a timed hallucination starting or ending changes nothing the
           hallucinating option's permanent state can see */
        if (talk && !u.uroleplay.hallu)
            pline(message, verb);
    }
    return changed;
}

RESTORE_WARNING_FORMAT_NONLITERAL

void
make_deaf(long xtime, boolean talk)
{
    long old = HDeaf;

    if (Unaware)
        talk = FALSE;

    set_itimeout(&HDeaf, xtime);
    if ((xtime != 0L) ^ (old != 0L)) {
        disp.botl = TRUE;
        if (talk)
            You(old && !Deaf ? "can hear again."
                             : "are unable to hear anything.");
    }
}

/* set or clear "slippery fingers" */
void
make_glib(int xtime)
{
    /* slippery fingers start or end; when they time out, Glib is
       already 0 by the time this is called */
    if (!Glib || !xtime)
        disp.botl = TRUE;
    set_itimeout(&Glib, xtime);
    /* may change "(being worn)" to "(being worn; slippery)" or vice versa */
    if (uarmg)
        update_inventory();
}

void
self_invis_message(void)
{
    pline("%s %s.",
          Hallucination ? "Far out, man!  You"
                        : "Gee!  All of a sudden, you",
          See_invisible ? "can see right through yourself"
                        : "can't see yourself");
}

staticfn void
ghost_from_bottle(void)
{
    struct monst *mtmp = makemon(&mons[PM_GHOST], u.ux, u.uy, MM_NOMSG);

    if (!mtmp) {
        pline("This bottle turns out to be empty.");
        return;
    }
    if (!canspotmon(mtmp)) {
        pline("As you open the bottle, %s emerges.", something);
        return;
    }
    pline("As you open the bottle, an enormous %s emerges!",
          Hallucination ? rndmonnam(NULL) : (const char *) "ghost");
    scary_ghost(mtmp);
}

/* getobj callback for object to drink from, which also does double duty as
   the callback for dipping into (both just allow potions). */
staticfn int
drink_ok(struct obj *obj)
{
    /* getobj()'s callback to test whether hands/self is a valid "item" to
       pick is used here to communicate the fact that player has already
       passed up an opportunity to perform the action (drink or dip) on a
       non-inventory dungeon feature, so if there are no potions in invent
       the message will be "you have nothing /else/ to {drink | dip into}";
       if player used 'm' prefix to bypass dungeon features, drink_ok_extra
       will be 0 and the potential "else" will be omitted */
    if (!obj)
        return drink_ok_extra ? GETOBJ_EXCLUDE_NONINVENT : GETOBJ_EXCLUDE;

    if (obj->oclass == POTION_CLASS)
        return GETOBJ_SUGGEST;

    return GETOBJ_EXCLUDE;
}

/* "Quaffing is like drinking, except you spill more." - Terry Pratchett */
/* the #quaff command */
int
dodrink(void)
{
    struct obj *otmp;

    if (Hidinshell) {
        You_cant("drink anything while hiding in your shell.");
        return ECMD_FAIL;
    }
    if (Strangled) {
        pline("If you can't breathe air, how can you drink liquid?");
        return ECMD_FAIL;
    }

    drink_ok_extra = 0;
    /* preceding 'q'/#quaff with 'm' skips the possibility of drinking
       from fountains, sinks, and surrounding water plus the prompting
       which those entail; optional for interactive use, essential for
       context-sensitive inventory item action 'quaff' */
    if (!iflags.menu_requested) {
        /* Is there a fountain to drink from here? */
        if (IS_FOUNTAIN(levl[u.ux][u.uy].typ)
            /* not as low as floor level but similar restrictions apply */
            && can_reach_floor(FALSE)) {
            if (y_n("Drink from the fountain?") == 'y') {
                drinkfountain();
                return ECMD_TIME;
            }
            ++drink_ok_extra;
        }
        /* Or a kitchen sink? */
        if (IS_SINK(levl[u.ux][u.uy].typ)
            /* not as low as floor level but similar restrictions apply */
            && can_reach_floor(FALSE)) {
            if (y_n("Drink from the sink?") == 'y') {
                drinksink();
                return ECMD_TIME;
            }
            ++drink_ok_extra;
        }
        /* Or a forge? */
        if (IS_FORGE(levl[u.ux][u.uy].typ)
            /* not as low as floor level but similar restrictions apply */
            && can_reach_floor(FALSE)) {
            if (y_n("Drink from the forge?") == 'y') {
                drinkforge();
                return ECMD_TIME;
            }
            ++drink_ok_extra;
        }
        /* Or are you standing in shallow water (or on deep water)? */
        if ((((is_puddle(u.ux, u.uy) || is_sewage(u.ux, u.uy))
              && !verysmall(gy.youmonst.data))
             || (is_pool(u.ux, u.uy) && Wwalking))
            && !u.uswallow && can_reach_floor(FALSE)) {
            boolean on_sewage = is_sewage(u.ux, u.uy);
            char prompt[BUFSZ];
            const char *liq = hliquid(on_sewage ? "sewage" : "water");

            Sprintf(prompt, "Drink the %s beneath you?", liq);
            if (y_n(prompt) == 'y') {
                if (on_sewage) {
                    if (Hallucination
                        || y_n("Do you really want to drink raw sewage?")
                           == 'y') {
                        int strloss = resist_reduce(rn1(4, 3), SICK_RES);

                        pline("This %s is foul!", liq);
                        if (how_resistant(SICK_RES) == 100) {
                            You_feel("mildly nauseous.");
                            losehp(rnd(4), "upset stomach", KILLED_BY_AN);
                        }
                        /* strong sickness resistance can reduce the
                           loss to nothing; losestr rejects 0 */
                        if (strloss > 0)
                            losestr(strloss, "contaminated sewage",
                                    KILLED_BY);
                        losehp(resist_reduce(rnd(10), SICK_RES),
                               "contaminated sewage", KILLED_BY);
                        exercise(A_CON, FALSE);
                        return ECMD_TIME;
                    }
                } else {
                    pline("Do you know what lives in that water?");
                }
                return ECMD_TIME;
            }
            ++drink_ok_extra;
        }
        /* Or are you surrounded by water? */
        if ((Underwater
             || ((is_puddle(u.ux, u.uy) || is_sewage(u.ux, u.uy))
                 && verysmall(gy.youmonst.data)))
            && !u.uswallow) {
            if (y_n("Drink the water around you?") == 'y') {
                pline("Do you know what lives in this water?");
                return ECMD_TIME;
            }
            ++drink_ok_extra;
        }
    }

    otmp = getobj("drink", drink_ok, GETOBJ_NOFLAGS);
    if (!otmp)
        return ECMD_CANCEL;

    /*
     * 3.6:  quan > 1 used to be left to useup(), but we need to
     * force the current potion to be unworn, and don't want to do
     * that for the entire stack when starting with more than 1.
     * [Drinking a wielded potion of polymorph can trigger a shape
     * change which causes hero's weapon to be dropped.  In 3.4.x,
     * that led to an "object lost" panic since subsequent useup()
     * was no longer dealing with an inventory item.  Unwearing
     * the current potion is intended to keep it in inventory.]
     *
     * 5.0: switch back to relying on useup() unless the object is
     * actually worn.  Otherwise drinking a stack of unpaid potions
     * one by one in a shop makes each one a separate used-up item
     * for 'Ix' invent display and for itemized shop billing instead
     * of having a single stack with quantity greater than 1.
     */
    if (otmp->owornmask) {
        if (otmp->quan > 1L) {
            otmp = splitobj(otmp, 1L);
            otmp->owornmask = 0L; /* rest of original stack is unaffected */
        } else {
            remove_worn_item(otmp, FALSE);
        }
    }
    otmp->in_use = TRUE; /* you've opened the stopper */

    if (objdescr_is(otmp, "milky")
        && !(svm.mvitals[PM_GHOST].mvflags & G_GONE)
        && !rn2(POTION_OCCUPANT_CHANCE(svm.mvitals[PM_GHOST].born))) {
        ghost_from_bottle();
        useup(otmp);
        return ECMD_TIME;
    } else if (objdescr_is(otmp, "smoky")
               && !(svm.mvitals[PM_DJINNI].mvflags & G_GONE)
               && !rn2(POTION_OCCUPANT_CHANCE(svm.mvitals[PM_DJINNI].born))) {
        djinni_from_bottle(otmp);
        useup(otmp);
        return ECMD_TIME;
    }
    return dopotion(otmp);
}

int
dopotion(struct obj *otmp)
{
    int retval;

    otmp->in_use = TRUE;
    gp.potion_nothing = gp.potion_unkn = 0;
    if ((retval = peffects(otmp)) >= 0)
        return retval ? ECMD_TIME : ECMD_OK;

    if (gp.potion_nothing) {
        gp.potion_unkn++;
        You("have a %s feeling for a moment, then it passes.",
            Hallucination ? "normal" : "peculiar");
    }
    if (otmp->dknown && !objects[otmp->otyp].oc_name_known) {
        if (!gp.potion_unkn) {
            makeknown(otmp->otyp);
            more_experienced(0, 10);
        } else
            trycall(otmp);
    }
    useup(otmp);
    return ECMD_TIME;
}

/* potion or spell of restore ability; for spell, otmp is a temporary
   spellbook object that will be blessed if hero is skilled in healing */
staticfn void
peffect_restore_ability(struct obj *otmp)
{
    gp.potion_unkn++;
    if (otmp->cursed) {
        pline("Ulch!  This makes you feel mediocre!");
        return;
    } else {
        int i, ii;

        /* unlike unicorn horn, overrides Fixed_abil;
           does not recover temporary strength loss due to hunger
           or temporary dexterity loss due to wounded legs */
        pline("Wow!  This makes you feel %s!",
              (!otmp->blessed) ? "good"
              : unfixable_trouble_count(FALSE) ? "better"
                : "great");
        i = rn2(A_MAX); /* start at a random point */
        for (ii = 0; ii < A_MAX; ii++) {
            int lim = AMAX(i);

            /* this used to adjust 'lim' for A_STR when u.uhs was
               WEAK or worse, but that's handled via ATEMP(A_STR) now */
            if (ABASE(i) < lim) {
                ABASE(i) = lim;
                /* reset stat abuse (but not exercise) to 0 as well */
                AEXE(i) = max(AEXE(i), 0);

                disp.botl = TRUE;
                /* only first found if not blessed */
                if (!otmp->blessed)
                    break;
            }
            if (++i >= A_MAX)
                i = 0;
        }

        /* when using the potion (not the spell) also restore lost levels,
           to make the potion more worth keeping around for players with
           the spell or with a unihorn; this is better than full healing
           in that it can restore all of them, not just half, and a
           blessed potion restores several (3-5) */
        if (otmp->otyp == POT_RESTORE_ABILITY && u.ulevel < u.ulevelmax) {
            int num_levels = rn1(3, 3);

            do {
                pluslvl(FALSE);
            } while (u.ulevel < u.ulevelmax && otmp->blessed && --num_levels);
        }
    }
}

staticfn void
peffect_hallucination(struct obj *otmp)
{
    if (Halluc_resistance) {
        gp.potion_nothing++;
        return;
    } else if (Hallucination) {
        gp.potion_nothing++;
    }
    (void) make_hallucinated(itimeout_incr(HHallucination,
                                           rn1(otmp->odiluted ? 100 : 200,
                                               600 - 300 * bcsign(otmp))),
                             TRUE, 0L);
    if ((otmp->blessed && !rn2(3)) || (!otmp->cursed && !rn2(6))) {
        You("perceive yourself...");
        display_nhwindow(WIN_MESSAGE, FALSE);
        enlightenment(MAGICENLIGHTENMENT, ENL_GAMEINPROGRESS);
        Your("awareness re-normalizes.");
        exercise(A_WIS, TRUE);
    }
}

staticfn void
peffect_water(struct obj *otmp)
{
    if (!otmp->blessed && !otmp->cursed) {
        pline("This tastes like %s.", hliquid("water"));
        u.uhunger += rnd(10);
        newuhs(FALSE);
        return;
    }
    gp.potion_unkn++;
    /* the undead races burn even when their current form is living,
       as does a demon-race hero in natural form; unaligned heroes
       and the undead races suffer the larger dice */
    if (mon_hates_blessings(&gy.youmonst) /* undead or demon */
        || is_demon(raceptr(&gy.youmonst))
        || u.ualign.type <= A_CHAOTIC
        || Race_if(PM_DRAUGR) || Race_if(PM_VAMPIRE)) {
        int dice = ((u.ualign.type == A_NONE)
                    || Race_if(PM_DRAUGR)
                    || Race_if(PM_VAMPIRE)) ? 4 : 2;

        if (otmp->blessed) {
            pline("This burns like %s!", hliquid("acid"));
            exercise(A_CON, FALSE);
            if (ismnum(u.ulycn)) {
                boolean in_beast_form = (gy.youmonst.data
                                         == &mons[u.ulycn]);

                Your("affinity to %s disappears!",
                     makeplural(mons[u.ulycn].pmnames[NEUTRAL]));
                /* cure lycanthropy first: you_unwere() asks about it */
                set_ulycn(NON_PM);
                if (in_beast_form)
                    you_unwere(FALSE);
            }
            losehp(Maybe_Adjust_Phys(d(dice, 6), STRANGE_OBJECT),
                   "potion of holy water",
                   KILLED_BY_AN);
        } else if (otmp->cursed) {
            You_feel("quite proud of yourself.");
            healup(d(dice, 6), 0, 0, 0);
            if (ismnum(u.ulycn) && !Upolyd)
                you_were();
            exercise(A_CON, TRUE);
        }
    } else {
        if (otmp->blessed) {
            You_feel("full of awe.");
            make_sick(0L, (char *) 0, TRUE, SICK_ALL);
            exercise(A_WIS, TRUE);
            exercise(A_CON, TRUE);
            if (ismnum(u.ulycn))
                you_unwere(TRUE); /* "Purified" */
            /* make_confused(0L, TRUE); */
        } else {
            if (u.ualign.type == A_LAWFUL) {
                pline("This burns like %s!", hliquid("acid"));
                losehp(Maybe_Adjust_Phys(d(2, 6), STRANGE_OBJECT),
                       "potion of unholy water",
                       KILLED_BY_AN);
            } else
                You_feel("full of dread.");
            if (ismnum(u.ulycn) && !Upolyd)
                you_were();
            exercise(A_CON, FALSE);
        }
    }
}

staticfn void
peffect_booze(struct obj *otmp)
{
    gp.potion_unkn++;
    pline("Ooph!  This tastes like %s%s!",
          otmp->odiluted ? "watered down " : "",
          Hallucination ? "dandelion wine" : "liquid fire");
    if (!otmp->blessed) {
        /* booze hits harder if drinking on an empty stomach */
        make_confused(itimeout_incr(HConfusion, d(2 + u.uhs, 8)), FALSE);
    }
    /* the whiskey makes us feel better */
    if (!otmp->odiluted)
        healup(1, 0, FALSE, FALSE);
    u.uhunger += 10 * (2 + bcsign(otmp));
    newuhs(FALSE);
    exercise(A_WIS, FALSE);
    if (otmp->cursed) {
        You("pass out.");
        gm.multi = -rnd(15);
        gn.nomovemsg = "You awake with a headache.";
    }
}

staticfn void
peffect_enlightenment(struct obj *otmp)
{
    if (otmp->cursed) {
        gp.potion_unkn++;
        You("have an uneasy feeling...");
        exercise(A_WIS, FALSE);
    } else {
        if (otmp->blessed) {
            (void) adjattrib(A_INT, 1, FALSE);
            (void) adjattrib(A_WIS, 1, FALSE);
        }
        do_enlightenment_effect();
    }
}

staticfn void
peffect_invisibility(struct obj *otmp)
{
    boolean is_spell = (otmp->oclass == SPBOOK_CLASS);

    /* spell cannot penetrate mummy wrapping */
    if (is_spell && BInvis && uarmc->otyp == MUMMY_WRAPPING) {
        You_feel("rather itchy under %s.", yname(uarmc));
        return;
    }
    if (Invis || Blind || BInvis) {
        gp.potion_nothing++;
    } else {
        self_invis_message();
    }
    /* never permanent; a blessed potion can last up to four times as
       long, a diluted one a little less */
    incr_itimeout(&HInvis, rn1(otmp->odiluted ? 7 : 15,
                               31 * (otmp->blessed ? rnd(4) : 1)));
    newsym(u.ux, u.uy); /* update position */
    if (otmp->cursed) {
        pline("For some reason, you feel your presence is known.");
        aggravate();
    }
}

staticfn void
peffect_see_invisible(struct obj *otmp)
{
    int msg = Invisible && !Blind;

    gp.potion_unkn++;
    if (otmp->cursed)
        pline("Yecch!  This tastes %s.",
              Hallucination ? "overripe" : "rotten");
    else
        pline(
              Hallucination
              ? "This tastes like 10%% real %s%s all-natural beverage."
              : "This tastes like %s%s.",
              otmp->odiluted ? "reconstituted " : "", fruitname(TRUE));
    if (otmp->otyp == POT_FRUIT_JUICE) {
        u.uhunger += (otmp->odiluted ? 5 : 10) * (2 + bcsign(otmp));
        newuhs(FALSE);
        return;
    }
    if (!otmp->cursed) {
        /* Tell them they can see again immediately, which
         * will help them identify the potion...
         */
        make_blinded(0L, TRUE);
    }
    /* never permanent; blessed doubles the time */
    incr_itimeout(&HSee_invisible,
                  rn1(otmp->odiluted ? 50 : 100, otmp->blessed ? 1500 : 750));
    set_mimic_blocking(); /* do special mimic handling */
    see_monsters();       /* see invisible monsters */
    newsym(u.ux, u.uy);   /* see yourself! */
    if (msg && !Blind) {  /* Blind possible if polymorphed */
        You("can see through yourself, but you are visible!");
        gp.potion_unkn--;
    }
}

staticfn void
peffect_paralysis(struct obj *otmp)
{
    if (Free_action) {
        You("stiffen momentarily.");
    } else {
        if (Levitation || Is_airlevel(&u.uz) || Is_waterlevel(&u.uz))
            You("are motionlessly suspended.");
        else if (u.usteed)
            You("are frozen in place!");
        else
            Your("%s are frozen to the %s!", makeplural(body_part(FOOT)),
                 surface(u.ux, u.uy));
        nomul(-(rn1(otmp->odiluted ? 5 : 10, 25 - 12 * bcsign(otmp))));
        gm.multi_reason = "frozen by a potion";
        gn.nomovemsg = You_can_move_again;
        exercise(A_DEX, FALSE);
    }
}

staticfn void
peffect_sleeping(struct obj *otmp)
{
    if (how_resistant(SLEEP_RES) == 100 || Free_action) {
        monstseesu(M_SEEN_SLEEP);
        You("yawn.");
    } else {
        You("suddenly fall asleep!");
        monstunseesu(M_SEEN_SLEEP);
        fall_asleep(-resist_reduce(rn1(otmp->odiluted ? 5 : 10,
                                       25 - 12 * bcsign(otmp)),
                                   SLEEP_RES), TRUE);
    }
}

staticfn int
peffect_monster_detection(struct obj *otmp)
{
    if (otmp->blessed) {
        int i, x, y;

        if (Detect_monsters)
            gp.potion_nothing++;
        gp.potion_unkn++;
        /* after a while, repeated uses become less effective */
        if ((HDetect_monsters & TIMEOUT) >= 300L)
            i = 1;
        else /* potion, or the spell cast at Skilled or better */
            i = rn2(otmp->odiluted ? 50 : 100) + 100;
        incr_itimeout(&HDetect_monsters, i);
        for (x = 1; x < COLNO; x++) {
            for (y = 0; y < ROWNO; y++) {
                if (levl[x][y].glyph == GLYPH_INVISIBLE) {
                    unmap_object(x, y);
                    newsym(x, y);
                }
                if (MON_AT(x, y))
                    gp.potion_unkn = 0;
            }
        }
        /* if swallowed or underwater, fall through to uncursed case */
        if (!u.uswallow && !Underwater) {
            see_monsters();
            if (gp.potion_unkn)
                You_feel("lonely.");
            return 0;
        }
    }
    if (monster_detect(otmp, 0))
        return 1; /* nothing detected */
    exercise(A_WIS, TRUE);
    return 0;
}

staticfn int
peffect_object_detection(struct obj *otmp)
{
    if (object_detect(otmp, 0))
        return 1; /* nothing detected */
    exercise(A_WIS, TRUE);
    return 0;
}

staticfn void
peffect_sickness(struct obj *otmp)
{
    pline("Yecch!  This stuff tastes like poison.");
    if (otmp->blessed) {
        pline("(But in fact it was mildly stale %s.)", fruitname(TRUE));
        if (!Role_if(PM_HEALER)) {
            /* NB: blessed otmp->fromsink is not possible */
            losehp(1, "mildly contaminated potion", KILLED_BY_AN);
        }
    } else {
        if (how_resistant(POISON_RES) == 100)
            pline("(But in fact it was biologically contaminated %s.)",
                  fruitname(TRUE));
        if (Role_if(PM_HEALER)) {
            monstseesu(M_SEEN_POISON);
            pline("Fortunately, you have been immunized.");
        } else {
            char contaminant[BUFSZ];
            int typ = rn2(A_MAX);

            Sprintf(contaminant, "%s%s",
                    (how_resistant(POISON_RES) == 100) ? "mildly " : "",
                    (otmp->fromsink) ? "contaminated tap water"
                    : "contaminated potion");
            if (!Fixed_abil) {
                poisontell(typ, FALSE);
                (void) adjattrib(typ,
                                 -(resist_reduce(rn1(4, 3), POISON_RES) + 1),
                                 1);
            }
            if (how_resistant(POISON_RES) < 100) {
                if (otmp->fromsink)
                    losehp(resist_reduce(rnd(10) + 5 * !!(otmp->cursed),
                                         POISON_RES),
                           contaminant, KILLED_BY);
                else
                    losehp(resist_reduce(rnd(10) + 5 * !!(otmp->cursed),
                                         POISON_RES),
                           contaminant, KILLED_BY_AN);
            } else {
                /* rnd loss is so that unblessed poorer than blessed */
                losehp(1 + rn2(2), contaminant,
                       (otmp->fromsink) ? KILLED_BY : KILLED_BY_AN);
            }
            exercise(A_CON, FALSE);
        }
    }
    if (Hallucination) {
        /* only a timed hallucination ends; the hallucinating option's
           permanent state stays */
        if (!u.uroleplay.hallu)
            You("are shocked back to your senses!");
        (void) make_hallucinated(0L, FALSE, 0L);
    }
}

staticfn void
peffect_drow_poison(struct obj *otmp)
{
    pline("Ugh!  This molasses tastes foul.");
    if (how_resistant(SLEEP_RES) == 100) {
        monstseesu(M_SEEN_SLEEP);
        pline_The("drow poison doesn't seem to affect you.");
    } else {
        You("lose consciousness.");
        losehp(resist_reduce(rnd(2), POISON_RES),
               xname(otmp), KILLED_BY_AN);
        fall_asleep(-resist_reduce(rn2(3) + 2, SLEEP_RES), TRUE);
    }
}

staticfn void
peffect_confusion(struct obj *otmp)
{
    if (!Confusion) {
        if (Hallucination) {
            pline("What a trippy feeling!");
            gp.potion_unkn++;
        } else
            pline("Huh, What?  Where am I?");
    } else
        gp.potion_nothing++;
    make_confused(itimeout_incr(HConfusion,
                                rn1(otmp->odiluted ? 4 : 7,
                                    16 - 8 * bcsign(otmp))),
                  FALSE);
}

staticfn void
peffect_gain_ability(struct obj *otmp)
{
    if (otmp->cursed) {
        pline("Ulch!  That potion tasted foul!");
        gp.potion_unkn++;
    } else if (Fixed_abil) {
        gp.potion_nothing++;
    } else {      /* If blessed, increase all; if not, try up to */
        int itmp; /* 6 times to find one which can be increased. */
        int ii, i = -1;   /* increment to 0 */
        for (ii = A_MAX; ii > 0; ii--) {
            i = (otmp->blessed ? i + 1 : rn2(A_MAX));
            /* only give "your X is already as high as it can get"
               message on last attempt (except blessed potions) */
            itmp = (otmp->blessed || ii == 1) ? 0 : -1;
            /* gainstr() gives inherently strong races a full gain roll */
            if (i == A_STR) {
                if (gainstr(otmp, 1, itmp) && !otmp->blessed)
                    break;
            } else {
                if (adjattrib(i, 1, itmp) && !otmp->blessed)
                    break;
            }
        }
    }
}

staticfn void
peffect_speed(struct obj *otmp)
{
    boolean is_speed = (otmp->otyp == POT_SPEED);

    /* skip when mounted; heal_legs() would heal steed's legs */
    if (is_speed && Wounded_legs && !otmp->cursed && !u.usteed) {
        heal_legs(0);
        gp.potion_unkn++;
        return;
    }

    speed_up(rn1(otmp->odiluted ? 5 : 10, 100 + 60 * bcsign(otmp)));

    /* non-cursed potion grants intrinsic speed */
    if (is_speed && !otmp->cursed && !(HFast & INTRINSIC)) {
        Your("quickness feels very natural.");
        HFast |= FROMOUTSIDE;
    }
}

staticfn void
peffect_blindness(struct obj *otmp)
{
    if (Blind || ((HBlinded || EBlinded) && BBlinded))
        gp.potion_nothing++;
    make_blinded(itimeout_incr(BlindedTimeout,
                               rn1(otmp->odiluted ? 100 : 200,
                                   250 - 125 * bcsign(otmp))),
                 (boolean) !Blind);
}

staticfn void
peffect_gain_level(struct obj *otmp)
{
    if (otmp->cursed) {
        boolean on_lvl_1 = (ledger_no(&u.uz) == 1);

        gp.potion_unkn++;
        /* once the Amulet of Yendor has been obtained (or the Idol of
           Moloch imbued for Infidels), rising up out of the sanctum is
           prohibited, even after dropping it */
        if (Is_sanctum(&u.uz) && achievement_recorded(ACH_AMUL)
            && (!Role_if(PM_INFIDEL) || u.uevent.uimbued_idol)) {
            You("have an uneasy feeling.");
            return;
        }
        /* revamped wizard's tower is also prohibited */
        if (On_W_tower_level(&u.uz)) {
            You("have an uneasy feeling.");
            return;
        }
        /* being in the presence of demon lords/princes can negate
           cursed potions of gain level most of the time */
        if (demons_prevent_u("rising up"))
            return;
        /* they went up a level */
        if (on_lvl_1 ? u.uhave.amulet : Can_rise_up(u.ux, u.uy, &u.uz)) {
            int newlev;
            d_level newlevel;

            if (on_lvl_1) {
                if (Role_if(PM_INFIDEL)) { /* omg no freebies */
                    You("have an uneasy feeling.");
                    return;
                }
                newlevel.dnum = astral_level.dnum;
                newlevel.dlevel = svd.dungeons[astral_level.dnum].entry_lev;
            } else {
                newlev = depth(&u.uz) - 1;
                get_level(&newlevel, newlev);
                if (on_level(&newlevel, &u.uz)) {
                    pline("It tasted bad.");
                    return;
                }
                /* while Cerberus lives, the effects of a cursed potion
                   of gain level are nullified in the Valley; killing
                   him restores the effect */
                if (Is_valley(&u.uz) && !u.uevent.ucerberus) {
                    You("have an uneasy feeling.");
                    return;
                }
            }
            You("rise up, through the %s!", ceiling(u.ux, u.uy));
            goto_level(&newlevel, FALSE, FALSE, FALSE);
        } else {
            You("have an uneasy feeling.");
        }
        return;
    }
    pluslvl(FALSE);
    /* blessed potions place you at a random spot in the
       middle of the new level instead of the low point */
    if (otmp->blessed)
        u.uexp = rndexp(TRUE);
}

staticfn void
peffect_healing(struct obj *otmp)
{
    You_feel("better.");
    healup((8 + d(4 + 2 * bcsign(otmp), 4)) / (otmp->odiluted ? 2 : 1),
           !otmp->cursed ? 1 : 0, !!otmp->blessed, !otmp->cursed);
    exercise(A_CON, TRUE);
}

staticfn void
peffect_extra_healing(struct obj *otmp)
{
    You_feel("much better.");
    healup((16 + d(4 + 2 * bcsign(otmp), 8)) / (otmp->odiluted ? 2 : 1),
           (otmp->blessed ? 5 : !otmp->cursed ? 2 : 0)
               / (otmp->odiluted ? 2 : 1),
           !otmp->cursed, TRUE);
    if (otmp->blessed && Withering) {
        set_itimeout(&HWithering, (long) 0);
        if (!Withering)
            You("are no longer withering away.");
    }
    (void) make_hallucinated(0L, TRUE, 0L);
    exercise(A_CON, TRUE);
    exercise(A_STR, TRUE);
    /* blessed potion also heals wounded legs unless riding (where leg
       wounds apply to the steed rather than to the hero) */
    if (Wounded_legs && (otmp->blessed && !u.usteed))
        heal_legs(0);
}

staticfn void
peffect_full_healing(struct obj *otmp)
{
    healup(otmp->odiluted ? 200 : 400,
           (4 + 4 * bcsign(otmp)) / (otmp->odiluted ? 2 : 1),
           !otmp->cursed, TRUE);
    You_feel("%s healed.",
             Upolyd ? (u.mh == u.mhmax ? "completely" : "mostly")
                    : (u.uhp == u.uhpmax ? "completely" : "mostly"));
    /* Restore one lost level if blessed and undiluted */
    if (otmp->blessed && !otmp->odiluted && u.ulevel < u.ulevelmax) {
        /* when multiple levels have been lost, drinking
           multiple potions will only get half of them back */
        u.ulevelmax -= 1;
        pluslvl(FALSE);
    }
    if (!otmp->cursed && Withering) {
        set_itimeout(&HWithering, (long) 0);
        disp.botl = TRUE;
        if (!Withering)
            You("are no longer withering away.");
    }
    (void) make_hallucinated(0L, TRUE, 0L);
    exercise(A_STR, TRUE);
    exercise(A_CON, TRUE);
    /* blessed potion heals wounded legs even when riding (so heals steed's
       legs--it's magic); uncursed potion heals hero's legs unless riding */
    if (Wounded_legs && (otmp->blessed || (!otmp->cursed && !u.usteed)))
        heal_legs(0);
}

staticfn void
peffect_levitation(struct obj *otmp)
{
    /*
     * BLevitation will be set if levitation is blocked due to being
     * inside rock (currently or formerly in phazing xorn form, perhaps)
     * but it doesn't prevent setting or incrementing Levitation timeout
     * (which will take effect after escaping from the rock if it hasn't
     * expired by then).
     */
    if (!Levitation && !BLevitation) {
        /* kludge to ensure proper operation of float_up() */
        set_itimeout(&HLevitation, 1L);
        float_up();
        /* This used to set timeout back to 0, then increment it below
           for blessed and uncursed effects.  But now we leave it so
           that cursed effect yields "you float down" on next turn.
           Blessed and uncursed get one extra turn duration. */
    } else /* already levitating, or can't levitate */
        gp.potion_nothing++;

    if (otmp->cursed) {
        stairway *stway;

        /* 'already levitating' used to block the cursed effect(s)
           aside from ~I_SPECIAL; it was not clear whether that was
           intentional; either way, it no longer does (as of 3.6.1) */
        HLevitation &= ~I_SPECIAL; /* can't descend upon demand */
        if (BLevitation) {
            ; /* rising via levitation is blocked */
        } else if ((stway = stairway_at(u.ux, u.uy)) != 0 && stway->up) {
            (void) doup();
            /* in case we're already Levitating, which would have
               resulted in incrementing 'nothing' */
            gp.potion_nothing = 0; /* not nothing after all */
        } else if (has_ceiling(&u.uz)) {
            int dmg = rnd(!uarmh ? 10 : !hard_helmet(uarmh) ? 6 : 3);

            You("hit your %s on the %s.", body_part(HEAD),
                ceiling(u.ux, u.uy));
            losehp(Maybe_Adjust_Phys(dmg, STRANGE_OBJECT),
                   "colliding with the ceiling",
                   KILLED_BY);
            gp.potion_nothing = 0; /* not nothing after all */
        }
    } else if (otmp->blessed) {
        /* at this point, timeout is already at least 1 */
        incr_itimeout(&HLevitation, rn1(otmp->odiluted ? 25 : 50, 250));
        /* can descend at will (stop levitating via '>') provided timeout
           is the only factor (ie, not also wearing Lev ring or boots) */
        HLevitation |= I_SPECIAL;
    } else /* timeout is already at least 1 */
        incr_itimeout(&HLevitation, rn1(otmp->odiluted ? 70 : 140, 10));

    if (Levitation && IS_SINK(levl[u.ux][u.uy].typ))
        spoteffects_in_place(FALSE);
    /* levitating blocks flying */
    float_vs_flight();
}

staticfn void
peffect_gain_energy(struct obj *otmp)
{
    int num;

    if (otmp->cursed)
        You_feel("lackluster.");
    else
        pline("Magical energies course through your body.");

    /* old: num = rnd(5) + 5 * otmp->blessed + 1;
     *      blessed:  +7..11 max & current (+9 avg)
     *      uncursed: +2.. 6 max & current (+4 avg)
     *      cursed:   -2.. 6 max & current (-4 avg)
     * new: (3.6.0)
     *      blessed:  +3..18 max (+10.5 avg), +9..54 current (+31.5 avg)
     *      uncursed: +2..12 max (+ 7   avg), +6..36 current (+21   avg)
     *      cursed:   -1.. 6 max (- 3.5 avg), -3..18 current (-10.5 avg)
     */
    num = d(otmp->blessed ? 3 : !otmp->cursed ? 2 : 1, 6)
          / (otmp->odiluted ? 2 : 1);
    if (otmp->cursed)
        num = -num; /* subtract instead of add when cursed */
    u.uenmax += num;
    if (u.uenmax > u.uenpeak)
        u.uenpeak = u.uenmax;
    else if (u.uenmax <= 0)
        u.uenmax = 0;
    u.uen += 3 * num;
    if (u.uen > u.uenmax)
        u.uen = u.uenmax;
    else if (u.uen <= 0)
        u.uen = 0;
    disp.botl = TRUE;
    exercise(A_WIS, TRUE);
}

staticfn void
peffect_oil(struct obj *otmp)
{
    boolean good_for_you = FALSE;

    if (otmp->lamplit) {
        if (likes_fire(gy.youmonst.data)) {
            pline("Ahh, a refreshing drink.");
            good_for_you = TRUE;
        } else {
            /*
             * Note: if poly'd into green slime, hero ought to take
             * extra damage, but drinking potions in that form isn't
             * possible so there's no need to try to handle that.
             */
            You("burn your %s.", body_part(FACE));
            /* fire damage */
            losehp(resist_reduce(d(2, 4), FIRE_RES) + d(1, 4),
                   "quaffing a burning potion of oil",
                   KILLED_BY);
        }
        /*
         * This is slightly iffy because the burning isn't being
         * spread across the body.  But the message is "the slime
         * that covers you burns away" and having that follow
         * "you burn your face" seems consistent enough.
         */
        burn_away_slime();
    } else if (otmp->cursed) {
        pline("This tastes like castor oil.");
    } else {
        pline("That was smooth!");
    }
    exercise(A_WIS, good_for_you);
}

staticfn void
peffect_acid(struct obj *otmp)
{
    if (Acid_resistance) {
        /* Not necessarily a creature who _likes_ acid */
        pline("This tastes %s.", Hallucination ? "tangy" : "sour");
        monstseesu(M_SEEN_ACID);
    } else {
        int dmg;

        pline("This burns%s!",
              otmp->blessed ? " a little" : otmp->cursed ? " a lot"
                                                         : " like acid");
        dmg = d(otmp->cursed ? 2 : 1, otmp->blessed ? 4 : 8)
              / (otmp->odiluted ? 2 : 1);
        losehp(Maybe_Adjust_Phys(dmg, STRANGE_OBJECT), "potion of acid",
               KILLED_BY_AN);
        exercise(A_CON, FALSE);
        monstunseesu(M_SEEN_ACID);
    }
    if (Stoned)
        fix_petrification();
    gp.potion_unkn++; /* holy/unholy water can burn like acid too */
}

staticfn void
peffect_polymorph(struct obj *otmp)
{
    You_feel("a little %s.", Hallucination ? "normal" : "strange");
    if (!Unchanging) {
        if (!otmp->blessed || (u.umonnum != u.umonster))
            polyself(POLY_NOFLAGS);
        else {
            polyself(POLY_CONTROLLED|POLY_LOW_CTRL);
            if (u.mtimedone && u.umonnum != u.umonster) {
                int tmp = rn2(15) + 10;

                u.mtimedone = min(u.mtimedone, tmp);
            }
        }
    }
}

staticfn void
peffect_blood(struct obj *otmp)
{
    /* potions of blood/vampire blood are a source of nutrition
       for vampires, and vampire blood can also heal vampires
       depending on its BUC status (akin to full healing potion
       when blessed, or regular healing with uncursed).
       Non-vampires drinking potions of blood can experience
       various outcomes */
    gp.potion_unkn++;
    u.uconduct.unvegan++;
    if (maybe_polyd(is_vampire(gy.youmonst.data), Race_if(PM_VAMPIRE))) {
        violated_vegetarian();
        if (otmp->cursed)
            pline("Yecch!  This %s.", Hallucination
                  ? "liquid could do with a good stir"
                  : "blood has congealed");
        else
            pline(Hallucination
                  ? "The %s liquid stirs memories of home."
                  : "The %sblood tastes delicious.",
                  otmp->odiluted ? "thinned " : "");
        if (!otmp->cursed) {
            if (otmp->otyp == POT_VAMPIRE_BLOOD)
                lesshungry((otmp->odiluted ? 1 : 2)
                           * (otmp->blessed ? 400 : 100));
            else /* regular blood */
                lesshungry((otmp->odiluted ? 1 : 2)
                           * (otmp->blessed ? 100 : 30));
        }
        if (otmp->otyp == POT_VAMPIRE_BLOOD) {
            if (otmp->blessed) {
                healup(otmp->odiluted ? 100 : 200, 0, FALSE, FALSE);
                You_feel("%s healed.",
                         Upolyd ? (u.mh == u.mhmax ? "completely"
                                                   : "mostly")
                                : (u.uhp == u.uhpmax ? "completely"
                                                     : "mostly"));
            } else if (otmp->cursed) {
                ; /* no healing */
            } else { /* uncursed */
                You_feel("better.");
                healup(d((otmp->odiluted ? 1 : 4), 4), 0, FALSE, FALSE);
            }
        }
    } else { /* not a vampire */
        if (otmp->otyp == POT_VAMPIRE_BLOOD) {
            /* fix conducts for potions of (vampire) blood -
               doesn't use violated_vegetarian() to prevent
               duplicated "you feel guilty" messages */
            u.uconduct.unvegetarian++;
            if (!Race_if(PM_VAMPIRE)) {
                if (u.ualign.type == A_LAWFUL || Role_if(PM_MONK)) {
                    You_feel(
                        "%sguilty about drinking such a vile liquid.",
                             Role_if(PM_MONK) ? "especially " : "");
                    u.ugangr++;
                    adjalign(-15);
                    record_abuse_event(-15, ABUSE_CANNIBALISM);
                } else if (u.ualign.type == A_NEUTRAL) {
                    You_feel("guilty.");
                    adjalign(-3);
                    record_abuse_event(-3, ABUSE_CANNIBALISM);
                }
                exercise(A_CON, FALSE);
            }
            if (Upolyd && Race_if(PM_VAMPIRE)) {
                if (!Unchanging)
                    rehumanize();
            } else if (!Unchanging) {
                boolean successful_polymorph = FALSE;

                if (!rn2(5)) {
                    if (otmp->blessed)
                        successful_polymorph
                            = polymon(!rn2(4) ? PM_VAMPIRE_ROYAL
                                              : PM_VAMPIRE_NOBLE);
                    else if (otmp->cursed)
                        successful_polymorph = polymon(PM_VAMPIRE_BAT);
                    else
                        successful_polymorph
                            = polymon(PM_VAMPIRE_SOVEREIGN);
                    if (successful_polymorph)
                        u.mtimedone = 3000;
                } else {
                    int dmg;

                    pline("Ugh.  That was utterly disgusting.");
                    dmg = d(otmp->cursed ? 2 : 1, otmp->blessed ? 4 : 8)
                          / (otmp->odiluted ? 4 : 1);
                    losehp(dmg, "potion of vampire blood",
                           KILLED_BY_AN);
                    exercise(A_CON, FALSE);
                }
            }
        } else {
            violated_vegetarian();
            pline("Ugh.  That was vile.");
            make_vomiting(Vomiting + d(10, 8), TRUE);
        }
    }
}

int
peffects(struct obj *otmp)
{
    switch (otmp->otyp) {
    case POT_RESTORE_ABILITY:
    case SPE_RESTORE_ABILITY:
        peffect_restore_ability(otmp);
        break;
    case POT_HALLUCINATION:
        peffect_hallucination(otmp);
        break;
    case POT_WATER:
        peffect_water(otmp);
        break;
    case POT_BOOZE:
        peffect_booze(otmp);
        break;
    case POT_ENLIGHTENMENT:
        peffect_enlightenment(otmp);
        break;
    case SPE_INVISIBILITY:
    case POT_INVISIBILITY:
        peffect_invisibility(otmp);
        break;
    case POT_SEE_INVISIBLE: /* tastes like fruit juice in Rogue */
    case POT_FRUIT_JUICE:
        peffect_see_invisible(otmp);
        break;
    case POT_PARALYSIS:
        peffect_paralysis(otmp);
        break;
    case POT_SLEEPING:
        peffect_sleeping(otmp);
        break;
    case POT_MONSTER_DETECTION:
    case SPE_DETECT_MONSTERS:
        if (peffect_monster_detection(otmp))
            return 1;
        break;
    case POT_OBJECT_DETECTION:
    case SPE_DETECT_TREASURE:
        if (peffect_object_detection(otmp))
            return 1;
        break;
    case POT_SICKNESS:
        peffect_sickness(otmp);
        break;
    case POT_DROW_POISON:
        peffect_drow_poison(otmp);
        break;
    case POT_CONFUSION:
        peffect_confusion(otmp);
        break;
    case POT_GAIN_ABILITY:
        peffect_gain_ability(otmp);
        break;
    case POT_SPEED:
    case SPE_HASTE_SELF:
        peffect_speed(otmp);
        break;
    case POT_BLINDNESS:
        peffect_blindness(otmp);
        break;
    case POT_GAIN_LEVEL:
        peffect_gain_level(otmp);
        break;
    case POT_HEALING:
        peffect_healing(otmp);
        break;
    case POT_EXTRA_HEALING:
        peffect_extra_healing(otmp);
        break;
    case POT_FULL_HEALING:
        peffect_full_healing(otmp);
        break;
    case POT_LEVITATION:
    case SPE_LEVITATION:
        peffect_levitation(otmp);
        break;
    case POT_GAIN_ENERGY: /* M. Stephenson */
        peffect_gain_energy(otmp);
        break;
    case POT_OIL: /* P. Winner */
        peffect_oil(otmp);
        break;
    case POT_ACID:
        peffect_acid(otmp);
        break;
    case POT_POLYMORPH:
        peffect_polymorph(otmp);
        break;
    case POT_BLOOD:
    case POT_VAMPIRE_BLOOD:
        peffect_blood(otmp);
        break;
    default:
        impossible("What a funny potion! (%u)", otmp->otyp);
        return 0;
    }
    return -1;
}

void
healup(int nhp, int nxtra, boolean curesick, boolean cureblind)
{
    if (nhp) {
        if (Upolyd) {
            u.mh += nhp;
            if (u.mh > u.mhmax)
                u.mh = (u.mhmax += nxtra);
        } else {
            u.uhp += nhp;
            if (u.uhp > u.uhpmax) {
                u.uhp = (u.uhpmax += nxtra);
                if (u.uhpmax > u.uhppeak)
                    u.uhppeak = u.uhpmax;
            }
        }
    }
    if (cureblind) {
        /* 3.6.1: it's debatable whether healing magic should clean off
           mundane 'dirt', but if it doesn't, blindness isn't cured */
        u.ucreamed = 0;
        make_blinded(0L, TRUE);
        /* heal deafness too */
        make_deaf(0L, TRUE);
    }
    if (curesick) {
        make_vomiting(0L, TRUE);
        make_sick(0L, (char *) 0, TRUE, SICK_ALL);
    }
    disp.botl = TRUE;
    return;
}

void
strange_feeling(struct obj *obj, const char *txt)
{
    if (flags.beginner || !txt)
        You("have a %s feeling for a moment, then it passes.",
            Hallucination ? "normal" : "strange");
    else
        pline1(txt);

    if (!obj) /* e.g., crystal ball finds no traps */
        return;

    if (obj->dknown)
        trycall(obj);

    useup(obj);
}

static const char *bottlenames[] = { "bottle", "phial", "flagon", "carafe",
                              "flask",  "jar",   "vial" };
static const char *hbottlenames[] = {
    "jug", "pitcher", "barrel", "tin", "bag", "box", "glass", "beaker",
    "tumbler", "vase", "flowerpot", "pan", "thingy", "mug", "teacup",
    "teapot", "keg", "bucket", "thermos", "amphora", "wineskin", "parcel",
    "bowl", "ampoule"
};

const char *
bottlename(void)
{
    if (Hallucination)
        return ROLL_FROM(hbottlenames);
    else
        return ROLL_FROM(bottlenames);
}

/* handle item dipped into water potion or steed saddle splashed by same */
staticfn boolean
H2Opotion_dip(
    struct obj *potion,    /* water */
    struct obj *targobj,   /* item being dipped into the water */
    boolean useeit,        /* will hero see the glow/aura? */
    const char *objphrase) /* "Your widget glows" or "Steed's saddle glows" */
{
    void (*func)(struct obj *) = (void (*)(struct obj *)) 0;
    const char *glowcolor = 0;
#define COST_alter (-2)
#define COST_none (-1)
    int costchange = COST_none;
    boolean altfmt = FALSE, res = FALSE;

    if (!potion || potion->otyp != POT_WATER)
        return FALSE;

    if (potion->blessed) {
        if (targobj->cursed) {
            func = uncurse;
            glowcolor = NH_AMBER;
            costchange = COST_UNCURS;
        } else if (!targobj->blessed) {
            func = bless;
            glowcolor = NH_LIGHT_BLUE;
            costchange = COST_alter;
            altfmt = TRUE; /* "with a <color> aura" */
        }
    } else if (potion->cursed) {
        if (targobj->blessed) {
            func = unbless;
            glowcolor = "brown";
            costchange = COST_UNBLSS;
        } else if (!targobj->cursed) {
            func = curse;
            glowcolor = NH_BLACK;
            costchange = COST_alter;
            altfmt = TRUE;
        }
    } else {
        /* dipping into uncursed water; carried() check skips steed saddle */
        if (carried(targobj)) {
            gm.mentioned_water = FALSE; /* water_damage() might set this */
            if (water_damage(targobj, 0, TRUE) != ER_NOTHING)
                res = TRUE;
            if (gm.mentioned_water)
                makeknown(POT_WATER);
            gm.mentioned_water = FALSE;
        }
    }
    if (func) {
        /* give feedback before altering the target object;
           this used to set obj->bknown even when not seeing
           the effect; now hero has to see the glow, and bknown
           is cleared instead of set if perception is distorted */
        if (useeit) {
            glowcolor = hcolor(glowcolor);
            if (altfmt)
                pline("%s with %s aura.", objphrase, an(glowcolor));
            else
                pline("%s %s.", objphrase, glowcolor);
            iflags.last_msg = PLNMSG_OBJ_GLOWS;
            targobj->bknown = !Hallucination;
        } else {
            /* didn't see what happened:  forget the BUC state if that was
               known unless the bless/curse state of the water is known;
               without this, hero would know the new state even without
               seeing the glow; priest[ess] will immediately relearn it */
            if (!potion->bknown || !potion->dknown)
                targobj->bknown = 0;
            /* [should the bknown+dknown exception require that water
               be discovered or at least named?] */
        }
        /* potions of water are the only shop goods whose price depends
           on their curse/bless state */
        if (targobj->unpaid && targobj->otyp == POT_WATER) {
            if (costchange == COST_alter)
                /* added blessing or cursing; update shop
                   bill to reflect item's new higher price */
                alter_cost(targobj, 0L);
            else if (costchange != COST_none)
                /* removed blessing or cursing; you
                   degraded it, now you'll have to buy it... */
                costly_alteration(targobj, costchange);
        }
        /* finally, change curse/bless state */
        (*func)(targobj);
        res = TRUE;
    }
    return res;
#undef COST_alter
#undef COST_none
}

/* used when blessed or cursed scroll of light interacts with artifact light;
   if the lit object (Sunsword or gold dragon scales/mail) doesn't resist,
   treat like dipping it in holy or unholy water (BUC change, glow message) */
void
impact_arti_light(
    struct obj *obj, /* wielded Sunsword or worn gold dragon scales/mail */
    boolean worsen,  /* True: lower BUC state unless already cursed;
                      * False: raise BUC state unless already blessed */
    boolean seeit)   /* True: give "<obj> glows <color>" message */
{
    struct obj *otmp;

    /* if already worst/best BUC it can be, or if it resists, do nothing */
    if ((worsen ? obj->cursed : obj->blessed) || obj_resists(obj, 25, 75))
        return;

    /* curse() and bless() take care of maybe_adjust_light() */
    otmp = mksobj(POT_WATER, TRUE, FALSE);
    if (worsen)
        curse(otmp);
    else
        bless(otmp);
    H2Opotion_dip(otmp, obj, seeit, seeit ? Yobjnam2(obj, "glow") : "");
    dealloc_obj(otmp);
#if 0   /* defer this until caller has used up the scroll so it won't be
         * visible; player was told that it disappeared as hero read it */
    if (carried(obj)) /* carried() will always be True here */
        update_inventory();
#endif
    return;
}

/* potion obj hits monster mon, which might be youmonst; obj always used up */
void
potionhit(struct monst *mon, struct obj *obj, int how)
{
    const char *botlnam = bottlename();
    boolean isyou = (mon == &gy.youmonst);
    int distance, tx, ty;
    struct obj *saddle = (struct obj *) 0;
    struct obj *barding = (struct obj *) 0;
    boolean hit_saddle = FALSE, hit_barding = FALSE,
            your_fault = (how <= POTHIT_HERO_THROW);

    if (isyou) {
        tx = u.ux, ty = u.uy;
        distance = 0;
        pline_The("%s crashes on your %s and breaks into shards.", botlnam,
                  body_part(HEAD));
        losehp(Maybe_Adjust_Phys(rnd(2), STRANGE_OBJECT),
               (how == POTHIT_OTHER_THROW) ? "propelled potion" /* scatter */
                                           : "thrown potion",
               KILLED_BY_AN);
    } else {
        tx = mon->mx, ty = mon->my;
        /* a hit gives a mimic away, even with a potion that doesn't anger
           it; as in wakeup(), a monster posing as another keeps that up */
        if (M_AP_TYPE(mon) == M_AP_FURNITURE
            || M_AP_TYPE(mon) == M_AP_OBJECT)
            seemimic(mon);
        /* sometimes it hits the saddle */
        if (((mon->misc_worn_check & W_SADDLE)
             && (saddle = which_armor(mon, W_SADDLE)))
            && (!rn2(10)
                || (obj->otyp == POT_WATER
                    && ((rnl(10) > 7 && obj->cursed)
                        || (rnl(10) < 4 && obj->blessed) || !rn2(3)))))
            hit_saddle = TRUE;
        /* same chance for hitting barding */
        if (((mon->misc_worn_check & W_BARDING)
             && (barding = which_armor(mon, W_BARDING)))
            && (!rn2(10)
                || (obj->otyp == POT_WATER
                    && ((rnl(10) > 7 && obj->cursed)
                        || (rnl(10) < 4 && obj->blessed) || !rn2(3)))))
            hit_barding = TRUE;
        distance = distu(tx, ty);
        if (!cansee(tx, ty)) {
            Soundeffect(se_potion_crash_and_break, 60);
            pline("Crash!");
        } else {
            char *mnam = mon_nam(mon);
            char buf[BUFSZ];

            if (hit_saddle && saddle) {
                Sprintf(buf, "%s saddle",
                        s_suffix(x_monnam(mon, ARTICLE_THE, (char *) 0,
                                          (SUPPRESS_IT | SUPPRESS_SADDLE
                                           | SUPPRESS_BARDING),
                                          FALSE)));
            } else if (hit_barding && barding) {
                Sprintf(buf, "%s barding",
                        s_suffix(x_monnam(mon, ARTICLE_THE, (char *) 0,
                                          (SUPPRESS_IT | SUPPRESS_SADDLE
                                           | SUPPRESS_BARDING),
                                          FALSE)));
            } else if (has_head(mon->data)) {
                Sprintf(buf, "%s %s", s_suffix(mnam),
                        (gn.notonhead ? "body" : "head"));
            } else {
                Strcpy(buf, mnam);
            }
            Soundeffect(se_potion_crash_and_break, 60);
            pline_The("%s crashes on %s and breaks into shards.", botlnam,
                      buf);
        }
        if (rn2(5) && mon->mhp > 1 && !hit_saddle && !hit_barding)
            (void) damage_mon(mon, 1, AD_PHYS, your_fault);
    }

    /* oil doesn't instantly evaporate; neither does a saddle/barding hit */
    if (obj->otyp != POT_OIL && !hit_saddle && !hit_barding && cansee(tx, ty))
        pline("%s.", Tobjnam(obj, "evaporate"));

    if (isyou) {
        switch (obj->otyp) {
        case POT_OIL:
            if (obj->lamplit) {
                explode_oil(obj, u.ux, u.uy, your_fault);
            } else {
                pline("Yuck!  You're covered in oil!");
                if (!Glib)
                    make_glib(rn1(5, 5));
                if (obj->dknown)
                    makeknown(POT_OIL);
            }
            break;
        case POT_POLYMORPH:
            You_feel("a little %s.", Hallucination ? "normal" : "strange");
            if (!Unchanging && !Antimagic)
                polyself(POLY_NOFLAGS);
            else if (Antimagic)
                /* watchers learn it won't work on you */
                monstseesu(M_SEEN_MAGR);
            break;
        case POT_ACID:
            if (!Acid_resistance) {
                int dmg;

                pline("This burns%s!",
                      obj->blessed ? " a little"
                                   : obj->cursed ? " a lot" : "");
                dmg = d(obj->cursed ? 2 : 1, obj->blessed ? 4 : 8);
                losehp(Maybe_Adjust_Phys(dmg, STRANGE_OBJECT),
                       "potion of acid", KILLED_BY_AN);
                monstunseesu(M_SEEN_ACID);
            } else {
                monstseesu(M_SEEN_ACID);
            }
            break;
        case POT_HALLUCINATION:
            /* its vapors (potionbreathe(), below) give it away */
            if (!Halluc_resistance)
                makeknown(POT_HALLUCINATION);
            break;
        }
    } else if (hit_saddle && saddle) {
        char *mnam, buf[BUFSZ], saddle_glows[BUFSZ];
        boolean affected = FALSE;
        boolean useeit = !Blind && canseemon(mon) && cansee(tx, ty);

        mnam = x_monnam(mon, ARTICLE_THE, (char *) 0,
                        (SUPPRESS_IT | SUPPRESS_SADDLE | SUPPRESS_BARDING),
                        FALSE);
        Sprintf(buf, "%s", upstart(s_suffix(mnam)));

        switch (obj->otyp) {
        case POT_WATER:
            Snprintf(saddle_glows, sizeof(saddle_glows), "%s %s",
                     buf, aobjnam(saddle, "glow"));
            affected = H2Opotion_dip(obj, saddle, useeit, saddle_glows);
            break;
        case POT_POLYMORPH:
            /* Do we allow the saddle to polymorph? */
            break;
        }
        if (useeit && !affected)
            pline("%s %s wet.", buf, aobjnam(saddle, "get"));
    } else if (hit_barding && barding) {
        char *mnam, buf[BUFSZ], barding_glows[BUFSZ];
        boolean affected = FALSE;
        boolean useeit = !Blind && canseemon(mon) && cansee(tx, ty);

        mnam = x_monnam(mon, ARTICLE_THE, (char *) 0,
                        (SUPPRESS_IT | SUPPRESS_SADDLE | SUPPRESS_BARDING),
                        FALSE);
        Sprintf(buf, "%s", upstart(s_suffix(mnam)));

        switch (obj->otyp) {
        case POT_WATER:
            Snprintf(barding_glows, sizeof(barding_glows), "%s %s",
                     buf, aobjnam(barding, "glow"));
            affected = H2Opotion_dip(obj, barding, useeit, barding_glows);
            break;
        case POT_POLYMORPH:
            /* Do we allow barding to polymorph? */
            break;
        }
        if (useeit && !affected)
            pline("%s %s wet.", buf, aobjnam(barding, "get"));
    } else {
        boolean angermon = your_fault, cureblind = FALSE;

        switch (obj->otyp) {
        case POT_FULL_HEALING:
            cureblind = TRUE;
            if (mon->msick || mon->mdiseased) {
                if (canseemon(mon))
                    pline_mon(mon, "%s is no longer ill.", Monnam(mon));
                mon->msick = mon->mdiseased = 0;
            }
            if (mon->mwither) {
                if (canseemon(mon))
                    pline_mon(mon, "%s is no longer withering away.",
                              Monnam(mon));
                mon->mwither = 0;
            }
            FALLTHROUGH;
            /*FALLTHRU*/
        case POT_EXTRA_HEALING:
            if (!obj->cursed) {
                cureblind = TRUE;
                if (mon->msick || mon->mdiseased) {
                    if (canseemon(mon))
                        pline_mon(mon, "%s is no longer ill.", Monnam(mon));
                    mon->msick = mon->mdiseased = 0;
                }
                if (mon->mwither) {
                    if (canseemon(mon))
                        pline_mon(mon, "%s is no longer withering away.",
                                  Monnam(mon));
                    mon->mwither = 0;
                }
            }
            FALLTHROUGH;
            /*FALLTHRU*/
        case POT_HEALING:
            if (obj->blessed) {
                cureblind = TRUE;
                if (mon->msick || mon->mdiseased) {
                    if (canseemon(mon))
                        pline_mon(mon, "%s is no longer ill.", Monnam(mon));
                    mon->msick = mon->mdiseased = 0;
                }
                if (mon->mwither) {
                    if (canseemon(mon))
                        pline_mon(mon, "%s is no longer withering away.",
                                  Monnam(mon));
                    mon->mwither = 0;
                }
            }
            if (mon->data == &mons[PM_PESTILENCE])
                goto do_illness;
            FALLTHROUGH;
            /*FALLTHRU*/
        case POT_GAIN_ABILITY:
 do_healing:
            angermon = FALSE;
            if (mon->mhp < mon->mhpmax) {
                healmon(mon, mon->mhpmax, 0);
                if (canseemon(mon))
                    pline("%s looks sound and hale again.", Monnam(mon));
            }
            if (cureblind)
                mcureblindness(mon, canseemon(mon));
            break;
        case POT_RESTORE_ABILITY:
            angermon = FALSE;
            if (mon->mcan) {
                mon->mcan = 0;
                if (canseemon(mon))
                    pline_mon(mon, "%s looks revitalized.", Monnam(mon));
            }
            break;
        case POT_SICKNESS:
            if (mon->data == &mons[PM_PESTILENCE])
                goto do_healing;
            if (dmgtype(mon->data, AD_DISE)
                /* won't happen, see prior goto */
                || dmgtype(mon->data, AD_PEST)
                /* most common case */
                || resists_poison(mon) || defended(mon, AD_DRST)) {
                if (canseemon(mon))
                    pline("%s looks unharmed.", Monnam(mon));
                break;
            }
 do_illness:
            if (mon->mhp > 2) {
                mon->mhp /= 2;
                if (canseemon(mon))
                    pline("%s looks rather ill.", Monnam(mon));
            }
            break;
        case POT_DROW_POISON:
            /* wakeup() doesn't rouse victims of temporary sleep */
            if (sleep_monst(mon, rn2(3) + 2, POTION_CLASS)) {
                pline("%s loses consciousness.", Monnam(mon));
                slept_monst(mon);
            }
            break;
        case POT_CONFUSION:
        case POT_BOOZE:
        case POT_HALLUCINATION:
            if (!resist(mon, POTION_CLASS, 0, NOTELL))
                mon->mconf = TRUE;
            break;
        case POT_INVISIBILITY: {
            boolean sawit = canspotmon(mon),
                    cursed_potion = obj->cursed ? TRUE : FALSE;

            angermon = mon->minvis && cursed_potion;
            mon_set_minvis(mon, cursed_potion);
            if (sawit && !canspotmon(mon)) {
                if (cansee(mon->mx, mon->my))
                    map_invisible(mon->mx, mon->my);
            } else if (sawit && cursed_potion) {
                pline("%s briefly seems to be transparent.", Monnam(mon));
                /* see use_misc(muse.c) for comment about map_invisible() */
            } else if (!sawit && canspotmon(mon)) {
                /* if an invisible mon glyph was present, mon_set_minvis()'s
                   newsym() has gotten rid of it */
                pline("%s appears!", Monnam(mon));
            }
            break;
        }
        case POT_SLEEPING:
            /* wakeup() doesn't rouse victims of temporary sleep */
            if (sleep_monst(mon, rnd(12), POTION_CLASS)) {
                pline("%s falls asleep.", Monnam(mon));
                slept_monst(mon);
            }
            break;
        case POT_PARALYSIS:
            if (has_free_action(mon)) {
                pline("%s stiffens momentarily.", Monnam(mon));
                break;
            } else if (mon->mcanmove) {
                /* effect will last 3-24 turns, or 1-12 turns if diluted */
                paralyze_monst(mon, rnd(obj->odiluted ? 12 : 22)
                               + (obj->odiluted ? 0 : 2));
            }
            break;
        case POT_SPEED:
            angermon = FALSE;
            mon_adjust_speed(mon, 1, obj);
            break;
        case POT_BLINDNESS:
            if (haseyes(mon->data) && !mon_perma_blind(mon)) {
                int btmp = 64 + rn2(32)
                            + rn2(32) * !resist(mon, POTION_CLASS, 0, NOTELL);

                btmp += mon->mblinded;
                mon->mblinded = min(btmp, 127);
                mon->mcansee = 0;
            }
            break;
        case POT_WATER:
            if (mon_hates_blessings(mon) /* undead or demon */
                || is_were(mon->data) || is_vampshifter(mon)
                || racial_zombie(mon) || racial_vampire(mon)) {
                if (obj->blessed) {
                    pline("%s %s in pain!", Monnam(mon),
                          is_silent(mon->data) ? "writhes" : "shrieks");
                    if (!is_silent(mon->data))
                        wake_nearto(tx, ty, mon->data->mlevel * 10);
                    if (damage_mon(mon, d(2, 6), AD_ACID, your_fault)) {
                        if (your_fault)
                            killed(mon);
                        else
                            monkilled(mon, "", AD_ACID);
                    } else if (is_were(mon->data) && !is_human(mon->data)
                               /* a weredemon's base form is the demon */
                               && !is_demon(mon->data))
                        new_were(mon); /* revert to base form */
                } else if (obj->cursed) {
                    angermon = FALSE;
                    if (canseemon(mon))
                        pline("%s looks healthier.", Monnam(mon));
                    healmon(mon, d(2, 6), 0);
                    if (is_were(mon->data)
                        && (is_human(mon->data) || is_demon(mon->data))
                        && !Protection_from_shape_changers)
                        new_were(mon); /* transform into beast */
                }
            } else if (mon->data == &mons[PM_GREMLIN]) {
                angermon = FALSE;
                (void) split_mon(mon, (struct monst *) 0);
            } else if (mon->data == &mons[PM_IRON_GOLEM]) {
                if (canseemon(mon))
                    pline("%s rusts.", Monnam(mon));
                if (damage_mon(mon, d(1, 6), AD_PHYS, your_fault)) {
                    if (your_fault)
                        killed(mon);
                    else
                        monkilled(mon, "", AD_PHYS);
                }
            }
            break;
        case POT_OIL:
            if (obj->lamplit)
                explode_oil(obj, tx, ty, your_fault);
            break;
        case POT_ACID:
            if (!(resists_acid(mon) || defended(mon, AD_ACID))
                && !resist(mon, POTION_CLASS, 0, NOTELL)) {
                pline("%s %s in pain!", Monnam(mon),
                      is_silent(mon->data) ? "writhes" : "shrieks");
                if (!is_silent(mon->data))
                    wake_nearto(tx, ty, mon->data->mlevel * 10);
                if (damage_mon(mon, d(obj->cursed ? 2 : 1,
                                      obj->blessed ? 4 : 8),
                               AD_ACID, your_fault)) {
                    if (your_fault)
                        killed(mon);
                    else
                        monkilled(mon, "", AD_ACID);
                }
            }
            break;
        case POT_POLYMORPH:
            (void) bhitm(mon, obj);
            break;
        /*
        case POT_GAIN_LEVEL:
        case POT_LEVITATION:
        case POT_FRUIT_JUICE:
        case POT_MONSTER_DETECTION:
        case POT_OBJECT_DETECTION:
            break;
        */
        }
        /* target might have been killed */
        if (!DEADMONSTER(mon)) {
            if (angermon)
                wakeup(mon, TRUE);
            else
                mon->msleeping = 0;
        }
    }

    /* Note: potionbreathe() does its own docall() */
    if ((distance == 0 || (distance < 3 && !rn2((1+ACURR(A_DEX))/2)))
        && (!Breathless_nomagic || haseyes(gy.youmonst.data)))
        potionbreathe(obj);
    else if (obj->dknown && cansee(tx, ty))
        trycall(obj);

    if (*u.ushops && obj->unpaid) {
        /* the shopkeeper whose bill it is on; on a square two shops
           share, the first shop listed there may be the other one */
        struct monst *shkp = find_objowner(obj, u.ux, u.uy);

        /* neither of the first two cases should be able to happen;
           only the hero should ever have an unpaid item, and only
           when inside a tended shop */
        if (!shkp) /* if shkp was killed, unpaid ought to cleared already */
            obj->unpaid = 0;
        else if (svc.context.mon_moving) /* obj thrown by monster */
            subfrombill(obj, shkp);
        else /* obj thrown by hero */
            (void) stolen_value(obj, u.ux, u.uy, (boolean) shkp->mpeaceful,
                                FALSE);
    }
    obfree(obj, (struct obj *) 0);
}

/* vapors are inhaled or get in your eyes */
void
potionbreathe(struct obj *obj)
{
    int i, ii, isdone, kn = 0;
    boolean cureblind = FALSE;
    unsigned already_in_use = obj->in_use;

    /* potion of unholy water might be wielded; prevent
       you_were() -> drop_weapon() from dropping it so that it
       remains in inventory where our caller expects it to be */
    obj->in_use = 1;

    /* wearing a wet towel protects both eyes and breathing, even when
       the breath effect might be beneficial; we still pass down to the
       naming opportunity in case potion was thrown at hero by a monster */
    switch (Half_gas_damage ? TOWEL : obj->otyp) {
    case TOWEL:
        pline("Some vapor passes harmlessly around you.");
        break;
    case POT_RESTORE_ABILITY:
    case POT_GAIN_ABILITY:
        if (obj->cursed) {
            if (!Breathless_nomagic) {
                pline("Ulch!  That potion smells terrible!");
            } else if (haseyes(gy.youmonst.data)) {
                const char *eyes = body_part(EYE);

                if (eyecount(gy.youmonst.data) != 1)
                    eyes = makeplural(eyes);
                Your("%s %s!", eyes, vtense(eyes, "sting"));
            }
            break;
        } else {
            i = rn2(A_MAX); /* start at a random point */
            for (isdone = ii = 0; !isdone && ii < A_MAX; ii++) {
                if (ABASE(i) < AMAX(i)) {
                    ABASE(i)++;
                    /* only first found if not blessed */
                    isdone = !(obj->blessed);
                    disp.botl = TRUE;
                }
                if (++i >= A_MAX)
                    i = 0;
            }
        }
        break;
    case POT_FULL_HEALING:
        if (Upolyd && u.mh < u.mhmax)
            u.mh++, disp.botl = TRUE;
        if (u.uhp < u.uhpmax)
            u.uhp++, disp.botl = TRUE;
        cureblind = TRUE;
        FALLTHROUGH;
        /*FALLTHRU*/
    case POT_EXTRA_HEALING:
        if (Upolyd && u.mh < u.mhmax)
            u.mh++, disp.botl = TRUE;
        if (u.uhp < u.uhpmax)
            u.uhp++, disp.botl = TRUE;
        if (!obj->cursed)
            cureblind = TRUE;
        FALLTHROUGH;
        /*FALLTHRU*/
    case POT_HEALING:
        if (Upolyd && u.mh < u.mhmax)
            u.mh++, disp.botl = TRUE;
        if (u.uhp < u.uhpmax)
            u.uhp++, disp.botl = TRUE;
        if (obj->blessed)
            cureblind = TRUE;
        if (cureblind) {
            make_blinded(0L, !u.ucreamed);
            make_deaf(0L, TRUE);
        }
        exercise(A_CON, TRUE);
        break;
    case POT_SICKNESS:
        if (!Role_if(PM_HEALER)) {
            if (Upolyd) {
                if (u.mh <= 5)
                    u.mh = 1;
                else
                    u.mh -= 5;
            } else {
                if (u.uhp <= 5)
                    u.uhp = 1;
                else
                    u.uhp -= 5;
            }
            disp.botl = TRUE;
            exercise(A_CON, FALSE);
        }
        break;
    case POT_DROW_POISON:
        kn++;
        if (how_resistant(SLEEP_RES) < 100) {
            int dur = resist_reduce(rnd(3), SLEEP_RES);

            You_feel("rather tired.");
            /* partial resistance can cut the nap to nothing; skip it
               then rather than leave a stale wake-up message behind */
            if (dur > 0) {
                nomul(-dur);
                gm.multi_reason = "sleeping off poisonous fumes";
                gn.nomovemsg = You_can_move_again;
            }
            exercise(A_DEX, FALSE);
        } else {
            monstseesu(M_SEEN_SLEEP);
            pline_The("drow poison doesn't seem to affect you.");
        }
        break;
    case POT_HALLUCINATION: {
        boolean not_affected = Blind
                               || u.umonnum == PM_BLACK_LIGHT
                               || u.umonnum == PM_VIOLET_FUNGUS
                               || dmgtype(gy.youmonst.data, AD_STUN);

        if (!not_affected) {
            boolean chg = FALSE;

            if (!Hallucination)
                chg = make_hallucinated(HHallucination + (long) rn1(10, 5),
                                        FALSE, 0L);
            You("%s.", chg ? "are freaked out"
                           : "have a momentary vision,"
                             " but are otherwise unaffected");
        }
        break;
    }
    case POT_CONFUSION:
    case POT_BOOZE:
        if (!Confusion)
            You_feel("somewhat dizzy.");
        make_confused(itimeout_incr(HConfusion, rnd(5)), FALSE);
        break;
    case POT_INVISIBILITY:
        if (!Blind && !Invis) {
            kn++;
            pline("For an instant you %s!",
                  See_invisible ? "could see right through yourself"
                                : "couldn't see yourself");
        }
        break;
    case POT_PARALYSIS:
        kn++;
        if (!Free_action) {
            pline("%s seems to be holding you.", Something);
            nomul(-rnd(5));
            gm.multi_reason = "frozen by a potion";
            gn.nomovemsg = You_can_move_again;
            exercise(A_DEX, FALSE);
        } else
            You("stiffen momentarily.");
        break;
    case POT_SLEEPING:
        kn++;
        if (!Free_action && how_resistant(SLEEP_RES) < 100) {
            int dur = resist_reduce(rnd(5), SLEEP_RES);

            You_feel("rather tired.");
            /* as for drow poison above */
            if (dur > 0) {
                nomul(-dur);
                gm.multi_reason = "sleeping off a magical draught";
                gn.nomovemsg = You_can_move_again;
            }
            exercise(A_DEX, FALSE);
        } else {
            You("yawn.");
            monstseesu(M_SEEN_SLEEP);
        }
        break;
    case POT_SPEED:
        if (!Fast && !Slow)
            Your("knees seem more flexible now.");
        incr_itimeout(&HFast, rnd(5));
        exercise(A_DEX, TRUE);
        break;
    case POT_BLINDNESS:
        if (!Blind && !Unaware) {
            kn++;
            pline("It suddenly gets dark.");
        }
        make_blinded(itimeout_incr(BlindedTimeout, rnd(5)), FALSE);
        if (!Blind && !Unaware)
            Your1(vision_clears);
        break;
    case POT_WATER:
        if (u.umonnum == PM_GREMLIN) {
            (void) split_mon(&gy.youmonst, (struct monst *) 0);
        } else if (ismnum(u.ulycn)) {
            /* vapor from [un]holy water will trigger
               transformation but won't cure lycanthropy */
            if (obj->blessed && gy.youmonst.data == &mons[u.ulycn])
                you_unwere(FALSE);
            else if (obj->cursed && !Upolyd)
                you_were();
        }
        break;
    case POT_ACID:
    case POT_POLYMORPH:
        exercise(A_CON, FALSE);
        break;
    case POT_BLOOD:
    case POT_VAMPIRE_BLOOD:
        if (maybe_polyd(is_vampire(gy.youmonst.data),
                        Race_if(PM_VAMPIRE))) {
            kn++;
            exercise(A_WIS, FALSE);
            You_feel("a %ssense of loss.",
                     obj->otyp == POT_VAMPIRE_BLOOD ? "terrible " : "");
        } else {
            exercise(A_CON, FALSE);
        }
        break;
    /*
    case POT_GAIN_LEVEL:
    case POT_GAIN_ENERGY:
    case POT_LEVITATION:
    case POT_FRUIT_JUICE:
    case POT_MONSTER_DETECTION:
    case POT_OBJECT_DETECTION:
    case POT_OIL:
        break;
     */
    }

    if (!already_in_use)
        obj->in_use = 0;
    /* note: no obfree() -- that's our caller's responsibility */
    if (obj->dknown) {
        if (kn)
            makeknown(obj->otyp);
        else
            trycall(obj);
    }
    return;
}

/* potion alchemy combinations */
const struct potion_alchemy potion_fusions[] = {
    /* extra healing */
    { POT_EXTRA_HEALING, POT_HEALING, POT_SPEED,               1 },
    { POT_EXTRA_HEALING, POT_HEALING, POT_GAIN_LEVEL,          1 },
    { POT_EXTRA_HEALING, POT_HEALING, POT_GAIN_ENERGY,         1 },
    /* full healing */
    { POT_FULL_HEALING,  POT_EXTRA_HEALING, POT_GAIN_LEVEL,    1 },
    { POT_FULL_HEALING,  POT_EXTRA_HEALING, POT_GAIN_ENERGY,   1 },
    /* gain ability */
    { POT_GAIN_ABILITY,  POT_FULL_HEALING, POT_GAIN_LEVEL,     1 },
    { POT_GAIN_ABILITY,  POT_FULL_HEALING, POT_GAIN_ENERGY,    1 },
    /* see invisible */
    { POT_SEE_INVISIBLE, POT_GAIN_ENERGY, POT_FRUIT_JUICE,     1 },
    { POT_SEE_INVISIBLE, POT_GAIN_LEVEL, POT_FRUIT_JUICE,      1 },
    /* booze */
    { POT_BOOZE,         POT_FRUIT_JUICE, POT_ENLIGHTENMENT,   1 },
    { POT_BOOZE,         POT_FRUIT_JUICE, POT_SPEED,           1 },
    /* confusion */
    { POT_CONFUSION,     POT_ENLIGHTENMENT, POT_BOOZE,         1 },
    /* hallucination */
    { POT_HALLUCINATION, POT_GAIN_ENERGY, POT_BOOZE,           1 },
    { POT_HALLUCINATION, POT_GAIN_LEVEL, POT_BOOZE,            1 },
    /* sickness */
    { POT_SICKNESS,      POT_FRUIT_JUICE, POT_SICKNESS,        1 },
    /* drow poison */
    { POT_DROW_POISON,   POT_FRUIT_JUICE, POT_DROW_POISON,     1 },
    /* blood */
    { POT_BLOOD,         POT_FRUIT_JUICE, POT_BLOOD,           1 },
    { POT_VAMPIRE_BLOOD, POT_FRUIT_JUICE, POT_VAMPIRE_BLOOD,   1 },
    /* water */
    { POT_WATER,         POT_FULL_HEALING, POT_HALLUCINATION,  1 },
    { POT_WATER,         POT_EXTRA_HEALING, POT_HALLUCINATION, 1 },
    { POT_WATER,         POT_HEALING, POT_HALLUCINATION,       1 },
    { POT_WATER,         POT_FULL_HEALING, POT_CONFUSION,      1 },
    { POT_WATER,         POT_EXTRA_HEALING, POT_CONFUSION,     1 },
    { POT_WATER,         POT_HEALING, POT_CONFUSION,           1 },
    { POT_WATER,         POT_FULL_HEALING, POT_BLINDNESS,      1 },
    { POT_WATER,         POT_EXTRA_HEALING, POT_BLINDNESS,     1 },
    { POT_WATER,         POT_HEALING, POT_BLINDNESS,           1 },
    { POT_WATER,         UNICORN_HORN, POT_HALLUCINATION,      1 },
    { POT_WATER,         UNICORN_HORN, POT_CONFUSION,          1 },
    { POT_WATER,         UNICORN_HORN, POT_BLINDNESS,          1 },
    { POT_WATER,         UNICORN_HORN, POT_BLOOD,              1 },
    { POT_WATER,         UNICORN_HORN, POT_VAMPIRE_BLOOD,      1 },
    /* fruit juice */
    { POT_FRUIT_JUICE,   POT_FULL_HEALING, POT_SICKNESS,       1 },
    { POT_FRUIT_JUICE,   POT_EXTRA_HEALING, POT_SICKNESS,      1 },
    { POT_FRUIT_JUICE,   POT_HEALING, POT_SICKNESS,            1 },
    { POT_FRUIT_JUICE,   UNICORN_HORN, POT_SICKNESS,           1 },
    /* the horn purifies drow poison; healing potions do not */
    { POT_FRUIT_JUICE,   UNICORN_HORN, POT_DROW_POISON,        1 },
    { POT_FRUIT_JUICE,   AMETHYST, POT_BOOZE,                  1 },
    /* multiple results/outcomes combinations */
    { POT_ENLIGHTENMENT, POT_GAIN_LEVEL, POT_CONFUSION,        3 },
        /* if not enlightenment, then booze */
    { POT_BOOZE,         POT_GAIN_LEVEL, POT_CONFUSION,        1 },
    { POT_ENLIGHTENMENT, POT_GAIN_ENERGY, POT_CONFUSION,       3 },
        /* if not enlightenment, then booze */
    { POT_BOOZE,         POT_GAIN_ENERGY, POT_CONFUSION,       1 },
    { POT_GAIN_LEVEL,    POT_ENLIGHTENMENT, POT_LEVITATION,    3 },
    { 0, 0, 0, 0 }
};

/* returns the potion type when o1 is dipped in o2 */
staticfn short
mixtype(struct obj *o1, struct obj *o2)
{
    int o1typ = o1->otyp, o2typ = o2->otyp;
    const struct potion_alchemy *precipe;

    /* cut down on the number of cases below */
    if (o1->oclass == POTION_CLASS
        && (o2typ == POT_GAIN_LEVEL || o2typ == POT_GAIN_ENERGY
            || o2typ == POT_HEALING || o2typ == POT_EXTRA_HEALING
            || o2typ == POT_FULL_HEALING || o2typ == POT_ENLIGHTENMENT
            || o2typ == POT_FRUIT_JUICE || o2typ == POT_BLOOD)) {
        /* swap o1 and o2 */
        o1typ = o2->otyp;
        o2typ = o1->otyp;
    }

    for (precipe = potion_fusions; precipe->result_typ; precipe++) {
        if ((o1typ == precipe->typ1 && o2typ == precipe->typ2)
            || (o2typ == precipe->typ1 && o1typ == precipe->typ2)) {
            if (precipe->chance == 1 || !rn2(precipe->chance))
                return precipe->result_typ;
        }
    }

    return STRANGE_OBJECT;
}

/* getobj callback for object to be dipped (not the thing being dipped into,
 * that uses drink_ok) */
staticfn int
dip_ok(struct obj *obj)
{
    if (!obj)
        return GETOBJ_DOWNPLAY;

    /* dipping gold isn't currently implemented */
    if (obj->oclass == COIN_CLASS)
        return GETOBJ_EXCLUDE;

    if (inaccessible_equipment(obj, (const char *) 0, FALSE))
        return GETOBJ_EXCLUDE_INACCESS;

    return GETOBJ_SUGGEST;
}

/* getobj callback for object to be dipped when hero has slippery hands */
staticfn int
dip_hands_ok(struct obj *obj)
{
    if (!obj && (Glib && can_reach_floor(FALSE)))
        return GETOBJ_SUGGEST;

    return dip_ok(obj);
}

/* call hold_another_object() to deal with a transformed potion; its weight
   won't have changed but it might require an extra slot that isn't available
   or it might merge into some other carried stack */
staticfn void
hold_potion(
    struct obj *potobj,
    const char *drop_fmt, const char *drop_arg,
    const char *hold_msg)
{
    int cap = near_capacity(),
        save_pickup_burden = flags.pickup_burden;

    /* prevent a drop due to current setting of the 'pickup_burden' option */
    if (flags.pickup_burden < cap)
        flags.pickup_burden = cap;
    /* remove from inventory after calculating near_capacity() */
    obj_extract_self(potobj);
    /* re-insert into inventory, possibly merging with compatible stack */
    potobj = hold_another_object(potobj, drop_fmt, drop_arg, hold_msg);
    nhUse(potobj);
    flags.pickup_burden = save_pickup_burden;
    update_inventory();
    return;
}

/* #dip command - get item to dip, then get potion to dip it into;
   precede with 'm' to bypass fountain, pool, or sink at hero's spot */
int
dodip(void)
{
    static const char Dip_[] = "Dip ";
    struct obj *potion, *obj;
    char qbuf[QBUFSZ], obuf[QBUFSZ];
    const char *shortestname; /* last resort obj name for prompt */
    uchar here = levl[u.ux][u.uy].typ;
    boolean is_hands, at_pool = is_damp_terrain(u.ux, u.uy),
            at_fountain = IS_FOUNTAIN(here), at_sink = IS_SINK(here),
            at_forge = IS_FORGE(here),
            at_here = (!iflags.menu_requested
                       && (at_pool || at_fountain || at_sink));

    obj = getobj("dip", at_here ? dip_hands_ok : dip_ok, GETOBJ_PROMPT);
    if (!obj)
        return ECMD_CANCEL;
    if (inaccessible_equipment(obj, "dip", FALSE))
        return ECMD_OK;
    if (Hidinshell) {
        You_cant("dip anything while hiding in your shell.");
        return ECMD_OK;
    }

    is_hands = (obj == &pseudoobj[pseudo_hands] || Is_pseudoobj(obj));
    shortestname = (is_hands || is_plural(obj) || pair_of(obj)) ? "them"
                                                                : "it";
    drink_ok_extra = 0;
    /*
     * Bypass safe_qbuf() since it doesn't handle varying suffix without
     * an awful lot of support work.  Format the object once, even though
     * the fountain and pool prompts offer a lot more room for it.
     * 3.6.0 used thesimpleoname() unconditionally, which posed no risk
     * of buffer overflow but drew bug reports because it omits user-
     * supplied type name.
     * getobj: "What do you want to dip <the object> into? [xyz or ?*] "
     */
    if (is_hands) {
        Snprintf(obuf, sizeof obuf, "your %s", makeplural(body_part(HAND)));
    } else {
        Strcpy(obuf, short_oname(obj, doname, thesimpleoname,
                                 /* 128 - (24 + 54 + 1) leaves 49 for
                                    <object> */
                                 QBUFSZ - sizeof "What do you want to dip\
 into? [abdeghjkmnpqstvwyzBCEFHIKLNOQRTUWXZ#-# or ?*] "));
    }

    /* preceding #dip with 'm' skips the possibility of dipping into pools,
       fountains, and sinks plus the extra prompting which those entail */
    if (!iflags.menu_requested) {
        /* Is there a fountain to dip into here? */
        if (!can_reach_floor(FALSE)) {
            ; /* can't dip something into fountain or pool if can't reach */
        } else if (at_fountain) {
            Snprintf(qbuf, sizeof(qbuf), "%s%s into the fountain?", Dip_,
                     flags.verbose ? obuf : shortestname);
            /* "Dip <the object> into the fountain?" */
            if (y_n(qbuf) == 'y') {
                if (!is_hands)
                    obj->pickup_prev = 0;
                dipfountain(obj);
                return ECMD_TIME;
            }
            ++drink_ok_extra;
        } else if (at_sink) {
            Snprintf(qbuf, sizeof(qbuf), "%s%s into the sink?", Dip_,
                     flags.verbose ? obuf : shortestname);
            if (y_n(qbuf) == 'y') {
                if (!is_hands)
                    obj->pickup_prev = 0;
                dipsink(obj);
                return ECMD_TIME;
            }
            ++drink_ok_extra;
        } else if (at_forge && !is_hands) {
            Snprintf(qbuf, sizeof(qbuf), "%s%s into the forge?", Dip_,
                     flags.verbose ? obuf : shortestname);
            /* "Dip <the object> into the forge?" */
            if (y_n(qbuf) == 'y') {
                obj->pickup_prev = 0;
                dipforge(obj);
                return ECMD_TIME;
            }
            ++drink_ok_extra;
        } else if (at_pool) {
            const char *pooltype = waterbody_name(u.ux, u.uy);

            Snprintf(qbuf, sizeof(qbuf), "%s%s into the %s?", Dip_,
                     flags.verbose ? obuf : shortestname, pooltype);
            /* "Dip <the object> into the {pool, moat, &c}?" */
            if (y_n(qbuf) == 'y') {
                if (Levitation) {
                    floating_above(pooltype);
                } else if (u.usteed && !is_swimmer(u.usteed->data)
                           && P_SKILL(P_RIDING) < P_BASIC) {
                    rider_cant_reach(); /* not skilled enough to reach */
                } else if (IS_SEWAGE(here) && !is_hands) {
                    if (rn2(3)) {
                        obj->pickup_prev = 0;
                        You("see something moving under the surface and"
                            " abruptly pull away your %s.", xname(obj));
                    } else if (obj_resists(obj, 0, 0) || obj == uball
                               || (is_worn(obj) && obj->cursed)
                               /* embedded scales and the merged Hand of
                                  Vecna can't be taken off */
                               || obj == uskin
                               || (obj == uarmg
                                   && is_art(obj, ART_HAND_OF_VECNA))) {
                        obj->pickup_prev = 0;
                        pline("A creature hiding under the surface tries"
                              " to grab your %s, but cannot!", xname(obj));
                    } else {
                        pline("Without warning, a creature hiding in the"
                              " muck snatches away your %s!", xname(obj));
                        if (obj->owornmask) {
                            /* take it off properly first; that can drown
                               a submerged hero or land a flying one while
                               this is still held, so either waits until
                               it is gone */
                            iflags.in_lava_effects++;
                            remove_worn_item(obj, FALSE);
                            iflags.in_lava_effects--;
                        }
                        useupall(obj);
                    }
                } else if (is_hands || obj == uarmg) {
                    if (!is_hands)
                        obj->pickup_prev = 0;
                    (void) wash_hands();
                } else {
                    obj->pickup_prev = 0;
                    if (obj->otyp == POT_ACID)
                        obj->in_use = 1;
                    if (water_damage(obj, 0, TRUE) != ER_DESTROYED
                        && obj->in_use)
                        useup(obj);
                    if (IS_PUDDLE(here) && !rn2(3)
                        /* if shallow water forms on stairs, don't run
                           the risk of removing the stairs */
                        && !On_stairs(u.ux, u.uy)) {
                        /* shallow water isn't an endless resource like
                           a pool/moat */
                        levl[u.ux][u.uy].typ = ROOM;
                        maybe_unhide_at(u.ux, u.uy);
                        /* a tiny hero under it is out of the water */
                        leave_vanished_water();
                        newsym(u.ux, u.uy);
                        if (cansee(u.ux, u.uy))
                            pline_The("puddle dries up.");
                    }
                }
                return ECMD_TIME;
            }
            ++drink_ok_extra;
        }
    }

    /* "What do you want to dip <the object> into? [xyz or ?*] " */
    Snprintf(qbuf, sizeof qbuf, "dip %s into",
             flags.verbose ? obuf : shortestname);
    potion = getobj(qbuf, drink_ok, GETOBJ_NOFLAGS);
    if (!potion)
        return ECMD_CANCEL;
    return potion_dip(obj, potion);
}

/* #altdip - #dip with "what to dip?" and "what to dip it into?" asked
   in the opposite order; ignores floor water; used for context-sensitive
   inventory item-action: the potion has already been selected and is in
   cmdq ready to answer the first getobj() prompt */
int
dip_into(void)
{
    struct obj *obj, *potion;
    char qbuf[QBUFSZ];

    if (!cmdq_peek(gi.in_doagain ? CQ_REPEAT : CQ_CANNED)) {
        impossible("dip_into: where is potion?");
        return ECMD_FAIL;
    }
    /* note: drink_ok() callback for quaffing is also used to validate
       a potion to dip into */
    drink_ok_extra = 0; /* affects drink_ok(): haven't been asked about and
                         * declined to use a floor feature like a fountain */
    potion = getobj("dip", drink_ok, GETOBJ_NOFLAGS);
    if (!potion || potion->oclass != POTION_CLASS)
        return ECMD_CANCEL;

    /* "What do you want to dip into <the potion>? [abc or ?*] " */
    Snprintf(qbuf, sizeof qbuf, "dip into %s%s",
             is_plural(potion) ? "one of " : "", thesimpleoname(potion));
    obj = getobj(qbuf, dip_ok, GETOBJ_PROMPT);
    if (!obj)
        return ECMD_CANCEL;
    if (inaccessible_equipment(obj, "dip", FALSE))
        return ECMD_OK;
    return potion_dip(obj, potion);
}

staticfn void
poof(struct obj *potion)
{
    if (potion->dknown)
        trycall(potion);
    useup(potion);
}

/* do dipped potion(s) explode? */
staticfn boolean
dip_potion_explosion(struct obj *obj, int dmg)
{
    if (obj->cursed || obj->otyp == POT_ACID
        || (obj->otyp == POT_OIL && obj->lamplit)
        || !rn2((uarmc && uarmc->otyp == ALCHEMY_SMOCK) ? 30 : 10)) {
        /* it would be better to use up the whole stack in advance
           of the message, but we can't because we need to keep it
           around for potionbreathe() [and we can't set obj->in_use
           to 'amt' because that's not implemented] */
        obj->in_use = 1;
        pline("%sThey explode!", !Deaf ? "BOOM!  " : "");
        wake_nearto(u.ux, u.uy, (BOLT_LIM + 1) * (BOLT_LIM + 1));
        exercise(A_STR, FALSE);
        if (!Breathless_nomagic || haseyes(gy.youmonst.data))
            potionbreathe(obj);
        useupall(obj);
        losehp(dmg, /* not physical damage */
               "alchemic blast", KILLED_BY_AN);
        return TRUE;
    }
    return FALSE;
}

/* called by dodip() or dip_into() after obj and potion have been chosen */
staticfn int
potion_dip(struct obj *obj, struct obj *potion)
{
    struct obj *singlepotion;
    char qbuf[QBUFSZ];
    short mixture;

    if (potion == obj && potion->quan == 1L) {
        pline("That is a potion bottle, not a Klein bottle!");
        return ECMD_OK;
    }
    if (Is_pseudoobj(obj)) {
        if (obj == &pseudoobj[pseudo_hands]) {
            You("can't fit your %s into the mouth of the bottle!",
                body_part(HAND));
            return ECMD_OK;
        } else {
            impossible("Unexpected non-hands pseudoobj in %s() %d", __func__,
                       __LINE__);
            return ECMD_TIME;
        }
    }
    obj->pickup_prev = 0; /* no longer 'recently picked up' */
    potion->in_use = TRUE; /* assume it will be used up */
    if (potion->otyp == POT_WATER) {
        boolean useeit = !Blind || (obj == ublindf && Blindfolded_only);
        const char *obj_glows = Yobjnam2(obj, "glow");

        if (H2Opotion_dip(potion, obj, useeit, obj_glows)) {
            poof(potion);
            return ECMD_TIME;
        }
    } else if (obj->otyp == POT_POLYMORPH || potion->otyp == POT_POLYMORPH) {
        /* some objects can't be polymorphed */
        if (obj_unpolyable(obj->otyp == POT_POLYMORPH ? potion : obj)) {
            pline1(nothing_happens);
        } else {
            short save_otyp = obj->otyp;
            short save_dknown = obj->dknown;
            unsigned pid = potion->o_id;
            /* identifying the polymorph needs its appearance seen */
            boolean polyseen = (potion->otyp == POT_POLYMORPH)
                                   ? potion->dknown : obj->dknown;

            /* KMH, conduct */
            if (!u.uconduct.polypiles++)
                livelog_printf(LL_CONDUCT, "polymorphed %s first item",
                               uhis());

            obj = poly_obj(obj, STRANGE_OBJECT);

            /*
             * obj might be gone:
             *  poly_obj() -> set_wear() -> Amulet_on() -> useup()
             * if obj->otyp is worn amulet and becomes AMULET_OF_CHANGE,
             * or the new form was lost when two-weapon combat resumed.
             * The polymorph still happened, so the potion is spent; a
             * drowning on the way can have moved it, so check first.
             */
            if (!obj) {
                if (polyseen)
                    makeknown(POT_POLYMORPH);
                if (o_on(pid, gi.invent) == potion)
                    useup(potion);
                return ECMD_TIME;
            } else if (obj->otyp != save_otyp
                       || (int) obj->dknown != save_dknown) {
                if (polyseen)
                    makeknown(POT_POLYMORPH);
                useup(potion);
                prinv((char *) 0, obj, 0L);
                return ECMD_TIME;
            } else {
                pline1(nothing_seems_to_happen);
                poof(potion);
                return ECMD_TIME;
            }
        }
        potion->in_use = FALSE; /* didn't go poof */
        return ECMD_TIME;
    } else if (obj->oclass == POTION_CLASS && obj->otyp != potion->otyp) {
        int amt = (int) obj->quan;
        boolean magic;

        mixture = mixtype(obj, potion);

        magic = (mixture != STRANGE_OBJECT) ? objects[mixture].oc_magic
            : (objects[obj->otyp].oc_magic || objects[potion->otyp].oc_magic);
        Strcpy(qbuf, "The"); /* assume full stack */
        if (amt > (obj->odiluted ? 2 : magic ? 3 : 7)) {
            /* Trying to dip multiple potions will usually affect only a
               subset; pick an amount between 3 and 8, inclusive, for magic
               potion result, between 7 and N for non-magic. If diluted
               potions are being dipped, only two are affected; this is a
               balance fix to prevent cheap mass alchemy of the (very
               common) potion of healing into the (very valuable) potion of
               full healing, whilst permitting both healing->extra healing
               and extra healing->full healing. */
            if (obj->odiluted)
                amt = 2;
            else if (magic)
                amt = rnd(min(amt, 8) - (3 - 1)) + (3 - 1); /* 1..6 + 2 */
            else
                amt = rnd(amt - (7 - 1)) + (7 - 1); /* 1..(N-6) + 6 */

            if ((long) amt < obj->quan) {
                obj = splitobj(obj, (long) amt);
                Sprintf(qbuf, "%ld of the", obj->quan);
            }
        }
        /* [N of] the {obj(s)} mix(es) with [one of] {the potion}... */
        pline("%s %s %s with %s%s...", qbuf, simpleonames(obj),
              otense(obj, "mix"), (potion->quan > 1L) ? "one of " : "",
              thesimpleoname(potion));
        /* get rid of 'dippee' before potential perm_invent updates */
        useup(potion); /* now gone */
        /* Mixing potions is dangerous...
           KMH, balance patch -- acid is particularly unstable */
        if (dip_potion_explosion(obj, amt + rnd(9)))
            return ECMD_TIME;

        obj->blessed = obj->cursed = obj->bknown = 0;
        if (Blind || Hallucination)
            obj->dknown = 0;

        if (mixture != STRANGE_OBJECT) {
            obj->otyp = mixture;
        } else {
            struct obj *otmp;

            switch (obj->odiluted ? 1 : rnd(8)) {
            case 1:
                obj->otyp = POT_WATER;
                break;
            case 2:
            case 3:
                obj->otyp = POT_SICKNESS;
                break;
            case 4:
                otmp = mkobj(POTION_CLASS, FALSE);
                obj->otyp = otmp->otyp;
                /* oil uses obj->age field differently from other potions */
                if (obj->otyp == POT_OIL || otmp->otyp == POT_OIL)
                    fixup_oil(obj, otmp);
                obfree(otmp, (struct obj *) 0);
                break;
            default:
                useupall(obj);
                pline_The("mixture %sevaporates.",
                          !Blind ? "glows brightly and " : "");
                return ECMD_TIME;
            }
        }
        obj->odiluted = (obj->otyp != POT_WATER);

        if (obj->otyp == POT_WATER && !Hallucination) {
            pline_The("mixture bubbles%s.", Blind ? "" : ", then clears");
        } else if (!Blind) {
            pline_The("mixture looks %s.",
                      hcolor(OBJ_DESCR(objects[obj->otyp])));
        }

        /* this is required when 'obj' was split off from a bigger stack,
           so that 'obj' will now be assigned its own inventory slot;
           it has a side-effect of merging 'obj' into another compatible
           stack if there is one, so we do it even when no split has
           been made in order to get the merge result for both cases;
           as a consequence, mixing while Fumbling drops the mixture */
        freeinv(obj);
        hold_potion(obj, "You drop %s!", doname(obj), (const char *) 0);
        return ECMD_TIME;
    }

    /* create a potion of sickness from a potion of fruit juice
       and a gray fungus corpse */
    if (potion->otyp == POT_FRUIT_JUICE && obj->otyp == CORPSE
        && obj->corpsenm == PM_GRAY_FUNGUS) {
        if (obj->quan > 1L) {
            You_cant("dip multiple %s into %s.",
                     cxname(obj), the(xname(potion)));
            potion->in_use = FALSE; /* didn't go poof */
            return ECMD_OK;
        }
        pline("%s is absorbed by %s%s.", The(cxname(obj)),
              (potion->quan > 1L) ? "one of " : "", the(xname(potion)));
        pline("%s bubble%s furiously, and %stransforms.",
              The(xname(potion)), (potion->quan > 1L) ? "" : "s",
              (potion->quan > 1L) ? "one " : "");
        useup(potion);
        makeknown(POT_FRUIT_JUICE);
        obj = poly_obj(obj, POT_SICKNESS);
        if (!obj)
            return ECMD_TIME;
        freeinv(obj);
        hold_potion(obj, "You drop %s!", doname(obj), (const char *) 0);
        return ECMD_TIME;
    }

    /* create a potion of drow poison from a potion of fruit juice
       and a black fungus corpse */
    if (potion->otyp == POT_FRUIT_JUICE && obj->otyp == CORPSE
        && obj->corpsenm == PM_BLACK_FUNGUS) {
        if (obj->quan > 1L) {
            You_cant("dip multiple %s into %s.",
                     cxname(obj), the(xname(potion)));
            potion->in_use = FALSE; /* didn't go poof */
            return ECMD_OK;
        }
        pline("%s is absorbed by %s%s.", The(cxname(obj)),
              (potion->quan > 1L) ? "one of " : "", the(xname(potion)));
        pline("%s bubble%s furiously, and %stransforms.",
              The(xname(potion)), (potion->quan > 1L) ? "" : "s",
              (potion->quan > 1L) ? "one " : "");
        useup(potion);
        makeknown(POT_FRUIT_JUICE);
        obj = poly_obj(obj, POT_DROW_POISON);
        if (!obj)
            return ECMD_TIME;
        freeinv(obj);
        hold_potion(obj, "You drop %s!", doname(obj), (const char *) 0);
        return ECMD_TIME;
    }

    if (potion->otyp == POT_ACID && obj->otyp == CORPSE
        && obj->corpsenm == PM_LICHEN) {
        pline("%s %s %s around the edges.", The(cxname(obj)),
              otense(obj, "turn"), Blind ? "wrinkled"
                                   : potion->odiluted ? hcolor(NH_ORANGE)
                                     : hcolor(NH_RED));
        potion->in_use = FALSE; /* didn't go poof */
        if (potion->dknown)
            trycall(potion);
        return ECMD_TIME;
    }

    if (potion->otyp == POT_WATER && obj->otyp == TOWEL) {
        pline_The("towel soaks it up!");
        /* wetting towel already done via water_damage() in H2Opotion_dip */
        poof(potion);
        return ECMD_TIME;
    }

    if (is_poisonable(obj)) {
        if (potion->otyp == POT_SICKNESS && !obj->opoisoned) {
            char buf[BUFSZ];

            if (obj->otainted) {
                pline_The("%s is already coated in drow poison.",
                          xname(obj));
                potion->in_use = FALSE; /* didn't go poof */
                return ECMD_TIME;
            }
            if (potion->quan > 1L)
                Snprintf(buf, sizeof buf, "One of %s",
                         the(xname(potion)));
            else
                Strcpy(buf, The(xname(potion)));
            pline("%s forms a coating on %s.", buf, the(xname(obj)));
            obj->opoisoned = TRUE;
            poof(potion);
            return ECMD_TIME;
        } else if (potion->otyp == POT_DROW_POISON && !obj->otainted) {
            char buf[BUFSZ];

            if (obj->opoisoned) {
                pline_The("%s is already coated in poison.",
                          xname(obj));
                potion->in_use = FALSE; /* didn't go poof */
                return ECMD_TIME;
            }
            if (potion->quan > 1L)
                Snprintf(buf, sizeof buf, "One of %s",
                         the(xname(potion)));
            else
                Strcpy(buf, The(xname(potion)));
            pline("%s forms a thick inky coating on %s.", buf,
                  the(xname(obj)));
            obj->otainted = TRUE;
            poof(potion);
            return ECMD_TIME;
        } else if (((obj->opoisoned && !permapoisoned(obj))
                    || obj->otainted)
                   && (potion->otyp == POT_HEALING
                       || potion->otyp == POT_EXTRA_HEALING
                       || potion->otyp == POT_FULL_HEALING)) {
            pline("A coating wears off %s.", the(xname(obj)));
            if (obj->opoisoned && !permapoisoned(obj))
                obj->opoisoned = 0;
            if (obj->otainted)
                obj->otainted = 0;
            poof(potion);
            return ECMD_TIME;
        }
    }

    if (potion->otyp == POT_ACID) {
        if (erode_obj(obj, 0, ERODE_CORRODE, EF_GREASE | EF_DESTROY)
            != ER_NOTHING) {
            poof(potion);
            return ECMD_TIME;
        }
    }

    if (potion->otyp == POT_OIL) {
        boolean wisx = FALSE;

        if (potion->lamplit) { /* burning */
            fire_damage(obj, TRUE, u.ux, u.uy);
        } else if (potion->cursed) {
            pline_The("potion spills and covers your %s with oil.",
                      fingers_or_gloves(TRUE));
            make_glib((int) (Glib & TIMEOUT) + d(2, 10));
        } else if (obj->oclass != WEAPON_CLASS && !is_weptool(obj)) {
            /* the following cases apply only to weapons */
            goto more_dips;
            /* Oil removes rust and corrosion, but doesn't unburn or repair
             * cracks.  Arrows, etc are classed as metallic due to arrowhead
             * material, but dipping in oil shouldn't repair them.
             */
        } else if ((!is_rustprone(obj) && !is_corrodeable(obj))
                   || is_ammo(obj) || (!obj->oeroded && !obj->oeroded2)) {
            /* uses up potion, doesn't set obj->greased */
            if (!Blind)
                pline("%s %s with an oily sheen.", Yname2(obj),
                      otense(obj, "gleam"));
            else /*if (!uarmg)*/
                pline("%s %s oily.", Yname2(obj), otense(obj, "feel"));
        } else {
            pline("%s %s less %s.", Yname2(obj),
                  otense(obj, !Blind ? "are" : "feel"),
                  (obj->oeroded && obj->oeroded2)
                      ? "corroded and rusty"
                      : obj->oeroded ? "rusty" : "corroded");
            if (obj->oeroded > 0)
                obj->oeroded--;
            if (obj->oeroded2 > 0)
                obj->oeroded2--;
            wisx = TRUE;
        }
        exercise(A_WIS, wisx);
        if (potion->dknown)
            makeknown(potion->otyp);
        useup(potion);
        return ECMD_TIME;
    }
 more_dips:

    /* Allow filling of MAGIC_LAMPs to prevent identification by player */
    if ((obj->otyp == OIL_LAMP || obj->otyp == MAGIC_LAMP)
        && (potion->otyp == POT_OIL)) {
        /* Turn off engine before fueling, turn off fuel too :-)  */
        if (obj->lamplit || potion->lamplit) {
            useup(potion);
            explode(u.ux, u.uy, BZ_U_SPELL(ZT_FIRE), d(6, 6), 0, EXPL_FIERY);
            exercise(A_WIS, FALSE);
            return ECMD_TIME;
        }
        /* Adding oil to an empty magic lamp renders it into an oil lamp */
        if ((obj->otyp == MAGIC_LAMP) && obj->spe == 0) {
            obj->otyp = OIL_LAMP;
            obj->age = 0;
        }
        if (obj->age > 1000L) {
            pline("%s %s full.", Yname2(obj), otense(obj, "are"));
            potion->in_use = FALSE; /* didn't go poof */
        } else {
            You("fill %s with oil.", yname(obj));
            check_unpaid(potion);        /* Yendorian Fuel Tax */
            /* burns more efficiently in a lamp than in a bottle;
               diluted potion provides less benefit but we don't attempt
               to track that the lamp now also has some non-oil in it */
            obj->age += (!potion->odiluted ? 4L : 3L) * potion->age / 2L;
            if (obj->age > 1500L)
                obj->age = 1500L;
            useup(potion);
            exercise(A_WIS, TRUE);
        }
        if (potion->dknown)
            makeknown(POT_OIL);
        obj->spe = 1;
        update_inventory();
        return ECMD_TIME;
    }

    potion->in_use = FALSE; /* didn't go poof */
    if ((obj->otyp == UNICORN_HORN || obj->otyp == AMETHYST)
        && (mixture = mixtype(obj, potion)) != STRANGE_OBJECT) {
        char oldbuf[BUFSZ], newbuf[BUFSZ];
        short old_otyp = potion->otyp;
        boolean old_dknown = FALSE;
        boolean more_than_one = potion->quan > 1L;

        oldbuf[0] = '\0';
        if (potion->dknown) {
            old_dknown = TRUE;
            Sprintf(oldbuf, "%s ", hcolor(OBJ_DESCR(objects[potion->otyp])));
        }
        /* with multiple merged potions, split off one and
           just clear it */
        if (potion->quan > 1L) {
            singlepotion = splitobj(potion, 1L);
        } else
            singlepotion = potion;

        costly_alteration(singlepotion, COST_NUTRLZ);
        singlepotion->otyp = mixture;
        singlepotion->blessed = 0;
        if (mixture == POT_WATER)
            singlepotion->cursed = singlepotion->odiluted = 0;
        else
            singlepotion->cursed = obj->cursed; /* odiluted left as-is */
        singlepotion->bknown = FALSE;
        singlepotion->dknown = FALSE; /* provisionally */
        if (!Blind) {
            if (!Hallucination)
                observe_object(singlepotion);
            *newbuf = '\0';
            if (mixture == POT_WATER && singlepotion->dknown)
                Sprintf(newbuf, "clears");
            else if (!Blind)
                Sprintf(newbuf, "turns %s",
                        hcolor(OBJ_DESCR(objects[mixture])));
            if (*newbuf)
                pline_The("%spotion%s %s.", oldbuf,
                          more_than_one ? " that you dipped into" : "",
                          newbuf);
            else
                pline("Something happens.");

            if (old_dknown
                && !objects[old_otyp].oc_name_known
                && !objects[old_otyp].oc_uname) {
                struct obj fakeobj;

                fakeobj = cg.zeroobj;
                fakeobj.dknown = 1; /* no need to observe_object */
                fakeobj.otyp = old_otyp;
                fakeobj.oclass = POTION_CLASS;
                docall(&fakeobj);
            }
        }
        /* remove potion from inventory and re-insert it, possibly stacking
           with compatible ones; override 'pickup_burden' while doing so */
        hold_potion(singlepotion, "You juggle and drop %s!",
                    doname(singlepotion), (const char *) 0);
        return ECMD_TIME;
    }

    pline("Interesting...");
    return ECMD_TIME;
}

/* *monp grants a wish and then leaves the game */
void
mongrantswish(struct monst **monp)
{
    struct monst *mon = *monp;
    int mx = mon->mx, my = mon->my, glyph = glyph_at(mx, my);

    /* remove the monster first in case wish proves to be fatal
       (blasted by artifact), to keep it out of resulting bones file */
    mongone(mon);
    *monp = 0; /* inform caller that monster is gone */
    /* hide that removal from player--map is visible during wish prompt */
    tmp_at(DISP_ALWAYS, glyph);
    tmp_at(mx, my);
    /* grant the wish */
    makewish(FALSE);
    /* clean up */
    tmp_at(DISP_END, 0);
}

void
djinni_from_bottle(struct obj *obj)
{
    struct monst *mtmp;
    int chance;

    if (!(mtmp = makemon(&mons[PM_DJINNI], u.ux, u.uy, MM_NOMSG))) {
        pline("It turns out to be empty.");
        return;
    }

    if (!Blind) {
        pline("In a cloud of smoke, %s emerges!", a_monnam(mtmp));
        pline("%s speaks.", Monnam(mtmp));
    } else {
        You("smell acrid fumes.");
        pline("%s speaks.", Something);
    }

    chance = rn2(5);
    if (obj->blessed)
        chance = (chance == 4) ? rnd(4) : 0;
    else if (obj->cursed)
        chance = (chance == 0) ? rn2(4) : 4;
    /* 0,1,2,3,4:  b=80%,5,5,5,5; nc=20%,20,20,20,20; c=5%,5,5,5,80 */

    SetVoice(mtmp, 0, 80, 0);
    switch (chance) {
    case 0:
        verbalize("I am in your debt.  I will grant one wish!");
        /* give a wish and discard the monster (mtmp set to null) */
        mongrantswish(&mtmp);
        break;
    case 1:
        /* a hero who plays petless can safely rub lamps */
        if (u.uconduct.pets) {
            verbalize("Thank you for freeing me!");
            (void) tamedog(mtmp, (struct obj *) 0, FALSE);
            break;
        }
        FALLTHROUGH;
        /*FALLTHRU*/
    case 2:
        verbalize("You freed me!");
        mtmp->mpeaceful = TRUE;
        set_malign(mtmp);
        newsym(mtmp->mx, mtmp->my); /* enable peaceful glyph */
        break;
    case 3:
        verbalize("It is about time!");
        if (canspotmon(mtmp))
            pline("%s vanishes.", Monnam(mtmp));
        mongone(mtmp);
        break;
    default:
        verbalize("You disturbed me, fool!");
        mtmp->mpeaceful = FALSE;
        set_malign(mtmp);
        newsym(mtmp->mx, mtmp->my); /* clear peaceful glyph */
        if (!rn2(5)) {
            verbalize("I think I'll keep this wish for myself!");
            mmake_wish(mtmp);
        }
        break;
    }
}

/* clone a gremlin or mold (2nd arg non-null implies heat as the trigger);
   hit points are cut in half (odd HP stays with original) */
struct monst *
split_mon(
    struct monst *mon,  /* monster being split */
    struct monst *mtmp) /* optional attacker whose heat triggered it */
{
    struct monst *mtmp2;
    char reason[BUFSZ];

    reason[0] = '\0';
    if (mtmp)
        Sprintf(reason, " from %s heat",
                (mtmp == &gy.youmonst) ? the_your[1]
                                    : (const char *) s_suffix(mon_nam(mtmp)));

    if (mon == &gy.youmonst) {
        if (u.mh > u.mhmax) /* sanity precaution */
            u.mh = u.mhmax;
        mtmp2 = (u.mh > 1) ? cloneu() : (struct monst *) 0;
        if (mtmp2) {
            /* mtmp2 has been created with mhpmax = u.mhmax, mhp = u.mh / 2,
               and u.mh -= mtmp2->mhp; these reductions for both max hp
               can't make either of them exceed corresponding current hp */
            mtmp2->mhpmax = u.mhmax / 2;
            u.mhmax -= mtmp2->mhpmax;
            disp.botl = TRUE;
            You("multiply%s!", reason);
        }
    } else {
        if (mon->mhp > mon->mhpmax) /* sanity precaution */
            mon->mhp = mon->mhpmax;
        mtmp2 = (mon->mhp > 1) ? clone_mon(mon, 0, 0) : (struct monst *) 0;
        if (mtmp2) {
            assert(mon->mhpmax >= mon->mhp); /* mon->mhpmax > 1 */
            /* mtmp2 has been created with mhpmax = mon->mhpmax,
               mhp = mon->mhp / 2, and mon->mh -= mtmp2->mhp;
               dividing max by 2 can't result in it exceeding current */
            mtmp2->mhpmax = mon->mhpmax / 2;
            mon->mhpmax -= mtmp2->mhpmax;
            if (canspotmon(mon))
                pline("%s multiplies%s!", Monnam(mon), reason);
        }
    }
    return mtmp2;
}

/* Character becomes very fast temporarily. */
void
speed_up(long duration)
{
    /* will fix intrinsic 'slow' */
    if (Slow) {
        HSlow = 0;
        disp.botl = TRUE;
        if (!ESlow)
            You("no longer feel sluggish.");
    }

    if (!Very_fast && !Slow) {
        You("are suddenly moving %sfaster.", Fast ? "" : "much ");
    } else if (!Slow) {
        Your("%s get new energy.", makeplural(body_part(LEG)));
    }

    exercise(A_DEX, TRUE);
    incr_itimeout(&HFast, duration);
}

/*potion.c*/
