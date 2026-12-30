/* $NHDT-Header: NetHack 5.0 files.c 2026/11/03_16:37:53 NetHack-5.0:1.459 $ */
/* Copyright (c) Stichting Mathematisch Centrum, Amsterdam, 1985. */
/*-Copyright (c) Derek S. Ray, 2015. */
/* NetHack may be freely redistributed.  See license for details. */

#define NEED_VARARGS

#if defined(WIN32)
#include "win32api.h"
#endif

#include "hack.h"
#include "dlb.h"

#ifdef SFCTOOL
#ifdef TTY_GRAPHICS
#undef TTY_GRAPHICS
#endif
#ifdef mark_synch
#undef mark_synch
#endif
#define mark_synch()
#ifdef raw_print
#undef raw_print
#endif
#define raw_print(a)
#ifdef WINDOWPORT
#undef WINDOWPORT
#endif
#define WINDOWPORT(x) FALSE
#ifdef clear_nhwindow
#undef clear_nhwindow
#endif
#define clear_nhwindow(x)
#endif /* SFCTOOL */

#ifdef TTY_GRAPHICS
#include "wintty.h" /* more() */
#endif

#ifdef UNIX
#include <sys/stat.h> /* stat(), and chmod() for the whereis file */
/* what must survive a power cut is forced out to the disk; on the 3DS
   closing a file does that */
#ifndef CROSS_TO_3DS
#define FORCE_TO_DISK
#endif
#endif
#if defined(WIN32) || defined(MSDOS)
#define FORCE_TO_DISK
#endif

#if (!defined(MAC68K) && !defined(O_WRONLY) && !defined(AZTEC_C)) \
    || defined(USE_FCNTL)
#include <fcntl.h>
#endif

#include <errno.h>
#ifdef _MSC_VER /* MSC 6.0 defines errno quite differently */
#if (_MSC_VER >= 600)
#define SKIP_ERRNO
#endif
#else
#ifdef NHSTDC
#define SKIP_ERRNO
#endif
#endif
#ifndef SKIP_ERRNO
#ifdef _DCC
const
#endif
    extern int errno;
#endif

#ifdef ZLIB_COMP /* RLC 09 Mar 1999: Support internal ZLIB */
#include "zlib.h"
#ifndef COMPRESS_EXTENSION
#define COMPRESS_EXTENSION ".gz"
#endif
#endif

#if defined(UNIX) && defined(SELECTSAVED)
#include <sys/types.h>
#include <dirent.h>
#endif

#if defined(UNIX) || defined(VMS) || !defined(NO_SIGNAL)
#include <signal.h>
#endif

#if defined(MSDOS) || defined(OS2) || defined(TOS) || defined(WIN32)
#if !defined(__DJGPP__) && !defined(__MINT__)
#include <sys\stat.h>
#else
#include <sys/stat.h>
#endif
#endif
#ifndef O_BINARY /* used for micros, no-op for others */
#define O_BINARY 0
#endif

#ifdef PREFIXES_IN_USE
#define FQN_NUMBUF 8
static char fqn_filename_buffer[FQN_NUMBUF][FQN_MAX_FILENAME];
#endif

#if defined(WHEREIS_FILE) && !defined(SFCTOOL)
/* path template; set_whereisfile() rewrites this in place the first time,
   expanding "%n" to the player name, so it is expanded at most once */
static char whereis_file[255] = WHEREIS_FILE;
/* set by the SIGUSR1 handler, consumed by ck_whereis() */
static volatile sig_atomic_t whereis_signalled = 0;
#endif

#if !defined(SAVE_EXTENSION)
#ifdef MICRO
#define SAVE_EXTENSION ".sav"
#endif
#ifdef WIN32
#define SAVE_EXTENSION ".EvilHack-saved-game"
#endif
#endif

#if defined(WIN32)
#include <share.h>
#include <io.h>
#define F_OK 0
#define access _access
#define fsync _commit
#endif

#ifdef WHEREIS_FILE
staticfn void set_whereisfile(void);
staticfn void write_whereis(boolean);
#endif

#ifdef AMIGA
extern char PATH[]; /* see sys/amiga/amidos.c */

#include <libraries/dos.h>
extern void amii_set_text_font(char *, int);
#endif

#if defined(WIN32) || defined(MSDOS)
#ifdef MSDOS
#define Delay(a) msleep(a)
#endif
#define Close close
#ifndef WIN_CE
#ifdef DeleteFile
#undef DeleteFile
#endif
#define DeleteFile unlink
#endif
#ifdef WIN32
/*from windsys.c */
extern char *translate_path_variables(const char *, char *);
extern boolean get_user_home_folder(char *, size_t);
extern boolean win32_replace_file(const char *, const char *);
#endif
#endif

#ifdef MAC68K
/* those of the C library always fail */
#undef unlink
#define unlink macunlink
#undef rename
#define rename macrename
#endif

#if (defined(macintosh) && (defined(__SC__) || defined(__MRC__))) \
    || defined(__MWERKS__)
#define PRAGMA_UNUSED
#endif

#ifndef SFCTOOL
staticfn NHFILE *new_nhfile(void);
staticfn void free_nhfile(NHFILE *);
#else
NHFILE *new_nhfile(void);
void free_nhfile(NHFILE *);
#endif /* SFCTOOL */

#ifdef SELECTSAVED
staticfn int QSORTCALLBACK strcmp_wrap(const void *, const void *);
#endif
staticfn char *set_bonesfile_name(char *, d_level *);
staticfn char *set_bonestemp_name(void);
#ifdef COMPRESS
staticfn void redirect(const char *, const char *, FILE *, boolean);
staticfn boolean put_in_place(const char *, const char *);
#endif
#if defined(FORCE_TO_DISK) && (!defined(SFCTOOL) || defined(COMPRESS))
staticfn int force_to_disk(int);
#endif
#if defined(COMPRESS) || defined(ZLIB_COMP)
staticfn void docompress_file(const char *, boolean);
#endif
#if defined(ZLIB_COMP)
staticfn boolean make_compressed_name(const char *, char *);
#endif

staticfn NHFILE *problematic_savefile(int, const char *);
#ifndef SFCTOOL
staticfn int doconvert_file(const char *, int, boolean);
#endif /* SFCTOOL */
staticfn boolean make_converted_name(const char *);

staticfn boolean shut_nhfile(NHFILE *) NONNULLARG1;
#ifndef SFCTOOL
staticfn boolean replace_file(const char *, const char *);
staticfn boolean replace_savefile(const char *, const char *);
staticfn int creat_beside(NHFILE *, const char *);
staticfn int file_state(const char *);
staticfn void find_savefile(const char *);
staticfn boolean has_save_header(NHFILE *);
staticfn NHFILE *viable_nhfile(NHFILE *);
staticfn boolean only_compressed(const char *);
#ifdef SELECTSAVED
staticfn int QSORTCALLBACK strcmp_wrap(const void *, const void *);
#endif
staticfn char *set_bonesfile_name(char *, d_level *);
staticfn char *set_bonestemp_name(void);
#ifndef USE_FCNTL
staticfn char *make_lockname(const char *, char *);
#endif
staticfn FILE *fopen_wizkit_file(void);
staticfn void wizkit_addinv(struct obj *);
boolean proc_wizkit_line(char *buf);
void read_wizkit(void);  /* in extern.h; why here too? */
staticfn FILE *fopen_sym_file(void);
staticfn NHFILE *viable_nhfile(NHFILE *);
#ifdef CHECK_PANIC_SAVE
staticfn boolean copy_savefile(const char *, const char *);
staticfn boolean file_present(const char *);
staticfn boolean recover_panic_save(void);
#endif
#endif /* !SFCTOOL */

/* return a file's name without its path and optionally trailing 'type' */
const char *
nh_basename(const char *fname, boolean keep_suffix)
{
#ifndef VMS
    static char basebuf[80];
    const char *p;

    if ((p = strrchr(fname, '/')) != 0)
        fname = p + 1;
#if defined(WIN32) || defined(MSDOS)
    if ((p = strrchr(fname, '\\')) != 0)
        fname = p + 1;
#endif
    if ((p = strrchr(fname, '.')) != 0 && !keep_suffix) {
        size_t ln = (size_t) (p - fname);
        /* note that without path, name should be reasonable length;
           it is expected to refer to a source file name or run-time
           configuration file name and those aren't arbitrarily long;
           if "name" part of "name.suffix" is too long for 'basebuf[]',
           just return that as-is without stripping off ".suffix" */

        if (ln < sizeof basebuf) {
            strncpy(basebuf, fname, ln);
            basebuf[ln] = '\0';
            fname = basebuf;
        }
    }
#else /* VMS */
    fname = vms_basename(fname, keep_suffix);
#endif
    return fname;
}

/*
 * fname_encode()
 *
 *   Args:
 *      legal       zero-terminated list of acceptable file name characters
 *      quotechar   lead-in character used to quote illegal characters as
 *                  hex digits
 *      s           string to encode
 *      callerbuf   buffer to house result
 *      bufsz       size of callerbuf
 *
 *   Notes:
 *      The hex digits 0-9 and A-F are always part of the legal set due to
 *      their use in the encoding scheme, even if not explicitly included in
 *      'legal'.
 *
 *   Sample:
 *      The following call:
 * (void) fname_encode("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz",
 *                     '%', "This is a % test!", buf, 512);
 *      results in this encoding:
 *          "This%20is%20a%20%25%20test%21"
 */
char *
fname_encode(
    const char *legal,
    char quotechar,
    char *s,
    char *callerbuf,
    int bufsz)
{
    char *sp, *op;
    int cnt = 0;
    static char hexdigits[] = "0123456789ABCDEF";

    sp = s;
    op = callerbuf;
    *op = '\0';

    while (*sp) {
        /* Do we have room for one more character or encoding? */
        if ((bufsz - cnt) <= 4)
            return callerbuf;

        if (*sp == quotechar) {
            (void) sprintf(op, "%c%02X", quotechar, *sp);
            op += 3;
            cnt += 3;
        } else if ((strchr(legal, *sp) != 0)
                   || (strchr(hexdigits, *sp) != 0)) {
            *op++ = *sp;
            *op = '\0';
            cnt++;
        } else {
            (void) sprintf(op, "%c%02X", quotechar, *sp);
            op += 3;
            cnt += 3;
        }
        sp++;
    }
    return callerbuf;
}

/*
 * fname_decode()
 *
 *   Args:
 *      quotechar   lead-in character used to quote illegal characters as
 *                  hex digits
 *      s           string to decode
 *      callerbuf   buffer to house result
 *      bufsz       size of callerbuf
 */
char *
fname_decode(char quotechar, char *s, char *callerbuf, int bufsz)
{
    char *sp, *op;
    int k, calc, cnt = 0;
    static char hexdigits[] = "0123456789ABCDEF";

    sp = s;
    op = callerbuf;
    *op = '\0';

    while (*sp) {
        /* Do we have room for one more character? */
        if ((bufsz - cnt) <= 2)
            return callerbuf;
        if (*sp == quotechar) {
            sp++;
            for (k = 0; k < 16; ++k)
                if (*sp == hexdigits[k])
                    break;
            if (k >= 16)
                return callerbuf; /* impossible, so bail */
            calc = k << 4;
            sp++;
            for (k = 0; k < 16; ++k)
                if (*sp == hexdigits[k])
                    break;
            if (k >= 16)
                return callerbuf; /* impossible, so bail */
            calc += k;
            sp++;
            *op++ = calc;
            *op = '\0';
        } else {
            *op++ = *sp++;
            *op = '\0';
        }
        cnt++;
    }
    return callerbuf;
}

#ifdef PREFIXES_IN_USE
#define UNUSED_if_not_PREFIXES_IN_USE /*empty*/
#else
#define UNUSED_if_not_PREFIXES_IN_USE UNUSED
#endif

/*ARGSUSED*/
const char *
fqname(const char *basenam,
       int whichprefix UNUSED_if_not_PREFIXES_IN_USE,
       int buffnum UNUSED_if_not_PREFIXES_IN_USE)
{
#ifdef PREFIXES_IN_USE
    char *bufptr;
#endif
#ifdef WIN32
    char tmpbuf[BUFSZ];
#endif

#ifndef PREFIXES_IN_USE
    return basenam;
#else
    if (!basenam || whichprefix < 0 || whichprefix >= PREFIX_COUNT)
        return basenam;
    if (!gf.fqn_prefix[whichprefix])
        return basenam;
    if (buffnum < 0 || buffnum >= FQN_NUMBUF) {
        impossible("Invalid fqn_filename_buffer specified: %d", buffnum);
        buffnum = 0;
    }
    bufptr = gf.fqn_prefix[whichprefix];
#ifdef WIN32
    if (strchr(gf.fqn_prefix[whichprefix], '%')
        || strchr(gf.fqn_prefix[whichprefix], '~'))
        bufptr = translate_path_variables(gf.fqn_prefix[whichprefix], tmpbuf);
#endif
    if (strlen(bufptr) + strlen(basenam) >= FQN_MAX_FILENAME) {
        impossible("fqname too long: %s + %s", bufptr, basenam);
        return basenam; /* XXX */
    }
    Strcpy(fqn_filename_buffer[buffnum], bufptr);
    return strcat(fqn_filename_buffer[buffnum], basenam);
#endif /* !PREFIXES_IN_USE */
}

#ifndef SFCTOOL
/* reasonbuf must be at least BUFSZ, supplied by caller */
int
validate_prefix_locations(char *reasonbuf)
{
#if defined(NOCWD_ASSUMPTIONS)
    FILE *fp;
    const char *filename;
    int prefcnt, failcount = 0;
    char panicbuf1[BUFSZ], panicbuf2[BUFSZ];
    const char *details;
#endif

    if (reasonbuf)
        reasonbuf[0] = '\0';
#if defined(NOCWD_ASSUMPTIONS)
    for (prefcnt = 1; prefcnt < PREFIX_COUNT; prefcnt++) {
        /* don't test writing to configdir or datadir; they're readonly */
        if (prefcnt == SYSCONFPREFIX || prefcnt == CONFIGPREFIX
            || prefcnt == DATAPREFIX)
            continue;
        filename = fqname("validate", prefcnt, 3);
        if ((fp = fopen(filename, "w"))) {
            fclose(fp);
            (void) unlink(filename);
        } else {
            if (reasonbuf) {
                if (failcount)
                    Strcat(reasonbuf, ", ");
                Strcat(reasonbuf, fqn_prefix_names[prefcnt]);
            }
            /* the paniclog entry gets the value of errno as well */
            Sprintf(panicbuf1, "Invalid %s", fqn_prefix_names[prefcnt]);
#if defined(NHSTDC) && !defined(NOTSTDC)
            if (!(details = strerror(errno)))
#endif
                details = "";
            Sprintf(panicbuf2, "\"%s\", (%d) %s",
                    gf.fqn_prefix[prefcnt], errno, details);
            paniclog(panicbuf1, panicbuf2);
            failcount++;
        }
    }
    if (failcount)
        return 0;
    else
#endif
        return 1;
}

/* fopen a file, with OS-dependent bells and whistles */
/* NOTE: a simpler version of this routine also exists in util/dlb_main.c */
/* NOTE: use fopen_userfile instead if the user controls the filename or
   the directory in which it's placed (including the current directory) */
FILE *
fopen_datafile(const char *filename, const char *mode, int prefix)
{
    FILE *fp;

    filename = fqname(filename, prefix, prefix == TROUBLEPREFIX ? 3 : 0);
    fp = fopen(filename, mode);
    return fp;
}
#endif /* !SFCTOOL */

/* ----------  EXTERNAL FILE SUPPORT ----------- */

/* determine byte order */
static const int bei = 1;
#define IS_BIGENDIAN() ( (*(char*)&bei) == 0 )

void
init_nhfile(NHFILE *nhfp)
{
    if (nhfp->structlevel) {
        if (nhfp->fd != -1) {
            impossible("Warning - Unclosed structlevel file being reinitialized");
            (void) nhclose(nhfp->fd);
        }
    } else if (nhfp->fpdef) {
        if (nhfp->fpdef) {
            impossible("Warning - Unclosed fieldlevel file being reinitialized");
            (void) fclose(nhfp->fpdef);
        }
    }
    nhfp->fd = -1;
    nhfp->fpdef = (FILE *) 0;

    nhfp->mode = COUNTING;
    nhfp->structlevel = TRUE;
    nhfp->fieldlevel = FALSE;
    nhfp->addinfo = FALSE;
    nhfp->bendian = IS_BIGENDIAN();
    nhfp->fplog = (FILE *) 0;
    nhfp->fpdebug = (FILE *) 0;
    nhfp->rcount = nhfp->wcount = 0;
    nhfp->eof = FALSE;
    nhfp->fnidx = 0;
    nhfp->style.deflt = FALSE;
    nhfp->style.binary = TRUE;
    nhfp->nhfpconvert = 0;
}

#ifndef SFCTOOL
staticfn
#endif
NHFILE *
new_nhfile(void)
{
    NHFILE *nhfp = (NHFILE *) alloc(sizeof *nhfp);

    memset((genericptr_t) nhfp, 0, sizeof *nhfp);
    init_nhfile(nhfp);
    return nhfp;
}

#ifndef SFCTOOL
staticfn
#endif
void
free_nhfile(NHFILE *nhfp)
{
    if (nhfp) {
        init_nhfile(nhfp);
        if (nhfp->finalname)
            free((genericptr_t) nhfp->finalname);
        free((genericptr_t) nhfp);
    }
}

/* level files, checkpoints and save files are written beside the file they
   replace and take its place when they are complete: a game that is cut off
   in the middle of a write, or runs out of disk space, leaves the old file
   or the new one but never half of one */
#define NEWNAMESIZE (FQN_MAX_FILENAME + (int) sizeof NEWFILE_SUFFIX)

#ifndef SFCTOOL
static int write_errno; /* why the last file couldn't be written, or 0 */
#endif

/* close_nhfile(), but tell whether closing it worked: some file systems find
   out only then that there is no room left */
staticfn boolean
shut_nhfile(NHFILE *nhfp)
{
    boolean ok = TRUE;

    if (nhfp->structlevel && nhfp->fd != -1) {
        ok = (nhclose(nhfp->fd) == 0);
        nhfp->fd = -1;
    } else if (nhfp->fpdef) {
        ok = (fclose(nhfp->fpdef) == 0);
        nhfp->fpdef = (FILE *) 0;
    }
#ifndef SFCTOOL
    if (!ok)
        write_errno = errno ? errno : EIO;
#endif
    if (nhfp->fplog)
        (void) fprintf(nhfp->fplog, "# closing\n");
    if (nhfp->fplog)
        (void) fclose(nhfp->fplog);
    if (nhfp->fpdebug)
        (void) fclose(nhfp->fpdebug);
    if (nhfp->finalname) {
        char newname[NEWNAMESIZE];

        /* not committed, so it isn't complete */
        (void) unlink(beside_name(newname, sizeof newname, nhfp->finalname,
                                  NEWFILE_SUFFIX));
    }
    free_nhfile(nhfp);
    return ok;
}

void
close_nhfile(NHFILE *nhfp)
{
    (void) shut_nhfile(nhfp);
}

void
rewind_nhfile(NHFILE *nhfp)
{
    if (nhfp->structlevel) {
#ifdef BSD
        (void) lseek(nhfp->fd, 0L, 0);
#else
        (void) lseek(nhfp->fd, (off_t) 0, 0);
#endif
    } else {
        rewind(nhfp->fpdef);
    }
}

#if defined(FORCE_TO_DISK) && (!defined(SFCTOOL) || defined(COMPRESS))
/* wait until a file is on the disk. Without that a new one can come back
   empty from a power cut for half a minute or so, although it was renamed
   and what it was made from is gone. Returns 0 or errno; a file system that
   can't do it is no reason to give up */
