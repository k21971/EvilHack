/* $NHDT-Header: NetHack 5.0 nh3dslib.c 2026/11/06_12:55:00 NetHack-5.0:1.1 $ */
/* Copyright (c) Joris Goosen 2026.                                      */
/* NetHack may be freely redistributed.  See license for details.        */

/* newlib gap-fillers for the devkitARM (3DS) build.
 *
 * devkitARM's newlib (armv6k/fpu) lacks chunks of POSIX that the game
 * core references; this file supplies the missing pieces.  Everything
 * here is either a safe no-op or a small reimplementation on top of
 * calls that libsysbase/libctru do provide (open/close).
 *
 *   - getlogin/getpwnam/getpwuid -> NULL: whoami() falls through to
 *     askname() (the front-end supplies a name via shim_askname) and
 *     get_unix_pw()/check_user_string() fail cleanly.
 *   - getuid -> fixed value: only used for lock/save file names.
 *   - umask -> 0: no permission semantics on FAT.
 *   - creat -> open(O_WRONLY|O_CREAT|O_TRUNC): used by getlock().
 *   - rename(): replaces a file that exists, as it does elsewhere; the
 *     console's file system refuses that.
 *   - read/lseek/close: read() reads ahead; without that each field of a
 *     level or save file is a request to the SD card.
 *   - abort(): ends in exit(), for the sake of the hold-on-exit screen.
 *   - error(): the port's fatal-error routine (unix normally gets it
 *     from sys/share/unixtty.c, which needs termios and can't be
 *     linked here); mirrors the unixtty.c behavior using the shim
 *     windowport.
 *   - intron/introff: no-ops (there are no ^C interrupts to toggle;
 *     unixtty.c defines them for the tty port).
 *   - waitpid/getgid/setgid/setuid/execv: referenced only by code
 *     paths behind runtime checks that never fire on the 3DS (the
 *     msghandler fork in pline.c); return failure or no-op so the
 *     link succeeds.
 *
 * If the link demands more symbols, add them here (NO_SIGNAL, NOSHELL,
 * NOSUSPEND, NOMAIL and NO_FILE_LINKS already compile the rest away).
 */

#include "hack.h"

#include <dirent.h>
#include <fcntl.h>
#include <pwd.h>
#include <reent.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/types.h>
#include <unistd.h>

/* ----------------------------------------------------------------------*/
/* user database                                                          */
/* ----------------------------------------------------------------------*/

char *
getlogin(void)
{
    return (char *) 0;
}

struct passwd *
getpwnam(const char *nam)
{
    (void) nam;
    return (struct passwd *) 0;
}

struct passwd *
getpwuid(uid_t uid)
{
    (void) uid;
    return (struct passwd *) 0;
}

uid_t
getuid(void)
{
    return (uid_t) 1; /* single-user handheld */
}

/* ----------------------------------------------------------------------*/
/* file modes / fds                                                       */
/* ----------------------------------------------------------------------*/

mode_t
umask(mode_t cmask)
{
    (void) cmask;
    return (mode_t) 0;
}

int
creat(const char *path, mode_t mode)
{
    return open(path, O_WRONLY | O_CREAT | O_TRUNC, mode);
}

/* No advisory file locking on the 3DS (libsysbase's fcntl() rejects
 * F_SETLK, which made lock_file() on the "perm" lock give up after 10
 * retries).  The 3DS runs a single game process, so pretending every
 * lock attempt succeeds preserves the upstream USE_FCNTL code path
 * (unixconf.h defines USE_FCNTL whenever POSIX_TYPES is set).  Other
 * fcntl commands never occur in this binary. */
int
fcntl(int fd, int cmd, ...)
{
    (void) fd;
    switch (cmd) {
    case F_SETLK:
    case F_SETLKW:
        return 0;
    default:
        return -1;
    }
}

/* The game reads its level and save files one field at a time, and every
 * plain read() is a request to the SD card: thousands of them, or more than
 * two seconds, for one level.  So get a larger piece and hand it out.  There
 * is one buffer, for the file that was read last.  stdio has buffers of its
 * own and calls _read_r() and _close_r(), not these */
static char readbuf[32 * 1024];
static int readbuf_fd = -1;
static size_t readbuf_pos, readbuf_len; /* handed out so far, and all of it */

/* give the buffer up; a file that is still in use goes back to the position
 * its reader has arrived at */
static int
readbuf_drop(void)
{
    int res = 0;

    if (readbuf_fd >= 0 && readbuf_pos < readbuf_len
        && _lseek_r(_REENT, readbuf_fd,
                    (off_t) readbuf_pos - (off_t) readbuf_len, SEEK_CUR) < 0)
        res = -1;
    readbuf_fd = -1;
    readbuf_pos = readbuf_len = 0;
    return res;
}

