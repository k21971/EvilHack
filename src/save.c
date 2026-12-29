/* $NHDT-Header: NetHack 5.0 save.c 2026/10/27_11:20:36 NetHack-5.0:1.274 $ */
/* Copyright (c) Stichting Mathematisch Centrum, Amsterdam, 1985. */
/*-Copyright (c) Michael Allison, 2009. */
/* NetHack may be freely redistributed.  See license for details. */

#include "hack.h"

#ifndef NO_SIGNAL
#include <signal.h>
#endif
#if !defined(LSC) && !defined(O_WRONLY) && !defined(AZTEC_C)
#include <fcntl.h>
#endif

#ifdef MICRO
int dotcnt, dotrow; /* also used in restore */
#endif

staticfn boolean ending_anyway(void);
staticfn int copy_levelfile(NHFILE *, xint8, char *);
staticfn void savelevchn(NHFILE *);
staticfn void savelevl(NHFILE *);
staticfn void savedamage(NHFILE *);
staticfn void save_bubbles(NHFILE *, xint8);
staticfn void save_stairs(NHFILE *);
staticfn void save_bc(NHFILE *);
staticfn void saveobj(NHFILE *, struct obj *);
staticfn void saveobjchn(NHFILE *, struct obj **) NO_NNARGS;
staticfn void savemon(NHFILE *, struct monst *);
staticfn void savemonchn(NHFILE *, struct monst *) NO_NNARGS;
staticfn void savetrapchn(NHFILE *, struct trap *) NO_NNARGS;
staticfn void save_gamelog(NHFILE *);
staticfn void savemontemplate(NHFILE *, int);
staticfn void savegamestate(NHFILE *);
staticfn void savelev_core(NHFILE *, xint8);
staticfn void save_msghistory(NHFILE *);
staticfn void save_hup_lines(NHFILE *);
staticfn void save_adjust_levelflags(long);
#if defined(HANGUPHANDLING)
#define HUP if (!program_state.done_hup)
#else
#define HUP
#endif

/* the #save command */
int
dosave(void)
{
    clear_nhwindow(WIN_MESSAGE);
    if (y_n("Really save?") == 'n') {
        clear_nhwindow(WIN_MESSAGE);
        if (gm.multi > 0)
            nomul(0);
    } else {
        clear_nhwindow(WIN_MESSAGE);
        pline("Saving...");
#if defined(HANGUPHANDLING)
        program_state.done_hup = 0;
#endif
        if (dosave0()) {
            program_state.savefile_completed++;
            u.uhp = -1; /* universal game's over indicator */
            if (soundprocs.sound_exit_nhsound)
                (*soundprocs.sound_exit_nhsound)("dosave");

            /* make sure they see the Saving message */
            display_nhwindow(WIN_MESSAGE, TRUE);
            exit_nhwindows("Well... bye.");
            nh_terminate(EXIT_SUCCESS);
        } else
            docrt();
    }
    return ECMD_OK;
}

/* will the program end after dosave0(), whether there is a save or not? */
staticfn boolean
ending_anyway(void)
{
#if defined(HANGUPHANDLING)
    if (program_state.done_hup)
        return TRUE;
#endif
    return (boolean) (program_state.panicking != 0);
}

enum levelcopy { lvcopy_ok, lvcopy_unreadable, lvcopy_tricked };

/* append the file of another level to the save file, as it is: it has the form
   that savelev() would give it. If that can't be done the reason is put in
   whynot[]; whether everything could be written is for commit_nhfile() to
   say */
staticfn int
copy_levelfile(NHFILE *nhfp, xint8 lev, char *whynot)
{
    char buf[BUFSIZ];
    int len, hpid = 0, res = lvcopy_ok;
    xint8 dlvl = 0;
    NHFILE *onhfp = open_levelfile(lev, whynot);

    if (!onhfp)
        return lvcopy_tricked;
    /* the same tests as in getlev() */
    if (read(onhfp->fd, (genericptr_t) &hpid, sizeof hpid) != sizeof hpid
        || read(onhfp->fd, (genericptr_t) &dlvl, sizeof dlvl) != sizeof dlvl) {
        res = lvcopy_unreadable;
    } else if (hpid != svh.hackpid) {
        Sprintf(whynot, "PID (%d) doesn't match saved PID (%d)!", hpid,
                svh.hackpid);
        res = lvcopy_tricked;
    } else if (dlvl != lev) {
        Sprintf(whynot, "This is level %d, not %d!", dlvl, lev);
        res = lvcopy_tricked;
    } else {
        Sfo_xint8(nhfp, &lev, "gamestate-level_number");
        rewind_nhfile(onhfp);
        while ((len = (int) read(onhfp->fd, (genericptr_t) buf,
                                 sizeof buf)) > 0)
            bwrite(nhfp->fd, (genericptr_t) buf, (unsigned) len);
        if (len < 0)
            res = lvcopy_unreadable;
    }
    if (res == lvcopy_unreadable)
        Sprintf(whynot, "Cannot read the file of level %d.", lev);
    close_nhfile(onhfp);
    return res;
}

/* returns 1 if save successful; if not, nothing is lost, and unless the game
   ends anyway it goes on */