staticfn int
force_to_disk(int fd)
{
    if (fsync(fd) == 0)
        return 0;
    return (errno == EIO || errno == ENOSPC
#ifdef EDQUOT
            || errno == EDQUOT
#endif
            ) ? errno : 0;
}
#endif /* FORCE_TO_DISK && (!SFCTOOL || COMPRESS) */

#ifndef SFCTOOL
/* the reason why the last file that failed couldn't be written */
const char *
why_not_written(void)
{
    const char *why = write_errno ? strerror(write_errno) : 0;

    return why ? why : "unknown reason";
}

/* has all of a level, save or bones file been written? To be asked before it
   is closed; if not, close_nhfile() is all that is left to do */
boolean
nhfile_complete(
    NHFILE *nhfp,
    boolean for_good) /* it is going to be put in place */
{
    write_errno = nhfp->structlevel ? bw_failure(nhfp->fd) : 0;
#ifdef FORCE_TO_DISK
    if (!write_errno && for_good
        && (nhfp->finalname || nhfp->ftype == NHF_BONESFILE)) {
        boolean in_time = FALSE;
#ifdef UNIX
        struct stat old;

        /* a file that replaces another one is written out in time by the
           file system; a save has nothing to replace, nor have bones or the
           first file of a level. After a restore the save file goes as soon
           as there is a checkpoint, so that one has to be there for
           certain, and what the restore has written before that as well */
        if (nhfp->finalname
            && nhfp->ftype != NHF_SAVEFILE
            && !program_state.save_kept && !program_state.restoring
            && stat(nhfp->finalname, &old) == 0)
            in_time = TRUE;
#endif
        if (!in_time)
            write_errno = force_to_disk(nhfp->fd);
    }
#else
    nhUse(for_good);
#endif
    return (boolean) !write_errno;
}

/* give a complete file the name of the one that it replaces. Where that takes
   two steps there is neither of them for a moment, so this is only for level
   files: until their #0 is in place as well there is something else to go
   back to, see commit_levelfiles() */
staticfn boolean
replace_file(const char *newname, const char *finalname)
{
#ifdef WIN32
    return win32_replace_file(newname, finalname);
#else
#ifdef ONE_SUFFIX_ONLY
    (void) unlink(finalname);
#endif
    return (boolean) (rename(newname, finalname) == 0);
#endif
}

/* the same for a save file, which has nothing else to go back to */
staticfn boolean
replace_savefile(const char *newname, const char *finalname)
{
#ifdef ONE_SUFFIX_ONLY
    char prevname[NEWNAMESIZE];

    (void) unlink(beside_name(prevname, sizeof prevname, finalname,
                              PREVFILE_SUFFIX));
    (void) rename(finalname, prevname); /* there may be none */
    if (rename(newname, finalname) != 0) {
        int errnosv = errno;

        (void) rename(prevname, finalname);
        errno = errnosv;
        return FALSE;
    }
    (void) unlink(prevname);
    return TRUE;
#else
    return replace_file(newname, finalname);
#endif
}

/* close a file that has been written to its end and put it in the place of
   the one it replaces; if not all of it could be written or it can't be put
   there, the old one stays (but see replace_file() about level files) */
boolean
commit_nhfile(NHFILE *nhfp)
{
    char newname[NEWNAMESIZE], *finalname = nhfp->finalname;
    boolean ok, is_save = (nhfp->ftype == NHF_SAVEFILE);

    if (!nhfile_complete(nhfp, TRUE)) {
        close_nhfile(nhfp);
        return FALSE;
    }
    nhfp->finalname = (char *) 0;
    ok = shut_nhfile(nhfp);
    if (finalname) {
        (void) beside_name(newname, sizeof newname, finalname,
                           NEWFILE_SUFFIX);
        if (ok && !(is_save ? replace_savefile(newname, finalname)
                            : replace_file(newname, finalname))) {
            write_errno = errno;
            ok = FALSE;
        }
        if (!ok)
            (void) unlink(newname);
        free((genericptr_t) finalname);
    }
    return ok;
}

/* creat() for a level or save file; it is written beside the one that it is
   going to replace, and commit_nhfile() or, for a level file,
   commit_levelfiles() puts it in place */
staticfn int
creat_beside(NHFILE *nhfp, const char *fq_name)
{
#ifdef WRITE_BESIDE
    char newname[NEWNAMESIZE];

    nhfp->finalname = dupstr(fq_name);
    fq_name = beside_name(newname, sizeof newname, fq_name, NEWFILE_SUFFIX);
#else
    nhUse(nhfp);
#endif
#if defined(MICRO) || defined(WIN32)
    /* Use O_TRUNC to force the file to be shortened if it already
     * exists and is currently longer.
     */
    return open(fq_name, O_WRONLY | O_CREAT | O_TRUNC | O_BINARY, FCMASK);
#elif defined(MAC68K)
    return maccreat(fq_name,
                    (nhfp->ftype == NHF_SAVEFILE) ? SAVE_TYPE : LEVL_TYPE);
#else
    return creat(fq_name, FCMASK);
#endif
}

staticfn NHFILE *
viable_nhfile(NHFILE *nhfp)
{
    /* perform some sanity checks before returning
       the pointer to the nethack file descriptor */
    if (nhfp) {
         /* check for no open file at all,
          * not a structlevel legacy file,
          * nor a fieldlevel file.
          */
         if (((nhfp->fd == -1) && !nhfp->fpdef)
                || (nhfp->structlevel && nhfp->fd < 0)
                || (nhfp->fieldlevel && !nhfp->fpdef)) {
            /* not viable, start the cleanup */
            if (nhfp->fieldlevel) {
                if (nhfp->fpdef) {
                    (void) fclose(nhfp->fpdef);
                    nhfp->fpdef = (FILE *) 0;
                }
                if (nhfp->fplog) {
                    (void) fprintf(nhfp->fplog, "# closing, not viable\n");
                    (void) fclose(nhfp->fplog);
                }
                if (nhfp->fpdebug)
                    (void) fclose(nhfp->fpdebug);
            }
            free_nhfile(nhfp);
            nhfp = (NHFILE *) 0;
        }
    }
    return nhfp;
}
#endif /* !SFCTOOL */

int
nhclose(int fd)
{
    int retval = 0;

    if (fd >= 0) {
        if (close_check(fd))
            retval = bclose(fd);
        else
            retval = close(fd);
    }
    return retval;
}

/* ----------  BEGIN LEVEL FILE HANDLING ----------- */

#ifndef SFCTOOL
/* a level change writes the level that is left long before the one that is
   reached and #0; a finished file waits beside the one it replaces until all
   of them are there, see commit_levelfiles(). Not one of level_info[].flags,
   which are written into #0 */
static boolean level_held[MAXLINFO];
/* #0 has been renamed to say that all of them are complete, but not every one
   could be put in place yet */
static boolean levels_marked = FALSE;

/* Construct a file name for a level-type file, which is of the form
 * something.level (with any old level stripped off).
 * This assumes there is space on the end of 'file' to append
 * a two digit number.  This is true for 'level'
 * but be careful if you use it for other things -dgk
 */
void
set_levelfile_name(char *file, int lev)
{
    char *tf;

    tf = strrchr(file, '.');
    if (!tf)
        tf = eos(file);
    Sprintf(tf, ".%d", lev);
#ifdef VMS
    Strcat(tf, ";1");
#endif
    return;
}

NHFILE *
create_levelfile(int lev, char errbuf[])
{
    const char *fq_lock;
    NHFILE *nhfp = (NHFILE *) 0;

    if (errbuf)
        *errbuf = '\0';
    /* a file that waits for its place, with all others that belong to it,
       must not be written over; is it possible now to put them there? */
    if (levels_marked && !commit_levelfiles()) {
        if (errbuf)
            Strcpy(errbuf, "Cannot replace the files of the last checkpoint.");
        return nhfp;
    }
    set_levelfile_name(gl.lock, lev);
    fq_lock = fqname(gl.lock, LEVELPREFIX, 0);

    nhfp = new_nhfile();
    if (nhfp) {
        nhfp->ftype = NHF_LEVELFILE;
        nhfp->mode = WRITING;
        nhfp->structlevel = TRUE; /* do set this TRUE for levelfiles */
        nhfp->fieldlevel = FALSE; /* don't set this TRUE for levelfiles */
        nhfp->addinfo = FALSE;
        nhfp->style.deflt = FALSE;
        nhfp->style.binary = TRUE;
        nhfp->fnidx = historical;
        nhfp->fd = -1;
        nhfp->fpdef = (FILE *) 0;
        nhfp->fd = creat_beside(nhfp, fq_lock);

        if (nhfp->fd >= 0) {
            bw_report(nhfp->fd);
            svl.level_info[lev].flags |= LFILE_EXISTS;
            level_held[lev] = FALSE; /* that one has just been truncated */
        } else if (errbuf) /* failure explanation */
            Sprintf(errbuf,
                    "Cannot create file \"%s\" for level %d (errno %d).",
                    gl.lock, lev, errno);
#if defined(MSDOS) || defined(WIN32)
        if (nhfp->fd >= 0)
            (void) setmode(nhfp->fd, O_BINARY);
#endif
    }
    nhfp = viable_nhfile(nhfp);
    return nhfp;
}

/* close a level file that has been written to its end, but leave it beside
   the one it replaces until commit_levelfiles(); where files are written in
   place there is nothing to wait for. False if not all of it could be
   written; the one it was going to replace is still there then, except
   where files are written in place */
boolean
hold_levelfile(NHFILE *nhfp, int lev)
{
    char newname[NEWNAMESIZE], *finalname = nhfp->finalname;
    boolean ok = nhfile_complete(nhfp, TRUE);

    if (!ok) {
        close_nhfile(nhfp);
        return FALSE;
    }
    nhfp->finalname = (char *) 0;
    ok = shut_nhfile(nhfp);
    if (finalname) {
        if (ok)
            level_held[lev] = TRUE;
        else /* commit_levelfiles() is going to vouch for all that are there */
            (void) unlink(beside_name(newname, sizeof newname, finalname,
                                      NEWFILE_SUFFIX));
        free((genericptr_t) finalname);
    }
    return ok;
}

/* the level can't be reached any more, see goto_level() */
#define obsolete_level(lev) \
    ((svl.level_info[lev].flags & (LFILE_EXISTS | LFILE_OBSOLETE)) \
     == LFILE_OBSOLETE)

/* put all level files that are waiting in place, #0 last, because it names
   the level that the hero is on, and remove those that only the previous #0
   needed.
   Before the first of them gets there, the new #0 is renamed to say that all
   are complete: from then on the new files count and not the old ones, and if
   the game is cut off, finish_levelfiles() does the rest. If one of them can't
   be put in place, they stay as they are, which is as good, and
   create_levelfile() tries again */
boolean
commit_levelfiles(void)
{
    char newname[NEWNAMESIZE], allname[NEWNAMESIZE];
    const char *fq_lock;
    int lev;

    set_levelfile_name(gl.lock, 0);
    fq_lock = fqname(gl.lock, LEVELPREFIX, 0);
    (void) beside_name(allname, sizeof allname, fq_lock, ALLFILES_SUFFIX);
    if (level_held[0]) {
        (void) beside_name(newname, sizeof newname, fq_lock, NEWFILE_SUFFIX);
        if (!replace_file(newname, allname))
            return FALSE;
        level_held[0] = FALSE;
        levels_marked = TRUE;
        /* there is one to recover now, even if the rest should fail */
        gh.havestate = program_state.have_checkpoint = flags.ins_chkpt;
    }
    for (lev = maxledgerno(); lev > 0; --lev) {
        if (!level_held[lev] || obsolete_level(lev))
            continue;
        set_levelfile_name(gl.lock, lev);
        fq_lock = fqname(gl.lock, LEVELPREFIX, 0);
        (void) beside_name(newname, sizeof newname, fq_lock, NEWFILE_SUFFIX);
        if (!replace_file(newname, fq_lock))
            return FALSE;
        level_held[lev] = FALSE;
    }
    if (levels_marked) {
        set_levelfile_name(gl.lock, 0);
        if (!replace_file(allname, fqname(gl.lock, LEVELPREFIX, 0)))
            return FALSE;
        levels_marked = FALSE;
    }
    for (lev = maxledgerno(); lev > 0; --lev)
        if (obsolete_level(lev))
            delete_levelfile(lev);
    return TRUE;
}

#undef obsolete_level

enum filestates { nofile, emptyfile, somefile, unreadable };

/* is there such a level or save file, and is there anything in it? */
staticfn int
file_state(const char *fq_name)
{
    off_t size;
    int fd;

    errno = 0; /* not every open() sets it */
#ifdef MAC68K
    fd = macopen(fq_name, O_RDONLY | O_BINARY, LEVL_TYPE);
#else
    fd = open(fq_name, O_RDONLY | O_BINARY, 0);
#endif
    if (fd < 0)
        return (!errno || errno == ENOENT) ? nofile : unreadable;
    size = lseek(fd, (off_t) 0, SEEK_END);
    (void) close(fd);
    return (size == 0) ? emptyfile : somefile;
}

/* gl.lock belongs to a game that was cut off. If that was while
   commit_levelfiles() put a checkpoint in place, do what it had left to do.
   False if that isn't possible; it can be tried again then */
boolean
finish_levelfiles(void)
{
    char newname[NEWNAMESIZE], allname[NEWNAMESIZE];
    const char *fq_lock;
    int lev, pass, state;
#ifdef CROSS_TO_3DS
    boolean there[256];
#endif

    set_levelfile_name(gl.lock, 0);
    fq_lock = fqname(gl.lock, LEVELPREFIX, 0);
    (void) beside_name(allname, sizeof allname, fq_lock, ALLFILES_SUFFIX);
    state = file_state(allname);
    if (state == nofile)
        return TRUE;
    if (state == unreadable)
        return FALSE;

    /* a power cut can leave files whose new names have reached the disk and
       whose contents haven't: look at all of them before any old file goes.
       As many levels as recover_savefile() looks for */
#ifdef CROSS_TO_3DS
    nh3ds_level_files(there, SIZE(there), NEWFILE_SUFFIX);
#endif
    for (pass = 0; pass < 2 && state != emptyfile; ++pass)
        for (lev = 1; lev < 256 && state != emptyfile; ++lev) {
#ifdef CROSS_TO_3DS
            if (!there[lev])
                continue;
#endif
            set_levelfile_name(gl.lock, lev);
            fq_lock = fqname(gl.lock, LEVELPREFIX, 0);
            (void) beside_name(newname, sizeof newname, fq_lock,
                               NEWFILE_SUFFIX);
            state = file_state(newname);
            if (state == unreadable
                || (pass == 1 && state != nofile
                    && !replace_file(newname, fq_lock))) {
                set_levelfile_name(gl.lock, 0);
                return FALSE;
            }
        }

    set_levelfile_name(gl.lock, 0);
    if (state == emptyfile) {
        (void) unlink(allname); /* so the old ones have to do */
        return TRUE;
    }
    fq_lock = fqname(gl.lock, LEVELPREFIX, 0);
    return replace_file(allname, fq_lock);
}

/* before the start looks for a game that was cut off: where a file is replaced
   in two steps, its #0 may be there under the other name only. All other files
   are in place then */
void
find_levelfile0(void)
{
#ifdef ONE_SUFFIX_ONLY
    char allname[NEWNAMESIZE];
    const char *fq_lock;

    set_levelfile_name(gl.lock, 0);
    fq_lock = fqname(gl.lock, LEVELPREFIX, 0);
    if (file_state(fq_lock) == nofile)
        (void) rename(beside_name(allname, sizeof allname, fq_lock,
                                  ALLFILES_SUFFIX), fq_lock);
#endif
}

/* gl.lock is ours now: remove what a game that was cut off may have left
   beside its level files */
void
tidy_levelfiles(void)
{
    char newname[NEWNAMESIZE];
    const char *fq_lock;
    int lev;

    for (lev = 0; lev <= MAXDUNGEON * MAXLEVEL + 1; ++lev) {
#ifdef ONE_SUFFIX_ONLY
        if (lev > 0xff)
            break; /* beside_name() would start again from 0 */
#endif
        set_levelfile_name(gl.lock, lev);
        fq_lock = fqname(gl.lock, LEVELPREFIX, 0);
        (void) unlink(beside_name(newname, sizeof newname, fq_lock,
                                  NEWFILE_SUFFIX));
        if (!lev)
            (void) unlink(beside_name(newname, sizeof newname, fq_lock,
                                      ALLFILES_SUFFIX));
    }
    set_levelfile_name(gl.lock, 0);
}

NHFILE *
open_levelfile(int lev, char errbuf[])
{
    char newname[NEWNAMESIZE];
    const char *fq_lock;
    NHFILE *nhfp = (NHFILE *) 0;

    if (errbuf)
        *errbuf = '\0';
    set_levelfile_name(gl.lock, lev);
    fq_lock = fqname(gl.lock, LEVELPREFIX, 0);
    if (level_held[lev]) {
        fq_lock = beside_name(newname, sizeof newname, fq_lock,
                              NEWFILE_SUFFIX);
    } else if (!lev && levels_marked) {
        fq_lock = beside_name(newname, sizeof newname, fq_lock,
                              ALLFILES_SUFFIX);
    }
    nhfp = new_nhfile();
    if (nhfp) {
        nhfp->mode = READING;
        nhfp->structlevel = TRUE; /* do set this TRUE for levelfiles */
        nhfp->fieldlevel = FALSE; /* do not set this TRUE for levelfiles */
        nhfp->addinfo = FALSE;
        nhfp->style.deflt = FALSE;
        nhfp->style.binary = TRUE;
        nhfp->ftype = NHF_LEVELFILE;
        nhfp->fnidx = historical;
        nhfp->fd = -1;
        nhfp->fpdef = (FILE *) 0;
    }
    if (nhfp && nhfp->structlevel) {
#ifdef MAC68K
        nhfp->fd = macopen(fq_lock, O_RDONLY | O_BINARY, LEVL_TYPE);
#else
        nhfp->fd = open(fq_lock, O_RDONLY | O_BINARY, 0);
#endif

        /* for failure, return an explanation that our caller can use;
           settle for `lock' instead of `fq_lock' because the latter
           might end up being too big for nethack's BUFSZ */
        if (nhfp->fd < 0 && errbuf)
            Sprintf(errbuf,
                    "Cannot open file \"%s\" for level %d (errno %d).",
                    gl.lock, lev, errno);
#if defined(MSDOS) || defined(WIN32)
        if (nhfp->fd >= 0)
            (void) setmode(nhfp->fd, O_BINARY);
#endif
    }
    nhfp = viable_nhfile(nhfp);
    return nhfp;
}

void
delete_levelfile(int lev)
{
    char newname[NEWNAMESIZE];
    const char *fq_lock;

    /*
     * Level 0 might be created by port specific code that doesn't
     * call create_levfile(), so always assume that it exists.
     */
    if (lev == 0
        || (svl.level_info[lev].flags & (LFILE_EXISTS | LFILE_OBSOLETE))) {
        set_levelfile_name(gl.lock, lev);
        fq_lock = fqname(gl.lock, LEVELPREFIX, 0);
        (void) unlink(fq_lock);
        if (level_held[lev]) {
            (void) unlink(beside_name(newname, sizeof newname, fq_lock,
                                      NEWFILE_SUFFIX));
            level_held[lev] = FALSE;
        }
        if (!lev && levels_marked) {
            (void) unlink(beside_name(newname, sizeof newname, fq_lock,
                                      ALLFILES_SUFFIX));
            levels_marked = FALSE;
        }
        svl.level_info[lev].flags &= ~(LFILE_EXISTS | LFILE_OBSOLETE);
    }
}

