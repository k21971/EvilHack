/* $NHDT-Header: NetHack 5.0 dothrow.c 2026/06/20_16:30:46 NetHack-5.0:1.321 $ */
/* Copyright (c) Stichting Mathematisch Centrum, Amsterdam, 1985. */
/*-Copyright (c) Robert Patrick Rankin, 2013. */
/* NetHack may be freely redistributed.  See license for details. */

/* Contains code for 't' (throw) */

#include "hack.h"

staticfn int throw_obj(struct obj *, int);
staticfn boolean ok_to_throw(int *);
staticfn int throw_ok(struct obj *);
staticfn void autoquiver(void);
staticfn struct obj *find_launcher(struct obj *);
staticfn int gem_accept(struct monst *, struct obj *);
staticfn boolean toss_up(struct obj *, boolean) NONNULLARG1;
staticfn void sho_obj_return_to_u(struct obj * obj);
staticfn void throwit_return(boolean);
staticfn void swallowit(struct obj *);
staticfn struct obj *return_throw_to_inv(struct obj *, long, boolean,
                                       struct obj *);
staticfn void tmiss(struct obj *, struct monst *, boolean);
staticfn void thrown_caitiff(struct monst *, int) NONNULLARG1;
staticfn int throw_gold(struct obj *);
staticfn void check_shop_obj(struct obj *, coordxy, coordxy, boolean);
staticfn void breakmsg(struct obj *, boolean);
staticfn void can_move_again(void);
staticfn void hurtle_core(int, int, int, boolean, boolean);
staticfn boolean mhurtle_step(genericptr_t, coordxy, coordxy);
staticfn boolean steed_held_in_place(struct monst *) NONNULLARG1;
staticfn void slip_hits_leg(struct obj *) NONNULLARG1;

/* uwep might already be removed from inventory so test for W_WEP instead;
   for Valk + Mjollnir, caller needs to validate the strength requirement,
   for Xiuhcoatl, caller needs to validate the dexterity requirement */
#define AutoReturn(o,wmsk) \
    ((((wmsk) & W_WEP) != 0                                             \
      && ((o)->otyp == AKLYS                                            \
          || (o)->oartifact == ART_XIUHCOATL                            \
          || ((o)->oartifact == ART_MJOLLNIR && Role_if(PM_VALKYRIE))   \
          || hammer_tethers(o)))                                        \
     || (o)->otyp == BOOMERANG)

/* gt.thrownobj (decl.c) tracks an object until it lands */

/* parent stack of a missile in flight, so that an object property
   identified when one item from the stack hits can be learned for
   the rest of the stack */
static struct obj *ammo_stack = 0;

/* how the hero's flight through the air ended, from hurtle_step() to
   hurtle(): the hero never left the square it began on, came to rest
   on another one, or was already landed by the step that ended it */
enum flight_ends {
    FLIGHT_NOWHERE = 0,
    FLIGHT_MOVED   = 1,
    FLIGHT_LANDED  = 2
};
static int flight_end = FLIGHT_NOWHERE;

/* the flight under way is a slip (hurtle_slip()): a slide along the
   ground, so hurtle_step() says nothing of flying over what it ends in */
static boolean flight_slip = FALSE;

int
multishot_class_bonus(
    int pm,
    struct obj *ammo,
    struct obj *launcher) /* can be NULL */
{
    int multishot = 0;
    schar skill = objects[ammo->otyp].oc_skill;

    switch (pm) {
    case PM_CAVE_DWELLER:
        /* give bonus for low-tech gear */
        if (skill == -P_SLING || skill == P_SPEAR)
            multishot++;
        break;
    case PM_MONK:
        /* allow higher volley count despite skill limitation */
        if (skill == -P_SHURIKEN)
            multishot++;
        break;
    case PM_RANGER:
        /* arbitrary; encourage use of other missiles beside daggers */
        if (skill != P_DAGGER)
            multishot++;
        break;
    case PM_ROGUE:
        /* possibly should add knives... */
        if (skill == P_DAGGER)
            multishot++;
        break;
    case PM_NINJA:
        if (skill == -P_SHURIKEN || skill == -P_DART)
            multishot++;
        FALLTHROUGH;
        /*FALLTHRU*/
    case PM_SAMURAI:
        /* role-specific launcher and its ammo */
        if (ammo->otyp == YA && launcher && launcher->otyp == YUMI)
            multishot++;
        break;
    default:
        break; /* No bonus */
    }

    return multishot;
}

/* Throw the selected object, asking for direction */
staticfn int
throw_obj(struct obj *obj, int shotlimit)
{
    struct obj *otmp, *oldslot;
    int multishot;
    schar skill;
    long wep_mask;
    boolean twoweap, weakmultishot;
    int res = ECMD_TIME;
    struct obj_split save_osplit = svc.context.objsplit;

    /* ask "in what direction?" */
    if (!getdir((char *) 0)) {
        /* No direction specified, so cancel the throw */
        res = ECMD_CANCEL; /* no time passes */
        goto unsplit_stack;
    }

    /*
     * Throwing gold is usually for getting rid of it when
     * a leprechaun approaches, or for bribing an oncoming
     * angry monster.  So throw the whole object.
     *
     * If the gold is in quiver, throw one coin at a time,
     * possibly using a sling.
     */
    if (obj->oclass == COIN_CLASS && obj != uquiver) {
        /* throw_gold will unsplit the stack itself if necessary and may have
           freed the object, so don't route through unsplit_stack here */
        return throw_gold(obj); /* check */
    }

    if (!canletgo(obj, "throw")) {
        res = ECMD_OK;
        goto unsplit_stack;
    }
    if ((is_art(obj, ART_MJOLLNIR) || is_art(obj, ART_XIUHCOATL))
        && obj != uwep) {
        pline("%s must be wielded before it can be thrown.", The(xname(obj)));
        res = ECMD_OK;
        goto unsplit_stack;
    }
    if ((is_art(obj, ART_MJOLLNIR) && ACURR(A_STR) < STR19(25))
        || (obj->otyp == BOULDER && !racial_throws_rocks(&gy.youmonst))) {
        pline("It's too heavy.");
        res = ECMD_TIME;
        goto unsplit_stack;
    }
    /* Xiuhcoatl requires a certain level of dexterity to be thrown.
       If the player is not an archeologist, a dexterity of 21 or
       greater is required, otherwise a dexterity of 18 or greater
       (or 10 or greater if a Tortle) is needed */
    if (is_art(obj, ART_XIUHCOATL)
        && (ACURR(A_DEX) < (Race_if(PM_TORTLE) ? 10 : 18)
            || (!Role_if(PM_ARCHEOLOGIST) && ACURR(A_DEX) < 21))) {
        pline("%s a deft hand.", Tobjnam(obj, "require"));
        res = ECMD_TIME;
        goto unsplit_stack;
    }
    if (!u.dx && !u.dy && !u.dz) {
        You("cannot throw an object at yourself.");
        res = ECMD_OK;
        goto unsplit_stack;
    }
    /* on failure, obj may have been dropped and nulled out; the
       unsplit_stack epilogue skips rejoining when obj is gone */
    if (!retouch_object(&obj, !uarmg, TRUE)) {
        res = ECMD_TIME;
        goto unsplit_stack;
    }
    u_wipe_engr(2);
    if (!uarmg && obj->otyp == CORPSE && safe_touch_petrifies(obj->corpsenm)
        && !Stone_resistance) {
        You("throw %s with your bare %s.",
            corpse_xname(obj, (const char *) 0, CXN_PFX_THE),
            /* throwing with one hand, but pluralize since the
               expression "with your bare hands" sounds better */
            makeplural(body_part(HAND)));
        Sprintf(svk.killer.name, "throwing %s bare-handed",
                killer_xname(obj));
        instapetrify(svk.killer.name);
    }
    if (welded(obj)) {
        weldmsg(obj);
        res = ECMD_TIME;
        goto unsplit_stack;
    }
    if (is_wet_towel(obj))
        dry_a_towel(obj, -1, FALSE);
    /* a boulder brought along and thrown is a way around the puzzle */
    if (obj->otyp == BOULDER)
        sokoban_boulder_guilt();

    /* Multishot calculations
     * (potential volley of up to N missiles; default for N is 1)
     */
    multishot = 1;
    skill = objects[obj->otyp].oc_skill;
    if (obj->quan > 1L /* no point checking if there's only 1 */
        /* ammo requires corresponding launcher be wielded */
        && (is_ammo(obj) ? matching_launcher(obj, uwep)
                         /* otherwise any stackable (non-ammo) weapon */
                         : obj->oclass == WEAPON_CLASS)
        && !(Confusion || Stunned)) {
        /* some roles don't get a volley bonus until becoming expert */
        weakmultishot = (Role_if(PM_WIZARD) || Role_if(PM_CLERIC)
                         || Role_if(PM_HEALER)
                         || (Role_if(PM_INFIDEL) && skill != P_DAGGER)
                         || (Role_if(PM_TOURIST) && skill != -P_DART)
                         /* poor dexterity also inhibits multishot */
                         || Fumbling || ACURR(A_DEX) <= 6);

        /* Bonus if the player is proficient in this weapon... */
        switch (P_SKILL(weapon_type(obj))) {
        case P_EXPERT:
            multishot++;
            FALLTHROUGH;
        /*FALLTHRU*/
        case P_SKILLED:
            if (!weakmultishot)
                multishot++;
            break;
        default: /* basic or unskilled: no bonus */
            break;
        }
        /* ...or is using a special weapon for their role... */
        multishot += multishot_class_bonus(Role_switch, obj, uwep);

        /* ...or using their race's special bow or Ranger artifact;
           no bonus for spears */
        if (!weakmultishot) {
            switch (Race_switch) {
            case PM_ELF:
                if (obj->otyp == ELVEN_ARROW && uwep
                    && (uwep->otyp == ELVEN_BOW
                        || uwep->oartifact == ART_LONGBOW_OF_DIANA))
                    multishot++;
                break;
            case PM_DROW:
                if (obj->otyp == DARK_ELVEN_ARROW && uwep
                    && (uwep->otyp == DARK_ELVEN_BOW
                        || uwep->oartifact == ART_LONGBOW_OF_DIANA))
                    multishot++;
                if (obj->otyp == DARK_ELVEN_CROSSBOW_BOLT && uwep
                    && (uwep->otyp == DARK_ELVEN_HAND_CROSSBOW
                        || uwep->oartifact == ART_CROSSBOW_OF_CARL))
                    multishot++;
                break;
            case PM_ORC:
                if (obj->otyp == ORCISH_ARROW && uwep
                    && (uwep->otyp == ORCISH_BOW
                        || uwep->oartifact == ART_LONGBOW_OF_DIANA))
                    multishot++;
                break;
            case PM_GNOME:
                /* arbitrary; there isn't any gnome-specific gear */
                if (skill == -P_CROSSBOW)
                    multishot++;
                break;
            case PM_GIANT:
                /* giants are good at throwing things, but not at
                   using bows, crossbows, and slings */
                if (skill == -P_CROSSBOW || skill == -P_BOW
                    || skill == -P_SLING)
                    multishot = 1;
                break;
            case PM_HOBBIT:
                /* hobbits are also good with slings and small blades */
                if (skill == -P_SLING || skill == P_DAGGER)
                    multishot++;
                break;
            case PM_CENTAUR:
                /* centaurs are experts with the bow and crossbow */
                if (skill == -P_CROSSBOW || skill == -P_BOW)
                    multishot++;
                break;
            case PM_HUMAN:
            case PM_DWARF:
            case PM_ILLITHID:
            case PM_TORTLE:
            default:
                break; /* No bonus */
            }

            /* when launcher is own quest artifact, give extra +1 with any
               type of ammo appropriate for that launcher (compensates for
               elven and orcish rangers loss of bonus for use of racial bow
               plus racial arrows if they switch to the Longbow of Diana) */
            if (uwep && is_quest_artifact(uwep)
                && ammo_and_launcher(obj, uwep))
                ++multishot;
        }

        /* crossbows are slow to load and probably shouldn't allow multiple
           shots at all, but that would result in players never using them;
           instead, high strength is necessary to load and shoot quickly */
        if (multishot > 1 && skill == -P_CROSSBOW
            && ammo_and_launcher(obj, uwep)
            && (int) ACURRSTR < ((Race_if(PM_GNOME) || Race_if(PM_CENTAUR))
                                 ? 16 : 18))
            multishot = rnd(multishot);

        multishot = rnd(multishot);
        if ((long) multishot > obj->quan)
            multishot = (int) obj->quan;
        if (shotlimit > 0 && multishot > shotlimit)
            multishot = shotlimit;
    }

    gm.m_shot.s = ammo_and_launcher(obj, uwep) ? TRUE : FALSE;
    /* give a message if shooting more than one, or if player
       attempted to specify a count */
    if (multishot > 1 || shotlimit > 0) {
        /* "You shoot N arrows." or "You throw N daggers." */
        You("%s %d %s.", gm.m_shot.s ? "shoot" : "throw",
            multishot, /* (might be 1 if player gave shotlimit) */
            (multishot == 1) ? singular(obj, xname) : xname(obj));
    }

    wep_mask = obj->owornmask;
    oldslot = 0;
    gm.m_shot.o = obj->otyp;
    gm.m_shot.n = multishot;
    ammo_stack = obj;
    for (gm.m_shot.i = 1; gm.m_shot.i <= gm.m_shot.n; gm.m_shot.i++) {
        twoweap = u.twoweap;
        assert(obj != NULL); /* m_shot.i <= m_shot.n guarantees this */
        /* split this object off from its slot if necessary */
        if (obj->quan > 1L) {
            otmp = splitobj(obj, 1L);
        } else {
            otmp = obj;
            if (otmp->owornmask)
                remove_worn_item(otmp, FALSE);
            oldslot = obj->nobj;
            /* obj will leave inventory and may be freed by throwit, don't
               try to unsplit it from potential parent stack below */
            obj = (struct obj *) 0;
        }
        freeinv(otmp);
        throwit(otmp, wep_mask, twoweap, oldslot);
        encumber_msg();
    }
    ammo_stack = (struct obj *) 0;
    gm.m_shot.n = gm.m_shot.i = 0;
    gm.m_shot.o = STRANGE_OBJECT;
    gm.m_shot.s = FALSE;

 unsplit_stack:
    /* might need to undo an object split.
     * We used to use freeinv(obj),addinv(obj) here, but that can
     * merge obj into another stack--usually quiver--even if it hadn't
     * been split from there (possibly triggering a panic in addinv),
     * and freeinv+addinv potentially has other side-effects.
     */
    if (obj && obj != uquiver
        && (obj->o_id == save_osplit.parent_oid
            || obj->o_id == save_osplit.child_oid)) {
        /* futureproofing: objsplit will have been affected if partial stack
           was thrown; objects will have been split off stack to throw. */
        svc.context.objsplit = save_osplit;
        (void) unsplitobj(obj);
    }
    return res;
}

/* common to dothrow() and dofire() */
staticfn boolean
ok_to_throw(int *shotlimit_p) /* (see dothrow()) */
{
    *shotlimit_p = LIMIT_TO_RANGE_INT(0, LARGEST_INT, gc.command_count);
    gm.multi = 0; /* reset; it's been used up */

    if (notake(gy.youmonst.data)) {
        You("are physically incapable of throwing or shooting anything.");
        return FALSE;
    } else if (nohands(gy.youmonst.data)) {
        if (druid_form && !slithy(gy.youmonst.data)) {
            return TRUE;
        } else if (vampire_form && !is_whirly(gy.youmonst.data)) {
            return TRUE;
        } else {
            You_cant("throw or shoot without hands.");
            return FALSE;
        }
    } else if (!freehand()) {
        You_cant("throw or shoot without free use of your %s.",
                 makeplural(body_part(HAND)));
        return FALSE;
    }
    if (check_capacity((char *) 0))
        return FALSE;
    return TRUE;
}

/* getobj callback for object to be thrown */
staticfn int
throw_ok(struct obj *obj)
{
    if (!obj)
        return GETOBJ_EXCLUDE;

    if (obj->bknown && welded(obj)) /* not a candidate if known to be stuck */
        return GETOBJ_DOWNPLAY;

    if (AutoReturn(obj, obj->owornmask)
        /* to get here, obj is boomerang or is uwep and (alkys or Mjollnir) */
        && (obj->oartifact != ART_MJOLLNIR || ACURR(A_STR) >= STR19(25)))
        return GETOBJ_SUGGEST;

    if (obj->quan == 1 && (obj == uwep || (obj == uswapwep && u.twoweap)))
        return GETOBJ_DOWNPLAY;

    if (obj->oclass == COIN_CLASS)
        return GETOBJ_SUGGEST;

    if (!uslinging() && obj->oclass == WEAPON_CLASS)
        return GETOBJ_SUGGEST;
    /* Possible extension: exclude weapons that make no sense to throw,
       such as whips, bows, slings, rubber hoses. */

    if (uslinging() && obj->oclass == GEM_CLASS)
        return GETOBJ_SUGGEST;

    if (racial_throws_rocks(&gy.youmonst) && obj->otyp == BOULDER)
        return GETOBJ_SUGGEST;

    return GETOBJ_DOWNPLAY;
}

/* the #throw command */
int
dothrow(void)
{
    struct obj *obj;
    int shotlimit;

    /*
     * Since some characters shoot multiple missiles at one time,
     * allow user to specify a count prefix for 'f' or 't' to limit
     * number of items thrown (to avoid possibly hitting something
     * behind target after killing it, or perhaps to conserve ammo).
     *
     * Prior to 3.3.0, command ``3t'' meant ``t(shoot) t(shoot) t(shoot)''
     * and took 3 turns.  Now it means ``t(shoot at most 3 missiles)''.
     *
     * [3.6.0:  shot count setup has been moved into ok_to_throw().]
     */
    if (!ok_to_throw(&shotlimit))
        return ECMD_FAIL;

    obj = getobj("throw", throw_ok, GETOBJ_PROMPT | GETOBJ_ALLOWCNT);
    /* it is also possible to throw food */
    /* (or jewels, or iron balls... ) */

    return obj ? throw_obj(obj, shotlimit) : ECMD_CANCEL;
}

