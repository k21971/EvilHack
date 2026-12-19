/* $NHDT-Header: NetHack 5.0 priest.c 2026/06/20_22:26:43 NetHack-5.0:1.112 $ */
/* Copyright (c) Izchak Miller, Steve Linhart, 1989.              */
/* NetHack may be freely redistributed.  See license for details. */

#include "hack.h"
#include "mfndpos.h"

/* these match the categorizations shown by enlightenment */
#define ALGN_SINNED (-4) /* worse than strayed (-1..-3) */
#define ALGN_DEVOUT 14   /* better than fervent (9..13) */

staticfn boolean histemple_at(struct monst *, coordxy, coordxy);
staticfn boolean has_shrine(struct monst *);
staticfn int temple_repair_damage(struct monst *, struct damage *, int *);
staticfn boolean temple_damage_match(struct monst *, struct damage *);

/* Check if position (x,y) is at a temple boundary (for door damage tracking).
   Doors are on room boundaries, so we check adjacent squares for temple
   interior */
boolean
temple_at_boundary(coordxy x, coordxy y)
{
    int dx, dy;
    char *temples;

    for (dx = -1; dx <= 1; dx++) {
        for (dy = -1; dy <= 1; dy++) {
            if (dx == 0 && dy == 0)
                continue;
            if (!isok(x + dx, y + dy))
                continue;
            temples = in_rooms(x + dx, y + dy, TEMPLE);
            if (*temples && findpriest(*temples))
                return TRUE;
        }
    }
    return FALSE;
}

void
newepri(struct monst *mtmp)
{
    if (!mtmp->mextra)
        mtmp->mextra = newmextra();
    if (!EPRI(mtmp)) {
        EPRI(mtmp) = (struct epri *) alloc(sizeof(struct epri));
        (void) memset((genericptr_t) EPRI(mtmp), 0, sizeof(struct epri));
        EPRI(mtmp)->parentmid = mtmp->m_id;
    }
}

void
free_epri(struct monst *mtmp)
{
    if (mtmp->mextra && EPRI(mtmp)) {
        free((genericptr_t) EPRI(mtmp));
        EPRI(mtmp) = (struct epri *) 0;
    }
    mtmp->ispriest = 0;
}

/*
 * Move for priests and shopkeepers.  Called from shk_move() and pri_move().
 * Valid returns are  1: moved  0: didn't  -1: let m_move do it  -2: died.
 */
int
move_special(struct monst *mtmp, boolean in_his_shop, schar appr,
             boolean uondoor, boolean avoid,
             coordxy omx, coordxy omy, coordxy ggx, coordxy ggy)
{
    coordxy nx, ny, nix, niy;
    schar i;
    schar chcnt, cnt;
    struct mfndposdata mfp;
    long ninfo = 0;
    long allowflags;
#if 0 /* dead code; see below */
    struct obj *ib = (struct obj *) 0;
#endif

    if (omx == ggx && omy == ggy)
        return 0;
    if (mtmp->mconf) {
        avoid = FALSE;
        appr = 0;
    }

    nix = omx;
    niy = omy;
    allowflags = mon_allowflags(mtmp);
    cnt = mfndpos(mtmp, &mfp, allowflags);

    if (mtmp->isshk && avoid && uondoor) { /* perhaps we cannot avoid him */
        for (i = 0; i < cnt; i++)
            if (!(mfp.info[i] & NOTONL))
                goto pick_move;
        avoid = FALSE;
    }

#define GDIST(x, y) (dist2(x, y, ggx, ggy))
 pick_move:
    chcnt = 0;
    for (i = 0; i < cnt; i++) {
        nx = mfp.poss[i].x;
        ny = mfp.poss[i].y;
        if (IS_ROOM(levl[nx][ny].typ)
            || (mtmp->isshk && (!in_his_shop || ESHK(mtmp)->following))) {
            if (avoid && (mfp.info[i] & NOTONL) && !(mfp.info[i] & ALLOW_M))
                continue;
            if ((!appr && !rn2(++chcnt))
                || (appr && GDIST(nx, ny) < GDIST(nix, niy))
                || (mfp.info[i] & ALLOW_M)) {
                nix = nx;
                niy = ny;
                ninfo = mfp.info[i];
            }
        }
    }
#undef GDIST
    if (mtmp->ispriest && avoid && nix == omx && niy == omy
        && onlineu(omx, omy)) {
        /* might as well move closer as long it's going to stay
         * lined up */
        avoid = FALSE;
        goto pick_move;
    }

    if (nix != omx || niy != omy) {

        if (ninfo & ALLOW_ROCK) {
            m_break_boulder(mtmp, nix, niy);
            return 1;
        } else if (ninfo & ALLOW_M) {
            /* mtmp is deciding it would like to attack this turn.
             * Returns from m_move_aggress don't correspond to the same things
             * as this function should return, so we need to translate. */
            switch (m_move_aggress(mtmp, nix, niy)) {
            case 2:
                return -2; /* died making the attack */
            case 3:
                return 1; /* attacked and spent this move */
            }
        }

        if (MON_AT(nix, niy) || u_at(nix, niy))
            return 0;
        remove_monster(omx, omy);
        place_monster(mtmp, nix, niy);
        newsym(nix, niy);
        if (mtmp->isshk && !in_his_shop && inhishop(mtmp))
            check_special_room(FALSE);
#if 0 /* dead code; maybe someday someone will track down why... */
        if (ib) {
            if (cansee(mtmp->mx, mtmp->my))
                pline("%s picks up %s.", Monnam(mtmp),
                      distant_name(ib, doname));
            obj_extract_self(ib);
            (void) mpickobj(mtmp, ib);
        }
#endif
        return 1;
    }
    return 0;
}

char
temple_occupied(char *array)
{
    char *ptr;

    for (ptr = array; *ptr; ptr++)
        if (svr.rooms[*ptr - ROOMOFFSET].rtype == TEMPLE)
            return *ptr;
    return '\0';
}

staticfn boolean
histemple_at(struct monst *priest, coordxy x, coordxy y)
{
    return (boolean) (priest && priest->ispriest
                      && (EPRI(priest)->shroom == *in_rooms(x, y, TEMPLE))
                      && on_level(&(EPRI(priest)->shrlevel), &u.uz));
}

boolean
inhistemple(struct monst *priest)
{
    /* make sure we have a priest */
    if (!priest || !priest->ispriest)
        return FALSE;
    /* priest must be on right level and in right room */
    if (!histemple_at(priest, priest->mx, priest->my))
        return FALSE;
    /* temple room must still contain properly aligned altar */
    return has_shrine(priest);
}

/*
 * Temple damage repair functions - modeled on shop repair in shk.c
 */