ssize_t
read(int fd, void *buf, size_t len)
{
    char *dest = (char *) buf;
    size_t n, done = 0;
    ssize_t got;

    if (fd != readbuf_fd) {
        (void) readbuf_drop();
        readbuf_fd = fd;
    }
    while (done < len) {
        if (readbuf_pos == readbuf_len) {
            readbuf_pos = readbuf_len = 0;
            got = _read_r(_REENT, fd, readbuf, sizeof readbuf);
            if (got <= 0) /* the end of the file, or an error */
                return done ? (ssize_t) done : got;
            readbuf_len = (size_t) got;
        }
        n = readbuf_len - readbuf_pos;
        if (n > len - done)
            n = len - done;
        (void) memcpy(dest + done, readbuf + readbuf_pos, n);
        readbuf_pos += n;
        done += n;
    }
    return (ssize_t) done;
}

off_t
lseek(int fd, off_t offset, int whence)
{
    if (fd == readbuf_fd && readbuf_drop() < 0)
        return (off_t) -1;
    return _lseek_r(_REENT, fd, offset, whence);
}

int
close(int fd)
{
    if (fd == readbuf_fd) {
        readbuf_fd = -1; /* its position doesn't matter any more */
        readbuf_pos = readbuf_len = 0;
    }
    return _close_r(_REENT, fd);
}

/* not ".old", which is what players call a copy of their own */
#define OLD_SUFFIX ".ehprev"

/* The game writes its files as "<name>.new" and renames them when they are
 * complete (commit_nhfile(), commit_levelfiles()). Where a file can't be
 * renamed over another one, the old file is set aside as "<name>.ehprev"
 * first and goes when the new one is in place. If that fails, the old one
 * gets its name back; should the battery die in between,
 * nh3ds_finish_files() does that */
int
rename(const char *from, const char *to)
{
    char oldname[BUFSZ];

    if (!_rename_r(_REENT, from, to))
        return 0;
    if (access(to, F_OK) != 0)
        return -1; /* it isn't in the way, so that wasn't the reason */
    Snprintf(oldname, sizeof oldname, "%s%s", to, OLD_SUFFIX);
    (void) unlink(oldname);
    if (_rename_r(_REENT, to, oldname) != 0)
        return -1;
    if (_rename_r(_REENT, from, to) != 0) {
        (void) _rename_r(_REENT, oldname, to);
        return -1;
    }
    (void) unlink(oldname);
    return 0;
}

/* is this "*.new" the level file of a checkpoint that is complete but hasn't
 * been put in place? finish_levelfiles() does that when the player wants the
 * game back */
static boolean
is_vouched_for(const char *dir, const char *newname)
{
    char allname[BUFSZ], *p;

    Snprintf(allname, sizeof allname, "%s/%.*s", dir,
             (int) (strlen(newname) - (sizeof NEWFILE_SUFFIX - 1)), newname);
    p = strrchr(allname, '.');
    if (!p || !digit(p[1]))
        return FALSE;
    *p = '\0';
    Snprintf(eos(allname), sizeof allname - strlen(allname), ".0%s",
             ALLFILES_SUFFIX);
    return (boolean) (access(allname, F_OK) == 0);
}

/* clean up after a write that was cut off, before the game looks for its
 * files: "*.ehprev" gets its name back, unless there is a file of that
 * name, which is the newer one then; "*.new" isn't complete and goes, but
 * for the level files of a complete checkpoint */
void
nh3ds_finish_files(const char *dir)
{
    char name[BUFSZ], target[BUFSZ];
    struct dirent *e;
    DIR *d;
    size_t n;
    boolean found;

    do { /* one at a time, the folder isn't changed while it is read */
        found = FALSE;
        if ((d = opendir(dir)) == 0)
            return;
        while (!found && (e = readdir(d)) != 0) {
            n = strlen(e->d_name);
            if (str_end_is(e->d_name, OLD_SUFFIX)) {
                Snprintf(name, sizeof name, "%s/%s", dir, e->d_name);
                Snprintf(target, sizeof target, "%s/%.*s", dir,
                         (int) (n - (sizeof OLD_SUFFIX - 1)), e->d_name);
                found = TRUE;
            } else if (str_end_is(e->d_name, NEWFILE_SUFFIX)
                       && !is_vouched_for(dir, e->d_name)) {
                Snprintf(name, sizeof name, "%s/%s", dir, e->d_name);
                target[0] = '\0';
                found = TRUE;
            }
        }
        (void) closedir(d);
        if (found && target[0] && access(target, F_OK) != 0) {
            if (_rename_r(_REENT, name, target) != 0)
                return;
        } else if (found) {
            if (unlink(name) != 0)
                return;
        }
    } while (found);
}