/* KMH -- Automatically fill quiver */
/* Suggested by Jeffrey Bay <jbay@convex.hp.com> */
staticfn void
autoquiver(void)
{
    struct obj *otmp, *oammo = 0, *omissile = 0, *omisc = 0, *altammo = 0;

    if (uquiver)
        return;

    /* Scan through the inventory */
    for (otmp = gi.invent; otmp; otmp = otmp->nobj) {
        if (otmp->owornmask || otmp->oartifact || !otmp->dknown) {
            ; /* Skip it */
        } else if (otmp->otyp == ROCK || otmp->otyp == BOULDER
                   || otmp->otyp == SLING_BULLET
                   /* seen rocks or known flint or known glass */
                   || (otmp->otyp == FLINT
                       && objects[otmp->otyp].oc_name_known)
                   || (is_worthless_glass(otmp)
                       && objects[otmp->otyp].oc_name_known)) {
            if (uslinging())
                oammo = otmp;
            else if (ammo_and_launcher(otmp, uswapwep))
                altammo = otmp;
            else if (!omisc)
                omisc = otmp;
        } else if (otmp->oclass == GEM_CLASS) {
            ; /* skip non-rock gems--they're ammo but
                 player has to select them explicitly */
        } else if (is_ammo(otmp)) {
            if (ammo_and_launcher(otmp, uwep))
                /* Ammo matched with launcher (bow+arrow, crossbow+bolt) */
                oammo = otmp;
            else if (ammo_and_launcher(otmp, uswapwep))
                altammo = otmp;
            else
                /* Mismatched ammo (no better than an ordinary weapon) */
                omisc = otmp;
        } else if (is_missile(otmp)) {
            /* Missile (dart, shuriken, etc.) */
            omissile = otmp;
        } else if (otmp->oclass == WEAPON_CLASS && throwing_weapon(otmp)) {
            /* Ordinary weapon */
            if (objects[otmp->otyp].oc_skill == P_DAGGER && !omissile)
                omissile = otmp;
            else if (otmp->otyp == AKLYS)
                continue;
            else
                omisc = otmp;
        }
    }

    /* Pick the best choice */
    if (oammo)
        setuqwep(oammo);
    else if (omissile)
        setuqwep(omissile);
    else if (altammo)
        setuqwep(altammo);
    else if (omisc)
        setuqwep(omisc);

    return;
}

/* look through hero inventory for launcher matching ammo,
   avoiding known cursed items. Returns NULL if no match. */
staticfn struct obj *
find_launcher(struct obj *ammo)
{
    struct obj *otmp, *oX;

    if (!ammo)
        return (struct obj *) 0;

    for (oX = 0, otmp = gi.invent; otmp; otmp = otmp->nobj) {
        if (otmp->cursed && otmp->bknown)
            continue; /* known to be cursed, so skip */
        if (ammo_and_launcher(ammo, otmp)) {
            if (otmp->bknown)
                return otmp; /* known-B or known-U (known-C won't get here) */
            if (!oX)
                oX = otmp; /* unknown-BUC; used if no known-BU item found */
        }
    }
    return oX;
}

/* the #fire command -- throw from the quiver or use wielded polearm */
int
dofire(void)
{
    int shotlimit;
    struct obj *obj;
    /* AutoReturn() verifies Valkyrie if weapon is Mjollnir, but it relies
       on its caller to make sure hero is strong enough to throw that */
    boolean uwep_Throw_and_Return = (uwep && AutoReturn(uwep, uwep->owornmask)
                                     && (uwep->oartifact != ART_MJOLLNIR
                                         || ACURR(A_STR) >= STR19(25))),
            skip_fireassist = FALSE;
    int altres, res = ECMD_OK;

    /*
     * Same as dothrow(), except we use quivered missile instead
     * of asking what to throw/shoot.  [Note: with the advent of
     * fireassist that is no longer accurate...]
     *
     * If hero is wielding a thrown-and-return weapon and quiver
     * is empty or contains ammo, use the wielded weapon (won't
     * have any ammo's launcher wielded due to the weapon).
     * If quiver is empty, use autoquiver to fill it when the
     * corresponding option is on.
     * If option is off or autoquiver doesn't select anything,
     * we ask what to throw.
     * Then we put the chosen item into the quiver slot unless
     * it is already in another slot.  [Matters most if it is a
     * stack but also matters for single item if this throw gets
     * aborted (ESC at the direction prompt).]
     */
    if (!ok_to_throw(&shotlimit))
        return ECMD_OK;

    obj = uquiver;
    /* if wielding a throw-and-return weapon, throw it if quiver is empty
       or has ammo rather than missiles [since the throw/return weapon is
       wielded, the ammo's launcher isn't; the ammo-only policy avoids
       throwing Mjollnir if quiver contains daggers] */
    if (uwep_Throw_and_Return && (!obj || is_ammo(obj))) {
        obj = uwep;
        skip_fireassist = TRUE;

    } else if (!obj) {
        if (!flags.autoquiver) {
            /* if we're wielding a polearm, apply it */
            if (uwep && is_pole(uwep)) {
                return use_pole(uwep, TRUE);
            /* if we're wielding a bullwhip, apply it */
            } else if (uwep && uwep->otyp == BULLWHIP) {
                struct obj *whip = uwep; /* use_whip() may null its copy */

                return use_whip(&whip);
            } else if (iflags.fireassist
                       && uswapwep && is_pole(uswapwep)
                       && !(uswapwep->cursed && uswapwep->bknown)) {
                /* we have a known not-cursed polearm as swap weapon.
                   swap to it and retry */
                cmdq_add_ec(CQ_CANNED, doswapweapon);
                cmdq_add_ec(CQ_CANNED, dofire);
                return ECMD_OK; /* haven't taken any time yet */
            } else {
                You("have no ammunition readied.");
            }
        } else {
            autoquiver();
            obj = uquiver;
            if (obj) {
                /* give feedback if quiver has now been filled; the
                   quiver suffix is left off by a flag rather than by
                   clearing the worn bit for a moment, which anything
                   that touched the quiver meanwhile would trip over */
                iflags.suppress_worn++;
                prinv("You ready:", obj, 0L);
                iflags.suppress_worn--;
            } else {
                You("have nothing appropriate for your quiver.");
            }
        }
    }

    /* if autoquiver is disabled or has failed, prompt for missile */
    if (!obj) {
        /* in case we're using ^A to repeat prior 'f' command, don't
           use direction of previous throw as getobj()'s choice here */
        gi.in_doagain = 0;

        /* this gives its own feedback about populating the quiver slot */
        res = doquiver_core("fire");
        if (res != ECMD_OK && res != ECMD_TIME)
            return res;

        /* ^A finds the quiver filled, so the letter given for it must not
           be there to be taken for the direction */
        cmdq_forget_answers();
        obj = uquiver;
    }

    if (uquiver && is_ammo(uquiver) && iflags.fireassist
        && !skip_fireassist) {
        struct obj *olauncher;

        if (uwep && is_pole(uwep) && could_pole_mon())
            return use_pole(uwep, TRUE);
        /* Try to find a launcher */
        if (ammo_and_launcher(uquiver, uwep)) {
            obj = uquiver;
        } else if (ammo_and_launcher(uquiver, uswapwep)) {
            /* swap weapons and retry fire */
            cmdq_add_ec(CQ_CANNED, doswapweapon);
            cmdq_add_ec(CQ_CANNED, dofire);
            return res;
        } else if ((olauncher = find_launcher(uquiver)) != 0) {
            /* wield launcher, retry fire */
            if (uwep && !flags.pushweapon)
                cmdq_add_ec(CQ_CANNED, doswapweapon);
            cmdq_add_ec(CQ_CANNED, dowield);
            cmdq_add_key(CQ_CANNED, olauncher->invlet);
            cmdq_add_ec(CQ_CANNED, dofire);
            return res;
        }
    }

    altres = obj ? throw_obj(obj, shotlimit) : ECMD_CANCEL;
    /* fire can take time by filling quiver (if that causes something which
       was wielded to be unwielded) even if the throw itself gets cancelled */
    return (res == ECMD_TIME) ? res : altres;
}

/* if in midst of multishot shooting/throwing, stop early */
void
endmultishot(boolean verbose)
{
    if (gm.m_shot.i < gm.m_shot.n) {
        if (verbose && !svc.context.mon_moving) {
            You("stop %s after the %d%s %s.",
                gm.m_shot.s ? "firing" : "throwing",
                gm.m_shot.i, ordin(gm.m_shot.i),
                gm.m_shot.s ? "shot" : "toss");
        }
        gm.m_shot.n = gm.m_shot.i; /* make current shot be the last */
    }
}

/* Object hits floor at hero's feet.
   Called from drop(), throwit(), hold_another_object(), litter(). */
void
hitfloor(
    struct obj *obj,
    boolean verbosely) /* usually True; False if caller has given drop mesg */
{
    if (IS_SOFT(levl[u.ux][u.uy].typ) || u.uinwater || u.uswallow) {
        dropy(obj);
        return;
    }
    if (IS_ALTAR(levl[u.ux][u.uy].typ)) {
        doaltarobj(obj);
    } else if (verbosely) {
        const char *verb = (obj->otyp == WAN_STRIKING) ? "strike" : "hit";
        const char *surf = surface(u.ux, u.uy);
        struct trap *t = t_at(u.ux, u.uy);

        /* describe something that might keep the object where it is
           or precede next message stating that it falls */
        if (t && t->tseen) {
            switch (t->ttyp) {
            case TRAPDOOR:
                surf = "trap door";
                break;
            case HOLE:
                surf = "edge of the hole";
                break;
            case PIT:
            case SPIKED_PIT:
                surf = "edge of the pit";
                break;
            default:
                break;
            }
        }
        pline("%s %s the %s.", Doname2(obj), otense(obj, verb), surf);
    }

    if (hero_breaks(obj, u.ux, u.uy, BRK_FROM_INV))
        return;
    if (ship_object(obj, u.ux, u.uy, FALSE))
        return;
    dropz(obj, TRUE);
}

/*
 * Walk a path from src_cc to dest_cc, calling a proc for each location
 * except the starting one.  If the proc returns FALSE, stop walking
 * and return FALSE.  If stopped early, dest_cc will be the location
 * before the failed callback.
 */
boolean
walk_path(
    coord *src_cc, coord *dest_cc,
    boolean (*check_proc)(genericptr_t, coordxy, coordxy),
    genericptr_t arg)
{
    int err;
    coordxy x, y, dx, dy, x_change, y_change, i, prev_x, prev_y;
    boolean keep_going = TRUE;

    /* Use Bresenham's Line Algorithm to walk from src to dest.
     *
     * This should be replaced with a more versatile algorithm
     * since it handles slanted moves in a suboptimal way.
     * Going from 'x' to 'y' needs to pass through 'z', and will
     * fail if there's an obstacle there, but it could choose to
     * pass through 'Z' instead if that way imposes no obstacle.
     *     ..y          .Zy
     *     xz.    vs    x..
     * Perhaps we should check both paths and accept whichever
     * one isn't blocked.  But then multiple zigs and zags could
     * potentially produce a meandering path rather than the best
     * attempt at a straight line.  And (*check_proc)() would
     * need to work more like 'travel', distinguishing between
     * testing a possible move and actually attempting that move.
     */
    dx = dest_cc->x - src_cc->x;
    dy = dest_cc->y - src_cc->y;
    prev_x = x = src_cc->x;
    prev_y = y = src_cc->y;

    if (dx < 0) {
        x_change = -1;
        dx = -dx;
    } else {
        x_change = 1;
    }
    if (dy < 0) {
        y_change = -1;
        dy = -dy;
    } else {
        y_change = 1;
    }
    i = err = 0;
    if (dx < dy) {
        while (i++ < dy) {
            prev_x = x;
            prev_y = y;
            y += y_change;
            err += dx << 1;
            if (err > dy) {
                x += x_change;
                err -= dy << 1;
            }
            /* check for early exit condition */
            if (!(keep_going = (*check_proc)(arg, x, y)))
                break;
        }
    } else {
        while (i++ < dx) {
            prev_x = x;
            prev_y = y;
            x += x_change;
            err += dy << 1;
            if (err > dx) {
                y += y_change;
                err -= dx << 1;
            }
            /* check for early exit condition */
            if (!(keep_going = (*check_proc)(arg, x, y)))
                break;
        }
    }

    if (keep_going)
        return TRUE; /* successful */

    dest_cc->x = prev_x;
    dest_cc->y = prev_y;
    return FALSE;
}

/* hack for hurtle_step() -- it ought to be changed to take an argument
   indicating lev/fly-to-dest vs lev/fly-to-dest-minus-one-land-on-dest
   vs drag-to-dest; original callers use first mode, jumping wants second,
   grappling hook backfire and thrown chained ball need third */
boolean
hurtle_jump(genericptr_t arg, coordxy x, coordxy y)
{
    boolean res;
    long save_EWwalking = EWwalking;

    /* prevent jumping over water from being placed in that water */
    EWwalking |= I_SPECIAL;
    res = hurtle_step(arg, x, y);
    /* take back only the flag set here; a crash along the way can
       return a polymorphed hero to a natural form whose break_armor()
       pushes water walking boots off */
    if (!(save_EWwalking & I_SPECIAL))
        EWwalking &= ~I_SPECIAL;
    return res;
}

/* a flight or a slip has ended in water and the hero can act again; what
   the hero was busy with before it (armor going on or coming off, say) is
   finished, or it would wait for the end of some other helplessness */
staticfn void
can_move_again(void)
{
    if (ga.afternmv)
        unmul((char *) 0);
    else
        gm.multi = 0;
}

/*
 * Single step for the hero flying through the air from jumping, flying,
 * etc.  Called from hurtle() and jump() via walk_path().  We expect the
 * argument to be a pointer to an integer -- the range -- which is
 * used in the calculation of points off if we hit something.
 *
 * Bumping into monsters won't cause damage but will wake them and make
 * them angry.  Auto-pickup isn't done, since you don't have control over
 * your movements at the time.
 *
 * Possible additions/changes:
 *      o really attack monster if we hit one
 *      o set stunned if we hit a wall or door
 *      o reset nomul when we stop
 *      o creepy feeling if pass through monster (if ever implemented...)
 *      o bounce off walls
 *      o let jumps go over boulders
 */
