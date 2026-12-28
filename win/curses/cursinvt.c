/* vim:set cin ft=c sw=4 sts=4 ts=8 et ai cino=Ls\:0t0(0 : -*- mode:c;fill-column:80;tab-width:8;c-basic-offset:4;indent-tabs-mode:nil;c-file-style:"k&r" -*-*/
/* $NHDT-Header: NetHack 5.0 cursinvt.c 2026/04/26_13:29:50 NetHack-5.0:1.38 $ */
/* Copyright (c) Fredrik Ljungdahl, 2017. */
/* NetHack may be freely redistributed.  See license for details. */

#include "curses.h"
#include "hack.h"
#include "wincurs.h"
#include "cursmisc.h"
#include "cursinit.h"
#include "cursinvt.h"
#include "curswins.h"

static void curs_invt_updated(WINDOW *);
static unsigned pi_article_skip(const char *);
static int curs_scroll_invt(WINDOW *);
static void curs_show_invt(WINDOW *);

/*
 * Persistent inventory (perm_invent) for curses interface.
 * It resembles a menu but does not function like one.
 */

/* pseudo menu line data */
struct pi_line {
    char *invtxt;  /* class header or inventory item without letter prefix */
    attr_t c_attr; /* attribute for class headers */
    int color;
    char letter;   /* inventory letter; accelerator if this was really a menu;
                    * used to distinguish item lines from header lines and for
                    * display (no selection possible) */
    int sym;       /* the object's symbol, 0 if it isn't shown; not a copy of
                    * the whole glyph_info, which has a pointer that can be
                    * freed while the line is kept */
    int symcolor;
};
static struct pi_line zero_pi_line;

#define PERMINV_ITEM_PREFIX 4 /* " x) " inventory letter prefix */
#define PERMINV_SYM_WIDTH 2   /* "[ " object symbol behind that */

static unsigned pi_line_prefix(struct pi_line *);
static unsigned pi_line_textwidth(struct pi_line *, unsigned);
static unsigned pi_line_rows(struct pi_line *, unsigned);
static unsigned pi_max_rowoffset(unsigned, unsigned);
static unsigned pi_total_rows(unsigned);

/* full perm_invent data; added to array[] one line at a time */
struct pi_data {
    struct pi_line *array;         /* one element for each line of perminv */
    unsigned allocsize, inuseindx; /* num elements allocated and populated */
    unsigned rowoffset, coloffset; /* for displaying a subset due to space */
    unsigned widest;               /* longest item line's text */
};
#define PERMINV_CHUNK 20 /* number of elements to grow array[] when needed */

/* current persistent inventory */
static struct pi_data pi = { (struct pi_line *) 0, 0, 0, 0, 0, 0 };

/* discard saved persistent inventory data */
void
curs_purge_perminv_data(boolean everything)
{
    if (pi.array) {
        unsigned idx;

        for (idx = 0; idx < pi.inuseindx; ++idx)
            free(pi.array[idx].invtxt), pi.array[idx].invtxt = 0;

        if (everything)
            free(pi.array), pi.array = 0, pi.allocsize = 0;
    }

    pi.inuseindx = 0;
    pi.rowoffset = pi.coloffset = 0;
    pi.widest = 0;
}

