/*
 * mrechelp.r -- the Help text of Recover, the classic Mac's
 * crash-recovery application, for EvilHack.
 * NetHack may be freely redistributed.  See license for details.
 *
 * This is DITL 129 of mrecover.hqx with EvilHack's name in its last
 * sentence; mrecover.hqx itself is not edited. The package recipes
 * copy this resource after mrecover.hqx's, and Rez keeps the later
 * copy of a type and id. A line of the text ends in \r
 */

#include "Multiverse.r"

resource 'DITL' (129, purgeable) {
    {
        {120, 110, 140, 230}, Button { enabled, "OK" },
        {10, 10, 106, 330},   StaticText { disabled,
            "1) Select \"Open...\" from the File menu.\r"
            "2) Select the game to recover from the dialog.\r"
            "3) Wait for the result (OK or Sorry).\r\r"
            "Do not attempt to recover a game that is \"in progress\" "
            "(i.e. still running in EvilHack)!" }
    }
};