/* 0: repair postponed, 1: silent repair, 2: normal repair, 3: untrap */
staticfn int
temple_repair_damage(
    struct monst *priest,
    struct damage *tmp_dam,
    int *once)
{
    coordxy x, y;
    uint8 litter[9];
    struct monst *mtmp;
    struct obj *otmp;
    struct trap *ttmp;
    int i, k, ix, iy, disposition = 1;
    boolean stop_picking = FALSE;

    if ((svm.moves - tmp_dam->when) < REPAIR_DELAY)
        return 0;
    if (priest->msleeping || !priest->mcanmove)
        return 0;
    x = tmp_dam->place.x;
    y = tmp_dam->place.y;
    if (!IS_ROOM(tmp_dam->typ)) {
        if ((u_at(x, y) && !Passes_walls)
            || (x == priest->mx && y == priest->my)
            || ((mtmp = m_at(x, y)) != 0 && !passes_walls(mtmp->data)))
            return 0;
    }
    ttmp = t_at(x, y);
    /* a trap waits while the hero stands on it or a monster is caught
       in it, as a shopkeeper's does (repairable_damage()) */
    if (ttmp) {
        if (u_at(x, y))
            return 0;
        if ((mtmp = m_at(x, y)) != 0 && mtmp->mtrapped)
            return 0;
    }

    if (once && *once) {
        if (canseemon(priest))
            pline("%s intones a prayer.", Monnam(priest));
        else if (!Deaf && mdistu(priest) <= (BOLT_LIM / 2) * (BOLT_LIM / 2))
            You_hear("someone chanting a prayer.");
        *once = 0;
    }

    if (ttmp) {
        /* just remove traps, don't convert to objects like shopkeepers;
           crafted traps carry their object as ammo, so destroy that
           along with the trap rather than tripping deltrap's guard */
        (void) deltrap_with_ammo(ttmp, DELTRAP_DESTROY_AMMO);
        del_engr_at(x, y);
        if (cansee(x, y))
            newsym(x, y);
        disposition = 3;
    }
    if (IS_ROOM(tmp_dam->typ)
        || (tmp_dam->typ == levl[x][y].typ
            && (!IS_DOOR(tmp_dam->typ) || levl[x][y].doormask > D_BROKEN)))
        return disposition;

    if (closed_door(x, y))
        stop_picking = picking_at(x, y);

    /* door or wall repair; restore original terrain type;
       rm.doormask and rm.wall_info are both overlaid on rm.flags
       so the new flags value needs to match the restored typ */
    levl[x][y].typ = tmp_dam->typ;
    if (IS_DOOR(tmp_dam->typ))
        levl[x][y].doormask = D_CLOSED;
    else /* not a door; set rm.wall_info or whatever old flags are relevant */
        levl[x][y].flags = tmp_dam->flags;

    (void) memset((genericptr_t) litter, 0, sizeof litter);
#define NEED_UPDATE 1
#define OPEN 2
#define INTEMPLE 4
#define horiz(i) ((i % 3) - 1)
#define vert(i) ((i / 3) - 1)
    k = 0;
    if (svl.level.objects[x][y] && !IS_ROOM(levl[x][y].typ)) {
        for (i = 0; i < 9; i++) {
            ix = x + horiz(i);
            iy = y + vert(i);
            if (i == 4 || !isok(ix, iy) || !ZAP_POS(levl[ix][iy].typ))
                continue;
            litter[i] = OPEN;
            if (*in_rooms(ix, iy, TEMPLE) == EPRI(priest)->shroom) {
                litter[i] |= INTEMPLE;
                ++k;
            }
        }
    }
    if (k > 0) {
        /* handle ball & chain */
        if (Punished && !u.uswallow
            && ((uchain->ox == x && uchain->oy == y)
                || (uball->where == OBJ_FLOOR
                    && uball->ox == x && uball->oy == y))) {
            unplacebc();
            placebc();
        }
        while ((otmp = svl.level.objects[x][y]) != 0) {
            if (otmp->otyp == BOULDER || otmp->otyp == ROCK) {
                obj_extract_self(otmp);
                obfree(otmp, (struct obj *) 0);
            } else {
                int trylimit = 50;

                do {
                    i = rn2(9);
                } while (--trylimit && !(litter[i] & INTEMPLE));
                if ((litter[i] & (OPEN | INTEMPLE)) != 0) {
                    ix = x + horiz(i);
                    iy = y + vert(i);
                } else {
                    ix = priest->mx;
                    iy = priest->my;
                }
                remove_object(otmp);
                place_object(otmp, ix, iy);
                litter[i] |= NEED_UPDATE;
            }
        }
    }

    del_engr_at(x, y);
    /* needed if hero has line-of-sight to the former gap from outside
       the temple but is farther than one step away; once the light
       inside the temple is blocked, this spot won't redraw showing
       its repaired wall */
    if (cansee(x, y)) {
        if (IS_WALL(tmp_dam->typ))
            levl[x][y].seenv = SVALL;
        newsym(x, y);
    }
    /* restored iron bars are see-through; only block vision when the
       restored terrain actually blocks */
    recalc_block_point(x, y);
    for (i = 0; i < 9; i++)
        if (litter[i] & NEED_UPDATE)
            newsym(x + horiz(i), y + vert(i));

    if (stop_picking)
        stop_occupation();

    if (disposition < 3)
        disposition = 2;
    return disposition;
#undef NEED_UPDATE
#undef OPEN
#undef INTEMPLE
#undef vert
#undef horiz
}

/* does a damage entry lie in this priest's temple? */
staticfn boolean
temple_damage_match(struct monst *priest, struct damage *dam)
{
    coordxy x = dam->place.x, y = dam->place.y;
    int dx, dy;

    if (*in_rooms(x, y, TEMPLE) == EPRI(priest)->shroom)
        return TRUE;
    /* temple doors sit on room boundaries where in_rooms() can come up
       empty (the reason temple_at_boundary() exists), so a recorded
       door entry is matched through the same adjacency scan, pinned to
       this priest's temple */
    if (IS_DOOR(dam->typ)) {
        for (dx = -1; dx <= 1; dx++)
            for (dy = -1; dy <= 1; dy++) {
                if ((dx == 0 && dy == 0) || !isok(x + dx, y + dy))
                    continue;
                if (*in_rooms(x + dx, y + dy, TEMPLE)
                    == EPRI(priest)->shroom)
                    return TRUE;
            }
    }
    return FALSE;
}

