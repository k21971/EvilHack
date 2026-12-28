/* $NHDT-Header: NetHack 5.0 unixunix.c 2026/05/15_20:40:34 NetHack-5.0:1.52 $ */
/* Copyright (c) Stichting Mathematisch Centrum, Amsterdam, 1985. */
/*-Copyright (c) Kenneth Lorber, Kensington, Maryland, 2015. */
/* NetHack may be freely redistributed.  See license for details. */

/* This file collects some Unix dependencies */

#include "hack.h" /* mainly for strchr() which depends on BSD */

#include <errno.h>
#include <sys/stat.h>
#if defined(NO_FILE_LINKS) || defined(SUNOS4) || defined(POSIX_TYPES)
#include <fcntl.h>
#endif
#include <signal.h>

static int veryold(int);
static int eraseoldlocks(void);
static void tidy_cut_off(boolean);
static boolean restore_again(void);

#ifdef _M_UNIX
extern void sco_mapon(void);
extern void sco_mapoff(void);
#endif
#ifdef __linux__
extern void linux_mapon(void);
extern void linux_mapoff(void);
#endif

#ifndef NHSTDC
extern int errno;
#endif

static struct stat buf;

/* see whether we should throw away this xlock file;
   if yes, close it, otherwise leave it open */
static int
veryold(int fd)
{
    time_t date;

    if (fstat(fd, &buf))
        return 0; /* cannot get status */
#ifndef INSURANCE
    if (buf.st_size != sizeof (int))
        return 0; /* not an xlock file */
#endif
    /* a file that bears the hero's name and has a game in it is never too
       old: only the player can say whether it is still wanted. Where the
       names are letters it can't be known whose game that is, and too many
       of them would keep everybody out */
    if (!gl.locknum && buf.st_size > (off_t) sizeof (int))
        return 0;
    /* where the system reports no file dates, a game cut off a minute ago
       would look decades old; only a lock without a game in it (just the
       pid, or not even that) can go unasked there */
    if (!buf.st_mtime)
        return buf.st_size <= (off_t) sizeof (int);
#if defined(BSD) && !defined(POSIX_TYPES)
    (void) time((long *) (&date));
#else
    (void) time(&date);
#endif
    if (date - buf.st_mtime < 3L * 24L * 60L * 60L) { /* recent */
        int lockedpid; /* should be the same size as hackpid */

        if (read(fd, (genericptr_t) &lockedpid, sizeof lockedpid)
            != sizeof lockedpid)
            /* strange ... */
            return 0;

/* From: Rick Adams <seismo!rick> */
/* This will work on 4.1cbsd, 4.2bsd and system 3? & 5. */
/* It will do nothing on V7 or 4.1bsd. */
#ifndef NETWORK
        /* It will do a VERY BAD THING if the playground is shared
           by more than one machine! -pem */
        if (!(kill(lockedpid, 0) == -1 && errno == ESRCH))
#endif
            return 0;
    }
    /* this used to close the file upon success, leave it open upon failure;
       that was supposed to simplify the caller's usage but ended up making
       that be more complicated; always leave the file open so that caller
       can close it unconditionally */
    /*(void) close(fd);*/
    return 1;
}

static int
eraseoldlocks(void)
{
#ifndef CROSS_TO_3DS
    int i;
#endif

#if defined(HANGUPHANDLING)
    program_state.preserve_locks = 0; /* not required but shows intent */
    /* cannot use maxledgerno() here, because we need to find a lock name
     * before starting everything (including the dungeon initialization
     * that sets astral_level, needed for maxledgerno()) up
     */
#endif
#ifdef CROSS_TO_3DS
    nh3ds_erase_levels(); /* removing a file that isn't there is slow */
#else
    for (i = 1; i <= MAXDUNGEON * MAXLEVEL + 1; i++) {
        /* try to remove all */
        set_levelfile_name(gl.lock, i);
        (void) unlink(fqname(gl.lock, LEVELPREFIX, 0));
    }
#endif
    set_levelfile_name(gl.lock, 0);
    if (unlink(fqname(gl.lock, LEVELPREFIX, 0)))
        return 0; /* cannot remove it */
    return 1;     /* success! */
}