int
dosave0(void)
{
    const char *fq_save;
    xint8 ltmp;
    char whynot[BUFSZ];
    NHFILE *nhfp;
    int copied, res = 0;
    boolean had_perm_invent = iflags.perm_invent,
            /* while the hero is swallowed they are nowhere */
            loose_ball = (uball && uball->where == OBJ_FREE),
            loose_chain = (uchain && uchain->where == OBJ_FREE);
#ifndef NO_SIGNAL
    boolean signals_off = FALSE;
#if defined(UNIX) && defined(SA_RESTART)
    struct sigaction hup_was; /* X11 has a handler of its own */
#endif
#endif

#ifdef WHEREIS_FILE
    delete_whereis();
#endif

    program_state.saving++; /* inhibit status and perm_invent updates */
    notice_mon_off();
    /* we may get here via hangup signal, in which case we want to fix up
       a few of things before saving so that they won't be restored in
       an improper state; these will be no-ops for normal save sequence */
    u.uinvulnerable = 0;
    if (iflags.save_uswallow)
        u.uswallow = 1, iflags.save_uswallow = 0;
    if (iflags.save_uinwater)
        u.uinwater = 1, iflags.save_uinwater = 0; /* bypass set_uinwater() */
    if (iflags.save_uburied)
        u.uburied = 1, iflags.save_uburied = 0;
    /* extra handling for hangup save or panic save; without this,
       a thrown light source might trigger an "obj_is_local" panic;
       if a thrown or kicked object is in transit, put it on the map;
       when punished, make sure ball and chain are placed too */
    done_object_cleanup(); /* maybe force some items onto map */

    /* ensure SAVEF is set; pcmain sets it at startup but the player
       name may have changed since then (strstrplay, strstrstrplay);
       not for a panic save, whose error-file name panic() has just
       set via set_error_savefile() */
    if (!program_state.panicking)
        set_savefile_name(TRUE);
    if (!program_state.something_worth_saving || !gs.SAVEF[0])
        goto done;
    /* a save made in the tutorial would be without the hero's own things;
       when the game ends here, the checkpoint from before the tutorial has
       them, and it is kept (at 'done' below) for the next start to recover */
    if (tutorial_active()) {
        if (!program_state.panicking)
            HUP pline("The tutorial can't be saved.");
        /* with checkpointing off there is only the pid in #0 */
        if (!program_state.have_checkpoint && ending_anyway())
            program_state.something_worth_saving = 0;
        goto done;
    }

    fq_save = fqname(gs.SAVEF, SAVEPREFIX, 1); /* level files take 0 */
#ifndef NO_SIGNAL
#if defined(UNIX) && defined(SA_RESTART)
    (void) sigaction(SIGHUP, (struct sigaction *) 0, &hup_was);
#endif
#if defined(UNIX) || defined(VMS)
    sethanguphandler((void (*)(int) ) SIG_IGN);
#endif
    (void) signal(SIGINT, SIG_IGN);
    signals_off = TRUE;
#endif

    /* one that is there because dorecover() couldn't do without it is this
       game's own */
    HUP if (iflags.window_inited && !savefile_is_kept()) {
        nh_uncompress(fq_save);
        nhfp = open_savefile();
        if (nhfp) {
            close_nhfile(nhfp);
            clear_nhwindow(WIN_MESSAGE);
            There("seems to be an old save file.");
            if (y_n("Overwrite the old file?") == 'n') {
                nh_sfconvert(fq_save);
                nh_compress(fq_save);
                goto done;
            }
        }
    }

    /* a defeated Ice Queen awaiting her revival is revived before the
       writing starts, so that the hero can see it happen */
    HUP if (pending_icequeen())
        dmonsfree();

    HUP mark_synch(); /* flush any buffered screen output */

    nhfp = create_savefile();
    if (!nhfp) {
        HUP pline("Cannot open save file.");
#ifndef WRITE_BESIDE /* otherwise an old one hasn't been touched yet */
        (void) delete_savefile(); /* ab@unido */
#endif
        goto done;
    }
    if (nhfp && nhfp->fplog) {
        nhfp->rcount = nhfp->wcount = 0L;
    }

    /* date-dependent luck adjustments made at startup time (ut-sally!fletcher
       and unido!ab) are left out of the file by savegamestate() */
    if (iflags.window_inited)
        HUP clear_nhwindow(WIN_MESSAGE);

#ifdef MICRO
    dotcnt = 0;
    dotrow = 2;
    curs(WIN_MAP, 1, 1);
    if (!WINDOWPORT(X11))
        putstr(WIN_MAP, 0, "Saving:");
#endif
    /* only WRITING, as in a checkpoint: as long as the save isn't complete
       the game may have to go on. What is in memory is released when the
       program ends, see freedynamicdata() */
    nhfp->mode = WRITING;
    store_version(nhfp);
    store_plname_in_file(nhfp);
    /* if ball and/or chain aren't on floor or in invent, keep a copy
       of their pointers; not valid when on floor or in invent */
    gl.looseball = BALL_IN_MON ? uball : 0;
    gl.loosechain = CHAIN_IN_MON ? uchain : 0;
    savelev(nhfp, ledger_no(&u.uz));
    savegamestate(nhfp);

    for (ltmp = (xint8) 1; ltmp <= maxledgerno(); ltmp++) {
        if (ltmp == ledger_no(&u.uz))
            continue;
        if (!(svl.level_info[ltmp].flags & LFILE_EXISTS))
            continue;
#ifdef MICRO
        curs(WIN_MAP, 1 + dotcnt++, dotrow);
        if (dotcnt >= (COLNO - 1)) {
            dotrow++;
            dotcnt = 0;
        }
        if (!WINDOWPORT(X11)) {
            putstr(WIN_MAP, 0, ".");
        }
        mark_synch();
#endif
        copied = copy_levelfile(nhfp, ltmp, whynot);
        if (copied != lvcopy_ok) {
            HUP pline1(whynot);
            discard_savefile(nhfp);
            if (copied == lvcopy_tricked) {
                HUP Strcpy(svk.killer.name, whynot);
                HUP done(TRICKED); /* comes back in wizard mode */
            } else {
                HUP pline("Your game has not been saved.");
            }
            goto done;
        }
    }
    if (!commit_nhfile(nhfp)) {
        HUP pline("Cannot write the save file: %s.", why_not_written());
        HUP pline("Your game has not been saved.");
#ifndef WRITE_BESIDE
        (void) delete_savefile();
#endif
        goto done;
    }

    /* the level files are no longer needed, and not before now: until the
       save is complete they are all there is to recover; #0 goes first, it
       is what makes them an interrupted game */
    for (ltmp = (xint8) 0; ltmp <= maxledgerno(); ltmp++)
        delete_levelfile(ltmp);
    drop_kept_savefile(TRUE);
    nh_sfconvert(fq_save);
    nh_compress(fq_save);
#ifndef NO_SIGNAL
    /* nh_compress() has turned this on again; there is nothing left to quit,
       and quitting would put a game that can be restored on the score list */
    (void) signal(SIGINT, SIG_IGN);
#endif
    vision_recalc(2); /* shut down vision, there is nothing more to see */
    program_state.something_worth_saving = 0;
    res = 1;

 done:
    /* the program ends without a save file: leave the level files */
    if (!res && program_state.something_worth_saving && ending_anyway())
        program_state.preserve_locks = 1;
    notice_mon_on();
    program_state.saving--;
    if (!res && !ending_anyway()) {
        /* the game goes on: put back what was switched off for the save */
#ifndef NO_SIGNAL
        if (signals_off) {
#if defined(UNIX) && defined(SA_RESTART)
            (void) sigaction(SIGHUP, &hup_was, (struct sigaction *) 0);
#ifdef SIGXCPU
            /* always set together with SIGHUP */
            (void) sigaction(SIGXCPU, &hup_was, (struct sigaction *) 0);
#endif
#elif defined(UNIX) || defined(VMS)
            sethanguphandler((void (*)(int)) hangup);
#endif
            (void) signal(SIGINT, (SIG_RET_TYPE) done1);
        }
#endif
        if (had_perm_invent && !iflags.perm_invent) {
            iflags.perm_invent = TRUE;
            perm_invent_toggled(FALSE);
        }
        /* done_object_cleanup() has put them on the floor below the engulfer;
           unstuck() places them only if they aren't anywhere yet */
        if (u.uswallow) {
            if (loose_chain && uchain && uchain->where == OBJ_FLOOR)
                obj_extract_self(uchain);
            if (loose_ball && uball && uball->where == OBJ_FLOOR)
                obj_extract_self(uball);
        }
#ifdef WHEREIS_FILE
        touch_whereis();
#endif
    }
    return res;
}

staticfn void
save_gamelog(NHFILE *nhfp)
{
    struct gamelog_line *tmp = gg.gamelog, *tmp2;
    int slen;

    while (tmp) {
        tmp2 = tmp->next;
        if (nhfp->mode & (COUNTING | WRITING)) {
            slen = Strlen(tmp->text);
            Sfo_int(nhfp, &slen, "gamelog-length");
            Sfo_char(nhfp, tmp->text, "gamelog-gamelog_text", slen);
            Sfo_gamelog_line(nhfp, tmp, "gamelog-gamelog_line");
        }
        if (nhfp->mode & FREEING) {
            free((genericptr_t) tmp->text);
            free((genericptr_t) tmp);
        }
        tmp = tmp2;
    }
    if (nhfp->mode & (COUNTING | WRITING)) {
        slen = -1;
        Sfo_int(nhfp, &slen, "gamelog-length");
    }
    if (nhfp->mode & FREEING)
        gg.gamelog = NULL;
}

