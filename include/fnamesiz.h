/* $NHDT-Header: NetHack 5.0 fnamesiz.h 2026/09/30_14:47:34 NetHack-5.0:1.10 $ */
/*-Copyright (c) Michael Allison, 2020. */
/* NetHack may be freely redistributed.  See license for details. */

#ifndef FNAMESIZ_H
#define FNAMESIZ_H

/*
 *  Declarations for some file name sizes, some of which need to be shared
 *  between NetHack and recover. By placing them in here, there is less
 *  chance of deviation between the two.
 */

#if !defined(MICRO) && !defined(VMS) && !defined(WIN32)
#define LOCKNAMESIZE (PL_NSIZ + 14) /* long enough for uid+name+.99 */
#define LOCKNAMEINIT "1lock"
#define BONESINIT "bonesnn.xxx.le"
#define BONESSIZE sizeof(BONESINIT)
#else
#if defined(MICRO)
#define LOCKNAMESIZE FILENAME
#define LOCKNAMEINIT ""
#define BONESINIT ""
#define BONESSIZE FILENAME
#endif
#if defined(VMS)
#define LOCKNAMESIZE (PL_NSIZ + 17) /* long enough for _uid+name+.99;1 */
#define LOCKNAMEINIT "1lock"
#define BONESINIT "bonesnn.xxx_le;1"
#define BONESSIZE sizeof(BONESINIT)
#endif
#if defined(WIN32)
#define LOCKNAMESIZE (PL_NSIZ + 25) /* long enough for username+-+name+.99 */
#define LOCKNAMEINIT ""
#define BONESINIT "bonesnn.xxx.le"
#define BONESSIZE sizeof(BONESINIT)
#endif
#endif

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
#ifdef MAC68K
#ifndef SAVEX
#define SAVEX ""
#endif
#ifndef SAVE_EXTENSION
#define SAVE_EXTENSION ""
#endif
#endif /* MAC */
#endif /* else !VMS */
#endif /* else !(UNIX || __BEOS__) */

#ifndef SAVE_EXTENSION
#define SAVE_EXTENSION ""
#endif

#ifndef MICRO
#define SAVESIZE (PL_NSIZ + sizeof(SAVEX) + sizeof(SAVE_EXTENSION) + INDSIZE)
#else
#define SAVESIZE FILENAME
#endif

/*
 *  Levels, checkpoints and saves are written beside the file that they are
 *  going to replace; see commit_nhfile() and commit_levelfiles() in files.c.
 *  VMS still writes over the old one.
 */
#ifndef VMS
#define WRITE_BESIDE
#endif
/* what a file is called until it is put in place */
#define NEWFILE_SUFFIX ".new"
/* the #0 of a checkpoint whose files are all complete but not in place yet */
#define ALLFILES_SUFFIX ".all"
/* the old save while the new one is put in place, where that takes two steps;
   not ".old", which is what players call a copy of their own */
#define PREVFILE_SUFFIX ".prv"
/* a save that was given up; no list of saved games offers it */
#define BAKFILE_SUFFIX ".bak"
/* names of 8.3 characters, or 31 on the Mac, have no room for a second suffix:
   it takes the place of the one that is there. None of these systems can be
   relied on to rename a file to a name that exists */
#if defined(MICRO) || defined(MAC68K)
#define ONE_SUFFIX_ONLY
#endif

#endif /* FNAMESIZ_H */
