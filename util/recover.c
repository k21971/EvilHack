/* $NHDT-Header: NetHack 5.0 recover.c 2026/06/20_22:26:43 NetHack-5.0:1.44 $ */
/* Copyright (c) Janet Walz, 1992.                                */
/* NetHack may be freely redistributed.  See license for details. */

/*
 *  Utility for reconstructing NetHack save file from a set of individual
 *  level files.  Requires that the `checkpoint' option be enabled at the
 *  time NetHack creates those level files.
 */
#ifdef WIN32
#include <errno.h>
#include "win32api.h"
#endif

#define RECOVER_C

#include "config.h"
/* config.h decides what the system headers declare, so it comes first */
#include <errno.h>
#include "hacklib.h"

#include "artifact.h"
#include "rect.h"
#include "dungeon.h"
#include "hack.h"

#if !defined(O_WRONLY) && !defined(LSC) && !defined(AZTEC_C)
#include <fcntl.h>
#endif

#ifdef VMS
extern int vms_creat(const char *, unsigned);
extern int vms_open(const char *, int, unsigned);
#endif /* VMS */

#ifndef nhUse
#define nhUse(arg) (void)(arg)
#endif

/* copy_bytes() has been moved to hacklib */

int restore_savefile(char *);
void set_levelfile_name(int);
int open_levelfile(int);
int create_savefile(void);
static boolean finish_savefile(int, boolean);
static boolean empty_file(int);
#ifdef WRITE_BESIDE
static boolean replace_file(const char *, const char *);
static boolean finish_levelfiles(void);
#endif
extern boolean nh_surrender_privs(void);

extern int get_critical_size_count(void);
extern uchar cscbuf[];

#ifndef WIN_CE
#define Fprintf (void) fprintf
#else
#define Fprintf (void) nhce_message
static void nhce_message(FILE *, const char *, ...);
#endif

#define Close (void) close


#if 0
#ifdef UNIX
#define SAVESIZE (PL_NSIZ + 13) /* save/99999player.e */
#else
#ifdef VMS
#define SAVESIZE (PL_NSIZ + 22) /* [.save]<uid>player.e;1 */
#else
#ifdef WIN32
#define SAVESIZE (PL_NSIZ + 40) /* username-player.EvilHack-saved-game */
#else
#define SAVESIZE FILENAME /* from macconf.h or pcconf.h */
#endif
#endif
#endif
#endif

/* This needs to match NetHack itself */

#define INDEXT ".xxxxxx"           /* largest indicator suffix */
#define INDSIZE sizeof(INDEXT)

#if defined(UNIX) || defined(__BEOS__)
#define SAVEX "save/99999.e"
#ifndef SAVE_EXTENSION
#define SAVE_EXTENSION ""
#endif
#else /* UNIX || __BEOS__ */
#ifdef VMS
#define SAVEX "[.save]nnnnn.e;1"
#ifndef SAVE_EXTENSION
#define SAVE_EXTENSION ""
#endif
#else /* VMS */
#if defined(WIN32) || defined(MICRO)
#define SAVEX ""
#if !defined(SAVE_EXTENSION)
#ifdef MICRO
#define SAVE_EXTENSION ".svh"
#endif
#ifdef WIN32
#define SAVE_EXTENSION ".EvilHack-saved-game"
#endif
#endif /* !SAVE_EXTENSION */
#endif /* WIN32 || MICRO */
#endif /* else !VMS */
#endif /* else !(UNIX || __BEOS__) */

#ifndef SAVE_EXTENSION
#define SAVE_EXTENSION ""
#endif

#ifdef MICRO
#define SAVESIZE FILENAME
#else
#define SAVESIZE (PL_NSIZ + sizeof(SAVEX) + sizeof(SAVE_EXTENSION) + INDSIZE)
#endif

#if defined(EXEPATH)
char *exepath(char *);
#endif

#if defined(__BORLANDC__) && !defined(_WIN32)
extern unsigned _stklen = STKSIZ;
#endif
char savename[SAVESIZE]; /* holds relative path of save file from playground */

DISABLE_WARNING_UNREACHABLE_CODE