staticfn void
savegamestate(NHFILE *nhfp)
{
    int i, xskill, xlevel;
    unsigned long uid;
    schar todays_luck;

    program_state.saving++; /* caller should/did already set this... */
    uid = (unsigned long) getuid();
    Sfo_ulong(nhfp, &uid, "gamestate-uid");
    Sfo_char(nhfp, &svn.nhuuid[0], "nhuuid", sizeof svn.nhuuid);
    Sfo_long(nhfp, &svm.moves, "gamestate-moves");
    moves_to_relative_time(&svc.context.seer_turn);
    moves_to_relative_time(&svc.context.digging.lastdigtime);
    Sfo_context_info(nhfp, &svc.context, "gamestate-context");
    relative_time_to_moves(&svc.context.seer_turn);
    relative_time_to_moves(&svc.context.digging.lastdigtime);

    Sfo_flag(nhfp, &flags, "gamestate-flags");
    urealtime.finish_time = getnow();
    urealtime.realtime += timet_delta(urealtime.finish_time,
                                      urealtime.start_timing);
    Sfo_long(nhfp, &svw.wreserve, "wreserve");
    Sfo_int32(nhfp, &svw.wtreserved, "wtreserved");
    /*
     * When a level is written and freed, u.ustuck_mid and
     * u.usteed_mid are set by savemonchn() called from
     * savelev_core(), and the u.ustuck and u.usteed pointers no
     * longer point to valid locations here. Their non-zero values
     * serve only to flag that they were set, but the pointers must
     * not be dereferenced.
     */
    if (!release_data(nhfp)) {
        /*
         * It is critical to ensure that u.ustuck_mid and u.usteed_mid
         * hold current and correct data. The pointers, if set, are
         * still pointing at valid data as long as nothing is freed,
         * and that goes for checkpoints and save files alike.
         */
        u.ustuck_mid = (u.ustuck) ? u.ustuck->m_id : 0;
        u.usteed_mid = (u.usteed) ? u.usteed->m_id : 0;
    }
    /* a checkpoint or panic save taken inside a forced cast writes the
       school's real level, not cast_at_expert()'s Expert; the bracket
       is off while writing, so a failed write's panic save sees the
       real level too */
    xskill = gs.expert_cast_skill, xlevel = 0;
    if (xskill != P_NONE) {
        xlevel = P_SKILL(xskill);
        P_SKILL(xskill) = expert_cast_real_level();
        gs.expert_cast_skill = P_NONE;
    }
    /* a restore adds the luck of its own day (moveloop_preamble()), so a
       save or a checkpoint is written without today's; this bracket is off
       while writing too */
    todays_luck = gt.todays_luck;
    gt.todays_luck = 0;
    u.uluck -= todays_luck;
    Sfo_you(nhfp, &u, "gamestate-you");
    u.uluck += todays_luck;
    gt.todays_luck = todays_luck;
    if (xskill != P_NONE) {
        P_SKILL(xskill) = xlevel;
        gs.expert_cast_skill = xskill;
    }

    /* clear the in-memory value of these, now that they have been
     * successfully written out.
     */
    u.ustuck_mid = 0;
    u.usteed_mid = 0;
    Sfo_char(nhfp, yyyymmddhhmmss(ubirthday), "gamestate-ubirthday", NHDATELEN);
    Sfo_long(nhfp, &urealtime.realtime, "gamestate-realtime");
    Sfo_char(nhfp, yyyymmddhhmmss(urealtime.start_timing), "gamestate-start_timing", NHDATELEN);
    /* this is the value to use for the next update of urealtime.realtime */
    urealtime.start_timing = urealtime.finish_time;
    save_killers(nhfp);

    /* must come before gm.migrating_objs and gm.migrating_mons are freed */
    save_timers(nhfp, RANGE_GLOBAL);
    save_light_sources(nhfp, RANGE_GLOBAL);

    /* when FREEING, deletes objects in invent and sets invent to Null;
       pointers into invent (uwep, uarmg, uamul, &c) are set to Null too */
    saveobjchn(nhfp, &gi.invent);

    /* the shared magic chest contents; it's just the one object, but
       saveobj doesn't do everything needed */
    saveobjchn(nhfp, &gm.mchest);

    /* save ball and chain if they happen to be in an unusual state */
    save_bc(nhfp);

    saveobjchn(nhfp, &gm.migrating_objs); /* frees objs and sets to Null */
    savemonchn(nhfp, gm.migrating_mons);
    if (release_data(nhfp))
        gm.migrating_mons = (struct monst *) 0;
    for (i = 0; i < NUMMONS; ++i) {
        Sfo_mvitals(nhfp, &svm.mvitals[i], "gamestate-mvitals");
    }
    save_dungeon(nhfp, (boolean) !!update_file(nhfp),
                 (boolean) !!release_data(nhfp));
    savelevchn(nhfp);
    Sfo_q_score(nhfp, &svq.quest_status, "gamestate-quest_status");
    for (i = 0; i < (MAXSPELL + 1); ++i) {
        Sfo_spell(nhfp, &svs.spl_book[i], "gamestate-spl_book");
    }
    save_artifacts(nhfp);
    save_oracles(nhfp);
    Sfo_char(nhfp, svp.pl_character, "gamestate-pl_character", sizeof svp.pl_character);
    Sfo_char(nhfp, svp.pl_fruit, "gamestate-pl_fruit", sizeof svp.pl_fruit);
    savefruitchn(nhfp);
    /* mons[] templates that change during play; the slot list and its
       order must match restgamestate() */
    savemontemplate(nhfp, PM_SHAMBLING_HORROR);
    savemontemplate(nhfp, PM_ORACLE);
    savemontemplate(nhfp, PM_CHARON);
    savenames(nhfp);
    save_msghistory(nhfp);
    save_hup_lines(nhfp);
    save_gamelog(nhfp);
    save_luadata(nhfp);
    if (nhfp->structlevel)
        bflush(nhfp->fd);
    program_state.saving--;
    return;
}

/* potentially called from goto_level(do.c) as well as savestateinlock() */
boolean
tricked_fileremoved(NHFILE *nhfp, char *whynot)
{
    if (!nhfp) {
        pline1(whynot);
        pline("Probably someone removed it.");
        Strcpy(svk.killer.name, whynot);
        done(TRICKED);
        return TRUE;
    }
    return FALSE;
}

#ifdef INSURANCE
/* returns False if there was something to write and it couldn't be done; the
   checkpoint before this one is still good then */
