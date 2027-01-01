/* $NHDT-Header: NetHack 5.0 end.c 2026/06/20_22:26:43 NetHack-5.0:1.353 $ */
/* Copyright (c) Stichting Mathematisch Centrum, Amsterdam, 1985. */
/*-Copyright (c) Robert Patrick Rankin, 2012. */
/* NetHack may be freely redistributed.  See license for details. */

#define NEED_VARARGS /* comment line for pre-compiled headers */

#include "hack.h"
#ifndef NO_SIGNAL
#include <signal.h>
#endif
#include "dlb.h"

#ifndef SFCTOOL
#ifndef NO_SIGNAL
staticfn void done_intr(int);
# if defined(UNIX) || defined(VMS) || defined(__EMX__)
staticfn void done_hangup(int);
# endif
#endif
staticfn void disclose(int, boolean);
staticfn void get_valuables(struct obj *) NO_NNARGS;
staticfn void sort_valuables(struct valuable_data *, int);
staticfn void artifact_score(struct obj *, boolean, winid);
staticfn boolean fuzzer_savelife(int);
staticfn boolean sentient_arise(int);
ATTRNORETURN staticfn void really_done(int) NORETURN;
staticfn void savelife(int);
staticfn boolean should_query_disclose_option(int, char *);
#if defined(DUMPLOG) || defined(DUMPHTML)
staticfn boolean is_hp_tracking_msg(const char *);
staticfn void dump_plines(void);
#endif
staticfn void dump_everything(int, time_t);
staticfn void fixup_death(int);
staticfn void spill_blasting_bag(struct obj *) NO_NNARGS;
#endif /* SFCTOOL */
staticfn int wordcount(char *);
staticfn void bel_copy1(char **, char *);

#ifndef SFCTOOL
#define done_stopprint program_state.stopprint

/* number of times a draugr hero can revive from death */
#define DRAUGR_REVIVE rnd(3)

/*
 * The order of these needs to match the macros in hack.h.
 */
static NEARDATA const char *deaths[] = {
    /* the array of death */
    "died", "choked", "poisoned", "starvation", "drowning", "burning",
    "dissolving under the heat and pressure", "crushed", "turned to stone",
    "turned into slime", "decapitated", "incinerated", "disintegrated",
    "genocided", "panic", "trickery", "quit", "escaped", "ascended"
};

static NEARDATA const char *ends[] = {
    /* "when you %s" */
    "died", "choked", "were poisoned",
    "starved", "drowned", "burned",
    "dissolved in the lava",
    "were crushed", "turned to stone",
    "turned into slime", "were decapitated",
    "were incinerated", "were disintegrated",
    "were genocided", "panicked", "were tricked",
    "quit", "escaped", "ascended"
};

static boolean Schroedingers_cat = FALSE;

/* ^C came while the game was waiting for something other than a command,
   the answer to a prompt or a --More--; that is still open when the quit
   question has been answered no */
static boolean interrupted_prompt = FALSE;

/* called as signal() handler, so sent at least one arg */
/*ARGSUSED*/
void
done1(int sig_unused UNUSED)
{
#ifndef NO_SIGNAL
    (void) signal(SIGINT, SIG_IGN);
#endif
    iflags.debug_fuzzer = fuzzer_off;
    if (flags.ignintr) {
#ifndef NO_SIGNAL
        (void) signal(SIGINT, (SIG_RET_TYPE) done1);
#endif
        clear_nhwindow(WIN_MESSAGE);
        curs_on_u();
        wait_synch();
        if (gm.multi > 0)
            nomul(0);
    } else {
        int save_input_state = program_state.input_state;

        interrupted_prompt = (save_input_state != commandInp);
        (void) done2();
        interrupted_prompt = FALSE;
        /* reading the answer may have reset it */
        program_state.input_state = save_input_state;
    }
}

/* "#quit" command or keyboard interrupt */
int
done2(void)
{
    boolean abandon_tutorial = FALSE, really_quit = FALSE;

    if (In_tutorial(&u.uz)
        && y_n("Switch from the tutorial back to regular play?") == 'y')
        abandon_tutorial = TRUE;
    else if (paranoid_query(ParanoidQuit, "Really quit without saving?"))
        really_quit = TRUE;
    else if (!interrupted_prompt)
        pline1(Never_mind);

    if (!really_quit) {
#ifndef NO_SIGNAL
        (void) signal(SIGINT, (SIG_RET_TYPE) done1);
#endif
        if (abandon_tutorial || interrupted_prompt)
            clear_nhwindow(WIN_MESSAGE);
        curs_on_u();
        wait_synch();
        if (gm.multi > 0)
            nomul(0);
        if (gm.multi == 0) {
            u.uinvulnerable = FALSE; /* avoid ctrl-C bug -dlc */
            u.usleep = 0;
        }

        if (abandon_tutorial) {
            /* mention_decor can be processed now */
            rcfile_only_this_option(opt_mention_decor);
            schedule_goto(&u.ucamefrom, UTOTYPE_ATSTAIRS,
                          "Resuming regular play.", (char *) 0);
        }
        return ECMD_OK;
    }

#if (defined(UNIX) || defined(VMS) || defined(LATTICE))
    if (wizard) {
        int c;
#ifdef VMS
        extern int debuggable; /* sys/vms/vmsmisc.c, vmsunix.c */

        c = !debuggable ? 'n' : ynq("Enter debugger?");
#else
#ifdef LATTICE
        c = ynq("Create SnapShot?");
#else
        c = ynq("Dump core?");
#endif
#endif
        if (c == 'y') {
#ifndef NO_SIGNAL
            (void) signal(SIGINT, (SIG_RET_TYPE) done1);
#endif
            if (soundprocs.sound_exit_nhsound)
                (*soundprocs.sound_exit_nhsound)("done2");

            exit_nhwindows((char *) 0);
            NH_abort(NULL);
        } else if (c == 'q')
            done_stopprint++;
    }
#endif
    done(QUIT);
    return ECMD_OK;
}

#ifndef NO_SIGNAL
/* called as signal() handler, so sent at least 1 arg */
/*ARGSUSED*/
staticfn void
done_intr(int sig_unused UNUSED)
{
    done_stopprint++;
    (void) signal(SIGINT, SIG_IGN);
#if defined(UNIX) || defined(VMS)
#ifndef VMSVSI
    (void) signal(SIGQUIT, SIG_IGN);
#endif
#endif
    return;
}

#if defined(UNIX) || defined(VMS) || defined(__EMX__)
/* signal() handler */
staticfn void
done_hangup(int sig)
{
#ifdef HANGUPHANDLING
    program_state.done_hup++;
#endif
    sethanguphandler((void (*)(int)) SIG_IGN);
    done_intr(sig);
    return;
}
#endif
#endif /* NO_SIGNAL */

/* From xNetHack (modified) - If the player is killed by something that
 * allows their body to continue existing as some kind of monster that's
 * not a ghost, they might retain their original mind and agency (and the
 * game won't end after all). However, this comes with a drawback - the
 * new form has intrinsic unchanging, and dying in that form will cause
 * permanent death.
 * Returns true if and only if the player can continue playing.
 * Assumes u.ugrave_arise has already been set to the correct monster
 * number.
 */
staticfn boolean
sentient_arise(int how)
{
    int mon_nm;

    /* nothing rises from a body the death destroyed; these deaths can
       reach here with a rise form already picked (the killer's arm in
       set_ugrave_arise() overwrites a disintegration's no-corpse value)
       because really_done() picks the no-corpse and statue forms only
       after this runs */
    if (how == DECAPITATED || how == INCINERATED || how == DISINTEGRATED
        || how == STONING || how == BURNING || how == DISSOLVED)
        return FALSE;

    if (how == TURNED_SLIME) {
        /* special case, isn't set by done_in_by */
        mon_nm = PM_GREEN_SLIME;
    } else {
        mon_nm = u.ugrave_arise;
    }
    if (mon_nm < LOW_PM || (svm.mvitals[mon_nm].mvflags & G_GENOD))
        return FALSE;

    /* already got one shot... don't give third chances.
     * or was unluckily wearing an amulet of unchanging and can't
     * resurrect as a monster anyway */
    if (Unchanging)
        return FALSE;

    /* Draugr can already revive a number of times when killed */
    if (Race_if(PM_DRAUGR))
        return FALSE;

    /* The chances of this happening are based on how lucky you are */
    if (u.uluck < 3)
        return FALSE;

    /* different monsters have different chances of keeping mind intact.
     * The chances of this happening are rare */
    if ((mon_nm == PM_GREEN_SLIME && !rn2(3))
        || (mon_nm == PM_WRAITH && !rn2(8))
        || (mon_nm == PM_GHOUL && !rn2(6))
        || (mons[mon_nm].mlet == S_VAMPIRE && !rn2(10))
        || (mon_nm == PM_VAMPIRE_MAGE && !rn2(20))
        || (mon_nm == PM_BARROW_WIGHT && !rn2(10))
        || (mon_nm == PM_MIND_FLAYER && !rn2(20))
        || (mon_nm == PM_REVENANT && !rn2(8))
        || (mon_nm == PM_SPECTRE && !rn2(16))
        || (mons[mon_nm].mlet == S_MUMMY && !rn2(8))
        || (mons[mon_nm].mlet == S_ZOMBIE && !rn2(8))) {
        u.ugrave_arise = NON_PM;

        if (mon_nm != PM_GREEN_SLIME) {
            /* green slime already has transformation messages */
            pline("Your soul does not leave your %s.",
                  rn2(2) ? "dead body" : "corpse");
        }
        /* Set unchanging FIRST (polymon doesn't care about it):
         * otherwise it's possible for the hero to get blasted by
         * artifacts or whatever after transforming in polymon, and if
         * that calls rehumanize before unchanging is set, the hero
         * will rehumanize normally */
        HUnchanging |= FROMOUTSIDE;
        if (mon_nm != PM_GREEN_SLIME) {
            /* slimed_to_death() already polyed us into green slime, we
             * don't want to call it again as that will trigger
             * newman() */
            polymon(mon_nm);
        } else {
            /* but... at the same time, need to undo done()'s setting
             * of mh to 0 if we did turn into a green slime (mhmax
             * should still be set from the first polymon) */
            u.mh = u.mhmax;
        }
        livelog_printf(LL_LIFESAVE,
                       "became permanently transformed into a %s",
                       mons[mon_nm].pmnames[NEUTRAL]);
        /* bug: if u.uhp <= 0, monsters won't attack for some reason
         * set to max, not like you're ever going to need it again */
        u.uhp = u.uhpmax;
        disp.botl = TRUE;
        pline(
      "Somehow, you retain your identity and what you must still do.");
        return TRUE;
    }
    return FALSE;
}

/* the killer paws through the death pile when it cares about loot and
   is standing next to the hero */
#define is_rummager(mon) \
    ((likes_gold((mon)->data) || likes_gems((mon)->data)     \
      || likes_objs((mon)->data) || likes_magic((mon)->data) \
      || is_covetous((mon)->data))                            \
     && distu((mon)->mx, (mon)->my) < 3)

DISABLE_WARNING_FORMAT_NONLITERAL /* one compiler warns if the format
                                     string is the result of a ? x : y */