/* the lock file is ours: clear away what a write that was cut off has left,
   and if a restore was cut off, give back the save file, which main() makes
   unreadable for as long as that takes */
static void
tidy_cut_off(boolean destroyed) /* the player didn't want the old game */
{
    char newname[BUFSZ];
    const char *fq_save;
#ifndef CROSS_TO_3DS
    int i;
#endif

    nhUse(destroyed); /* without SELF_RECOVER 'y' is the only way on */
#ifndef CROSS_TO_3DS /* that one does it when it starts */
    for (i = 0; i <= MAXDUNGEON * MAXLEVEL + 1; i++) {
        set_levelfile_name(gl.lock, i);
        Snprintf(newname, sizeof newname, "%s%s", gl.lock, NEWFILE_SUFFIX);
        (void) unlink(fqname(newname, LEVELPREFIX, 1));
    }
    set_levelfile_name(gl.lock, 0);
#endif
    set_savefile_name(TRUE);
    fq_save = fqname(gs.SAVEF, SAVEPREFIX, 1);
    if (!gl.locknum) {
        /* a save, a panic save (see set_error_savefile()), and either one
           while it was being compressed */
        static const char *const cut_off[] = {
            "", ".e",
#ifdef COMPRESS_EXTENSION
            COMPRESS_EXTENSION, (".e" COMPRESS_EXTENSION),
#endif
        };
        int j;

        for (j = 0; j < SIZE(cut_off); j++) {
            Snprintf(newname, sizeof newname, "%s%s%s", gs.SAVEF, cut_off[j],
                     NEWFILE_SUFFIX);
            (void) unlink(fqname(newname, SAVEPREFIX, 2));
        }
        if (!stat(fq_save, &buf) && !(buf.st_mode & 0777)) {
#ifdef SELF_RECOVER
            if (destroyed) /* that is the game in question */
                (void) unlink(fq_save);
            else
#endif
                (void) chmod(fq_save, FCMASK);
        }
    } else if (!stat(fq_save, &buf) && !(buf.st_mode & 0777)) {
        /* several games may be going on under this name; without asking, a
           new one would begin here and replace the save in the end */
        if (!restore_again()) {
            delete_levelfile(0); /* the lock */
            error("%s", "Your saved game is still there.");
        }
        (void) chmod(fq_save, FCMASK);
    }
}

/* a save file is unreadable, because a restore is under way or was cut off;
   only the player can know which of the two */
static boolean
restore_again(void)
{
    static const char restore_prompt[] =
        "A restore of your saved game didn't finish.  Start it again?";
    int c;

    if (iflags.window_inited)
        return (boolean) (y_n(restore_prompt) == 'y');
    (void) raw_printf("\n%s [yn] ", restore_prompt);
    (void) fflush(stdout);
    do {
        c = getchar();
    } while (!strchr("yYnN", c) && c != EOF);
    return (boolean) (c == 'y' || c == 'Y');
}