boolean
savestateinlock(void)
{
    int hpid = 0;
    char whynot[BUFSZ];
    NHFILE *nhfp;
    boolean ok;

    if (!program_state.something_worth_saving || program_state.in_self_recover)
        return TRUE;

    program_state.saving++; /* inhibit status and perm_invent updates */
    /* When checkpointing is on, the full state needs to be written
     * on each checkpoint.  When checkpointing is off, only the pid
     * needs to be in the level.0 file, so it does not need to be
     * constantly rewritten.  When checkpointing is turned off during
     * a game, however, the file has to be rewritten once to truncate
     * it and avoid restoring from outdated information.
     *
     * Restricting gh.havestate to this routine means that an additional
     * noop pid rewriting will take place on the first "checkpoint" after
     * the game is started or restored, if checkpointing is off.
     */
    if (flags.ins_chkpt || gh.havestate) {
        /* save the rest of the current game state in the lock file,
         * following the original int pid, the current level number,
         * and the current savefile name, which should not be subject
         * to any internal compression schemes since they must be
         * readable by an external utility
         */
        nhfp = open_levelfile(0, whynot);
        /* here and below: the end of this game, but no fault of the hero's;
           a save file that is still there stays for the next start */
        if (!nhfp)
            program_state.save_kept = 0;
        if (tricked_fileremoved(nhfp, whynot)) {
            program_state.saving--;
            return FALSE;
        }

        Sfi_int(nhfp, &hpid, "gamestate-hackpid");
        if (svh.hackpid != hpid) {
            Sprintf(whynot, "Level #0 pid (%d) doesn't match ours (%d)!",
                    hpid, svh.hackpid);
            close_nhfile(nhfp);
            Strcpy(svk.killer.name, whynot);
            /* done(TRICKED) will return when running in wizard mode;
               clear the display-update-suppression flag before rather
               than after so that screen updating behaves normally;
               game data shouldn't be inconsistent yet, unlike it would
               become midway through saving */
            program_state.saving--;
            program_state.save_kept = 0;
            done(TRICKED);
            return FALSE;
        }
        close_nhfile(nhfp);

        nhfp = create_levelfile(0, whynot);
        if (!nhfp) {
            /* no room or no file handle left; that isn't trickery */
            program_state.saving--;
            if (!program_state.in_idlecheckpoint)
                pline1(whynot);
            return FALSE;
        }
        nhfp->mode = WRITING;
        Sfo_int(nhfp, &svh.hackpid, "gamestate-hackpid");
        if (flags.ins_chkpt) {
            int currlev = ledger_no(&u.uz);

            Sfo_int(nhfp, &currlev, "gamestate-savestateinlock");
            save_savefile_name(nhfp);
            store_version(nhfp);
            store_plname_in_file(nhfp);

            /* if ball and/or chain aren't on floor or in invent, keep a copy
               of their pointers; not valid when on floor or in invent */
            gl.looseball = BALL_IN_MON ? uball : 0;
            gl.loosechain = CHAIN_IN_MON ? uchain : 0;
            savegamestate(nhfp);
        }
        if (!hold_levelfile(nhfp, 0)) {
            program_state.saving--;
            if (!program_state.in_idlecheckpoint)
                pline("Cannot write a checkpoint: %s.", why_not_written());
            return FALSE;
        }
    }
    /* the level files belong to #0; put them in place together, also when
       #0 didn't have to be written */
    ok = commit_levelfiles();
    program_state.saving--;
    if (ok)
        gh.havestate = program_state.have_checkpoint = flags.ins_chkpt;
    else /* the previous or the new one is still good, but not a mix */
        impossible("cannot replace the checkpoint files");
    return ok;
}
#endif

void
savelev(NHFILE *nhfp, xint8 lev)
{
    boolean set_uz_save = (gu.uz_save.dnum == 0 && gu.uz_save.dlevel == 0);

    /* caller might have already set up gu.uz_save and zeroed u.uz;
       if not, we need to set it for save_bubbles(); caveat: if the
       player quits during character selection, u.uz won't be set yet
       but we'll be called during run-down */
    if (set_uz_save && (nhfp->mode & (COUNTING | WRITING))) {
        if (u.uz.dnum == 0 && u.uz.dlevel == 0) {
            program_state.something_worth_saving = 0;
            panic("savelev: where are we?");
        }
        gu.uz_save = u.uz;
    }

    savelev_core(nhfp, lev);

    if (set_uz_save)
        gu.uz_save.dnum = gu.uz_save.dlevel = 0; /* unset */
}

staticfn void
savelev_core(NHFILE *nhfp, xint8 lev)
{
#ifdef TOS
    short tlev;
#endif
    int i, c, r;
    long timestamp;
    coord *tmpc;

    program_state.saving++; /* even if current mode is FREEING */

    if (!nhfp)
        panic("Save on bad file!"); /* impossible */
    /*
     *  Level file contents:
     *    version info (handled by caller);
     *    save file info (compression type; also by caller);
     *    process ID;
     *    internal level number (ledger number);
     *    bones info;
     *    actual level data.
     */

    if (!program_state.in_idlecheckpoint) {
        /* purge any dead monsters (necessary if we're starting
           a panic save rather than a normal one, or sometimes
           when changing levels without taking time -- e.g.
           create statue trap then immediately level teleport);
           do this when only freeing too: entering the endgame or
           leaving the tutorial discards the level without writing
           it, and savemonchn() below would otherwise free a still
           pending detached monster without crediting the purge
           count, which the next dmonsfree() then reports as a
           count mismatch; a defeated Ice Queen is not in that count
           (she awaits her revival), so check for her too, or a queen
           who died since the last pass would be written dead; not
           while a game is being restored, though: an idle checkpoint
           can hold her dead, and reviving her as restore rewrites the
           level files would run again once the current level is read
           back in, so she stays dead until the first turn's dmonsfree() */
        if (iflags.purge_monsters
            || (program_state.beyond_savefile_load && pending_icequeen()))
            dmonsfree();
        /* clear objs_deleted list too */
        if (go.objs_deleted)
            dobjsfree(); /* really free deleted objects */
    }

    /* If we're tearing down the current level without saving anything
     * (which happens at end of game or upon entrance to endgame or
     * after an aborted restore attempt) then we don't want to do any
     * actual IO.
     * So when only freeing, we skip to the bones info
     * portion (which has some freeing to do).
     */
    if (!freeing_only(nhfp)) {
        if (lev >= 0 && lev <= maxledgerno())
            svl.level_info[lev].flags |= VISITED;
        Sfo_int(nhfp, &svh.hackpid, "gamestate-hackpid");
        Sfo_xint8(nhfp, &lev, "gamestate-dlvl");
    }
    /* bones info comes before level data; the intent is for an external
       program ('hearse') to be able to match a bones file with the
       corresponding log file entry--or perhaps just skip that?--without
       the guessing that was needed in 3.4.3 and without having to
       interpret level data to find where to start; unfortunately it
       still needs to handle all the data compression schemes */
    savecemetery(nhfp, &svl.level.bonesinfo);

    if (!freeing_only(nhfp)) {
        savelevl(nhfp);
        for (c = 0; c < COLNO; ++c) {
            for (r = 0; r < ROWNO; ++r) {
                Sfo_schar(nhfp, &svl.lastseentyp[c][r], "lastseentyp");
            }
        }
        /* preserve idle time when copying levels; match getlev()'s
           monster catch-up guard */
        timestamp = (!u.uz.dlevel || program_state.restoring == REST_LEVELS)
                        ? svo.omoves
                        : svm.moves;
        Sfo_long(nhfp, &timestamp, "lev-timestmp");
        save_stairs(nhfp);
        Sfo_dest_area(nhfp, &svu.updest, "lev-updest");
        Sfo_dest_area(nhfp, &svd.dndest, "lev-dndest");
        save_adjust_levelflags(timestamp);
        Sfo_levelflags(nhfp, &svl.level.flags, "lev-level_flags");
        rest_adjust_levelflags(svm.moves - timestamp, FALSE);

        Sfo_int(nhfp, &svd.doors_alloc, "lev-doors_alloc");
        /* don't rely on underlying write() behavior to write
         *  nothing if count arg is 0, just skip it */
        if (svd.doors_alloc) {
            tmpc = svd.doors;
            for (i = 0; i < svd.doors_alloc; ++i) {
                Sfo_nhcoord(nhfp, tmpc, "lev-doors");
                tmpc++;
            }
        }
        save_rooms(nhfp); /* no dynamic memory to reclaim */
    }
    /* from here on out, saving also involves allocated memory cleanup */

    /* timers and lights must be saved before monsters and objects */
    save_timers(nhfp, RANGE_LEVEL);
    save_light_sources(nhfp, RANGE_LEVEL);

    savemonchn(nhfp, fmon);
    save_worm(nhfp); /* save worm information */
    savetrapchn(nhfp, gf.ftrap);
    saveobjchn(nhfp, &fobj);
    saveobjchn(nhfp, &svl.level.buriedobjlist);
    saveobjchn(nhfp, &gb.billobjs);
    save_engravings(nhfp);
    savedamage(nhfp); /* pending shop wall and/or floor repair */
    save_regions(nhfp);
    save_bubbles(nhfp, lev); /* for water and air */
    save_exclusions(nhfp);
    save_track(nhfp);

    if (!freeing_only(nhfp)) {
        if (nhfp->structlevel)
            bflush(nhfp->fd);
    }
    program_state.saving--;
    if (release_data(nhfp)) {
        clear_level_structures();
        gf.ftrap = 0;
        gb.billobjs = 0;
        (void) memset(svr.rooms, 0, sizeof(svr.rooms));
    }
    return;
}