int
main(int argc, char *argv[])
{
    int argno, status = EXIT_SUCCESS;
    const char *dir = (char *) 0, *progname = (char *) 0;
#ifdef AMIGA
    char *startdir = (char *) 0;
#endif

    if (!dir)
        dir = getenv("NETHACKDIR");
    if (!dir)
        dir = getenv("HACKDIR");
#if defined(EXEPATH)
    if (!dir)
        dir = exepath(argv[0]);
#endif
    if (argc > 0)
        progname = argv[0];
    if (!progname || !*progname)
        progname = "recover";
#ifdef VMS
    /*progname = vms_basebame(progname, FALSE);*/ /* needs vmsfiles.obj */
#endif

    if (argc < 2 || (argc == 2 && !strcmp(argv[1], "-"))) {
        Fprintf(stderr, "Usage: %s [ -d directory ] base1 [ base2 ... ]\n",
                progname);
#if defined(WIN32) || defined(MSDOS)
        if (dir) {
            Fprintf(stderr,
                   "\t(Unless you override it with -d, recover will look \n");
            Fprintf(stderr, "\t in the %s directory on your system)\n", dir);
        }
#endif
        exit(EXIT_FAILURE);
    }

    argno = 1;
    if (!strncmp(argv[argno], "-d", 2)) {
        dir = argv[argno] + 2;
        if (*dir == '=' || *dir == ':')
            dir++;
        if (!*dir && argc > argno) {
            argno++;
            dir = argv[argno];
        }
        if (!*dir) {
            Fprintf(stderr,
                    "%s: flag -d must be followed by a directory name.\n",
                    argv[0]);
            exit(EXIT_FAILURE);
        }
        argno++;
    }
    if (dir
#ifdef HACKDIR
        && strcmp(dir, HACKDIR)
#endif
            ) {
        if (!nh_surrender_privs()) {
            Fprintf(stderr, "%s: unable to give up permissions.\n", argv[0]);
            exit(EXIT_FAILURE);
        }
    }

#ifdef HACKDIR
    if (!dir)
        dir = HACKDIR;
#endif

#ifdef AMIGA
    startdir = getcwd(0, 255);
#endif
    if (dir && chdir((char *) dir) < 0) {
        Fprintf(stderr, "%s: cannot chdir to %s.\n", argv[0], dir);
        exit(EXIT_FAILURE);
    }

    while (argc > argno) {
        if (restore_savefile(argv[argno]) == 0)
            Fprintf(stderr, "recovered \"%s\" to %s\n", argv[argno],
                    savename);
        else
            status = EXIT_FAILURE;
        argno++;
    }
#ifdef AMIGA
    if (startdir)
        (void) chdir(startdir);
#endif
    exit(status);
    /*NOTREACHED*/
    return 0;
}

RESTORE_WARNINGS

static char lock[256];

void
set_levelfile_name(int lev)
{
    char *tf;

    tf = strrchr(lock, '.');
    if (!tf)
        tf = lock + strlen(lock);
    (void) sprintf(tf, ".%d", lev);
#ifdef VMS
    (void) strcat(tf, ";1");
#endif
}

int
open_levelfile(int lev)
{
    int fd;

    set_levelfile_name(lev);
#if defined(MICRO) || defined(WIN32) || defined(MSDOS)
    fd = open(lock, O_RDONLY | O_BINARY);
#else
    fd = open(lock, O_RDONLY, 0);
#endif
    return fd;
}

#ifdef WRITE_BESIDE
/* the save file is written beside the one it may replace, as the game does */
static char newname[sizeof savename + sizeof NEWFILE_SUFFIX];

/* give a file the name of the one that it replaces. Where that takes two
   steps the old one is gone for a moment; whoever calls this has something
   else to go back to until it is done */
static boolean
replace_file(const char *from, const char *to)
{
#ifdef WIN32
    return (boolean) (MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING) != 0);
#else
#ifdef ONE_SUFFIX_ONLY
    (void) unlink(to);
#endif
    return (boolean) (rename(from, to) == 0);
#endif
}

/* if the game was cut off while it put the files of a complete checkpoint in
   place, do the rest of that; the same as finish_levelfiles() in files.c.
   False if it can't be done */