void
clearlocks(void)
{
    int x;

    if (program_state.preserve_locks)
        return;
    drop_kept_savefile(FALSE); /* the game is over */
#ifndef NO_SIGNAL
    (void) signal(SIGINT, SIG_IGN);
#if defined(UNIX) || defined(VMS)
    sethanguphandler((void (*)(int)) SIG_IGN);
#endif
#endif /* NO_SIGNAL */
    /* can't access maxledgerno() before dungeons are created -dlc */
    for (x = (svn.n_dgns ? maxledgerno() : 0); x >= 0; x--)
        delete_levelfile(x); /* not all levels need be present */

#ifdef WHEREIS_FILE
    delete_whereis();
#endif
}

#if defined(SELECTSAVED)
/* qsort comparison routine */
staticfn int QSORTCALLBACK
strcmp_wrap(const void *p, const void *q)
{
    return strcmp(*(char **) p, *(char **) q);
}
#endif

#ifdef WHEREIS_FILE
/* Set the filename for the whereis file */
staticfn void
set_whereisfile(void)
{
    char *p = (char *) strstr(whereis_file, "%n");

    if (p) {
        char playerbuf[PL_NSIZ + 4], newbuf[sizeof whereis_file], *q;

        /* regularize() may shorten the name but never lengthens it */
        copynchars(playerbuf, svp.plname, (int) sizeof playerbuf - 1);
        regularize(playerbuf);
        /* a '%' left in the name could spell "%n" and be expanded
           again on every later write */
        for (q = playerbuf; (q = strchr(q, '%')) != 0; )
            *q = '_';
        /* prefix + regularized name + the part after "%n", truncated
           to fit; a long template and a long name can't overflow */
        Snprintf(newbuf, sizeof newbuf, "%.*s%s%s",
                 (int) (p - whereis_file), whereis_file, playerbuf, p + 2);
        Strcpy(whereis_file, newbuf);
    }
}

/* Write out information about current game to plname.whereis */
staticfn void
write_whereis(boolean playing) /* < True if game is running */
{
    FILE* fp;
    char whereis_work[512];
    long score = 0L;

    if (!program_state.something_worth_saving)
        return;
    if (strstr(whereis_file, "%n"))
        set_whereisfile();
#ifdef SCORE_ON_BOTL
    score = botl_score();
#endif

    /* construct the whereis string; bounded, so a future field can't
       overflow the buffer.
       conduct is always 0: the field is kept so the record layout stays
       stable for whatever parses it, but encodeconduct() is staticfn in
       topten.c and not reachable from here */
    Snprintf(whereis_work, sizeof whereis_work,
             "player=%s:depth=%d:dnum=%d:dname=%s:"
             "hp=%d:maxhp=%d:turns=%ld:score=%ld:"
             "role=%s:race=%s:gender=%s:align=%s:"
             "conduct=0x%lx:amulet=%d:ascended=%d:"
             "playing=%d\n",
             svp.plname,
             depth(&u.uz),
             u.uz.dnum,
             svd.dungeons[u.uz.dnum].dname,
             u.uhp,
             u.uhpmax,
             svm.moves,
             score,
             gu.urole.filecode,
             gu.urace.filecode,
             genders[flags.female].filecode,
             aligns[u.ualign.type == A_NONE
                    ? 3 : 1 - u.ualign.type].filecode,
             0L,
             u.uhave.amulet ? 1 : 0,
             u.uevent.ascended ? 2 : *svk.killer.name ? 1 : 0,
             playing);

    fp = fopen_datafile(whereis_file, "w", LEVELPREFIX);
    if (fp) {
#ifdef UNIX
        mode_t whereismode = S_IRUSR | S_IWUSR | S_IRGRP | S_IWGRP | S_IROTH;
        chmod(fqname(whereis_file, LEVELPREFIX, 2), whereismode);
#endif
        fwrite(whereis_work, strlen(whereis_work), 1, fp);
        fclose(fp);
    } else {
        pline("Can't open %s for output.", whereis_file);
        pline("No whereis file created.");
    }
}

/* SIGUSR1 handler: something outside the game (the web front end) is asking
   for a refresh.  Only set a flag here -- write_whereis() calls fopen() and
   malloc(), which are not async-signal-safe and can deadlock against the
   main line we just interrupted.  ck_whereis() does the work next turn. */
void
signal_whereis(int sig_unused UNUSED)
{
    whereis_signalled = 1;
}

/* called once per turn from moveloop_core() */
void
ck_whereis(void)
{
    if (whereis_signalled) {
        whereis_signalled = 0;
        touch_whereis();
    }
}

void
touch_whereis(void)
{
    write_whereis(TRUE);
}

void
delete_whereis(void)
{
    if (program_state.something_worth_saving) {
        /* if we have valid data to write, just write it but specify that the
         * game isn't active ("playing=0") */
        write_whereis(FALSE);
    } else {
        /* data may be unavailable for writing, so remove the file instead;
         * must go through fqname() -- the template is relative and we have
         * chdir()'d to HACKDIR, while the file lives under VAR_PLAYGROUND */
        if (strstr(whereis_file, "%n"))
            set_whereisfile();
        (void) unlink(fqname(whereis_file, LEVELPREFIX, 0));
    }
}
#endif /* WHEREIS_FILE */

#ifdef WISH_TRACKER
static const char wish_tracker_file[] =
#ifdef UNIX
    "wishtracker";
#else
    "wishes.txt";
#endif

/* append a line for this wish to the wishtracker file all games share */
void
trackwish(const char *wishstring)
{
    FILE *fp;
    time_t now;

    if (discover) /* explore mode wishes stay out, as in the livelog */
        return;
    if ((fp = fopen_datafile(wish_tracker_file, "a", SCOREPREFIX)) != 0) {
        now = getnow();
        (void) fprintf(fp, "%s wished for %s (%ld%s wish, on T:%ld"
                           " on %08ld at %06ld hrs)\n",
                       svp.plname, wishstring, u.uconduct.wishes,
                       ordin((int) u.uconduct.wishes), svm.moves,
                       yyyymmdd(now), hhmmss(now));
        (void) fclose(fp);
    }
}
#endif /* WISH_TRACKER */

/* ----------  END LEVEL FILE HANDLING ----------- */

/* ----------  BEGIN BONES FILE HANDLING ----------- */

/* set up "file" to be file name for retrieving bones, and return a
 * bonesid to be read/written in the bones file.
 */
staticfn char *
set_bonesfile_name(char *file, d_level *lev)
{
    s_level *sptr;
    char *dptr;

    /*
     * "bonD0.nn"   = bones for level nn in the main dungeon;
     * "bonM0.T"    = bones for Minetown;
     * "bonQBar.n"  = bones for level n in the Barbarian quest;
     * "bon3D0.nn"  = \
     * "bon3M0.T"   =  > same as above, but for bones pool #3.
     * "bon3QBar.n" = /
     *
     * Return value for content validation skips "bon" and the
     * pool number (if present), making it feasible for the admin
     * to manually move a bones file from one pool to another by
     * renaming it.
     */
    Strcpy(file, "bon");
#ifdef SYSCF
    if (sysopt.bones_pools > 1) {
        unsigned poolnum = min((unsigned) sysopt.bones_pools, 10);

        poolnum = (unsigned) ubirthday % poolnum; /* 0..9 */
        Sprintf(eos(file), "%u", poolnum);
    }
#endif
    dptr = eos(file);
    /* when this naming scheme was adopted, 'filecode' was one letter;
       3.3.0 turned it into a three letter string for quest levels */
    Sprintf(dptr, "%c%s", svd.dungeons[lev->dnum].boneid,
            In_quest(lev) ? gu.urole.filecode : "0");
    if ((sptr = Is_special(lev)) != 0)
        Sprintf(eos(dptr), ".%c", sptr->boneid);
    else
        Sprintf(eos(dptr), ".%d", lev->dlevel);
#ifdef VMS
    Strcat(dptr, ";1");
#endif
    return dptr;
}

/* set up temporary file name for writing bones, to avoid another game's
 * trying to read from an uncompleted bones file.  we want an uncontentious
 * name, so use one in the namespace reserved for this game's level files.
 * (we are not reading or writing level files while writing bones files, so
 * the same array may be used instead of copying.)
 */
staticfn char *
set_bonestemp_name(void)
{
    char *tf;

    tf = strrchr(gl.lock, '.');
    if (!tf)
        tf = eos(gl.lock);
    Sprintf(tf, ".bn");
#ifdef VMS
    Strcat(tf, ";1");
#endif
    return gl.lock;
}

NHFILE *
create_bonesfile(d_level *lev, char **bonesid, char errbuf[])
{
    const char *file;
    NHFILE *nhfp = (NHFILE *) 0;
    int failed = 0;
#if defined(WIN32)
    errno_t err;
#endif

    if (errbuf)
        *errbuf = '\0';
    *bonesid = set_bonesfile_name(gb.bones, lev);
    file = set_bonestemp_name();
    file = fqname(file, BONESPREFIX, 0);

    nhfp = new_nhfile();
    if (nhfp) {
        nhfp->ftype = NHF_BONESFILE;
        nhfp->mode = WRITING;
        nhfp->structlevel = TRUE;
        nhfp->fieldlevel = FALSE;
        nhfp->addinfo = TRUE;
        nhfp->style.deflt = TRUE;
        nhfp->style.binary = TRUE;
        nhfp->fnidx = historical;
        nhfp->fd = -1;
        nhfp->fpdef = (FILE *) 0;
        if (nhfp->fpdef) {
#ifdef SAVEFILE_DEBUGGING
            nhfp->fpdebug = fopen_userfile("create_bonesfile-debug.log", "a");
#endif
        } else {
            failed = errno;
        }
        if (nhfp->structlevel) {
#if defined(MICRO)
            /* Use O_TRUNC to force the file to be shortened if it already
             * exists and is currently longer.
             */
            nhfp->fd = open(file,
                            O_WRONLY | O_CREAT | O_TRUNC | O_BINARY, FCMASK);
#elif defined(WIN32)
            err = _sopen_s(&nhfp->fd, file,
                           O_WRONLY | O_CREAT | O_TRUNC | O_BINARY,
                           _SH_DENYRW, _S_IREAD | _S_IWRITE);
#else /* ?MICRO || WIN32 */
/* implies UNIX or MAC68K (MAC68K is for OS9 or earlier) */
#ifdef MAC68K
            nhfp->fd = maccreat(file, BONE_TYPE);
#else
            nhfp->fd = creat(file, FCMASK);
#endif  /* ?MAC68K */
#endif  /* ?MICRO || WIN32 */
            if (nhfp->fd < 0)
                failed = errno;
            else
                bw_report(nhfp->fd);
#if defined(MSDOS) || defined(WIN32)
            if (nhfp->fd >= 0)
                (void) setmode(nhfp->fd, O_BINARY);
#endif
        }
        if (failed && errbuf)  /* failure explanation */
            Sprintf(errbuf, "Cannot create bones \"%s\", id %s (errno %d).",
                    gl.lock, *bonesid, errno);
    }
#if defined(VMS) && !defined(SECURE)
    /*
       Re-protect bones file with world:read+write+execute+delete access.
       umask() doesn't seem very reliable; also, vaxcrtl won't let us set
       delete access without write access, which is what's really wanted.
       Can't simply create it with the desired protection because creat
       ANDs the mask with the user's default protection, which usually
       denies some or all access to world.
     */
    (void) chmod(file, FCMASK | 007); /* allow other users full access */
#endif /* VMS && !SECURE */

    nhfp = viable_nhfile(nhfp);
    return nhfp;
}

/* close a bones file that has been written to its end and move it to its
   proper name; if not all of it could be written or it can't be put there,
   there are no bones, see why_not_written() */
boolean
commit_bonesfile(NHFILE *nhfp, d_level *lev)
{
    const char *fq_bones, *tempname;
    unsigned long lth;
    boolean ok;

    /* the last thing in the file is the length of all that comes before it,
       see bones_complete(); bw_failure() empties the buffer */
    (void) bw_failure(nhfp->fd);
    lth = (unsigned long) lseek(nhfp->fd, (off_t) 0, SEEK_CUR);
    Sfo_ulong(nhfp, &lth, "bones-length");

    ok = nhfile_complete(nhfp, TRUE);
    if (!shut_nhfile(nhfp))
        ok = FALSE;

    (void) set_bonesfile_name(gb.bones, lev);
    fq_bones = fqname(gb.bones, BONESPREFIX, 0);
    tempname = set_bonestemp_name();
    tempname = fqname(tempname, BONESPREFIX, 1);

    if (ok) {
#if (defined(SYSV) && !defined(SVR4)) || defined(GENIX)
        /* old SYSVs don't have rename.  Some SVR3's may, but since they
         * also have link/unlink, it doesn't matter. :-)
         */
        (void) unlink(fq_bones);
        ok = (link(tempname, fq_bones) == 0);
#else
        ok = (rename(tempname, fq_bones) == 0);
#endif
        if (!ok)
            write_errno = errno;
    }
    (void) unlink(tempname); /* no effect if it has been renamed */
    return ok;
}

/* is a bones file as long as commit_bonesfile() says it was? If the power
   failed or a copy of it was cut short, part of it is missing or blank, and
   getlev() has no way back once it has started */
boolean
bones_complete(NHFILE *nhfp)
{
    unsigned long lth = 0L;
    long size = (long) lseek(nhfp->fd, (off_t) 0, SEEK_END),
         rest = size - (long) sizeof lth;
    boolean ok = FALSE;

    if (rest > 0L && lseek(nhfp->fd, (off_t) rest, SEEK_SET) != (off_t) -1
        && read(nhfp->fd, (genericptr_t) &lth, sizeof lth)
           == (int) sizeof lth)
        ok = (lth == (unsigned long) rest);
    rewind_nhfile(nhfp);
    return ok;
}

/* the bones file that has just been read ends this game: keep it for
   somebody to look at, but under a name that no other game looks for; it has
   to be closed */
void
set_bonesfile_aside(void)
{
    char bakname[FQN_MAX_FILENAME + (int) sizeof BAKFILE_SUFFIX];
    const char *fq_bones = fqname(gb.bones, BONESPREFIX, 0);

    if (!replace_file(fq_bones,
                      beside_name(bakname, sizeof bakname, fq_bones,
                                  BAKFILE_SUFFIX)))
        (void) unlink(fq_bones);
}

NHFILE *
open_bonesfile(d_level *lev, char **bonesid)
{
    const char *fq_bones;
    NHFILE *nhfp = (NHFILE *) 0;
#if defined(WIN32)
    errno_t err UNUSED;
#endif

    *bonesid = set_bonesfile_name(gb.bones, lev);
    fq_bones = fqname(gb.bones, BONESPREFIX, 0);
    nh_uncompress(fq_bones);  /* no effect if nonexistent */

    nhfp = new_nhfile();
    if (nhfp) {
#if defined(WIN32) && defined(DEBUG)
        if (nhfp->fd >= 0)
            impossible("bones file NHFILE * has odd fd (%d)", nhfp->fd);
#endif
        nhfp->structlevel = TRUE;
        nhfp->fieldlevel = FALSE;
        nhfp->ftype = NHF_BONESFILE;
        nhfp->mode = READING;
        nhfp->addinfo = TRUE;
        nhfp->style.deflt = TRUE;
        nhfp->style.binary = (sysopt.bonesformat[0] != exportascii);
        nhfp->fnidx = sysopt.bonesformat[0];
        nhfp->fd = -1;
        nhfp->fpdef = (FILE *) 0;
        if (nhfp->fpdef) {
#ifdef SAVEFILE_DEBUGGING
            nhfp->fpdebug = fopen_userfile("open_bonesfile-debug.log", "a");
#endif
        }
        if (nhfp->structlevel) {
#if defined(MAC68K)
            nhfp->fd = macopen(fq_bones, O_RDONLY | O_BINARY, BONE_TYPE);
#elif defined(WIN32)
            err = _sopen_s(&nhfp->fd, fq_bones, _O_RDONLY | _O_BINARY,
                           _SH_DENYRW, _S_IREAD | _S_IWRITE);
#else
            nhfp->fd = open(fq_bones, O_RDONLY | O_BINARY, 0);
#endif
#if defined(MSDOS) || defined(WIN32)
            if (nhfp->fd >= 0)
                (void) setmode(nhfp->fd, O_BINARY);
#endif
        }
    }
    nhfp = viable_nhfile(nhfp);
    return nhfp;
}

int
delete_bonesfile(d_level *lev)
{
    int reslt;

    (void) set_bonesfile_name(gb.bones, lev);
    reslt = unlink(fqname(gb.bones, BONESPREFIX, 0));
    delete_convertedfile(fqname(gb.bones, BONESPREFIX, 0));
    return !(reslt < 0);
}

/* assume we're compressing the recently read or created bonesfile, so the
 * file name is already set properly */
void
compress_bonesfile(void)
{
    nh_sfconvert(fqname(gb.bones, BONESPREFIX, 0));
    nh_compress(fqname(gb.bones, BONESPREFIX, 0));
}
#endif /* !SFCTOOL */

/* ----------  END BONES FILE HANDLING ----------- */

/* ----------  BEGIN SAVE FILE HANDLING ----------- */

/* set savefile name in OS-dependent manner from pre-existing svp.plname,
 * avoiding troublesome characters */
void
set_savefile_name(boolean regularize_it)
{
    int regoffset = 0, overflow = 0,
        indicator_spot = 0; /* 0=no indicator, 1=before ext, 2=after ext */
    const char *postappend = (const char *) 0,
               *sfindicator = (const char *) 0;
#if defined(WIN32)
    char tmp[BUFSZ];
#endif

#ifdef VMS
    Sprintf(gs.SAVEF, "[.save]%d%s", getuid(), svp.plname);
    regoffset = 7;
    indicator_spot = 1;
    postappend = ";1";
#endif
#if defined(WIN32)
    if (regularize_it) {
        static const char okchars[]
            = "*ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_-.";
        const char *legal = okchars;

        ++legal; /* skip '*' wildcard character */
        (void) fname_encode(legal, '%', svp.plname, tmp, sizeof tmp);
    } else {
        Sprintf(tmp, "%s", svp.plname);
    }
    if (strlen(tmp) < (SAVESIZE - 1))
        Strcpy(gs.SAVEF, tmp);
    else
        overflow = 1;
    indicator_spot = 1;
    regularize_it = FALSE;
#endif
#ifdef UNIX
    Sprintf(gs.SAVEF, "save/%d%s", (int) getuid(), svp.plname);
    regoffset = 5;
    indicator_spot = 2;
#endif
#if defined(MSDOS)
    if (strlen(gs.SAVEP) < (SAVESIZE - 1))
        Strcpy(gs.SAVEF, gs.SAVEP);
    if (strlen(gs.SAVEF) < (SAVESIZE - 1))
        (void) strncat(gs.SAVEF, svp.plname, (SAVESIZE - strlen(gs.SAVEF)));
#endif
#if defined(MAC68K)
    /* Mac: "<plname>.sav" (extension added below); macfile.c puts it
       in the Saves folder */
    Sprintf(gs.SAVEF, "%.*s", MAC_FNAME_PLMAX, svp.plname);
#elif defined(MICRO) && !defined(WIN32) && !defined(MSDOS)
    if (strlen(gs.SAVEP) < (SAVESIZE - 1))
        Strcpy(gs.SAVEF, gs.SAVEP);
    {
        int i = strlen(gs.SAVEP);
#ifdef AMIGA
        /* svp.plname has to share space with gs.SAVEP and ".sav" */
        (void) strncat(gs.SAVEF, svp.plname,
                       FILENAME - i - strlen(SAVE_EXTENSION));
#else
        (void) strncat(gs.SAVEF, svp.plname, 8);
#endif
        regoffset = i;
    }
#endif /* MICRO */

    if (regularize_it)
         regularize(gs.SAVEF + regoffset);
    if (indicator_spot == 1 && sfindicator && !overflow) {
        if (strlen(gs.SAVEF) + strlen(sfindicator) < (SAVESIZE - 1))
            Strcat(gs.SAVEF, sfindicator);
        else
            overflow = 2;
    }
#ifdef SAVE_EXTENSION
    /* (0) is placed in brackets below so that the [&& !overflow] is
       explicit dead code (the ">" comparison is detected as always
       FALSE at compile-time). Done to appease clang's -Wunreachable-code */
    if (strlen(SAVE_EXTENSION) > (0) && !overflow) {
        if (strlen(gs.SAVEF) + strlen(SAVE_EXTENSION) < (SAVESIZE - 1)) {
            Strcat(gs.SAVEF, SAVE_EXTENSION);
        } else
            overflow = 3;
    }
#endif
    if (indicator_spot == 2 && sfindicator && !overflow) {
        if (strlen(gs.SAVEF) + strlen(sfindicator) < (SAVESIZE - 1))
           Strcat(gs.SAVEF, sfindicator);
        else
            overflow = 4;
    }
    if (postappend && !overflow) {
        if (strlen(gs.SAVEF) + strlen(postappend) < (SAVESIZE - 1))
            Strcat(gs.SAVEF, postappend);
        else
            overflow = 5;
    }
#if (NH_DEVEL_STATUS != NH_STATUS_RELEASED)
    if (overflow)
        impossible("set_savefile_name() couldn't complete"
                   " without overflow %d",
                   overflow);
#endif
}