void
save_adjust_levelflags(long timestamp)
{
    /* use the same time base as lev-timestmp */
    svl.level.flags.stasis_until -= timestamp;
}

staticfn void
savelevl(NHFILE *nhfp)
{
    int x, y;

    for (x = 0; x < COLNO; x++) {
        for (y = 0; y < ROWNO; y++) {
            Sfo_rm(nhfp, &levl[x][y], "location-rm");
        }
    }
    return;
}

/* save Plane of Water's air bubbles and Plane of Air's clouds */
staticfn void
save_bubbles(NHFILE *nhfp, xint8 lev)
{
    xint8 bbubbly;

    /* air bubbles and clouds used to be saved as part of game state
       because restoring them needs dungeon data that isn't available
       during the first pass of their levels; now that they are part of
       the current level instead, we write a zero or non-zero marker
       so that restore can determine whether they are present even when
       u.uz and ledger_no() aren't available to it yet */
    bbubbly = 0;
    if (lev == ledger_no(&water_level) || lev == ledger_no(&air_level))
        bbubbly = lev; /* non-zero */
    if (update_file(nhfp))
        Sfo_xint8(nhfp, &bbubbly, "bubbles-bbubbly");
#if 0
    if (nhfp->structlevel)
        xxwrite(nhfp->fd, (genericptr_t) &bbubbly, sizeof bbubbly);
#endif

    if (bbubbly)
        save_waterlevel(nhfp); /* save air bubbles or clouds */
}

/* used when saving a level and also when saving dungeon overview data */
void
savecemetery(NHFILE *nhfp, struct cemetery **cemeteryaddr)
{
    struct cemetery *thisbones, *nextbones;
    int flag;

    flag = *cemeteryaddr ? 0 : -1;
    if (update_file(nhfp)) {
        Sfo_int(nhfp, &flag, "cemetery-cemetery_flag");
    }
    nextbones = *cemeteryaddr;
    while ((thisbones = nextbones) != 0) {
        nextbones = thisbones->next;
        if (update_file(nhfp)) {
            Sfo_cemetery(nhfp, thisbones, "cemetery-bonesinfo");
        }
        if (release_data(nhfp))
            free((genericptr_t) thisbones);
    }
    if (release_data(nhfp))
        *cemeteryaddr = 0;
}

staticfn void
savedamage(NHFILE *nhfp)
{
    struct damage *damageptr, *tmp_dam;
    unsigned int xl = 0;

    damageptr = svl.level.damagelist;
    for (tmp_dam = damageptr; tmp_dam; tmp_dam = tmp_dam->next)
        xl++;
    if (update_file(nhfp)) {
        Sfo_unsigned(nhfp, &xl, "damage-damage_count");
    }
    while (damageptr) {
        if (update_file(nhfp)) {
            Sfo_damage(nhfp, damageptr, "damage");
        }
        tmp_dam = damageptr;
        damageptr = damageptr->next;
        if (release_data(nhfp))
            free((genericptr_t) tmp_dam);
    }
    if (release_data(nhfp))
        svl.level.damagelist = 0;
}

staticfn void
save_stairs(NHFILE *nhfp)
{
    stairway *stway = gs.stairs;
    int buflen = (int) sizeof *stway;

    while (stway) {
        if (update_file(nhfp)) {
            boolean use_relative = (program_state.restoring != REST_GSTATE
                                    && stway->tolev.dnum == u.uz.dnum);
            if (use_relative) {
                /* make dlevel relative to current level */
                stway->tolev.dlevel -= u.uz.dlevel;
            }
            Sfo_int(nhfp, &buflen, "stairs-staircount");
            Sfo_stairway(nhfp, stway, "stairs-stairway");
            if (use_relative) {
                /* reset stairway dlevel back to absolute */
                stway->tolev.dlevel += u.uz.dlevel;
            }
        }
        stway = stway->next;
    }
    if (update_file(nhfp)) {
        buflen = -1;
        Sfo_int(nhfp, &buflen, "stairs-staircount");
    }
}

/* if ball and/or chain are loose, make an object chain for it/them and
   save that separately from other objects */
staticfn void
save_bc(NHFILE *nhfp)
{
    struct obj *bc_objs = 0;

    /* save ball and chain if they are currently dangling free (i.e. not
       on floor or in inventory); 'looseball' and 'loosechain' have been
       set up in caller because ball and chain will be gone by now if on
       floor, or ball gone if carried */
    if (gl.loosechain) {
        gl.loosechain->nobj = bc_objs; /* uchain */
        bc_objs = gl.loosechain;
        if (nhfp->mode & FREEING) {
            setworn((struct obj *) 0, W_CHAIN); /* sets 'uchain' to Null */
            gl.loosechain = (struct obj *) 0;
        }
    }
    if (gl.looseball) {
        gl.looseball->nobj = bc_objs;
        bc_objs = gl.looseball;
        if (nhfp->mode & FREEING) {
            setworn((struct obj *) 0, W_BALL); /* sets 'uball' to Null */
            gl.looseball = (struct obj *) 0;
        }
    }
    saveobjchn(nhfp, &bc_objs); /* frees objs in list, sets bc_objs to Null */
}

/* save one object;
   caveat: this is only for update_file(); caller handles release_data() */
staticfn void
saveobj(NHFILE *nhfp, struct obj *otmp)
{
    int buflen, zerobuf = 0;

    buflen = (int) sizeof (struct obj);
    Sfo_int(nhfp, &buflen, "obj-obj_length");
    Sfo_obj(nhfp, otmp, "obj");
    if (otmp->oextra) {
        buflen = ONAME(otmp) ? (int) strlen(ONAME(otmp)) + 1 : 0;
        Sfo_int(nhfp, &buflen, "obj-oname_length");

        if (buflen > 0) {
            Sfo_char(nhfp, ONAME(otmp), "obj-oname", buflen);
        }
        /* defer to savemon() for this one */
        if (OMONST(otmp)) {
            savemon(nhfp, OMONST(otmp));
        } else {
            Sfo_int(nhfp, &zerobuf, "obj-omonst_length");
        }
        /* extra info about scroll of mail */
        buflen = OMAILCMD(otmp) ? (int) strlen(OMAILCMD(otmp)) + 1 : 0;
        Sfo_int(nhfp, &buflen, "obj-omailcmd_length");
        if (buflen > 0) {
            Sfo_char(nhfp, OMAILCMD(otmp), "obj-omailcmd", buflen);
        }
        /* omid used to be indirect via a pointer in oextra but has
           become part of oextra itself; 0 means not applicable and
           gets saved/restored whenever any other oextra components do */
        Sfo_unsigned(nhfp, &OMID(otmp), "obj-omid");
    }
}

/* save an object chain; sets head of list to Null when done;
   handles release_data() for each object in the list */