/* Process temple damage repairs when priest is in their temple */
void
temple_remove_damage(struct monst *priest, boolean croaked)
{
    struct damage *tmp_dam, *tmp2_dam;
    boolean did_repair = FALSE, saw_door = FALSE, saw_floor = FALSE,
            saw_bars = FALSE;
    int saw_walls = 0, saw_untrap = 0, feedback;
    schar temple_room;

    if (!priest || !priest->ispriest || !EPRI(priest))
        return;

    temple_room = EPRI(priest)->shroom;
    feedback = !croaked;
    tmp_dam = svl.level.damagelist;
    tmp2_dam = 0;

    while (tmp_dam) {
        coordxy x = tmp_dam->place.x, y = tmp_dam->place.y;
        int disposition = 0;
        unsigned old_doormask = 0;

        if (temple_damage_match(priest, tmp_dam)) {
            if (IS_DOOR(levl[x][y].typ))
                old_doormask = levl[x][y].doormask;

            if (croaked) {
                /* priest died, just discard the damage entry */
                disposition = 1;
            } else {
                disposition = temple_repair_damage(priest, tmp_dam, &feedback);
            }
        }

        if (!disposition) {
            tmp2_dam = tmp_dam;
            tmp_dam = tmp_dam->next;
            continue;
        }

        if (disposition > 1) {
            did_repair = TRUE;
            if (cansee(x, y)) {
                if (IS_WALL(levl[x][y].typ)) {
                    saw_walls++;
                } else if (IS_DOOR(levl[x][y].typ)
                           && !(old_doormask & (D_ISOPEN | D_CLOSED))) {
                    saw_door = TRUE;
                } else if (levl[x][y].typ == IRONBARS) {
                    saw_bars = TRUE;
                } else if (disposition == 3) {
                    saw_untrap++;
                } else {
                    saw_floor = TRUE;
                }
            }
        }

        tmp_dam = tmp_dam->next;
        if (!tmp2_dam) {
            free((genericptr_t) svl.level.damagelist);
            svl.level.damagelist = tmp_dam;
        } else {
            free((genericptr_t) tmp2_dam->next);
            tmp2_dam->next = tmp_dam;
        }
    }

    if (!did_repair || croaked)
        return;

    /* Generate repair messages */
    if (saw_walls) {
        pline("Suddenly, %s section%s of wall close%s up!",
              (saw_walls == 1) ? "a" : (saw_walls < 5) ? "some" : "several",
              (saw_walls == 1) ? "" : "s",
              (saw_walls == 1) ? "s" : "");
    }
    if (saw_door)
        pline("The temple door reappears!");
    if (saw_bars)
        pline("Suddenly, the iron bars rematerialize!");
    if (saw_floor)
        pline("The floor is repaired!");
    if (saw_untrap && !saw_walls && !saw_door && !saw_bars && !saw_floor) {
        if (canseemon(priest))
            pline("%s removes a trap.", Monnam(priest));
    }
    if (!saw_walls && !saw_door && !saw_bars && !saw_floor && !saw_untrap) {
        /* repairs happened but player didn't see them */
        if (*in_rooms(u.ux, u.uy, TEMPLE) == temple_room)
            You_feel("a sense of divine restoration.");
        else if (!Deaf && !rn2(10))
            Norep("The atmosphere seems calmer.");
    }
}

/* catch up on temple repairs for time spent off level; called via
   fix_shop_damage() since temple entries share the damage list */
void
fix_temple_damage(void)
{
    struct monst *priest;
    struct damage *damg, *nextdamg;

    /* if this level has no tracked damage, there's nothing to do */
    if (!svl.level.damagelist)
        return;

    for (priest = fmon; priest; priest = priest->nmon) {
        if (DEADMONSTER(priest) || !priest->ispriest || !EPRI(priest))
            continue;
        /* same gate pri_move() applies before repairing */
        if (!histemple_at(priest, priest->mx, priest->my))
            continue;
        for (damg = svl.level.damagelist; damg; damg = nextdamg) {
            nextdamg = damg->next;
            if (!temple_damage_match(priest, damg))
                continue;
            /* no 'once' feedback; repair silently while catching up */
            if (temple_repair_damage(priest, damg, (int *) 0))
                discard_damage_struct(damg);
        }
    }
}

/*
 * pri_move: return 1: moved  0: didn't  -1: let m_move do it  -2: died
 */
int
pri_move(struct monst *priest)
{
    coordxy ggx, ggy, omx, omy;
    schar temple;
    boolean avoid = TRUE;

    omx = priest->mx;
    omy = priest->my;

    if (!histemple_at(priest, omx, omy))
        return -1;

    /* repair temple damage when priest is in their temple */
    temple_remove_damage(priest, FALSE);

    temple = EPRI(priest)->shroom;

    ggx = EPRI(priest)->shrpos.x;
    ggy = EPRI(priest)->shrpos.y;

    ggx += rn1(3, -1); /* mill around the altar */
    ggy += rn1(3, -1);

    if (!priest->mpeaceful
        || (Conflict && !resist_conflict(priest))) {
        if (monnear(priest, u.ux, u.uy)) {
            if (Displaced)
                Your("displaced image doesn't fool %s!", mon_nam(priest));
            (void) mattacku(priest);
            return 0;
        } else if (strchr(u.urooms, temple)) {
            /* chase player if inside temple & can see him */
            if (priest->mcansee && m_canseeu(priest)) {
                ggx = u.ux;
                ggy = u.uy;
            }
            avoid = FALSE;
        }
    } else if (Invis)
        avoid = FALSE;

    return move_special(priest, FALSE, TRUE, FALSE, avoid, omx, omy, ggx, ggy);
}