/* Runs when the game indicates that the inventory has been updated */
void
curs_update_invt(int arg)
{
    WINDOW *win = curses_get_nhwin(INV_WIN);

    /* Check if the inventory window is enabled in first place */
    if (!win) {
        /* It's not. Re-initialize the main windows if the
           option was enabled, unless the terminal is too narrow for it. */
        if (iflags.perm_invent && curses_inv_fits()) {
            /* [core_]status_initialize, curses_create_main_windows,
               curses_last_messages, [core_]doredraw; doredraw will
               call (*update_inventory) [curses_update_inventory] which
               will call us but 'win' should be defined that time */
            curs_reset_windows(TRUE, FALSE);
            /* if the window can't be created, the recursion ends in docrt(),
               which does nothing when it is called from itself */
        } else if (iflags.perm_invent && arg) {
            pline("This screen has no room for the persistent inventory.");
        }
        return;
    }

    /* clear anything displayed from previous update */
    werase(win);

    if (!arg) {
        /*
         * 'arg'==0 means basic inventory_update():  [re-]populate and
         * [re-]display the persistent inventory window.
         */
        if (pi.array) /* previous data is obsolete */
            curs_purge_perminv_data(FALSE);

        /* ask core to display full inventory in a PICK_NONE menu;
           instead of setting up an ordinary menu, it will indirectly
           call curs_add_invt() for each line (including class headers) */
        repopulate_perminvent();
        /* not 'win': a message during that can have rebuilt the windows */
        win = curses_get_nhwin(INV_WIN);
        if (win)
            curs_invt_updated(win);

    } else {
        /*
         * 'arg'!=0 means #perminv command is providing the player
         * with opportunity to scroll the already displayed persistent
         * inventory window.  Aside from being non-zero, the value of
         * 'arg' is ignored.
         */
        int scrollingdone;

        /* previous data is still valid; let player interactively scroll it */
        do {
            scrollingdone = curs_scroll_invt(win);
            curs_invt_updated(win);
        } while (!scrollingdone);

    }
    return;
}

/* persistent inventory has been updated or scrolled/panned; re-display it */
static void
curs_invt_updated(WINDOW *win)
{
    /* display collected inventory data, probably clipped */
    curs_show_invt(win);

    if (curses_window_has_border(INV_WIN))
        curses_box(win);

    wnoutrefresh(win);
}