staticfn void
saveobjchn(NHFILE *nhfp, struct obj **obj_p)
{
    struct obj *otmp = *obj_p;
    struct obj *otmp2;
    boolean is_invent = (otmp && otmp == gi.invent);
    int minusone = -1;

    while (otmp) {
        otmp2 = otmp->nobj;
        if (update_file(nhfp)) {
            saveobj(nhfp, otmp);
        }
        if (Has_contents(otmp))
            saveobjchn(nhfp, &otmp->cobj);
        if (release_data(nhfp)) {
            /*
             * If these are on the floor, the discarding could be
             * due to game save, or we could just be changing levels.
             * Always invalidate the pointer, but ensure that we have
             * the o_id in order to restore the pointer on reload.
             */
            if (otmp == svc.context.victual.piece) {
                svc.context.victual.o_id = otmp->o_id;
                svc.context.victual.piece = (struct obj *) 0;
            }
            if (otmp == svc.context.tin.tin) {
                svc.context.tin.o_id = otmp->o_id;
                svc.context.tin.tin = (struct obj *) 0;
            }
            if (otmp == svc.context.spbook.book) {
                svc.context.spbook.o_id = otmp->o_id;
                svc.context.spbook.book = (struct obj *) 0;
            }
            otmp->where = OBJ_FREE; /* set to free so dealloc will work */
            otmp->nobj = NULL;      /* nobj saved into otmp2 */
            otmp->cobj = NULL;      /* contents handled above */
            otmp->timed = 0;        /* not timed any more */
            otmp->lamplit = 0;      /* caller handled lights */
            otmp->leashmon = 0;     /* mon->mleashed could still be set;
                                     * unfortunately, we can't clear that
                                     * until after the monster is saved */
            /* clear 'uball' and 'uchain' pointers if resetting their mask;
               could also do same for other worn items but don't need to */
            if ((otmp->owornmask & (W_BALL | W_CHAIN)) != 0)
                setworn((struct obj *) 0,
                        otmp->owornmask & (W_BALL | W_CHAIN));
            otmp->owornmask = 0L;   /* no longer care */
            program_state.freeingdata++;
            dealloc_obj(otmp);
            program_state.freeingdata--;
        }
        otmp = otmp2;
    }
    if (update_file(nhfp)) {
        Sfo_int(nhfp, &minusone, "obj-obj_length");
    }
    if (release_data(nhfp)) {
        if (is_invent)
            allunworn(); /* clear uwep, uarm, uball, &c pointers */
        *obj_p = (struct obj *) 0;
    }
}

staticfn void
savemon(NHFILE *nhfp, struct monst *mtmp)
{
    int buflen;

    mtmp->mtemplit = 0; /* normally clear; if set here then a panic save
                         * is being written while bhit() was executing */
    buflen = (int) sizeof (struct monst);
    Sfo_int(nhfp, &buflen, "monst-monst_length");
    Sfo_monst(nhfp, mtmp, "monst");
    if (mtmp->mextra) {
        buflen = MGIVENNAME(mtmp) ? (int) strlen(MGIVENNAME(mtmp)) + 1 : 0;
        Sfo_int(nhfp, &buflen, "monst-mgivenname_length");
        if (buflen > 0) {
            Sfo_char(nhfp, MGIVENNAME(mtmp), "monst-mgivenname", buflen);
        }
        buflen = EGD(mtmp) ? (int) sizeof (struct egd) : 0;
        Sfo_int(nhfp, &buflen, "monst-egd_length");
        if (buflen > 0) {
            Sfo_egd(nhfp, EGD(mtmp), "monst-egd");
        }
        buflen = EPRI(mtmp) ? (int) sizeof (struct epri) : 0;
        Sfo_int(nhfp, &buflen, "monst-epri_length");
        if (buflen > 0) {
            Sfo_epri(nhfp, EPRI(mtmp), "monst-epri");
        }
        buflen = ESHK(mtmp) ? (int) sizeof (struct eshk) : 0;
        Sfo_int(nhfp, &buflen, "monst-eshk_length");
        if (buflen > 0) {
            Sfo_eshk(nhfp, ESHK(mtmp), "monst-eshk");
        }
        buflen = EMIN(mtmp) ? (int) sizeof (struct emin) : 0;
        Sfo_int(nhfp, &buflen, "monst-emin_length");
        if (buflen > 0) {
            Sfo_emin(nhfp, EMIN(mtmp), "monst-emin");
        }
        buflen = EDOG(mtmp) ? (int) sizeof (struct edog) : 0;
        Sfo_int(nhfp, &buflen, "monst-edog_length");
        if (buflen > 0) {
            /* we only store relative times in save and bones */
            moves_to_relative_time(&EDOG(mtmp)->droptime);
            moves_to_relative_time(&EDOG(mtmp)->hungrytime);
            Sfo_edog(nhfp, EDOG(mtmp), "monst-edog");
            relative_time_to_moves(&EDOG(mtmp)->droptime);
            relative_time_to_moves(&EDOG(mtmp)->hungrytime);
        }
        buflen = ERID(mtmp) ? (int) sizeof (struct erid) : 0;
        Sfo_int(nhfp, &buflen, "monst-erid_length");
        if (buflen > 0) {
            Sfo_erid(nhfp, ERID(mtmp), "monst-erid");
        }
        buflen = EBONES(mtmp) ? (int) sizeof (struct ebones) : 0;
        Sfo_int(nhfp, &buflen, "monst-ebones_length");
        if (buflen > 0) {
            Sfo_ebones(nhfp, EBONES(mtmp), "monst-ebones");
        }
        buflen = ERAC(mtmp) ? (int) sizeof (struct erac) : 0;
        Sfo_int(nhfp, &buflen, "monst-erac_length");
        if (buflen > 0) {
            Sfo_erac(nhfp, ERAC(mtmp), "monst-erac");
        }
        buflen = EMSP(mtmp) ? (int) sizeof (struct emsp) : 0;
        Sfo_int(nhfp, &buflen, "monst-emsp_length");
        if (buflen > 0) {
            Sfo_emsp(nhfp, EMSP(mtmp), "monst-emsp");
        }
        /* mcorpsenm is inline int rather than pointer to something,
           so doesn't need to be preceded by a length field */
        buflen = (int) MCORPSENM(mtmp);
        Sfo_int(nhfp, &buflen, "monst-mcorpsenm");
    }
}

staticfn void
savemonchn(NHFILE *nhfp, struct monst *mtmp)
{
    struct monst *mtmp2;
    int minusone = -1;

    while (mtmp) {
        mtmp2 = mtmp->nmon;
        if (update_file(nhfp)
            /* during idlecheckpoint, dmonsfree() intentionally does not run,
               so we need to skip the writing of any dead monsters; but
               keep the two that dmonsfree() keeps or revives: a dead vault
               guard parked until its corridor is gone and a defeated Ice
               Queen awaiting her revival (do_idlecheckpoint() waits out
               any other death still in progress) */
            && !(program_state.in_idlecheckpoint && DEADMONSTER(mtmp)
                 && !PARKEDMONSTER(mtmp) && !icequeen_pending(mtmp))) {
            mtmp->mnum = monsndx(mtmp->data);
            /* a defeated Ice Queen keeps her kit until dmonsfree()
               revives her */
            if (DEADMONSTER(mtmp) && mtmp->minvent
                && !icequeen_pending(mtmp))
                impossible("Dead monster still has minvent");
            if (mtmp->ispriest)
                forget_temple_entry(mtmp); /* EPRI() */
            savemon(nhfp, mtmp);
            if (mtmp->minvent)
                saveobjchn(nhfp, &mtmp->minvent);
        } else if (mtmp->minvent && release_data(nhfp)) {
            /* only freeing: release the inventory without writing it,
               or dealloc_monst() below would leak it */
            saveobjchn(nhfp, &mtmp->minvent);
        }
        if (release_data(nhfp)) {
            if (mtmp == svc.context.polearm.hitmon) {
                svc.context.polearm.m_id = mtmp->m_id;
                svc.context.polearm.hitmon = NULL;
            }
            if (mtmp == u.ustuck)
                u.ustuck_mid = u.ustuck->m_id;
            if (mtmp == u.usteed)
                u.usteed_mid = u.usteed->m_id;
            mtmp->nmon = NULL;  /* nmon saved into mtmp2 */
            dealloc_monst(mtmp);
        }
        mtmp = mtmp2;
    }
    if (update_file(nhfp)) {
        Sfo_int(nhfp, &minusone, "monst-monst_length");
    }
}