/* does a file's name start with the len characters of prefix?  Upper and
 * lower case are the same to the console's file system, also outside of
 * ASCII, where we don't know the pairs: any two such bytes will do.  Better a
 * file that isn't ours than one that is missed */
static boolean
same_start(const char *name, const char *prefix, size_t len)
{
    for (; len > 0; --len, ++name, ++prefix)
        if (lowc(*name) != lowc(*prefix) && !(*name & *prefix & 0x80))
            return FALSE;
    return TRUE;
}

/* which level files, #0 to #n-1, can the game in gl.lock have, with that
 * suffix after the number?  A name that isn't there takes as long to open or
 * remove as one that is, and there are hundreds to try, so read the folder
 * instead */
void
nh3ds_level_files(boolean *there, int n, const char *suffix)
{
    struct dirent *e;
    const char *s;
    DIR *d;
    int i;
    size_t len;
    boolean readable;

    set_levelfile_name(gl.lock, 0);
    len = strlen(gl.lock) - 1; /* without the 0 */
    for (i = 0; i < n; ++i)
        there[i] = FALSE;
    d = opendir(".");
    readable = (d != 0);
    while (d && (e = readdir(d)) != 0) {
        if (!same_start(e->d_name, gl.lock, len))
            continue;
        for (i = 0, s = e->d_name + len; digit(*s) && i < n; ++s)
            i = 10 * i + (*s - '0');
        if (s > e->d_name + len && !strcmpi(s, suffix) && i < n)
            there[i] = TRUE;
    }
    if (d)
        (void) closedir(d);
    /* the callers know that #0 is there; if it wasn't seen, don't rely on
     * what was, and try them all; also if the folder can't be read */
    if (!readable || (!there[0] && !*suffix))
        for (i = 0; i < n; ++i)
            there[i] = TRUE;
}

/* for eraseoldlocks(): remove the level files, but not #0 */
void
nh3ds_erase_levels(void)
{
    boolean there[MAXDUNGEON * MAXLEVEL + 2];
    int i;

    nh3ds_level_files(there, SIZE(there), "");
    for (i = 1; i < SIZE(there); ++i)
        if (there[i]) {
            set_levelfile_name(gl.lock, i);
            (void) unlink(fqname(gl.lock, LEVELPREFIX, 0));
        }
}

/* tidy_levelfiles(), by reading the folder */
void
nh3ds_tidy_levels(void)
{
    char allname[BUFSZ];

    set_levelfile_name(gl.lock, 0);
    (void) unlink(beside_name(allname, sizeof allname, gl.lock,
                              ALLFILES_SUFFIX));
    nh3ds_finish_files(".");
}

/* ----------------------------------------------------------------------*/
/* process bits that cannot exist on the 3DS                              */
/* ----------------------------------------------------------------------*/

pid_t
waitpid(pid_t pid, int *status, int options)
{
    (void) pid, (void) options;
    if (status)
        *status = 0;
    return (pid_t) -1;
}

gid_t
getgid(void)
{
    return (gid_t) 0;
}

int
setgid(gid_t gid)
{
    (void) gid;
    return 0;
}

int
setuid(uid_t uid)
{
    (void) uid;
    return 0;
}

int
execv(const char *path, char *const argv[])
{
    (void) path, (void) argv;
    return -1;
}

/* ----------------------------------------------------------------------*/
/* fatal error + interrupt toggles (normally from sys/share/unixtty.c)    */
/* ----------------------------------------------------------------------*/

/* fatal error */
void
error(const char *s, ...)
{
    va_list the_args;
    char buf[BUFSZ];

    va_start(the_args, s);
    (void) vsnprintf(buf, sizeof buf, s, the_args);
    va_end(the_args);
    if (iflags.window_inited)
        exit_nhwindows((char *) 0);
    /* via the windowport, so the reason reaches the port's message
     * ring and the hold-on-exit screen; a bare printf would be wiped
     * the instant control returns to the Homebrew Menu */
    raw_print(buf);
    exit(EXIT_FAILURE);
}

/* panic() comes here in wizard mode, and always when it is called again
 * while it runs.  The library's abort() skips the atexit() handlers, and
 * with them the screen that holds the last message until it has been read */
void
abort(void)
{
    static boolean again = FALSE;

    if (!again) {
        again = TRUE;
        exit(EXIT_FAILURE);
    }
    _exit(EXIT_FAILURE);
}

void
intron(void) /* enable kbd interrupts if enabled when game started */
{
    /* no signals on the 3DS */
}

void
introff(void) /* disable kbd interrupts if required */
{
    /* no signals on the 3DS */
}

/*nh3dslib.c*/
