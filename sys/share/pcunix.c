/* $NHDT-Header: NetHack 5.0 pcunix.c 2026/04/26_14:47:48 NetHack-5.0:1.55 $ */
/* Copyright (c) Stichting Mathematisch Centrum, Amsterdam, 1985. */
/*-Copyright (c) Michael Allison, 2006. */
/* NetHack may be freely redistributed.  See license for details. */

/* This file collects some Unix dependencies; pager.c contains some more */

#include "hack.h"
#include "wintty.h"

#include <sys/stat.h>
#if defined(MSDOS) || defined(PC_LOCKING)
#include <errno.h>
#endif

#if defined(MSDOS)
extern char orgdir[];
#endif

#if defined(TTY_GRAPHICS)
extern void backsp(void);
extern void term_clear_screen(void);
#endif

#if 0
static struct stat buf;
#endif

#ifdef WANT_GETHDATE
static struct stat hbuf;
#endif

#if defined(PC_LOCKING)
static int eraseoldlocks(void);

static int
eraseoldlocks(void)
{
    int i;

    /* cannot use maxledgerno() here, because we need to find a lock name
     * before starting everything (including the dungeon initialization
     * that sets astral_level, needed for maxledgerno()) up
     */
    for (i = 1; i <= MAXDUNGEON * MAXLEVEL + 1; i++) {
        /* try to remove all */
        set_levelfile_name(gl.lock, i);
        (void) unlink(fqname(gl.lock, LEVELPREFIX, 0));
    }
    tidy_levelfiles();
    set_levelfile_name(gl.lock, 0);
#ifdef HOLD_LOCKFILE_OPEN
    really_close();
#endif
    if (unlink(fqname(gl.lock, LEVELPREFIX, 0)))
        return 0; /* cannot remove it */
    return (1);   /* success! */
}