void
getlock(void)
{
#ifndef SELF_RECOVER
    static const char destroy_old_game_prompt[] =
    "There is already a game in progress under your name.  Destroy old game?";
#endif
    int i = 0, fd, c, too_old;
    const char *fq_lock;
    struct stat asked;
    boolean destroyed = FALSE;
#ifdef SELF_RECOVER
    boolean recovered = FALSE;
#endif

#ifdef TTY_GRAPHICS
    /* idea from rpick%ucqais@uccba.uc.edu
     * prevent automated rerolling of characters
     * test input (fd0) so that tee'ing output to get a screen dump still
     * works
     * also incidentally prevents development of any hack-o-matic programs
     */
    /* added check for window-system type -dlc */
    if (!strcmp(windowprocs.name, "tty"))
        if (!isatty(0))
            error("You must play from a terminal.");
#endif

    /* we ignore QUIT and INT at this point */
    if (!lock_file(HLOCK, LOCKPREFIX, 10)) {
        wait_synch();
        error("%s", "");
    }

    /* default value of gl.lock[] is "1lock" where '1' gets changed to
       'a','b',&c below; override the default and use <uid><charname>
       if we aren't restricting the number of simultaneous games */
    if (!gl.locknum)
        Sprintf(gl.lock, "%u%s", (unsigned) getuid(), svp.plname);

    regularize(gl.lock);
    set_levelfile_name(gl.lock, 0);

    if (gl.locknum) {
        if (gl.locknum > 25)
            gl.locknum = 25;

        do {
            gl.lock[0] = 'a' + i++;
            fq_lock = fqname(gl.lock, LEVELPREFIX, 0);

            if ((fd = open(fq_lock, 0)) == -1) {
                if (errno == ENOENT)
                    goto gotlock; /* no such file */
                perror(fq_lock);
                unlock_file(HLOCK);
                error("Cannot open %s", fq_lock);
            }

            /* veryold() no longer conditionally closes fd */
            too_old = veryold(fd);
            (void) close(fd);
            if (too_old && eraseoldlocks())
                goto gotlock;
        } while (i < gl.locknum);

        unlock_file(HLOCK);
        error("Too many hacks running now.");
    } else {
        fq_lock = fqname(gl.lock, LEVELPREFIX, 0);
        if ((fd = open(fq_lock, 0)) == -1) {
            if (errno == ENOENT)
                goto gotlock; /* no such file */
            perror(fq_lock);
            unlock_file(HLOCK);
            error("Cannot open %s", fq_lock);
        }

        /* veryold() no longer conditionally closes fd */
        too_old = veryold(fd);
        (void) close(fd);
        if (too_old && eraseoldlocks())
            goto gotlock;

        asked = buf; /* the file in question, from veryold() */
        /* drop the "perm" lock while the user decides */
        unlock_file(HLOCK);
        if (iflags.window_inited) {
#ifdef SELF_RECOVER
            c = yn_function(
             "Old game in progress. Destroy [y], Recover [r], or Cancel [n]?",
                            "ynr", 'n', FALSE);
#else
            /* this is a candidate for paranoid_confirmation */
            c = y_n(destroy_old_game_prompt);
#endif
        } else {
#ifdef SELF_RECOVER
            (void) raw_printf(
        "\nThere is already a game in progress under your name.  Do what?\n");
            (void) raw_printf("\n  y - Destroy old game");
            (void) raw_printf("\n  r - Try to recover it");
            (void) raw_printf("\n  n - Cancel");
            (void) raw_printf("\n\n  => ");
            (void) fflush(stdout);
            do {
                c = getchar();
            } while (!strchr("rRyYnN", c) && c != -1);
#else
            (void) raw_printf("\n%s [yn] ", destroy_old_game_prompt);
            (void) fflush(stdout);
            if ((c = getchar()) != EOF) {
                int tmp;

                (void) putchar(c);
                (void) fflush(stdout);
                while ((tmp = getchar()) != '\n' && tmp != EOF)
                    ; /* eat rest of line and newline */
            }
#endif
        }
        /* take "perm" back: the old files go and the new lock file is made
           under it, and each unlock_file() below releases it once */
        if (!lock_file(HLOCK, LOCKPREFIX, 10)) {
            wait_synch();
            error("%s", "");
        }
        fq_lock = fqname(gl.lock, LEVELPREFIX, 0); /* lock_file() used it */
        /* another start under this name may have been asked as well and have
           been answered first; the files are that game's now */
        if (c != 'n' && c != 'N'
            && (stat(fq_lock, &buf) || buf.st_ino != asked.st_ino
                || buf.st_mtime != asked.st_mtime
                || buf.st_size != asked.st_size)) {
            unlock_file(HLOCK);
            error("Someone else has picked up that game meanwhile.");
        }
#ifdef SELF_RECOVER
        if (c == 'r' || c == 'R') {
            if (recover_savefile() && program_state.in_self_recover) {
                recovered = TRUE;
                set_levelfile_name(gl.lock, 0);
                fq_lock = fqname(gl.lock, LEVELPREFIX, 0);
                goto gotlock;
            } else {
                unlock_file(HLOCK);
                if (iflags.window_inited)
                    wait_synch(); /* recover_savefile() has said why */
                error("Couldn't recover old game.");
            }
        } else
#endif
        if (c == 'y' || c == 'Y') {
            if (eraseoldlocks()) {
                destroyed = TRUE;
                goto gotlock;
            } else {
                unlock_file(HLOCK);
                error("Couldn't destroy old game.");
            }
        } else {
            unlock_file(HLOCK);
            error("%s", "");
        }
    }

 gotlock:
    fd = creat(fq_lock, FCMASK);
    unlock_file(HLOCK);
    if (fd == -1) {
        error("cannot creat lock file (%s).", fq_lock);
        /*NOTREACHED*/
    } else {
        if (write(fd, (genericptr_t) &svh.hackpid, sizeof svh.hackpid)
            != sizeof svh.hackpid) {
            error("cannot write lock (%s)", fq_lock);
            /*NOTREACHED*/
        }
        if (close(fd) == -1) {
            error("cannot close lock (%s)", fq_lock);
            /*NOTREACHED*/
        }
    }
    tidy_cut_off(destroyed);
#ifdef SELF_RECOVER
    /* only now that the lock file is back: the --More-- waits on the
       player, and another start under this name must not slip in */
    if (recovered) {
        static const char recovered_msg[] =
            "Automatic recovery of game successful!";

        if (iflags.window_inited) {
            pline("%s", recovered_msg);
            /* --More--; the welcome back would replace it unseen */
            display_nhwindow(WIN_MESSAGE, TRUE);
        } else {
            raw_print(recovered_msg);
        }
    }
#endif
}