void
done_in_by(struct monst *mtmp, int how)
{
    char buf[BUFSZ];
    /* the form, not r_data()'s race archetype: the names and the unique
       test describe the form, and set_ugrave_arise() reads the race
       from the monster (zombie_maker(), racial_vampire()) */
    struct permonst *mptr = mtmp->data,
                    *champtr = ismnum(mtmp->cham) ? &mons[mtmp->cham]
                                                  : mptr;
    boolean distorted = (boolean) (Hallucination && canspotmon(mtmp)),
            mimicker = (M_AP_TYPE(mtmp) == M_AP_MONSTER),
            imitator = (mptr != champtr || mimicker);

    You((how == STONING) ? "turn to stone..."
        : (Race_if(PM_DRAUGR) || Race_if(PM_VAMPIRE))
          ? "have been destroyed..."
          : "die...");
    mark_synch(); /* flush buffered screen output */
    buf[0] = '\0';
    svk.killer.format = KILLED_BY_AN;
    /* "killed by the high priest of Crom" is okay,
       "killed by the high priest" alone isn't */
    if ((mptr->geno & G_UNIQ) != 0 && !(imitator && !mimicker)
        && !(mptr == &mons[PM_HIGH_PRIEST] && !mtmp->ispriest)) {
        if (!type_is_pname(mptr))
            Strcat(buf, "the ");
        svk.killer.format = KILLED_BY;
    }
    /* _the_ <invisible> <distorted> ghost of Dudley */
    if (has_ebones(mtmp)) {
        Strcat(buf, "the ");
        svk.killer.format = KILLED_BY;
    }
    (void) monhealthdescr(mtmp, TRUE, eos(buf));
    if (mtmp->minvis && !unique_corpstat(mptr))
        Strcat(buf, "invisible ");
    if (distorted)
        Strcat(buf, "hallucinogen-distorted ");

    if (imitator) {
        char shape[BUFSZ], racenm[BUFSZ];
        const char *realnm = pmname(champtr, Mgender(mtmp)),
                   *fakenm = pmname(mptr, Mgender(mtmp));
        boolean alt = is_vampshifter(mtmp);

        /* a racial form carries its race, as x_monnam() names it ("a
           doppelganger imitating a dwarvish valkyrie"); a mimicker's
           form is its real name unless it is also a shapeshifter */
        if (has_erac(mtmp) && !type_is_pname(mptr)
            && mptr != &mons[PM_HIGH_PRIEST]) {
            Strcat(racial_adj(racenm, mtmp), fakenm);
            if (!mimicker)
                fakenm = racenm;
            else if (champtr == mptr)
                realnm = racenm;
        }
        if (mimicker) {
            /* realnm names the real form (or the shapeshifter's innate
               one, for a shapeshifter pet that ate a mimic); set up fake
               mptr for type_is_pname/the_unique_pm */
            mptr = &mons[mtmp->mappearance];
            fakenm = pmname(mptr, Mgender(mtmp));
        } else if (alt && strstri(realnm, "vampire")
                   && !strcmp(fakenm, "vampire bat")) {
            /* special case: use "vampire in bat form" in preference
               to redundant looking "vampire in vampire bat form" */
            fakenm = "bat";
        }
        /* for the alternate format, always suppress any article;
           pname and the_unique should also have s_suffix() applied,
           but vampires don't take on any shapes which warrant that */
        if (alt || type_is_pname(mptr)) /* no article */
            Strcpy(shape, fakenm);
        else if (the_unique_pm(mptr)) /* "the"; don't use the() here */
            Snprintf(shape, sizeof shape, "the %s", fakenm);
        else /* "a"/"an" */
            Strcpy(shape, an(fakenm));
        /* omit "called" to avoid excessive verbosity */
        Sprintf(eos(buf),
                alt ? "%s in %s form"
                    : mimicker ? "%s disguised as %s"
                               : "%s imitating %s",
                realnm, shape);
        mptr = mtmp->data; /* reset for mimicker case */
    } else if (mtmp->isshk) {
        /* the true name, as for priests below; shkname() would give a
           random one while hallucinating */
        (void) shk_killer_name(eos(buf), mtmp);
        svk.killer.format = KILLED_BY;
    } else if (mtmp->ispriest || mtmp->isminion) {
        /* m_monnam() suppresses "the" prefix plus "invisible", and
           it overrides the effect of Hallucination on priestname() */
        Strcat(buf, m_monnam(mtmp));
    } else {
        /* x_monnam() carries the racial adjective ("centaurian soldier")
           that a bare species name of the race archetype would drop */
        Strcat(buf, x_monnam(mtmp, ARTICLE_NONE, (char *) 0,
                             (EXACT_NAME | SUPPRESS_NAME | SUPPRESS_RIDER),
                             FALSE));
        if (has_mgivenname(mtmp)) {
            Sprintf(eos(buf), " %s %s",
                    has_ebones(mtmp) ? "of" : "called",
                    MGIVENNAME(mtmp));
        }
    }

    if (gk.killer_weapon) {
        char mbuf[BUFSZ];
        /* a possessive ("<mon>'s weapon") only reads well on a simple name;
           an appositive/genitive/clause name (shopkeeper, bones monster,
           priest, "called X", or shapeshifter) needs the "by" form instead.
           simple uniques and titles (Asmodeus, the Wizard of Yendor) stay
           possessive */
        boolean compound = (imitator || mtmp->isshk || has_ebones(mtmp)
                            || mtmp->ispriest || mtmp->isminion
                            || has_mgivenname(mtmp));

        /* fold the monster's article inline so the reason is one KILLED_BY */
        Strcpy(mbuf, (svk.killer.format == KILLED_BY_AN) ? an(buf) : buf);
        /* a proper-noun artifact ("a Woodland-elf's Sting") also reads
           oddly possessive, so it too uses the "by" form */
        if (compound || gk.killer_weapon->oartifact)
            Snprintf(svk.killer.name, sizeof svk.killer.name,
                     "%s wielded by %s", killer_xname(gk.killer_weapon),
                     mbuf);
        else
            (void) weapon_killer(svk.killer.name, mbuf, "", gk.killer_weapon);
        svk.killer.format = KILLED_BY;
    } else {
        Strcpy(svk.killer.name, buf);
    }

    /* might need to fix up multi_reason if 'mtmp' caused the reason */
    if (gm.multi_reason
        && gm.multi_reason > gm.multireasonbuf
        && gm.multi_reason
           < gm.multireasonbuf + sizeof gm.multireasonbuf - 1) {
        char reasondummy, *p;
        unsigned reasonmid = 0;

        /*
         * multireasonbuf[] contains 'm_id:reason' and multi_reason
         * points at the text past the colon, so we have something
         * like "42:paralyzed by a ghoul"; if mtmp->m_id matches 42
         * then we truncate 'reason' at its first space so that final
         * death reason becomes "Killed by a ghoul, while paralyzed."
         * instead of "Killed by a ghoul, while paralyzed by a ghoul."
         * (3.6.x gave "Killed by a ghoul, while paralyzed by a monster."
         * which is potentially misleading when the monster is also
         * the killer.)
         *
         * Note that if the hero is life-saved and then killed again
         * before the helplessness has cleared, the second death will
         * report the truncated helplessness reason even if some other
         * monster performs the /coup de grace/.
         */
        if (sscanf(gm.multireasonbuf, "%u:%c", &reasonmid, &reasondummy) == 2
            && mtmp->m_id == reasonmid) {
            if ((p = strchr(gm.multireasonbuf, ' ')) != 0)
                *p = '\0';
        }
    }

    /* the killer gets to loot the bones pile (savebones()); a digesting
       engulfer has already eaten its fill, and a monster that died
       alongside the hero says nothing */
    gu.ukiller = mtmp;
    if (!Lifesaved) {
        if (u.uswallow) {
            if (u.ustuck == mtmp && !DEADMONSTER(mtmp)
                && digests(mtmp->data))
                pline("%s emits a satisfied belch.", Monnam(mtmp));
        } else if (!DEADMONSTER(mtmp) && is_rummager(mtmp)) {
            pline("%s starts to %s your possessions...", Monnam(mtmp),
                  (nohands(mtmp->data) || nolimbs(mtmp->data))
                      ? "root through"
                      : rn2(2) ? "ransack" : "rummage through");
        }
    }

    set_ugrave_arise(mtmp);

    done(how);
    return;
}

RESTORE_WARNING_FORMAT_NONLITERAL

/* what, if anything, a hero killed by 'mtmp' rises from the grave as;
   only a match assigns, so a caller's earlier choice (a disintegration's
   no-corpse sentinel) survives a killer that names none */
void
set_ugrave_arise(struct monst *mtmp)
{
    struct permonst *mptr = mtmp->data;

    /*
     * Chicken and egg issue:
     *  Ordinarily Unchanging ought to override something like this,
     *  but the transformation occurs at death.  With the current code,
     *  the effectiveness of Unchanging stops first, but a case could
     *  be made that it should last long enough to prevent undead
     *  transformation.  (Turning to slime isn't an issue here because
     *  Unchanging prevents that from happening.)
     */
    if (mptr == &mons[PM_WRAITH] || mptr == &mons[PM_BARROW_WIGHT])
        u.ugrave_arise = PM_WRAITH;
    else if (mptr->mlet == S_MUMMY && gu.urace.mummynum != NON_PM)
        u.ugrave_arise = gu.urace.mummynum;
    /* liches count as zombie makers (zombie_maker()), so this arm has
       to precede the zombie arm for a lich's kill to rise as a revenant
       rather than as a racial zombie */
    else if (mptr->mlet == S_LICH)
        u.ugrave_arise = PM_REVENANT;
    else if (zombie_maker(mtmp) && gu.urace.zombienum != NON_PM)
        u.ugrave_arise = gu.urace.zombienum;
    /* Vampire Mages can produce more of their kind if
       conditions are just right */
    else if (mptr == &mons[PM_VAMPIRE_MAGE] && Race_if(PM_HUMAN)
             && Role_if(PM_WIZARD))
        u.ugrave_arise = PM_VAMPIRE_MAGE;
    else if (racial_vampire(mtmp) && Race_if(PM_HUMAN))
        u.ugrave_arise = PM_VAMPIRE_SOVEREIGN;
    else if (mptr == &mons[PM_GHOUL])
        u.ugrave_arise = PM_GHOUL;
    else if (mptr == &mons[PM_NAZGUL])
        u.ugrave_arise = PM_BARROW_WIGHT;
    else if (mptr == &mons[PM_MIND_FLAYER_LARVA])
        u.ugrave_arise = PM_MIND_FLAYER;
    /* The player will rise as a spectre if killed by one
       or if their experience level was rank 7 (level 22)
       or higher when they died */
    else if (mptr == &mons[PM_SPECTRE] || u.ulevel > 21)
        u.ugrave_arise = PM_SPECTRE;
    /* this could happen if a high-end vampire kills the hero
       when ordinary vampires are genocided; ditto for wraiths */
    if (u.ugrave_arise >= LOW_PM
        && (svm.mvitals[u.ugrave_arise].mvflags & G_GENOD))
        u.ugrave_arise = NON_PM;
}

/* a monster's attack is about to kill the hero through done() with a
   death reason of its own rather than through done_in_by(); it is still
   that monster's kill, so it loots the bones pile and, when the death
   leaves a body ('rises'), the hero rises as its melee kill would; a
   Null 'mtmp' (an artifact nobody wields) records nothing */
void
set_monster_killer(struct monst *mtmp, boolean rises)
{
    if (!mtmp)
        return;
    gu.ukiller = mtmp;
    if (rises)
        set_ugrave_arise(mtmp);
}

/* as set_monster_killer(), for an attack about to take 'loss' hit points
   through losehp() with its own reason: only a loss fatal to the hero's
   real body is the monster's kill, losehp()'s own test, as mdamageu()
   would make it; a polymorphed hero just reverts, crediting nothing */
void
set_monster_killer_hp(struct monst *mtmp, int loss, boolean rises)
{
    if (!Upolyd && u.uhp - loss < 1)
        set_monster_killer(mtmp, rises);
}

/* the hero lived through a call that set_monster_killer() was made for */
void
clear_monster_killer(struct monst *mtmp)
{
    if (!mtmp)
        return;
    gu.ukiller = (struct monst *) 0;
    u.ugrave_arise = NON_PM;
}

/* some special cases for overriding while-helpless reason */
static const struct {
    int why, unmulti;
    const char *exclude, *include;
} death_fixups[] = {
    /* "petrified by <foo>, while getting stoned" -- "while getting stoned"
       prevented any last-second recovery, but it was not the cause of
       "petrified by <foo>" */
    { STONING, 1, "getting stoned", (char *) 0 },
    /* "died of starvation, while fainted from lack of food" is accurate
       but sounds a fairly silly (and doesn't actually appear unless you
       splice together death and while-helpless from xlogfile) */
    { STARVING, 0, "fainted from lack of food", "fainted" },
};

/* clear away while-helpless when the cause of death caused that
   helplessness (ie, "petrified by <foo> while getting stoned") */
staticfn void
fixup_death(int how)
{
    int i;

    if (gm.multi_reason) {
        for (i = 0; i < SIZE(death_fixups); ++i)
            if (death_fixups[i].why == how
                && !strcmp(death_fixups[i].exclude, gm.multi_reason)) {
                if (death_fixups[i].include) /* substitute alternate reason */
                    gm.multi_reason = death_fixups[i].include;
                else /* remove the helplessness reason */
                    gm.multi_reason = (char *) 0;
                gm.multireasonbuf[0] = '\0'; /* dynamic buf stale either way */
                if (death_fixups[i].unmulti) /* possibly hide helplessness */
                    gm.multi = 0L;
                break;
            }
    }
}