/* save traps; gf.ftrap is the only trap chain so 2nd arg is superfluous */
staticfn void
savetrapchn(NHFILE *nhfp, struct trap *trap)
{
    static struct trap zerotrap;
    struct trap *trap2;

    while (trap) {
        boolean use_relative = (program_state.restoring != REST_GSTATE
                                && trap->dst.dnum == u.uz.dnum);
        trap2 = trap->ntrap;
        if (use_relative)
            trap->dst.dlevel -= u.uz.dlevel; /* make it relative */
        if (update_file(nhfp)) {
            Sfo_trap(nhfp, trap, "trap");
        }
        if (use_relative)
            trap->dst.dlevel += u.uz.dlevel; /* reset back to absolute */
        if (trap->ammo)
            /* if update_file, this will save the ammo after the trap;
               if release_data, this will free the ammo before the trap
               itself is freed */
            saveobjchn(nhfp, &trap->ammo);
        if (release_data(nhfp))
            dealloc_trap(trap);
        trap = trap2;
    }
    if (update_file(nhfp)) {
        Sfo_trap(nhfp, &zerotrap, "trap");
    }
}

/* save all the fruit names and ID's; this is used only in saving whole games
 * (not levels) and in saving bones levels.  When saving a bones level,
 * we only want to save the fruits which exist on the bones level; the bones
 * level routine marks nonexistent fruits by making the fid negative.
 */
void
savefruitchn(NHFILE *nhfp)
{
    static struct fruit zerofruit;
    struct fruit *f2, *f1;

    f1 = gf.ffruit;
    while (f1) {
        f2 = f1->nextf;
        if (f1->fid >= 0 && update_file(nhfp)) {
            Sfo_fruit(nhfp, f1, "fruit");
        }
        if (release_data(nhfp))
            dealloc_fruit(f1);
        f1 = f2;
    }
    if (update_file(nhfp)) {
        Sfo_fruit(nhfp, &zerofruit, "fruit");
    }
    if (release_data(nhfp))
        gf.ffruit = 0;
}

/* save one mons[] template that changes during play: shambler_init()
   randomizes the shambling horror once per game, and setmangry() raises
   the Oracle's and Charon's speed for the rest of the game once they are
   angered; preserve them so the player gets the same monster back upon
   reload. Every field after the names and the const index is written -
   the same coverage as saving the struct minus its name pointers - so a
   future mutable field cannot silently desync save and restore. Bones
   never carry templates, so one game's angered Oracle cannot leak into
   another game. The slot index leads so a restore can tell the slots
   apart */
staticfn void
savemontemplate(NHFILE *nhfp, int pm)
{
    struct permonst *ptr = &mons[pm];
    int idx = pm;
    int i;

    if (!update_file(nhfp))
        return;
    Sfo_int(nhfp, &idx, "montemplate-idx");
    Sfo_char(nhfp, &ptr->mlet, "montemplate-mlet", 1);
    Sfo_schar(nhfp, &ptr->mlevel, "montemplate-mlevel");
    Sfo_schar(nhfp, &ptr->mmove, "montemplate-mmove");
    Sfo_schar(nhfp, &ptr->ac, "montemplate-ac");
    Sfo_schar(nhfp, &ptr->mr, "montemplate-mr");
    Sfo_schar(nhfp, &ptr->maligntyp, "montemplate-maligntyp");
    Sfo_ushort(nhfp, &ptr->geno, "montemplate-geno");
    for (i = 0; i < NATTK; i++) {
        Sfo_uchar(nhfp, &ptr->mattk[i].aatyp, "montemplate-mattk_aatyp");
        Sfo_uchar(nhfp, &ptr->mattk[i].adtyp, "montemplate-mattk_adtyp");
        Sfo_uchar(nhfp, &ptr->mattk[i].damn, "montemplate-mattk_damn");
        Sfo_uchar(nhfp, &ptr->mattk[i].damd, "montemplate-mattk_damd");
    }
    Sfo_unsigned(nhfp, &ptr->cwt, "montemplate-cwt");
    Sfo_ushort(nhfp, &ptr->cnutrit, "montemplate-cnutrit");
    Sfo_uchar(nhfp, &ptr->msound, "montemplate-msound");
    Sfo_uchar(nhfp, &ptr->msize, "montemplate-msize");
    Sfo_ulong(nhfp, &ptr->mresists, "montemplate-mresists");
    Sfo_uchar(nhfp, &ptr->mconveys, "montemplate-mconveys");
    Sfo_ulong(nhfp, &ptr->mflags1, "montemplate-mflags1");
    Sfo_ulong(nhfp, &ptr->mflags2, "montemplate-mflags2");
    Sfo_ushort(nhfp, &ptr->mflags3, "montemplate-mflags3");
    Sfo_ushort(nhfp, &ptr->mflags4, "montemplate-mflags4");
    Sfo_ulong(nhfp, &ptr->mhflags, "montemplate-mhflags");
    Sfo_uchar(nhfp, &ptr->difficulty, "montemplate-difficulty");
    Sfo_uchar(nhfp, &ptr->mcolor, "montemplate-mcolor");
}

staticfn void
savelevchn(NHFILE *nhfp)
{
    s_level *tmplev, *tmplev2;
    int cnt = 0;

    for (tmplev = svs.sp_levchn; tmplev; tmplev = tmplev->next)
        cnt++;
    if (update_file(nhfp)) {
        Sfo_int(nhfp, &cnt, "levchn-lev_count");
    }
    for (tmplev = svs.sp_levchn; tmplev; tmplev = tmplev2) {
        tmplev2 = tmplev->next;
        if (update_file(nhfp)) {
            Sfo_s_level(nhfp, tmplev, "levchn-s_level");
        }
        if (release_data(nhfp))
            free((genericptr_t) tmplev);
    }
    if (release_data(nhfp))
        svs.sp_levchn = 0;
}

/* write "name-role-race-gend-algn" into save file for menu-based restore;
   the first dash is actually stored as '\0' instead of '-' */
void
store_plname_in_file(NHFILE *nhfp)
{
    char hero[PL_NSIZ_PLUS]; /* [PL_NSIZ + 4*(1+3) + 1] */
    int plsiztmp = (int) sizeof hero;

    (void) memset((genericptr_t) hero, '\0', sizeof hero);
    /* augment svp.plname[]; the gender and alignment values reflect those
       in effect at time of saving rather than at start of game */
    Snprintf(hero, sizeof hero, "%s-%.3s-%.3s-%.3s-%.3s",
            svp.plname, gu.urole.filecode,
            gu.urace.filecode, genders[flags.female].filecode,
            aligns[u.ualign.type == A_NONE
                   ? 3 : 1 - u.ualign.type].filecode);
    /* replace "-role-race..." with "\0role-race..." so that we can include
       or exclude the role-&c suffix easily, without worrying about whether
       plname contains any dashes; but don't rely on snprintf() for this */
    hero[strlen(svp.plname)] = '\0';
    /* insert playmode into final slot of hero[];
       'D','X','-' are the same characters as are used for paniclog entries */
    assert(hero[PL_NSIZ_PLUS - 1 - 1] == '\0');
    hero[PL_NSIZ_PLUS - 1] = wizard ? 'D' : discover ? 'X' : '-';

    if (nhfp->structlevel)
        bufoff(nhfp->fd);  /* bwrite() before bufon() uses plain write() */
    Sfo_int(nhfp, &plsiztmp, "plname-size");
    Sfo_char(nhfp, hero, "plname", plsiztmp);
    if (nhfp->structlevel)
        bufon(nhfp->fd);
    return;
}