/* exclusively for mktemple() */
void
priestini(
    d_level *lvl,
    struct mkroom *sroom,
    int sx, int sy,
    boolean sanctum) /* is it the seat of the high priest? */
{
    struct monst *priest;
    struct obj *otmp;
    int cnt;
    int px = 0, py = 0, i, si = rn2(N_DIRS);
    struct permonst *prim = &mons[sanctum ? PM_HIGH_PRIEST
                                          : PM_ALIGNED_PRIEST];

    for (i = 0; i < N_DIRS; i++) {
        px = sx + xdir[DIR_CLAMP(i+si)];
        py = sy + ydir[DIR_CLAMP(i+si)];
        if (pm_good_location(px, py, prim))
            break;
    }
    if (i == N_DIRS)
        px = sx, py = sy;

    if (MON_AT(px, py))
        (void) rloc(m_at(px, py), RLOC_NOMSG); /* insurance */

    priest = makemon(prim, px, py, MM_EPRI);
    if (priest) {
        EPRI(priest)->shroom = (schar) ((sroom - svr.rooms) + ROOMOFFSET);
        EPRI(priest)->shralign = Amask2align(levl[sx][sy].altarmask);
        EPRI(priest)->shrpos.x = sx;
        EPRI(priest)->shrpos.y = sy;
        assign_level(&(EPRI(priest)->shrlevel), lvl);
        mon_learns_traps(priest, ALL_TRAPS); /* traps are known */
        priest->mpeaceful = 1;
        priest->ispriest = 1;
        priest->isminion = 0;
        priest->msleeping = 0;
        set_malign(priest); /* mpeaceful may have changed */

        apply_race(priest, align_randrace(mon_aligntyp(priest)));
        /* makemon() filled the inventory before the race was known;
           rebuild it so the gear matches the race (giants get giant
           gear, drow get drow gear, and so on) */
        discard_minvent(priest, TRUE);
        setup_mon_inventory(priest);

        /* iff the priest is Drow, kill the light */
        if (racial_drow(priest)) {
            int x, y;

            for (x = sroom->lx - 1; x <= sroom->hx + 1; x++)
                for (y = sroom->ly - 1; y <= sroom->hy + 1; y++)
                    levl[x][y].lit = 0;
            sroom->rlit = 0;
        }

        /* now his/her goodies... */
        if (sanctum && EPRI(priest)->shralign == A_NONE
            && on_level(&sanctum_level, &u.uz) && !Role_if(PM_INFIDEL)) {
            (void) mongets(priest, AMULET_OF_YENDOR);
        }
        /* some insurance against 'purple rain' */
        if (on_level(&astral_level, &u.uz)) {
            (void) mongets(priest, RIN_SLOW_DIGESTION);
            m_dowear(priest, TRUE);
        }
        /* 2 to 4 spellbooks */
        for (cnt = rn1(3, 2); cnt > 0; --cnt) {
            (void) mpickobj(priest, mkobj(SPBOOK_no_NOVEL, FALSE));
        }
        /* robe [via makemon()] */
        if (rn2(2) && (otmp = which_armor(priest, W_ARMC)) != 0) {
            if (p_coaligned(priest))
                uncurse(otmp);
            else
                curse(otmp);
        }
    }
}

/* get a monster's alignment type without caller needing EPRI & EMIN */
aligntyp
mon_aligntyp(struct monst *mon)
{
    aligntyp algn = mon->ispriest ? EPRI(mon)->shralign
                                  : mon->isminion ? EMIN(mon)->min_align
                                                  : has_erac(mon)
                                                      ? ERAC(mon)->ralign
                                                      : mon->data->maligntyp;

    if (algn == A_NONE)
        return A_NONE; /* negative but differs from chaotic */
    return (algn > 0) ? A_LAWFUL : (algn < 0) ? A_CHAOTIC : A_NEUTRAL;
}

/*
 * Specially aligned monsters are named specially.
 *      - aligned priests with ispriest and high priests have shrines
 *              they retain ispriest and epri when polymorphed
 *      - aligned priests without ispriest are roamers
 *              they have isminion set and use emin rather than epri
 *      - minions do not have ispriest but have isminion and emin
 *      - caller needs to inhibit Hallucination if it wants to force
 *              the true name even when under that influence
 */
char *
priestname(
    struct monst *mon,
    int article,
    boolean reveal_high_priest,
    char *pname) /* caller-supplied output buffer */
{
    boolean do_hallu = Hallucination,
            aligned_priest = mon->data == &mons[PM_ALIGNED_PRIEST],
            high_priest = mon->data == &mons[PM_HIGH_PRIEST],
            /* the Astral Plane's high priests keep their race and
               deity to themselves until the hero stands next to one */
            reveal_all = (!high_priest || reveal_high_priest
                          || !Is_astralevel(&u.uz) || m_next2u(mon)
                          || program_state.gameover);
    char whatcode = '\0';
    const char *what = do_hallu ? rndmonnam(&whatcode) : mon_pmname(mon);

    if (!mon->ispriest && !mon->isminion) /* should never happen...  */
        return strcpy(pname, what);       /* caller must be confused */

    /* for high priest(ess), "high" (or "grand" for poohbah) will be inserted
       [this was done near the end but we want 'what' to be updated sooner];
       a temple priest polymorphed into some other form is named for that
       form: "the newt of <deity>" */
    if (aligned_priest || high_priest)
        what = do_hallu ? "poohbah" : mon->female ? "priestess" : "priest";
    else if (mon->ispriest)
        what = do_hallu ? "poohbah" : mon_pmname(mon);

    *pname = '\0';
    if (article != ARTICLE_NONE && (!do_hallu || !bogon_is_pname(whatcode))) {
        if (article == ARTICLE_YOUR || (article == ARTICLE_A && high_priest))
            article = ARTICLE_THE;
        if (article == ARTICLE_THE) {
            Strcpy(pname, "the ");
        } else if (!strcmp(what, "Angel")) {
            /* bypass just_an(); it would yield "" due to treating capital A
               as indicating a personal name */
            Strcpy(pname, "an ");
        } else {
            (void) just_an(pname, what);
        }
    }
    /* pname[] contains "" or {"a ","an ","the "} */
    if (mon->minvis) {
        /* avoid "a invisible priest" */
        if (!strcmp(pname, "a "))
            Strcpy(pname, "an ");
        Strcat(pname, "invisible ");
    }
    if (mon->isminion && EMIN(mon)->renegade) {
        /* avoid "an renegade Angel" */
        if (!strcmp(pname, "an ") && !mon->minvis)
            Strcpy(pname, "a ");
        Strcat(pname, "renegade ");
    }
    /* a racial priest is named by race, hallucinating or not */
    if (has_erac(mon) && reveal_all) {
        char racebuf[BUFSZ];

        (void) racial_adj(racebuf, mon);
        /* the race word leads the name unless "invisible " or
           "renegade " does: "an elven priestess", "a dwarven priest" */
        if (!strcmp(pname, "a ") || !strcmp(pname, "an "))
            (void) just_an(pname, racebuf);
        Strcat(pname, racebuf);
    }

    if (mon->ispriest || aligned_priest) {
        if (high_priest)
            Strcat(pname, do_hallu ? "grand " : "high ");
    } else {
        if (mon->mtame && !strcmpi(what, "Angel"))
            Strcat(pname, "guardian ");
    }

    Strcat(pname, what);
    /* same as distant_monnam(), more or less... */
    if (do_hallu || reveal_all) {
        Strcat(pname, " of ");
        Strcat(pname, halu_gname(mon_aligntyp(mon)));
    }
    return pname;
}

boolean
p_coaligned(struct monst *priest)
{
    return (boolean) (u.ualign.type == mon_aligntyp(priest));
}

staticfn boolean
has_shrine(struct monst *pri)
{
    struct rm *lev;
    struct epri *epri_p;

    if (!pri || !pri->ispriest)
        return FALSE;
    epri_p = EPRI(pri);
    lev = &levl[epri_p->shrpos.x][epri_p->shrpos.y];
    if (!IS_ALTAR(lev->typ) || !(lev->altarmask & AM_SHRINE))
        return FALSE;
    return (boolean) (epri_p->shralign
                      == (Amask2align(lev->altarmask & ~AM_SHRINE)));
}