#if defined(WIN32) && !defined(SYSCF)
#define NOTIFY_NETHACK_BUGS
#endif

DISABLE_WARNING_FORMAT_NONLITERAL

/*VARARGS1*/
ATTRNORETURN void
panic VA_DECL(const char *, str)
{
    char buf[BUFSZ];
    VA_START(str);
    VA_INIT(str, char *);

    if (program_state.panicking++)
        NH_abort(NULL); /* avoid loops - this should never happen*/

    gb.bot_disabled = TRUE;
    /* log the reason first: what is done about it below may crash or run
       into another panic, and then it would never be known */
    (void) vsnprintf(buf, sizeof buf, str, VA_ARGS);
    paniclog("panic", buf);
    /* while a save file is being read this asks what to do with it, and
       doesn't come back */
    damaged_save((NHFILE *) 0);

    if (iflags.window_inited) {
        raw_print("\r\nOops...");
        wait_synch(); /* make sure all pending output gets flushed */
        if (soundprocs.sound_exit_nhsound)
            (*soundprocs.sound_exit_nhsound)("panic");
        exit_nhwindows((char *) 0);
        iflags.window_inited = FALSE; /* they're gone; force raw_print()ing */
    }

    raw_print(program_state.gameover
                  ? "Postgame wrapup disrupted."
                  : !program_state.something_worth_saving
                        ? "Program initialization has failed."
                        : "Suddenly, the dungeon collapses.");
#ifndef MICRO
#ifdef NOTIFY_NETHACK_BUGS
    if (!wizard)
        raw_printf("Report the following error to \"%s\" or at \"%s\".",
                   DEVTEAM_EMAIL, DEVTEAM_URL);
    else if (program_state.something_worth_saving)
        raw_print("\nError save file being written.\n");
#else /* !NOTIFY_NETHACK_BUGS */
    if (!wizard) {
        const char *maybe_rebuild = !program_state.something_worth_saving
                                     ? "."
                                     : "\nand it may be possible to rebuild.";

// XXX this may need an update if defined(CRASHREPORT) TBD
        if (sysopt.support)
            raw_printf("To report this error, %s%s", sysopt.support,
                       maybe_rebuild);
        else if (sysopt.fmtd_wizard_list) /* formatted SYSCF WIZARDS */
            raw_printf("To report this error, contact %s%s",
                       sysopt.fmtd_wizard_list, maybe_rebuild);
        else
            raw_printf("Report error to \"%s\"%s", WIZARD_NAME,
                       maybe_rebuild);
    }
#endif /* ?NOTIFY_NETHACK_BUGS */
#endif /* !MICRO */

    if (program_state.reading_bonesfile)
        give_up_bones();

#ifndef MICRO
    /* XXX can we move this above the prints?  Then we'd be able to
     * suppress "it may be possible to rebuild" based on dosave0()
     * or say it's NOT possible to rebuild. */
    if (program_state.something_worth_saving && !iflags.debug_fuzzer
        && program_state.reading_bonesfile
        && (program_state.have_checkpoint || program_state.save_kept)) {
        /* the hero is between two levels: only part of the new one is
           there, and the pets on their way to it would be lost; what has
           been written before that is whole. Not so when it is one of this
           game's own level files that can't be read: a checkpoint has that
           file as well, and the save below does without it */
        program_state.preserve_locks = 1;
#ifdef WHEREIS_FILE
        delete_whereis();
#endif
        raw_print(program_state.have_checkpoint
                  ? "Your game can be recovered as it was at the last"
                    " checkpoint."
                  : "Your saved game is still there.");
        if (program_state.have_checkpoint && sysopt.recover)
            raw_printf("%s", sysopt.recover);
    } else if (program_state.something_worth_saving
               && !iflags.debug_fuzzer) {
        set_savefile_name(TRUE); /* player name may have changed */
        set_error_savefile();
        if (dosave0()) {
            /* os/win port specific recover instructions */
            if (sysopt.recover)
                raw_printf("%s", sysopt.recover);
        }
    }
#else
    /* nothing is saved here, so leave the last checkpoint, or the save file
       if there hasn't been one yet, for the next start */
    if (program_state.something_worth_saving && !iflags.debug_fuzzer
        && (program_state.have_checkpoint || program_state.save_kept))
        program_state.preserve_locks = 1;
#endif /* ?MICRO */

    raw_print(buf);

#ifdef WIN32
    interject(INTERJECT_PANIC);
#endif
#if defined(UNIX) || defined(VMS) || defined(LATTICE) || defined(WIN32)
# ifndef CRASHREPORT
    if (wizard)
# endif
        NH_abort(buf); /* generate core dump */
#endif
    VA_END();
    really_done(PANICKED);
}

RESTORE_WARNING_FORMAT_NONLITERAL

staticfn boolean
should_query_disclose_option(int category, char *defquery)
{
    int idx;
    char disclose;
    const char *dop;

    *defquery = 'n';
    if ((dop = strchr(disclosure_options, category)) != 0) {
        idx = (int) (dop - disclosure_options);
        if (idx < 0 || idx >= NUM_DISCLOSURE_OPTIONS) {
            impossible(
                   "should_query_disclose_option: bad disclosure index %d %c",
                       idx, category);
            *defquery = DISCLOSE_PROMPT_DEFAULT_YES;
            return TRUE;
        }
        disclose = flags.end_disclose[idx];
        if (disclose == DISCLOSE_YES_WITHOUT_PROMPT) {
            *defquery = 'y';
            return FALSE;
        } else if (disclose == DISCLOSE_SPECIAL_WITHOUT_PROMPT) {
            *defquery = 'a';
            return FALSE;
        } else if (disclose == DISCLOSE_NO_WITHOUT_PROMPT) {
            *defquery = 'n';
            return FALSE;
        } else if (disclose == DISCLOSE_PROMPT_DEFAULT_YES) {
            *defquery = 'y';
            return TRUE;
        } else if (disclose == DISCLOSE_PROMPT_DEFAULT_SPECIAL) {
            *defquery = 'a';
            return TRUE;
        } else {
            *defquery = 'n';
            return TRUE;
        }
    }
    impossible("should_query_disclose_option: bad category %c", category);
    return TRUE;
}

#if defined(DUMPLOG) || defined(DUMPHTML)
/* check if a message is HP tracking output that should be filtered
   from the dumplog (showdamage/showmondamage output) */
staticfn boolean
is_hp_tracking_msg(const char *msg)
{
    /* filter "(HP -X, Y left)" and "(MHP -X, Y left)" style messages */
    return (msg && (!strncmp(msg, "(HP ", 4) || !strncmp(msg, "(MHP ", 5)));
}

/* output the latest messages, grouping consecutive identical messages
   with a count suffix like "(9x)" - similar to UnNetHack */
staticfn void
dump_plines(void)
{
    int i, j, count;
    char buf[BUFSZ], **strp;
    char *prev_msg = NULL;

    putstr(0, ATR_HEADING, "Latest messages:");
    count = 0;

    for (i = 0, j = (int) gs.saved_pline_index; i < DUMPLOG_MSG_COUNT;
         ++i, j = (j + 1) % DUMPLOG_MSG_COUNT) {
        strp = &gs.saved_plines[j];
        if (*strp) {
            /* skip HP tracking messages - they clutter the dumplog
               and break message grouping */
            if (is_hp_tracking_msg(*strp))
                continue;

            if (prev_msg && !strcmp(prev_msg, *strp)) {
                /* same as previous message - increment count */
                count++;
            } else {
                /* different message - output previous if any */
                if (prev_msg) {
                    if (count > 1)
                        Snprintf(buf, sizeof buf, " %s (%dx)",
                                 prev_msg, count);
                    else
                        Snprintf(buf, sizeof buf, " %s", prev_msg);
                    putstr(0, 0, buf);
                }
                prev_msg = *strp;
                count = 1;
            }
        }
    }

    /* output final accumulated message */
    if (prev_msg) {
        if (count > 1)
            Snprintf(buf, sizeof buf, " %s (%dx)", prev_msg, count);
        else
            Snprintf(buf, sizeof buf, " %s", prev_msg);
        putstr(0, 0, buf);
    }

#ifdef FREE_ALL_MEMORY
    /* free all saved messages */
    for (i = 0; i < DUMPLOG_MSG_COUNT; i++) {
        if (gs.saved_plines[i])
            free(gs.saved_plines[i]), gs.saved_plines[i] = 0;
    }
#endif
}
#endif  /* DUMPLOG */

/*ARGSUSED*/
staticfn void
dump_everything(
    int how,     /* ASCENDED, ESCAPED, QUIT, etc */
    time_t when) /* date+time at end of game */
{
#if defined(DUMPLOG) || defined(DUMPHTML)
    char pbuf[BUFSZ], datetimebuf[24]; /* [24]: room for 64-bit bogus value */

    dump_redirect(TRUE);
    if (!iflags.in_dumplog)
        return;

    init_symbols(); /* revert to default symbol set */
    if (Is_rogue_level(&u.uz))
        assign_graphics(ROGUESET); /* that level has one of its own */

    /* one line version ID, which includes build date+time;
       it's conceivable that the game started with a different
       build date+time or even with an older nethack version,
       but we only have access to the one it finished under */
    putstr(0, ATR_SUBHEAD, getversionstring(pbuf, sizeof pbuf));
    putstr(NHW_DUMPTXT, 0, "");

    /* game start and end date+time to disambiguate version date+time */
    Strcpy(datetimebuf, yyyymmddhhmmss(ubirthday));
    Sprintf(pbuf, "Game began %4.4s-%2.2s-%2.2s %2.2s:%2.2s:%2.2s",
            &datetimebuf[0], &datetimebuf[4], &datetimebuf[6],
            &datetimebuf[8], &datetimebuf[10], &datetimebuf[12]);
    Strcpy(datetimebuf, yyyymmddhhmmss(when));
    Sprintf(eos(pbuf), ", ended %4.4s-%2.2s-%2.2s %2.2s:%2.2s:%2.2s.",
            &datetimebuf[0], &datetimebuf[4], &datetimebuf[6],
            &datetimebuf[8], &datetimebuf[10], &datetimebuf[12]);
    putstr(0, ATR_SUBHEAD, pbuf);
    putstr(NHW_DUMPTXT, 0, "");

    /* character name and basic role info */
    Sprintf(pbuf, "%s, %s %s %s %s",
            svp.plname,
            aligns[u.ualign.type == A_NONE ? 3 : 1 - u.ualign.type].adj,
            genders[flags.female].adj, gu.urace.adj,
            (flags.female && gu.urole.name.f) ? gu.urole.name.f
                                             : gu.urole.name.m);
    putstr(0, ATR_SUBHEAD, pbuf);
    putstr(NHW_DUMPTXT, 0, "");
#ifdef DUMPHTML
    dump_start_screendump();
#endif

    /* info about current game state */
    dump_map();
    /* NHW_MAP -> ASCII dump only */
    putstr(NHW_DUMPTXT, 0, do_statusline1());
    putstr(NHW_DUMPTXT, 0, do_statusline2());
#ifdef DUMPHTML
    /* the next two lines are for the HTML status */
    status_initialize(TRUE);
    bot();

    dump_end_screendump();
#endif
    putstr(NHW_DUMPTXT, 0, "");

    putstr(0, ATR_HEADING, "Time information:");
    Sprintf(pbuf, " Play time: %s", iso8601_duration(urealtime.realtime));
    putstr(0, 0, pbuf);
    Sprintf(pbuf, " Wallclock time: %s",
            iso8601_duration(timet_delta(when, ubirthday)));
    putstr(0, 0, pbuf);
    putstr(NHW_DUMPTXT, 0, "");

    dump_plines();
    putstr(0, 0, "");
    putstr(0, ATR_HEADING, "Inventory:");
    dump_prop_on();
    (void) display_inventory((char *) 0, TRUE);
    container_contents(gi.invent, TRUE, TRUE, FALSE);
    dump_prop_off();
    enlightenment((BASICENLIGHTENMENT | MAGICENLIGHTENMENT),
                  (how >= PANICKED) ? ENL_GAMEOVERALIVE : ENL_GAMEOVERDEAD);
    putstr(NHW_DUMPTXT, 0, "");

    /* overview of the game up to this point */
    show_gamelog((how >= PANICKED) ? ENL_GAMEOVERALIVE : ENL_GAMEOVERDEAD);
    putstr(0, 0, "");
    show_spells(); /* ends with a blank line */
    show_skills(); /* ends with a blank line */
    show_conduct((how >= PANICKED) ? 1 : 2);
    putstr(NHW_DUMPTXT, 0, "");
    show_overview((how >= PANICKED) ? 1 : 2, how);
    putstr(NHW_DUMPTXT, 0, "");
    list_vanquished('d', FALSE); /* 'd' => 'y' */
    putstr(NHW_DUMPTXT, 0, "");
    list_genocided('d', FALSE); /* 'd' => 'y' */
    putstr(NHW_DUMPTXT, 0, "");
    dump_redirect(FALSE);
#else
    nhUse(how);
    nhUse(when);
#endif
}