#ifndef SFCTOOL
#ifdef INSURANCE
void
save_savefile_name(NHFILE *nhfp)
{
    Sfo_char(nhfp, gs.SAVEF, "savefile_name", sizeof(gs.SAVEF));
}
#endif

#ifndef MICRO
/* change pre-existing savefile name to indicate an error savefile */
void
set_error_savefile(void)
{
#ifdef VMS
    {
        char *semi_colon = strrchr(gs.SAVEF, ';');

        if (semi_colon)
            *semi_colon = '\0';
    }
    Strcat(gs.SAVEF, ".e;1");
#else
#ifdef MAC68K
    {
        /* swap ".sav" for ".err": same length, still in the Saves folder */
        size_t n = strlen(gs.SAVEF), e = strlen(SAVE_EXTENSION);

        if (n >= e && !strcmp(gs.SAVEF + n - e, SAVE_EXTENSION))
            gs.SAVEF[n - e] = '\0';
        Strcat(gs.SAVEF, MAC_ERRSAVE_EXT);
    }
#else
    /* SAVESIZE leaves no room for ".e" on WIN32 (SAVEX is ""), so a name
       already at the limit keeps its regular form rather than overrun */
    if (strlen(gs.SAVEF) + sizeof ".e" <= sizeof gs.SAVEF)
        Strcat(gs.SAVEF, ".e");
#endif
#endif
}
#endif

/* create save file, overwriting one if it already exists */
NHFILE *
create_savefile(void)
{
    const char *fq_save;
    NHFILE *nhfp = (NHFILE *) 0;
    boolean do_historical = TRUE;

    fq_save = fqname(gs.SAVEF, SAVEPREFIX, 0);
    nhfp = new_nhfile();
    if (nhfp) {
        nhfp->ftype = NHF_SAVEFILE;
        nhfp->mode = WRITING;
        if (program_state.in_self_recover || do_historical) {
            nhUse(do_historical);
            nhfp->structlevel = TRUE;
            nhfp->fieldlevel = FALSE;
            nhfp->addinfo = FALSE;
            nhfp->style.deflt = FALSE;
            nhfp->style.binary = TRUE;
            nhfp->fnidx = historical;
            nhfp->fd = -1;
            nhfp->fpdef = (FILE *) 0;
#ifdef SAVEFILE_DEBUGGING
            nhfp->fplog = fopen_userfile("create-savefile.log", "w");
#endif
            nhfp->fd = creat_beside(nhfp, fq_save);
#if defined(MSDOS) || defined(WIN32)
            if (nhfp->fd >= 0)
                (void) setmode(nhfp->fd, O_BINARY);
#endif
            if (nhfp->fd >= 0)
                bw_report(nhfp->fd);
        }
    }
#if defined(VMS) && !defined(SECURE)
    /*
       Make sure the save file is owned by the current process.  That's
       the default for non-privileged users, but for priv'd users the
       file will be owned by the directory's owner instead of the user.
    */
#undef getuid
    (void) chown(fq_save, getuid(), getgid());
#define getuid() vms_getuid()
#endif /* VMS && !SECURE */

    nhfp = viable_nhfile(nhfp);
    return nhfp;
}

/* open savefile for reading */
NHFILE *
open_savefile(void)
{
    const char *fq_save;
    NHFILE *nhfp = (NHFILE *) 0;
    boolean do_historical = TRUE;

    fq_save = fqname(gs.SAVEF, SAVEPREFIX, 0);
    nhfp = new_nhfile();
    if (nhfp) {
        nhfp->ftype = NHF_SAVEFILE;
        nhfp->mode = READING;
        if (program_state.in_self_recover || do_historical) {
            do_historical = TRUE;       /* force it */
            nhUse(do_historical);
            nhfp->structlevel = TRUE;
            nhfp->fieldlevel = FALSE;
            nhfp->addinfo = FALSE;
            nhfp->style.deflt = FALSE;
            nhfp->style.binary = TRUE;
            nhfp->fnidx = historical;
            nhfp->fd = -1;
            nhfp->fpdef = (FILE *) 0;
#ifdef SAVEFILE_DEBUGGING
            nhfp->fplog = fopen_userfile("open-savefile.log", "w");
#endif
        }
#ifdef MAC68K
        nhfp->fd = macopen(fq_save, O_RDONLY | O_BINARY, SAVE_TYPE);
#else
        nhfp->fd = open(fq_save, O_RDONLY | O_BINARY, 0);
#endif
#if defined(MSDOS) || defined(WIN32)
        if (nhfp->fd >= 0)
            (void) setmode(nhfp->fd, O_BINARY);
#endif
    }
    nhfp = viable_nhfile(nhfp);
    return nhfp;
}

/* delete savefile */
int
delete_savefile(void)
{
    const char *sfname = fqname(gs.SAVEF, SAVEPREFIX, 0);

    (void) unlink(sfname);
    (void) delete_convertedfile(sfname);
    return 0; /* for restore_saved_game() (ex-xxxmain.c) test */
}

/* give the save file another name, under which nobody is going to look for it,
   and tell what that is; it has to be closed */
boolean
set_savefile_aside(char *bakname, size_t bufsz)
{
    const char *fq_save = fqname(gs.SAVEF, SAVEPREFIX, 0);

#ifdef UNIX
    /* main() has made it unreadable for the time of the restore */
    (void) chmod(fq_save, FCMASK);
#endif
    (void) beside_name(bakname, bufsz, fq_save, BAKFILE_SUFFIX);
    return replace_file(fq_save, bakname);
}

static char kept_savef[SAVESIZE]; /* gs.SAVEF at the time of the restore */

/* a game has been restored, but there is no checkpoint of it yet: until there
   is one, the save file has to stay */
void
keep_savefile(void)
{
    Strcpy(kept_savef, gs.SAVEF);
    program_state.save_kept = 1;
}

/* is it that file which a save would replace now? */
boolean
savefile_is_kept(void)
{
    return (boolean) (program_state.save_kept
                      && !strcmp(kept_savef, gs.SAVEF));
}

/* the save file that keep_savefile() left in place isn't needed any more:
   there is a checkpoint or a newer save, or the game is over and must not be
   played again from there */
void
drop_kept_savefile(
    boolean saved) /* a save has just been written as gs.SAVEF */
{
    char savef[SAVESIZE];
#if defined(COMPRESS) && defined(COMPRESS_EXTENSION)
    char cfn[FQN_MAX_FILENAME + (int) sizeof COMPRESS_EXTENSION];
#endif
    boolean replaced = (saved && savefile_is_kept());

    if (!program_state.save_kept)
        return;
    program_state.save_kept = 0;
#if defined(COMPRESS) && defined(COMPRESS_EXTENSION)
    /* nh_uncompress() has removed the compressed one, unless it couldn't be
       unpacked and there was the other one to go on with; it is out of date
       in any case, and the next start would prefer it */
    Snprintf(cfn, sizeof cfn, "%s%s", fqname(kept_savef, SAVEPREFIX, 0),
             COMPRESS_EXTENSION);
    (void) unlink(cfn);
#endif
    if (replaced)
        return;
    Strcpy(savef, gs.SAVEF); /* a panic save has another name */
    Strcpy(gs.SAVEF, kept_savef);
    (void) delete_savefile();
    Strcpy(gs.SAVEF, savef);
}

/* give up on a save file that isn't complete; one that was written beside
   the old one leaves that alone, any other has overwritten it already */
void
discard_savefile(NHFILE *nhfp)
{
    boolean beside = (nhfp->finalname != (char *) 0);

    close_nhfile(nhfp);
    if (!beside)
        (void) delete_savefile();
}

#ifdef CHECK_PANIC_SAVE
/* copy a file byte for byte; both names are already fqname()-resolved;
   not called copy_file(): a port's main file may define one of its own,
   and a build that turns staticfn into nothing would link both */
staticfn boolean
copy_savefile(const char *from, const char *to)
{
    int ifd, ofd;
    boolean ok;

    if ((ifd = open(from, O_RDONLY | O_BINARY, 0)) < 0)
        return FALSE;
    if ((ofd = open(to, O_WRONLY | O_BINARY | O_CREAT | O_TRUNC,
                    FCMASK)) < 0) {
        (void) nhclose(ifd);
        return FALSE;
    }
    ok = copy_bytes(ifd, ofd);
    (void) nhclose(ifd);
    (void) nhclose(ofd);
    if (!ok)
        (void) unlink(to);
    return ok;
}

/* is a file there? fopen() checks with the effective ids, as the game's
   own opens do; any failure but "no such file" (mode 0, an unsearchable
   directory) counts as present so that callers fail closed */
staticfn boolean
file_present(const char *name)
{
    FILE *fp;

    if ((fp = fopen(name, RDBMODE)) != NULL) {
        (void) fclose(fp);
        return TRUE;
    }
    return (errno != ENOENT);
}

/* panic() writes a complete save under the error name (see
   set_error_savefile()), and check_panic_save() has found one while
   there is no regular save. Offer to recover it: keep a copy, then
   rename it into the regular slot so the normal restore path loads it.
   Declining keeps the panic save and starts a new game; it is offered
   again whenever there is no regular save. Returns TRUE when the
   regular slot now holds the save, with SAVEF back to the regular name */
staticfn boolean
recover_panic_save(void)
{
    char regbase[SAVESIZE];
    char regfile[FQN_MAX_FILENAME + 8], panicfile[FQN_MAX_FILENAME + 8];
    char plainfile[FQN_MAX_FILENAME + 8], bakfile[FQN_MAX_FILENAME + 12];

    /* a prompt is required; skip if we cannot ask */
    if (!iflags.window_inited)
        return FALSE;

    /* set_error_savefile() appends to SAVEF in place, so put the
       regular name back before anything can return */
    Strcpy(regbase, gs.SAVEF);
    Strcpy(regfile, fqname(gs.SAVEF, SAVEPREFIX, 0));
    set_error_savefile();
    Strcpy(panicfile, fqname(gs.SAVEF, SAVEPREFIX, 0));
    Strcpy(gs.SAVEF, regbase);
    /* the panic save is normally compressed; check_panic_save() also
       accepts one that has been uncompressed by hand */
    Strcpy(plainfile, panicfile);

    /* a regular save that exists but could not be opened (a failed
       uncompress leaves only the compressed file; an interrupted
       restore leaves it mode 0) must not be replaced by the rename */
    if (file_present(regfile))
        return FALSE;
#ifdef COMPRESS_EXTENSION
    {
        char cfn[FQN_MAX_FILENAME + 8];

        Snprintf(cfn, sizeof cfn, "%s%s", regfile, COMPRESS_EXTENSION);
        if (file_present(cfn))
            return FALSE;
        Snprintf(cfn, sizeof cfn, "%s%s", panicfile, COMPRESS_EXTENSION);
        if (file_present(cfn)) {
            Strcpy(panicfile, cfn);
            Strcat(regfile, COMPRESS_EXTENSION);
        }
    }
#endif

    if (y_n("There is no regular save file but there is a panic one.  "
            "Attempt to recover it?") != 'y')
        return FALSE;

    /* keep a copy for examination; the ".bak" name is never offered */
    Snprintf(bakfile, sizeof bakfile, "%s.bak", panicfile);
    (void) copy_savefile(panicfile, bakfile); /* best effort */

    if (rename(panicfile, regfile) != 0) {
        pline("Unable to prepare the recovered save file.");
        return FALSE;
    }
    /* an uncompressed copy left beside the compressed one (gzip
       interrupted before removing its input) would be offered again
       after this game ends; set it aside with the other copy */
    if (strcmp(plainfile, panicfile) && file_present(plainfile)) {
        Snprintf(bakfile, sizeof bakfile, "%s.bak", plainfile);
        (void) rename(plainfile, bakfile);
    }
    return TRUE;
}
#endif /* CHECK_PANIC_SAVE */

/* is there a save that hasn't been or can't be unpacked, and no other? */
staticfn boolean
only_compressed(const char *fq_save)
{
#if defined(COMPRESS) && defined(COMPRESS_EXTENSION)
    char cfn[FQN_MAX_FILENAME + (int) sizeof COMPRESS_EXTENSION];
    struct stat sbuf;

    Snprintf(cfn, sizeof cfn, "%s%s", fq_save, COMPRESS_EXTENSION);
    return (boolean) (stat(cfn, &sbuf) == 0 && stat(fq_save, &sbuf) != 0);
#else
    nhUse(fq_save);
    return FALSE;
#endif
}

/* if a save was being replaced when the game was cut off, the old one may have
   lost its name before the new one got it; if the new one did get it, the old
   one mustn't come back some day */
staticfn void
find_savefile(const char *fq_save)
{
#ifdef ONE_SUFFIX_ONLY
    char prevname[NEWNAMESIZE];
    int state = file_state(fq_save);

    (void) beside_name(prevname, sizeof prevname, fq_save, PREVFILE_SUFFIX);
    if (state != nofile && state != emptyfile)
        (void) unlink(prevname);
    else if (file_state(prevname) == somefile)
        (void) replace_file(prevname, fq_save);
#else
    nhUse(fq_save);
#endif
}

/* is a save file longer than what validate() and get_plname_from_file() read
   from it? A power cut can leave an empty one */
staticfn boolean
has_save_header(NHFILE *nhfp)
{
    long size = (long) lseek(nhfp->fd, (off_t) 0, SEEK_END);

    rewind_nhfile(nhfp);
    /* the format, the count of the critical sizes and those */
    return (boolean) (size > (long) (2 + get_critical_size_count()
                                     + (int) sizeof (struct version_info)
                                     + (int) sizeof (int) + PL_NSIZ_PLUS));
}

/* try to open up a save file and prepare to restore it */
NHFILE *
restore_saved_game(void)
{
    const char *fq_save;
    NHFILE *nhfp = (NHFILE *) 0;
    int sfstatus = 0;

    set_savefile_name(TRUE);
    fq_save = fqname(gs.SAVEF, SAVEPREFIX, 0);

    find_savefile(fq_save);
    nh_uncompress(fq_save);
    nhfp = open_savefile();
#ifdef CHECK_PANIC_SAVE
    /* no regular save; offer to recover a panic save */
    if (!nhfp && check_panic_save() && recover_panic_save()) {
        fq_save = fqname(gs.SAVEF, SAVEPREFIX, 0);
        nh_uncompress(fq_save);
        nhfp = open_savefile();
    }
#endif
    /* there is a save, but it is damaged or there is no room to unpack it;
       a new hero would replace it sooner or later. check_panic_save() has
       used fqname()'s buffer for another name */
    fq_save = fqname(gs.SAVEF, SAVEPREFIX, 0);
    if (!nhfp && only_compressed(fq_save)
        && (!iflags.window_inited
            || y_n("Your saved game can't be unpacked."
                   "  Start a new one instead?") != 'y')) {
        clearlocks();
        error("%s", "Your saved game is still there.");
    }
    if (nhfp) {
        if (!has_save_header(nhfp))
            damaged_save(nhfp); /* doesn't return */
        if ((sfstatus = validate(nhfp, fq_save, FALSE, 0)) != SF_UPTODATE) {
            close_nhfile(nhfp);
            nhfp = problematic_savefile(sfstatus, fq_save);
        }
    }
    return nhfp;
}

/*
 * This doesn't open any files. It provides a valid (NHFILE *)
 * to provide to functions that take one as a parameter, with
 * only the FREEING bit set.
 *
 * close_nhfile() can, and should, be called on the returned
 * (NHFILE *), and it will handle it correctly.
 */

NHFILE *
get_freeing_nhfile(void)
{
    NHFILE *nhfp = (NHFILE *) 0;

    nhfp = new_nhfile(); /* also sets fd to -1 */
    if (nhfp) {
        nhfp->mode = FREEING;
    }
    return nhfp;
}

/* called if there is no save file for current character */
int
check_panic_save(void)
{
    int result = 0;
#ifdef CHECK_PANIC_SAVE
    FILE *cf;
    const char *savef;

    set_error_savefile();
    savef = fqname(gs.SAVEF, SAVEPREFIX, 0);

    /*
     * This duplicates part of docompress_file().
     * We don't want to start by uncompressing just to check for the
     * file's existence and then have to recompress it.
     */

#ifdef COMPRESS_EXTENSION
    unsigned ln = (unsigned) (strlen(savef) + strlen(COMPRESS_EXTENSION));
    char *cfn = (char *) alloc(ln + 1);

    Strcpy(cfn, savef);
    Strcat(cfn, COMPRESS_EXTENSION);
    if ((cf = fopen(cfn, RDBMODE)) != NULL) {
        (void) fclose(cf);
        result = 1;
    }
    free((genericptr_t) cfn);
#endif /* COMPRESS_EXTENSION */

    if (!result) {
        /* maybe it has already been manually uncompressed */
        if ((cf = fopen(savef, RDBMODE)) != NULL) {
            (void) fclose(cf);
            result = 1;
        }
    }

    set_savefile_name(TRUE); /* reset to normal */
#endif /* CHECK_PANIC_SAVE */
    return result;
}

#if defined(SELECTSAVED)

char *
plname_from_file(
    const char *filename,
    boolean without_wait_synch_per_file, int additional_utd_flags)
{
    NHFILE *nhfp;
    unsigned ln;
    char *result = 0;
    int sfstatus = 0;
    boolean safe_to_recompress = FALSE;
    char *targetfile;

    Strcpy(gs.SAVEF, filename);
#ifdef COMPRESS_EXTENSION
    {
        /* if COMPRESS_EXTENSION is present, strip it off */
        int sln = (int) strlen(gs.SAVEF),
            xln = (int) strlen(COMPRESS_EXTENSION);

        if (sln > xln && !strcmp(&gs.SAVEF[sln - xln], COMPRESS_EXTENSION))
            gs.SAVEF[sln - xln] = '\0';
    }
#endif

    targetfile =
#ifdef VAR_PLAYGROUND
        (char *) fqname(gs.SAVEF, SAVEPREFIX, 0);
#else
        gs.SAVEF;
#endif

    nh_uncompress(targetfile);
    if ((nhfp = open_savefile()) != 0) {
        if (has_save_header(nhfp)
            && (sfstatus = validate(nhfp, filename,
                                    without_wait_synch_per_file,
                                    additional_utd_flags)) == SF_UPTODATE) {
            int plnres = 0;

            /* room for "name+role+race+gend+algn X" where the space before
               X is actually NUL and X is playmode: one of '-', 'X', or 'D' */
            ln = (unsigned) PL_NSIZ_PLUS;
            result = memset((genericptr_t) alloc(ln), '\0', ln);
            plnres = get_plname_from_file(nhfp, result, (size_t) ln, FALSE);
            if (plnres < 0) {
                if (result)
                    free((genericptr_t) result), result = 0;
            }
        }
        close_nhfile(nhfp);
        safe_to_recompress = TRUE;
    }
    if (safe_to_recompress)
        nh_compress(targetfile);
    return result; /* file's plname[]+playmode value */
}
#endif /* defined(SELECTSAVED) */