boolean
hurtle_step(genericptr_t arg, coordxy x, coordxy y)
{
    coordxy ox, oy;
    int *range = (int *) arg;
    struct obj *obj;
    struct monst *mon;
    boolean may_pass = TRUE, via_jumping, stopping_short, prizedoor,
            leave_diag;
    struct trap *ttmp;
    struct rm *lev;
    int ltyp, dmg = 0, otyp = 0;

    if (*range == 0) {
        return FALSE; /* previous step wants to stop now */
    } else if (!isok(x, y)) {
        You_feel("the spirits holding you back.");
        return FALSE;
    }
    nhUse(otyp);
    via_jumping = (EWwalking & I_SPECIAL) != 0L;
    stopping_short = (via_jumping && *range < 2);
    lev = &levl[x][y];
    ltyp = lev->typ;
    /* a trapped sokoban prize door stops a phasing hero as well */
    prizedoor = (closed_door(x, y) && (lev->doormask & D_TRAPPED) != 0
                 && In_sokoban(&u.uz));
    /* a flight leaves a door that still has its frame at a slant no
       more than a step does, and the frame is met ahead of whatever
       lies past it; a jump was judged by its whole path before it
       began, and a phasing hero has no frame to meet */
    leave_diag = (!via_jumping && !Passes_walls
                  && x != u.ux && y != u.uy
                  && IS_DOOR(levl[u.ux][u.uy].typ)
                  && !doorless_door(u.ux, u.uy));

    if (leave_diag
        || (!(Passes_walls && !prizedoor && (may_pass = may_passwall(x, y)))
            && !(IS_TREES(ltyp) && Passes_trees
                 && (may_pass = may_passtree(x, y))))) {
        const char *why = NULL;
        int searxtra = 0;
        /* the Rogue level's doorways hold no doors but a flight enters
           one at a slant no more than it does an open door; a jump was
           judged by its whole path, which lets it into one */
        boolean diagonal = (u.ux - x) != 0 && (u.uy - y) != 0,
                open_door = IS_DOOR(ltyp)
                            && ((lev->doormask & D_ISOPEN) != 0
                                || (Is_rogue_level(&u.uz) && !via_jumping)),
                odoor_diag = open_door && diagonal,
                frame = odoor_diag || leave_diag;

        if (frame || IS_OBSTRUCTED(levl[x][y].typ) || closed_door(x, y)) {
            why = frame ? "bumping into a door frame"
                  : IS_TREES(ltyp) ? "bumping into a tree"
                    : IS_OBSTRUCTED(ltyp) ? "bumping into a wall"
                      : "bumping into a closed door";
            if (frame)
                You("hit the door frame!");
            pline("Ouch!");
        } else if (ltyp == IRONBARS) {
            otyp = IRON;
            why = "crashing into iron bars";
            You("crash into some iron bars.  Ouch!");
            if (Hate_material(IRON) && !(Barkskin || Stoneskin)) {
                pline_The("iron hurts to touch!");
                searxtra = sear_damage(IRON);
            }
        } else if ((obj = sobj_at(BOULDER, x, y)) != 0) {
            otyp = MINERAL;
            why = "bumping into a boulder";
            You("bump into a %s.  Ouch!", xname(obj));
        }  else if (!may_pass) {
            /* did we hit a no-dig non-wall position? */
            why = "touching the edge of the universe";
            You("smack into something!");
        } else if (diagonal
                   && bad_rock(&gy.youmonst, u.ux, y)
                   && bad_rock(&gy.youmonst, x, u.uy)) {
            boolean too_much = (gi.invent
                       && (inv_weight() + weight_cap() > WT_TOOMUCH_DIAGONAL));

            if (bigmonst(gy.youmonst.data) || too_much) {
                why = "wedging into a narrow crevice";
                You("%sget forcefully wedged into a crevice.",
                    too_much ? "and all your belongings " : "");
            }
        }
        if (why) {
            dmg = rnd(2 + *range) + searxtra;
            losehp(Maybe_Adjust_Phys(dmg, otyp), why, KILLED_BY);
            wake_nearto(x, y, 10);
            return FALSE;
        }
    }

    /* a shopkeeper bars the diagonal way past his post to a hero flung
       or jumping through it, as he does to one walking; the hero stops
       short of the square, so nothing standing on it is bumped */
    if (shk_bars_way(u.ux, u.uy, x, y, FALSE))
        return FALSE;

    if ((mon = m_at(x, y)) != 0
#if 0   /* we can't include these two exceptions unless we know we're
         * going to end up past the current spot rather than on it;
         * for that, we need to know that the range is not exhausted
         * and also that the next spot doesn't contain an obstacle */
        && !(mon->mundetected && hides_under(mon) && (Flying || Levitation))
        && !(mon->mundetected && mon->data->mlet == S_EEL
             && (Flying || Levitation || Wwalking))
#endif
        ) {
        const char *mnam;
        int glyph = glyph_at(x, y);

        mon->mundetected = 0; /* wakeup() will handle mimic */
        /* after unhiding; combination of a_monnam() and some_mon_nam();
           yields "someone" or "something" instead of "it" for unseen mon */
        mnam = x_monnam(mon, ARTICLE_A, (char *) 0,
                        ((has_mgivenname(mon)
                          ? (SUPPRESS_SADDLE | SUPPRESS_BARDING) : 0)
                         | AUGMENT_IT),
                        FALSE);
        if (!glyph_is_monster(glyph) && !glyph_is_invisible(glyph))
            You("find %s by bumping into %s.", mnam, noit_mhim(mon));
        else
            You("bump into %s.", mnam);
        wakeup(mon, FALSE);
        if (!canspotmon(mon))
            map_invisible(mon->mx, mon->my);
        /* colliding with a peaceful is not the hero's fault when
           knocked back, but a voluntary jump through a square with
           a remembered monster or 'I' mark is a knowing act; test
           the glyph cached above, before any map update */
        if (via_jumping
            && (glyph_is_monster(glyph) || glyph_is_invisible(glyph)))
            setmangry(mon, FALSE);
        else
            setmangry_accidental(mon, FALSE);
        if (touch_petrifies(mon->data)
            /* this is a bodily collision, so check for body armor */
            && !uarmu && !uarm && !uarmc) {
            Sprintf(svk.killer.name, "bumping into %s",
                    an(pmname(mon->data, NEUTRAL)));
            instapetrify(svk.killer.name);
        }
        if (touch_petrifies(gy.youmonst.data)
            && !which_armor(mon, W_ARMU | W_ARM | W_ARMC)) {
            minstapetrify(mon, TRUE);
        }
        wake_nearto(x, y, 10);
        return FALSE;
    }

    if ((u.ux - x) && (u.uy - y)
        && bad_rock(&gy.youmonst, u.ux, y)
        && bad_rock(&gy.youmonst, x, u.uy)) {
        /* Move at a diagonal. */
        if (Sokoban) {
            You("come to an abrupt halt!");
            return FALSE;
        }
    }

    /* only now that nothing is in the way does the hero enter or leave gas
       clouds and the like; a flight that stops short changes nothing */
    if (!in_out_region(x, y))
        return FALSE;

    /* caller has already determined that dragging the ball is allowed;
       if ball is carried we might still need to drag the chain */
    if (Punished) {
        int bc_control;
        coordxy ballx, bally, chainx, chainy;
        boolean cause_delay;

        if (drag_ball(x, y, &bc_control, &ballx, &bally, &chainx,
                      &chainy, &cause_delay, TRUE))
            move_bc(0, bc_control, ballx, bally, chainx, chainy);
    }

    /* leaving a shop is judged by the square the hero comes from */
    u.ux0 = ox = u.ux;
    u.uy0 = oy = u.uy;
    u_on_newpos(x, y); /* set u.<ux,uy>, u.usteed-><mx,my>; cliparound(); */
    flight_end = FLIGHT_MOVED; /* off the square the flight began on */
    newsym(ox, oy);    /* update old position */
    vision_recalc(1);  /* update for new position */
    flush_screen(1);
    /* if terrain type changes, levitation or flying might become blocked
       or unblocked; might issue message, so do this after map+vision has
       been updated for new location instead of right after u_on_newpos() */
    if (ltyp != levl[ox][oy].typ)
        switch_terrain();

    /* might be entering a special room (treasure zoo, thrown room, &c) that
       has a first-time entry message, or leaving shop with unpaid goods */
    check_special_room(FALSE);
    /* a shopkeeper roused by the arrival gets a move, which can send the
       hero somewhere else, as it can the steed in mhurtle_step(); whatever
       did that set the hero down too. A jump is left as it was: jump()
       makes its own landing at the end of the path */
    if (!via_jumping && !u_at(x, y)) {
        flight_end = FLIGHT_LANDED;
        return FALSE;
    }

    if (is_pool(x, y) && !u.uinwater) {
        /* a pool or a moat is flown over, to be met only if the flight
           ends there (hurtle()); a wall of water is flown into */
        if (is_waterwall(x, y)) {
            /* this is the landing a deferred one was waiting for (a steed
               lost in the wall earlier this move) */
            gp.pending_landing = LANDING_NONE;
            /* couldn't move while hurtling; allow movement now so that
               drown() will give a chance to crawl out of pool and survive */
            can_move_again();
            /* boots that finish coming off there, or a prayer that ends a
               polymorph, can have dealt with the water already */
            if (!u.utotype && u_at(x, y) && is_waterwall(x, y)
                && !u.uinwater)
                (void) drown();
            flight_end = FLIGHT_LANDED;
            return FALSE;
        } else if (!Is_waterlevel(&u.uz) && !stopping_short
                   && !flight_slip) {
            Norep("You move over %s.", an(is_moat(x, y) ? "moat" : "pool"));
        }
    } else if (levl[x][y].typ == LAVAWALL) {
        /* a wall of lava is flown into as well: the flight ends in it, and
           the landing (hurtle(), or teleds() for a jump) burns the hero */
        *range = 0;
        return TRUE;
    } else if (is_lava(x, y) && !stopping_short && !flight_slip) {
        Norep("You move over some lava.");
    } else if (is_open_air(x, y) && !stopping_short && !flight_slip) {
        Norep("You pass over the chasm.");
    }

    /* FIXME:
     * Each trap should really trigger on the recoil if it would
     * trigger during normal movement. However, not all the possible
     * side-effects of this are tested [as of 3.4.0] so we trigger
     * those that we have tested, and offer a message for the ones
     * that we have not yet tested.
     */
    if ((ttmp = t_at(x, y)) != 0) {
        if (stopping_short) {
            ; /* see the comment above hurtle_jump() */
        } else if (ttmp->ttyp == MAGIC_PORTAL) {
            dotrap(ttmp, NO_TRAP_FLAGS);
            flight_end = FLIGHT_LANDED;
            return FALSE;
        } else if (ttmp->ttyp == VIBRATING_SQUARE) {
            pline("The ground vibrates as you pass it.");
            dotrap(ttmp, NO_TRAP_FLAGS); /* doesn't print messages */
        } else if (ttmp->ttyp == FIRE_TRAP_SET
                   || ttmp->ttyp == ICE_TRAP_SET) {
            dotrap(ttmp, NO_TRAP_FLAGS);
        } else if ((is_pit(ttmp->ttyp) || is_hole(ttmp->ttyp)) && Sokoban) {
            /* air currents overcome the recoil in Sokoban;
               when jumping, caller performs last step and enters trap */
            if (!via_jumping)
                dotrap(ttmp, NO_TRAP_FLAGS);
            *range = 0;
            return TRUE;
        } else {
            if (ttmp->tseen)
                You("pass right over %s.", an(trapname(ttmp->ttyp, FALSE)));
        }
    }
    /* a trap set off in passing can send the hero somewhere else too
       (fire that melts the ice under a hero who is then life-saved out
       of the water); the flight ends where that set them down */
    if (!via_jumping && !u_at(x, y)) {
        flight_end = FLIGHT_LANDED;
        return FALSE;
    }
    if (--*range < 0) /* make sure our range never goes negative */
        *range = 0;
    if (*range != 0)
        nh_delay_output();
    return TRUE;
}

/* is mon the hero's steed, held in place along with its rider the way
   hurtle() refuses to move the hero: trapped or tethered (u.utrap), held
   by u.ustuck, or chained to a ball lying on the floor */
staticfn boolean
steed_held_in_place(struct monst *mon)
{
    return (mon == u.usteed
            && (u.utrap || u.ustuck || (Punished && !carried(uball))));
}

/* used by mhurtle_step() for actual hurtling and also to vary message
   if target will/won't change location when knocked back */
boolean
will_hurtle(struct monst *mon, coordxy x, coordxy y)
{
    /* the hero's own monster record holds no position */
    coordxy mx = (mon == &gy.youmonst) ? u.ux : mon->mx,
            my = (mon == &gy.youmonst) ? u.uy : mon->my;

    if (!isok(x, y))
        return FALSE;
    /* redundant when called by mhurtle() but needed for mhitm_knockback() */
    if (r_data(mon)->msize >= MZ_HUGE || mon == u.ustuck || mon->mtrapped
        || mon->mentangled || steed_held_in_place(mon) || mon->wormno)
        return FALSE;
    /* the hero's steed goes no further than a shopkeeper lets its rider;
       mhurtle_step() is the one to say so */
    if (mon == u.usteed && shk_bars_way(u.ux, u.uy, x, y, TRUE))
        return FALSE;
    /* a peaceful shopkeeper is not carried out of his own shop */
    if (shk_would_leave_shop(mon, x, y))
        return FALSE;
    /* nor is anything flung at a slant through a door's frame, which
       it could not walk through either; it stops short of it, as it
       does at a wall */
    if (diag_door_step(mx, my, x, y))
        return FALSE;
    /*
     * TODO: Treat walls, doors, iron bars, etc. specially
     * rather than just stopping before.
     */
    return goodpos(x, y, mon, MM_IGNOREWATER | MM_IGNORELAVA | MM_IGNOREAIR);
}

staticfn boolean
mhurtle_step(genericptr_t arg, coordxy x, coordxy y)
{
    struct monst *mon = (struct monst *) arg;
    struct monst *mtmp;

    if (!isok(x, y))
        return FALSE;

    /* a door's frame stops a slanting flight short of the square past
       it, so nobody standing there is bumped into */
    if (diag_door_step(mon->mx, mon->my, x, y))
        return FALSE;

    /* a shopkeeper bars the way past his post to a hero carried there
       by a hurtling steed, as he does to one hurtling on foot: ahead of
       a bump into whoever stands on the square, but with nothing to say
       about a square the steed could not enter anyway */
    if (mon == u.usteed
        && (m_at(x, y)
            || goodpos(x, y, mon,
                       MM_IGNOREWATER | MM_IGNORELAVA | MM_IGNOREAIR))
        && shk_bars_way(u.ux, u.uy, x, y, FALSE))
        return FALSE;

    if (will_hurtle(mon, x, y) && m_in_out_region(mon, x, y)) {
        int res;

        /* m_in_out_region transition callback may kill mon;
           no current region triggers this, but guard against future ones */
        if (DEADMONSTER(mon))
            return FALSE;

        if (mon != u.usteed) {
            remove_monster(mon->mx, mon->my);
            newsym(mon->mx, mon->my);
            place_monster(mon, x, y);
            newsym(mon->mx, mon->my);
        } else {
            /* steed is hurtling, move hero which will also move steed;
               the rider enters or leaves gas clouds and the like too, and
               a carried ball's chain comes along, as in hurtle_step() */
            if (!in_out_region(x, y))
                return FALSE;
            if (Punished) {
                int bc_control;
                coordxy ballx, bally, chainx, chainy;
                boolean cause_delay;

                if (drag_ball(x, y, &bc_control, &ballx, &bally, &chainx,
                              &chainy, &cause_delay, TRUE))
                    move_bc(0, bc_control, ballx, bally, chainx, chainy);
            }
            u.ux0 = u.ux, u.uy0 = u.uy;
            u_on_newpos(x, y);
            newsym(u.ux0, u.uy0); /* update old position */
            vision_recalc(0); /* new location => different lines of sight */
            /* a wall of water or lava blocks the rider's own flight */
            if (levl[u.ux0][u.uy0].typ != levl[x][y].typ)
                switch_terrain();
            /* the rider may have been carried into or out of a shop or
               other special room, as in hurtle_step(); a shopkeeper
               roused by the arrival gets a move, which can be a blow
               that kills the steed, unseats its rider or sends the
               pair somewhere else */
            check_special_room(FALSE);
            if (DEADMONSTER(mon) || mon != u.usteed || !u_at(x, y))
                return FALSE;
        }
        flush_screen(1);
        nh_delay_output();
        set_apparxy(mon);
        /* a wall of water or lava is flown into, not through */
        if (is_waterwall(x, y) || levl[x][y].typ == LAVAWALL)
            return FALSE;
        res = mintrap(mon, HURTLING);
        /* a trap can kill without saying so (fire melting the ice
           under it) */
        if (res == Trap_Killed_Mon
            || res == Trap_Caught_Mon
            || res == Trap_Moved_Mon
            || DEADMONSTER(mon))
            return FALSE;
        return TRUE;
    }
    if ((mtmp = m_at(x, y)) != 0 && mtmp != mon) {
        if (canseemon(mon) || canseemon(mtmp))
            pline("%s bumps into %s.", Monnam(mon), a_monnam(mtmp));
        /* when the hero sent mon flying into a monster they could
           not spot, the collision charges luck rather than
           alignment; a visible victim keeps the full penalty */
        if (svc.context.mon_moving || canspotmon(mtmp)) {
            wakeup(mtmp, !svc.context.mon_moving);
        } else {
            wakeup(mtmp, FALSE);
            setmangry_accidental(mtmp, TRUE);
        }
        /* check whether 'mon' is turned to stone by touching 'mtmp' */
        if (touch_petrifies(mtmp->data)
            && !which_armor(mon, W_ARMU | W_ARM | W_ARMC)) {
            minstapetrify(mon, !svc.context.mon_moving);
            newsym(mon->mx, mon->my);
        }
        /* and whether 'mtmp' is turned to stone by being touched by 'mon' */
        if (touch_petrifies(mon->data)
            && !which_armor(mtmp, W_ARMU | W_ARM | W_ARMC)) {
            minstapetrify(mtmp, !svc.context.mon_moving);
            newsym(mtmp->mx, mtmp->my);
        }
    } else if (u_at(x, y)) {
        /* a monster has caused 'mon' to hurtle against hero */
        pline("%s bumps into you.", Some_Monnam(mon));
        stop_occupation();
        /* check whether 'mon' is turned to stone by touching poly'd hero */
        if (Upolyd && touch_petrifies(gy.youmonst.data)
            && !which_armor(mon, W_ARMU | W_ARM | W_ARMC)) {
            /* give poly'd hero credit/blame despite a monster causing it */
            minstapetrify(mon, TRUE);
            newsym(mon->mx, mon->my);
        }
        /* and whether hero is turned to stone by being touched by 'mon' */
        if (touch_petrifies(mon->data) && !(uarmu || uarm || uarmc)) {
            Snprintf(svk.killer.name, sizeof svk.killer.name,
                     "being hit by %s",
                     /* combine m_monnam() and noname_monnam():
                        "{your,a} hurtling cockatrice" w/o assigned name */
                     x_monnam(mon, mon->mtame ? ARTICLE_YOUR : ARTICLE_A,
                              "hurtling", EXACT_NAME | SUPPRESS_NAME, FALSE));
            instapetrify(svk.killer.name);
            newsym(u.ux, u.uy);
        }
    }

    return FALSE;
}

/*
 * The player moves through the air for a few squares as a result of
 * throwing or kicking something.
 *
 * dx and dy should be the direction of the hurtle, not of the original
 * kick or throw.
 */
void
hurtle(int dx, int dy, int range, boolean verbose)
{
    hurtle_core(dx, dy, range, verbose, FALSE);
}

/* hurtle() for a hero who slips on ice (slip_or_trip()): one square, and
   a slide that ends in water leaves the hero able to crawl out, where a
   blow or a pull lands them helpless */
void
hurtle_slip(int dx, int dy)
{
    hurtle_core(dx, dy, 1, FALSE, TRUE);
}

/* the body of hurtle() and hurtle_slip() */
staticfn void
hurtle_core(
    int dx, int dy, int range,
    boolean verbose,
    boolean slipped) /* a slip, not a flight (hurtle_slip()) */
{
    coord uc, cc, save_bhitpos;
    int ended, save_flight_end;
    boolean save_flight_slip;

    /* a praying hero's shimmering light holds the hero in place; the
       prayer's helplessness, protection and closing message stay */
    if (u.uinvulnerable)
        return;

    /* The chain is stretched vertically, so you shouldn't be able to move
     * very far diagonally.  The premise that you should be able to move one
     * spot leads to calculations that allow you to only move one spot away
     * from the ball, if you are levitating over the ball, or one spot
     * towards the ball, if you are at the end of the chain.  Rather than
     * bother with all of that, assume that there is no slack in the chain
     * for diagonal movement, give the player a message and return.
     */
    if (Punished && !carried(uball)) {
        You_feel("a tug from the iron ball.");
        nomul(0);
        return;
    } else if (Passes_walls) {
        /* a phasing hero gives the push nothing solid to move */
        You("briefly wobble in place.");
        nomul(0);
        return;
    } else if (u.utrap) {
        You("are anchored by the %s.",
            (u.utraptype == TT_WEB) ? "web"
            : (u.utraptype == TT_LAVA) ? hliquid("lava")
              : (u.utraptype == TT_INFLOOR) ? surface(u.ux, u.uy)
                : (u.utraptype == TT_BURIEDBALL) ? "buried ball"
                  : (u.utraptype == TT_ENTANGLED)
                    ? (u_tree_held() ? "tree" : "entangling vegetation")
                    : "trap");
        nomul(0);
        return;
    } else if (u.usteed && u.usteed->mentangled) {
        /* vegetation holding the steed holds its rider too */
        pline("%s is anchored by the %s.", YMonnam(u.usteed),
              mon_tree_held(u.usteed) ? "tree" : "entangling vegetation");
        nomul(0);
        return;
    }

    /* make sure dx and dy are [-1,0,1] */
    dx = sgn(dx);
    dy = sgn(dy);

    if (!range || (!dx && !dy) || u.ustuck)
        return; /* paranoia */

    brief_nomul(-range, "moving through the air");
    if (verbose)
        You("%s in the opposite direction.",
            (range > 1 || !(Flying || Levitation)) ? "hurtle" : "float");
    /* if we're in the midst of shooting multiple projectiles, stop */
    endmultishot(TRUE);
    sokoban_guilt();
    uc.x = u.ux;
    uc.y = u.uy;
    /* this setting of cc is only correct if dx and dy are [-1,0,1] only */
    cc.x = u.ux + (dx * range);
    cc.y = u.uy + (dy * range);
    /* a beam or a missile further up the call stack may be using this,
       and a ray from a shopkeeper roused in passing, or a boulder or a
       land mine's fragments set off by the landing, would move it */
    save_bhitpos = gb.bhitpos;
    save_flight_end = flight_end;
    save_flight_slip = flight_slip;
    flight_end = FLIGHT_NOWHERE;
    flight_slip = slipped;
    (void) walk_path(&uc, &cc, hurtle_step, (genericptr_t) &range);
    ended = flight_end;
    /* a flight can start inside a flight (a shopkeeper roused in passing
       zaps a wand of striking); the outer one gets its own record back */
    flight_end = save_flight_end;
    flight_slip = save_flight_slip;

    /* the flight is over: the hero meets the terrain and any trap where
       they are now, unless they never left the square it began on, the
       step that ended it met those already (drowning in a wall of water,
       a magic portal) or they are on their way off the level (a hole in
       Sokoban) */
    if (ended == FLIGHT_MOVED && !u.utotype) {
        coordxy lx = u.ux, ly = u.uy;

        /* a hero who slipped can move, so drown() gives the chance to
           crawl out; one sent flying is still helpless and gets none
           (a tiny hero can drown in shallow water too) */
        if (slipped && !u.uinwater
            && (is_pool(u.ux, u.uy)
                || (is_damp_terrain(u.ux, u.uy)
                    && verysmall(gy.youmonst.data)))
            && !(Levitation || Flying || Wwalking))
            can_move_again();
        /* the flight has no square before this one: a landing that
           looked back at the square the hero last walked from would
           repeat a shopkeeper's warning at his door */
        u.ux0 = u.ux, u.uy0 = u.uy;
        spoteffects_after_flight(TRUE);
        /* teleds() has seen to this for a hero the landing sent on */
        if (u_at(lx, ly))
            invocation_message();
    }
    gb.bhitpos = save_bhitpos;
}