staticfn void
disclose(int how, boolean taken)
{
    char c = '\0', defquery;
    char qbuf[QBUFSZ];
    boolean ask = FALSE;

    if (gi.invent && !done_stopprint) {
        if (taken)
            Sprintf(qbuf, "Do you want to see what you had when you %s?",
                    (how == QUIT) ? "quit" : "died");
        else
            Strcpy(qbuf, "Do you want your possessions identified?");

        ask = should_query_disclose_option('i', &defquery);
        c = ask ? yn_function(qbuf, ynqchars, defquery, TRUE) : defquery;
        if (c == 'y') {
            /* caller has already ID'd everything; we pass 'want_reply=True'
               to force display_pickinv() to avoid using WIN_INVENT */
            iflags.force_invmenu = FALSE;
            dump_prop_on();
            (void) display_inventory((char *) 0, TRUE);
            container_contents(gi.invent, TRUE, TRUE, FALSE);
            dump_prop_off();
        }
        if (c == 'q')
            done_stopprint++;
    }

    if (!done_stopprint) {
        ask = should_query_disclose_option('a', &defquery);
        c = ask ? yn_function("Do you want to see your attributes?", ynqchars,
                              defquery, TRUE)
                : defquery;
        if (c == 'y')
            enlightenment((BASICENLIGHTENMENT | MAGICENLIGHTENMENT),
                          (how >= PANICKED) ? ENL_GAMEOVERALIVE
                                            : ENL_GAMEOVERDEAD);
        if (c == 'q')
            done_stopprint++;
    }

    if (!done_stopprint) {
        ask = should_query_disclose_option('v', &defquery);
        list_vanquished(defquery, ask);
    }

    if (!done_stopprint) {
        ask = should_query_disclose_option('g', &defquery);
        list_genocided(defquery, ask);
    }

    if (!done_stopprint) {
        if (should_query_disclose_option('c', &defquery)) {
            int acnt = count_achievements();

            Sprintf(qbuf, "Do you want to see your conduct%s?",
                    /* this was distinguishing between one achievement and
                       multiple achievements, but "conduct and achievement"
                       looked strange if multiple conducts got shown (which
                       is usual for an early game death); we could switch
                       to plural vs singular for conducts but the less
                       specific "conduct and achievements" is sufficient */
                    (acnt > 0) ? " and achievements" : "");
            c = yn_function(qbuf, ynqchars, defquery, TRUE);
        } else {
            c = defquery;
        }
        if (c == 'y')
            show_conduct((how >= PANICKED) ? 1 : 2);
        if (c == 'q')
            done_stopprint++;
    }

    if (!done_stopprint) {
        ask = should_query_disclose_option('o', &defquery);
        c = ask ? yn_function("Do you want to see the dungeon overview?",
                              ynqchars, defquery, TRUE)
                : defquery;
        if (c == 'y')
            show_overview((how >= PANICKED) ? 1 : 2, how);
        if (c == 'q')
            done_stopprint++;
    }
}

/* try to get the player back in a viable state after being killed */
staticfn void
savelife(int how)
{
    int uhpmin, mhpmin;
    /* 70 at Con 3, 10 more for every two points up to 160 at Con 20,
       then 20 more for every two points up to 200 at Con 24 */
    int conhalf = ACURR(A_CON) / 2,
        givehp = (conhalf <= 10) ? 60 + 10 * conhalf
                                 : 20 * (conhalf - 2);

    /* the hero lives on; the killer must not loot a later, unrelated
       death's bones pile through a stale pointer */
    gu.ukiller = (struct monst *) 0;

    /* life-drain/level-loss to experience level 0 kills without actually
       reducing ulevel below 1, but include this for bulletproofing */
    if (u.ulevel < 1) {
        u.ulevel = 1;
        adjabil(0, 1); /* since level-draining would have lost them */
    }
    uhpmin = minuhpmax(10);
    if (u.uhpmax < uhpmin)
        setuhpmax(uhpmin, TRUE);
    /* a draugr's innate revival restores the whole body */
    u.uhp = min(u.uhpmax, HLifesaved ? u.uhpmax : givehp);
    if (Upolyd) { /* Unchanging, or death which bypasses losing hit points */
        /* a form whose maximum was drained away would come back with no
           hit points and die again at its next hurt */
        mhpmin = max(2 * (int) gy.youmonst.data->mlevel, 10);
        if (u.mhmax < mhpmin)
            setuhpmax(mhpmin, FALSE); /* acts as setmhmax() when Upolyd */
        u.mh = min(u.mhmax, givehp);
    }
    if (u.uhunger < 500 || how == CHOKING) {
        init_uhunger();
    }
    /* cure impending doom of sickness hero won't have time to fix
       [shouldn't this also be applied to other fatal timeouts?] */
    if ((Sick & TIMEOUT) == 1L) {
        make_sick(0L, (char *) 0, FALSE, SICK_ALL);
    }
    /* a piece of armor coming off stays on: savelife() overrides multi
       and nomovemsg below, but its afternmv would survive and fire
       with a potentially-NULL armor slot when multi reaches zero; a
       piece going on is worn already, so its afternmv is left to give
       it its effects when the hero can move again, and so is any other
       (a prayer is still answered, a theft still finished) */
    if (!don_in_progress())
        cancel_don();
    gn.nomovemsg = (Race_if(PM_DRAUGR) || Race_if(PM_VAMPIRE))
                       ? "You survived that attempt to destroy you."
                       : "You survived that attempt on your life.";
    svc.context.move = 0;

    gm.multi = -1; /* can't move again during the current turn */
    /* in case being life-saved is immediately followed by being killed
       again (perhaps due to zap rebound); this text will be appended to
          "killed by <something>, while "
       in high scores entry, if any, and in logfile (but not on tombstone) */
    gm.multi_reason = Role_if(PM_TOURIST)
                          ? "being toyed with by Fate"
                          : Race_if(PM_DRAUGR)
                              ? "running out of chances to revive"
                              : "attempting to cheat Death";

    /* any lift the lava held down is told after the life saving */
    if (u.utrap && u.utraptype == TT_LAVA)
        reset_utrap_deferred();
    disp.botl = TRUE;
    u.ugrave_arise = NON_PM;
    HUnchanging = 0L;
    curs_on_u();
    if (!svc.context.mon_moving)
        endmultishot(FALSE);
    if (u.uswallow) {
        /* might drop hero onto a trap that kills her all over again */
        expels(u.ustuck, u.ustuck->data, TRUE);
    } else if (u.ustuck) {
        if (Upolyd && sticks(gy.youmonst.data))
            You("release %s.", mon_nam(u.ustuck));
        else
            pline("%s releases you.", Monnam(u.ustuck));
        unstuck(u.ustuck);
    }
}

/*
 * Get valuables from the given list.  Revised code: the list always remains
 * intact.
 */
staticfn void
get_valuables(struct obj *list) /* inventory or container contents */
{
    struct obj *obj;
    int i;

    /* find amulets and gems, ignoring all artifacts */
    for (obj = list; obj; obj = obj->nobj)
        if (Has_contents(obj)) {
            get_valuables(obj->cobj);
        } else if (obj->oartifact) {
            continue;
        } else if (obj->oclass == AMULET_CLASS) {
            if (Role_if(PM_INFIDEL) && obj->otyp == AMULET_OF_YENDOR)
                continue; /* starting inventory */
            /* one slot per type and material, so that a gold amulet is
               scored and listed apart from a plain one */
            i = (obj->otyp - FIRST_AMULET) * NUM_MATERIAL_TYPES
                + obj->material;
            if (!ga.amulets[i].count) {
                ga.amulets[i].count = obj->quan;
                ga.amulets[i].typ = obj->otyp;
                ga.amulets[i].mat = obj->material;
            } else
                ga.amulets[i].count += obj->quan; /* always adds one */
        } else if (obj->oclass == GEM_CLASS && obj->otyp <= LAST_GLASS_GEM) {
            /* last+1: combine all glass gems into one slot */
            i = min(obj->otyp, LAST_REAL_GEM + 1) - FIRST_REAL_GEM;
            if (!gg.gems[i].count) {
                gg.gems[i].count = obj->quan;
                gg.gems[i].typ = obj->otyp;
                gg.gems[i].mat = obj->material;
            } else
                gg.gems[i].count += obj->quan;
        }
    return;
}

/*
 *  Sort collected valuables, most frequent to least.  We could just
 *  as easily use qsort, but we don't care about efficiency here.
 */
staticfn void
sort_valuables(
    struct valuable_data list[],
    int size) /* a few hundred at most */
{
    int i, j;
    struct valuable_data ltmp;

    /* move greater quantities to the front of the list */
    for (i = 1; i < size; i++) {
        if (list[i].count == 0)
            continue;   /* empty slot */
        ltmp = list[i]; /* structure copy */
        for (j = i; j > 0; --j) {
            if (list[j - 1].count >= ltmp.count)
                break;
            list[j] = list[j - 1];
        }
        list[j] = ltmp;
    }
    return;
}

#if 0
/*
 * odds_and_ends() was used for 3.6.0 and 3.6.1.
 * Schroedinger's Cat is handled differently as of 3.6.2.
 */
staticfn boolean odds_and_ends(struct obj *, int);

#define CAT_CHECK 2

staticfn boolean
odds_and_ends(struct obj *list, int what)
{
    struct obj *otmp;

    for (otmp = list; otmp; otmp = otmp->nobj) {
        switch (what) {
        case CAT_CHECK: /* Schroedinger's Cat */
            /* Ascending is deterministic */
            if (SchroedingersBox(otmp))
                return rn2(2);
            break;
        }
        if (Has_contents(otmp))
            return odds_and_ends(otmp->cobj, what);
    }
    return FALSE;
}
#endif

/* a carried bag of holding blowing up when the game ends is gone, but
   what it still held lands at the hero's feet, bypassing pickup and
   flooreffects(), and is never sold: unpaid goods go back to stock, the
   hero's own things stay the hero's; one on the floor is emptied where
   it lies when bones are made */
staticfn void
spill_blasting_bag(struct obj *bag)
{
    struct obj *otmp;
    struct monst *shkp;

    if (!bag || (bag->where != OBJ_INVENT && bag->where != OBJ_FREE))
        return;
    shkp = costly_spot(u.ux, u.uy)
               ? shop_keeper(*in_rooms(u.ux, u.uy, SHOPBASE)) : 0;
    if (shkp && !inhishop(shkp))
        shkp = 0;
    while ((otmp = bag->cobj) != 0) {
        obj_extract_self(otmp);
        if (u.uswallow) {
            if (otmp->unpaid)
                (void) stolen_unpaid_value(otmp, u.ux, u.uy, TRUE, TRUE);
            /* mpickobj() finds the shop of any unpaid contents here */
            otmp->ox = u.ux, otmp->oy = u.uy;
            (void) mpickobj(u.ustuck, otmp);
            continue;
        }
        place_object(otmp, u.ux, u.uy);
        if (shkp) {
            if (otmp->unpaid)
                subfrombill(otmp, shkp);
            else
                boh_hero_goods(otmp);
        }
    }
}