#define SUPPRESS_WAITSYNCH_PERFILE TRUE
#define ALLOW_WAITSYNCH_PERFILE FALSE

/* get list of saved games owned by current user */
char **
get_saved_games(void)
{
    char **result = NULL;
#if defined(SELECTSAVED)
#if defined(WIN32) || defined(UNIX)
    int n;
#endif
    int j = 0;

#ifdef WIN32
    {
        char *foundfile;
        const char *fq_save;
#if 0
        const char *fq_new_save;
        const char *fq_old_save;
#endif
        char **files = 0;
        int i, count_failures = 0, utd_flags_to_pass_downstream = 0;

        Strcpy(svp.plname, "*");
        set_savefile_name(FALSE);
#if defined(ZLIB_COMP)
        Strcat(gs.SAVEF, COMPRESS_EXTENSION);
#endif
        fq_save = fqname(gs.SAVEF, SAVEPREFIX, 0);

        n = 0;
        foundfile = foundfile_buffer();
        if (findfirst((char *) fq_save)) {
            do {
                ++n;
            } while (findnext());
        }

        if (n > 0) {
            files = (char **) alloc((n + 1) * sizeof (char *)); /* at most */
            (void) memset((genericptr_t) files, 0, (n + 1) * sizeof (char *));
            if (findfirst((char *) fq_save)) {
                i = 0;
                do {
                    files[i++] = dupstr(foundfile);
                } while (findnext());
            }
        }

        if (n > 0) {
            result = (char **) alloc((n + 1) * sizeof (char *)); /* at most */
            (void) memset((genericptr_t) result, 0, (n + 1) * sizeof (char *));
            for(i = 0; i < n; i++) {
                char *r;
                if (!wizard)
                    utd_flags_to_pass_downstream = UTD_QUIETLY;
                r = plname_from_file(files[i],
                                     SUPPRESS_WAITSYNCH_PERFILE,
                                     utd_flags_to_pass_downstream);

                if (r) {
                    /* this renaming of the savefile is not compatible
                     * with 1f36b98b,  'selectsaved' extension from
                     * Oct 10, 2024. Disable the renaming for the time
                     * being.
                     */
#if 0
                    /* rename file if it is not named as expected */
                    Strcpy(svp.plname, r);
                    set_savefile_name(TRUE);
                    fq_new_save = fqname(gs.SAVEF, SAVEPREFIX, 0);
                    fq_old_save = fqname(files[i], SAVEPREFIX, 1);

                    if (strcmp(fq_old_save, fq_new_save) != 0
                        && !file_exists(fq_new_save))
                        (void) rename(fq_old_save, fq_new_save);
#endif
                    result[j++] = r;
                } else {
                    count_failures++;
                }
            }
        }

        free_saved_games(files);
        if (count_failures && !(utd_flags_to_pass_downstream & UTD_QUIETLY))
            wait_synch();
    }
#endif /* WIN32 */
#ifdef UNIX
    /* posixly correct version */
    int myuid = getuid();
    DIR *dir;

    if ((dir = opendir(fqname("save", SAVEPREFIX, 0)))) {
        for (n = 0; readdir(dir); n++)
            ;
        closedir(dir);
        if (n > 0) {
            int i;

            if (!(dir = opendir(fqname("save", SAVEPREFIX, 0))))
                return 0;
            result = (char **) alloc((n + 1) * sizeof(char *)); /* at most */
            (void) memset((genericptr_t) result, 0, (n + 1) * sizeof(char *));
            for (i = 0, j = 0; i < n; i++) {
                int uid;
                char name[64]; /* more than PL_NSIZ+1 */
                struct dirent *entry = readdir(dir);

                if (!entry)
                    break;
                if (sscanf(entry->d_name, "%d%63s", &uid, name) == 2
                    /* not a copy kept by recover_panic_save(), nor a
                       save that was cut off */
                    && !str_end_is(name, ".bak")
                    && !str_end_is(name, NEWFILE_SUFFIX)) {
                    if (uid == myuid) {
                        char filename[BUFSZ];
                        char *r;

                        Sprintf(filename, "save/%d%s", uid, name);
                        r = plname_from_file(filename,
                                             ALLOW_WAITSYNCH_PERFILE, 0);
                        if (r)
                            result[j++] = r;
                    }
                }
            }
            closedir(dir);
        }
    }
#endif /* UNIX */
#ifdef VMS
    Strcpy(svp.plname, "*");
    set_savefile_name(FALSE);
    j = vms_get_saved_games(gs.SAVEF, &result);
#endif /* VMS */

    if (j > 0) {
        if (j > 1)
            qsort(result, j, sizeof (char *), strcmp_wrap);
        result[j] = (char *) NULL;
    } else if (result) { /* could happen if save files are obsolete */
        free_saved_games(result);
        result = (char **) NULL;
    }
#endif /* SELECTSAVED */

    return result;
}
#undef SUPPRESS_WAITSYNCH_PERFILE
#undef ALLOW_WAITSYNCH_PERFILE

void
free_saved_games(char **saved)
{
    if (saved) {
        int i;

        for (i = 0; saved[i]; ++i)
            free((genericptr_t) saved[i]);
        free((genericptr_t) saved);
    }
}

#endif /* !SFCTOOL */

/* ----------  END SAVE FILE HANDLING ----------- */

/* ----------  BEGIN FILE COMPRESSION HANDLING ----------- */

#ifdef COMPRESS /* external compression */

staticfn void
redirect(
    const char *filename,
    const char *mode,
    FILE *stream,
    boolean uncomp)
{
    if (freopen(filename, mode, stream) == (FILE *) 0) {
        const char *details;

#if defined(NHSTDC) && !defined(NOTSTDC)
        if ((details = strerror(errno)) == 0)
#endif
            details = "";
        (void) fprintf(stderr,
                       "freopen of %s for %scompress failed; (%d) %s\n",
                       filename, uncomp ? "un" : "", errno, details);
#if 0
        nh_terminate(EXIT_FAILURE);
#endif
        _exit(EXIT_FAILURE);  /* forked child: no atexit/window-port teardown */
    }
}

/* the compressor is through with newname: make it the file it stands for */
staticfn boolean
put_in_place(const char *newname, const char *finalname)
{
#ifdef FORCE_TO_DISK
    int fd = open(newname, O_RDONLY, 0), err;

    /* what it was made from is going to be removed */
    if (fd < 0)
        return FALSE;
    err = force_to_disk(fd);
    (void) close(fd);
    if (err)
        return FALSE;
#endif
    return (boolean) (rename(newname, finalname) == 0);
}

/*
 * using system() is simpler, but opens up security holes and causes
 * problems on at least Interactive UNIX 3.0.1 (SVR3.2), where any
 * setuid is renounced by /bin/sh, so the files cannot be accessed.
 *
 * cf. child() in unixunix.c.
 *
 * The result is written beside the file that it is going to be, like a save
 * file itself: should this be cut off, the next start must not find half a
 * compressed file and unpack it over the save that it was made from.
 */
staticfn void
docompress_file(const char *filename, boolean uncomp)
{
    char *cfn = 0, *newname;
    const char *result; /* what we're asked to make: filename or cfn */
    const char *xtra;
    FILE *cf;
    const char *args[10];
#ifdef COMPRESS_OPTIONS
    char opts[sizeof COMPRESS_OPTIONS];
#endif
    int i = 0;
    int f, childstatus;
    unsigned ln;
#ifdef TTY_GRAPHICS
    boolean istty = WINDOWPORT(tty);
#endif

#ifdef COMPRESS_EXTENSION
    xtra = COMPRESS_EXTENSION;
#else
    xtra = "";
#endif
#ifdef SFCTOOL
    ln = strlen(filename) + sizeof COMPRESS_EXTENSION;
    cfn = (char *) alloc(ln);
#else /* SFCTOOL */
    ln = (unsigned) (strlen(filename) + strlen(xtra));
    cfn = (char *) alloc(ln + 1);
#endif /* SFCTOOL */

    Strcpy(cfn, filename);
    Strcat(cfn, xtra);

    /* when compressing, we know the file exists */
    if (uncomp) {
        if ((cf = fopen(cfn, RDBMODE)) == (FILE *) 0) {
            free((genericptr_t) cfn);
            return;
        }
        (void) fclose(cf);
    }
    result = uncomp ? filename : cfn;
    newname = (char *) alloc((unsigned) (strlen(result)
                                         + sizeof NEWFILE_SUFFIX));
    Strcpy(newname, result);
    Strcat(newname, NEWFILE_SUFFIX);

    args[0] = COMPRESS;
    /* leave one slot reserved for the trailing NULL terminator */
    {
        const int args_max = (int) (sizeof args / sizeof args[0]) - 1;

        if (uncomp && i + 1 < args_max)
            args[++i] = "-d"; /* uncompress */
#ifdef COMPRESS_OPTIONS
        {
            /* we can't guarantee there's only one additional option, sigh */
            char *opt;
            boolean inword = FALSE;

            opt = strcpy(opts, COMPRESS_OPTIONS);
            while (*opt) {
                if ((*opt == ' ') || (*opt == '\t')) {
                    if (inword) {
                        *opt = '\0';
                        inword = FALSE;
                    }
                } else if (!inword) {
                    if (i + 1 >= args_max)
                        break; /* reserve room for NULL terminator */
                    args[++i] = opt;
                    inword = TRUE;
                }
                opt++;
            }
        }
#endif
    }
    args[++i] = (char *) 0;

#ifdef TTY_GRAPHICS
    /* If we don't do this and we are right after a y/n question *and*
     * there is an error message from the compression, the 'y' or 'n' can
     * end up being displayed after the error message.
     */
    if (istty) {
        mark_synch();
    }
#endif
    f = fork();
    if (f == 0) { /* child */
#ifdef TTY_GRAPHICS
        /* any error messages from the compression must come out after
         * the first line, because the more() to let the user read
         * them will have to clear the first line.  This should be
         * invisible if there are no error messages.
         */
        if (istty) {
            raw_print("");
        }
#endif
        /* run compressor without privileges, in case other programs
         * have surprises along the line of gzip once taking filenames
         * in GZIP.
         */
        /* assume all compressors will compress stdin to stdout
         * without explicit filenames.  this is true of at least
         * compress and gzip, those mentioned in config.h.
         */
        redirect(uncomp ? cfn : filename, RDBMODE, stdin, uncomp);
        redirect(newname, WRBMODE, stdout, uncomp);
        if (nh_surrender_privs())
            (void) execv(args[0], (char *const *) args);
        perror((char *) 0);
        (void) fprintf(stderr, "Exec to %scompress %s failed.\n",
                       uncomp ? "un" : "", filename);
        free((genericptr_t) cfn);
#if 0
        nh_terminate(EXIT_FAILURE);
#endif
        _exit(EXIT_FAILURE);  /* forked child, no tear down */
    } else if (f == -1) {
        perror((char *) 0);
        pline("Fork to %scompress %s failed.", uncomp ? "un" : "", filename);
        free((genericptr_t) newname);
        free((genericptr_t) cfn);
        return;
    }

    /*
     * back in parent...
     */
#ifndef NO_SIGNAL
    childstatus = 1; /* wait() should update this, ideally setting it to 0 */
    (void) signal(SIGINT, SIG_IGN);
    (void) signal(SIGQUIT, SIG_IGN);
    errno = 0; /* avoid stale details if wait() doesn't set errno */
    /* wait() returns child's pid and sets 'childstatus' to child's
       exit status, or returns -1 and leaves 'childstatus' unmodified */
    if ((long) wait((int *) &childstatus) == -1L) {
        char numbuf[40];
        const char *details = strerror(errno);

        if (!details) {
            Sprintf(numbuf, "(%d)", errno);
            details = numbuf;
        }
        raw_printf("Wait when %scompressing %s failed; %s.",
                   uncomp ? "un" : "", filename, details);
    }
    (void) signal(SIGINT, (SIG_RET_TYPE) done1);
    if (wizard)
        (void) signal(SIGQUIT, SIG_DFL);
#else
    /* I don't think we can really cope with external compression
     * without signals, so we'll declare that compress failed and
     * go on.  (We could do a better job by forcing off external
     * compression if there are no signals, but we want this for
     * testing with FailSafeC
     */
    childstatus = 1; /* non-zero => failure */
#endif
    if (childstatus == 0 && put_in_place(newname, result)) {
        /* (un)compress succeeded: remove file left behind */
        if (uncomp)
            (void) unlink(cfn);
        else
            (void) unlink(filename);
    } else {
        /* (un)compress failed; remove the new, bad file; an old one that it
           was going to replace is still there */
        (void) unlink(newname);
        /* no message needed for compress case; life will go on */
        if (uncomp)
            raw_printf("Unable to uncompress %s", filename);
#ifdef TTY_GRAPHICS
        /* Give them a chance to read any error messages from the
         * compression--these would go to stdout or stderr and would get
         * overwritten only in tty mode.  It's still ugly, since the
         * messages are being written on top of the screen, but at least
         * the user can read them.
         */
        if (istty && iflags.window_inited) {
            clear_nhwindow(WIN_MESSAGE);
            more();
            /* No way to know if this is feasible */
            /* doredraw(); */
        }
#endif
    }

    free((genericptr_t) newname);
    free((genericptr_t) cfn);
    return;
}

#endif /* COMPRESS : external compression */

#if defined(COMPRESS) || defined(ZLIB_COMP)
#define UNUSED_if_not_COMPRESS /*empty*/
#else
#define UNUSED_if_not_COMPRESS UNUSED
#endif

/* compress file */
void
nh_compress(const char *filename UNUSED_if_not_COMPRESS)
{
#if defined(COMPRESS) || defined(ZLIB_COMP)
    docompress_file(filename, FALSE);
#endif
}

/* uncompress file if it exists */
void
nh_uncompress(const char *filename UNUSED_if_not_COMPRESS)
{
#if defined(COMPRESS) || defined(ZLIB_COMP)
    docompress_file(filename, TRUE);
#endif
}

#ifdef ZLIB_COMP /* RLC 09 Mar 1999: Support internal ZLIB */
staticfn boolean
make_compressed_name(const char *filename, char *cfn)
{
#ifndef SHORT_FILENAMES
    /* Assume free-form filename with no 8.3 restrictions */
    strcpy(cfn, filename);
    strcat(cfn, COMPRESS_EXTENSION);
    return TRUE;
#else
#ifdef SAVE_EXTENSION
    char *bp = (char *) 0;

    strcpy(cfn, filename);
    if ((bp = strstri(cfn, SAVE_EXTENSION))) {
        strsubst(bp, SAVE_EXTENSION, ".saz");
        return TRUE;
    } else {
        /* find last occurrence of bon */
        bp = eos(cfn);
        while (bp-- > cfn) {
            if (strstri(bp, "bon")) {
                strsubst(bp, "bon", "boz");
                return TRUE;
            }
        }
    }
#endif /* SAVE_EXTENSION */
    return FALSE;
#endif /* SHORT_FILENAMES */
}

staticfn void
docompress_file(const char *filename, boolean uncomp)
{
    gzFile compressedfile;
    FILE *uncompressedfile;
#ifndef SFCTOOL
    char cfn[256];
#else
    char *cfn;
#endif
    char buf[1024];
    unsigned len, len2;

#ifdef SFCTOOL
    cfn = (char *) alloc(strlen(filename) + strlen(COMPRESS_EXTENSION) + 1);
#endif
    if (!make_compressed_name(filename, cfn))
        return;

    if (!uncomp) {
        /* Open the input and output files */
        /* Note that gzopen takes "wb" as its mode, even on systems where
           fopen takes "r" and "w" */

        uncompressedfile = fopen(filename, RDBMODE);
        if (!uncompressedfile) {
            pline("Error in zlib docompress_file %s", filename);
            return;
        }
        compressedfile = gzopen(cfn, "wb");
        if (compressedfile == NULL) {
            if (errno == 0) {
                pline("zlib failed to allocate memory");
            } else {
                panic("Error in docompress_file %d", errno);
            }
#ifdef SFCTOOL
            free(cfn);
#endif
            fclose(uncompressedfile);
            return;
        }

        /* Copy from the uncompressed to the compressed file */

        while (1) {
            len = fread(buf, 1, sizeof(buf), uncompressedfile);
            if (ferror(uncompressedfile)) {
                pline("Failure reading uncompressed file");
                pline("Can't compress %s.", filename);
                fclose(uncompressedfile);
                gzclose(compressedfile);
                (void) unlink(cfn);
#ifdef SFCTOOL
                free(cfn);
#endif
                return;
            }
            if (len == 0)
                break; /* End of file */

            len2 = gzwrite(compressedfile, buf, len);
            if (len2 == 0) {
                pline("Failure writing compressed file");
                pline("Can't compress %s.", filename);
                fclose(uncompressedfile);
                gzclose(compressedfile);
                (void) unlink(cfn);
#ifdef SFCTOOL
                free(cfn);
#endif
                return;
            }
        }

        fclose(uncompressedfile);
        gzclose(compressedfile);

        /* Delete the file left behind */

        (void) unlink(filename);

    } else { /* uncomp */

        /* Open the input and output files */
        /* Note that gzopen takes "rb" as its mode, even on systems where
           fopen takes "r" and "w" */

        compressedfile = gzopen(cfn, "rb");
        if (compressedfile == NULL) {
            if (errno == 0) {
                pline("zlib failed to allocate memory");
            } else if (errno != ENOENT) {
                panic("Error in zlib docompress_file %s, %d", filename,
                      errno);
            }
#ifdef SFCTOOL
            free(cfn);
#endif
            return;
        }
        uncompressedfile = fopen(filename, WRBMODE);
        if (!uncompressedfile) {
            pline("Error in zlib docompress file uncompress %s", filename);
            gzclose(compressedfile);
#ifdef SFCTOOL
            free(cfn);
#endif
            return;
        }

        /* Copy from the compressed to the uncompressed file */

        while (1) {
            int gzrc = gzread(compressedfile, buf, sizeof(buf));

            if (gzrc < 0) {
                pline("Failure reading compressed file");
                pline("Can't uncompress %s.", filename);
                fclose(uncompressedfile);
                gzclose(compressedfile);
                (void) unlink(filename);
#ifdef SFCTOOL
                free(cfn);
#endif
                return;
            }
            len = (unsigned) gzrc;
            if (len == 0)
                break; /* End of file */

            fwrite(buf, 1, len, uncompressedfile);
            if (ferror(uncompressedfile)) {
                pline("Failure writing uncompressed file");
                pline("Can't uncompress %s.", filename);
                fclose(uncompressedfile);
                gzclose(compressedfile);
                (void) unlink(filename);
#ifdef SFCTOOL
                free(cfn);
#endif
                return;
            }
        }

        fclose(uncompressedfile);
        gzclose(compressedfile);

        /* Delete the file left behind */
        (void) unlink(cfn);
    }
#ifdef SFCTOOL
    free(cfn);
#endif
}
#endif /* RLC 09 Mar 1999: End ZLIB patch */

#undef UNUSED_if_not_COMPRESS

/* ----------  END FILE COMPRESSION HANDLING ----------- */

/* ----------  BEGIN PROBLEMATIC SAVEFILE HANDLING ----------- */
#ifndef SFCTOOL
static struct sfstatus_to_msg {
    int sfstatus;
    const char *msg;
} sf2msg[] = {
    { SF_UPTODATE, "everything matches" },
    { SF_OUTDATED, "outdated savefile" },
    { SF_CRITICAL_BYTE_COUNT_MISMATCH,
        "savefile critical byte-count mismatch" },
    { SF_DM_IL32LLP64_ON_ILP32LL64, "Windows x64 savefile on x86" },
    { SF_DM_I32LP64_ON_ILP32LL64, "Unix 64 savefile on x86" },
    { SF_DM_ILP32LL64_ON_I32LP64, "x86 savefile on Unix 64" },
    { SF_DM_ILP32LL64_ON_IL32LLP64, "x86 savefile on Windows x64" },
    { SF_DM_I32LP64_ON_IL32LLP64, "Unix 64 savefile on Windows x64" },
    { SF_DM_IL32LLP64_ON_I32LP64, "Windows x64 savefile on Unix 64" },
    { SF_DM_MISMATCH, "generic savefile mismatch" },
};