struct monst *
findpriest(char roomno)
{
    struct monst *mtmp;

    for (mtmp = fmon; mtmp; mtmp = mtmp->nmon) {
        if (DEADMONSTER(mtmp))
            continue;
        if (mtmp->ispriest && (EPRI(mtmp)->shroom == roomno)
            && histemple_at(mtmp, mtmp->mx, mtmp->my))
            return mtmp;
    }
    return (struct monst *) 0;
}

DISABLE_WARNING_FORMAT_NONLITERAL

/* called from check_special_room() when the player enters the temple room */
void
intemple(int roomno)
{
    struct monst *priest, *mtmp;
    struct epri *epri_p;
    boolean shrined, sanctum, can_speak, call_guards = FALSE;
    long *this_time, *other_time;
    const char *msg1, *msg2;
    char buf[BUFSZ];

    /* don't do anything if hero is already in the room */
    if (temple_occupied(u.urooms0))
        return;

    if ((priest = findpriest((char) roomno)) != 0) {
        /* tended */
        record_achievement(ACH_TMPL);

        epri_p = EPRI(priest);
        shrined = has_shrine(priest);
        sanctum = (priest->data == &mons[PM_HIGH_PRIEST]
                   && (Is_sanctum(&u.uz) || In_endgame(&u.uz)));
        can_speak = !helpless(priest);
        if (can_speak && !Deaf && svm.moves >= epri_p->intone_time) {
            unsigned save_priest = priest->ispriest;

            /* don't reveal the altar's owner upon temple entry in
               the endgame; for the Sanctum, the next message names
               Moloch so suppress the "of Moloch" for him here too */
            if (sanctum && !Hallucination)
                priest->ispriest = 0;
            pline("%s intones:",
                  canseemon(priest) ? Monnam(priest) : "A nearby voice");
            priest->ispriest = save_priest;
            epri_p->intone_time = svm.moves + (long) d(10, 500); /* ~2505 */
            /* make sure that we don't suppress entry message when
               we've just given its "priest intones" introduction */
            epri_p->enter_time = 0L;
        }
        msg1 = msg2 = 0;
        if ((((sanctum && Is_sanctum(&u.uz)) || u.ualign.type == A_NONE)
             && !p_coaligned(priest))
            || (!Upolyd && Race_if(PM_DRAUGR)
                && mon_aligntyp(priest) >= A_NEUTRAL)) {
            /* either a non-Infidel in the Sanctum, or an Infidel in any
               non-Moloch temple, or a Draugr in a lawful or neutral
               temple; either way, the priest is not happy */
            if (priest->mpeaceful) {
                /* first time inside */
                if (!Upolyd && Race_if(PM_DRAUGR)
                    && !Role_if(PM_INFIDEL)
                    && mon_aligntyp(priest) >= A_NEUTRAL) {
                    msg1 = "Begone, foul abomination!";
                    msg2 = "You desecrate this holy Sanctum!";
                    call_guards = in_town(priest->mx, priest->my);
                } else if (u.ualign.type == A_NONE) {
                    msg1 = "Begone, Infidel!";
                    msg2 = "This place is barred for your cult!";
                    call_guards = in_town(priest->mx, priest->my);
                } else {
                    msg1 = "Heathen, you have entered Moloch's Sanctum!";
                    msg2 = "Begone!";
                }
                priest->mpeaceful = 0;
                newsym(priest->mx, priest->my); /* clear peaceful glyph */
                if (priest->wormno)
                    redraw_worm(priest);
                /* became angry voluntarily; no penalty for attacking him */
                set_malign(priest);
            } else {
                /* repeat visit, or attacked priest before entering */
                msg1 = "You desecrate this place by your presence!";
            }
        } else if (svm.moves >= epri_p->enter_time) {
            Sprintf(buf, "Pilgrim, you enter a %s place!",
                    !shrined ? "desecrated" : "sacred");
            msg1 = buf;
        }
        if (msg1 && can_speak && !Deaf) {
            SetVoice(priest, 0, 80, 0);
            verbalize1(msg1);
            if (msg2)
                verbalize1(msg2);
            epri_p->enter_time = svm.moves + (long) d(10, 100); /* ~505 */
        }
        /* for draugr, visiting the Minetown temple is a very bad idea */
        if (call_guards) {
            pline("%s calls for guards!", Monnam(priest));
            (void) angry_guards(FALSE);
        }
        if (!sanctum) {
            if (!shrined || !p_coaligned(priest)
                || u.ualign.record <= ALGN_SINNED) {
                msg1 = "have a%s forbidding feeling...";
                msg2 = (!shrined || !p_coaligned(priest)) ? "" : " strange";
                this_time = &epri_p->hostile_time;
                other_time = &epri_p->peaceful_time;
            } else {
                msg1 = "experience %s sense of peace.";
                msg2 = (u.ualign.record >= ALGN_DEVOUT) ? "a" : "an unusual";
                this_time = &epri_p->peaceful_time;
                other_time = &epri_p->hostile_time;
            }
            /* give message if we haven't seen it recently or
               if alignment update has caused it to switch from
               forbidding to sense-of-peace or vice versa */
            if (svm.moves >= *this_time || *other_time >= *this_time) {
                You(msg1, msg2);
                *this_time = svm.moves + (long) d(10, 20); /* ~55 */
                /* avoid being tricked by the RNG:  switch might have just
                   happened and previous random threshold could be larger */
                if (*this_time <= *other_time)
                    *other_time = *this_time - 1L;
            }
        }
        /* recognize the Valley of the Dead and Moloch's Sanctum
           once hero has encountered the temple priest on those levels */
        mapseen_temple(priest);
    } else {
        /* untended */

        switch (rn2(4)) {
        case 0:
            You("have an eerie feeling...");
            break;
        case 1:
            You_feel("like you are being watched.");
            break;
        case 2:
            pline("A shiver runs down your %s.", body_part(SPINE));
            break;
        default:
            break; /* no message; unfortunately there's no
                      EPRI(priest)->eerie_time available to
                      make sure we give one the first time */
        }
        if (!rn2(5)
            && (mtmp = makemon(&mons[PM_GHOST], u.ux, u.uy, MM_NOMSG))
                   != 0) {
            int ngen = svm.mvitals[PM_GHOST].born;
            if (canspotmon(mtmp)) {
                pline("A%s ghost appears next to you%c",
                      ngen < 5 ? "n enormous" : "",
                      ngen < 10 ? '!' : '.');
                scary_ghost(mtmp);
            } else {
                You("sense a presence close by!");
            }
        }
    }
}