/* deal with some objects which may be in an abnormal state at end of game */
void
done_object_cleanup(void)
{
    int ox, oy;

    spill_blasting_bag(gb.blasting_bag);
    /* a carried bag of holding waiting for its trigger's blast to end is
       in use too, so inven_inuse() below would use it up whole */
    spill_blasting_bag(gb.bag_to_blast);
    gb.blasting_bag = gb.bag_to_blast = (struct obj *) 0;

    /* might have been killed while using a disposable item, so make sure
       it's gone prior to inventory disclosure and creation of bones */
    inven_inuse(TRUE);
    /*
     * Hero can die when throwing an object (by hitting an adjacent
     * gas spore, for instance, or being hit by mis-returning Mjollnir),
     * or while in transit (from falling down stairs).  If that happens,
     * some object(s) might be in limbo rather than on the map or in
     * any inventory.  Saving bones with an active light source in limbo
     * would trigger an 'object not local' panic.
     *
     * We used to use dealloc_obj() on gt.thrownobj and gk.kickedobj but
     * that keeps them out of bones and could leave uball in a confused
     * state (gone but still attached).  Place them on the map but
     * bypass flooreffects().  That could lead to minor anomalies in
     * bones, like undamaged paper at water or lava locations or piles
     * not being knocked down holes, but it seems better to get this
     * game over with than risk being tangled up in more and more details.
     */
    ox = u.ux + u.dx, oy = u.uy + u.dy;
    if (!isok(ox, oy) || !accessible(ox, oy))
        ox = u.ux, oy = u.uy;
    /* put thrown or kicked object on map (for bones); location might
       be incorrect (perhaps killed by divine lightning when throwing at
       a temple priest?) but this should be better than just vanishing
       (fragile stuff should be taken care of before getting here) */
    if (gt.thrownobj && gt.thrownobj->where == OBJ_FREE) {
        /* a giant's boulder doesn't stay on top of water or lava */
        if (place_heros_item(gt.thrownobj, ox, oy))
            stackobj(gt.thrownobj);
        gt.thrownobj = 0;
    }
    if (gk.kickedobj && gk.kickedobj->where == OBJ_FREE) {
        /* nor does one that was pushed by telekinesis */
        if (place_heros_item(gk.kickedobj, ox, oy))
            stackobj(gk.kickedobj);
        gk.kickedobj = 0;
    }
    /* if Punished hero dies during level change or dies or quits while
       swallowed, uball and uchain will be in limbo; put them on floor
       so bones will have them and object list cleanup finds them */
    if (uchain && uchain->where == OBJ_FREE) {
        /* the ball can be on the floor when only the chain has been lifted
           so far, or when it was the thrown object put down above; both
           have to be loose, or placing them panics again and there would
           be no panic save */
        if (uball && uball->where == OBJ_FLOOR)
            obj_extract_self(uball);
        /* placebc(); */
        lift_covet_and_placebc(override_restriction);
    }
    /* persistent inventory window now obsolete since disclosure uses
       a normal popup one; avoids "Bad fruit #n" when saving bones */
    if (iflags.perm_invent) {
        iflags.perm_invent = FALSE;
        perm_invent_toggled(TRUE); /* make interface notice the change */
    }
    return;
}

/* called twice; first to calculate total, then to list relevant items */
staticfn void
artifact_score(
    struct obj *list,
    boolean counting, /* true => add up points; false => display them */
    winid endwin)
{
    char pbuf[BUFSZ];
    struct obj *otmp;
    long value, points;

    for (otmp = list; otmp; otmp = otmp->nobj) {
        if (otmp->oartifact || otmp->otyp == BELL_OF_OPENING
            || otmp->otyp == SPE_BOOK_OF_THE_DEAD
            || otmp->otyp == CANDELABRUM_OF_INVOCATION) {
            value = arti_cost(otmp); /* zorkmid value */
            points = value * 5 / 2;  /* score value */
            if (counting) {
                u.urexp = nowrap_add(u.urexp, points);
            } else {
                discover_object(otmp->otyp, TRUE, TRUE, FALSE);
                /* not observe_object; dead characters don't observe */
                otmp->known = otmp->dknown = otmp->bknown = otmp->rknown = 1;
                /* assumes artifacts don't have quan > 1 */
                Sprintf(pbuf, "%s%s (worth %ld %s and %ld points)",
                        the_unique_obj(otmp) ? "The " : "",
                        otmp->oartifact ? artiname(otmp->oartifact)
                                        : OBJ_NAME(objects[otmp->otyp]),
                        value, currency(value), points);
                putstr(endwin, 0, pbuf);
            }
        }
        if (Has_contents(otmp))
            artifact_score(otmp->cobj, counting, endwin);
    }
}

/* when dying while running the debug fuzzer, [almost] always keep going;
   True: forced survival; False: doomed unless wearing life-save amulet */
staticfn boolean
fuzzer_savelife(int how)
{
    /*
     * Some debugging code pulled out of done() to unclutter it.
     * 'done_seq' is maintained in done().
     */
    if (!program_state.panicking && how != PANICKED && how != TRICKED) {
        savelife(how);

        /* periodically restore characteristics plus lost experience
           levels or cure lycanthropy or both; those conditions make the
           hero vulnerable to repeat deaths (often by becoming surrounded
           while being too encumbered to do anything) */
        if (!rn2((gd.done_seq > gh.hero_seq + 2L) ? 2 : 10)) {
            struct obj *potion;
            int propidx, proptim, remedies = 0;

            /* get rid of temporary potion with obfree() rather than useup()
               because it doesn't get entered into inventory */
            if (ismnum(u.ulycn) && !rn2(3)) {
                potion = mksobj(POT_WATER, TRUE, FALSE);
                bless(potion);
                (void) peffects(potion);
                obfree(potion, (struct obj *) 0);
                ++remedies;
            }
            if (!remedies || rn2(3)) {
                potion = mksobj(POT_RESTORE_ABILITY, TRUE, FALSE);
                bless(potion);
                (void) peffects(potion);
                obfree(potion, (struct obj *) 0);
                ++remedies;
            }
            if (!rn2(3 + 3 * remedies)) {
                /* confer temporary resistances for first 8 properties:
                   fire, cold, sleep, disint, shock, poison, acid, stone */
                for (propidx = 1; propidx <= 8; ++propidx) {
                    if (!u.uprops[propidx].intrinsic
                        && !u.uprops[propidx].extrinsic
                        && (proptim = rn2(3)) > 0) /* 0..2 */
                        set_itimeout(&u.uprops[propidx].intrinsic,
                                     (long) (2 * proptim + 1)); /* 3 or 5 */
                }
                ++remedies;
            }
            if (!rn2(5 + 5 * remedies)) {
                ; /* might confer temporary Antimagic (magic resistance)
                   * or even Invulnerable */
            }
        }
        /* clear stale cause of death info after life-saving */
        svk.killer.name[0] = '\0';
        svk.killer.format = 0;

        /*
         * Guard against getting stuck in a loop if we die in one of
         * the few ways where life-saving isn't effective (cited case
         * was burning in lava when the level was too full to allow
         * teleporting to safety).  Deal with it by recreating the level
         * if we're in wizmode (always the case for debug_fuzzer unless
         * player has used a debugger to fiddle with 'iflags' bits).
         */
        if (gd.done_seq++ > gh.hero_seq + 100L) {
            if (!wizard)
                return FALSE; /* can't deal with it */
            cmdq_add_ec(CQ_CANNED, wiz_makemap);
        }

        return TRUE;
    }
    return FALSE; /* panic or too many consecutive deaths */
}

/* Be careful not to call panic from here! */
void
done(int how)
{
    boolean survive = FALSE;

    if (how == TRICKED) {
        if (svk.killer.name[0]) {
            paniclog("trickery", svk.killer.name);
            svk.killer.name[0] = '\0';
        }
        if (wizard) {
            You("are a very tricky wizard, it seems.");
            svk.killer.format = KILLED_BY_AN; /* reset to 0 */
            return;
        }
    }
    if (program_state.panicking
#ifdef HANGUPHANDLING
        || program_state.done_hup
#endif
        || (how == QUIT && done_stopprint)) {
        /* skip status update if panicking or disconnected
           or answer of 'q' to "Really quit?" */
        disp.botl = disp.botlx = disp.time_botl = FALSE;
    } else {
        /* otherwise force full status update */
        disp.botlx = TRUE;
        bot();
    }

    /* hero_seq is (moves<<3 + n) where n is number of moves made
       by the hero on the current turn (since the 'moves' variable
       actually counts turns); its details shouldn't matter here;
       used by fuzzer_savelife() and for hangup below */
    if (gd.done_seq < gh.hero_seq)
        gd.done_seq = gh.hero_seq;

    if (iflags.debug_fuzzer) {
        if (fuzzer_savelife(how))
            return;
    }

    if (how == ASCENDED || (!svk.killer.name[0] && how == GENOCIDED))
        svk.killer.format = NO_KILLER_PREFIX;
    /* Avoid killed by "a" burning or "a" starvation */
    if (!svk.killer.name[0] && (how == STARVING || how == BURNING))
        svk.killer.format = KILLED_BY;
    if (!svk.killer.name[0] || how >= PANICKED)
        Strcpy(svk.killer.name, deaths[how]);

    if (how < PANICKED) {
        u.umortality++;
        /* in case caller hasn't already done this */
        if (u.uhp != 0 || (Upolyd && u.mh != 0)) {
            /* force HP to zero in case it is still positive (some
               deaths aren't triggered by loss of hit points), or
               negative (-1 is used as a flag in some circumstances
               which don't apply when actually dying due to HP loss) */
            u.uhp = u.mh = 0;
            disp.botl = TRUE;
        }
    }
    if (HLifesaved && !ELifesaved && (how <= GENOCIDED)) { /* Draugr */
        char killbuf[BUFSZ];

        pline("But wait... Suddenly, you start to revive!");
        /* reviving takes a toll */
        (void) adjattrib(A_STR, -1, TRUE);
        (void) adjattrib(A_CON, -1, TRUE);
        /* savelife() can expel the hero into another death, which clears
           the killer */
        formatkiller(killbuf, BUFSZ, how, FALSE);
        savelife(how);
        if (how == GENOCIDED) {
            u.uhp = 0;
            disp.botl = TRUE;
            pline("Unfortunately you are still genocided...");
        } else if (how == DECAPITATED) {
            /* can't revive if you've lost your head */
            u.uhp = 0;
            disp.botl = TRUE;
            pline("Unfortunately you've lost your %s...",
                  body_part(HEAD));
        } else if (how == INCINERATED || how == DISINTEGRATED) {
            /* nothing to revive */
            u.uhp = 0;
            disp.botl = TRUE;
            pline("Unfortunately there's nothing left to revive...");
        } else if (how == STONING) { /* stoning */
            u.uhp = 0;
            disp.botl = TRUE;
            pline("Unfortunately you've turned to stone...");
        } else if (u.umortality > DRAUGR_REVIVE) {
            /* ran out of revival chances */
            u.uhp = 0;
            disp.botl = TRUE;
            pline(
             "Unfortunately you weren't strong enough to revive fully...");
        } else {
            livelog_printf(LL_LIFESAVE, "averted death (%s)", killbuf);
            survive = TRUE;
        }
    }
    if (ELifesaved && (how <= GENOCIDED)) {
        pline("But wait...");
        /* assumes that only one type of item confers LifeSaved property */
        makeknown(AMULET_OF_LIFE_SAVING);
        Your("medallion %s!", !Blind ? "begins to glow" : "feels warm");
        if ((uamul && uamul->cursed)
            || nonliving(gy.youmonst.data) || racial_zombie(&gy.youmonst)
            || racial_vampire(&gy.youmonst)) {
            /* the unliving have no life to save */
            Your("medallion %s!", !Blind ? "glows white-hot"
                                         : "sears your neck");
            if (!Deaf)
                You("hear manic laughter in the distance...");
            Your("medallion turns to ash!");
            u.uhp = 0;
            disp.botl = TRUE;
            if (uamul && uamul->cursed)
                pline("It appears your luck has run out...");
            else
                pline("It appears you have no life to save...");
            if (uamul)
                useup(uamul);
        } else {
            char killbuf[BUFSZ];

            if (how == CHOKING)
                You("vomit ...");
            You_feel("much better!");
            pline_The("medallion crumbles to dust!");
            if (uamul)
                useup(uamul);

            (void) adjattrib(A_CON, -1, TRUE);
            formatkiller(killbuf, BUFSZ, how, FALSE); /* as above */
            savelife(how);
            if (how == GENOCIDED) {
                u.uhp = 0;
                disp.botl = TRUE;
                pline("Unfortunately you are still genocided...");
            } else {
                livelog_printf(LL_LIFESAVE, "averted death (%s)", killbuf);
                survive = TRUE;
            }
        }
    }
    /* maybe give the player a second chance if they were killed by the
     * appropriate monster */
    if (!survive && sentient_arise(how)) {
        /* sentient_arise transformed the hero into their graverise form
           without running savelife()'s cleanup; clear killer state so a
           subsequent death isn't mis-attributed, and release the hero
           from any swallower since the old body is gone */
        svk.killer.name[0] = '\0';
        svk.killer.format = KILLED_BY_AN; /* reset to 0 */
        gu.ukiller = (struct monst *) 0;
        if (u.uswallow)
            expels(u.ustuck, u.ustuck->data, TRUE);
        /* the new form's armor layout may differ: a piece coming off
           stays on; one still going on (it fits the new form) gets its
           effects when the hero can move again. A sleep or a paralysis
           dies with the old body, but as after savelife() it lasts until
           the next turn, so that a prayer or a theft under way gets its
           end */
        if (!don_in_progress())
            cancel_don();
        if (gm.multi < -1)
            gm.multi = -1;
        return;
    }

    /* explore and wizard modes offer player the option to keep playing */
    if (!survive && (wizard || discover) && how <= GENOCIDED
#ifdef HANGUPHANDLING
        /* if hangup has occurred, the only possible answer to a paranoid
           query is 'no'; we want 'no' as the default for "Die?" but can't
           accept it more than once if there's no user supplying it */
        && !(program_state.done_hup && gd.done_seq++ == gh.hero_seq)
#endif
        && !paranoid_query(ParanoidDie,
                           (Race_if(PM_DRAUGR) || Race_if(PM_VAMPIRE))
                               ? "Destroyed?" : "Die?")) {
        pline("OK, so you %s.",
              (how == CHOKING) ? "don't choke"
              : (how == DECAPITATED) ? "don't lose your head"
                : (how == STONING) ? "don't turn to stone"
                  : (Race_if(PM_DRAUGR) || Race_if(PM_VAMPIRE))
                    ? "aren't destroyed" : "don't die");
        iflags.last_msg = PLNMSG_OK_DONT_DIE;
        savelife(how); /* also clears gu.ukiller */
        survive = TRUE;
    }

    if (survive) {
        svk.killer.name[0] = '\0';
        svk.killer.format = KILLED_BY_AN; /* reset to 0 */
        return;
    }
    really_done(how);
    /*NOTREACHED*/
}