/* Move a monster through the air for a few squares. */
void
mhurtle(struct monst *mon, int dx, int dy, int range)
{
    coord mc, cc;
    boolean ridden = (mon == u.usteed);

    /* nor does the steed a praying hero rides go anywhere */
    if (mon == u.usteed && u.uinvulnerable)
        return;

    wakeup(mon, !svc.context.mon_moving);
    /* an angered temple priest's god answers with a bolt, which can
       strike the priest down first */
    if (DEADMONSTER(mon))
        return;
    /* at the very least, debilitate the monster; unique monsters
       resist stun most of the time and only lose one action instead
       of all accumulated movement, preventing indefinite stun-locking
       via jousting */
    if (unique_corpstat(mon->data)) {
        mon->movement -= NORMAL_SPEED;
        if (mon->movement < 0)
            mon->movement = 0;
        if (!rn2(5)
            && !(mon_resists_stun(mon) || defended(mon, AD_STUN)
                 || mon_wielding_artifact(mon, ART_TEMPEST)))
            mon->mstun = 1;
    } else {
        mon->movement = 0;
        if (!(mon_resists_stun(mon) || defended(mon, AD_STUN)
              || mon_wielding_artifact(mon, ART_TEMPEST)))
            mon->mstun = 1;
    }

    /* Is the monster stuck or too heavy to push?
     * (very large monsters have too much inertia, even floaters and flyers)
     */
    if (r_data(mon)->msize >= MZ_HUGE || mon == u.ustuck || mon->mtrapped
        || mon->mentangled || steed_held_in_place(mon) || mon->wormno) {
        if (canseemon(mon))
            pline("%s doesn't budge!", Monnam(mon));
        return;
    }

    /* Is the monster riding another monster? */
    if (has_erid(mon)) {
        if (canseemon(mon))
            pline("%s is knocked straight off %s %s!", Monnam(mon),
                  mhis(mon), l_monnam(ERID(mon)->mon_steed));
        separate_steed_and_rider(mon);
        /* rloc_to/rloc inside separate_steed_and_rider may kill mon
           via mintrap on the destination tile, or carry it off the
           level */
        if (mon_lost_in_rloc(mon))
            return;
    /* Is the monster being ridden? */
    } else if (mon->ridden_by) {
        struct monst *rider = get_mon_rider(mon);

        if (rider) {
            if (canseemon(mon))
                pline("%s is knocked out from under %s rider!", Monnam(mon),
                      mhis(mon));
            separate_steed_and_rider(rider);
            /* with nowhere to put it, the separation sends the steed -
               the monster we are about to hurtle - into limbo */
            if (mon_lost_in_rloc(mon))
                return;
        }
    }

    /* Make sure dx and dy are [-1,0,1] */
    dx = sgn(dx);
    dy = sgn(dy);
    if (!range || (!dx && !dy))
        return; /* paranoia */
    /* don't let grid bugs be hurtled diagonally */
    if (dx && dy && NODIAG(monsndx(mon->data)))
        return;

    /* undetected monster can be moved by your strike */
    if (mon->mundetected) {
        mon->mundetected = 0;
        newsym(mon->mx, mon->my);
    }
    if (M_AP_TYPE(mon))
        seemimic(mon);

    /* Send the monster along the path */
    mc.x = mon->mx;
    mc.y = mon->my;
    cc.x = mon->mx + (dx * range);
    cc.y = mon->my + (dy * range);
    (void) walk_path(&mc, &cc, mhurtle_step, (genericptr_t) mon);
    /* trap and liquid can both apply on the same square (fire trap on
       a puddle, etc); mintrap may kill mon, so re-check DEADMONSTER */
    if (!DEADMONSTER(mon) && t_at(mon->mx, mon->my))
        (void) mintrap(mon, FORCEBUNGLE);
    if (!DEADMONSTER(mon))
        (void) minliquid(mon);
    /* water or lava that the steed has survived is met by the pair of them
       now, as when they ride into it; dismount_steed() has seen to a hero
       whose steed died in it */
    if (ridden && u.usteed == mon && !u.uinwater && !u.utotype
        && is_pool_or_lava(u.ux, u.uy))
        (void) pooleffects(FALSE);
    return;
}

staticfn void
check_shop_obj(struct obj *obj, coordxy x, coordxy y, boolean broken)
{
    boolean costly_xy;
    struct monst *shkp = shop_keeper(*u.ushops);

    if (!shkp)
        return;
    /* with the shopkeeper out of his shop, what comes down on his shop
       floor again stays on his bill, as a dropped item does */
    if (!broken && !inhishop(shkp) && shk_owns_spot(shkp, x, y))
        return;

    costly_xy = costly_spot(x, y);
    if (broken || !costly_xy || *in_rooms(x, y, SHOPBASE) != *u.ushops) {
        /* thrown out of a shop or into a different shop */
        if (is_unpaid(obj))
            (void) stolen_unpaid_value(obj, u.ux, u.uy,
                                       (boolean) shkp->mpeaceful, FALSE);
        if (broken)
            obj->no_charge = 1;
    } else if (costly_xy) {
        char *oshops = in_rooms(x, y, SHOPBASE);

        /* ushops0: in case we threw while levitating and recoiled
           out of shop (most likely to the shk's spot in front of door) */
        if (*oshops == *u.ushops || *oshops == *u.ushops0) {
            if (x != shkp->mx || y != shkp->my) {
                /* unpaid things come off the bill in here as well; a
                   container that holds one can be the hero's own, or have
                   the hero's things in it, and those aren't the shop's
                   until they are sold */
                sellobj(obj, x, y);
            } else if (is_unpaid(obj)) {
                long gtg = Has_contents(obj) ? contained_gold(obj, TRUE) : 0L;

                subfrombill(obj, shkp);
                if (gtg > 0L)
                    donate_gold(gtg, shkp, TRUE);
            }
        }
    }
}

/* Will 'obj' cause damage if it falls on hero's head when thrown upward?
   Not used to handle things which break when they hit.
   Stone missile hitting hero w/ Passes_walls attribute handled separately. */
boolean
harmless_missile(struct obj *obj)
{
    int otyp = obj->otyp;

    /* this list is fairly arbitrary */
    switch (otyp) {
    case SLING:
    case EUCALYPTUS_LEAF:
    case KELP_FROND:
    case SPRIG_OF_WOLFSBANE:
    case FORTUNE_COOKIE:
    case PANCAKE:
        return TRUE;
    case RUBBER_HOSE:
    case BAG_OF_TRICKS:
        return (obj->spe < 1);
    case SACK:
    case OILSKIN_SACK:
    case BAG_OF_HOLDING:
        return !Has_contents(obj);
    default:
        if (obj->oclass == SCROLL_CLASS) /* scrolls but not all paper objs */
            return TRUE;
        if (obj->material == CLOTH)
            return TRUE;
        break;
    }
    return FALSE;
}

/*
 * Hero tosses an object upwards with appropriate consequences.
 *
 * Returns FALSE if the object is gone.
 */
staticfn boolean
toss_up(struct obj *obj, boolean hitsroof)
{
    const char *action;
    int otyp = obj->otyp;
    boolean petrifier = ((otyp == EGG || otyp == CORPSE)
                         && ismnum(obj->corpsenm)
                         && safe_touch_petrifies(obj->corpsenm));
    /* note: obj->quan == 1 */

    if (!has_ceiling(&u.uz)) {
        action = "flies up into"; /* into "the sky" or "the water above" */
    } else if (hitsroof) {
        if (breaktest(obj, u.ux, u.uy)) {
            pline("%s hits the %s.", Doname2(obj), ceiling(u.ux, u.uy));
            breakmsg(obj, !Blind);
            /* crackable armor will return True for breaktest() but will
               usually return False for breakobj() */
            if (!breakobj(obj, u.ux, u.uy, TRUE, TRUE)) {
                hitfloor(obj, FALSE);
                gt.thrownobj = 0;
                return TRUE;
            }
            return FALSE;
        }
        action = "hits";
    } else {
        action = "almost hits";
    }
    pline("%s %s the %s, then falls back on top of your %s.", Doname2(obj),
          action, ceiling(u.ux, u.uy), body_part(HEAD));

    /* object now hits you */

    if (obj->oclass == POTION_CLASS) {
        potionhit(&gy.youmonst, obj, POTHIT_HERO_THROW);
    } else if (breaktest(obj, u.ux, u.uy)) {
        int blindinc;

        /* need to check for blindness result prior to destroying obj */
        blindinc = ((otyp == CREAM_PIE || otyp == BLINDING_VENOM
                     || otyp == SNOWBALL)
                    /* AT_WEAP is ok here even if attack type was AT_SPIT */
                    && can_blnd(&gy.youmonst, &gy.youmonst, AT_WEAP, obj))
                       ? rnd(25)
                       : 0;
        breakmsg(obj, !Blind);
        if (breakobj(obj, u.ux, u.uy, TRUE, TRUE))
            obj = 0; /* it's now gone */

        switch (otyp) {
        case EGG:
            if (petrifier && !Stone_resistance
                && !(poly_when_stoned(gy.youmonst.data)
                     && polymon(stoned_form(gy.youmonst.data)))) {
                /* egg ends up "all over your face"; perhaps
                   visored helmet should still save you here */
                if (uarmh)
                    Your("%s fails to protect you.", helm_simple_name(uarmh));
                goto petrify;
            }
            FALLTHROUGH;
            /*FALLTHRU*/
        case CREAM_PIE:
        case BLINDING_VENOM:
        case SNOWBALL:
            pline("You've got %s all over your %s!",
                  (otyp == SNOWBALL) ? "snow" : "it", body_part(FACE));
            if (blindinc) {
                if ((otyp == BLINDING_VENOM || otyp == SNOWBALL) && !Blind)
                    pline("It blinds you!");
                u.ucreamed += blindinc;
                make_blinded(BlindedTimeout + (long) blindinc, FALSE);
                if (!Blind)
                    Your1(vision_clears);
            }
            break;
        default:
            break;
        }
        if (!obj)
            return FALSE;
        /* 'obj' still exists, so drop it and return True */
        hitfloor(obj, FALSE);
        gt.thrownobj = 0;
    } else if (harmless_missile(obj)) {
        pline("It doesn't hurt.");
        hitfloor(obj, FALSE);
        gt.thrownobj = 0;
    } else { /* neither potion nor other breaking object */
        /* skin turned to bark or stone feels no hated material, as in
           dmgval() */
        boolean hatemat = (Hate_material(obj->material)
                           && !(Barkskin || Stoneskin)),
                less_damage = (hard_helmet(uarmh) && !hatemat),
                harmless = (stone_missile(obj)
                            && passes_rocks(gy.youmonst.data)),
                artimsg = FALSE;
        int dmg = dmgval(&gy.youmonst, obj, &gy.youmonst);

        if ((obj->oartifact
             || ((obj->oclass == WEAPON_CLASS || is_weptool(obj)
                  || is_bullet(obj)) && obj->oprops))
            && !harmless)
            /* need a fake die roll here; rn1(18,2) avoids 1 and 20 */
            artimsg = artifact_hit((struct monst *) 0, &gy.youmonst, obj,
                                   &dmg, rn1(18, 2));

        /* propagate identified oprops to the parent stack; skip if
           ammo_stack aliases obj (single item throw) to avoid a
           redundant self-OR */
        if (ammo_stack && ammo_stack != obj)
            ammo_stack->oprops_known |= obj->oprops_known;

        if (!dmg) { /* probably wasn't a weapon; base damage on weight */
            dmg = ((int) obj->owt + (WT_TO_DMG - 1)) / WT_TO_DMG;
            dmg = (dmg <= 1) ? 1 : rnd(dmg);
            if (dmg > 6)
                dmg = 6;
            /* since obj is a non-weapon, bonuses for hated materials and
               blessed haven't been applied (otherwise '!dmg' test will
               fail when they're applicable here); we don't have to worry
               about dmgval()'s artifact light against gremlin or axe
               against woody creature since both involve weapons;
               hero-as-shade (or ghost) is hypothetical because hero can't
               polymorph into those forms */
            if (noncorporeal(gy.youmonst.data) && !shade_glare(obj))
                dmg = 0;
            if (obj->blessed && mon_hates_blessings(&gy.youmonst))
                dmg += rnd(4);
            if (hatemat)
                dmg += rnd(sear_damage(obj->material));
        }
        if (dmg > 2 && less_damage)
            dmg = (dmg > 2 ? dmg - 2 : 2);
        if (dmg > 0)
            dmg += u.udaminc;
        if (dmg < 0)
            dmg = 0; /* beware negative rings of increase damage */
        dmg = Maybe_Adjust_Phys(dmg, otyp);

        if (uarmh) {
            /* note: 'harmless' and 'petrifier' are mutually exclusive */
            if (obj->owt >= 400 && is_glass(uarmh)
                && break_glass_obj(uarmh)) {
                ; /* the helm is gone; it protects nothing. a glass helm
                     usually only cracks here - it takes the fourth
                     crack to destroy it */
            } else if ((less_damage && dmg < (Upolyd ? u.mh : u.uhp))
                       || harmless) {
                if (!artimsg) {
                    if (!harmless && dmg > 2) /* !harmless => less_damage */
                        Your("helmet only slightly protects you.");
                    else if (!harmless)
                        pline("Fortunately, you are wearing a hard helmet.");
                    else
                        pline("Unfortunately, you are wearing %s.",
                              an(helm_simple_name(uarmh))); /* helm or hat */
                }

            /* helmet definitely protects you when it blocks petrification */
            } else if (!petrifier) {
                if (flags.verbose)
                    Your("%s does not protect you.", helm_simple_name(uarmh));
            }
            /* stone missile against hero in xorn form would have been
               harmless, but hitting a worn helmet negates that */
            harmless = FALSE;
        } else if (petrifier && !Stone_resistance
                   && !(poly_when_stoned(gy.youmonst.data)
                        && polymon(stoned_form(gy.youmonst.data)))) {
 petrify:
            svk.killer.format = KILLED_BY;
            /* what goes up... */
            Strcpy(svk.killer.name, "elementary physics");
            You("turn to stone.");
            if (obj)
                dropy(obj); /* bypass most of hitfloor() */
            gt.thrownobj = 0;  /* now either gone or on floor */
            done(STONING);
            return obj ? TRUE : FALSE;
        }
        if (hatemat) {
            searmsg(&gy.youmonst, &gy.youmonst, obj, FALSE);
            exercise(A_CON, FALSE);
        }
        if (harmless)
            hit(thesimpleoname(obj), &gy.youmonst, " but doesn't hurt.");

        hitfloor(obj, TRUE);
        gt.thrownobj = 0;
        if (!harmless)
            losehp(dmg, "falling object", KILLED_BY_AN);
    }
    return TRUE;
}

/* return true for weapon meant to be thrown; excludes ammo */
boolean
throwing_weapon(struct obj *obj)
{
    return (boolean) (is_missile(obj) || is_spear(obj)
                      /* daggers and knife (excludes scalpel) */
                      || (is_blade(obj) && !is_sword(obj)
                          && (objects[obj->otyp].oc_dir & PIERCE))
                      /* special cases [might want to add AXE]; the thrown
                         hammer is the heavy one, Mjollnir's base */
                      || obj->otyp == HEAVY_WAR_HAMMER || obj->otyp == AKLYS);
}

/* the currently thrown object is returning to you (not for boomerangs
   or tethered weapons) */
staticfn void
sho_obj_return_to_u(struct obj *obj)
{
    /* might already be our location (bounced off a wall) */
    if ((u.dx || u.dy) && (gb.bhitpos.x != u.ux || gb.bhitpos.y != u.uy)) {
        int x = gb.bhitpos.x - u.dx, y = gb.bhitpos.y - u.dy;

        tmp_at(DISP_FLASH, obj_to_glyph(obj, rn2_on_display_rng));
        while (isok(x,y) && (x != u.ux || y != u.uy)) {
            tmp_at(x, y);
            nh_delay_output();
            x -= u.dx;
            y -= u.dy;
        }
        tmp_at(DISP_END, 0);
    }
}

staticfn void
throwit_return(boolean clear_thrownobj)
{
    iflags.returning_missile = (genericptr_t) 0;
    if (clear_thrownobj)
        gt.thrownobj = (struct obj *) 0;
}

staticfn void
swallowit(struct obj *obj)
{
    if (obj != uball) {
        (void) mpickobj(u.ustuck, obj); /* clears 'gt.thrownobj' */
        throwit_return(FALSE);
    } else
        throwit_return(TRUE);
}

/* thrown object hits a monster.
   mon may be NULL.
   returns TRUE if shopkeeper caught the object.
   may delete object, clearing gt.thrownobj */
boolean
throwit_mon_hit(struct obj *obj, struct monst *mon)
{
    if (mon) {
        boolean obj_gone, kind_potion;

        if (mon->isshk && obj->where == OBJ_MINVENT && obj->ocarry == mon) {
            return TRUE;
        }
        (void) snuff_candle(obj);
        gn.notonhead = (gb.bhitpos.x != mon->mx || gb.bhitpos.y != mon->my);
        /* checked before thitmonst(), which may use up obj; for these
           potions thrown at a shopkeeper it only returns 1 when one
           hits and breaks */
        kind_potion = (obj->otyp == POT_HEALING
                       || obj->otyp == POT_EXTRA_HEALING
                       || obj->otyp == POT_FULL_HEALING
                       || obj->otyp == POT_GAIN_ABILITY
                       || obj->otyp == POT_RESTORE_ABILITY
                       || obj->otyp == POT_SPEED);
        obj_gone = thitmonst(mon, obj);
        if (!obj_gone && ammo_stack && ammo_stack != obj)
            ammo_stack->oprops_known |= obj->oprops_known;
        /* Monster may have been tamed; this frees old mon [obsolete] */
        mon = m_at(gb.bhitpos.x, gb.bhitpos.y);

        /* [perhaps this should be moved into thitmonst or hmon];
           a kind potion that hits him does not anger him, a miss
           still does */
        if (mon && mon->isshk && !(kind_potion && obj_gone)
            && (!inside_shop(u.ux, u.uy)
                || !strchr(in_rooms(mon->mx, mon->my, SHOPBASE), *u.ushops)))
            hot_pursuit(mon);

        if (obj_gone)
            gt.thrownobj = (struct obj *) 0;
    }
    return FALSE;
}