/* from xNetHack: a suddenly appearing ghost scares the hero and freezes
   them with fright for a few turns; the caller has already checked that
   the hero notices the ghost and has given the message for its
   appearance */
void
scary_ghost(struct monst *ghost)
{
    /* a pet ghost driven to attack by conflict stays a pet */
    if (!ghost->mtame) {
        ghost->mpeaceful = 0;
        set_malign(ghost);
    }
    newsym(ghost->mx, ghost->my); /* update display */
    /* draugr do not fear the undead,
       or anything else for that matter */
    if (!maybe_polyd(is_undead(gy.youmonst.data), Race_if(PM_DRAUGR))) {
        if (gm.multi >= 0) {
            if (flags.verbose)
                You("are frightened to death, and unable to move.");
            nomul(-3);
            gm.multi_reason = "being terrified of a ghost";
            gn.nomovemsg = "You regain your composure.";
        }
    }
}

RESTORE_WARNING_FORMAT_NONLITERAL

/* reset the move counters used to limit temple entry feedback;
   leaving the level and then returning yields a fresh start */
void
forget_temple_entry(struct monst *priest)
{
    struct epri *epri_p = priest->ispriest ? EPRI(priest) : 0;

    if (!epri_p) {
        impossible("attempting to manipulate shrine data for non-priest?");
        return;
    }
    epri_p->intone_time = epri_p->enter_time = epri_p->peaceful_time =
        epri_p->hostile_time = 0L;
}