/* separated from done() in order to specify the __noreturn__ attribute */
staticfn void
really_done(int how)
{
    boolean taken;
    char pbuf[BUFSZ];
    winid endwin = WIN_ERR;
    boolean bones_ok, have_windows = iflags.window_inited, startscummed;
    struct obj *corpse = (struct obj *) 0;
    time_t endtime;
    long umoney;
    long tmp;

    /* bounded append to the killer name; a suffix that does not fit
       is left off whole instead of being cut short */
#define KILLER_APPEND(s) \
    do {                                                            \
        if (strlen(svk.killer.name) + sizeof (s)                    \
            <= sizeof svk.killer.name)                              \
            Strcat(svk.killer.name, (s));                           \
    } while (0)

    /*
     *  The game is now over...
     */
    program_state.gameover = 1;
    /* in case of a subsequent panic(), there's no point trying to save */
    program_state.something_worth_saving = 0;
#ifdef HANGUPHANDLING
    if (program_state.done_hup)
        done_stopprint++;
#endif
    /* render vision subsystem inoperative */
    iflags.vision_inited = FALSE;

    /* a death during a forced cast at Expert (the Fire Brand / Frost
       Brand invokes, #wizcast) leaves the bracket in place; put the
       school back before disclosure and the dumplog list skills */
    end_expert_cast();

    /* maybe use up active invent item(s), place thrown/kicked missile,
       deal with ball and chain possibly being temporarily off the map */
    if (!program_state.panicking)
        done_object_cleanup();
    /* in case we're panicking; normally cleared by done_object_cleanup() */
    iflags.perm_invent = FALSE;

    /* remember time of death here instead of having bones, rip, and
       topten figure it out separately and possibly getting different
       time or even day if player is slow responding to --More-- */
    urealtime.finish_time = endtime = getnow();
    urealtime.realtime += timet_delta(endtime, urealtime.start_timing);
    /* collect these for end of game disclosure (not used during play) */
    iflags.at_night = night();
    iflags.at_midnight = midnight();

    /* final achievement tracking; only show blind and nudist if some
       tangible progress has been made; always show ascension last */
    if (u.uachieved[0] || !flags.beginner) {
        if (u.uroleplay.blind)
            record_achievement(ACH_BLND); /* blind the whole game */
        if (u.uroleplay.nudist)
            record_achievement(ACH_NUDE); /* never wore armor */
    }
    if (how == ASCENDED)
        record_achievement(ACH_UWIN);

    /* Don't produce a dumplog for scummed games */
    startscummed = ((how == QUIT || how == ESCAPED) && svm.moves <= 100L);

    if (!startscummed)
        dump_open_log(endtime);
    /* Sometimes you die on the first move.  Life's not fair.
     * On those rare occasions you get hosed immediately, go out
     * smiling... :-)  -3.
     */
    if (svm.moves <= 1 && how < PANICKED && !done_stopprint)
        pline("Do not pass Go.  Do not collect 200 %s.", currency(200L));

    if (have_windows)
        wait_synch(); /* flush screen output */
#ifndef NO_SIGNAL
    (void) signal(SIGINT, (SIG_RET_TYPE) done_intr);
#if defined(UNIX) || defined(VMS) || defined(__EMX__)
#ifndef VMSVSI
    (void) signal(SIGQUIT, (SIG_RET_TYPE) done_intr);
#endif
    sethanguphandler(done_hangup);
#endif
#endif /* NO_SIGNAL */

    bones_ok = (how < GENOCIDED) && can_make_bones();

    if (bones_ok && launch_in_progress())
        force_launch_placement();

    /* maintain ugrave_arise even for !bones_ok */
    if (how == PANICKED)
        u.ugrave_arise = (NON_PM - 3); /* no corpse, no grave */
    else if (how == BURNING || how == DISSOLVED || how == INCINERATED
             || how == DISINTEGRATED)
        u.ugrave_arise = (NON_PM - 2); /* leave no corpse: nothing is left */
    else if (how == STONING)
        u.ugrave_arise = LEAVESTATUE; /* statue instead of corpse */
    /* a death that left nothing (incinerated or dissolved through an
       ordinary DIED) already chose no corpse; no zombie rises from it */
    else if ((u.usick_type & SICK_ZOMBIE)
             && u.ugrave_arise != (NON_PM - 2))
        u.ugrave_arise = gu.urace.zombienum;
    else if (how == TURNED_SLIME
             /* it's possible to turn into slime even though green slimes
                have been genocided:  genocide could occur after hero is
                already infected or hero could eat a glob of one created
                before genocide; don't try to arise as one if they're gone */
             && !(svm.mvitals[PM_GREEN_SLIME].mvflags & G_GENOD))
        u.ugrave_arise = PM_GREEN_SLIME;

    if (how == QUIT) {
        svk.killer.format = NO_KILLER_PREFIX;
        if (u.uhp < 1) {
            how = DIED;
            u.umortality++; /* skipped above when how==QUIT */
            Strcpy(svk.killer.name, "quit while already on Charon's boat");
        }
    }
    if (how == ESCAPED || how == PANICKED)
        svk.killer.format = NO_KILLER_PREFIX;

    fixup_death(how); /* actually, fixup gm.multi_reason */

    if (how != PANICKED) {
        boolean silently = done_stopprint ? TRUE : FALSE;

        /* these affect score and/or bones, but avoid them during panic */
        taken = paybill((how == ESCAPED) ? -1 : (how != QUIT), silently);
        paygd(silently);
        clearpriests();
    } else
        taken = FALSE; /* lint; assert( !bones_ok ); */

    clearlocks();

    if (have_windows)
        display_nhwindow(WIN_MESSAGE, FALSE);

    if (how != PANICKED) {
        struct obj *obj, *nextobj;

        /*
         * This is needed for both inventory disclosure and dumplog.
         * Both are optional, so do it once here instead of duplicating
         * it in both of those places.
         */
        for (obj = gi.invent; obj; obj = nextobj) {
            nextobj = obj->nobj;
            discover_object(obj->otyp, TRUE, TRUE, FALSE);
            /* observe_object not necessary after discover_object */
            obj->known = obj->bknown = obj->dknown = obj->rknown = 1;
            set_cknown_lknown(obj); /* set flags when applicable */
            /* we resolve Schroedinger's cat now in case of both
               disclosure and dumplog, where the 50:50 chance for
               live cat has to be the same both times */
            if (SchroedingersBox(obj)) {
                if (!Schroedingers_cat) {
                    /* tell observe_quantum_cat() not to create a cat; if it
                       chooses live cat in this situation, it will leave the
                       SchroedingersBox flag set (for container_contents()) */
                    observe_quantum_cat(obj, FALSE, FALSE);
                    if (SchroedingersBox(obj))
                        Schroedingers_cat = TRUE;
                } else
                    obj->spe = 0; /* ordinary box with cat corpse in it */
            }
        }

        if (strcmp(flags.end_disclose, "none"))
            disclose(how, taken);

        /* it would be better to do this after killer.name fixups but
           that comes too late; included in final dumplog but might be
           excluded by active livelog */
        formatkiller(pbuf, (unsigned) sizeof pbuf, how, TRUE);
        if (!*pbuf)
            Strcpy(pbuf, deaths[how]);
        livelog_printf(LL_DUMP, "%s", pbuf);

        if (!startscummed)
            dump_everything(how, endtime);
    }

    /* if pets will contribute to score, populate gm.mydogs list now
       (bones creation isn't a factor, but pline() messaging is; used to
       be done even sooner, but we need it to come after dump_everything()
       so that any accompanying pets are still on the map during dump) */
    if (how == ESCAPED || how == ASCENDED)
        keepdogs(TRUE);

    /* finish_paybill should be called after disclosure but before bones */
    if (bones_ok && taken)
        finish_paybill();

    /* grave creation should be after disclosure so it doesn't have
       this grave in the current level's features for #overview */
    if (bones_ok && u.ugrave_arise == NON_PM
        && !(svm.mvitals[u.umonnum].mvflags & G_NOCORPSE)) {
        int was_already_grave = IS_GRAVE(levl[u.ux][u.uy].typ);
        /* a hero in their own form whose race leaves no corpse (a
           crowned Infidel is a demon) leaves none either; the grave
           is dug all the same */
        boolean bodiless = (!Upolyd
                            && (mons[gu.urace.mnum].geno & G_NOCORPSE) != 0);

        if (!Withering && !bodiless) {
            /* withering suppresses the actual corpse from being created
               but still allows creation of a grave (and it doesn't
               matter whether or not withering was the actual cause of
               death; dying while withering is assumed to just wither
               the rest of the body without any vitality to stop it) */
            corpse = mk_named_object(CORPSE, &mons[u.umonnum], u.ux, u.uy,
                                     svp.plname);
            /* u.umonnum is the role when not polymorphed, and every
               role monster is human: the corpse of a hero in their own
               form has the sex and the race recorded with it */
            if (!Upolyd) {
                corpse->spe = flags.female ? CORPSTAT_FEMALE : CORPSTAT_MALE;
                corpse = record_player_race(corpse, u.umonnum,
                                            gu.urace.mnum,
                                            flags.female ? MM_FEMALE
                                                         : MM_MALE,
                                            svp.plname);
                /* with no record, a corpse of the race says more than
                   a human one of the role */
                if (!has_omonst(corpse))
                    set_corpsenm(corpse, gu.urace.mnum);
            }
        }
        Sprintf(pbuf, "%s, ", svp.plname);
        formatkiller(eos(pbuf), sizeof pbuf - Strlen(pbuf), how, TRUE);
        make_grave(u.ux, u.uy, pbuf);
        if (IS_GRAVE(levl[u.ux][u.uy].typ) && !was_already_grave)
            levl[u.ux][u.uy].emptygrave = 1; /* corpse isn't buried */
    }
    pbuf[0] = '\0'; /* clear grave text; also lint suppression */

    /* calculate score, before creating bones [container gold] */
    {
        int deepest = deepest_lev_reached(FALSE);

        umoney = money_cnt(gi.invent);
        tmp = u.umoney0;
        umoney += hidden_gold(TRUE); /* accumulate gold from containers */
        tmp = umoney - tmp;          /* net gain */

        if (tmp < 0L)
            tmp = 0L;
        if (how < PANICKED)
            tmp -= tmp / 10L;
        tmp += 50L * (long) (deepest - 1);
        if (deepest > 20)
            tmp += 1000L * (long) ((deepest > 30) ? 10 : deepest - 20);
        u.urexp = nowrap_add(u.urexp, tmp);

        /* ascension gives a score bonus iff offering to original deity */
        if (how == ASCENDED) {
            if (u.ualign.type == u.ualignbase[A_ORIGINAL]) {
                /* retaining original alignment: score *= 2;
                   converting, then using helm-of-OA to switch back:
                   *= 1.5 */
                tmp = (u.ualignbase[A_CURRENT] == u.ualignbase[A_ORIGINAL])
                          ? u.urexp
                          : (u.urexp / 2L);
                u.urexp = nowrap_add(u.urexp, tmp);
            } else {
                /* ascending under any other alignment goes on record */
                KILLER_APPEND(" (in dishonor)");
            }
        }
    }

    if (ismnum(u.ugrave_arise) && !done_stopprint) {
        /* give this feedback even if bones aren't going to be created,
           so that its presence or absence doesn't tip off the player to
           new bones or their lack; it might be a lie if makemon fails */
        Your("%s as %s...",
             (u.ugrave_arise != PM_GREEN_SLIME)
                 ? "body rises from the dead"
                 : "revenant persists",
             an(pmname(&mons[u.ugrave_arise], Ugender)));
        display_nhwindow(WIN_MESSAGE, FALSE);
    }

    if (bones_ok) {
        if (!wizard || paranoid_query(ParanoidBones, "Save bones?"))
            savebones(how, endtime, corpse);
        /* corpse may be invalid pointer now so
            ensure that it isn't used again */
        corpse = (struct obj *) 0;
    }

    /* update gold for the rip output, which can't use hidden_gold()
       (containers will be gone by then if bones just got saved...) */
    gd.done_money = umoney;

    /* clean up unneeded windows */
    if (have_windows) {
        wait_synch();
        free_pickinv_cache(); /* extra persistent window if perm_invent */
        if (WIN_INVEN != WIN_ERR) {
            destroy_nhwindow(WIN_INVEN),  WIN_INVEN = WIN_ERR;
            /* precaution in case any late update_inventory() calls occur */
            iflags.perm_invent = FALSE;
        }
        /* don't block for one more keypress here; everything that
           matters was acknowledged at the disclosure prompts */
        display_nhwindow(WIN_MESSAGE, FALSE);
        destroy_nhwindow(WIN_MAP),  WIN_MAP = WIN_ERR;
        if (WIN_STATUS != WIN_ERR)
            destroy_nhwindow(WIN_STATUS),  WIN_STATUS = WIN_ERR;
        destroy_nhwindow(WIN_MESSAGE),  WIN_MESSAGE = WIN_ERR;

        if (!done_stopprint || flags.tombstone)
            endwin = create_nhwindow(NHW_TEXT);

        if (how < GENOCIDED && flags.tombstone && endwin != WIN_ERR)
            outrip(endwin, how, endtime);
    } else
        done_stopprint = 1; /* just avoid any more output */

#if defined(DUMPLOG) || defined(DUMPHTML)
    /* 'how' reasons beyond genocide shouldn't show tombstone;
       for normal end of game, genocide doesn't either */
    if (how <= GENOCIDED) {
        dump_redirect(TRUE);
        if (iflags.in_dumplog)
            outrip(0, how, endtime);
        dump_redirect(FALSE);
    }
#endif
    if (u.uhave.amulet) {
        if (Role_if(PM_INFIDEL)
            && u.uevent.uimbued_idol) /* ascends with the Idol of Moloch */
            KILLER_APPEND(" (with the Idol)");
        /* lets not spam the xlogfile with a bunch of 'with the
           amulet' deaths */
        else if (!Role_if(PM_INFIDEL))
            KILLER_APPEND(" (with the Amulet)");
    } else if (how == ESCAPED) {
        if (Is_astralevel(&u.uz)) /* offered Amulet to wrong deity */
            KILLER_APPEND(" (in celestial disgrace)");
        else if (carrying(FAKE_AMULET_OF_YENDOR))
            KILLER_APPEND(" (with a fake Amulet)");
        /* don't bother counting to see whether it should be plural */
    }

    Sprintf(pbuf, "%s %s the %s...", Goodbye(), svp.plname,
            (how != ASCENDED)
                ? (const char *) ((flags.female && gu.urole.name.f)
                    ? gu.urole.name.f
                    : gu.urole.name.m)
                : Role_if(PM_INFIDEL) /* can only ascend via Moloch */
                    ? (const char *) ("Archfiend of Moloch")
                    : (const char *) (flags.female ? "Demigoddess"
                                                   : "Demigod"));

#if defined(DUMPLOG) || defined(DUMPHTML)
    dump_redirect(TRUE);
    if (iflags.in_dumplog)
        /* dump attributes don't work unless dump_redirect is on */
        putstr(endwin, ATR_SUBHEAD, pbuf);
    dump_redirect(FALSE);
#endif

    if (!done_stopprint)
        putstr(endwin, 0, pbuf);
    dump_forward_putstr(endwin, 0, "", done_stopprint);

    if (how == ESCAPED || how == ASCENDED) {
        struct monst *mtmp;
        struct obj *otmp;
        struct val_list *val;
        int i;

        for (val = gv.valuables; val->list; val++)
            for (i = 0; i < val->size; i++) {
                val->list[i].count = 0L;
            }
        get_valuables(gi.invent);

        /* add points for collected valuables */
        for (val = gv.valuables; val->list; val++)
            for (i = 0; i < val->size; i++)
                if (val->list[i].count != 0L) {
                    int typ = val->list[i].typ;

                    /* priced by what each one is made of */
                    tmp = material_cost(val->list[i].count
                                            * (long) objects[typ].oc_cost,
                                        typ, val->list[i].mat);
                    u.urexp = nowrap_add(u.urexp, tmp);
                }

        /* count the points for artifacts */
        artifact_score(gi.invent, TRUE, endwin);

        gv.viz_array[0][0] |= IN_SIGHT; /* need visibility for naming */
        mtmp = gm.mydogs;
        Strcpy(pbuf, "You");
        if (mtmp || Schroedingers_cat) {
            while (mtmp) {
                const char *nm = mon_nam(mtmp);

                /* long pet names add up: when the next one will not
                   fit, show the line so far and start another;
                   5 == strlen(" and ") */
                if (strlen(pbuf) + 5 + strlen(nm) + 1 >= sizeof pbuf) {
                    dump_forward_putstr(endwin, 0, pbuf, done_stopprint);
                    pbuf[0] = '\0';
                }
                Snprintf(eos(pbuf), sizeof pbuf - strlen(pbuf),
                         " and %s", nm);
                if (mtmp->mtame)
                    u.urexp = nowrap_add(u.urexp, mtmp->mhp);
                mtmp = mtmp->nmon;
            }
            /* [it might be more robust to create a housecat and add it to
               gm.mydogs; it doesn't have to be placed on the map for that] */
            if (Schroedingers_cat) {
                static const char scat[] = " and Schroedinger's cat";
                int mhp, m_lev = adj_lev(&mons[PM_HOUSECAT]);

                mhp = d(m_lev, 8);
                u.urexp = nowrap_add(u.urexp, mhp);
                if (strlen(pbuf) + sizeof scat >= sizeof pbuf) {
                    dump_forward_putstr(endwin, 0, pbuf, done_stopprint);
                    pbuf[0] = '\0';
                }
                Strcat(pbuf, scat);
            }
            dump_forward_putstr(endwin, 0, pbuf, done_stopprint);
            pbuf[0] = '\0';
        } else {
            Strcat(pbuf, " ");
        }
        Sprintf(eos(pbuf), "%s with %ld point%s,",
                (how == ASCENDED) ? "went to your reward"
                                  : "escaped from the dungeon",
                u.urexp, plur(u.urexp));
        dump_forward_putstr(endwin, 0, pbuf, done_stopprint);

        if (!done_stopprint)
            artifact_score(gi.invent, FALSE, endwin); /* list artifacts */
#if defined(DUMPLOG) || defined(DUMPHTML)
        dump_redirect(TRUE);
        if (iflags.in_dumplog)
            artifact_score(gi.invent, FALSE, 0);
        dump_redirect(FALSE);
#endif

        /* list valuables here */
        for (val = gv.valuables; val->list; val++) {
            sort_valuables(val->list, val->size);
            for (i = 0; i < val->size && !done_stopprint; i++) {
                int typ = val->list[i].typ, mat = val->list[i].mat;
                long count = val->list[i].count;

                if (count == 0L)
                    continue;
                if (objects[typ].oc_class != GEM_CLASS
                    || typ <= LAST_REAL_GEM) {
                    otmp = mksobj(typ, FALSE, FALSE);
                    discover_object(otmp->otyp, TRUE, TRUE, FALSE);
                    otmp->dknown = 1; /* seen it (blindness fix) */
                    /* observe_object not necessary after discover_object */
                    otmp->known = 1;  /* for fake amulets */
                    /* mksobj() rolled a random material; show the one
                       the hero actually had */
                    set_material(otmp, mat);
                    if (has_oname(otmp))
                        free_oname(otmp);
                    otmp->quan = count;
                    Sprintf(pbuf, "%8ld %s (worth %ld %s),", count,
                            xname(otmp),
                            material_cost(count * (long) objects[typ].oc_cost,
                                          typ, mat),
                            currency(2L));
                    obfree(otmp, (struct obj *) 0);
                } else {
                    Sprintf(pbuf, "%8ld worthless piece%s of colored glass,",
                            count, plur(count));
                }
                dump_forward_putstr(endwin, 0, pbuf, 0);
            }
        }

    } else {
        /* did not escape or ascend */
        if (u.uz.dnum == 0 && u.uz.dlevel <= 0) {
            /* level teleported out of the dungeon; `how' is DIED,
               due to falling or to "arriving at heaven prematurely" */
            Sprintf(pbuf, "You %s beyond the confines of the dungeon",
                    (u.uz.dlevel < 0) ? "passed away" : ends[how]);
        } else {
            /* more conventional demise */
            const char *where = svd.dungeons[u.uz.dnum].dname;

            if (Is_astralevel(&u.uz))
                where = "The Astral Plane";
            Sprintf(pbuf, "You %s in %s", ends[how], where);
            if (!In_endgame(&u.uz) && !single_level_branch(&u.uz))
                Sprintf(eos(pbuf), " on dungeon level %d",
                        In_quest(&u.uz) ? dunlev(&u.uz) : depth(&u.uz));
        }

        Sprintf(eos(pbuf), " with %ld point%s,", u.urexp, plur(u.urexp));
        dump_forward_putstr(endwin, 0, pbuf, done_stopprint);
    }

    Sprintf(pbuf, "and %ld piece%s of gold, after %ld move%s.", umoney,
            plur(umoney), svm.moves, plur(svm.moves));
    dump_forward_putstr(endwin, 0, pbuf, done_stopprint);
    Sprintf(pbuf,
            "You were level %d with a maximum of %d hit point%s when you %s.",
            u.ulevel, u.uhpmax, plur(u.uhpmax), ends[how]);
    dump_forward_putstr(endwin, 0, pbuf, done_stopprint);
    dump_forward_putstr(endwin, 0, "", done_stopprint);
    if (!done_stopprint)
        display_nhwindow(endwin, TRUE);
    if (endwin != WIN_ERR)
        destroy_nhwindow(endwin);

    if (!startscummed)
        dump_close_log();

    /* shut down soundlib */
    if (soundprocs.sound_exit_nhsound)
        (*soundprocs.sound_exit_nhsound)("really_done");

    /*
     * "So when I die, the first thing I will see in Heaven is a score list?"
     *
     * topten() updates 'logfile' and 'xlogfile', when they're enabled.
     * Then the current game's score is shown in its relative position
     * within high scores, and 'record' is updated if that makes the cut.
     *
     * FIXME!
     *  If writing topten with raw_print(), which will usually be sent to
     *  stdout, we call exit_nhwindows() first in case it erases the screen.
     *  But when writing topten to a window, we call exit_nhwindows()
     *  after topten() because that needs the windowing system to still
     *  be up.  This sequencing is absurd; we need something like
     *  raw_prompt("--More--") (or "Press <return> to continue.") that
     *  topten() can call for !toptenwin before returning here.
     */
    if (have_windows && !iflags.toptenwin)
        exit_nhwindows((char *) 0), have_windows = FALSE;
    topten(how, endtime);
    if (have_windows)
        exit_nhwindows((char *) 0);

    if (done_stopprint) {
        raw_print("");
        raw_print("");
    }
    if (!startscummed)
        livelog_dump_url(LL_DUMP_ALL | (how == ASCENDED ? LL_DUMP_ASC : 0));
    nh_terminate(EXIT_SUCCESS);
#undef KILLER_APPEND
}