static boolean
finish_levelfiles(void)
{
    char allname[sizeof lock + sizeof ALLFILES_SUFFIX],
         levname[sizeof lock + sizeof NEWFILE_SUFFIX];
    int fd, lev, pass;
    boolean empty;

    set_levelfile_name(0);
    (void) beside_name(allname, sizeof allname, lock, ALLFILES_SUFFIX);
    errno = 0; /* not every open() sets it */
    if ((fd = open(allname, O_RDONLY, 0)) < 0)
        return (boolean) (!errno || errno == ENOENT); /* there is none */
    empty = empty_file(fd);
    Close(fd);

    /* a power cut can leave files that have their new names but are empty:
       look at all of them before any old file goes */
    for (pass = 0; pass < 2 && !empty; pass++)
        for (lev = 1; lev < 256 && !empty; lev++) {
            set_levelfile_name(lev);
            (void) beside_name(levname, sizeof levname, lock,
                               NEWFILE_SUFFIX);
            errno = 0;
            if ((fd = open(levname, O_RDONLY, 0)) < 0) {
                if (errno && errno != ENOENT)
                    return FALSE;
                continue;
            }
            empty = empty_file(fd);
            Close(fd);
            if (pass == 1 && !empty && !replace_file(levname, lock))
                return FALSE;
        }
    set_levelfile_name(0);
    if (empty) {
        (void) unlink(allname); /* so the old ones have to do */
        return TRUE;
    }
    return replace_file(allname, lock);
}
#endif /* WRITE_BESIDE */

int
create_savefile(void)
{
    const char *fname = savename;

#ifdef WRITE_BESIDE
    fname = beside_name(newname, sizeof newname, savename, NEWFILE_SUFFIX);
#endif
#if defined(MICRO) || defined(WIN32) || defined(MSDOS)
    return open(fname, O_WRONLY | O_BINARY | O_CREAT | O_TRUNC, FCMASK);
#else
    return creat(fname, FCMASK);
#endif
}

/* close the save file. If all of it has been written, put it in place and
   say whether that worked; if not, remove it */
static boolean
finish_savefile(int fd, boolean complete)
{
#ifdef WRITE_BESIDE
    /* the level files are going to be removed: it has to be on the disk */
#if defined(UNIX) || defined(MSDOS)
    if (complete && fsync(fd) != 0 && errno != EINVAL)
        complete = FALSE;
#endif
#ifdef WIN32
    if (complete && _commit(fd) != 0)
        complete = FALSE;
#endif
    if (close(fd) != 0)
        complete = FALSE;
    if (complete && !replace_file(newname, savename))
        complete = FALSE;
    if (!complete)
        (void) unlink(newname);
#else
    if (close(fd) != 0)
        complete = FALSE;
    if (!complete)
        (void) unlink(savename);
#endif
    return complete;
}

/* is there nothing in the file at all? A power cut can leave that */
static boolean
empty_file(int fd)
{
    off_t size = lseek(fd, (off_t) 0, SEEK_END);

    (void) lseek(fd, (off_t) 0, SEEK_SET);
    return (boolean) (size == 0);
}