/* normalize file name - we don't like .'s, /'s, spaces */
void
regularize(char *s)
{
    char *lp;

    while ((lp = strchr(s, '.')) != 0 || (lp = strchr(s, '/')) != 0
           || (lp = strchr(s, ' ')) != 0)
        *lp = '_';
#ifdef CROSS_TO_3DS
    /* and a FAT file system doesn't like these */
    while ((lp = strpbrk(s, "\"*:<>?\\|")) != 0)
        *lp = '_';
#endif
#if defined(SYSV) && !defined(AIX_31) && !defined(SVR4) && !defined(LINUX) \
    && !defined(__APPLE__)
/* avoid problems with 14 character file name limit */
#ifdef COMPRESS
    /* leave room for .e from error and .Z from compress appended to
     * save files */
    {
#ifdef COMPRESS_EXTENSION
        int i = 12 - strlen(COMPRESS_EXTENSION);
#else
        int i = 10; /* should never happen... */
#endif
        if (strlen(s) > i)
            s[i] = '\0';
    }
#else
    if (strlen(s) > 11)
        /* leave room for .nn appended to level files */
        s[11] = '\0';
#endif
#endif
}

#if defined(TIMED_DELAY) && !defined(msleep) && defined(SYSV)
#include <poll.h>

void
msleep(unsigned msec) /* milliseconds */
{
    struct pollfd unused;
    int msecs = msec; /* poll API is signed */

    if (msecs < 0)
        msecs = 0; /* avoid infinite sleep */
    (void) poll(&unused, (unsigned long) 0, msecs);
}
#endif /* TIMED_DELAY for SYSV */