staticfn NHFILE *
problematic_savefile(int sfstatus, const char *savefilenm)
{
    int i;
    NHFILE *nhfp = (NHFILE *) 0;

    switch (sfstatus) {
    case SF_UPTODATE:
        break;
    case SF_DM_IL32LLP64_ON_ILP32LL64:
    case SF_DM_I32LP64_ON_ILP32LL64:
    case SF_DM_ILP32LL64_ON_I32LP64:
    case SF_DM_ILP32LL64_ON_IL32LLP64:
    case SF_DM_I32LP64_ON_IL32LLP64:
    case SF_DM_IL32LLP64_ON_I32LP64:
        FALLTHROUGH;
        /*FALLTHRU*/
    case SF_DM_MISMATCH:
    case SF_OUTDATED:
    case SF_CRITICAL_BYTE_COUNT_MISMATCH:
    default:
        for (i = 0; i < SIZE(sf2msg); ++i) {
            if (sf2msg[i].sfstatus == sfstatus) {
                raw_printf("\n%s is %s %s\n",
                           savefilenm,
                           (sfstatus == SF_OUTDATED) ? "an" : "a",
                           sf2msg[i].msg);
                break;
            }
        }
    }
    return nhfp;
}
#endif /* !SFCTOOL */

/* ----------  END PROBLEMATIC SAVEFILE HANDLING ----------- */

/* ----------  BEGIN EXTERNAL CONVERSION HANDLING ----------- */

/* static boolean cvtinit = FALSE; */

#ifndef SFCTOOL
static char *unconverted_filename = 0, *converted_filename = 0;

/*
 * Returns non-zero if unconvert was successful
 */
staticfn int
doconvert_file(const char *filename, int sfstatus, boolean unconvert)
{
    nhUse(filename);
    nhUse(sfstatus);
    nhUse(unconvert);
    return 1;
}

/* convert file */
void
nh_sfconvert(const char *filename)
{
    (void) doconvert_file(filename, 0, FALSE);
}

/* unconvert file if it exists */
void
nh_sfunconvert(const char *filename)
{
    (void) doconvert_file(filename, 0, TRUE);
}

#else  /* !SFCTOOL */
/* in sfctool, these are in sfctool.c, not in here */
extern char *unconverted_filename, *converted_filename;
#endif /* !SFCTOOL */

staticfn boolean
make_converted_name(const char *filename)
{
    unsigned ln;
    const char *xtra, *finaldirchar;
    const char *dir = NULL;
    boolean needsep = FALSE;
#if defined(WIN32)
    static char folderbuf[MAX_PATH];
#endif

    if (!filename)
        return FALSE;

    if (unconverted_filename)
        free((genericptr_t) unconverted_filename), unconverted_filename = 0;
    if (converted_filename)
        free((genericptr_t) converted_filename), converted_filename = 0;

#ifndef SHORT_FILENAMES
    /* do we need to do some ms-dos processing here? */
#endif /* SHORT_FILENAMES */

    ln = (unsigned) strlen(filename);
    if (!contains_directory(filename)) {
#if defined(UNIX)
        dir = nh_getenv("NETHACKDIR");
        if (!dir)
            dir = nh_getenv("HACKDIR");
#ifdef HACKDIR
        if (!dir)
            dir = HACKDIR;
#endif
#elif defined(WIN32)
        if (get_user_home_folder(folderbuf, sizeof folderbuf)) {
            size_t sz = strlen(folderbuf);

            /* the saved game folder build_known_folder_path() makes */
            Snprintf(eos(folderbuf), sizeof folderbuf - sz,
                     "\\AppData\\Local\\EvilHack\\%d.%d\\",
                     VERSION_MAJOR, VERSION_MINOR);
            dir = (const char *) folderbuf;
        }
#endif /* UNIX || WIN32 */
        if (dir) {
            finaldirchar = c_eos(dir);
                finaldirchar--;
            if (!(*finaldirchar == '/' || *finaldirchar == '\\'
                  || *finaldirchar == ':')) {
                needsep = TRUE;
                ln += 1;
            }
            ln += strlen(dir);
        }
    }
    unconverted_filename = (char *) alloc(ln + 1);
    Snprintf(unconverted_filename, ln + 1, "%s%s%s",
             dir ? dir : "",
             (dir && needsep) ? "/" : "",
             filename);
    xtra = ".exportascii";
    ln += (unsigned) strlen(xtra);
    converted_filename = (char *) alloc(ln + 1);
    Strcpy(converted_filename, unconverted_filename);
    Strcat(converted_filename, xtra);
    return TRUE;
}

/* delete converted savefile as a normal course of action */
int
delete_convertedfile(const char *basefilename)
{
    if (!converted_filename)
        make_converted_name(basefilename);
    if (converted_filename) {
        (void) unlink(converted_filename);
    }
    return 0;
}

void
free_convert_filenames(void)
{
    if (converted_filename)
        free((genericptr_t) converted_filename), converted_filename = 0;
    if (unconverted_filename)
        free((genericptr_t) unconverted_filename), unconverted_filename = 0;
/*    cvtinit = FALSE; */
}

/* return TRUE if s contains a directory, not just a filespec */
boolean
contains_directory(const char *s)
{
    int i, slen = strlen(s);
    const char *cp = s;

    for (i = 0; i < slen; ++i) {
        if (*cp == '\\' || *cp == '/' || *cp == ':')
            return TRUE;
        cp++;
    }
    return FALSE;
}

/* =========================================================================*/

/* ----------  END EXTERNAL CONVERSION HANDLING ----------- */

/* ----------  BEGIN FILE LOCKING HANDLING ----------- */

#ifndef SFCTOOL

#if defined(NO_FILE_LINKS) || defined(USE_FCNTL) /* implies UNIX */
static int lockfd = -1; /* for lock_file() to pass to unlock_file() */
#endif
#ifdef USE_FCNTL
static struct flock sflock; /* for unlocking, same as above */
#endif

#if defined(HANGUPHANDLING)
#define HUP if (!program_state.done_hup)
#else
#define HUP
#endif

#if defined(UNIX) || defined(VMS) || defined(AMIGA) || defined(WIN32) \
    || defined(MSDOS)
#define UNUSED_conditional /*empty*/
#else
#define UNUSED_conditional UNUSED
#endif

#ifndef USE_FCNTL
staticfn char *
make_lockname(const char *filename UNUSED_conditional, char *lockname)
{
#if defined(UNIX) || defined(VMS) || defined(AMIGA) || defined(WIN32) \
    || defined(MSDOS)
#ifdef NO_FILE_LINKS
    Strcpy(lockname, LOCKDIR);
    Strcat(lockname, "/");
    Strcat(lockname, filename);
#else
    Strcpy(lockname, filename);
#endif
#ifdef VMS
    {
        char *semi_colon = strrchr(lockname, ';');
        if (semi_colon)
            *semi_colon = '\0';
    }
    Strcat(lockname, ".lock;1");
#else
    Strcat(lockname, "_lock");
#endif
    return lockname;
#else /* !(UNIX || VMS || AMIGA || WIN32 || MSDOS) */
    lockname[0] = '\0';
    return (char *) 0;
#endif
}
#endif /* !USE_FCNTL */