int
restore_savefile(char *basename)
{
    int gfd, lfd, sfd;
    int res = -1, lev, savelev, hpid, pltmpsiz;
    xint8 levc;
    struct version_info version_data;
    char plbuf[PL_NSIZ_PLUS], indicator, cscsize;
    const char *part = "";
    boolean copied[256];
#ifdef WRITE_BESIDE
    char levname[sizeof lock + sizeof NEWFILE_SUFFIX];
#endif

    /* level 0 file contains:
     *  pid of creating process (ignored here)
     *  level number for current level of save file
     *  name of save file nethack would have created
     *  player name
     *  and game state
     */
    (void) strcpy(lock, basename);
#ifdef WRITE_BESIDE
    if (!finish_levelfiles()) {
        Fprintf(stderr, "Cannot put the files of the last checkpoint of %s"
                        " in place.\n", basename);
        return -1;
    }
#endif
    gfd = open_levelfile(0);
    if (gfd < 0) {
#if defined(WIN32) && !defined(WIN_CE)
        if (errno == EACCES) {
            Fprintf(
                stderr,
                "\nThere are files from a game in progress under your name.");
            Fprintf(stderr, "\nThe files are locked or inaccessible.");
            Fprintf(stderr, "\nPerhaps the other game is still running?\n");
        } else
            Fprintf(stderr, "\nTrouble accessing level 0 (errno = %d).\n",
                    errno);
#endif
        Fprintf(stderr, "Cannot open level 0 for %s.\n", basename);
        return -1;
    }
    if (read(gfd, (genericptr_t) &hpid, sizeof hpid) != sizeof hpid) {
        Fprintf(
            stderr, "%s\n%s%s%s\n",
            "Checkpoint data incompletely written or subsequently clobbered;",
            "recovery for \"", basename, "\" impossible.");
        Close(gfd);
        return -1;
    }
    if (read(gfd, (genericptr_t) &savelev, sizeof(savelev))
        != sizeof(savelev)) {
        Fprintf(stderr, "Checkpointing was not in effect for %s -- recovery "
                        "impossible.\n",
                basename);
        Close(gfd);
        return -1;
    }
    if ((read(gfd, (genericptr_t) savename, sizeof savename)
         != sizeof savename)
        || (read(gfd, (genericptr_t) &indicator, sizeof indicator)
            != sizeof indicator)
        || (read(gfd, (genericptr_t) &cscsize, sizeof cscsize)
            != sizeof cscsize)
        || (read(gfd, (genericptr_t) &cscbuf, cscsize)
            != cscsize)
        || (read(gfd, (genericptr_t) &version_data, sizeof version_data)
            != sizeof version_data)
        || (read(gfd, (genericptr_t) &pltmpsiz, sizeof pltmpsiz)
            != sizeof pltmpsiz) || (pltmpsiz > PL_NSIZ_PLUS)
        || (read(gfd, (genericptr_t) plbuf, pltmpsiz) != pltmpsiz)) {
        Fprintf(stderr, "Error reading %s -- can't recover.\n", lock);
        Close(gfd);
        return -1;
    }
    savename[sizeof savename - 1] = '\0';

    /* save file should contain:
     *  format indicator (1 byte)
     *  n = count of critical size list (1 byte)
     *  n bytes of critical sizes (n bytes)
     *  version info
     *  plnametmp = player name size (int, 2 bytes)
     *  player name (PL_NSIZ_PLUS)
     *  current level (including pets)
     *  (non-level-based) game state
     *  other levels
     */
    sfd = create_savefile();
    if (sfd < 0) {
        Fprintf(stderr, "Cannot create savefile %s.\n", savename);
        Close(gfd);
        return -1;
    }

    /* nothing is removed before the save file is complete: until then the
       level files are all there is */
    lfd = open_levelfile(savelev);
    if (lfd < 0) {
        Fprintf(stderr, "Cannot open level of save for %s.\n", basename);
    } else if (empty_file(lfd)) {
        Fprintf(stderr, "%s is empty -- can't recover.\n", lock);
    } else {
        assert((size_t) pltmpsiz <= sizeof plbuf);
        if (write(sfd, (genericptr_t) &indicator, sizeof indicator)
            != sizeof indicator)
            part = "indicator";
        else if (write(sfd, (genericptr_t) &cscsize, sizeof cscsize)
                 != sizeof cscsize)
            part = "cscsize";
        else if (write(sfd, (genericptr_t) &cscbuf, cscsize) != cscsize)
            part = "critical bytes";
        else if (write(sfd, (genericptr_t) &version_data,
                       sizeof version_data) != sizeof version_data)
            part = "version_data";
        else if (write(sfd, (genericptr_t) &pltmpsiz, sizeof pltmpsiz)
                 != sizeof pltmpsiz)
            part = "player name size";
        else if (write(sfd, (genericptr_t) plbuf, pltmpsiz) != pltmpsiz)
            part = "player name";
        else if (!copy_bytes(lfd, sfd))
            part = "current level";
        else if (!copy_bytes(gfd, sfd))
            part = "game state";
        else
            res = 0;
        if (res != 0)
            Fprintf(stderr, "Error writing %s (%s); recovery failed.\n",
                    savename, part);
    }
    if (lfd >= 0)
        Close(lfd);
    Close(gfd);

    for (lev = 0; lev < SIZE(copied); lev++)
        copied[lev] = (lev == 0 || lev == savelev);
    for (lev = 1; lev < SIZE(copied) && res == 0; lev++) {
        /* level numbers are kept in 'xint8's in save.c, so the
         * maximum level number (for the endlevel) must be < 256
         */
        if (lev != savelev) {
            lfd = open_levelfile(lev);
            if (lfd >= 0) {
                /* any or all of these may not exist */
                levc = (xint8) lev;
                if (empty_file(lfd)) {
                    /* without this level the hero would be lost on going
                       back there, or on the next save */
                    Fprintf(stderr, "%s is empty -- can't recover.\n", lock);
                    res = -1;
                } else if (write(sfd, (genericptr_t) &levc, sizeof levc)
                           != sizeof levc || !copy_bytes(lfd, sfd)) {
                    Fprintf(stderr,
                            "Error writing %s (level %d); recovery failed.\n",
                            savename, lev);
                    res = -1;
                }
                Close(lfd);
                copied[lev] = TRUE;
            }
        }
    }

    if (!finish_savefile(sfd, (boolean) (res == 0))) {
        if (res == 0)
            Fprintf(stderr, "Cannot complete savefile %s; recovery failed.\n",
                    savename);
        return -1;
    }
    /* #0 goes first, it is what makes the rest an interrupted game */
    for (lev = 0; lev < SIZE(copied); lev++) {
        set_levelfile_name(lev);
        if (copied[lev])
            (void) unlink(lock);
#ifdef WRITE_BESIDE
        /* what a checkpoint that didn't get finished has left */
        (void) unlink(beside_name(levname, sizeof levname, lock,
                                  NEWFILE_SUFFIX));
#endif
    }

#if 0 /* OBSOLETE, HackWB is no longer in use */
#ifdef AMIGA
    if (res == 0) {
        /* we need to create an icon for the saved game
         * or HackWB won't notice the file.
         */
        char iconfile[FILENAME];
        int in, out;

        (void) sprintf(iconfile, "%s.info", savename);
        in = open("NetHack:default.icon", O_RDONLY);
        out = open(iconfile, O_WRONLY | O_TRUNC | O_CREAT);
        if (in > -1 && out > -1) {
            if (!copy_bytes(in, out)) {
                Fprintf(stderr, "file copy failed!\n");
                exit(EXIT_FAILURE);
            }
        }
        if (in > -1)
            close(in);
        if (out > -1)
            close(out);
    }
#endif /*AMIGA*/
#endif
    return res;
}