/* scroll persistent inventory window forwards or backwards or side-to-side */
static int
curs_scroll_invt(WINDOW *win UNUSED)
{
    char menukeys[QBUFSZ], qbuf[QBUFSZ];
    unsigned maxoffset, totalrows, uheight, uwidth, uhalfwidth, scrlmask;
    int ch, menucmd, height, width;
    int res = 0;
    boolean wrap = iflags.wc2_wraptext;

    curses_get_window_size(INV_WIN, &height, &width);
    uheight    = (unsigned) height;
    uwidth     = (unsigned) width;
    if (!uheight)
        uheight = 1;
    if (!uwidth)
        uwidth = 1;
    uhalfwidth = uwidth / 2;
    totalrows  = wrap ? pi_total_rows(uwidth) : pi.inuseindx;
    if (wrap)
        pi.coloffset = 0;
    maxoffset = pi_max_rowoffset(totalrows, uheight);
    if (pi.rowoffset > maxoffset)
        pi.rowoffset = maxoffset;

    menukeys[0] = '\0';
    scrlmask = 0U;
    if (pi.rowoffset > 0)
        scrlmask |= 1U; /* include scroll backwards: ^ and < */
    if (pi.rowoffset + uheight <= totalrows)
        scrlmask |= 2U; /* include scroll forwards: > and | */
    if (!wrap && pi.coloffset > 0)
        scrlmask |= 4U; /* include scroll left: { */
    if (!wrap && pi.widest > pi.coloffset + uwidth)
        scrlmask |= 8U; /* include scroll right: } */
    (void) collect_menu_keys(menukeys, scrlmask, TRUE);

    Snprintf(qbuf, sizeof qbuf, "Inventory scroll: [%s%s%s] ",
             menukeys, *menukeys ? " " : "", "Ret Esc");

    curses_count_window(qbuf);
    ch = getch();
    curses_note_resize(ch);
    curses_count_window((char *) 0);
    curses_clear_unhighlight_message_window();
    /* the panel may be gone from its place until the screen is repaired,
       which has to wait for the end of this */
    if (curs_resize_key)
        return -1;

    menucmd = ch;
    switch (menucmd) {
    case KEY_ESC:
    case C('c'): /* ^C */
        /* for <escape>, leave window with scrolling as-is */
        res = -1;
        break;
    case '\n':
    case '\r':
    case '\b':
    case '\177':
        /* for <return>, or <space> when already on last page,
           restore window to unscrolled */
        pi.rowoffset = pi.coloffset = 0;
        res = 1;
        break;
    case ' ':
        if (pi.rowoffset + uheight <= totalrows) {
            pi.rowoffset = pi.coloffset = 0;
            res = 1;
            break;
        }
        FALLTHROUGH;
        /*FALLTHRU*/
    case KEY_RIGHT:
    case KEY_NPAGE:
        if (totalrows <= uheight)
            pi.rowoffset = 0;
        else if (pi.rowoffset + 2 * uheight <= totalrows)
            pi.rowoffset += uheight;
        else
            pi.rowoffset = maxoffset;
        break;
    case KEY_LEFT:
    case KEY_PPAGE:
        if (pi.rowoffset >= uheight)
            pi.rowoffset -= uheight;
        else
            pi.rowoffset = 0;
        break;

    case KEY_END:
        if (totalrows > uheight)
            pi.rowoffset = maxoffset;
        else
            pi.rowoffset = 0;
        break;
    case KEY_HOME:
        pi.rowoffset = 0;
        break;

    case KEY_DOWN:
        if (pi.rowoffset + uheight <= totalrows)
            pi.rowoffset += 1;
        break;
    case KEY_UP:
        if (pi.rowoffset > 0)
            pi.rowoffset -= 1;
        else
            pi.rowoffset = 0;
        break;

#if 0
    case MENUCMD_SEARCH:
        break;
#endif
    case '\0':
    default:
        /* only a character can be a menu control key */
        switch ((menucmd <= 0 || menucmd >= 255)
                ? MENUCMD_NONE : get_menu_key_cmd(menucmd)) {
        case MENUCMD_NONE:
        default:
        curses_nhbell();
        break;
    case MENUCMD_FIRST_PAGE:
        pi.rowoffset = 0;
        break;
    case MENUCMD_LAST_PAGE:
        if (totalrows > uheight)
            pi.rowoffset = maxoffset;
        else
            pi.rowoffset = 0;
        break;
    case MENUCMD_PREVIOUS_PAGE:
        if (pi.rowoffset >= uheight)
            pi.rowoffset -= uheight;
        else
            pi.rowoffset = 0;
        break;

    case MENUCMD_NEXT_PAGE:
        if (totalrows <= uheight)
            pi.rowoffset = 0;
        else if (pi.rowoffset + 2 * uheight <= totalrows)
            pi.rowoffset += uheight;
        else
            pi.rowoffset = maxoffset;
        break;
    case MENUCMD_SHIFT_RIGHT:
        if (wrap)
            break;
        if (pi.widest <= uwidth) {
            pi.coloffset = 0;
        } else {
            pi.coloffset += uhalfwidth;
            if (pi.coloffset + uwidth > pi.widest)
                pi.coloffset = pi.widest - uwidth;
        }
        break;
    case MENUCMD_SHIFT_LEFT:
        if (wrap)
            break;
        if (pi.coloffset >= uhalfwidth)
            pi.coloffset -= uhalfwidth;
        else
            pi.coloffset = 0;
        break;

        }
    }
    return res;
}

/* check 'str' for an article prefix and return length of that */
static unsigned
pi_article_skip(const char *str)
{
    unsigned skip = 0; /* number of chars to skip when displaying str */

    /*
     * if (!strncmp(str, "a ", 2))
     *     skip = 2;
     * else if (!strncmp(str, "an ", 3))
     *     skip = 3;
     * else if (!strncmp(str, "the ", 4))
     *     skip = 4;
     */
    if (str[0] == 'a') {
        if (str[1] == ' ')
            skip = 2;
        else if (str[1] == 'n' && str[2] == ' ')
            skip = 3;
    } else if (str[0] == 't') {
        if (str[1] == 'h' && str[2] == 'e' && str[3] == ' ')
            skip = 4;
    }

    return skip;
}

/* number of columns in front of a line's text */
static unsigned
pi_line_prefix(struct pi_line *line)
{
    if (!line->letter)
        return 0;
    return PERMINV_ITEM_PREFIX + (line->sym ? PERMINV_SYM_WIDTH : 0);
}