/* a missile that slipped as it was thrown is heading straight down;
   it hits the thrower's leg first */
staticfn void
slip_hits_leg(struct obj *obj)
{
    /* skin turned to bark or stone feels no hated material, as in
       dmgval() */
    boolean hatemat = (Hate_material(obj->material)
                       && !(Barkskin || Stoneskin));
    int dmg = dmgval(&gy.youmonst, obj, &gy.youmonst);
    char killbuf[BUFSZ];

    /* track it already, so a fatal hit leaves the missile on the map
       (done_object_cleanup()) instead of in limbo */
    gt.thrownobj = obj;
    You("hit yourself in the %s!", body_part(LEG));
    if (obj->oartifact
        || ((obj->oclass == WEAPON_CLASS || is_weptool(obj)
             || is_bullet(obj)) && obj->oprops))
        /* need a fake die roll here; rn1(18,2) avoids 1 and 20 */
        (void) artifact_hit((struct monst *) 0, &gy.youmonst, obj, &dmg,
                            rn1(18, 2));
    if (ammo_stack && ammo_stack != obj)
        ammo_stack->oprops_known |= obj->oprops_known;
    if (dmg > 0)
        dmg += u.udaminc;
    if (dmg < 0)
        dmg = 0; /* beware negative rings of increase damage */
    dmg = Maybe_Adjust_Phys(dmg, obj->otyp);
    if (hatemat) {
        /* dmgval() already added the extra damage */
        searmsg(&gy.youmonst, &gy.youmonst, obj, FALSE);
        exercise(A_CON, FALSE);
    }
    Sprintf(killbuf, "hitting %sself with a cursed projectile", uhim());
    losehp(dmg, killbuf, KILLED_BY);
}

/* how far a thrown or fired object goes ('range') and, for a thrower who
   is levitating or on the Plane of Air, how far the throw pushes the hero
   back ('urange'); underwater it is 1 here, and throwit() rolls for the
   turbulence that stops most throws there;
   returns the throw units that it starts from, 20 for a boulder */
int
calc_othrow_ranges(struct obj *obj, enum toss_types toss_type,
                  const struct throw_and_return_weapon *arw,
                  boolean tethered_weapon,
                  int *range, int *urange)
{
    int throw_units;
    boolean crossbowing =
        (toss_type == launcher_fired_ammo && weapon_type(uwep) == P_CROSSBOW);

    /* crossbow range is independent of strength */
    *urange = (crossbowing ? 18 : (int) ACURRSTR) / 2;

    /* hard limit this so crossbows will fire further
     * than anything except a superstrong elf wielding a
     * racial bow, or a samurai with his yumi */
    if (*urange > 9)
        *urange = 9;

    /* balls are easy to throw or at least roll;
     * also, this insures the maximum range of a ball is greater
     * than 1, so the effects from throwing attached balls are
     * actually possible
     */
    if (obj->otyp == HEAVY_IRON_BALL)
        *range = *urange - (int) (obj->owt / 100);
    else
        *range = *urange - (int) (obj->owt / 40);
    if (obj == uball) {
        if (u.ustuck)
            *range = 1;
        else if (*range >= 5)
            *range = 5;
    }
    if (*range < 1)
        *range = 1;

    if (toss_type == launcher_fired_ammo) {
        if (crossbowing) {
            if (is_art(uwep, ART_CROSSBOW_OF_CARL))
                *range += 12; /* divine workmanship */
            else if (uwep->otyp == DARK_ELVEN_HAND_CROSSBOW)
                *range += 8; /* not strength dependent; smaller */
            else
                *range += 10; /* not strength dependent */
        } else {
            switch (uwep->otyp) {
            case ELVEN_BOW:
            case DARK_ELVEN_BOW:
            case YUMI:
                *range += *urange + 2; /* better workmanship */
                break;
            case ORCISH_BOW:
                *range += *urange - 2; /* orcish gear sucks */
                break;
            case BOW:
                if (is_art(uwep, ART_LONGBOW_OF_DIANA))
                    *range += *urange + 3; /* divine workmanship */
                else
                    *range += *urange;
                break;
            case SLING:
                *range += (int) *urange / 2;
                break;
            default:
                break;
            }
        }
    } else if (toss_type == hand_tossed_ammo && obj->oclass != GEM_CLASS) {
        /* thrown by hand it gets half the power as well as half the
           range, or a levitating thrower would be pushed back as far as
           by something heavy */
        *range /= 2;
        *urange /= 2;
    }
    throw_units = (obj->otyp == BOULDER) ? 20 : *urange;

    if (Is_airlevel(&u.uz) || Levitation) {
        /* action, reaction... */
        *urange -= *range;
        if (*urange < 1)
            *urange = 1;
        *range -= *urange;
        if (*range < 1)
            *range = 1;
    }

    if (obj->otyp == BOULDER)
        *range = 20; /* you must be giant */
    else if (is_art(obj, ART_MJOLLNIR))
        *range = (*range + 1) / 2; /* it's heavy */
    else if (is_art(obj, ART_XIUHCOATL))
        *range = (*range + 2); /* not heavy at all */
    else if (tethered_weapon) /* primary weapon is aklys or Hammer */
        /* range of a tethered_weapon is limited by the
           length of the attached cord [implicit aspect of item];
           the Hammer of the Gods has no arwep[] entry and takes
           the aklys's cord (weapon.c's AKLYS_LIM) */
        *range = min(*range, arw ? isqrt(arw->range) : BOLT_LIM / 2);
    else if (obj == uball && u.utrap && u.utraptype == TT_INFLOOR)
        *range = 1;

    if (Underwater)
        *range = 1;
    return throw_units;
}

/* throw an object, NB: obj may be consumed in the process */
void
throwit(
    struct obj *obj,
    long wep_mask,       /* used to re-equip returning boomerang */
    boolean twoweap,     /* used to restore twoweapon mode if
                          * wielded weapon returns */
    struct obj *oldslot) /* for thrown-and-return used with !fixinv */
{
    struct monst *mon;
    int range = 0, urange = 0;
    const struct throw_and_return_weapon *arw = autoreturn_weapon(obj);
    boolean impaired = (Confusion || Stunned || Blind
                        || Hallucination || Fumbling),
            tethered_weapon = ((wep_mask & W_WEP) != 0
                               && ((arw && arw->tethered)
                                   || hammer_tethers(obj))),
            tether_released_msg = FALSE;
    enum toss_types toss_type =
        (!is_ammo(obj)                    ? hand_tossed_obj
         : (ammo_and_launcher(obj, uwep)) ? launcher_fired_ammo
                                          : hand_tossed_ammo);

    gn.notonhead = FALSE; /* reset potentially stale value */
    if (((obj->cursed && u.ualign.type != A_NONE)
         || (Role_if(PM_CLERIC) && (is_pierce(obj) || is_slash(obj)))
         || obj->greased)
        && (u.dx || u.dy) && !rn2(7)) {
        boolean slipok = TRUE;

        if (toss_type == launcher_fired_ammo) {
            pline("%s!", Tobjnam(obj, "misfire"));
        } else {
            /* only slip if it's greased or meant to be thrown */
            if (obj->greased || throwing_weapon(obj))
                /* BUG: this message is grammatically incorrect if obj has
                   a plural name; greased gloves or boots for instance. */
                pline("%s as you throw it!", Tobjnam(obj, "slip"));
            else
                slipok = FALSE;
        }
        if (slipok) {
            u.dx = rn2(3) - 1;
            u.dy = rn2(3) - 1;
            if (!u.dx && !u.dy) {
                u.dz = 1;
                /* only a weapon, weapon-tool or ammo hits the leg;
                   anything else just falls at your feet */
                if (obj->oclass == WEAPON_CLASS || is_weptool(obj)
                    || is_ammo(obj))
                    slip_hits_leg(obj);
            }
            impaired = TRUE;
        }
    }

    if ((u.dx || u.dy || (u.dz < 1))
        && calc_capacity((int) obj->owt) > SLT_ENCUMBER
        && (Upolyd ? (u.mh < 5 && u.mh != u.mhmax)
                   : (u.uhp < 10 && u.uhp != u.uhpmax))
        && obj->owt > (unsigned) ((Upolyd ? u.mh : u.uhp) * 2)
        && !Is_airlevel(&u.uz)) {
        You("have so little stamina, %s drops from your grasp.",
            the(xname(obj)));
        exercise(A_CON, FALSE);
        u.dx = u.dy = 0;
        u.dz = 1;
    }

    gt.thrownobj = obj;
    gt.thrownobj->how_lost = LOST_THROWN;
    iflags.returning_missile = AutoReturn(obj, wep_mask) ? (genericptr_t) obj
                                                         : (genericptr_t) 0;
    /* NOTE:  No early returns after this point or returning_missile
       will be left with a stale pointer. */

    if (u.uswallow) {
        if (obj == uball) {
            uball->ox = uchain->ox = u.ux;
            uball->oy = uchain->oy = u.uy;
        }
        mon = u.ustuck;
        gb.bhitpos.x = mon->mx;
        gb.bhitpos.y = mon->my;
        if (tethered_weapon)
            tmp_at(DISP_TETHER, obj_to_glyph(obj, rn2_on_display_rng));
    } else if (u.dz) {
        if (u.dz < 0
            /* Mjollnir and Xiuhcoatl must be wielded to be thrown--caller
               verifies this; aklys and the Hammer of the Gods must be
               wielded as primary to return when thrown */
            && iflags.returning_missile
            && !impaired) {
            pline("%s the %s and returns to your %s!", Tobjnam(obj, "hit"),
                  ceiling(u.ux, u.uy), body_part(HAND));
            obj = return_throw_to_inv(obj, wep_mask, twoweap, oldslot);
            if (obj)
                retouch_object(&obj, !uarmg, TRUE);
            /* retouch_object may NULL obj (e.g. hero changed state
               mid-flight and can no longer safely handle the artifact) */
            if (obj && artifact_light(obj) && !obj->lamplit) {
                unsigned oid = obj->o_id;

                begin_burn(obj, FALSE);
                /* the light can hurt a light-hating hero back into a
                   natural form that can't handle the weapon */
                if (!Blind && o_on(oid, gi.invent) == obj && obj->lamplit)
                    pline("%s to shine %s!", Tobjnam(obj, "begin"),
                          arti_light_description(obj));
            }
        } else if (u.dz < 0) {
            (void) toss_up(obj, rn2(5) && !Underwater);
        } else if (u.dz > 0 && u.usteed && obj->oclass == POTION_CLASS
                   && rn2(6)) {
            /* alternative to prayer or wand of opening/spell of knock
               for dealing with cursed saddle:  throw holy water > */
            potionhit(u.usteed, obj, POTHIT_HERO_THROW);
        } else if (u.dz > 0 && u.usteed
                   && dogfood(u.usteed, obj) <= ACCFOOD) {
            /* feed the steed; on success tamedog() has consumed the food
               and obj is already freed, so only the miss drops it */
            if (!tamedog(u.usteed, obj, TRUE))
                hitfloor(obj, TRUE);
        } else {
            hitfloor(obj, TRUE);
        }
        throwit_return(TRUE);
        return;

    } else if (obj->otyp == BOOMERANG && !Underwater) {
        if (Is_airlevel(&u.uz) || Levitation) {
            hurtle(-u.dx, -u.dy, 1, TRUE);
            /* a land mine set off by the landing borrows this for its
               fragments and leaves it cleared (scatter()) */
            gt.thrownobj = obj;
        }
        mon = boomhit(obj, u.dx, u.dy);
        iflags.returning_missile = 0; /* has returned or isn't going to */
        if (mon == &gy.youmonst) { /* the thing was caught */
            exercise(A_DEX, TRUE);
            obj = return_throw_to_inv(obj, wep_mask, twoweap, oldslot);
            throwit_return(TRUE);
            return;
        }
    } else {
        if (toss_type == hand_tossed_ammo) {
            if (obj->oclass != GEM_CLASS) {
                pline("You aren't wielding %s, so you throw your %s by %s.",
                      an(skill_name(weapon_type(obj))), weapon_descr(obj),
                      body_part(HAND));
            }
        }
        (void) calc_othrow_ranges(obj, toss_type,
                                  arw, tethered_weapon,
                                  &range, &urange);
        if (Underwater && rn2(5)) {
            pline("Water turbulence prevents the %s from %s.",
                  simpleonames(obj),
                  (toss_type == launcher_fired_ammo) ? "firing"
                                                     : "being thrown");
            if (!iflags.returning_missile)
                pline("It drifts down to your %s.",
                      makeplural(body_part(FOOT)));
            range = 0;
        }

        mon = bhit(u.dx, u.dy, range,
                   tethered_weapon ? THROWN_TETHERED_WEAPON : THROWN_WEAPON,
                   (int (*)(MONST_P, OBJ_P)) 0,
                   (int (*)(OBJ_P, OBJ_P)) 0, &obj);
        gt.thrownobj = obj; /* obj may be null now */

        /* have to do this after bhit() so u.ux & u.uy are correct */
        if (Is_airlevel(&u.uz) || Levitation) {
            hurtle(-u.dx, -u.dy, urange, TRUE);
            /* a land mine set off by the landing borrows this for its
               fragments and leaves it cleared (scatter()) */
            if (obj && obj->where == OBJ_FREE)
                gt.thrownobj = obj;
            /* and a trap there can kill the monster the missile reached
               (a magic beam trap's ray): the missile then drops where it
               got to. A shopkeeper who had caught a pick-axe has dropped
               it with the rest of his pack, and it isn't in flight */
            if (mon && mon_lost_in_rloc(mon)) {
                mon = (struct monst *) 0;
                if (obj && obj->where != OBJ_FREE) {
                    throwit_return(TRUE);
                    return;
                }
            }
        }

        if (!obj) {
            /* bhit display cleanup was left with this caller
               for tethered_weapon, but clean it up now since
               we're about to return */
            if (tethered_weapon) {
                if (!tether_released_msg) {
                    pline("The tether comes off your %s.",
                           body_part(ARM));
                    tether_released_msg = TRUE;
                }
                tmp_at(DISP_END, 0);
            }
            throwit_return(FALSE);
            return;
        }
    }

    if (throwit_mon_hit(obj, mon)) {
        throwit_return(TRUE); /* alert shk caught it */
        return;
    }