#ifdef SHELL
int
dosh(void)
{
    char *str;

#ifdef SYSCF
    if (!sysopt.shellers || !sysopt.shellers[0]
        || !check_user_string(sysopt.shellers)) {
        /* FIXME: should no longer assume a particular command keystroke */
        Norep("Unavailable command '!'.");
        return 0;
    }
#endif
    if (child(0)) {
        if ((str = getenv("SHELL")) != (char *) 0)
            (void) execl(str, str, (char *) 0);
        else
            (void) execl("/bin/sh", "sh", (char *) 0);
        raw_print("sh: cannot execute.");
        _exit(EXIT_FAILURE); /* forked child */
    }
    return 0;
}
#endif /* SHELL */

#if defined(SHELL) || defined(DEF_PAGER) || defined(DEF_MAILREADER)
int
child(int wt)
{
    int f;

    suspend_nhwindows((char *) 0); /* also calls end_screen() */
#ifdef _M_UNIX
    sco_mapon();
#endif
#ifdef __linux__
    linux_mapon();
#endif
    if ((f = fork()) == 0) { /* child */
#ifdef CHDIR
        const char *home = getenv("HOME");
#endif
        if (!nh_surrender_privs()) {
            _exit(EXIT_FAILURE);  /* no atexit/window-port teardown */
        }
#ifdef CHDIR
        if (home && chdir(home) == -1) {
            /* not fatal: the child starts in the playground */
        }
#endif
        return 1;
    }
    if (f == -1) { /* cannot fork */
        pline("Fork failed.  Try again.");
        return 0;
    }
    /* fork succeeded; wait for child to exit */
#ifndef NO_SIGNAL
    (void) signal(SIGINT, SIG_IGN);
    (void) signal(SIGQUIT, SIG_IGN);
#endif
    (void) wait((int *) 0);
#ifdef _M_UNIX
    sco_mapoff();
#endif
#ifdef __linux__
    linux_mapoff();
#endif
#ifndef NO_SIGNAL
    (void) signal(SIGINT, (SIG_RET_TYPE) done1);
    if (wizard)
        (void) signal(SIGQUIT, SIG_DFL);
#endif
    if (wt) {
        raw_print("");
        wait_synch();
    }
    resume_nhwindows();
    return 0;
}
#endif /* SHELL || DEF_PAGER || DEF_MAILREADER */

#ifdef GETRES_SUPPORT

extern int nh_getresuid(uid_t *, uid_t *, uid_t *);
extern uid_t nh_getuid(void);
extern uid_t nh_geteuid(void);
extern int nh_getresgid(gid_t *, gid_t *, gid_t *);
extern gid_t nh_getgid(void);
extern gid_t nh_getegid(void);

/* the following several functions assume __STDC__ where parentheses
   around the name of a function-like macro prevent macro expansion */

int (getresuid)(uid_t *ruid, *euid, *suid)
{
    return nh_getresuid(ruid, euid, suid);
}

uid_t (getuid)(void)
{
    return nh_getuid();
}

uid_t (geteuid)(void)
{
    return nh_geteuid();
}

int (getresgid)(gid_t *rgid, *egid, *sgid)
{
    return nh_getresgid(rgid, egid, sgid);
}

gid_t (getgid)(void)
{
    return nh_getgid();
}

gid_t (getegid)(void)
{
    return nh_getegid();
}

#endif /* GETRES_SUPPORT */

/* XXX should be ifdef PANICTRACE_GDB, but there's no such symbol yet */
#ifdef PANICTRACE
boolean
file_exists(const char *path)
{
    struct stat sb;

    /* Just see if it's there - trying to figure out if we can actually
     * execute it in all cases is too hard - we really just want to
     * catch typos in SYSCF.
     */
    if (stat(path, &sb)) {
        return FALSE;
    }
    return TRUE;
}
#endif

/*unixunix.c*/