static unsigned
pi_line_textwidth(struct pi_line *line, unsigned width)
{
    int textwidth = (int) width - (int) pi_line_prefix(line);

    return (unsigned) max(textwidth, 1);
}

static unsigned
pi_line_rows(struct pi_line *line, unsigned width)
{
    const char *str = line->invtxt;
    unsigned skip = line->letter ? pi_article_skip(str) : 0;

    if (!iflags.wc2_wraptext)
        return 1;
    return (unsigned) curses_num_lines(str + skip,
                                       (int) pi_line_textwidth(line, width));
}

static unsigned
pi_max_rowoffset(unsigned totalrows, unsigned height)
{
    unsigned maxoffset;

    if (!totalrows || totalrows <= height)
        return 0;
    if (!height)
        height = 1;
    maxoffset = totalrows - (height - 1);
    if (maxoffset >= totalrows)
        maxoffset = totalrows - 1;
    return maxoffset;
}

static unsigned
pi_total_rows(unsigned width)
{
    unsigned lineno, total = 0;

    for (lineno = 0; lineno < pi.inuseindx; ++lineno)
        total += pi_line_rows(&pi.array[lineno], width);
    return total;
}

/* store an inventory item or class header but don't display anything yet */
void
curs_add_invt(
    int linenum,      /* line index; 1..n rather than 0..n-1 */
    char accelerator, /* selector letter for items, 0 for class headers */
    attr_t attr,      /* curses attribute for headers, 0 for items */
    int clr,          /* NetHack color for headers, NO_COLOR for items */
    const glyph_info *glyphinfo, /* the item's; no glyph for headers */
    const char *str)  /* formatted inventory item, without invlet prefix,
                       * or class header text */
{
    unsigned idx, len;
    struct pi_line newelement, *aptr = pi.array;
    /* 'menu_objsyms' as in menus; two of its choices want symbols only when
       there are no headers; showing what's in use turns 'sortpack' off, but
       has headers of its own */
    boolean headers = (flags.sortpack
                       || (iflags.perminv_mode & InvInUse) != 0),
            show_sym = (iflags.use_menu_glyphs
                        && (!(iflags.menuobjsyms & 4) || !headers));

    if ((unsigned) linenum > pi.allocsize) {
        pi.allocsize += PERMINV_CHUNK;
        pi.array = (struct pi_line *) alloc(pi.allocsize * sizeof *aptr);
        for (idx = 0; idx < pi.allocsize; ++idx)
            pi.array[idx] = (idx < pi.inuseindx) ? aptr[idx] : zero_pi_line;
        if (aptr)
            free(aptr);
        aptr = pi.array;
    }

    newelement.invtxt = dupstr(str);
    newelement.c_attr = attr; /* note: caller has already converted 'attr'
                               * from tty-style attribute to curses one */
    newelement.color = clr;
    newelement.letter = accelerator;
    newelement.sym = 0;
    newelement.symcolor = NO_COLOR;
    if (accelerator && show_sym && glyphinfo->glyph != NO_GLYPH) {
        newelement.sym = glyphinfo->ttychar;
        newelement.symcolor = glyphinfo_color(glyphinfo);
    }
    aptr[pi.inuseindx++] = newelement;

    /* only item lines shift when the window is scrolled sideways, so a
       long letterless line (the inventory weight header, a class header)
       is cut at the window's edge rather than counted here */
    if (accelerator) {
        /* " c) " inventory letter, and perhaps the object's symbol, will be
           inserted before invtxt; invtxt's "a "/"an "/"the " prefix, if
           any, will be skipped */
        len = (unsigned) strlen(str) + pi_line_prefix(&newelement);
        if (len > pi.widest)
            len -= pi_article_skip(str);
        if (len > pi.widest)
            pi.widest = len;
    }
}