void
getlock(void)
{
    int fd, c;
#ifndef AMIGA
    int ci, ct;
#endif
    int fcmask = FCMASK;
#ifndef SELF_RECOVER
    char tbuf[BUFSZ];
#elif !defined(AMIGA)
    static const char old_game_prompt[]
        = "Old game in progress.  Recover [y], destroy [d], or quit [n]?";
#endif
    const char *fq_lock;
#if defined(MSDOS) && defined(NO_TERMS)
    int grmode = iflags.grmode;
#endif
    /* we ignore QUIT and INT at this point */
    if (!lock_file(HLOCK, LOCKPREFIX, 10)) {
        wait_synch();
#if defined(CHDIR) && !defined(NOCWD_ASSUMPTIONS)
        chdirx(orgdir, 0);
#endif
        error("Quitting.");
    }

    /* regularize(lock); */ /* already done in pcmain */
#ifndef SELF_RECOVER
    Sprintf(tbuf, "%s", fqname(gl.lock, LEVELPREFIX, 0));
#endif
    find_levelfile0(); /* puts level 0 into gl.lock as well */
    set_levelfile_name(gl.lock, 0);
    fq_lock = fqname(gl.lock, LEVELPREFIX, 1);
    if ((fd = open(fq_lock, 0)) == -1) {
        if (errno == ENOENT)
            goto gotlock; /* no such file */
#if defined(CHDIR) && !defined(NOCWD_ASSUMPTIONS)
        chdirx(orgdir, 0);
#endif
        perror(fq_lock);
        unlock_file(HLOCK);
        error("Cannot open %s", fq_lock);
    }

    (void) nhclose(fd);

#ifdef AMIGA
    c = amii_ask_old_game();
#else
    if (iflags.window_inited) {
#ifdef SELF_RECOVER
        c = yn_function(old_game_prompt, "ydn", 'n', FALSE);
#else
        pline("There is already a game in progress under your name.");
        pline("You may be able to use \"recover %s\" to get it back.\n",
              tbuf);
        c = y_n("Do you want to destroy the old game?") == 'y' ? 'd' : 'n';
#endif
    } else {
#if defined(MSDOS) && defined(NO_TERMS)
        grmode = iflags.grmode;
        if (grmode)
            gr_finish();
#endif
        c = 'n';
        ct = 0;
#ifdef SELF_RECOVER
        msmsg("%s [ydn] ", old_game_prompt);
#else
        msmsg("\nThere is already a game in progress under your name.\n");
        msmsg("If this is unexpected, you may be able to use \n");
        msmsg("\"recover %s\" to get it back.", tbuf);
        msmsg("\nDo you want to destroy the old game? [yn] ");
#endif
        while ((ci = nhgetch()) != '\n' && ci != '\r') {
            if (ct > 0) {
                msmsg("\b \b");
                ct = 0;
                c = 'n';
            }
            if (ci > 0 && strchr("yYdDnN", ci)) {
                ct = 1;
                c = ci;
                msmsg("%c", c);
            }
        }
#ifndef SELF_RECOVER
        /* here y means to destroy it */
        c = (c == 'y' || c == 'Y') ? 'd' : 'n';
#endif
    }
#endif /* !AMIGA */
    if (c == 'd' || c == 'D') {
        if (eraseoldlocks()) {
            goto gotlock;
        } else {
            unlock_file(HLOCK);
#if defined(CHDIR) && !defined(NOCWD_ASSUMPTIONS)
            chdirx(orgdir, 0);
#endif
            error("Couldn't destroy old game.");
        }
#ifdef SELF_RECOVER
    } else if (c == 'y' || c == 'Y') {
        if (recover_savefile()) {
#if defined(TTY_GRAPHICS)
            if (WINDOWPORT(tty))
                term_clear_screen(); /* display gets fouled up otherwise */
#endif
            goto gotlock;
        } else {
            unlock_file(HLOCK);
#if defined(CHDIR) && !defined(NOCWD_ASSUMPTIONS)
            chdirx(orgdir, 0);
#endif
            error("Couldn't recover old game.");
        }
#endif /*SELF_RECOVER*/
    } else {
        unlock_file(HLOCK);
#if defined(CHDIR) && !defined(NOCWD_ASSUMPTIONS)
        chdirx(orgdir, 0);
#endif
#ifdef AMIGA
        /* that was the "Quit" button; error() would raise an alert */
        exit_nhwindows((char *) 0);
        nh_terminate(EXIT_SUCCESS);
#else
        error("%s", "Cannot start a new game.");
#endif
    }

gotlock:
    set_levelfile_name(gl.lock, 0); /* the old game's levels were in there */
    fq_lock = fqname(gl.lock, LEVELPREFIX, 1);
    fd = creat(fq_lock, fcmask);
    unlock_file(HLOCK);
    if (fd == -1) {
#if defined(CHDIR) && !defined(NOCWD_ASSUMPTIONS)
        chdirx(orgdir, 0);
#endif
        error("cannot creat file (%s.)", fq_lock);
    } else {
        if (write(fd, (char *) &svh.hackpid, sizeof(svh.hackpid))
            != sizeof(svh.hackpid)) {
#if defined(CHDIR) && !defined(NOCWD_ASSUMPTIONS)
            chdirx(orgdir, 0);
#endif
            error("cannot write lock (%s)", fq_lock);
        }
        if (nhclose(fd) == -1) {
#if defined(CHDIR) && !defined(NOCWD_ASSUMPTIONS)
            chdirx(orgdir, 0);
#endif
            error("cannot close lock (%s)", fq_lock);
        }
    }
#if defined(MSDOS) && defined(NO_TERMS)
    if (grmode)
        gr_init();
#endif
}
#endif /* PC_LOCKING */

#ifndef AMIGA /* it has one of its own */
void
regularize(char *s)
/*
 * normalize file name - we don't like .'s, /'s, spaces, and
 * lots of other things
 */
{
    char *lp;

    for (lp = s; *lp; lp++)
        if (*lp <= ' ' || *lp == '"' || (*lp >= '*' && *lp <= ',')
            || *lp == '.' || *lp == '/' || (*lp >= ':' && *lp <= '?') ||
#ifdef OS2
            *lp == '&' || *lp == '(' || *lp == ')' ||
#endif
            *lp == '|' || *lp >= 127 || (*lp >= '[' && *lp <= ']'))
            *lp = '_';
}
#endif /* !AMIGA */

#ifdef __EMX__
void
seteuid(int i)
{
    ;
}
#endif