/* used for disclosure and for the ':' choice when looting a container */
void
container_contents(
    struct obj *list,
    boolean identified,
    boolean all_containers,
    boolean reportempty)
{
    struct obj *box, *obj;
    char buf[BUFSZ];
    boolean cat, dumping = iflags.in_dumplog;

    for (box = list; box; box = box->nobj) {
        if (Is_container(box) || box->otyp == STATUE) {
            if (!box->cknown || (identified && !box->lknown)) {
                box->cknown = 1; /* we're looking at the contents now */
                if (identified)
                    box->lknown = 1;
                update_inventory();
            }
            if (box->otyp == BAG_OF_TRICKS) {
                continue; /* wrong type of container */
            } else if (box->cobj) {
                winid tmpwin = create_nhwindow(NHW_MENU);
                Loot *sortedcobj, *srtc;
                unsigned sortflags;

                /* at this stage, the SchroedingerBox() flag is only set
                   if the cat inside the box is alive; the box actually
                   contains a cat corpse that we'll pretend is not there;
                   for dead cat, the flag will be clear and there'll be
                   a cat corpse inside the box; either way, inventory
                   reports the box as containing "1 item" */
                cat = SchroedingersBox(box);

                Snprintf(buf, sizeof buf, "Contents of %s:", the(xname(box)));
                putstr(tmpwin, ATR_SUBHEAD, buf);
                if (!dumping)
                    putstr(tmpwin, 0, "");
                buf[0] = buf[1] = ' '; /* two leading spaces */
                if (box->cobj && !cat) {
                    sortflags = (((flags.sortloot == 'l'
                                   || flags.sortloot == 'f')
                                     ? SORTLOOT_LOOT : 0)
                                 | (flags.sortpack ? SORTLOOT_PACK : 0));
                    sortedcobj = sortloot(&box->cobj, sortflags, FALSE,
                                          (boolean (*)(OBJ_P)) 0);
                    for (srtc = sortedcobj; (obj = srtc->obj) != 0; ++srtc) {
                        if (identified) {
                            discover_object(obj->otyp, TRUE, TRUE, FALSE);
                            obj->dknown = 1; /* observe_object unnecessary */
                            obj->known = obj->bknown = obj->rknown = 1;
                            if (Is_container(obj) || obj->otyp == STATUE)
                                obj->cknown = obj->lknown = 1;
                        }
                        copynchars(&buf[2], doname_with_price(obj), BUFSZ - 3);
                        putstr(tmpwin, 0, buf);
                    }
                    unsortloot(&sortedcobj);
                } else if (cat) {
                    Strcpy(&buf[2], "Schroedinger's cat!");
                    putstr(tmpwin, 0, buf);
                }
                if (dumping)
                    putstr(0, 0, "");
                display_nhwindow(tmpwin, TRUE);
                destroy_nhwindow(tmpwin);
                if (all_containers)
                    container_contents(box->cobj, identified, TRUE,
                                       reportempty);
            } else if (reportempty) {
                pline("%s is empty.", upstart(thesimpleoname(box)));
                display_nhwindow(WIN_MESSAGE, FALSE);
            }
        }
        if (!all_containers)
            break;
    }
}