/* lock a file */
boolean
lock_file(const char *filename, int whichprefix,
          int retryct UNUSED_conditional)
{
#ifndef USE_FCNTL
    char locknambuf[BUFSZ];
    const char *lockname;
#endif

    gn.nesting++;
    if (gn.nesting > 1) {
        impossible("TRIED TO NEST LOCKS");
        return TRUE;
    }

#ifndef USE_FCNTL
    lockname = make_lockname(filename, locknambuf);
#ifndef NO_FILE_LINKS /* LOCKDIR should be subsumed by LOCKPREFIX */
    lockname = fqname(lockname, LOCKPREFIX, 2);
#endif
#endif
    filename = fqname(filename, whichprefix, 0);
#ifdef USE_FCNTL
    lockfd = open(filename, O_RDWR);
    if (lockfd == -1) {
        HUP raw_printf("Cannot open file %s. "
                       " Is EvilHack installed correctly?",
                       filename);
        gn.nesting--;
        return FALSE;
    }
    sflock.l_type = F_WRLCK;
    sflock.l_whence = SEEK_SET;
    sflock.l_start = 0;
    sflock.l_len = 0;
#endif

#if defined(UNIX) || defined(VMS)
#ifdef USE_FCNTL
    while (fcntl(lockfd, F_SETLK, &sflock) == -1) {
#else
#ifdef NO_FILE_LINKS
    while ((lockfd = open(lockname, O_RDWR | O_CREAT | O_EXCL, 0666)) == -1) {
#else
    while (link(filename, lockname) == -1) {
#endif
#endif

#ifdef USE_FCNTL
        if (retryct--) {
            HUP raw_printf("Waiting for release of fcntl lock on %s. "
                           " (%d retries left.)",
                           filename, retryct);
            sleep(1);
        } else {
            HUP raw_print("I give up.  Sorry.");
            HUP raw_printf("Some other process has an unnatural grip on %s.",
                           filename);
            gn.nesting--;
            return FALSE;
        }
#else
        int errnosv = errno;

        switch (errnosv) { /* George Barbanis */
        case EEXIST:
            if (retryct--) {
                HUP raw_printf("Waiting for access to %s. "
                               " (%d retries left).",
                               filename, retryct);
#if defined(SYSV) || defined(ULTRIX) || defined(VMS)
                (void)
#endif
                    sleep(1);
            } else {
                HUP raw_print("I give up.  Sorry.");
                HUP raw_printf("Perhaps there is an old %s around?",
                               lockname);
                gn.nesting--;
                return FALSE;
            }

            break;
        case ENOENT:
            HUP raw_printf("Can't find file %s to lock!", filename);
            gn.nesting--;
            return FALSE;
        case EACCES:
            HUP raw_printf("No write permission to lock %s!", filename);
            gn.nesting--;
            return FALSE;
#ifdef VMS /* c__translate(vmsfiles.c) */
        case EPERM:
            /* could be misleading, but usually right */
            HUP raw_printf("Can't lock %s due to directory protection.",
                           filename);
            gn.nesting--;
            return FALSE;
#endif
        case EROFS:
            /* take a wild guess at the underlying cause */
            HUP perror(lockname);
            HUP raw_printf("Cannot lock %s.", filename);
            HUP raw_printf("(Perhaps you are running EvilHack from"
                           " inside the distribution package?).");
            gn.nesting--;
            return FALSE;
        default:
            HUP perror(lockname);
            HUP raw_printf("Cannot lock %s for unknown reason (%d).",
                           filename, errnosv);
            gn.nesting--;
            return FALSE;
        }
#endif /* USE_FCNTL */
    }
#endif /* UNIX || VMS */

#if (defined(AMIGA) || defined(WIN32) || defined(MSDOS)) \
    && !defined(USE_FCNTL)
#ifdef AMIGA
#define OPENFAILURE(fd) (!fd)
    gl.lockptr = 0;
#else
#define OPENFAILURE(fd) (fd < 0)
    gl.lockptr = -1;
#endif
    while (--retryct && OPENFAILURE(gl.lockptr)) {
#if defined(WIN32) && !defined(WIN_CE)
        gl.lockptr = sopen(lockname, O_RDWR | O_CREAT, SH_DENYRW, S_IWRITE);
#else
        (void) DeleteFile(lockname); /* in case dead process was here first */
#ifdef AMIGA
        gl.lockptr = Open(lockname, MODE_NEWFILE);
#else
        gl.lockptr = open(lockname, O_RDWR | O_CREAT | O_EXCL, S_IWRITE);
#endif
#endif
        if (OPENFAILURE(gl.lockptr)) {
            raw_printf("Waiting for access to %s.  (%d retries left).",
                       filename, retryct);
            Delay(50);
        }
    }
    if (!retryct) {
        raw_printf("I give up.  Sorry.");
        gn.nesting--;
        return FALSE;
    }
#endif /* AMIGA || WIN32 || MSDOS */
    return TRUE;
}

#ifdef VMS /* for unlock_file, use the unlink() routine in vmsunix.c */
#ifdef unlink
#undef unlink
#endif
#define unlink(foo) vms_unlink(foo)
#endif

/* unlock file, which must be currently locked by lock_file */
void
unlock_file(const char *filename)
{
#ifndef USE_FCNTL
    char locknambuf[BUFSZ];
    const char *lockname;
#endif

    if (gn.nesting == 1) {
#ifdef USE_FCNTL
        sflock.l_type = F_UNLCK;
        if (lockfd >= 0) {
            if (fcntl(lockfd, F_SETLK, &sflock) == -1)
                HUP raw_printf("Can't remove fcntl lock on %s.", filename);
            (void) close(lockfd), lockfd = -1;
        }
#else
        lockname = make_lockname(filename, locknambuf);
#ifndef NO_FILE_LINKS /* LOCKDIR should be subsumed by LOCKPREFIX */
        lockname = fqname(lockname, LOCKPREFIX, 2);
#endif

#if defined(UNIX) || defined(VMS)
        if (unlink(lockname) < 0)
            HUP raw_printf("Can't unlink %s.", lockname);
#ifdef NO_FILE_LINKS
        (void) nhclose(lockfd), lockfd = -1;
#endif

#endif /* UNIX || VMS */

#if defined(AMIGA) || defined(WIN32) || defined(MSDOS)
        if (gl.lockptr)
            Close(gl.lockptr);
        DeleteFile(lockname);
        gl.lockptr = 0;
#endif /* AMIGA || WIN32 || MSDOS */
#endif /* USE_FCNTL */
    }

    gn.nesting--;
}

#undef UNUSED_conditional

/* ----------  END FILE LOCKING HANDLING ----------- */

/* ----------  BEGIN FILE PERMISSIONS HANDLING ----------- */

/* fopen_userfile() has been relocated to hackperm.c so
   NetHack and utilities can use it */

/* ----------  END FILE PERMISSIONS HANDLING ----------- */

/* ----------  BEGIN WIZKIT FILE HANDLING ----------- */

staticfn FILE *
fopen_wizkit_file(void)
{
    FILE *fp;
#if defined(VMS) || defined(UNIX)
    char tmp_wizkit[BUFSZ];
#endif
    char *envp;

    envp = nh_getenv("WIZKIT");
    if (envp && *envp) {
        (void) strncpy(gw.wizkit, envp, WIZKIT_MAX - 1);
        gw.wizkit[WIZKIT_MAX - 1] = '\0';
    }
    if (!gw.wizkit[0])
        return (FILE *) 0;
    if ((fp = fopen_userfile(gw.wizkit, "r")) != (FILE *) 0) {
        return fp;
#if defined(UNIX) || defined(VMS)
    } else {
        raw_printf("Couldn't open requested wizkit file %s (%d).", gw.wizkit,
                   errno);
        wait_synch();
#endif
    }

#if defined(MICRO) || defined(MAC68K) || defined(__BEOS__) || defined(WIN32)
    if ((fp = fopen_userfile(fqname(gw.wizkit, CONFIGPREFIX, 0), "r")) != (FILE *) 0)
        return fp;
#else
#ifdef VMS
    envp = nh_getenv("HOME");
    if (envp)
        Sprintf(tmp_wizkit, "%s%s", envp, gw.wizkit);
    else
        Sprintf(tmp_wizkit, "%s%s", "sys$login:", gw.wizkit);
    if ((fp = fopen_userfile(tmp_wizkit, "r")) != (FILE *) 0)
        return fp;
#else /* should be only UNIX left */
    envp = nh_getenv("HOME");
    if (envp)
        Sprintf(tmp_wizkit, "%s/%s", envp, gw.wizkit);
    else
        Strcpy(tmp_wizkit, gw.wizkit);
    if ((fp = fopen_userfile(tmp_wizkit, "r")) != (FILE *) 0)
        return fp;
    else if (errno != ENOENT) {
        /* e.g., problems when setuid NetHack can't search home
         * directory restricted to user */
        raw_printf("Couldn't open default gw.wizkit file %s (%d).",
                   tmp_wizkit, errno);
        wait_synch();
    }
#endif
#endif
    return (FILE *) 0;
}

/* add to hero's inventory if there's room, otherwise put item on floor */
staticfn void
wizkit_addinv(struct obj *obj)
{
    if (!obj || Is_pseudoobj(obj))
        return;

    /* subset of starting inventory pre-ID */
    observe_object(obj);
    if (Role_if(PM_CLERIC))
        obj->bknown = 1; /* ok to bypass set_bknown() */
    /* same criteria as lift_object()'s check for available inventory slot */
    if (obj->oclass != COIN_CLASS && inv_cnt(FALSE) >= invlet_basic
        && !merge_choice(gi.invent, obj)) {
        /* inventory overflow; can't just place & stack object since
           hero isn't in position yet, so schedule for arrival later */
        add_to_migration(obj);
        obj->ox = 0; /* index of main dungeon */
        obj->oy = 1; /* starting level number */
        obj->owornmask =
            (long) (MIGR_WITH_HERO | MIGR_NOBREAK | MIGR_NOSCATTER);
    } else {
        (void) addinv(obj);
    }
}

boolean
proc_wizkit_line(char *buf)
{
    struct obj *otmp;
    char wishbuf[BUFSZ];

    if (strlen(buf) >= BUFSZ)
        buf[BUFSZ - 1] = '\0';
    /* readobjnam() rewrites its argument in place, sometimes making it
       longer, and expects BUFSZ of room; buf is only as big as the line */
    Strcpy(wishbuf, buf);
    otmp = readobjnam(wishbuf, (struct obj *) 0);

    if (otmp) {
        if (!Is_pseudoobj(otmp)) {
            wish_history_add(buf);
            wizkit_addinv(otmp);
        }
    } else {
        /* .60 limits output line width to 79 chars */
        config_error_add("Bad wizkit item: \"%.60s\"", buf);
        return FALSE;
    }
    return TRUE;
}

void
read_wizkit(void)
{
    FILE *fp;

    if (!wizard || !(fp = fopen_wizkit_file()))
        return;

    program_state.wizkit_wishing = 1;
    config_error_init(TRUE, "WIZKIT", FALSE);

    parse_conf_file(fp, proc_wizkit_line);
    (void) fclose(fp);

    config_error_done();
    program_state.wizkit_wishing = 0;

    return;
}

/* ----------  END WIZKIT FILE HANDLING ----------- */

/* ----------  BEGIN SYMSET FILE HANDLING ----------- */

extern const char *const known_handling[];     /* symbols.c */
extern const char *const known_restrictions[]; /* symbols.c */

staticfn FILE *
fopen_sym_file(void)
{
    FILE *fp;

    fp = fopen_datafile(SYMBOLS, "r",
#ifdef WIN32
                            SYSCONFPREFIX
#else
                            HACKPREFIX
#endif
                       );

    return fp;
}

/*
 * Returns 1 if the chosen symset was found and loaded.
 *         0 if it wasn't found in the sym file or other problem.
 */
int
read_sym_file(int which_set)
{
    FILE *fp;

    /* EvilHack 0.9's symset of Unicode line-drawing characters is gone;
       Enhanced1 looks much the same, so take that for its players */
    if (gs.symset[which_set].name
        && !strcmpi(gs.symset[which_set].name, "UTF8graphics")) {
        free((genericptr_t) gs.symset[which_set].name);
        gs.symset[which_set].name = dupstr("Enhanced1");
    }

    gs.symset[which_set].explicitly = FALSE;
    if (!(fp = fopen_sym_file()))
        return 0;

    gs.symset[which_set].explicitly = TRUE;
    gc.chosen_symset_start = gc.chosen_symset_end = FALSE;
    gs.symset_which_set = which_set;
    gs.symset_count = 0;

    config_error_init(TRUE, "symbols", FALSE);

    parse_conf_file(fp, proc_symset_line);
    (void) fclose(fp);

    if (!gc.chosen_symset_start && !gc.chosen_symset_end) {
        /* name caller put in symset[which_set].name was not found;
           if it looks like "Default symbols", null it out and return
           success to use the default; otherwise, return failure */
        if (gs.symset[which_set].name
            && (fuzzymatch(gs.symset[which_set].name, "Default symbols",
                           " -_", TRUE)
                || !strcmpi(gs.symset[which_set].name, "default")))
            clear_symsetentry(which_set, TRUE);
        config_error_done();

        /* If name was defined, it was invalid. Then we're loading fallback */
        if (gs.symset[which_set].name) {
            gs.symset[which_set].explicitly = FALSE;
            return 0;
        }

        return 1;
    }
    if (!gc.chosen_symset_end)
        config_error_add("Missing finish for symset \"%s\"",
                         gs.symset[which_set].name ? gs.symset[which_set].name
                                                : "unknown");
    config_error_done();
    return 1;
}

/* ----------  END SYMSET FILE HANDLING ----------- */

/* ----------  BEGIN SCOREBOARD CREATION ----------- */

#ifdef OS2_CODEVIEW
#define UNUSED_if_not_OS2_CODEVIEW /*empty*/
#else
#define UNUSED_if_not_OS2_CODEVIEW UNUSED
#endif

/* verify that we can write to scoreboard file; if not, try to create one */
/*ARGUSED*/
void
check_recordfile(const char *dir UNUSED_if_not_OS2_CODEVIEW)
{
    const char *fq_record;
    int fd;

#if defined(UNIX) || defined(VMS)
    fq_record = fqname(RECORD, SCOREPREFIX, 0);
    fd = open(fq_record, O_RDWR, 0);
    if (fd >= 0) {
#ifdef VMS /* must be stream-lf to use UPDATE_RECORD_IN_PLACE */
        if (!file_is_stmlf(fd)) {
            raw_printf("Warning: scoreboard file '%s'"
                       " is not in stream_lf format",
                       fq_record);
            wait_synch();
        }
#endif
        (void) nhclose(fd); /* RECORD is accessible */
    } else if ((fd = open(fq_record, O_CREAT | O_RDWR, FCMASK)) >= 0) {
        (void) nhclose(fd); /* RECORD newly created */
#if defined(VMS) && !defined(SECURE)
        /* Re-protect RECORD with world:read+write+execute+delete access. */
        (void) chmod(fq_record, FCMASK | 007);
#endif /* VMS && !SECURE */
    } else {
        raw_printf("Warning: cannot write scoreboard file '%s'", fq_record);
        wait_synch();
    }
#endif /* !UNIX && !VMS */
#if defined(MICRO) || defined(WIN32)
    char tmp[PATHLEN];

#ifdef OS2_CODEVIEW /* explicit path on opening for OS/2 */
    /* how does this work when there isn't an explicit path or fopen
     * for later access to the file via fopen_datafile? ? */
    (void) strncpy(tmp, dir, PATHLEN - 1);
    tmp[PATHLEN - 1] = '\0';
    if ((strlen(tmp) + 1 + strlen(RECORD)) < (PATHLEN - 1)) {
        append_slash(tmp);
        Strcat(tmp, RECORD);
    }
    fq_record = tmp;
#else
    Strcpy(tmp, RECORD);
    fq_record = fqname(RECORD, SCOREPREFIX, 0);
#endif
#ifdef WIN32
    /* If dir is NULL it indicates create but
       only if it doesn't already exist */
    if (!dir) {
        char buf[BUFSZ];

        buf[0] = '\0';
        fd = open(fq_record, O_RDWR);
        if (!(fd == -1 && errno == ENOENT)) {
            if (fd >= 0) {
                (void) nhclose(fd);
            } else {
                /* explanation for failure other than missing file */
                Sprintf(buf, "error   \"%s\", (errno %d).",
                        fq_record, errno);
                paniclog("scorefile", buf);
            }
            return;
        }
        Sprintf(buf, "missing \"%s\", creating new scorefile.",
                fq_record);
        paniclog("scorefile", buf);
    }
#endif

    if ((fd = open(fq_record, O_RDWR)) < 0) {
        /* try to create empty 'record' */
#if defined(AZTEC_C) || defined(_DCC) \
    || (defined(__GNUC__) && defined(__AMIGA__))
        /* Aztec doesn't use the third argument */
        /* DICE doesn't like it */
        fd = open(fq_record, O_CREAT | O_RDWR);
#else
        fd = open(fq_record, O_CREAT | O_RDWR, S_IREAD | S_IWRITE);
#endif
        if (fd < 0) {
            raw_printf("Warning: cannot write record '%s'", tmp);
            wait_synch();
        } else {
            (void) nhclose(fd);
        }
    } else {
        /* open succeeded => 'record' exists */
        (void) nhclose(fd);
    }
#else /* MICRO || WIN32*/

#ifdef MAC68K
    /* Create the "record" file, if necessary */
    fq_record = fqname(RECORD, SCOREPREFIX, 0);
    fd = macopen(fq_record, O_RDWR | O_CREAT, TEXT_TYPE);
    if (fd != -1)
        macclose(fd);
#endif /* MAC68K */

#endif /* MICRO || WIN32*/
}

#undef UNUSED_if_not_OS2_CODEVIEW

/* ----------  END SCOREBOARD CREATION ----------- */

/* ----------  BEGIN PANIC/IMPOSSIBLE/TESTING LOG ----------- */

/*ARGSUSED*/
void
paniclog(
    const char *type,   /* panic, impossible, trickery, [lua] */
    const char *reason) /* explanation */
{
#ifdef PANICLOG
    FILE *lfile;

    if (!program_state.in_paniclog) {
        program_state.in_paniclog = 1;
        lfile = fopen_datafile(PANICLOG, "a", TROUBLEPREFIX);
        if (lfile) {
#ifdef PANICLOG_FMT2
            /* the local time of the event, as YYYY-MM-DD HH:MM:SS */
            time_t now = getnow();
            long ymd = yyyymmdd(now), hms = hhmmss(now);

            (void) fprintf(lfile,
                           "%04ld-%02ld-%02ld %02ld:%02ld:%02ld %s: %s %s\n",
                           ymd / 10000L, (ymd / 100L) % 100L, ymd % 100L,
                           hms / 10000L, (hms / 100L) % 100L, hms % 100L,
                           (svp.plname[0] ? svp.plname : "(none)"),
                           type, reason);
#else
            char buf[BUFSZ];
            time_t now = getnow();
            int uid = getuid();
            char playmode = wizard ? 'D' : discover ? 'X' : '-';

            (void) fprintf(lfile, "%s %08ld %06ld %d %c: %s %s\n",
                           version_string(buf, sizeof buf),
                           yyyymmdd(now), hhmmss(now),
                           uid, playmode, type, reason);
#endif /* !PANICLOG_FMT2 */
            (void) fclose(lfile);
        }
        program_state.in_paniclog = 0;
    }
#endif /* PANICLOG */
    return;
}

void
testinglog(const char *filenm,   /* ad hoc file name */
           const char *type,
           const char *reason)   /* explanation */
{
    FILE *lfile;
    char fnbuf[BUFSZ];

    if (!filenm)
        return;
    Strcpy(fnbuf, filenm);
    if (strchr(fnbuf, '.') == 0)
        Strcat(fnbuf, ".log");
    lfile = fopen_datafile(fnbuf, "a", TROUBLEPREFIX);
    if (lfile) {
        (void) fprintf(lfile, "%s\n%s\n", type, reason);
        (void) fclose(lfile);
    }
    return;
}

/* ----------  END PANIC/IMPOSSIBLE/TESTING LOG ----------- */

#ifdef SELF_RECOVER

/* ----------  BEGIN INTERNAL RECOVER ----------- */

extern uchar critical_sizes[], cscbuf[];  /* version.c */

staticfn boolean empty_file(NHFILE *);

/* is there nothing in the file at all? A power cut can leave that */
staticfn boolean
empty_file(NHFILE *nhfp)
{
    off_t size = lseek(nhfp->fd, 0L, SEEK_END);

    (void) lseek(nhfp->fd, 0L, SEEK_SET);
    return (boolean) (size == 0);
}

boolean
recover_savefile(void)
{
    NHFILE *gnhfp, *lnhfp, *snhfp;
    int lev, savelev, hpid,
        pltmpsiz, cscount = get_critical_size_count();
    xint8 levc;
    struct version_info version_data;
    int processed[256];
    char savename[SAVESIZE], errbuf[BUFSZ], indicator, file_cscount;
    char tmpplbuf[PL_NSIZ_PLUS];
    const char *savewrite_failure = (const char *) 0;
    off_t filesz = 0;
#ifdef CROSS_TO_3DS
    boolean there[256];
#endif

    for (lev = 0; lev < 256; lev++)
        processed[lev] = 0;

    /* level 0 file contains:
     *  pid of creating process (ignored here)
     *  level number for current level of save file
     *  name of save file nethack would have created
     *  player name
     *  and game state
     */

    if (!finish_levelfiles()) {
        raw_printf("\nCannot put the files of the last checkpoint in place:"
                   " %s.\n", strerror(errno));
        return FALSE;
    }
    gnhfp = open_levelfile(0, errbuf);
    if (!gnhfp) {
        raw_printf("%s\n", errbuf);
        return FALSE;
    }
    filesz = lseek(gnhfp->fd, 0L, SEEK_END);
    (void) lseek(gnhfp->fd, 0L, SEEK_SET);
    if ((size_t) filesz <  (sizeof hpid
                   + sizeof lev
                   + sizeof savename
                   + sizeof indicator
                   + sizeof file_cscount
                   + sizeof version_data + sizeof pltmpsiz)) {
        const char *fq_save;

        /* this indicates a .0 file that was created as part of
         * recover that did not complete. There could be an intact
         * savefile already there. Check for that and return TRUE
         * if there is. */
        set_savefile_name(TRUE);
        fq_save = fqname(gs.SAVEF, SAVEPREFIX, 0);
        find_savefile(fq_save);
        if (access(fq_save, F_OK) == 0 || only_compressed(fq_save)) {
            close_nhfile(gnhfp);
#ifdef ONE_SUFFIX_ONLY
            tidy_levelfiles(); /* see below */
#endif
            delete_levelfile(0);
            /* tells the caller that there is a save file to load, the
               same as at the end below */
            program_state.in_self_recover = TRUE;
            return TRUE;
        } else {
            /* savefile doesn't exist, so fall through */
        }
    }
    if (read(gnhfp->fd, (genericptr_t) &hpid, sizeof hpid) != sizeof hpid) {
        raw_printf("\n%s\n%s\n",
                   "Checkpoint data incompletely written"
                   " or subsequently clobbered.",
                   "Recovery impossible.");
        close_nhfile(gnhfp);
        return FALSE;
    }
    if (read(gnhfp->fd, (genericptr_t) &savelev, sizeof(savelev))
        != sizeof(savelev)) {
        raw_printf("\n%s %s %s\n",
                   "Checkpointing was not in effect for",
                   gl.lock,
                   "-- recovery impossible.");
        close_nhfile(gnhfp);
        return FALSE;
    }
    if ((read(gnhfp->fd, (genericptr_t) savename, sizeof savename)
         != sizeof savename)
        || (read(gnhfp->fd, (genericptr_t) &indicator, sizeof indicator)
            != sizeof indicator)
        || (read(gnhfp->fd, (genericptr_t) &file_cscount, sizeof file_cscount)
            != sizeof file_cscount)
        || (file_cscount <= cscount
            && read(gnhfp->fd, (genericptr_t) &cscbuf, file_cscount)
                    != file_cscount)
        || (read(gnhfp->fd, (genericptr_t) &version_data, sizeof version_data)
            != sizeof version_data)
        || (read(gnhfp->fd, (genericptr_t) &pltmpsiz, sizeof pltmpsiz)
            != sizeof pltmpsiz) || (pltmpsiz > PL_NSIZ_PLUS)
        || (read(gnhfp->fd, (genericptr_t) &tmpplbuf, pltmpsiz)
            != pltmpsiz)
        || savelev < 1 || savelev >= SIZE(processed)) {
        raw_printf("\nError reading %s -- can't recover.\n", gl.lock);
        close_nhfile(gnhfp);
        return FALSE;
    }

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

    /*
     *
     * Set a flag for the savefile routines to know the
     * circumstances and act accordingly:
     *    program_state.in_self_recover
     */
    program_state.in_self_recover = TRUE;
    set_savefile_name(TRUE);
    snhfp = create_savefile();
    if (!snhfp) {
        raw_printf("\nCannot recover savefile %s.\n", gs.SAVEF);
        close_nhfile(gnhfp);
        return FALSE;
    }

    lnhfp = open_levelfile(savelev, errbuf);
    if (!lnhfp) {
        raw_printf("\n%s\n", errbuf);
        close_nhfile(gnhfp);
        discard_savefile(snhfp);
        return FALSE;
    }
    if (empty_file(lnhfp)) {
        /* a save made of that couldn't be restored, and the files of all
           other levels would be gone */
        raw_printf("\nThe file of level %d is empty -- can't recover.\n",
                   savelev);
        close_nhfile(lnhfp);
        close_nhfile(gnhfp);
        discard_savefile(snhfp);
        return FALSE;
    }

    store_version(snhfp);

    if (savewrite_failure)
        goto cleanup;

    if (snhfp->structlevel)
        bufoff(snhfp->fd);

    /* TODO: this is not a single byte, so a big-endian byte swap
     * might be necessary here, if anyone is concerned about big-endian */
    Sfo_int(snhfp, &pltmpsiz, "plname-size");
    savewrite_failure = (const char *) 0;
    if (savewrite_failure)
        goto cleanup;

    Sfo_char(snhfp, tmpplbuf, "plname", pltmpsiz);
    savewrite_failure = (const char *) 0;
    if (savewrite_failure)
        goto cleanup;

    if (!copy_bytes(lnhfp->fd, snhfp->fd)) {
        close_nhfile(gnhfp);
        discard_savefile(snhfp);
        close_nhfile(lnhfp);
        return FALSE;
    }
    close_nhfile(lnhfp);
    processed[savelev] = 1;

    if (!copy_bytes(gnhfp->fd, snhfp->fd)) {
        close_nhfile(gnhfp);
        discard_savefile(snhfp);
        return FALSE;
    }
    close_nhfile(gnhfp);
    processed[0] = 1;

#ifdef CROSS_TO_3DS
    nh3ds_level_files(there, SIZE(there), "");
#endif
    for (lev = 1; lev < 256; lev++) {
        /* level numbers are kept in xint8's in save.c, so the
         * maximum level number (for the endlevel) must be < 256
         */
#ifdef CROSS_TO_3DS
        if (!there[lev])
            continue;
#endif
        if (lev != savelev) {
            lnhfp = open_levelfile(lev, (char *) 0);
            if (lnhfp && empty_file(lnhfp)) {
                /* without this level the hero would be lost on going back
                   there, or on the next save */
                raw_printf("\nThe file of level %d is empty -- can't"
                           " recover.\n", lev);
                close_nhfile(lnhfp);
                discard_savefile(snhfp);
                return FALSE;
            } else if (lnhfp) {
                /* any or all of these may not exist */
                levc = (xint8) lev;
                if (write(snhfp->fd, (genericptr_t) &levc, sizeof levc)
                    != sizeof levc) {
                    raw_printf(
                       "\nError writing %s; recovery failed (level header).\n",
                       gs.SAVEF);
                    close_nhfile(lnhfp);
                    discard_savefile(snhfp);
                    return FALSE;
                }
                if (!copy_bytes(lnhfp->fd, snhfp->fd)) {
                    close_nhfile(lnhfp);
                    discard_savefile(snhfp);
                    return FALSE;
                }
                close_nhfile(lnhfp);
                processed[lev] = 1;
            }
        }
    }
    if (snhfp->structlevel)
        bufon(snhfp->fd);
    if (!commit_nhfile(snhfp)) {
        raw_printf("\nCannot recover savefile %s: %s.\n", gs.SAVEF,
                   why_not_written());
#ifndef WRITE_BESIDE
        (void) delete_savefile();
#endif
        return FALSE;
    }
    /*
     * We have a successful savefile!
     * Only now do we erase the level files.
     */
#ifdef ONE_SUFFIX_ONLY
    /* while #0 is still there: getlock() doesn't look for these files, which
       takes its time on a floppy disk, when there is no old game */
    tidy_levelfiles();
#endif
    for (lev = 0; lev < 256; lev++) {
        if (processed[lev]) {
            const char *fq_lock;

            set_levelfile_name(gl.lock, lev);
            fq_lock = fqname(gl.lock, LEVELPREFIX, 3);
            (void) unlink(fq_lock);
        }
    }
 cleanup:
    if (savewrite_failure) {
        raw_printf("\nError writing %s; recovery failed (%s).\n",
                   gs.SAVEF, savewrite_failure);
        close_nhfile(gnhfp);
        discard_savefile(snhfp);
        close_nhfile(lnhfp);
        program_state.in_self_recover = FALSE;
        return FALSE;
    }
    /* we don't clear program_state.in_self_recover here, we
       leave it as a flag to reload the structlevel savefile
       in the caller. The caller should then clear it. */
    return TRUE;
}

/* ----------  END INTERNAL RECOVER ----------- */
#endif /*SELF_RECOVER*/

/* ----------  OTHER ----------- */

ATTRNORETURN void
do_deferred_showpaths(int code)
{
    gd.deferred_showpaths = FALSE;
    reveal_paths(code);

    /* cleanup before heading to an exit */
    freedynamicdata();
    dlb_cleanup();
    l_nhcore_done();

#ifdef UNIX
    after_opt_showpaths(gd.deferred_showpaths_dir);
#else
#ifndef WIN32
#ifdef CHDIR
    chdirx(gd.deferred_showpaths_dir, 0);
#endif
#endif
#if defined(WIN32) || defined(MICRO) || defined(OS2)
    nethack_exit(EXIT_SUCCESS);
#else
    exit(EXIT_SUCCESS);
#endif
#endif
}
#endif /* !SFCTOOL */

#ifdef DEBUG
/* used by debugpline() to decide whether to issue a message
 * from a particular source file; caller passes __FILE__ and we check
 * whether it is in the source file list supplied by SYSCF's DEBUGFILES
 *
 * pass FALSE to override wildcard matching; useful for files
 * like dungeon.c and questpgr.c, which generate a ridiculous amount of
 * output if DEBUG is defined and effectively block the use of a wildcard */
boolean
debugcore(const char *filename, boolean wildcards)
{
    const char *debugfiles, *p;

    /* debugpline() messages might disclose information that the player
       doesn't normally get to see, so only display them in wizard mode */
    if (!wizard)
        return FALSE;

    if (!filename || !*filename)
        return FALSE; /* sanity precaution */

    debugfiles = sysopt.debugfiles;
    /* usual case: sysopt.debugfiles will be empty */
    if (!debugfiles || !*debugfiles)
        return FALSE;

    /* strip filename's path if present */
    filename = nh_basename(filename, TRUE);

    /*
     * Wildcard match will only work if there's a single pattern (which
     * might be a single file name without any wildcarding) rather than
     * a space-separated list.
     * [to NOT do: We could step through the space-separated list and
     * attempt a wildcard match against each element, but that would be
     * overkill for the intended usage.]
     */
    if (wildcards && pmatch(debugfiles, filename))
        return TRUE;

    /* check whether filename is an element of the list */
    if ((p = strstr(debugfiles, filename)) != 0) {
        int l = (int) strlen(filename);

        if ((p == debugfiles || p[-1] == ' ' || p[-1] == '/')
            && (p[l] == ' ' || p[l] == '\0'))
            return TRUE;
    }
    return FALSE;
}

#endif /*DEBUG*/

#ifndef SFCTOOL

#define SYSCONFFILE "system configuration file"

void
reveal_paths(int code)
{
#if defined(SYSCF)
    boolean skip_sysopt = FALSE;
#endif
    const char *fqn, *nodumpreason;

    char buf[BUFSZ];
#if defined(SYSCF) || !defined(UNIX) || defined(DLB)
    const char *filep;
#ifdef SYSCF
    const char *gamename = (gh.hname && *gh.hname) ? gh.hname : "EvilHack";
#endif
#endif
#if defined(PREFIXES_IN_USE)
    const char *cstrp;
#endif
#ifdef UNIX
    char *endp, *envp, cwdbuf[PATH_MAX];
#endif
    if (nomakedefs.git_sha) {
        raw_printf("EvilHack Git Secure Hash: %s", nomakedefs.git_sha);
    }
#ifdef PREFIXES_IN_USE
    int i, maxlen = 0;

    raw_print("Variable playground locations:");
    for (i = 0; i < PREFIX_COUNT; i++)
        raw_printf("    [%-10s]=\"%s\"", fqn_prefix_names[i],
                   gf.fqn_prefix[i] ? gf.fqn_prefix[i] : "not set");
#endif

    /* sysconf file */

#ifdef SYSCF
#ifdef PREFIXES_IN_USE
    cstrp = fqn_prefix_names[SYSCONFPREFIX];
    maxlen = BUFSZ - sizeof " (in )";
    if (cstrp && (int) strlen(cstrp) < maxlen)
        Sprintf(buf, " (in %s)", cstrp);
#else
    buf[0] = '\0';
#endif
    raw_printf("%s %s%s:", s_suffix(gamename),
               SYSCONFFILE, buf);
#ifdef SYSCF_FILE
    filep = SYSCF_FILE;
#else
    filep = "sysconf";
#endif
    fqn = fqname(filep, SYSCONFPREFIX, 0);
    if (fqn) {
        set_configfile_name(fqn);
        filep = get_configfile();
    }
    raw_printf("    \"%s\"", filep);
    if (code == 1) {
        raw_printf("NOTE: The %s above is missing or inaccessible!",
                   SYSCONFFILE);
        skip_sysopt = TRUE;
    }
#else /* !SYSCF */
    raw_printf("No system configuration file.");
#endif /* ?SYSCF */

    /* symbols file */

    buf[0] = '\0';
#ifndef UNIX
#ifdef PREFIXES_IN_USE
#ifdef WIN32
    cstrp = fqn_prefix_names[SYSCONFPREFIX];
#else
    cstrp = fqn_prefix_names[HACKPREFIX];
#endif /* WIN32 */
    maxlen = BUFSZ - sizeof " (in )";
    if (cstrp && (int) strlen(cstrp) < maxlen)
        Sprintf(buf, " (in %s)", cstrp);
#endif /* PREFIXES_IN_USE */
    raw_printf("The loadable symbols file%s:", buf);
#endif /* UNIX */

#ifdef UNIX
    envp = getcwd(cwdbuf, PATH_MAX);
    if (envp) {
        raw_print("The loadable symbols file:");
        raw_printf("    \"%s/%s\"", envp, SYMBOLS);
    }
#else /* UNIX */
    filep = SYMBOLS;
#ifdef PREFIXES_IN_USE
#ifdef WIN32
    fqn = fqname(filep, SYSCONFPREFIX, 1);
#else
    fqn = fqname(filep, HACKPREFIX, 1);
#endif /* WIN32 */
    if (fqn)
        filep = fqn;
#endif /* PREFIXES_IN_USE */
    raw_printf("    \"%s\"", filep);
#endif /* UNIX */

    /* dlb vs non-dlb */

    buf[0] = '\0';
#ifdef PREFIXES_IN_USE
    cstrp = fqn_prefix_names[DATAPREFIX];
    maxlen = BUFSZ - sizeof " (in )";
    if (cstrp && (int) strlen(cstrp) < maxlen)
        Sprintf(buf, " (in %s)", cstrp);
#endif
#ifdef DLB
    raw_printf("Basic data files%s are collected inside:", buf);
    filep = DLBFILE;
#ifdef VERSION_IN_DLB_FILENAME
    Strcpy(buf, build_dlb_filename((const char *) 0));
#ifdef PREFIXES_IN_USE
    fqn = fqname(buf, DATAPREFIX, 1);
    if (fqn)
        filep = fqn;
#endif /* PREFIXES_IN_USE */
#endif
    raw_printf("    \"%s\"", filep);
#ifdef DLBFILE2
    filep = DLBFILE2;
    raw_printf("    \"%s\"", filep);
#endif
#else /* !DLB */
    raw_printf("Basic data files%s are in many separate files.", buf);
#endif /* ?DLB */

    /* dumplog */

    fqn = (char *) 0;
#ifndef DUMPLOG
    nodumpreason = "not supported";
#else
    nodumpreason = "disabled";
#ifdef SYSCF
    if (!skip_sysopt) {
        fqn = sysopt.dumplogfile;
        if (!fqn)
            nodumpreason = "DUMPLOGFILE is not set in " SYSCONFFILE;
    } else {
        nodumpreason = SYSCONFFILE " is missing; no DUMPLOGFILE setting";
    }
#else  /* !SYSCF */
#ifdef DUMPLOG_FILE
    fqn = DUMPLOG_FILE;
#endif
#endif /* ?SYSCF */
    if (fqn && *fqn) {
        raw_print("Your end-of-game disclosure file:");
        (void) dump_fmtstr(fqn, buf, FALSE);
        buf[sizeof buf - sizeof "    \"\""] = '\0';
        raw_printf("    \"%s\"", buf);
    } else {
        raw_printf("No end-of-game disclosure file (%s).", nodumpreason);
    }
#endif /* ?DUMPLOG */

#ifdef SYSCF
#ifdef WIN32
    if (!skip_sysopt) {
        if (sysopt.portable_device_paths) {
            const char *pd = get_portable_device();

            /* an empty value for pd indicates that portable_device_paths
               got set TRUE in a sysconf file other than the one containing
               the executable; disregard it */
            if (strlen(pd) > 0) {
                raw_printf("portable_device_paths (set in sysconf):");
                raw_printf("    \"%s\"", pd);
            }
        }
    }
#endif
#endif

    /* personal configuration file */

    buf[0] = '\0';
#ifdef PREFIXES_IN_USE
    cstrp = fqn_prefix_names[CONFIGPREFIX];
    maxlen = BUFSZ - sizeof " (in )";
    if (cstrp && (int) strlen(cstrp) < maxlen)
        Sprintf(buf, " (in %s)", cstrp);
#endif /* PREFIXES_IN_USE */
    raw_printf("Your personal configuration file%s:", buf);

#ifdef UNIX
    buf[0] = '\0';
    if ((envp = nh_getenv("HOME")) != 0) {
        copynchars(buf, envp, (int) sizeof buf - 1 - 1);
        Strcat(buf, "/");
    }
    endp = eos(buf);
    copynchars(endp, get_default_configfile(),
               (int) (sizeof buf - 1 - strlen(buf)));
#if defined(__APPLE__) /* UNIX+__APPLE__ => MacOSX aka OSX aka macOS */
    if (envp) {
        /* note: access() here is safe as we don't actually open the file */
        if (access(buf, 4) == -1) { /* 4: R_OK, -1: failure */
            /* read access to default failed; might be protected excessively
               but more likely it doesn't exist; try first alternate:
               "$HOME/Library/Pref..."; 'endp' points past '/' */
            copynchars(endp, "Library/Preferences/EvilHack Defaults",
                       (int) (sizeof buf - 1 - strlen(buf)));
            if (access(buf, 4) == -1) {
                /* first alternate failed, try second:
                   ".../EvilHack Defaults.txt"; no 'endp', just append */
                copynchars(eos(buf), ".txt",
                           (int) (sizeof buf - 1 - strlen(buf)));
                if (access(buf, 4) == -1) {
                    /* second alternate failed too, so revert to the
                       original default ("$HOME/.evilhackrc") for message */
                    copynchars(endp, get_default_configfile(),
                               (int) (sizeof buf - 1 - strlen(buf)));
                }
            }
        }
    }
#endif /* __APPLE__ */
    raw_printf("    \"%s\"", buf);
#else /* !UNIX */
    fqn = (const char *) 0;
#ifdef PREFIXES_IN_USE
    fqn = fqname(get_default_configfile(), CONFIGPREFIX, 2);
#endif
    raw_printf("    \"%s\"", fqn ? fqn : get_default_configfile());
#endif  /* ?UNIX */

    raw_print("");
#if defined(WIN32) && !defined(WIN32CON)
    wait_synch();
#endif
#ifndef DUMPLOG
#ifdef SYSCF
    nhUse(skip_sysopt);
#endif
    nhUse(nodumpreason);
#endif
}

/* ----------  BEGIN TRIBUTE ----------- */

/* 3.6 tribute code
 */

#define SECTIONSCOPE 1
#define TITLESCOPE 2
#define PASSAGESCOPE 3

#define MAXPASSAGES SIZE(svc.context.novel.pasg) /* 20 */

staticfn int choose_passage(int, unsigned);

/* choose a random passage that hasn't been chosen yet; once all have
   been chosen, reset the tracking to make all passages available again */
staticfn int
choose_passage(int passagecnt, /* total of available passages */
               unsigned oid)   /* book.o_id, used to determine whether
                                  re-reading same book */
{
    int idx, res;

    if (passagecnt < 1)
        return 0;

    /* if a different book or we've used up all the passages already,
       reset in order to have all 'passagecnt' passages available */
    if (oid != svc.context.novel.id || svc.context.novel.count == 0) {
        int i, range = passagecnt, limit = MAXPASSAGES;

        svc.context.novel.id = oid;
        if (range <= limit) {
            /* collect all of the N indices */
            svc.context.novel.count = passagecnt;
            for (idx = 0; idx < MAXPASSAGES; idx++)
                svc.context.novel.pasg[idx] = (xint16) ((idx < passagecnt)
                                                   ? idx + 1 : 0);
        } else {
            /* collect MAXPASSAGES of the N indices */
            svc.context.novel.count = MAXPASSAGES;
            for (idx = i = 0; i < passagecnt; ++i, --range)
                if (range > 0 && rn2(range) < limit) {
                    svc.context.novel.pasg[idx++] = (xint16) (i + 1);
                    --limit;
                }
        }
    }

    idx = rn2(svc.context.novel.count);
    res = (int) svc.context.novel.pasg[idx];
    /* move the last slot's passage index into the slot just used
       and reduce the number of passages available */
    svc.context.novel.pasg[idx]
                          = svc.context.novel.pasg[--svc.context.novel.count];
    return res;
}

/* Returns True if you were able to read something. */
boolean
read_tribute(const char *tribsection, const char *tribtitle,
             int tribpassage, char *nowin_buf, int bufsz,
             unsigned oid) /* book identifier */
{
    dlb *fp;
    char line[BUFSZ], lastline[BUFSZ];

    int scope = 0;
    int linect = 0, passagecnt = 0, targetpassage = 0;
    const char *badtranslation = "an incomprehensible foreign translation";
    boolean matchedsection = FALSE, matchedtitle = FALSE;
    winid tribwin = WIN_ERR;
    boolean grasped = FALSE;
    boolean foundpassage = FALSE;

    if (nowin_buf)
        *nowin_buf = '\0';

    /* check for mandatories */
    if (!tribsection || !tribtitle) {
        if (!nowin_buf)
            pline("It's %s of \"%s\"!", badtranslation, tribtitle);
        return grasped;
    }

    debugpline3("read_tribute %s, %s, %d.", tribsection, tribtitle,
                tribpassage);

    fp = dlb_fopen(TRIBUTEFILE, "r");
    if (!fp) {
        /* this is actually an error - cannot open tribute file! */
        if (!nowin_buf)
            You_feel("too overwhelmed to continue!");
        return grasped;
    }

    /*
     * Syntax (not case-sensitive):
     *  %section books
     *
     * In the books section:
     *    %title booktitle (n)
     *          where booktitle=book title without quotes
     *          (n)= total number of passages present for this title
     *    %passage k
     *          where k=sequential passage number
     *
     * %e ends the passage/book/section
     *    If in a passage, it marks the end of that passage.
     *    If in a book, it marks the end of that book.
     *    If in a section, it marks the end of that section.
     *
     *  %section death
     */

    *line = *lastline = '\0';
    while (dlb_fgets(line, sizeof line, fp) != 0) {
        linect++;
        (void) strip_newline(line);
        switch (line[0]) {
        case '%':
            if (!strncmpi(&line[1], "section ", sizeof "section " - 1)) {
                char *st = &line[9]; /* 9 from "%section " */

                scope = SECTIONSCOPE;
                matchedsection = !strcmpi(st, tribsection) ? TRUE : FALSE;
            } else if (!strncmpi(&line[1], "title ", sizeof "title " - 1)) {
                char *st = &line[7]; /* 7 from "%title " */
                char *p1, *p2;

                if ((p1 = strchr(st, '(')) != 0) {
                    *p1++ = '\0';
                    (void) mungspaces(st);
                    if ((p2 = strchr(p1, ')')) != 0) {
                        *p2 = '\0';
                        passagecnt = atoi(p1);
                        scope = TITLESCOPE;
                        if (matchedsection && !strcmpi(st, tribtitle)) {
                            matchedtitle = TRUE;
                            targetpassage = !tribpassage
                                             ? choose_passage(passagecnt, oid)
                                             : (tribpassage <= passagecnt)
                                                ? tribpassage : 0;
                        } else {
                            matchedtitle = FALSE;
                        }
                    }
                }
            } else if (!strncmpi(&line[1], "passage ",
                                 sizeof "passage " - 1)) {
                int passagenum = 0;
                char *st = &line[9]; /* 9 from "%passage " */

                mungspaces(st);
                passagenum = atoi(st);
                if (passagenum > 0 && passagenum <= passagecnt) {
                    scope = PASSAGESCOPE;
                    if (matchedtitle && passagenum == targetpassage) {
                        foundpassage = TRUE;
                        if (!nowin_buf) {
                            tribwin = create_nhwindow(NHW_MENU);
                            if (tribwin == WIN_ERR)
                                goto cleanup;
                        }
                    }
                }
            } else if (!strncmpi(&line[1], "e ", sizeof "e " - 1)) {
                if (foundpassage)
                    goto cleanup;
                if (scope == TITLESCOPE)
                    matchedtitle = FALSE;
                if (scope == SECTIONSCOPE)
                    matchedsection = FALSE;
                if (scope)
                    --scope;
            } else {
                debugpline1("tribute file error: bad %% command, line %d.",
                            linect);
            }
            break;
        case '#':
            /* comment only, next! */
            break;
        default:
            if (foundpassage) {
                if (!nowin_buf) {
                    /* outputting multi-line passage to text window */
                    putstr(tribwin, 0, line);
                    if (*line)
                        Strcpy(lastline, line);
                } else {
                    /* fetching one-line passage into buffer */
                    copynchars(nowin_buf, line, bufsz - 1);
                    goto cleanup; /* don't wait for "%e passage" */
                }
            }
        }
    }

 cleanup:
    (void) dlb_fclose(fp);
    if (nowin_buf) {
        /* one-line buffer */
        grasped = *nowin_buf ? TRUE : FALSE;
    } else {
        if (tribwin != WIN_ERR) { /* implies 'foundpassage' */
            /* multi-line window, normal case;
               if lastline is empty, there were no non-empty lines between
               "%passage n" and "%e passage" so we leave 'grasped' False */
            if (*lastline) {
                char *p;

                display_nhwindow(tribwin, FALSE);
                /* put the final attribution line into message history,
                   analogous to the summary line from long quest messages */
                if (strchr(lastline, '['))
                    mungspaces(lastline); /* to remove leading spaces */
                else /* construct one if necessary */
                    Sprintf(lastline, "[%s, by Terry Pratchett]", tribtitle);
                if ((p = strrchr(lastline, ']')) != 0)
                    Sprintf(p, "; passage #%d]", targetpassage);
                putmsghistory(lastline, FALSE);
                grasped = TRUE;
            }
            destroy_nhwindow(tribwin);
        }
        if (!grasped)
            /* multi-line window, problem */
            pline("It seems to be %s of \"%s\"!", badtranslation, tribtitle);
    }
    return grasped;
}

boolean
Death_quote(char *buf, int bufsz)
{
    unsigned death_oid = 1; /* chance of oid #1 being a novel is negligible */

    return read_tribute("Death", "Death Quotes", 0, buf, bufsz, death_oid);
}

/* ----------  END TRIBUTE ----------- */
#endif /* !SFCTOOL */

#ifdef LIVELOG
#define LLOG_SEP "\t" /* livelog field separator, as a string literal */
#define LLOG_EOL "\n" /* end-of-line, for abstraction consistency */

/* Locks the live log file and writes 'buffer'
 * iff the ll_type matches sysopt.livelog mask.
 * lltype is included in LL entry for post-process filtering also.
 */
void
livelog_add(long ll_type, const char *str)
{
    FILE *livelogfile;
    time_t now;
    int gindx, aindx;
    long realtime;

    if (!(ll_type & sysopt.livelog))
        return;

    /* a broken conduct is not news early in a game; a line that is
       something else as well (a wish, a genocide) is written anyway */
    if (ll_type == LL_CONDUCT && svm.moves < sysopt.ll_conduct_turns)
        return;

    if (discover) /* don't livelog in explore mode */
        return;

    if (lock_file(LIVELOGFILE, SCOREPREFIX, 10)) {
        if (!(livelogfile = fopen_datafile(LIVELOGFILE, "a", SCOREPREFIX))) {
            pline("Cannot open live log file!");
            unlock_file(LIVELOGFILE);
            return;
        }

        now = getnow();
        gindx = flags.female ? 1 : 0;
        /* note on alignment designation:
               aligns[] uses [0] lawful, [1] neutral, [2] chaotic,
               [3] unaligned;
               u.ualign.type uses -1 chaotic, 0 neutral, 1 lawful,
               -128 unaligned;
           so subtracting from 1 converts between the aligned values */
        aindx = (u.ualign.type == A_NONE) ? 3 : 1 - u.ualign.type;
        /* play time in seconds, as master's line has it; once the game
           is over, really_done() has already added the final session */
        realtime = urealtime.realtime;
        if (!program_state.gameover && urealtime.start_timing)
            realtime += timet_delta(now, urealtime.start_timing);
        /* format relies on STD C's implicit concatenation of
           adjacent string literals */
        (void) fprintf(livelogfile,
                       "lltype=%ld"    LLOG_SEP  "name=%s"       LLOG_SEP
                       "role=%s"       LLOG_SEP  "race=%s"       LLOG_SEP
                       "gender=%s"     LLOG_SEP  "align=%s"      LLOG_SEP
                       "turns=%ld"     LLOG_SEP  "realtime=%ld"  LLOG_SEP
                       "starttime=%ld" LLOG_SEP  "curtime=%ld"   LLOG_SEP
                       "message=%s"    LLOG_EOL,
                       (ll_type & sysopt.livelog), svp.plname,
                       gu.urole.filecode, gu.urace.filecode,
                       genders[gindx].filecode, aligns[aindx].filecode,
                       svm.moves, realtime, timet_to_seconds(ubirthday),
                       timet_to_seconds(now), str);
        (void) fclose(livelogfile);
        unlock_file(LIVELOGFILE);
    }
}
#undef LLOG_SEP
#undef LLOG_EOL

#else

void
livelog_add(long ll_type UNUSED, const char *str UNUSED)
{
    /* nothing here */
}

#endif /* !LIVELOG */

/*files.c*/