    if (!gt.thrownobj) {
        /* missile has already been handled */
        if (tethered_weapon) {
            if (!tether_released_msg) {
                pline("The tether comes off your %s.",
                       body_part(ARM));
                tether_released_msg = TRUE;
            }
            tmp_at(DISP_END, 0);
        }
    } else if (u.uswallow && !iflags.returning_missile) {
        swallowit(obj);
        return;
    } else {
        /* Mjollnir and Xiuhcoatl must be wielded to be thrown--caller
           verifies this; aklys and the Hammer of the Gods must be
           wielded as primary to return when thrown */
        if (iflags.returning_missile) {
            boolean aklys_skill = (obj->otyp == AKLYS
                                   && P_SKILL(P_CLUB) >= P_EXPERT);
            boolean spear_skill = (is_spear(obj)
                                   && P_SKILL(P_SPEAR) >= P_EXPERT);
            boolean hammer_skill = (is_hammer(obj)
                                    && P_SKILL(P_HAMMER) >= P_EXPERT);

            if (rn2(100) || aklys_skill || spear_skill || hammer_skill) {
                if (tethered_weapon)
                    tmp_at(DISP_END, BACKTRACK);
                else
                    sho_obj_return_to_u(obj); /* display its flight */

                if (!impaired
                    && (rn2(100) || aklys_skill
                        || spear_skill || hammer_skill)) {
                    if (range > 0)
                        pline("%s to your %s!", Tobjnam(obj, "return"),
                              body_part(HAND));
                    obj = addinv_before(obj, oldslot);
                    encumber_msg();
                    /* addinv autoquivers an aklys if quiver is empty;
                       if obj is quivered, remove it before wielding */
                    if (obj->owornmask & W_QUIVER)
                        setuqwep((struct obj *) 0);
                    setuwep(obj);
                    /* only restore twoweap if swap weapon still exists;
                       reseat so off-hand extrinsics re-engage */
                    if (twoweap && uswapwep) {
                        unsigned oid = obj->o_id;

                        retwoweapon();
                        /* relighting the off-hand weapon can hurt a
                           light-hating hero back into a natural form
                           that drops this one too */
                        if (o_on(oid, gi.invent) != obj)
                            obj = (struct obj *) 0;
                    }
                    if (obj)
                        retouch_object(&obj, !uarmg, TRUE);
                    /* retouch_object may NULL obj */
                    if (obj) {
                        if (artifact_light(obj) && !obj->lamplit) {
                            unsigned oid = obj->o_id;

                            begin_burn(obj, FALSE);
                            /* the light can hurt a light-hating hero back
                               into a natural form that can't handle it */
                            if (!Blind && o_on(oid, gi.invent) == obj
                                && obj->lamplit)
                                pline("%s to shine %s!",
                                      Tobjnam(obj, "begin"),
                                      arti_light_description(obj));
                        }
                        if (cansee(gb.bhitpos.x, gb.bhitpos.y))
                            newsym(gb.bhitpos.x, gb.bhitpos.y);
                    }
                } else {
                    int dmg = rn2(2);

                    if (tethered_weapon) {
                        /* It's tethered, so it usually returns to your
                         * inventory, despite impairment; no retouch here:
                         * the throw-time gate already vetted this object
                         * this action, and touch state cannot change
                         * mid-throw */
                        obj = addinv_before(obj, oldslot);
                        encumber_msg();
                        /* addinv autoquivers an aklys if quiver is empty;
                          if obj is quivered, remove it before wielding */
                        if (obj->owornmask & W_QUIVER)
                           setuqwep((struct obj *) 0);
                        if (cansee(gb.bhitpos.x, gb.bhitpos.y))
                           newsym(gb.bhitpos.x, gb.bhitpos.y);
                    }
                    if (!dmg) {
                        if (tethered_weapon) {
                            /* Blind mods unnecessary; you know what you threw,
                             * and it is tethered to your arm */
                            pline("Your tethered %s snaps back but the tether slips from your %s.",
                                  simpleonames(obj), body_part(ARM));
                            tether_released_msg = TRUE;
                        } else {
                            pline(Blind
                                      ? "%s lands %s your %s."
                                      : "%s back to you, landing %s your %s.",
                                  Blind ? Something : Tobjnam(obj, "return"),
                                  Levitation ? "beneath" : "at",
                                  makeplural(body_part(FOOT)));
                        }
                    } else {
                        dmg += rnd(3);
                        if (tethered_weapon) {
                            Your("tethered %s returns and hits your %s!",
                                 simpleonames(obj), body_part(ARM));
                        } else {
                            pline(
                                Blind
                                    ? "%s your %s!"
                                    : "%s back toward you, hitting your %s!",
                                Tobjnam(obj, Blind ? "hit" : "fly"),
                                body_part(ARM));
                        }
                        if (obj->oartifact)
                            (void) artifact_hit((struct monst *) 0,
                                                &gy.youmonst, obj, &dmg, 0);
                        if (Hate_material(obj->material)
                            && (!(Barkskin || Stoneskin))) {
                            dmg += rnd(sear_damage(obj->material));
                            exercise(A_CON, FALSE);
                            searmsg(NULL, &gy.youmonst, obj, TRUE);
                        }
                        losehp(Maybe_Adjust_Phys(dmg, obj->otyp),
                               killer_xname(obj), KILLED_BY);
                    }
                    if (!tethered_weapon) {
                        if (u.uswallow) {
                            swallowit(obj);
                            return;
                        }
                        if (!ship_object(obj, u.ux, u.uy, FALSE))
                            dropy(obj);
                    } else {
                        if (!tether_released_msg) {
                            pline_The("%s tether comes off your %s.",
                                  s_suffix(simpleonames(obj)), body_part(ARM));
                            tether_released_msg = TRUE;
                        }
                    }
                }
                throwit_return(TRUE);
                return;
            } else {
                if (tethered_weapon) {
                   if (!tether_released_msg) {
                       pline("The tether comes off your %s.",
                              body_part(ARM));
                       tether_released_msg = TRUE;
                    }
                    tmp_at(DISP_END, 0);
                    /* when this location is stepped on, the weapon will be
                       auto-picked up due to 'obj->how_lost' of LOST_THROWN;
                       addinv() keeps a thrown Mjollnir, Xiuhcoatl, aklys
                       or Hammer of the Gods out of the quiver slot, since
                       hero will need to explicitly rewield the weapon to
                       get throw-and-return capability back anyway */
                } else {
                    pline("%s to return!", Tobjnam(obj, "fail"));
                }
                if (u.uswallow) {
                    swallowit(obj);
                    return;
                }
                /* continue below with placing 'obj' at target location */
            }
        }

        if ((!IS_SOFT(levl[gb.bhitpos.x][gb.bhitpos.y].typ)
             && breaktest(obj, gb.bhitpos.x, gb.bhitpos.y))
            /* venom [via #monster to spit while poly'd] fails breaktest()
               but we want to force breakage even when location IS_SOFT() */
            || obj->oclass == VENOM_CLASS) {
            tmp_at(DISP_FLASH, obj_to_glyph(obj, rn2_on_display_rng));
            tmp_at(gb.bhitpos.x, gb.bhitpos.y);
            nh_delay_output();
            tmp_at(DISP_END, 0);
            breakmsg(obj, cansee(gb.bhitpos.x, gb.bhitpos.y));
            if (breakobj(obj, gb.bhitpos.x, gb.bhitpos.y, TRUE, TRUE)) {
                throwit_return(TRUE);
                return;
            }
        }
        if (!Deaf && !Underwater) {
            /* Some sound effects when item lands in water or lava */
            if (is_pool(gb.bhitpos.x, gb.bhitpos.y)
                || (is_lava(gb.bhitpos.x, gb.bhitpos.y)
                    && !is_flammable(obj))) {
                Soundeffect(se_splash, 50);
                pline((weight(obj) > WT_SPLASH_THRESHOLD)
                      ? "Splash!" : "Plop!");
            }
        }
        if (heros_flooreffects(obj, gb.bhitpos.x, gb.bhitpos.y, "fall")) {
            throwit_return(TRUE);
            return;
        }
        obj_no_longer_held(obj);
        if (mon && mon->isshk && is_pick(obj)) {
            if (cansee(gb.bhitpos.x, gb.bhitpos.y))
                pline("%s snatches up %s.", Monnam(mon), the(xname(obj)));
            if (*u.ushops || obj->unpaid)
                check_shop_obj(obj, gb.bhitpos.x, gb.bhitpos.y, FALSE);
            (void) mpickobj(mon, obj); /* may merge and free obj */
            throwit_return(TRUE);
            return;
        }
        (void) snuff_candle(obj);
        if (!mon && ship_object(obj, gb.bhitpos.x, gb.bhitpos.y, FALSE)) {
            throwit_return(TRUE);
            return;
        }
        gt.thrownobj = (struct obj *) 0;
        place_object(obj, gb.bhitpos.x, gb.bhitpos.y);
        /* container contents might break;
           do so before turning ownership of gt.thrownobj over to shk
           (container_impact_dmg handles item already owned by shop) */
        if (!IS_SOFT(levl[gb.bhitpos.x][gb.bhitpos.y].typ)) {
            /* <x,y> is spot where you initiated throw, not gb.bhitpos */
            container_impact_dmg(obj, u.ux, u.uy);
            impact_disturbs_zombies(obj, TRUE);
        }
        /* charge for items thrown out of shop;
           shk takes possession for items thrown into one */
        if ((*u.ushops || obj->unpaid) && obj != uball)
            check_shop_obj(obj, gb.bhitpos.x, gb.bhitpos.y, FALSE);

        stackobj(obj);
        if (obj == uball)
            drop_ball(gb.bhitpos.x, gb.bhitpos.y);
        if (cansee(gb.bhitpos.x, gb.bhitpos.y))
            newsym(gb.bhitpos.x, gb.bhitpos.y);
        if (obj_sheds_light(obj))
            gv.vision_full_recalc = 1;
    }

    throwit_return(FALSE);
    return;
}

/* handle a throw-and-return missile coming back into inventory; makes sure
   that if it was wielded, it will be re-wielded; if it was split off of a
   stack (boomerang), don't let it merge with a different compatible stack;
   returns Null if reinstating two-weapon combat cost the hero the missile */
staticfn struct obj *
return_throw_to_inv(
    struct obj *obj,     /* object to add to invent */
    long wep_mask,       /* its owornmask before it was removed from invent */
    boolean twoweap,     /* True if hero was dual-wielding before removal */
    struct obj *oldslot) /* following item in invent in case of '!fixinv' */
{
    struct obj *otmp = NULL;

    /* if 'obj' is from a stack split, we can put it back by undoing split
       so there's no chance of merging with some other compatible stack */
    if (obj->o_id == svc.context.objsplit.parent_oid
        || obj->o_id == svc.context.objsplit.child_oid) {
        obj->nobj = gi.invent;
        gi.invent = obj;
        obj->where = OBJ_INVENT;
        otmp = unsplitobj(obj);
        if (!otmp) {
            gi.invent = obj->nobj;
            obj->nobj = 0;
            obj->where = OBJ_FREE;
        } else {
            obj = otmp;
        }
    }

    /* if 'obj' wasn't from a stack split or if it wouldn't merge back
       (maybe new erosion damage?) then it needs to be added to invent;
       don't merge with any other stack even if there is a compatible one
       (others with similar erosion?); can't use addinv_nomerge() here */
    if (!otmp) {
        obj->nomerge = 1; /* redundant unless 'oldslot' somehow went away */
        obj = addinv_before(obj, oldslot);
        obj->nomerge = 0;

        /* in case addinv() autoquivered */
        if ((obj->owornmask & W_QUIVER) != 0
            && ((obj->owornmask | wep_mask) & (W_WEP | W_SWAPWEP)) != 0)
            setuqwep((struct obj *) 0);

        if ((wep_mask & W_WEP) && !uwep)
            setuwep(obj);
        else if ((wep_mask & W_SWAPWEP) && !uswapwep)
            setuswapwep(obj);
        else if ((wep_mask & W_QUIVER) && !uquiver)
            setuqwep(obj);

        /* in case the throw ended dual-wielding, reinstate it after
           successful catch (not needed for boomerang split/unsplit);
           reseat via retwoweapon() so off-hand extrinsics re-engage */
        if (twoweap && !u.twoweap && uswapwep) {
            unsigned oid = obj->o_id;

            retwoweapon();
            /* relighting the off-hand weapon can hurt a light-hating hero
               back into a natural form that drops this one too */
            if (o_on(oid, gi.invent) != obj)
                obj = (struct obj *) 0;
        }
    }

    encumber_msg();
    return obj;
}

/* an object may hit a monster; various factors adjust chance of hitting */
int
omon_adj(struct monst *magr, struct monst *mdef, struct obj *obj,
         boolean mon_notices)
{
    int tmp = 0;

    /* size of target affects the chance of hitting */
    tmp += (mdef->data->msize - MZ_MEDIUM); /* -2..+5 */
    /* sleeping target is more likely to be hit */
    if (mdef->msleeping) {
        tmp += 2;
    }
    /* ditto for immobilized target */
    if (!mdef->mcanmove || !mdef->data->mmove) {
        tmp += 4;
        if (mon_notices && mdef->data->mmove && !rn2(10)) {
            if (!mdef->mstone || mdef->mstone > 2)
                mdef->mcanmove = 1;
            mdef->mfrozen = 0;
        }
    }
    /* drow are affected by being in both the light or the dark */
    if (magr == &gy.youmonst
        && maybe_polyd(is_drow(gy.youmonst.data), Race_if(PM_DROW))) {
        if (spot_is_dark(u.ux, u.uy))
            tmp += (u.ulevel / 6) + 2;
        else
            tmp -= 3;
    }
    /* some objects are more likely to hit than others */
    switch (obj->otyp) {
    case HEAVY_IRON_BALL:
        if (obj != uball)
            tmp += 2;
        break;
    case BOULDER:
        tmp += 6;
        break;
    default:
        if (obj->oclass == WEAPON_CLASS || is_weptool(obj)
            || obj->oclass == GEM_CLASS)
            tmp += hitval(magr, obj, mdef);
        break;
    }
    return tmp;
}

/* thrown object misses target monster */
staticfn void
tmiss(struct obj *obj, struct monst *mon, boolean maybe_wakeup)
{
    const char *missile = mshot_xname(obj);

    /* If the target can't be seen or doesn't look like a valid target,
       avoid "the arrow misses it," or worse, "the arrows misses the mimic."
       An attentive player will still notice that this is different from
       an arrow just landing short of any target (no message in that case),
       so will realize that there is a valid target here anyway. */
    if (!canseemon(mon) || (M_AP_TYPE(mon) && M_AP_TYPE(mon) != M_AP_MONSTER))
        pline("%s %s.", The(missile), otense(obj, "miss"));
    else
        miss(missile, mon);
    if (maybe_wakeup && !rn2(3))
        wakeup(mon, TRUE);
    return;
}

/* an object thrown, fired or kicked at a monster is an attack for
   check_caitiff(), except at the hero's own pet; an applied polearm or
   grapnel counts even against a pet, as a melee hit does */
staticfn void
thrown_caitiff(struct monst *mon, int hmode)
{
    if (!mon->mtame || hmode == HMON_APPLIED)
        check_caitiff(mon);
}

#define special_obj_hits_leader(obj, mon) \
    ((is_quest_artifact(obj) || objects[obj->otyp].oc_unique    \
      || (obj->otyp == FAKE_AMULET_OF_YENDOR && !obj->known))   \
     && mon->m_id == svq.quest_status.leader_m_id)

/* whether or not object should be destroyed when it hits its target */
boolean
should_mulch_missile(struct obj *obj)
{
    boolean broken;
    int chance;

    /* only ammo (excluding magic stones) or missiles will break */
    if (!obj || !(is_ammo(obj) || is_missile(obj))
        || obj->otyp == BOOMERANG
        || objects[obj->otyp].oc_magic)
        return FALSE;

    /* we had been breaking 2/3 of everything unconditionally.  we still don't
       want anything to survive unconditionally, but we need ammo to stay
       around longer on average. */
    chance = 3 + greatest_erosion(obj) - obj->spe;
    broken = chance > 1 ? rn2(chance) : !rn2(4);
    if (obj->blessed && (svc.context.mon_moving ? !rn2(3) : !rnl(4)))
        broken = FALSE;

    /* Flint and hard gems don't break easily; sling bullets still less */
    if (((obj->oclass == GEM_CLASS && objects[obj->otyp].oc_tough)
         || obj->otyp == FLINT || is_bullet(obj))
        && (is_bullet(obj) ? rn2(4) : !rn2(2)))
        broken = FALSE;

    return broken;
}

/*
 * Object thrown by player arrives at monster's location.
 * Return 1 if obj has disappeared or otherwise been taken care of,
 * 0 if caller must take care of it.
 * Also used for kicked objects and for polearms/grapnel applied at range.
 */
int
thitmonst(
    struct monst *mon,
    struct obj *obj) /* gt.thrownobj or gk.kickedobj or uwep */
{
    int tmp;     /* Base chance to hit */
    int disttmp; /* distance modifier */
    int otyp = obj->otyp, hmode;
    boolean guaranteed_hit = engulfing_u(mon);
    int dieroll;
    unsigned obj_oid = obj->o_id;

    hmode = (obj == uwep) ? HMON_APPLIED
              : (obj == gk.kickedobj) ? HMON_KICKED
                : HMON_THROWN;

    /* Differences from melee weapons:
     *
     * Dex still gives a bonus, but strength does not.
     * Polymorphed players lacking attacks may still throw.
     * There's a base -1 to hit.
     * No bonuses for fleeing or stunned targets (they don't dodge
     *    melee blows as readily, but dodging arrows is hard anyway).
     * Not affected by traps, etc.
     * Certain items which don't in themselves do damage ignore 'tmp'.
     * Distance and monster size affect chance to hit.
     */
    /* luck counts for half as much here as in melee */
    tmp = -1 + ((Luck / 2) + 1) + find_mac(mon) + u.uhitinc
          + maybe_polyd(gy.youmonst.data->mlevel, u.ulevel);
    if (ACURR(A_DEX) < 4)
        tmp -= 3;
    else if (ACURR(A_DEX) < 6)
        tmp -= 2;
    else if (ACURR(A_DEX) < 8)
        tmp -= 1;
    else if (ACURR(A_DEX) >= 14)
        tmp += (ACURR(A_DEX) - 14);

    /* Modify to-hit depending on distance; but keep it sane.
     * Polearms get a distance penalty even when wielded; it's
     * hard to hit at a distance.
     */
    disttmp = 3 - distmin(u.ux, u.uy, mon->mx, mon->my);
    if (disttmp < -4)
        disttmp = -4;
    tmp += disttmp;

    /* gloves are a hindrance to proper use of bows */
    if (uarmg && uwep && objects[uwep->otyp].oc_skill == P_BOW) {
        switch (uarmg->otyp) {
        case GAUNTLETS_OF_POWER: /* metal */
        case GAUNTLETS:
            tmp -= 2;
            break;
        case GAUNTLETS_OF_FUMBLING:
            /* you're fumbling and shouldn't really even be able to throw */
            tmp -= 9;
            break;
        case GAUNTLETS_OF_PROTECTION:
        case GLOVES:
        case DARK_ELVEN_GLOVES:
        case MEAT_GLOVES:
        case MUMMIFIED_HAND: /* the Hand of Vecna */
            break;
        case GAUNTLETS_OF_DEXTERITY:
            /* these gloves were made with archers in mind */
            tmp += 1;
            break;
        default:
            impossible("Unknown type of gloves (%d)", uarmg->otyp);
            break;
        }
    }

    tmp += omon_adj(&gy.youmonst, mon, obj, TRUE);
    if (racial_orc(mon)
        && (maybe_polyd(is_elf(gy.youmonst.data), Race_if(PM_ELF))
            || maybe_polyd(is_drow(gy.youmonst.data), Race_if(PM_DROW))))
        tmp++;
    if (guaranteed_hit) {
        tmp += 1000; /* Guaranteed hit */
    }

    /* throwing real gems to co-aligned unicorns boosts Luck,
       to cross-aligned unicorns changes Luck by random amount;
       throwing worthless glass doesn't affect Luck but doesn't anger them;
       5.0: treat rocks and gray stones as attacks rather than like glass
       and also treat gems or glass shot via sling as attacks */
    if (obj->oclass == GEM_CLASS && is_unicorn(mon->data)
        && objects[obj->otyp].oc_material != MINERAL && !uslinging()) {
        if (helpless(mon)) {
            tmiss(obj, mon, FALSE);
            return 0;
        } else if (mon->mtame) {
            pline("%s catches and drops %s.", Monnam(mon), the(xname(obj)));
            return 0;
        } else {
            pline("%s catches %s.", Monnam(mon), the(xname(obj)));
            return gem_accept(mon, obj);
        }
    }

    /* satyrs happily catch a thrown bottle of booze and drink it later */
    if (obj->otyp == POT_BOOZE && is_satyr(mon->data) && !helpless(mon)) {
        pline("%s happily catches the bottle.", Monnam(mon));
        (void) mpickobj(mon, obj); /* may merge and free obj */
        return 1;
    }

    /* don't make game unwinnable if naive player throws artifact
       at leader... (kicked artifact is ok too; HMON_APPLIED could
       occur if quest artifact polearm or grapnel ever gets added) */
    if (hmode != HMON_APPLIED && special_obj_hits_leader(obj, mon)) {
        /* AIS: changes to wakeup() means that it's now less inappropriate
           here than it used to be, but manual version works just as well */
        mon->msleeping = 0;
        mon->mstrategy &= ~STRAT_WAITMASK;

        if (mon->mcanmove) {
            pline("%s catches %s.", Some_Monnam(mon), the(xname(obj)));
            /* leader will keep tossed invocation item after you've done the
               invocation and it's become unnecessary for completion.. */
            if ((u.uevent.invoked && objects[obj->otyp].oc_unique
                 && obj->otyp != AMULET_OF_YENDOR)
                /* ...or any special item, if you've made him angry */
                || !mon->mpeaceful) {
                /* give an explanation for keeping the item only if leader is
                   not doing it out of anger */
                if (mon->mpeaceful && !Deaf) {
                    /* just in case, identify the object so its name will
                       appear in the message */
                    fully_identify_obj(obj);
                    verbalize("%s part in this is finished.",
                              s_suffix(The(xname(obj))));
                    verbalize(
               "We will guard it in case it is ever needed again, %s forbid.",
                              align_gname(u.ualignbase[A_ORIGINAL]));
                }
                if (*u.ushops || obj->unpaid) /* not very likely... */
                    check_shop_obj(obj, mon->mx, mon->my, FALSE);
                (void) mpickobj(mon, obj);
            } else {
                /* under normal circumstances, leader will say something and
                   then return the item to the hero */
                boolean next2u = monnear(mon, u.ux, u.uy);

                finish_quest(obj); /* acknowledge quest completion */
                if (mcarried(obj)
                    || (is_quest_artifact(obj) && q_leader_angered())) {
                    /* quest leader keeps the artifact, so don't throw
                       it back; mcarried indicates the player agreed to
                       forfeit it and it was subsequently placed into
                       the leader's inventory, otherwise it is taken
                       now (an angered leader does not hand it back) */
                    if (!mcarried(obj)) {
                        if (*u.ushops || obj->unpaid) /* not likely */
                            check_shop_obj(obj, mon->mx, mon->my, FALSE);
                        (void) mpickobj(mon, obj);
                    }
                    return 1;
                }
                pline("%s %s %s back to you.", Some_Monnam(mon),
                      (next2u ? "hands" : "tosses"), the(xname(obj)));
                if (!next2u)
                    sho_obj_return_to_u(obj);
                obj = addinv(obj); /* back into your inventory */
                nhUse(obj);
                encumber_msg();
            }
            return 1; /* caller doesn't need to place it */
        }
        return 0;
    }