#ifdef EXEPATH
#ifdef __DJGPP__
#define PATH_SEPARATOR '/'
#else
#define PATH_SEPARATOR '\\'
#endif

#define EXEPATHBUFSZ 256
char exepathbuf[EXEPATHBUFSZ];

char *
exepath(char *str)
{
    char *tmp, *tmp2;
    int bsize;

    if (!str)
        return (char *) 0;
    nhUse(bsize);
    bsize = EXEPATHBUFSZ;
    tmp = exepathbuf;
#if !defined(WIN32)
    strcpy(tmp, str);
#else
#if defined(WIN_CE)
    {
        TCHAR wbuf[EXEPATHBUFSZ];
        GetModuleFileName((HANDLE) 0, wbuf, EXEPATHBUFSZ);
        NH_W2A(wbuf, tmp, bsize);
    }
#else
    *(tmp + GetModuleFileName((HANDLE) 0, tmp, bsize)) = '\0';
#endif
#endif
    tmp2 = strrchr(tmp, PATH_SEPARATOR);
    if (tmp2)
        *tmp2 = '\0';
    return tmp;
}
#endif /* EXEPATH */

#ifdef WIN_CE
void
nhce_message(FILE *f, const char *str, ...)
{
    va_list ap;
    TCHAR wbuf[NHSTR_BUFSIZE];
    char buf[NHSTR_BUFSIZE];

    va_start(ap, str);
    vsprintf(buf, str, ap);
    va_end(ap);

    MessageBox(NULL, NH_A2W(buf, wbuf, NHSTR_BUFSIZE), TEXT("Recover"),
               MB_OK);
}
#endif

/*recover.c*/