/* display the inventory menu-like data collected in pi.array[] */
static void
curs_show_invt(WINDOW *win)
{
    const char *str;
    char accelerator, tmpbuf[BUFSZ], colbuf[BUFSZ], *linestr;
    int attr, color;
    unsigned drow = 0, lineno, linecount, lineoff, stroffset, widest,
        left_col, maxoffset, right_col, totalrows, first_shown = 0,
        last_shown = 0, item_count = 0, xtra_line = 0, colind_len = 0;
    int x, y, width, height, available_width, footer_x,
        colind_y = -1, last_y = -1,
        border = curses_window_has_border(INV_WIN) ? 1 : 0,
        /* we actually care about the topmost of message, map, or status
           but either they all have borders or none do so just check map */
        otherborder = curses_window_has_border(MAP_WIN) ? 1 : 0;
    boolean wrap = iflags.wc2_wraptext;

    if (pi.inuseindx == 0)
        return;

    x = border; /* same for every line; 1 if border, 0 otherwise */

    curses_get_window_size(INV_WIN, &height, &width);
    if (width < 1)
        width = 1;
    widest = pi.widest;
    left_col = pi.coloffset + 1;
    right_col = left_col + (unsigned) width - 1;
    if (wrap)
        pi.coloffset = 0;
    totalrows = pi_total_rows((unsigned) width);
    maxoffset = pi_max_rowoffset(totalrows,
                                 height > 0 ? (unsigned) height : 1);
    if (pi.rowoffset > maxoffset)
        pi.rowoffset = maxoffset;

    /*
     * If there will be any blank lines left at the bottom, sometimes
     * insert one blank line at the top.  If the first line is an item
     * (via !sortpack) which will be obscured by the column indicator,
     * or there is only one line (such as "not carrying anything") if
     * that line would be at the very top aligned with the top border
     * of another window (windowborders=3,4) because that looks odd.
     * This only handles the single page case [because scrolling always
     * fills pages beyond the first rather than just continuing from
     * last line of preceding page, hence no blank line(s) at bottom].
     */
    if ((!wrap
         && ((pi.array[0].letter && pi.inuseindx < (unsigned) height
              && widest > (unsigned) width)
             || (pi.inuseindx == 1 && otherborder && !border)))
        || (wrap && pi.inuseindx == 1 && totalrows == 1
            && totalrows < (unsigned) height && otherborder && !border)) {
        wmove(win, 1, x);
        wprintw(win, "%.*s", width - 2 * border, "");
        xtra_line = 1;
    }

    /*
     * More columns than the persistent inventory window can fit so some
     * columns aren't shown.  Something like "[1-25 of 40}" or
     * "{16-40 of 40]" will overwrite the rightmost portion of the first
     * letterless line it fits beside (usually a short object class
     * header) so that it doesn't cover the inventory weight header or an
     * item; failing that, the top line.  The bottom line is left to the
     * row indicator when there is one.  Wrapped text has no columns to
     * scroll to.
     */
    if (!wrap && widest > (unsigned) width) {
        Sprintf(colbuf, "%c%u-%u of %u%c",
                (left_col > 1) ? '{' : '[',
                left_col, right_col, widest,
                (right_col < widest) ? '}' : ']');
        colind_len = (unsigned) strlen(colbuf);
        if (xtra_line)
            colind_y = border; /* the blank line inserted above */
        if (totalrows > (unsigned) height)
            last_y = height - (1 - border);
    }

    for (lineno = 0; lineno < pi.inuseindx; ++lineno) {
        str = pi.array[lineno].invtxt;
        accelerator = pi.array[lineno].letter;
        attr = pi.array[lineno].c_attr; /* already converted when stored */
        color = pi.array[lineno].color;
        if (color == NO_COLOR)
            color = NONE;

        linecount = pi_line_rows(&pi.array[lineno], (unsigned) width);
        if (accelerator)
            ++item_count;
        if (drow + linecount <= pi.rowoffset) {
            drow += linecount;
            continue;
        }

        if (drow < pi.rowoffset + (unsigned) height) {
            if (accelerator) {
                if (!first_shown)
                    first_shown = item_count;
                last_shown = item_count;
            }
        }

        for (lineoff = (pi.rowoffset > drow) ? pi.rowoffset - drow : 0;
             lineoff < linecount; ++lineoff) {
            /* Figure out where to draw the line */
            y = (int) (drow + lineoff + xtra_line - pi.rowoffset) + border;
            /* height already -2 for top+bottom border */
            if (y - border >= height) {
                /* 'y' has grown too big; there are too many lines to fit */
                break; /* skip, but still loop to update 'item_count' */
            }
            if (!accelerator && colind_len && colind_y < 0 && y != last_y
                && strlen(str) + 1 + colind_len <= (unsigned) width)
                colind_y = y;
            /* width is already -2 for left+right border */
            available_width = width;

            wmove(win, y, x);

            stroffset = 0;
            if (accelerator) { /* inventory item line */
                /*
                 * Despite being shown as a menu, nothing is selectable from
                 * the persistent inventory window so avoid the usual
                 * highlighting of inventory letters.
                 */
                if (!wrap || !lineoff) {
                    wprintw(win, " %c) ", accelerator);
                    if (pi.array[lineno].sym) {
                        curses_toggle_color_attr(win,
                                                 pi.array[lineno].symcolor,
                                                 NONE, ON);
                        waddch(win, pi.array[lineno].sym);
                        curses_toggle_color_attr(win,
                                                 pi.array[lineno].symcolor,
                                                 NONE, OFF);
                        waddch(win, ' ');
                    }
                } else {
                    wprintw(win, "%*s",
                            (int) pi_line_prefix(&pi.array[lineno]), "");
                }
                available_width -= (int) pi_line_prefix(&pi.array[lineno]);

                /*
                 * Narrow the entries to fit more of the interesting text,
                 * but defer the removal until after menu colors matching.
                 * Do so unconditionally rather than trying to figure whether
                 * it's needed.  When 'sortpack' is enabled we could also
                 * strip out "<class> of" from
                 * "<prefix><class> of <item><suffix>" but if that's to be
                 * done, the core ought to do it.
                 */
                /* skip "a "/"an "/"the " */
                stroffset = pi_article_skip(str);
                /* if scrolled right, invtxt for item lines gets shifted */
                if (!wrap)
                    stroffset += pi.coloffset;
            }
            if (available_width < 1)
                available_width = 1;

            if (stroffset < strlen(str)) {
                curses_menu_color_attr(win, color, attr, ON);
                if (wrap) {
                    linestr = curses_break_str(str + stroffset,
                                               available_width,
                                               (int) lineoff + 1);
                    wprintw(win, "%s", linestr);
                    free(linestr);
                } else {
                    wprintw(win, "%.*s", available_width, str + stroffset);
                }
                curses_menu_color_attr(win, color, attr, OFF);
            }

            wclrtoeol(win);
        }
        drow += linecount;
    } /* lineno loop */

    if (totalrows > (unsigned) height) {
        /*
         * More lines than will fit at one time so some lines aren't shown.
         * Overwrite the rightmost portion of last line with something
         * like "[1-24 of 30>" or "<7-30 of 30]" if we've already scrolled
         * forward.  Right justified so that the line might still show
         * something useful. It could be on a line of its own, in which
         * case we need to erase that first.
         */
        y = height - (1 - border);
        if ((unsigned) y == totalrows - pi.rowoffset) {
            wmove(win, y, x);
            wclrtoeol(win);
        }
        Sprintf(tmpbuf, "%c%u-%u of %u%c",
                (first_shown > 1) ? '<' : '[',
                first_shown, last_shown, item_count,
                (last_shown < item_count) ? '>' : ']');
        footer_x = width - (int) strlen(tmpbuf);
        if (footer_x < 0)
            footer_x = 0;
        mvwaddstr(win, y, x + footer_x, tmpbuf);
    }
    if (colind_len) /* column indicator, formatted above */
        mvwaddstr(win, (colind_y >= 0) ? colind_y : border,
                  x + (width - (int) colind_len), colbuf);
    return;
}