staticfn void
save_msghistory(NHFILE *nhfp)
{
    char *msg;
    int msgcount = 0;
    int minusone = -1, msglen;
    boolean init = TRUE;

    if (update_file(nhfp)) {
        /* ask window port for each message in sequence */
        while ((msg = getmsghistory(init)) != 0) {
            init = FALSE;
            msglen = (int) Strlen(msg);
            if (msglen < 1)
                continue;
            /* sanity: truncate if necessary (shouldn't happen);
               no need to modify msg[] since terminator isn't written */
            if (msglen > BUFSZ - 1)
                msglen = BUFSZ - 1;
            Sfo_int(nhfp, &msglen, "msghistory-length");
            Sfo_char(nhfp, msg, "msghistory-msg", msglen);
            ++msgcount;
        }
        Sfo_int(nhfp, &minusone, "msghistory-length");
    }
    debugpline1("Stored %d messages into savefile.", msgcount);
    /* note: we don't attempt to handle release_data() here */
}

/* messages the player couldn't see because of the hangup that is making
   this save; in the same format as the message history */
staticfn void
save_hup_lines(NHFILE *nhfp)
{
    int i, msglen, minusone = -1;

    if (update_file(nhfp)) {
        for (i = 0; i < gh.hup_line_count; ++i) {
            msglen = (int) Strlen(gh.hup_lines[i]);
            Sfo_int(nhfp, &msglen, "hup_line-length");
            Sfo_char(nhfp, gh.hup_lines[i], "hup_line-msg", msglen);
        }
        Sfo_int(nhfp, &minusone, "hup_line-length");
    }
}

/* also called by prscore(); this probably belongs in dungeon.c... */
void
free_dungeons(void)
{
#ifdef FREE_ALL_MEMORY
    NHFILE *tnhfp = get_freeing_nhfile();

    savelevchn(tnhfp);
    save_dungeon(tnhfp, FALSE, TRUE);
    free_luathemes(all_themes);
    close_nhfile(tnhfp);
#endif
    return;
}

extern int options_set_window_colors_flag; /* options.c */

/* free a lot of allocated memory which is ordinarily freed during save */
void
freedynamicdata(void)
{
    NHFILE *tnhfp = get_freeing_nhfile();

#if defined(UNIX) && defined(MAIL)
    free_maildata();
#endif
    free_menu_coloring();
    free_invbuf();           /* let_to_name (invent.c) */
    free_youbuf();           /* You_buf,&c (pline.c) */
    free_hup_lines();        /* told by now or in the save file (pline.c) */
    msgtype_free();
    savedsym_free();
    tmp_at(DISP_FREEMEM, 0); /* temporary display effects */
    purge_all_custom_entries();
#ifdef FREE_ALL_MEMORY
#define free_current_level() savelev(tnhfp, -1)
#define freeobjchn(X) (saveobjchn(tnhfp, &X), X = 0)
#define freemonchn(X) (savemonchn(tnhfp, X), X = 0)
#define freefruitchn() savefruitchn(tnhfp)
#define freenames() savenames(tnhfp)
#define free_killers() save_killers(tnhfp)
#define free_oracles() save_oracles(tnhfp)
#define free_waterlevel() save_waterlevel(tnhfp)
#define free_timers(R) save_timers(tnhfp, R)
#define free_light_sources(R) save_light_sources(tnhfp, R)
#define free_animals() mon_animal_list(FALSE)
#define discard_gamelog() save_gamelog(tnhfp);

    /* move-specific data */
    dmonsfree(); /* release dead monsters */
    /* dobjsfree(); // handled below */
    alloc_itermonarr(0U); /* a request of 0 releases existing allocation */

    /* level-specific data */
    done_object_cleanup(); /* maybe force some OBJ_FREE items onto map */
    free_current_level();

    /* game-state data [ought to reorganize savegamestate() to handle this] */
    free_killers();
    free_timers(RANGE_GLOBAL);
    free_light_sources(RANGE_GLOBAL);
    freeobjchn(gi.invent);
    freeobjchn(gm.mchest);
    freeobjchn(gm.migrating_objs);
    freemonchn(gm.migrating_mons);
    freemonchn(gm.mydogs); /* ascension or dungeon escape */
    /* freelevchn();  --  [folded into free_dungeons()] */
    free_animals();
    free_oracles();
    freefruitchn();
    freenames();
    free_waterlevel();
    free_dungeons();
    free_CapMons();
    free_rect();
    freeroleoptvals(); /* saveoptvals(&tnhfp) */
    cmdq_clear(CQ_CANNED);
    cmdq_clear(CQ_REPEAT);
    cmdbind_freeall();
    free_tutorial(); /* (only needed if quitting while in tutorial) */
    wish_history_flush();

    /* per-turn data, but might get added to when freeing other stuff */
    dobjsfree(); /* really free deleted objects */

    /* some pointers in iflags */
    if (iflags.wc_font_map)
        free((genericptr_t) iflags.wc_font_map), iflags.wc_font_map = 0;
    if (iflags.wc_font_message)
        free((genericptr_t) iflags.wc_font_message),
        iflags.wc_font_message = 0;
    if (iflags.wc_font_text)
        free((genericptr_t) iflags.wc_font_text), iflags.wc_font_text = 0;
    if (iflags.wc_font_menu)
        free((genericptr_t) iflags.wc_font_menu), iflags.wc_font_menu = 0;
    if (iflags.wc_font_status)
        free((genericptr_t) iflags.wc_font_status), iflags.wc_font_status = 0;
    if (iflags.wc_tile_file)
        free((genericptr_t) iflags.wc_tile_file), iflags.wc_tile_file = 0;
    free_autopickup_exceptions();

    /* miscellaneous */
    /* free_pickinv_cache();  --  now done from really_done()... */
    free_symsets();
    if (gc.cmdline_rcfile)
        free((genericptr_t) gc.cmdline_rcfile), gc.cmdline_rcfile = 0;
#ifdef USER_SOUNDS
    release_sound_mappings();
#endif
#ifdef DUMPLOG_CORE
    dumplogfreemessages();
#endif
    discard_gamelog();
    release_runtime_info(); /* build-time options and version stuff */
    free_convert_filenames();
#endif /* FREE_ALL_MEMORY */
    free_nhuuid();

    if (VIA_WINDOWPORT())
        status_finish();
#if defined(DUMPLOG) || defined(DUMPHTML)
    dumplogfreemessages();
#endif

    if (options_set_window_colors_flag)
        options_free_window_colors();

    if (glyphname_hash_indices_loaded())
        empty_glyphname_hash_indices();

    if (tnhfp) {
        close_nhfile(tnhfp);
        tnhfp = 0;
    }

    /* last, because it frees data that might be used by panic() to provide
       feedback to the user; conceivably other freeing might trigger panic */
    sysopt_release(); /* SYSCF strings */
}

/*save.c*/