void
priest_talk(struct monst *priest)
{
    boolean coaligned = p_coaligned(priest);
    boolean strayed = (u.ualign.record < 0);
    unsigned *cheapskate = NULL;
    if (EPRI(priest)) cheapskate = &EPRI(priest)->cheapskate_count;

    /*
     * Note: we won't be called if hero is Deaf [since dochat() will
     * return before calling domonnoise()], so we don't need to check
     * for that before the various calls to verbalize() here.
     */

    /* KMH, conduct */
    if (!u.uconduct.gnostic++)
        livelog_printf(LL_CONDUCT,
                       "rejected atheism by consulting with %s",
                       mon_nam(priest));

    if (priest->mflee || (!priest->ispriest && coaligned && strayed)) {
        pline("%s doesn't want anything to do with you!", Monnam(priest));
        priest->mpeaceful = 0;
        newsym(priest->mx, priest->my); /* clear peaceful glyph */
        if (priest->wormno)
            redraw_worm(priest);
        return;
    }

    /* priests don't chat unless peaceful and in their own temple */
    if (!inhistemple(priest) || !priest->mpeaceful || helpless(priest)
        || (u.ualign.type == A_NONE && !coaligned)
        || (!Upolyd && Race_if(PM_DRAUGR)
            && mon_aligntyp(priest) >= A_NEUTRAL)) {
        static const char *const cranky_msg[3] = {
            "Thou wouldst have words, eh?  I'll give thee a word or two!",
            "Talk?  Here is what I have to say!",
            "Pilgrim, I would speak no longer with thee."
        };

        if (helpless(priest)) {
            pline("%s breaks out of %s reverie!", Monnam(priest),
                  mhis(priest));
            priest->mfrozen = priest->msleeping = 0;
            if (!priest->mstone || priest->mstone > 2)
                priest->mcanmove = 1;
        }
        priest->mpeaceful = 0;
        newsym(priest->mx, priest->my); /* clear peaceful glyph */
        if (priest->wormno)
            redraw_worm(priest);
        SetVoice(priest, 0, 80, 0);
        verbalize1(cranky_msg[rn2(3)]);
        return;
    }

    /* you desecrated the temple and now you want to chat? */
    if (priest->mpeaceful && *in_rooms(priest->mx, priest->my, TEMPLE)
        && !has_shrine(priest)) {
        SetVoice(priest, 0, 80, 0);
        verbalize(
              "Begone!  Thou desecratest this holy place with thy presence.");
        priest->mpeaceful = 0;
        newsym(priest->mx, priest->my); /* clear peaceful glyph */
        if (priest->wormno)
            redraw_worm(priest);
        return;
    }
    if (!money_cnt(gi.invent)) {
        if (Role_if(PM_INFIDEL) && u.uevent.uimbued_idol
            && priest->data == &mons[PM_HIGH_PRIEST] && Is_sanctum(&u.uz)) {
            /* give a hint about the correct high altar */
            aligntyp saved_align = u.ualignbase[A_ORIGINAL];
            uchar saved_godgend = svq.quest_status.godgend;

            /* a hack for displaying a different god's name in the
               message */
            u.ualignbase[A_ORIGINAL] = inf_align(3);
            /* "god"[3] == 0; "goddess"[3] != 0 */
            svq.quest_status.godgend = !!align_gtitle(inf_align(3))[3];
            qt_pager("moloch_altar_hint");
            if (svq.quest_status.killed_leader) {
                u.ualignbase[A_ORIGINAL] = inf_align(2);
                svq.quest_status.godgend = !!align_gtitle(inf_align(2))[3];
                qt_pager("moloch_altar_hint2");
            }
            u.ualignbase[A_ORIGINAL] = saved_align;
            svq.quest_status.godgend = saved_godgend;
        } else if (coaligned && !strayed) {
            long pmoney = money_cnt(priest->minvent);
            if (pmoney > 0L) {
                const char *bits;
                bits = (Hallucination) ? currency(pmoney)
                                       : (pmoney == 1L) ? "bit" : "bits";
                /* Note: two bits is actually 25 cents.  Hmm. */
                pline("%s gives you %s%s for an ale.", Monnam(priest),
                      (pmoney == 1L) ? "one " : "two ", bits);
                money2u(priest, pmoney > 1L ? 2 : 1);
            } else
                pline("%s preaches the virtues of poverty.", Monnam(priest));
            exercise(A_WIS, TRUE);
        } else
            pline("%s is not interested.", Monnam(priest));
        return;
    } else {
        /* there's now some randomization in how much you need to donate, but
           you are given suggested donation values that will guarantee
           clairvoyance and protection respectively; with more gold visible
           you need to donate more but get a greater effect; and if you
           cheapskate out to rerandomize the donation amounts they will be
           higher next time */
        long offer;
        int abuse_val = (int) u.ualign.abuse;
        boolean dominated = (abuse_val >= 50); /* gravely abused */
        long suggested = (u.ulevelpeak ? u.ulevelpeak : 1 ) *
            rn1(101, 150 + (cheapskate ? *cheapskate : 0) * 40);
        long quan;
        char buf[BUFSZ];

        /* alignment abuse increases priest service costs */
        if (abuse_val >= 30)
            suggested = (suggested * 2);     /* 2.0x */
        else if (abuse_val >= 15)
            suggested = (suggested * 7) / 4; /* 1.75x */
        else if (abuse_val >= 5)
            suggested = (suggested * 3) / 2; /* 1.5x */
        else if (abuse_val >= 1)
            suggested = (suggested * 5) / 4; /* 1.25x */

        quan = money_cnt(gi.invent) / (suggested * 3);
        if (quan < 1)
            quan = 1;

        Sprintf(buf, "How much will you offer (suggested: %ld or %ld)?",
                suggested * quan, suggested * quan * 2);

        if (flags.debug)
            pline("%s asks you for a contribution for the temple (base %ld).",
                  Monnam(priest), suggested);
        else
            pline("%s asks you for a contribution for the temple.",
                  Monnam(priest));
        if ((offer = bribe(priest, buf)) == 0) {
            SetVoice(priest, 0, 80, 0);
            verbalize("Thou shalt regret thine action!");
            if (coaligned) {
                adjalign(-1);
                record_abuse_event(-1, ABUSE_REFUSE_TITHE);
            }
            if (cheapskate) ++*cheapskate;
        } else if (offer >= (coaligned ? 25000L : 50000L)
                   && u.ualign.abuse != 0) {
            /* Atonement for alignment abuse - any priest can accept,
               but co-aligned priests charge less per tier */
            long atone_cost = coaligned ? 25000L : 50000L;
            int tiers_paid = (int) (offer / atone_cost);
            int tiers_reduced = 0;
            int original_abuse = (int) u.ualign.abuse;
            int atonement_val = original_abuse;

            while (tiers_paid > 0 && atonement_val > 0) {
                /* drop to the bottom of the next-lower tier */
                if (atonement_val >= 50)
                    atonement_val = 30; /* grave -> severe */
                else if (atonement_val >= 30)
                    atonement_val = 15; /* severe -> serious */
                else if (atonement_val >= 15)
                    atonement_val = 5;  /* serious -> moderate */
                else if (atonement_val >= 5)
                    atonement_val = 1;  /* moderate -> slight */
                else
                    atonement_val = 0;  /* slight -> none */
                tiers_paid--;
                tiers_reduced++;
            }
            if (tiers_reduced > 0) {
                int abuse_reduced = original_abuse - atonement_val;

                u.ualign.abuse = (unsigned) atonement_val;
                record_abuse_event(abuse_reduced, ABUSE_ATONEMENT);
                aasimar_check_abuse();
                SetVoice(priest, 0, 80, 0);
                if (coaligned) {
                    if (atonement_val == 0)
                        verbalize("Thy penance is accepted.  "
                                  "Thou art fully absolved of past "
                                  "transgressions.");
                    else
                        verbalize("Thy penance is accepted.  "
                                  "The burden of thy transgressions "
                                  "is lightened.");
                } else {
                    if (atonement_val == 0)
                        verbalize("Even one not of my faith may "
                                  "find redemption.  Thy penance "
                                  "is accepted.");
                    else
                        verbalize("Thy gold speaks of sincere "
                                  "contrition.  I shall intercede "
                                  "on thy behalf.");
                }
            }
        } else if (offer < suggested * quan) {
            if (money_cnt(gi.invent) > (offer * 2L)) {
                SetVoice(priest, 0, 80, 0);
                verbalize("Cheapskate.");
                if (cheapskate) ++*cheapskate;
            } else {
                SetVoice(priest, 0, 80, 0);
                verbalize("I thank thee for thy contribution.");
                /* give player some token */
                exercise(A_WIS, TRUE);
            }
        } else if (offer < suggested * quan * 2) {
            SetVoice(priest, 0, 80, 0);
            verbalize("Thou art indeed a pious individual.");
            if (money_cnt(gi.invent) < (offer * 2L)) {
                if (coaligned && u.ualign.record <= ALGN_SINNED)
                    adjalign(1);
            }
            verbalize("I bestow upon thee a blessing.");
            incr_itimeout(&HClairvoyant, rn1(500 * offer / suggested,
                                             500 * offer / suggested));
        } else if (offer < suggested * quan * 3 && dominated) {
            /* gravely abused - take gold but refuse protection */
            SetVoice(priest, 0, 80, 0);
            verbalize("Thy transgressions are too grave.  "
                      "No protection can I offer thee.");
        } else if (offer < suggested * quan * 3) {
            int orig_ublessed = u.ublessed;

            /* u.ublessed is only active when Protection is enabled via
               something other than worn gear (theft by gremlin clears the
               intrinsic but not its former magnitude, making it
               recoverable) */
            if (!(HProtection & INTRINSIC)) {
                HProtection |= FROMOUTSIDE;
                orig_ublessed = -1; /* force "rewarded" message */
            }

            for (; offer >= (2 * suggested); offer -= (2 * suggested)) {
                if (!u.ublessed)
                    u.ublessed = rn1(3, 2);
                else if (u.ublessed < 20 &&
                         (u.ublessed < 9 || !rn2(u.ublessed)))
                    u.ublessed++;
            }
            SetVoice(priest, 0, 80, 0);
            if (u.ublessed > orig_ublessed) {
                verbalize("Thou hast been rewarded for thy devotion.");
            } else {
                verbalize("Thy selfless generosity is deeply appreciated.");
            }
        } else {
            SetVoice(priest, 0, 80, 0);
            verbalize("Thy selfless generosity is deeply appreciated.");
            /* money_cnt check is preserved for futureproofing but probably
               can't fail in the current code */
            if (money_cnt(gi.invent) < (offer * 2L) && coaligned) {
                if (strayed && (svm.moves - u.ucleansed) > 5000L) {
                    u.ualign.record = 0; /* cleanse thee */
                    u.ucleansed = svm.moves;
                } else {
                    adjalign(2);
                }
            }
        }
    }
}