    dieroll = rnd(20);

    /* each attack arm below calls thrown_caitiff() before anything can
       anger the target; a pet catching what it was thrown, Kathryn's
       candy bar and throwing food to tame or befriend are not attacks.
       An applied polearm or grapnel stays wielded, so a pet can't
       catch it */
    if (hmode != HMON_APPLIED && mon->mtame && mon->mcanmove
        && (!(is_animal(mon->data) || mindless(mon->data)))
        && could_use_item(mon, obj, FALSE, FALSE)) {
        if (could_use_item(mon, obj, TRUE, FALSE)) {
            pline_mon(mon, "%s catches %s.", Monnam(mon), the(xname(obj)));
            obj_extract_self(obj);
            (void) mpickobj(mon, obj);
            /* don't break a spellbook read to gear up; defer the
               wield/wear until the monster finishes reading */
            if (has_emsp(mon) && EMSP(mon)->msp_reading != 0) {
                check_gear_next_turn(mon);
            } else {
                if (attacktype(mon->data, AT_WEAP)
                    && mon->weapon_check == NEED_WEAPON) {
                    mon->weapon_check = NEED_HTH_WEAPON;
                    (void) mon_wield_item(mon);
                }
                m_dowear(mon, FALSE);
            }
            newsym(mon->mx, mon->my);
            return 1;
        }
        miss(xname(obj), mon);
    } else if (obj->oclass == WEAPON_CLASS || is_weptool(obj)
               || obj->oclass == GEM_CLASS) {
        thrown_caitiff(mon, hmode);
        if (hmode == HMON_KICKED) {
            /* throwing adjustments and weapon skill bonus don't apply */
            tmp -= (is_ammo(obj) ? 5 : 3);
        } else if (is_ammo(obj)) {
            if (!ammo_and_launcher(obj, uwep)) {
                tmp -= 4;
            } else {
                tmp += uwep->spe - greatest_erosion(uwep);
                tmp += weapon_hit_bonus(uwep);
                if (uwep->oartifact)
                    tmp += spec_abon(uwep, mon);
                /*
                 * Elves and Samurais are highly trained w/bows,
                 * especially their own special types of bow.
                 * Polymorphing won't make you a bow expert.
                 */
                if ((Race_if(PM_ELF) || Race_if(PM_DROW)
                     || Role_if(PM_SAMURAI))
                    && (!Upolyd || your_race(gy.youmonst.data))
                    && objects[uwep->otyp].oc_skill == P_BOW) {
                    ++tmp;
                    if ((Race_if(PM_ELF) && uwep->otyp == ELVEN_BOW)
                        || (Race_if(PM_DROW)
                            && uwep->otyp == DARK_ELVEN_BOW)
                        || (Role_if(PM_SAMURAI) && uwep->otyp == YUMI))
                        ++tmp;
                }
            }
        } else { /* thrown non-ammo or applied polearm/grapnel */
            if (otyp == BOOMERANG) /* arbitrary */
                tmp += 4;
            else if (throwing_weapon(obj)) /* meant to be thrown */
                tmp += 2;
            else if (obj == gt.thrownobj) /* not meant to be thrown */
                tmp -= 2;
            /* we know we're dealing with a weapon or weptool handled
               by WEAPON_SKILLS once ammo objects have been excluded */
            tmp += weapon_hit_bonus(obj);
        }

        if (tmp >= dieroll) {
            boolean wasthrown = (gt.thrownobj != 0),
                    /* remember weapon attribute; hmon() might destroy obj */
                    chopper = is_axe(obj);

            /* attack hits mon */
            if (hmode == HMON_APPLIED) { /* ranged hit with wielded polearm */
                /* hmon()'s caller is expected to do this; however, hmon()
                   delivers the "hit with wielded weapon for first time"
                   gamelog message when applicable */
                u.uconduct.weaphit++;
            }
            if (hmon(mon, obj, hmode, dieroll)) { /* mon still alive */
                if (mon->wormno)
                    cutworm(mon, gb.bhitpos.x, gb.bhitpos.y, chopper);
            }
            exercise(A_DEX, TRUE);
            /* if hero was swallowed and projectile killed the engulfer,
               'obj' got added to engulfer's inventory and then dropped,
               so we can't safely use that pointer anymore; it escapes
               the chance to be used up here... */
            if (wasthrown && !gt.thrownobj)
                return 1;
            /* an applied weapon is uwep, so hmon() could have shattered
               it (glass, or inferior forge quality) - everything below
               reads obj, and the thrown case is covered just above */
            if (hmode == HMON_APPLIED && !o_on(obj_oid, gi.invent))
                return 1;
            /* a kicked weapon that broke on impact (hero_breaks() in
               hmon()) is gone too; dealloc_obj() clears the kicked
               tracker the same way it clears the thrown one */
            if (hmode == HMON_KICKED && !gk.kickedobj)
                return 1;
            /* Priests firing/throwing edged weapons is frowned upon by
               their deity */
            if (Role_if(PM_CLERIC) && (is_pierce(obj) || is_slash(obj))) {
                if (!rn2(4)) {
                    pline("%s %s weapons such as %s %s %s!",
                          ammo_and_launcher(obj, uwep) ? "Firing"
                                                       : "Throwing",
                          is_slash(obj) ? "edged" : "piercing",
                          ansimpleoname(obj),
                          rn2(2) ? "angers" : "displeases",
                          align_gname(u.ualign.type));
                    adjalign(-1);
                    record_abuse_event_dtl(-1, ABUSE_FORBIDDEN_WEAPON,
                                           obj->otyp + 1, 0);
                }
                exercise(A_WIS, FALSE);
            }

            /* projectiles other than magic stones sometimes disappear
               when thrown; projectiles aren't among the types of weapon
               that hmon() might have destroyed so obj is intact */
            if (should_mulch_missile(obj)) {
                if (*u.ushops || obj->unpaid)
                    check_shop_obj(obj, gb.bhitpos.x, gb.bhitpos.y, TRUE);
                obfree(obj, (struct obj *) 0);
                return 1;
            }
            if (passive_obj(mon, obj, (struct attack *) 0) == ER_DESTROYED)
                return 1;
        } else {
            tmiss(obj, mon, TRUE);
            if (hmode == HMON_APPLIED)
                wakeup(mon, TRUE);
        }

    } else if (otyp == HEAVY_IRON_BALL) {
        thrown_caitiff(mon, hmode);
        exercise(A_STR, TRUE);
        if (tmp >= dieroll) {
            int was_swallowed = guaranteed_hit;

            exercise(A_DEX, TRUE);
            if (!hmon(mon, obj, hmode, dieroll)) { /* mon killed */
                if (was_swallowed && !u.uswallow && obj == uball)
                    return 1; /* already did placebc() */
            }
        } else {
            tmiss(obj, mon, TRUE);
        }

    } else if (otyp == BOULDER) {
        thrown_caitiff(mon, hmode);
        exercise(A_STR, TRUE);
        if (tmp >= dieroll) {
            exercise(A_DEX, TRUE);
            (void) hmon(mon, obj, hmode, dieroll);
        } else {
            tmiss(obj, mon, TRUE);
        }

    } else if ((otyp == EGG || otyp == CREAM_PIE || otyp == BLINDING_VENOM
                || otyp == ACID_VENOM || otyp == SNOWBALL
                || otyp == BALL_OF_WEBBING || otyp == BARBED_NEEDLE)
               && (guaranteed_hit || ACURR(A_DEX) > rnd(25))) {
        thrown_caitiff(mon, hmode);
        (void) hmon(mon, obj, hmode, dieroll);
        /* hmon() uses these up, except one that passed harmlessly through
           a ghost or shade, or came through the closing breakage roll
           intact (webbing always relies on that roll); it is still free,
           so let the caller land it like a miss. dealloc_obj() clears
           the tracker when it is used up, so obj is read only while it
           exists */
        if ((hmode == HMON_KICKED ? gk.kickedobj : gt.thrownobj) == obj
            && obj->where == OBJ_FREE)
            return 0;
        return 1; /* hmon used it up */

    } else if (obj->oclass == POTION_CLASS
               && (guaranteed_hit || ACURR(A_DEX) > rnd(25))) {
        thrown_caitiff(mon, hmode);
        potionhit(mon, obj, POTHIT_HERO_THROW);
        return 1;

    /* if you upset Kathryn after freeing her (surely by mistake...),
       throwing her a candy bar will make her peaceful again */
    } else if (mon->data == &mons[PM_KATHRYN_THE_ENCHANTRESS]
               && obj->otyp == CANDY_BAR && !Role_if(PM_INFIDEL)) {
        struct monst *mtmp;
        struct permonst *bourbon = &mons[PM_BOURBON];
        struct permonst *ozzy = &mons[PM_OZZY];

        /* Kathryn thanks you for the candy bar and eats it */
        if (canseemon(mon)) {
            pline("%s snatches the %s from you, smiles, and happily eats it.",
                  Monnam(mon), simpleonames(obj));
            if (!mon->mpeaceful)
                pline("She appears to be peaceful again.");
        }
        mon->mpeaceful = 1;
        /* fix up Bourbon and Ozzy in case they're also hostile
           at the moment Kathryn is pacified again */
        for (mtmp = fmon; mtmp; mtmp = mtmp->nmon) {
            if (DEADMONSTER(mtmp))
                continue;
            /* cure any ailments the dogs may have also */
            if (mtmp->data == bourbon || mtmp->data == ozzy) {
                if (u.uhp <= 0 && !ELifesaved) {
                    ; /* suppress feedback */
                } else {
                    if (mtmp->data == bourbon && !mtmp->mpeaceful) {
                        if (m_cansee(mon, mtmp->mx, mtmp->my))
                            pline("%s motions for Bourbon to heel and stop %s attack.",
                                  Monnam(mon), mhis(mtmp));
                    } else if (mtmp->data == ozzy && !mtmp->mpeaceful) {
                        if (m_cansee(mon, mtmp->mx, mtmp->my))
                            pline("%s motions for Ozzy to heel and stop %s attack.",
                                  Monnam(mon), mhis(mtmp));
                    }
                }
                mtmp->mcanmove = 1;
                mtmp->mfrozen = 0;
                mtmp->mstone = 0;
                mtmp->msick = 0;
                mtmp->mdiseased = 0;
                mtmp->mwither = 0;
                mtmp->mconf = 0;
                mtmp->mstun = 0;
                mtmp->mpeaceful = 1;
                set_malign(mtmp);
                newsym(mtmp->mx, mtmp->my); /* enable peaceful glyph */
            }
        }
        set_malign(mon);
        newsym(mon->mx, mon->my); /* enable peaceful glyph */
        /* handle the now eaten candy bar */
        obfree(obj, (struct obj *) 0);
        return 1;

    } else if (befriend_with_obj(mon->data, obj)
               || (mon->mtame && dogfood(mon, obj) <= ACCFOOD)) {
        if (tamedog(mon, obj, TRUE)) {
            return 1; /* obj is gone */
        } else {
            tmiss(obj, mon, FALSE);
            mon->msleeping = 0;
            mon->mstrategy &= ~STRAT_WAITMASK;
        }
    } else if (guaranteed_hit) {
        char trail[BUFSZ];
        char *monname;
        struct permonst *md = u.ustuck->data;

        thrown_caitiff(mon, hmode);
        /* this assumes that guaranteed_hit is due to swallowing */
        wakeup(mon, TRUE);
        if (obj->otyp == CORPSE && safe_touch_petrifies(obj->corpsenm)) {
            if (digests(md)) {
                minstapetrify(u.ustuck, TRUE);
                /* Don't leave a cockatrice corpse available in a statue */
                if (!u.uswallow) {
                    delobj(obj);
                    return 1;
                }
            }
        }
        Strcpy(trail,
               digests(md) ? " entrails" : is_whirly(md) ? " currents" : "");
        monname = mon_nam(mon);
        if (*trail)
            monname = s_suffix(monname);
        pline("%s into %s%s.", Tobjnam(obj, "vanish"), monname, trail);
    } else {
        thrown_caitiff(mon, hmode);
        tmiss(obj, mon, TRUE);
    }

    return 0;
}

#undef special_obj_hits_leader

staticfn int
gem_accept(struct monst *mon, struct obj *obj)
{
    static NEARDATA const char
        nogood[]     = " is not interested in your junk.",
        acceptgift[] = " accepts your gift.",
        maybeluck[]  = " hesitatingly",
        noluck[]     = " graciously",
        addluck[]    = " gratefully";
    char buf[BUFSZ];
    /* the hero's alignment is not sgn()ed: an unaligned (A_NONE) hero
       is no unicorn's buddy */
    boolean is_buddy = (sgn(mon_aligntyp(mon)) == u.ualign.type);
    boolean is_gem = obj->material == GEMSTONE;
    int ret = 0;

    Strcpy(buf, Monnam(mon));
    mon->mpeaceful = 1;
    mon->mavenge = 0;
    set_malign(mon);
    newsym(mon->mx, mon->my); /* enable peaceful glyph */

    /* object properly identified */
    if (obj->dknown && objects[obj->otyp].oc_name_known) {
        if (is_gem) {
            if (is_buddy) {
                Strcat(buf, addluck);
                change_luck(5);
            } else {
                Strcat(buf, maybeluck);
                change_luck(rn2(7) - 3);
            }
        } else {
            Strcat(buf, nogood);
            goto nopick;
        }

    /* making guesses */
    } else if (has_oname(obj) || objects[obj->otyp].oc_uname) {
        if (is_gem) {
            if (is_buddy) {
                Strcat(buf, addluck);
                change_luck(2);
            } else {
                Strcat(buf, maybeluck);
                change_luck(rn2(3) - 1);
            }
        } else {
            Strcat(buf, nogood);
            goto nopick;
        }

    /* value completely unknown to @ */
    } else {
        if (is_gem) {
            if (is_buddy) {
                Strcat(buf, addluck);
                change_luck(1);
            } else {
                Strcat(buf, maybeluck);
                change_luck(rn2(3) - 1);
            }
        } else {
            Strcat(buf, noluck);
        }
    }
    Strcat(buf, acceptgift);
    if (*u.ushops || obj->unpaid)
        check_shop_obj(obj, mon->mx, mon->my, TRUE);
    (void) mpickobj(mon, obj); /* may merge and free obj */
    ret = 1;

 nopick:
    if (!Blind)
        pline1(buf);
    if (!tele_restrict(mon))
        (void) rloc(mon, RLOC_MSG);
    return ret;
}

/*
 * Comments about the restructuring of the old breaks() routine.
 *
 * There are now three distinct phases to object breaking:
 *     breaktest() - which makes the check/decision about whether the
 *                   object is going to break.
 *     breakmsg()  - which outputs a message about the breakage,
 *                   appropriate for that particular object. Should
 *                   only be called after a positive breaktest().
 *                   on the object and, if it going to be called,
 *                   it must be called before calling breakobj().
 *                   Calling breakmsg() is optional.
 *     breakobj()  - which actually does the breakage and the side-effects
 *                   of breaking that particular object. This should
 *                   only be called after a positive breaktest() on the
 *                   object.
 *
 * Each of the above routines is currently static to this source module.
 * There are two routines callable from outside this source module which
 * perform the routines above in the correct sequence.
 *
 *   hero_breaks() - called when an object is to be broken as a result
 *                   of something that the hero has done. (throwing it,
 *                   kicking it, etc.)
 *   breaks()      - called when an object is to be broken for some
 *                   reason other than the hero doing something to it.
 */

/*
 * The hero causes breakage of an object (throwing, dropping it, etc.)
 * Return 0 if the object didn't break, 1 if the object broke.
 */
int
hero_breaks(
    struct obj *obj,
    coordxy x, coordxy y, /* object location (ox, oy may not be right) */
    unsigned breakflags)
{
    /* from_invent: thrown or dropped by player; maybe on shop bill;
       by-hero is implicit so callers don't need to specify BRK_BY_HERO */
    boolean from_invent = (breakflags & BRK_FROM_INV) != 0,
            in_view = Blind ? FALSE : (from_invent || cansee(x, y));
    unsigned brk = (breakflags & BRK_KNOWN_OUTCOME);

    /* only call breaktest if caller hasn't already specified the outcome */
    if (!brk)
        brk = breaktest(obj, x, y) ? BRK_KNOWN2BREAK : BRK_KNOWN2NOTBREAK;
    if (brk == BRK_KNOWN2NOTBREAK)
        return 0;

    breakmsg(obj, in_view);
    return breakobj(obj, x, y, TRUE, from_invent);
}

/*
 * The object is going to break for a reason other than the hero doing
 * something to it.
 * Return 0 if the object doesn't break, 1 if the object broke.
 */
int
breaks(
    struct obj *obj,
    coordxy x, coordxy y) /* object location (ox, oy may not be right) */
{
    boolean in_view = Blind ? FALSE : cansee(x, y);

    if (!breaktest(obj, x, y))
        return 0;
    breakmsg(obj, in_view);
    return breakobj(obj, x, y, FALSE, FALSE);
}

void
release_camera_demon(struct obj *obj, coordxy x, coordxy y)
{
    struct monst *mtmp;
    if (!rn2(3)
        && (mtmp = makemon(&mons[rn2(3) ? PM_HOMUNCULUS : PM_IMP], x, y,
                           MM_NOMSG)) != 0) {
        if (canspotmon(mtmp))
            pline("%s is released!", Hallucination
                                         ? An(rndmonnam(NULL))
                                         : "The picture-painting demon");
        mtmp->mpeaceful = !obj->cursed;
        set_malign(mtmp);
        newsym(mtmp->mx, mtmp->my); /* update display */
    }
}

/*
 * Break an object.  Breakable armor goes through erosion steps; other
 * items break unconditionally.  Assumes all resistance checks
 * and break messages have been delivered prior to getting here.
 * (No longer true; breakmsg() is silent for crackable armor and we
 * call erode_obj() for it and that delivers a damaged-the-item message.)
 */