/* should be called with either EXIT_SUCCESS or EXIT_FAILURE */
ATTRNORETURN void
nh_terminate(int status)
{
    program_state.in_moveloop = 0; /* won't be returning to normal play */

    l_nhcore_call(NHCORE_GAME_EXIT);
    /* don't bother to try to release memory if we're in panic mode, to
       avoid trouble in case that happens to be due to memory problems */
    if (!program_state.panicking) {
        freedynamicdata();
        dlb_cleanup();
        l_nhcore_done();
    }

#ifdef VMS
    /*
     *  This is liable to draw a warning if compiled with gcc, but it's
     *  more important to flag panic() -> really_done() -> nh_terminate()
     *  as __noreturn__ then to avoid the warning.
     */
    /* don't call exit() if already executing within an exit handler;
       that would cancel any other pending user-mode handlers */
    if (program_state.exiting)
        return;
#endif
    program_state.exiting = 1;
    nethack_exit(status);
}

/* set a delayed killer, ensure non-delayed killer is cleared out */
void
delayed_killer(int id, int format, const char *killername)
{
    struct kinfo *k = find_delayed_killer(id);

    if (!k) {
        /* no match, add a new delayed killer to the list */
        k = (struct kinfo *) alloc(sizeof (struct kinfo));
        (void) memset((genericptr_t) k, 0, sizeof (struct kinfo));
        k->id = id;
        k->next = svk.killer.next;
        svk.killer.next = k;
    }

    k->format = format;
    Strcpy(k->name, killername ? killername : "");
    svk.killer.name[0] = 0;
}

struct kinfo *
find_delayed_killer(int id)
{
    struct kinfo *k;

    for (k = svk.killer.next; k != (struct kinfo *) 0; k = k->next) {
        if (k->id == id)
            break;
    }
    return k;
}

void
dealloc_killer(struct kinfo *kptr)
{
    struct kinfo *prev = &svk.killer, *k;

    if (kptr == (struct kinfo *) 0)
        return;
    for (k = svk.killer.next; k != (struct kinfo *) 0; k = k->next) {
        if (k == kptr)
            break;
        prev = k;
    }

    if (k == (struct kinfo *) 0) {
        impossible("dealloc_killer (#%d) not on list", kptr->id);
    } else {
        prev->next = k->next;
        free((genericptr_t) k);
        debugpline1("freed delayed killer #%d", kptr->id);
    }
}

void
save_killers(NHFILE *nhfp)
{
    struct kinfo *kptr, tmp_k;

    if (update_file(nhfp)) {
        for (kptr = &svk.killer; kptr; kptr = kptr->next) {
            /* write a copy whose 'next' only says whether another
               record follows, instead of this process's pointer */
            tmp_k = *kptr;
            tmp_k.next = kptr->next ? (struct kinfo *) 1L
                                    : (struct kinfo *) 0;
            Sfo_kinfo(nhfp, &tmp_k, "kinfo");
        }
    }
    if (release_data(nhfp)) {
        while (svk.killer.next) {
            kptr = svk.killer.next->next;
            free((genericptr_t) svk.killer.next);
            svk.killer.next = kptr;
        }
    }
}
#endif /* !SFCTOOL */

/* far more delayed killers than a game can have pending */
#define KINFO_RESTORE_MAX 64

void
restore_killers(NHFILE *nhfp)
{
    struct kinfo *kptr;
    int count = 0;

    for (kptr = &svk.killer; kptr != (struct kinfo *) 0; kptr = kptr->next) {
        Sfi_kinfo(nhfp, kptr, "kinfo");
        kptr->name[sizeof kptr->name - 1] = '\0';
        if (kptr->next) {
            /* 'next' from the file only means that another record
               follows; a damaged chain would allocate without end */
            if (++count > KINFO_RESTORE_MAX) {
                kptr->next = (struct kinfo *) 0; /* end the chain */
                panic("restore_killers: more than %d killers",
                      KINFO_RESTORE_MAX);
            }
            kptr->next = (struct kinfo *) alloc(sizeof (struct kinfo));
            kptr->next->next = (struct kinfo *) 0;
        }
    }
}

#undef KINFO_RESTORE_MAX

staticfn int
wordcount(char *p)
{
    int words = 0;

    while (*p) {
        while (*p && isspace((uchar) *p))
            p++;
        if (*p)
            words++;
        while (*p && !isspace((uchar) *p))
            p++;
    }
    return words;
}

staticfn void
bel_copy1(char **inp, char *out)
{
    char *in = *inp;

    out += strlen(out); /* eos() */
    while (*in && isspace((uchar) *in))
        in++;
    while (*in && !isspace((uchar) *in))
        *out++ = *in++;
    *out = '\0';
    *inp = in;
}

char *
build_english_list(char *in)
{
    char *out, *p = in;
    int len = (int) strlen(p), words = wordcount(p);

    /* +3: " or " - " "; +(words - 1): (N-1)*(", " - " ") */
    if (words > 1)
        len += 3 + (words - 1);
    out = (char *) alloc(len + 1);
    *out = '\0'; /* bel_copy1() appends */

    switch (words) {
    case 0:
        impossible("no words in list");
        break;
    case 1:
        /* "single" */
        bel_copy1(&p, out);
        break;
    default:
        if (words == 2) {
            /* "first or second" */
            bel_copy1(&p, out);
            Strcat(out, " ");
        } else {
            /* "first, second, or third */
            do {
                bel_copy1(&p, out);
                Strcat(out, ", ");
            } while (--words > 1);
        }
        Strcat(out, "or ");
        bel_copy1(&p, out);
        break;
    }
    return out;
}

/* What do we try to in what order?  Tradeoffs:
 * libc: +no external programs required
 *        -requires newish libc/glibc
 *        -requires -rdynamic
 * gdb:   +gives more detailed information
 *        +works on more OS versions
 *        -requires -g, which may preclude -O on some compilers
 *
 * And the UI: if sysopt.crashreporturl, and defined(CRASHREPORT)
 * we gather the stacktrace (etc) and launch a browser to submit a bug report
 * otherwise we just use stdout.  Requires libc for now.
 */
# ifdef SYSCF
# define SYSOPT_PANICTRACE_GDB sysopt.panictrace_gdb
#  ifdef PANICTRACE_LIBC
#  define SYSOPT_PANICTRACE_LIBC sysopt.panictrace_libc
#  else
#  define SYSOPT_PANICTRACE_LIBC 0
#  endif
# else
# define SYSOPT_PANICTRACE_GDB (nh_getenv("NETHACK_USE_GDB") == 0 ? 0 : 2)
#  ifdef PANICTRACE_LIBC
#  define SYSOPT_PANICTRACE_LIBC 1
#  else
#  define SYSOPT_PANICTRACE_LIBC 0
#  endif
# endif

# ifdef CRASHREPORT
#define USED_FOR_CRASHREPORT
# else
#define USED_FOR_CRASHREPORT UNUSED
# endif

void
NH_abort(const char *why USED_FOR_CRASHREPORT)
{
#ifdef PANICTRACE
    int gdb_prio = SYSOPT_PANICTRACE_GDB;
    int libc_prio = SYSOPT_PANICTRACE_LIBC;
#endif
    static volatile boolean aborting = FALSE;

    /* don't execute this code recursively if a second abort is requested
       while this routine or the code it calls is executing */
    if (aborting)
        return;
    aborting = TRUE;

#ifdef PANICTRACE
#ifdef CRASHREPORT
    if (!submit_web_report(1, "Panic", why))
#endif
    {
#ifndef VMS
        if (gdb_prio == libc_prio && gdb_prio > 0)
            gdb_prio++;

        if (gdb_prio > libc_prio) {
            (void) (NH_panictrace_gdb()
                    || (libc_prio && NH_panictrace_libc()));
        } else {
            (void) (NH_panictrace_libc()
                    || (gdb_prio && NH_panictrace_gdb()));
        }

#else /* VMS */
        /* overload otherwise unused priority for debug mode: 1 = show
           traceback and exit; 2 = show traceback and stay in debugger */
        /* if (wizard && gdb_prio == 1) gdb_prio = 2; */
        vms_traceback(gdb_prio);
        nhUse(libc_prio);

#endif /* ?VMS */
    }
#ifndef NO_SIGNAL
    panictrace_setsignals(FALSE);
#endif
#endif /* PANICTRACE */
#if defined(WIN32)
    win32_abort();
#else
    abort();
#endif
}

#undef USED_FOR_CRASHREPORT
/*end.c*/