/* mmflags carries MM_MALE / MM_FEMALE from a level file */
struct monst *
mk_roamer(struct permonst *ptr, aligntyp alignment, coordxy x, coordxy y,
          boolean peaceful, mmflags_nht mmflags)
{
    struct monst *roamer;
    boolean coaligned = (u.ualign.type == alignment);

#if 0 /* this was due to permonst's pxlth field which is now gone */
    if (ptr != &mons[PM_ALIGNED_PRIEST] && ptr != &mons[PM_ANGEL])
        return (struct monst *) 0;
#endif

    if (MON_AT(x, y))
        (void) rloc(m_at(x, y), RLOC_NOMSG); /* insurance */

    if (!(roamer = makemon(ptr, x, y,
                           MM_ADJACENTOK | MM_EMIN | MM_NOMSG | mmflags)))
        return (struct monst *) 0;

    EMIN(roamer)->min_align = alignment;
    EMIN(roamer)->renegade = (coaligned && !peaceful);
    roamer->ispriest = 0;
    roamer->isminion = 1;
    mon_learns_traps(roamer, ALL_TRAPS); /* traps are known */
    roamer->mpeaceful = peaceful;
    roamer->msleeping = 0;
    set_malign(roamer); /* peaceful may have changed */

    if (ptr == &mons[PM_ALIGNED_PRIEST] || ptr == &mons[PM_HIGH_PRIEST]) {
        apply_race(roamer, align_randrace(mon_aligntyp(roamer)));
        /* makemon() filled the inventory before the race was known;
           reset it in case the roamer changed from or to a giant */
        discard_minvent(roamer, TRUE);
        setup_mon_inventory(roamer);
    }

    /* MORE TO COME */
    return roamer;
}

void
reset_hostility(struct monst *roamer)
{
    if (!roamer->isminion)
        return;
    if (roamer->data != &mons[PM_ALIGNED_PRIEST]
        && roamer->data != &mons[PM_ANGEL])
        return;

    if (EMIN(roamer)->min_align != u.ualign.type) {
        roamer->mpeaceful = roamer->mtame = 0;
        set_malign(roamer);
    }
    newsym(roamer->mx, roamer->my);
}

boolean
in_your_sanctuary(
    struct monst *mon, /* if non-null, <mx,my> overrides <x,y> */
    coordxy x, coordxy y)
{
    char roomno;
    struct monst *priest;

    if (mon) {
        if (is_minion(mon->data) || is_rider(mon->data))
            return FALSE;
        x = mon->mx, y = mon->my;
    }
    if (u.ualign.record <= ALGN_SINNED) /* sinned or worse */
        return FALSE;
    if ((roomno = temple_occupied(u.urooms)) == 0
        || roomno != *in_rooms(x, y, TEMPLE))
        return FALSE;
    if ((priest = findpriest(roomno)) == 0)
        return FALSE;
    return (boolean) (has_shrine(priest) && p_coaligned(priest)
                      && priest->mpeaceful);
}

/* when attacking "priest" in his temple */
void
ghod_hitsu(struct monst *priest)
{
    struct mkroom *troom;
    struct monst *oldbuzzer;
    coordxy x, y, ax, ay;
    int roomno = (int) temple_occupied(u.urooms);

    if (!roomno || !has_shrine(priest))
        return;

    ax = x = EPRI(priest)->shrpos.x;
    ay = y = EPRI(priest)->shrpos.y;
    troom = &svr.rooms[roomno - ROOMOFFSET];

    if (u_at(x, y) || !linedup(u.ux, u.uy, x, y, 1)) {
        if (IS_DOOR(levl[u.ux][u.uy].typ)) {
            if (u.ux == troom->lx - 1) {
                x = troom->hx;
                y = u.uy;
            } else if (u.ux == troom->hx + 1) {
                x = troom->lx;
                y = u.uy;
            } else if (u.uy == troom->ly - 1) {
                x = u.ux;
                y = troom->hy;
            } else if (u.uy == troom->hy + 1) {
                x = u.ux;
                y = troom->ly;
            }
        } else {
            switch (rn2(4)) {
            case 0:
                x = u.ux;
                y = troom->ly;
                break;
            case 1:
                x = u.ux;
                y = troom->hy;
                break;
            case 2:
                x = troom->lx;
                y = u.uy;
                break;
            default:
                x = troom->hx;
                y = u.uy;
                break;
            }
        }
        if (!linedup(u.ux, u.uy, x, y, 1))
            return;
    }

    switch (rn2(3)) {
    case 0:
        pline("%s roars in anger:  \"Thou shalt suffer!\"",
              a_gname_at(ax, ay));
        break;
    case 1:
        pline("%s voice booms:  \"How darest thou harm my servant!\"",
              s_suffix(a_gname_at(ax, ay)));
        break;
    default:
        pline("%s roars:  \"Thou dost profane my shrine!\"",
              a_gname_at(ax, ay));
        break;
    }

    /* bolt of lightning cast by unspecified monster; leave current_wand
       alone: the bolt might destroy the wand the hero is zapping, and
       maybe_destroy_item() clears current_wand when that happens so the
       zap code knows the wand is gone */
    oldbuzzer = gb.buzzer;
    gb.buzzer = 0;
    buzz(BZ_M_SPELL(BZ_OFS_AD(AD_ELEC)), 6, x, y, sgn(gt.tbx), sgn(gt.tby));
    gb.buzzer = oldbuzzer;
    exercise(A_WIS, FALSE);
}

void
angry_priest(void)
{
    struct monst *priest;
    struct rm *lev;

    if ((priest = findpriest(temple_occupied(u.urooms))) != 0) {
        struct epri *eprip = EPRI(priest);

        wakeup(priest, FALSE);
        setmangry(priest, FALSE);
        /*
         * If the altar has been destroyed or converted, let the
         * priest run loose.
         * (When it's just a conversion and there happens to be
         * a fresh corpse nearby, the priest ought to have an
         * opportunity to try converting it back; maybe someday...)
         */
        lev = &levl[eprip->shrpos.x][eprip->shrpos.y];
        if (!IS_ALTAR(lev->typ)
            || ((aligntyp) Amask2align(lev->altarmask & AM_MASK)
                != eprip->shralign)) {
            if (!EMIN(priest))
                newemin(priest);
            priest->ispriest = 0; /* now a roaming minion */
            priest->isminion = 1;
            assert(has_emin(priest));
            EMIN(priest)->min_align = eprip->shralign;
            EMIN(priest)->renegade = FALSE;
            /* discard priest's memory of his former shrine;
               if we ever implement the re-conversion mentioned
               above, this will need to be removed */
            free_epri(priest);
        }
    }
}

/*
 * When saving bones, find priests that aren't on their shrine level,
 * and remove them.  This avoids big problems when restoring bones.
 * [Perhaps we should convert them into roamers instead?]
 */
void
clearpriests(void)
{
    struct monst *mtmp;

    for (mtmp = fmon; mtmp; mtmp = mtmp->nmon) {
        if (DEADMONSTER(mtmp))
            continue;
        if (mtmp->ispriest && !on_level(&(EPRI(mtmp)->shrlevel), &u.uz))
            mongone(mtmp);
    }
}

/* munge priest-specific structure when restoring -dlc */
void
restpriest(struct monst *mtmp, boolean ghostly)
{
    if (u.uz.dlevel) {
        if (ghostly)
            assign_level(&(EPRI(mtmp)->shrlevel), &u.uz);
    }
}

#undef ALGN_SINNED
#undef ALGN_DEVOUT

/*priest.c*/