int
breakobj(
    struct obj *obj,
    coordxy x, coordxy y,   /* object location (ox, oy may not be right) */
    boolean hero_caused,    /* is this the hero's fault? */
    boolean from_invent)
{
    boolean fracture = FALSE;
    boolean explosion = FALSE;

    if (is_crackable(obj)) /* if erodeproof, erode_obj() will say so */
        return (erode_obj(obj, armor_simple_name(obj), ERODE_FRACTURE,
                          EF_DESTROY | EF_VERBOSE) == ER_DESTROYED);

    switch (obj->oclass == POTION_CLASS ? POT_WATER : obj->otyp) {
    case MIRROR:
        if (hero_caused)
            change_luck(-2);
        break;
    case POT_WATER:      /* really, all potions */
        obj->in_use = 1; /* in case it's fatal */
        if (obj->otyp == POT_OIL && obj->lamplit) {
            explode_oil(obj, x, y, hero_caused);
        } else if (next2u(x, y)) {
            if (!Breathless_nomagic || haseyes(gy.youmonst.data)) {
                /* wet towel protects both eyes and breathing */
                if (obj->otyp != POT_WATER && !Half_gas_damage) {
                    if (!Breathless_nomagic) {
                        /* [what about "familiar odor" when known?] */
                        You("smell a peculiar odor...");
                    } else {
                        const char *eyes = body_part(EYE);

                        if (eyecount(gy.youmonst.data) != 1)
                            eyes = makeplural(eyes);
                        Your("%s %s.", eyes, vtense(eyes, "water"));
                    }
                }
                potionbreathe(obj);
            }
        }
        /* monster breathing isn't handled... [yet?] */
        break;
    case EXPENSIVE_CAMERA:
        release_camera_demon(obj, x, y);
        break;
    case EGG:
        /* breaking your own eggs is bad luck */
        if (hero_caused && obj->spe && ismnum(obj->corpsenm))
            change_luck((schar) -min(obj->quan, 5L));
        if (obj->corpsenm == PM_PYROLISK)
            explosion = TRUE;
        break;
    case BOULDER:
    case STATUE:
        /* caller will handle object disposition;
           we're just doing the shop theft handling */
        fracture = TRUE;
        break;
    default:
        break;
    }

    if (hero_caused) {
        if (from_invent || obj->unpaid) {
            if (*u.ushops || obj->unpaid)
                check_shop_obj(obj, x, y, TRUE);
        } else if (!obj->no_charge && costly_spot(x, y)) {
            /* it is assumed that the obj is a floor-object */
            char *o_shop = in_rooms(x, y, SHOPBASE);
            struct monst *shkp = shop_keeper(*o_shop);

            if (shkp) { /* (implies *o_shop != '\0') */
                struct eshk *eshkp = ESHK(shkp);

                /* base shk actions on her peacefulness at start of
                   this turn, so that "simultaneous" multiple breakage
                   isn't drastically worse than single breakage */
                if (gh.hero_seq != eshkp->break_seq)
                    eshkp->seq_peaceful = shkp->mpeaceful;
                if ((stolen_value(obj, x, y, eshkp->seq_peaceful, FALSE) > 0L)
                    && (*o_shop != u.ushops[0] || !inside_shop(u.ux, u.uy))
                    && gh.hero_seq != eshkp->break_seq)
                    make_angry_shk(shkp, x, y);
                /* make_angry_shk() is only called on the first instance
                   of breakage during any particular hero move */
                eshkp->break_seq = gh.hero_seq;
            }
        }
    }
    if (!fracture)
        delobj(obj);
    /* the hero answers for what the hero's own egg burns */
    if (explosion)
        explode(x, y, hero_caused ? BZ_U_SPELL(ZT_FIRE) : BZ_M_SPELL(ZT_FIRE),
                d(3, 6), 0, EXPL_FIERY);
    return 1;
}

/*
 * Check to see if obj (which has just hit hard something at speed, e.g.
 * thrown or dropped from height) is going to break, but don't actually
 * break it. Return 0 if the object isn't going to break, 1 if it is.
 */
boolean
breaktest(
    struct obj *obj,
    coordxy x, coordxy y) /* where the object is; only consulted for the
                             light-fragility of drow gear */
{
    int nonbreakchance = 1; /* chance for non-artifacts to resist */

    /* glass armor fractures rather than shattering outright - it has to
       be fractured 4 times before it breaks. Instance material, not the
       object type's, so that any armor rolled as glass behaves the same
       way crystal plate mail and the helm of brilliance always do */
    if (is_crackable(obj))
        nonbreakchance = 90;

    if (obj_resists(obj, nonbreakchance, 99))
        return FALSE;
    if (obj->material == GLASS && !obj->oerodeproof && !obj->oartifact
        && obj->oclass != GEM_CLASS)
        return TRUE;
    /* Drow objects are brittle if in the light.
     * Drow weapons are a bit sturdier.
     * Melee weapons have 1/16 chance of breakage when break_glass_obj
     * is considered, thrown/kicked/etc. weapons have a 3/8 chance,
     * ammo (arrows/bolts) gets a gentler 1/8 chance because it also
     * eats the standard projectile-breakage roll inside thitmonst(),
     * and armor has a 1/6 chance regardless */
    if (obj->material == ADAMANTINE && is_drow_obj(obj)
        && !obj->oartifact && !spot_is_dark(x, y)) {
        if (!is_drow_weapon(obj))
            return TRUE;
        if (is_ammo(obj) ? !rn2(8) : (rn2(8) < 3))
            return TRUE;
    }
    /* armor and weapons of inferior quality can sometimes
       fall apart with use */
    if (obj->forged_qual == FQ_INFERIOR
        && !obj->oartifact && (rn2(8) < 3))
        return TRUE;
    switch (obj->oclass == POTION_CLASS ? POT_WATER : obj->otyp) {
    case EXPENSIVE_CAMERA:
    case POT_WATER: /* really, all potions */
    case EGG:
    case CREAM_PIE:
    case MELON:
    case ACID_VENOM:
    case BLINDING_VENOM:
    case SNOWBALL:
    case BALL_OF_WEBBING:
    case BARBED_NEEDLE:
        return TRUE;
    default:
        return FALSE;
    }
}

staticfn void
breakmsg(struct obj *obj, boolean in_view)
{
    const char *to_pieces;

    if (is_crackable(obj)) /* breakobj() will call erode_obj() for message */
        return;

    to_pieces = "";
    switch (obj->oclass == POTION_CLASS ? POT_WATER : obj->otyp) {
    default:
        /* glass or crystal wand, adamantine (drow objects)
           in light, or inferior quality objects */
        if (!(obj->material == GLASS
              || obj->material == ADAMANTINE
              || obj->forged_qual == FQ_INFERIOR))
            impossible("breaking odd object (%d)?", obj->otyp);
        if (obj->forged_qual == FQ_INFERIOR) {
            if (!in_view && !Deaf)
                You_hear("something fall apart!");
            else
                pline("%s fall%s apart!",
                      Doname2(obj), (obj->quan == 1L) ? "s" : "");
            break;
        }
        FALLTHROUGH;
        /*FALLTHRU*/
    case LENSES:
    case MIRROR:
    case CRYSTAL_BALL:
    case EXPENSIVE_CAMERA:
        to_pieces = " into a thousand pieces";
        FALLTHROUGH;
    /*FALLTHRU*/
    case POT_WATER: /* really, all potions */
        if (!in_view)
            You_hear("%s shatter!", something);
        else
            pline("%s shatter%s%s!", Doname2(obj),
                  (obj->quan == 1L) ? "s" : "", to_pieces);
        break;
    case EGG:
    case MELON:
    case BALL_OF_WEBBING:
        pline("Splat!");
        break;
    case CREAM_PIE:
        if (in_view)
            pline("What a mess!");
        break;
    case ACID_VENOM:
    case BLINDING_VENOM:
        pline("Splash!");
        break;
    case SNOWBALL:
        pline("Thwap!");
        break;
    case BARBED_NEEDLE:
        pline("Thwack!");
        break;
    case DARK_ELVEN_SPEAR:
    case DARK_ELVEN_DAGGER:
    case DARK_ELVEN_SHORT_SWORD:
    case DARK_ELVEN_BROADSWORD:
    case DARK_ELVEN_LONG_SWORD:
    case DARK_ELVEN_MACE:
    case DARK_ELVEN_HEAVY_MACE:
    case DARK_ELVEN_BOW:
    case DARK_ELVEN_ARROW:
    case DARK_ELVEN_HAND_CROSSBOW:
    case DARK_ELVEN_CROSSBOW_BOLT:
    case DARK_ELVEN_BRACERS:
    case DARK_ELVEN_CHAIN_MAIL:
        if (!in_view && !Deaf)
            You_hear("%s crumble apart!", something);
        else
            pline("%s crumble%s into fragments!",
                  Doname2(obj), (obj->quan == 1L) ? "s" : "");
        break;
    }
}

/* Possibly destroy a glass object by its use in melee or thrown combat.
 * Return TRUE if destroyed.
 * Separate logic from breakobj because we are not unconditionally
 * breaking the object, and we also need to make sure it's removed from
 * the inventory properly */
boolean
break_glass_obj(struct obj *obj)
{
    long unwornmask;
    boolean ucarried;
    coordxy x, y; /* position of the object */

    if (!obj)
        return FALSE;

    /* guard against objects that can never break
       or go 'splat!' */
    if (!(obj->material == GLASS
          || obj->material == FLESH
          || obj->material == VEGGY
          || obj->material == ADAMANTINE
          || obj->forged_qual == FQ_INFERIOR))
        return FALSE;

    ucarried = carried(obj);

    if (ucarried) {
        x = u.ux;
        y = u.uy;
    } else if (mcarried(obj)) {
        struct monst *mon = obj->ocarry;

        x = mon->mx;
        y = mon->my;
    } else {
        /* Object has been moved, freed, or is no longer equipped.
           This can happen when monster death processing occurs before
           glass breakage checks. Gracefully skip breakage */
        return FALSE;
    }

    /* Glass armor cracks rather than shattering, and only the crack
       that finishes it off destroys it. That model is upstream's -
       master's breakobj() always deletes - and it stays, but the odds
       are master's: breaktest() inflates the resistance roll to 90 for
       crackable armor so that a throw, drop or kick chips it slowly,
       and compounding that with the rn2(6) force gate below would leave
       glass armor effectively immune in melee. So the melee channel
       runs master's own obj_resists(obj, 1, 99) and never consults
       breaktest at all. erode_obj() does the unwearing, the messaging
       and the deletion, and reports honestly */
    if (is_crackable(obj)) {
        struct monst *mon = mcarried(obj) ? obj->ocarry : (struct monst *) 0;
        boolean were_gloves, gone;

        /* oerodeproof is tested here for the same reason master tests
           it in breaktest's glass arm: tempered glass does not break.
           Without it erode_obj would answer "somehow, your helm is not
           affected" every few blows, and identify the erodeproofing */
        if (obj->oerodeproof || obj_resists(obj, 1, 99) || rn2(6)
            || !obj->owornmask)
            return FALSE;
        were_gloves = (obj->owornmask & W_ARMG) != 0L;
        gone = (erode_obj(obj, armor_simple_name(obj), ERODE_FRACTURE,
                          EF_DESTROY | EF_VERBOSE) == ER_DESTROYED);
        /* erode_obj unwears a monster's gear through
           extract_from_minvent, which has no petrification hook of its
           own; the hero's side is covered by Gloves_off. The stoning
           is the hero's kill only when the hero's blow broke the
           gloves, not when another monster's did */
        if (gone && mon && were_gloves)
            mselftouch(mon, (const char *) 0, !svc.context.mon_moving);
        return gone;
    }

    if (!breaktest(obj, x, y)
        || spit_object(obj)
        || rn2(6)) /* items are subject to less force than when thrown */
        return FALSE;
    /* now we are definitely breaking it */

    /* remove its worn flags */
    unwornmask = obj->owornmask;
    if (!unwornmask) {
        /* Object is in inventory but not equipped */
        return FALSE;
    }
    if (ucarried) { /* hero's item */
        if (obj->quan == 1L) {
            unsigned obj_oid = obj->o_id;

            /* weapon handling */
            if (obj == uwep)
                uwepgone();
            /* no u.twoweap test: master has one, but the flag can
               already have been cleared this turn by the primary
               weapon's own destruction (setworn -> set_twoweap), while
               hitum() still swings the off-hand it captured earlier.
               Skipping uswapwepgone() there would free the object with
               the uswapwep global still pointing at it */
            if (obj == uswapwep)
                uswapwepgone();
            /* armor/accessory handling. some of these will never be
               called currently (e.g. no such thing as a glass cloak or
               t-shirt), but we'll cover all the bases in case of future
               changes. where a destroyed-item variant exists it is used
               in preference to the take-off one: Armor_gone rather than
               Armor_off, Ring_gone rather than Ring_off */
            if (obj == uarmf)
                (void) Boots_off();
            if (obj == uarmc)
                (void) Cloak_off();
            if (obj == uarmh)
                (void) Helmet_off();
            if (obj == uarmg)
                (void) Gloves_off();
            if (obj == uarms)
                (void) Shield_off();
            if (obj == uarmu)
                (void) Shirt_off();
            if (obj == uarm)
                (void) Armor_gone();
            if (obj == uamul)
                Amulet_off();
            if (obj == uleft)
                Ring_gone(uleft);
            if (obj == uright)
                Ring_gone(uright);
            /* the removal calls above can end levitation and drop the
               hero into lava or water, which may free obj. Check by id
               rather than dereferencing a possibly freed pointer
               (carried() reads obj->where) */
            if (!o_on(obj_oid, gi.invent))
                return FALSE;
        }
        obj->ox = u.ux, obj->oy = u.uy;
    } else if (mcarried(obj)) { /* monster's item */
        struct monst *mon = obj->ocarry;

        if (obj->quan == 1L) {
            mon->misc_worn_check &= ~unwornmask;
            if (unwornmask & W_WEP) {
                setmnotwielded(mon, obj);
                possibly_unwield(mon, FALSE);
            }
            if (unwornmask & W_SWAPWEP)
                setmnotwielded2(mon, obj);
            if (unwornmask & W_ARMG)
                mselftouch(mon, (const char *) 0,
                           !svc.context.mon_moving);
            /* extinguish a worn artifact light (shield of light,
               gold/shadow/chromatic dragon armor) before the worn
               mask that artifact_light() depends on is cleared */
            if (obj->lamplit && artifact_light(obj))
                end_burn(obj, FALSE);
            /* shouldn't really be needed, but be safe. master calls
               this update_mon_intrinsics; 5.0 renamed it */
            update_mon_extrinsics(mon, obj, FALSE, FALSE);
        }
        obj->ox = mon->mx, obj->oy = mon->my;
    } else {
        impossible("breaking glass obj not in inventory?");
        return FALSE;
    }

    /* guard against carrier at (0,0) during parkguard/mondead transition;
       breakobj -> newsym/maybe_unhide_at would otherwise touch invalid
       coords */
    if (!isok(obj->ox, obj->oy)) {
        impossible("break_glass_obj: invalid coords (%d,%d)",
                   obj->ox, obj->oy);
        return FALSE;
    }

    if (obj->quan == 1L) {
        obj->owornmask = 0L;
        if (cansee(obj->ox, obj->oy))
            pline("%s %s!", Yname2(obj),
                  (obj->material == ADAMANTINE
                   ? "crumbles into fragments"
                   : obj->forged_qual == FQ_INFERIOR ? "falls apart"
                                                     : "breaks into pieces"));
    } else {
        if (cansee(obj->ox, obj->oy))
            pline("One of %s %s!", yname(obj),
                  (obj->material == ADAMANTINE
                   ? "crumbles into fragments"
                   : obj->forged_qual == FQ_INFERIOR ? "falls apart"
                                                     : "breaks into pieces"));
        obj = splitobj(obj, 1L);
    }
    (void) breakobj(obj, obj->ox, obj->oy, !svc.context.mon_moving, TRUE);
    if (ucarried)
        update_inventory();
    return TRUE;
}

staticfn int
throw_gold(struct obj *obj)
{
    int range, odx, ody;
    struct monst *mon;

    if (!u.dx && !u.dy && !u.dz) {
        You("cannot throw gold at yourself.");
        /* If we tried to throw part of a stack, force it to merge back
           together (same as in throw_obj).  Essential for gold. */
        if (obj->o_id == svc.context.objsplit.parent_oid
            || obj->o_id == svc.context.objsplit.child_oid)
            (void) unsplitobj(obj);
        return ECMD_CANCEL;
    }
    freeinv(obj);
    if (u.uswallow) {
        const char *swallower = mon_nam(u.ustuck);

        if (digests(u.ustuck->data))
            /* note: s_suffix() returns a modifiable buffer */
            swallower = strcat(s_suffix(swallower), " entrails");
        pline_The("gold disappears into %s.", swallower);
        add_to_minv(u.ustuck, obj);
        return ECMD_TIME;
    }

    if (u.dz) {
        if (u.dz < 0 && !Is_airlevel(&u.uz) && !Underwater
            && !Is_waterlevel(&u.uz)) {
            pline_The("gold hits the %s, then falls back on top of your %s.",
                      ceiling(u.ux, u.uy), body_part(HEAD));
            /* some self damage? */
            if (uarmh)
                pline("Fortunately, you are wearing %s!",
                      an(helm_simple_name(uarmh)));
        }
        gb.bhitpos.x = u.ux;
        gb.bhitpos.y = u.uy;
    } else {
        /* consistent with range for normal objects */
        range = (int) ((ACURRSTR) / 2 - obj->owt / 40);

        /* see if the gold has a place to move into */
        odx = u.ux + u.dx;
        ody = u.uy + u.dy;
        if (!isok(odx, ody)
            || !ZAP_POS(levl[odx][ody].typ) || closed_door(odx, ody)) {
            gb.bhitpos.x = u.ux;
            gb.bhitpos.y = u.uy;
        } else {
            mon = bhit(u.dx, u.dy, range, THROWN_WEAPON,
                       (int (*)(MONST_P, OBJ_P)) 0,
                       (int (*)(OBJ_P, OBJ_P)) 0, &obj);
            if (!obj)
                return ECMD_TIME; /* object is gone */
            if (mon) {
                if (ghitm(mon, obj)) /* was it caught? */
                    return ECMD_TIME;
            } else {
                if (ship_object(obj, gb.bhitpos.x, gb.bhitpos.y, FALSE))
                    return ECMD_TIME;
            }
        }
    }

    if (flooreffects(obj, gb.bhitpos.x, gb.bhitpos.y, "fall"))
        return ECMD_TIME;
    if (u.dz > 0)
        pline_The("gold hits the %s.", surface(gb.bhitpos.x, gb.bhitpos.y));
    place_object(obj, gb.bhitpos.x, gb.bhitpos.y);
    if (*u.ushops)
        sellobj(obj, gb.bhitpos.x, gb.bhitpos.y);
    stackobj(obj);
    newsym(gb.bhitpos.x, gb.bhitpos.y);
    return ECMD_TIME;
}

#undef AutoReturn

/*dothrow.c*/
