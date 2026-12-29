# $NHDT-Header: NetHack 5.0 README.md 2025/03/01_06:01:14 NetHack-5.0:1.0 $
# Copyright (c) SHIRAKATA Kentaro 2025.
# NetHack may be freely redistributed.  See license for details.

### how to use

 * compile and install NetHack
 * copy the test lua files into the nethack playground dir
 * start nethack in wizmode
 * use wizloadlua extended command to load and run one of the test files.
 * look at the paniclog too: a problem that doesn't stop a script is only
   there.  These are expected: test_des names every monster, also the ones
   that no level should ask for ("level names placeholder monster"), and
   test_lev loads the planes of air and water outside of the endgame
   ("Couldn't place lregion").

test_lev loads every level file in dat and has a list of them, 192 now: a new
level file has to be added there.  It names the files that can't be loaded and
goes on, but an error inside of a contents function (of des.map, des.room and
the like) is a panic, as it is in play.
