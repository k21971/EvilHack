/* $NHDT-Header: NetHack 5.0 restore.c 2026/09/26_15:47:20 NetHack-5.0:1.274 $ */
/* Copyright (c) Stichting Mathematisch Centrum, Amsterdam, 1985. */
/*-Copyright (c) Michael Allison, 2009. */
/* NetHack may be freely redistributed.  See license for details. */

#include "hack.h"
#include "tcap.h" /* for TERMLIB and ASCIIGRAPH */
#ifdef UNIX
#include <sys/stat.h> /* chmod() */
#endif

#if defined(MICRO)
extern int dotcnt; /* shared with save */
extern int dotrow; /* shared with save */
#endif

staticfn void find_lev_obj(void);
staticfn void restlevchn(NHFILE *);
staticfn void restdamage(NHFILE *);
staticfn void restobj(NHFILE *, struct obj *);
staticfn struct obj *restobjchn(NHFILE *, boolean);
staticfn void restmon(NHFILE *, struct monst *);
staticfn struct monst *restmonchn(NHFILE *);
staticfn struct fruit *loadfruitchn(NHFILE *);
staticfn void freefruitchn(struct fruit *);
staticfn void restmontemplate(NHFILE *, int);
staticfn void rest_levl(NHFILE *);
staticfn void rest_stairs(NHFILE *);
#ifndef SFCTOOL
staticfn void check_montype(struct monst *);
staticfn void ghostfruit(struct obj *);
staticfn boolean restgamestate(NHFILE *);
staticfn void restlevelstate(void);
staticfn void restmonsteeds(struct monst *, boolean);
staticfn void cannot_restore(const char *);
staticfn void give_up_save(const char *);
staticfn void lost_level(int);
staticfn int restlevelfile(xint8);
staticfn int rest_doorindex(void);
staticfn void rest_bubbles(NHFILE *);
staticfn void restore_gamelog(NHFILE *);
staticfn void reset_oattached_mids(boolean);

/* these ones are declared non-static in extern.h if SFCTOOL is defined */
staticfn boolean restgamestate(NHFILE *);
staticfn void rest_bubbles(NHFILE *);
staticfn void restore_gamelog(NHFILE *);
staticfn void restore_msghistory(NHFILE *);
staticfn void restore_hup_lines(NHFILE *);
#endif

/*
 * Save a mapping of IDs from ghost levels to the current level.  This
 * map is used by the timer routines when restoring ghost levels.
 */
#define N_PER_BUCKET 64
struct bucket {
    struct bucket *next;
    struct {
        unsigned gid; /* ghost ID */
        unsigned nid; /* new ID */
    } map[N_PER_BUCKET];
};

#ifndef SFCTOOL
staticfn void clear_id_mapping(void);
staticfn void add_id_mapping(unsigned, unsigned);

static NHFILE *save_nhfp = (NHFILE *) 0; /* while dorecover() is reading */
#endif /* SFCTOOL */

#ifdef AMII_GRAPHICS
void amii_setpens(int); /* use colors from save file */
extern int amii_numcolors;
#endif

#include "display.h"

#define Is_IceBox(o) ((o)->otyp == ICE_BOX ? TRUE : FALSE)

#ifndef SFCTOOL
/* Recalculate svl.level.objects[x][y], since this info was not saved. */

staticfn void
find_lev_obj(void)
{
    struct obj *fobjtmp = (struct obj *) 0;
    struct obj *otmp;
    int x, y;

    for (x = 0; x < COLNO; x++)
        for (y = 0; y < ROWNO; y++)
            svl.level.objects[x][y] = (struct obj *) 0;

    /*
     * Reverse the entire fobj chain, which is necessary so that we can
     * place the objects in the proper order.  Make all obj in chain
     * OBJ_FREE so place_object will work correctly.
     */
    while ((otmp = fobj) != 0) {
        fobj = otmp->nobj;
        otmp->nobj = fobjtmp;
        otmp->where = OBJ_FREE;
        fobjtmp = otmp;
    }
    /* fobj should now be empty */

    /* Set svl.level.objects (as well as reversing the chain back again) */
    while ((otmp = fobjtmp) != 0) {
        fobjtmp = otmp->nobj;
        place_object(otmp, otmp->ox, otmp->oy);

        /* fixup(s) performed when restoring the level that the hero
           is on, rather than just an arbitrary one */
        if (u.uz.dlevel) { /* 0 during full restore until current level */
            /* handle uchain and uball when they're on the floor */
            if (otmp->owornmask & (W_BALL | W_CHAIN))
                setworn(otmp, otmp->owornmask);
        }
    }
}

/* Things that were marked "in_use" when the game was saved (ex. via the
 * infamous "HUP" cheat) get used up here.
 */
void
inven_inuse(boolean quietly)
{
    struct obj *otmp, *otmp2;

    otmp = gi.invent;
    while (otmp) {
        otmp2 = otmp->nobj;
        if (otmp->in_use) {
            if (!quietly)
                pline("Finishing off %s...", xname(otmp));
            useup(otmp);
            /* using it up can take more than that one object off
               the list; start over from the head (useup() clears
               in_use on what it leaves, so this ends) */
            otmp = gi.invent;
            continue;
        }
        otmp = otmp2;
    }
}

#endif /* SFCTOOL */

staticfn void
restlevchn(NHFILE *nhfp)
{
    int cnt = 0;
    s_level *tmplev, *x;

    svs.sp_levchn = (s_level *) 0;
    Sfi_int(nhfp, &cnt, "levchn-lev_count");
    /* at most one special level per level */
    if (cnt < 0 || cnt > MAXLINFO)
        panic("restlevchn: bad level count (%d) vs max %d", cnt,
              MAXLINFO);
    for (; cnt > 0; cnt--) {
        tmplev = (s_level *) alloc(sizeof(s_level));
        Sfi_s_level(nhfp, tmplev, "levchn-s_level");

        if (!svs.sp_levchn)
            svs.sp_levchn = tmplev;
        else {
            for (x = svs.sp_levchn; x->next; x = x->next)
                ;
            x->next = tmplev;
        }
        tmplev->next = (s_level *) 0;
    }
}

staticfn void
restdamage(NHFILE *nhfp)
{
    unsigned int dmgcount = 0;
    int counter;
    struct damage *tmp_dam;
#ifndef SFCTOOL
    boolean ghostly = (nhfp->ftype == NHF_BONESFILE);
#endif

    Sfi_unsigned(nhfp, &dmgcount, "damage-damage_count");
    /* add_damage() keeps one entry per map square */
    if (dmgcount > (unsigned) (COLNO * ROWNO))
        panic("restdamage: bad damage count (%u)", dmgcount);
    counter = (int) dmgcount;

    if (!counter)
        return;
    do {
        tmp_dam = (struct damage *) alloc(sizeof *tmp_dam);

        Sfi_damage(nhfp, tmp_dam, "damage");
        if (tmp_dam->place.x < 0 || tmp_dam->place.x >= COLNO
            || tmp_dam->place.y < 0 || tmp_dam->place.y >= ROWNO)
            panic("restdamage: bad position <%d,%d>",
                  (int) tmp_dam->place.x, (int) tmp_dam->place.y);
#ifndef SFCTOOL
        if (ghostly)
            tmp_dam->when += (svm.moves - svo.omoves);

        tmp_dam->next = svl.level.damagelist;
        svl.level.damagelist = tmp_dam;
#endif /* !SFCTOOL */
    } while (--counter > 0);
}

/* restore one object */
staticfn void
restobj(NHFILE *nhfp, struct obj *otmp)
{
    int buflen = 0;
    unsigned omid = 0;

    Sfi_obj(nhfp, otmp, "obj");
    otmp->lua_ref_cnt = 0;
    /* next object pointers are invalid; otmp->cobj needs to be left
       as is--being non-null is key to restoring container contents */
    otmp->nobj = otmp->nexthere = (struct obj *) 0;
    /* the type indexes objects[] nearly everywhere */
    if (otmp->otyp < 0 || otmp->otyp >= NUM_OBJECTS)
        panic("restobj: bad object type (%d)", (int) otmp->otyp);
#ifndef SFCTOOL
    /* it needn't be the one of the type: in an older save, what somebody
       has loaded a trap with is still a tool, see set_trap() */
    if (otmp->oclass <= RANDOM_CLASS || otmp->oclass >= MAXOCLASSES) {
        impossible("restobj: bad class %d of object type %d",
                   (int) otmp->oclass, (int) otmp->otyp);
        otmp->oclass = objects[otmp->otyp].oc_class;
    }
    /* for other types corpsenm is something else, or not used */
    if ((otmp->otyp == CORPSE || otmp->otyp == STATUE
         || otmp->otyp == FIGURINE || otmp->otyp == EGG
         || otmp->otyp == TIN)
        && otmp->corpsenm != NON_PM && !ismnum(otmp->corpsenm)) {
        impossible("restobj: bad corpsenm %d", otmp->corpsenm);
        otmp->corpsenm = (otmp->otyp == EGG || otmp->otyp == TIN)
                         ? NON_PM : PM_GRID_BUG;
    }
#endif
    /* non-null oextra needs to be reconstructed */
    if (otmp->oextra) {
        otmp->oextra = newoextra();

        /* oname - object's name */
        Sfi_int(nhfp, &buflen, "obj-oname_length");
        if (buflen > BUFSZ)
            panic("restobj: bad oname length (%d)", buflen);
        if (buflen > 0) { /* includes terminating '\0' */
            new_oname(otmp, buflen);
            Sfi_char(nhfp, ONAME(otmp), "obj-oname", buflen);
            if (ONAME(otmp)[buflen - 1] != '\0')
                panic("restobj: object name without an end");
        }

        /* omonst - corpse or statue might retain full monster details */
        Sfi_int(nhfp, &buflen, "obj-omonst_length");
        if (buflen > 0) {
            newomonst(otmp);
            /* this is actually a monst struct, so we
               can just defer to restmon() here */
            restmon(nhfp, OMONST(otmp));
#ifndef SFCTOOL
            check_montype(OMONST(otmp));
#endif
        }

        /* omailcmd - feedback mechanism for scroll of mail */
        Sfi_int(nhfp, &buflen, "obj-omailcmd_length");
        if (buflen > BUFSZ)
            panic("restobj: bad omailcmd length (%d)", buflen);
        if (buflen > 0) {
            char *omailcmd = (char *) alloc(buflen);

            Sfi_char(nhfp, omailcmd, "obj-omailcmd", buflen);
            if (omailcmd[buflen - 1] != '\0')
                panic("restobj: mail command without an end");
            new_omailcmd(otmp, omailcmd);
            free((genericptr_t) omailcmd);
        }

        /* omid - monster id number, connecting corpse to ghost */
        newomid(otmp); /* superfluous; we're already allocated otmp->oextra */
        Sfi_unsigned(nhfp, &omid, "obj-omid");
        OMID(otmp) = omid;
    }
}

staticfn struct obj *
restobjchn(NHFILE *nhfp, boolean frozen)
{
    struct obj *otmp, *otmp2 = 0;
    struct obj *first = (struct obj *) 0;
    int buflen = 0;
#ifndef SFCTOOL
    boolean ghostly = (nhfp->ftype == NHF_BONESFILE);
#endif

    while (1) {
        Sfi_int(nhfp, &buflen, "obj-obj_length");
        if (buflen == -1)
            break;

        otmp = newobj();
        assert(otmp != 0);
        restobj(nhfp, otmp);
        if (!first)
            first = otmp;
        else
            otmp2->nobj = otmp;

#ifndef SFCTOOL
        if (ghostly) {
            unsigned nid = next_ident();

            add_id_mapping(otmp->o_id, nid);
            otmp->o_id = nid;
        }
        if (ghostly && otmp->otyp == SLIME_MOLD)
            ghostfruit(otmp);
        /* Ghost levels get object age shifted from old player's clock
         * to new player's clock.  Assumption: new player arrived
         * immediately after old player died.
         */
        if (ghostly && !frozen && !age_is_relative(otmp))
            otmp->age = svm.moves - svo.omoves + otmp->age;
#endif /* !SFCTOOL */

        /* get contents of a container or statue */
        if (Has_contents(otmp)) {
            struct obj *otmp3;

            otmp->cobj = restobjchn(nhfp, Is_IceBox(otmp));
            /* restore container back pointers */
            for (otmp3 = otmp->cobj; otmp3; otmp3 = otmp3->nobj)
                otmp3->ocontainer = otmp;
        }

#ifndef SFCTOOL
        if (otmp->bypass)
            otmp->bypass = 0;
        if (!ghostly) {
            /* fix the pointers */
            if (otmp->o_id == svc.context.victual.o_id)
                svc.context.victual.piece = otmp;
            if (otmp->o_id == svc.context.tin.o_id)
                svc.context.tin.tin = otmp;
            if (otmp->o_id == svc.context.spbook.o_id)
                svc.context.spbook.book = otmp;
        }
#endif /* !SFADUSTER */
        otmp2 = otmp;
    }
    if (first && otmp2->nobj) {
        impossible("Restobjchn: error reading objchn.");
        otmp2->nobj = 0;
    }
#ifdef SFCTOOL
    nhUse(frozen);
#endif
    return first;
}

/* restore one monster */
staticfn void
restmon(NHFILE *nhfp, struct monst *mtmp)
{
    int buflen = 0, mc = 0;

    Sfi_monst(nhfp, mtmp, "monst");

    /* next monster pointer is invalid */
    mtmp->nmon = (struct monst *) 0;
    /* non-null mextra needs to be reconstructed */
    if (mtmp->mextra) {
        mtmp->mextra = newmextra();

        /* mgivenname - monster's name */
        Sfi_int(nhfp, &buflen, "monst-mgivenname_length");
        if (buflen > BUFSZ)
            panic("restmon: bad name length (%d)", buflen);
        if (buflen > 0) { /* includes terminating '\0' */
            new_mgivenname(mtmp, buflen);
            Sfi_char(nhfp, MGIVENNAME(mtmp), "monst-mgivenname", (int) buflen);
            if (MGIVENNAME(mtmp)[buflen - 1] != '\0')
                panic("restmon: monster name without an end");
        }
        /* egd - vault guard */
        Sfi_int(nhfp, &buflen, "monst-egd_length");
        if (buflen > 0) {
            newegd(mtmp);
            Sfi_egd(nhfp, EGD(mtmp), "monst-egd");
        }
        /* epri - temple priest */
        Sfi_int(nhfp, &buflen, "monst-epri_length");
        if (buflen > 0) {
            newepri(mtmp);
            Sfi_epri(nhfp, EPRI(mtmp), "monst-epri");
        }
        /* eshk - shopkeeper */
        Sfi_int(nhfp, &buflen, "monst-eshk_length");
        if (buflen > 0) {
            neweshk(mtmp);
            Sfi_eshk(nhfp, ESHK(mtmp), "monst-eshk");
            ESHK(mtmp)->shknam[PL_NSIZ - 1] = '\0';
            ESHK(mtmp)->customer[PL_NSIZ - 1] = '\0';
        }
        /* emin - minion */
        Sfi_int(nhfp, &buflen, "monst-emin_length");
        if (buflen > 0) {
            newemin(mtmp);
            Sfi_emin(nhfp, EMIN(mtmp), "monst-emin");
        }
        /* edog - pet */
        Sfi_int(nhfp, &buflen, "monst-edog_length");
        if (buflen > 0) {
            newedog(mtmp);
            Sfi_edog(nhfp, EDOG(mtmp), "monst-edog");
            /* save or bones held a relative time */
            relative_time_to_moves(&EDOG(mtmp)->droptime);
            relative_time_to_moves(&EDOG(mtmp)->hungrytime);
            /* sanity check to prevent rn2(0) */
           if (EDOG(mtmp)->apport <= 0) {
               EDOG(mtmp)->apport = 1;
           }
        }
        /* erid - monster steed */
        Sfi_int(nhfp, &buflen, "monst-erid_length");
        if (buflen > 0) {
            newerid(mtmp);
            Sfi_erid(nhfp, ERID(mtmp), "monst-erid");
        }
        /* ebones */
        Sfi_int(nhfp, &buflen, "monst-ebones_length");
        if (buflen > 0) {
            newebones(mtmp);
            Sfi_ebones(nhfp, EBONES(mtmp), "monst-ebones");
        }
        /* erac - racial characteristics */
        Sfi_int(nhfp, &buflen, "monst-erac_length");
        if (buflen > 0) {
            newerac(mtmp);
            Sfi_erac(nhfp, ERAC(mtmp), "monst-erac");
        }
        /* emsp - monster spell knowledge */
        Sfi_int(nhfp, &buflen, "monst-emsp_length");
        if (buflen > 0) {
            newemsp(mtmp);
            Sfi_emsp(nhfp, EMSP(mtmp), "monst-emsp");
        }
        /* mcorpsenm - obj->corpsenm for mimic posing as corpse or
           statue (inline int rather than pointer to something) */
        Sfi_int(nhfp, &mc, "monst-mcorpsenm");
        MCORPSENM(mtmp) = mc;
    } /* mextra */
}

#ifndef SFCTOOL
/* a monster's type, a shapeshifter's base form and the race of a player
   monster came from the file; check them before they index mons[] */
staticfn void
check_montype(struct monst *mtmp)
{
    if (!ismnum(mtmp->mnum)) {
        impossible("restore: bad mnum=%d", (int) mtmp->mnum);
        mtmp->mnum = PM_GRID_BUG;
    }
    if (mtmp->cham != NON_PM && !ismnum(mtmp->cham)) {
        impossible("restore: bad cham=%d", (int) mtmp->cham);
        mtmp->cham = NON_PM;
    }
    if (has_erac(mtmp) && ERAC(mtmp)->rmnum != NON_PM
        && !ismnum(ERAC(mtmp)->rmnum)) {
        impossible("restore: bad rmnum=%d", (int) ERAC(mtmp)->rmnum);
        ERAC(mtmp)->rmnum = mtmp->mnum;
    }
}
#endif /* !SFCTOOL */

staticfn struct monst *
restmonchn(NHFILE *nhfp)
{
    struct monst *mtmp, *mtmp2 = 0;
    struct monst *first = (struct monst *) 0;
    int buflen = 0;
#ifndef SFCTOOL
    boolean ghostly = (nhfp->ftype == NHF_BONESFILE);
#endif

    while (1) {
        Sfi_int(nhfp, &buflen, "monst-monst_length");
        if (buflen == -1)
            break;

        mtmp = newmonst();
        assert(mtmp != 0);
        restmon(nhfp, mtmp);
        if (!first)
            first = mtmp;
        else
            mtmp2->nmon = mtmp;

#ifndef SFCTOOL
        if (ghostly) {
            unsigned nid = next_ident();

            add_id_mapping(mtmp->m_id, nid);
            mtmp->m_id = nid;
        }
        check_montype(mtmp);
        mtmp->data = &mons[mtmp->mnum];
        if (ghostly) {
            int mndx = (mtmp->cham == NON_PM) ? monsndx(mtmp->data)
                                              : mtmp->cham;
            if (propagate(mndx, TRUE, ghostly) == 0) {
                /* cookie to trigger purge in getbones() */
                mtmp->mhpmax = DEFUNCT_MONSTER;
            }
        }
#endif /* !SFCTOOL */

        if (mtmp->minvent) {
            struct obj *obj;
            mtmp->minvent = restobjchn(nhfp, FALSE);
#ifndef SFCTOOL
            /* restore monster back pointer */
            for (obj = mtmp->minvent; obj; obj = obj->nobj)
                obj->ocarry = mtmp;
#else
            nhUse(obj);
#endif
        }

#ifndef SFCTOOL
        if (mtmp->mw) {
            struct obj *obj;

            for (obj = mtmp->minvent; obj; obj = obj->nobj)
                if (obj->owornmask & W_WEP)
                    break;
            if (obj)
                mtmp->mw = obj;
            else {
                MON_NOWEP(mtmp);
                impossible("bad monster weapon restore");
            }
        }
        if (mtmp->mw2) {
            struct obj *obj;

            for (obj = mtmp->minvent; obj; obj = obj->nobj)
                if (obj->owornmask & W_SWAPWEP)
                    break;
            if (obj)
                mtmp->mw2 = obj;
            else {
                MON_NOWEP2(mtmp);
                impossible("bad monster secondary weapon restore");
            }
        }

        if (mtmp->isshk)
            restshk(mtmp, ghostly);
        if (mtmp->ispriest)
            restpriest(mtmp, ghostly);
        if (mtmp->isgd) {
            /* fixup for new bit MON_PARKED added post 5.0.0 */
            if (!mtmp->mx && (mtmp->mstate & MON_PARKED) == 0L
                && (mtmp->mstate & MON_MIGRATING) == 0L) {
                mtmp->mstate &= ~TERRAIN_FALLOUT_MASK;
                mtmp->mstate |= MON_PARKED;
            }
        }

        if (!ghostly) {
            if (mtmp->m_id == svc.context.polearm.m_id)
                svc.context.polearm.hitmon = mtmp;
        }
#endif /* !SFCTOOL */
        mtmp2 = mtmp;
    }
#ifndef SFCTOOL
    if (first && mtmp2->nmon) {
        impossible("Restmonchn: error reading monchn.");
        mtmp2->nmon = 0;
    }
#endif
    return first;
}

/* restore one mons[] template written by savemontemplate(): the shambling
   horror's per-game roll (shambler_init()) and the Oracle's and Charon's
   speed raise (setmangry()) - bring RNGesus' most abominable creation back
   to life. This intentionally overwrites the static mons[] slot;
   monst_globals_init() copied the defaults in early_init(), before any
   restore, and nothing reloads them afterwards. The field list mirrors
   savemontemplate() */
staticfn void
restmontemplate(NHFILE *nhfp, int pm)
{
    struct permonst *ptr = &mons[pm];
    int idx, i;

    Sfi_int(nhfp, &idx, "montemplate-idx");
    if (idx != pm)
        panic("restmontemplate: expected %d, read %d", pm, idx);
    Sfi_char(nhfp, &ptr->mlet, "montemplate-mlet", 1);
    Sfi_schar(nhfp, &ptr->mlevel, "montemplate-mlevel");
    Sfi_schar(nhfp, &ptr->mmove, "montemplate-mmove");
    Sfi_schar(nhfp, &ptr->ac, "montemplate-ac");
    Sfi_schar(nhfp, &ptr->mr, "montemplate-mr");
    Sfi_schar(nhfp, &ptr->maligntyp, "montemplate-maligntyp");
    Sfi_ushort(nhfp, &ptr->geno, "montemplate-geno");
    for (i = 0; i < NATTK; i++) {
        Sfi_uchar(nhfp, &ptr->mattk[i].aatyp, "montemplate-mattk_aatyp");
        Sfi_uchar(nhfp, &ptr->mattk[i].adtyp, "montemplate-mattk_adtyp");
        Sfi_uchar(nhfp, &ptr->mattk[i].damn, "montemplate-mattk_damn");
        Sfi_uchar(nhfp, &ptr->mattk[i].damd, "montemplate-mattk_damd");
    }
    Sfi_unsigned(nhfp, &ptr->cwt, "montemplate-cwt");
    Sfi_ushort(nhfp, &ptr->cnutrit, "montemplate-cnutrit");
    Sfi_uchar(nhfp, &ptr->msound, "montemplate-msound");
    Sfi_uchar(nhfp, &ptr->msize, "montemplate-msize");
    Sfi_ulong(nhfp, &ptr->mresists, "montemplate-mresists");
    Sfi_uchar(nhfp, &ptr->mconveys, "montemplate-mconveys");
    Sfi_ulong(nhfp, &ptr->mflags1, "montemplate-mflags1");
    Sfi_ulong(nhfp, &ptr->mflags2, "montemplate-mflags2");
    Sfi_ushort(nhfp, &ptr->mflags3, "montemplate-mflags3");
    Sfi_ushort(nhfp, &ptr->mflags4, "montemplate-mflags4");
    Sfi_ulong(nhfp, &ptr->mhflags, "montemplate-mhflags");
    Sfi_uchar(nhfp, &ptr->difficulty, "montemplate-difficulty");
    Sfi_uchar(nhfp, &ptr->mcolor, "montemplate-mcolor");
}

staticfn struct fruit *
loadfruitchn(NHFILE *nhfp)
{
    struct fruit *flist, *fnext;

    flist = 0;
    for (;;) {
        fnext = newfruit();
        Sfi_fruit(nhfp, fnext, "fruit");
        fnext->fname[sizeof fnext->fname - 1] = '\0';
        if (fnext->fid != 0) {
            fnext->nextf = flist;
            flist = fnext;
        } else
            break;
    }
    dealloc_fruit(fnext);
    return flist;
}

staticfn void
freefruitchn(struct fruit *flist)
{
    struct fruit *fnext;

    while (flist) {
        fnext = flist->nextf;
        dealloc_fruit(flist);
        flist = fnext;
    }
}

#ifndef SFCTOOL
staticfn void
ghostfruit(struct obj *otmp)
{
    struct fruit *oldf;

    for (oldf = go.oldfruit; oldf; oldf = oldf->nextf)
        if (oldf->fid == otmp->spe)
            break;

    if (!oldf)
        impossible("no old fruit?");
    else
        otmp->spe = fruitadd(oldf->fname, (struct fruit *) 0);
}
#endif /* !SFCTOOL */

#ifdef SYSCF
#define SYSOPT_CHECK_SAVE_UID sysopt.check_save_uid
#else
#define SYSOPT_CHECK_SAVE_UID TRUE
#endif

#ifndef SFCTOOL
staticfn
#endif
boolean
restgamestate(NHFILE *nhfp)
{
    int i;
    struct flag newgameflags;
    struct context_info newgamecontext; /* all 0, but has some pointers */
    struct obj *bc_obj;
    char timebuf[NHDATELEN + 1];
    unsigned long uid = 0;
#ifndef SFCTOOL
    boolean defer_perm_invent, restoring_special;
    struct obj *otmp;
    struct you newgameu; /* the hero before the restore, if it fails */
#endif

    Sfi_ulong(nhfp, &uid, "gamestate-uid");
    Sfi_char(nhfp, &svn.nhuuid[0], "nhuuid", sizeof svn.nhuuid);
    Sfi_long(nhfp, &svm.moves, "gamestate-moves");
#ifndef SFCTOOL
    if (SYSOPT_CHECK_SAVE_UID
        && uid != (unsigned long) getuid()) { /* strange ... */
        if (!gc.converted_savefile_loaded)
            /* for wizard mode, issue a reminder; for others, treat it
             * as an attempt to cheat and refuse to restore this file */
            pline("Saved game was not yours.");
        if (wizard || gc.converted_savefile_loaded) {
            if (gc.converted_savefile_loaded)
                gc.converted_savefile_loaded = FALSE;
        } else {
            /* the new game that follows gets its own turn and game id */
            svm.moves = 0L;
            svn.nhuuid[0] = '\0';
            return FALSE;
        }
    }
#endif  /* SFCTOOL */
    newgamecontext = svc.context; /* copy statically init'd context */
    Sfi_context_info(nhfp, &svc.context, "gamestate-context");
    /* a checkpoint or panic save made while monsters were moving has this
       set, but it is the hero who moves first in a restored game */
    svc.context.mon_moving = FALSE;
    relative_time_to_moves(&svc.context.seer_turn);
    relative_time_to_moves(&svc.context.digging.lastdigtime);
    svc.context.warntype.species = (ismnum(svc.context.warntype.speciesidx))
                                  ? &mons[svc.context.warntype.speciesidx]
                                  : (struct permonst *) 0;
    /* context.victual.piece, .tin.tin, .spellbook.book, and .polearm.hitmon
       are pointers which get set to Null during save and will be recovered
       via corresponding o_id or m_id while objs or mons are being restored */

    /* we want to be able to revert to command line/environment/config
       file option values instead of keeping old save file option values
       if partial restore fails and we resort to starting a new game */
    newgameflags = flags;
    Sfi_flag(nhfp, &flags, "gamestate-flags");

#ifndef SFCTOOL
    /* avoid keeping permanent inventory window up to date during restore
       (setworn() calls update_inventory); attempting to include the cost
       of unpaid items before shopkeeper's bill is available is a no-no;
       named fruit names aren't accessible yet either
       [3.6.2: moved perm_invent from flags to iflags to keep it out of
       save files; retaining the override here is simpler than trying
       to figure out where it really belongs now] */
    defer_perm_invent = iflags.perm_invent;
    iflags.perm_invent = FALSE;
    /* wizard and discover are actually flags.debug and flags.explore;
       player might be overriding the save file values for them;
       in the discover case, we don't want to set that for a normal
       game until after the save file has been removed */
    iflags.deferred_X = (newgameflags.explore && !discover);
    restoring_special = (wizard || discover);
    if (newgameflags.debug) {
        /* authorized by startup code; wizard mode exists and is allowed */
        wizard = TRUE, discover = iflags.deferred_X = FALSE;
    } else if (restoring_special) {
        /* specified by save file; check authorization now. */
        set_playmode();
    }
#ifdef AMII_GRAPHICS
    amii_setpens(amii_numcolors); /* use colors from save file */
#endif
    /* like flags, keep the hero as startup left it (the config file's
       u.uroleplay, otherwise next to nothing) so that a failed restore
       hands that, not the save's hero, to newgame() */
    newgameu = u;
#endif /* !SFCTOOL */
    Sfi_long(nhfp, &svw.wreserve, "wreserve");
    Sfi_int32(nhfp, &svw.wtreserved, "wtreserved");
    Sfi_you(nhfp, &u, "gamestate-you");
#ifndef SFCTOOL
    if (u.ux < 0 || u.ux >= COLNO || u.uy < 0 || u.uy >= ROWNO
        || !ismnum(u.umonnum) || !ismnum(u.umonster)
        || (u.mcham != NON_PM && !ismnum(u.mcham)))
        panic("restgamestate: bad hero at <%d,%d>, form %d, %d, %d",
              (int) u.ux, (int) u.uy, (int) u.umonnum, (int) u.umonster,
              (int) u.mcham);
#endif
    gy.youmonst.cham = u.mcham;

#ifndef SFCTOOL
    if (restoring_special && iflags.explore_error_flag) {
        /* savefile has wizard or explore mode, but player is no longer
           authorized to access either; can't downgrade mode any further, so
           fail restoration. */
        u.uhp = 0;
    }
#endif

    Sfi_char(nhfp, timebuf, "gamestate-ubirthday", NHDATELEN);
    timebuf[NHDATELEN] = '\0';
    ubirthday = time_from_yyyymmddhhmmss(timebuf);
    Sfi_long(nhfp, &urealtime.realtime, "gamestate-realtime");
    Sfi_char(nhfp, timebuf, "gamestate-start_timing", NHDATELEN);
    timebuf[NHDATELEN] = '\0';
#ifndef SFCTOOL
    urealtime.start_timing = time_from_yyyymmddhhmmss(timebuf);

    /* current time is the time to use for next urealtime.realtime update */
    urealtime.start_timing = getnow();

#ifdef CLIPPING
    cliparound(u.ux, u.uy);
#endif
    if (u.uhp <= 0 && (!Upolyd || u.mh <= 0)) {
        u.ux = u.uy = 0; /* affects pline() [hence You()] */
        You("were not healthy enough to survive restoration.");
        /* revert to the pre-restore hero, turn and game id too:
           newgame()'s role_init() would read the save's u.uevent (a
           crowned Infidel's or a fallen aasimar's race), u_init_misc()
           keeps u.uroleplay (the config file's roleplay options),
           newgame() makes the first level and the starting pet before
           the turn becomes 1, and get_nhuuid() keeps an id already set */
        u = newgameu;
        svm.moves = 0L;
        svn.nhuuid[0] = '\0';
        /* wiz1_level.dlevel is used by mklev.c to see if lots of stuff is
         * uninitialized, so we only have to set it and not the other stuff.
         */
        wiz1_level.dlevel = 0;
        u.uz.dnum = 0;
        u.uz.dlevel = 1;
        /* revert to pre-restore option settings */
        iflags.deferred_X = FALSE;
        iflags.perm_invent = defer_perm_invent;
        flags = newgameflags;
        svc.context = newgamecontext;
        gy.youmonst = cg.zeromonst;
        return FALSE;
    }
    /* only now that the restore is going ahead: role_init() edits the
       role's quest monsters in mons[] (the Infidel's enemies too, and
       the Cleric's light spell in objects[]), which would outlast a
       failed restore into the new game; run after Sfi_you(), it also
       sees a crowned Infidel's or a fallen aasimar's u.uevent bit;
       a large race's set_uasmon() resizes the role's mons[] entry for
       the same reason */
    role_init(); /* Reset the initial role, race, gender, and alignment */
    set_uasmon();
    /* in case hangup save occurred in midst of level change */
    assign_level(&u.uz0, &u.uz);
#endif /* !SFCTOOL */

    /* this stuff comes after potential aborted restore attempts */
    restore_killers(nhfp);
    restore_timers(nhfp, RANGE_GLOBAL, 0L);
    restore_light_sources(nhfp);

    gi.invent = restobjchn(nhfp, FALSE);

    /* the shared magic chest contents */
    gm.mchest = restobjchn(nhfp, FALSE);

    /* restore dangling (not on floor or in inventory) ball and/or chain */
    bc_obj = restobjchn(nhfp, FALSE);
#ifndef SFCTOOL
    while (bc_obj) {
        struct obj *nobj = bc_obj->nobj;

        bc_obj->nobj = (struct obj *) 0;
        if (bc_obj->owornmask)
            setworn(bc_obj, bc_obj->owornmask);
        bc_obj = nobj;
    }
#endif
    gm.migrating_objs = restobjchn(nhfp, FALSE);
    gm.migrating_mons = restmonchn(nhfp);

    for (i = 0; i < NUMMONS; ++i) {
        Sfi_mvitals(nhfp, &svm.mvitals[i], "gamestate-mvitals");
    }

#ifndef SFCTOOL
    /* a mounted monster migrates together with its steed, so the pair
       can be reattached within the migrating chain */
    restmonsteeds(gm.migrating_mons, FALSE);

    /*
     * There are some things after this that can have unintended display
     * side-effects too early in the game.
     * Disable see_monsters() here, re-enable it at the top of moveloop()
     */
    gd.defer_see_monsters = TRUE;

    /* this comes after inventory has been loaded */
    for (otmp = gi.invent; otmp; otmp = otmp->nobj)
        if (otmp->owornmask)
            setworn(otmp, otmp->owornmask);

    /* reset weapon so that player will get a reminder about "bashing"
       during next fight when bare-handed or wielding an unconventional
       item; for pick-axe, we aren't able to distinguish between having
       applied or wielded it, so be conservative and assume the former;
       `uwep' was seated by setworn() in the loop above, and clearing it
       for setuwep() to reinit would grant its properties a second time
       (counting the antimagic and reflection conducts again) */
    set_unweapon(uwep);
    if (!uwep || uwep->otyp == PICK_AXE || uwep->otyp == GRAPPLING_HOOK)
        gu.unweapon = TRUE;

    /* the 'u' struct read back above carries the SAVING process's
       u.ustuck and u.usteed pointers, which are meaningless here and
       must never be dereferenced. set_unweapon() just made the last
       legitimate use of one: it reads u.usteed's non-null-ness as a
       "hero is mounted" flag, which is why they are not cleared any
       earlier than this. Clearing them here rather than in dorecover()
       keeps aasimar_check_abuse() below out of reach of a wild pointer,
       since it can call check_wings(), and the first thing check_wings()
       reads is Flying, which dereferences u.usteed. Both are re-linked
       from their _mid fields when getlev() reads the hero's level back
       at the end of dorecover() */
    u.ustuck = (struct monst *) 0;
    u.usteed = (struct monst *) 0;
#endif /* !SFCTOOL */

    restore_dungeon(nhfp);
#ifndef SFCTOOL
    if (u.uz.dnum < 0 || u.uz.dnum >= svn.n_dgns || u.uz.dlevel < 1
        || u.uz.dlevel > dunlevs_in_dungeon(&u.uz))
        panic("restgamestate: hero on level %d of dungeon %d",
              (int) u.uz.dlevel, (int) u.uz.dnum);
#endif
    restlevchn(nhfp);
    /* hero_seq isn't saved and restored because it can be recalculated */
    gh.hero_seq = svm.moves << 3; /* normally handled in moveloop() */
    Sfi_q_score(nhfp, &svq.quest_status, "gamestate-quest_status");

    for (i = 0; i < (MAXSPELL + 1); ++i) {
        Sfi_spell(nhfp, &svs.spl_book[i], "gamestate-spl_book");
        if (svs.spl_book[i].sp_id < 0 || svs.spl_book[i].sp_id >= NUM_OBJECTS)
            panic("restgamestate: bad spell (%d)",
                  (int) svs.spl_book[i].sp_id);
    }
    restore_artifacts(nhfp);
    restore_oracles(nhfp);
    Sfi_char(nhfp, svp.pl_character,
             "gamestate-pl_character", sizeof svp.pl_character);
    svp.pl_character[sizeof svp.pl_character - 1] = '\0';
    /* Previous versions had a bug that clobbered pl_character on restore.
       Fill it in if it was clobbered. */
    if (svp.pl_character[0] == '\0') {
        if ((Upolyd ? u.mfemale : flags.female) && gu.urole.name.f)
            Strcpy(svp.pl_character, gu.urole.name.f);
        else
            Strcpy(svp.pl_character, gu.urole.name.m);
    }
    Sfi_char(nhfp, svp.pl_fruit, "gamestate-pl_fruit", sizeof svp.pl_fruit);
    svp.pl_fruit[sizeof svp.pl_fruit - 1] = '\0';
    freefruitchn(gf.ffruit); /* clean up fruit(s) made by initoptions() */
    gf.ffruit = loadfruitchn(nhfp);
    /* same slots, same order as savegamestate() */
    restmontemplate(nhfp, PM_SHAMBLING_HORROR);
    restmontemplate(nhfp, PM_ORACLE);
    restmontemplate(nhfp, PM_CHARON);

    restnames(nhfp);
    restore_msghistory(nhfp);
    restore_hup_lines(nhfp);
    restore_gamelog(nhfp);
    restore_luadata(nhfp);
#ifndef SFCTOOL
    /* must come after all mons & objs are restored */
    relink_timers(FALSE);
    relink_light_sources(FALSE);
    adj_erinys(u.ualign.abuse);
    /* re-apply aasimar abuse penalties after role_init resets urace */
    aasimar_check_abuse();
#ifdef WHEREIS_FILE
    touch_whereis();
#endif
    /* inventory display is now viable */
    iflags.perm_invent = defer_perm_invent;
#else
    nhUse(bc_obj);
    nhUse(newgamecontext);
    nhUse(newgameflags);
#endif /* !SFCTOOL */
    return TRUE;
}

#ifndef SFCTOOL
/* update game state pointers to those valid for the current level (so we
   don't dereference a wild u.ustuck when saving game state, for instance) */
staticfn void
restlevelstate(void)
{
    /*
     * Note: restoring steed and engulfer/holder/holdee is now handled
     * in getlev() and there's nothing left for restlevelstate() to do.
     */
    return;
}

/* there is no room for the level files, or one is missing, or the save file
   is damaged: stop, and leave the file as it is; it hasn't been touched yet.
   Doesn't return, but not every port has told the compiler that error()
   doesn't */
staticfn void
cannot_restore(const char *why)
{
    program_state.something_worth_saving = 0;
    clearlocks();
#ifdef UNIX
    /* main() has made it unreadable for the time of the restore */
    (void) chmod(fqname(gs.SAVEF, SAVEPREFIX, 0), FCMASK);
#endif
    error("Cannot restore your game: %s\nThe save file is still there.", why);
}

/* the game in the save file can't be played any more. Somebody may still be
   able to mend that, but nobody has to wait for it: if the player says so,
   put the file aside and stop. There is no way on to a new hero from here,
   half of the old game is in memory. Returns if the file is to stay */
staticfn void
give_up_save(const char *query)
{
    char bakname[FQN_MAX_FILENAME + (int) sizeof BAKFILE_SUFFIX];
    boolean can_ask = iflags.window_inited;

#if defined(HANGUPHANDLING)
    if (program_state.done_hup)
        can_ask = FALSE;
#endif
#ifndef NO_SIGNAL
    /* no "Really quit?", there is no game to quit yet */
    (void) signal(SIGINT, SIG_IGN);
#endif
    if (can_ask && y_n(query) == 'y') {
        if (save_nhfp)
            close_nhfile(save_nhfp);
        save_nhfp = (NHFILE *) 0;
        if (set_savefile_aside(bakname, sizeof bakname)) {
            program_state.something_worth_saving = 0;
            clearlocks();
            error("Your old game is kept as %s\nStart again for a new hero.",
                  nh_basename(bakname, TRUE));
        }
    }
}

/* a game was recovered without the file of one of its levels: the next save,
   or going back there, would be the end of the hero. Returns in wizard mode
   only */
staticfn void
lost_level(int lev)
{
    char buf[BUFSZ];

    if (wizard) {
        pline("Level %d is missing from it.", lev);
        return;
    }
    Sprintf(buf, "Level %d is missing from your saved game.  Give it up?",
            lev);
    give_up_save(buf);
    Sprintf(buf, "Level %d is missing from it.", lev);
    cannot_restore(buf);
}

/* a save file that is cut off at the very start, or called by panic() without
   one: if it is what dorecover() has read that the game can't cope with, it
   will be the same at every start. Don't leave it at that, and don't return,
   except to a panic for other reasons or in wizard mode, where a core file is
   worth more */
void
damaged_save(NHFILE *nhfp)
{
    if (nhfp)
        save_nhfp = nhfp;
    else if (!save_nhfp || wizard)
        return;
    give_up_save("Your saved game is damaged.  Give it up?");
    cannot_restore("it is damaged.");
}

/* after getlev(), put current level into a level/lock file;
   essential when splitting a save file into individual level files */
/*ARGSUSED*/
staticfn int
restlevelfile(xint8 ltmp)
{
    char whynot[BUFSZ];
    NHFILE *nhfp = (NHFILE *) 0;

    nhfp = create_levelfile(ltmp, whynot);
    if (!nhfp) {
        cannot_restore(whynot);
        return 0; /*NOTREACHED*/
    }
    bufon(nhfp->fd);
    nhfp->mode = WRITING | FREEING;
    savelev(nhfp, ltmp);
    if (!commit_nhfile(nhfp)) {
        Sprintf(whynot, "Cannot write the file of level %d: %.80s.",
                (int) ltmp, why_not_written());
        cannot_restore(whynot);
        return 0; /*NOTREACHED*/
    }
    return 2;
}

/*
 * restore_saved_game() prior to this left us at this position in
 * the savefile for dorecover():
 *
 *     format indicator                (1 byte)
 *     n = count of critical size list (1 byte)
 *     n bytes of critical sizes       (n bytes)
 *     version info
 * --> plnametmp = player name size (int, 2 bytes)
 *     player name (PL_NSIZ_PLUS)
 *     current level (including pets)
 *     (non-level-based) game state
 *     other levels
 */

int
dorecover(NHFILE *nhfp)
{
    xint8 ltmp = 0;
    int rtmp, lev, plnres = 0;
    char plname[PL_NSIZ_PLUS];
    boolean read_in[256];

    /* suppress map display if some part of the code tries to update that */
    program_state.restoring = REST_GSTATE;
    save_nhfp = nhfp;

    plnres = get_plname_from_file(nhfp, plname, sizeof plname, TRUE);
    if (plnres < 0)
        plnabort(plnres);
    Snprintf(svp.plname, sizeof(svp.plname), "%s", plname);
    /*
     * The position in the save file is now here:
     *
     *     format indicator                (1 byte)
     *     n = count of critical size list (1 byte)
     *     n bytes of critical sizes       (n bytes)
     *     version info
     *     plnametmp = player name size (int, 2 bytes)
     *     player name (PL_NSIZ_PLUS)
     * --> current level (including pets)
     *     (non-level-based) game state
     *     other levels
     */
    getlev(nhfp, 0, (xint8) 0);
    if (!restgamestate(nhfp)) {
        NHFILE *tnhfp = get_freeing_nhfile();

        display_nhwindow(WIN_MESSAGE, TRUE);
        savelev(tnhfp, 0); /* discard current level */
        close_nhfile(tnhfp);
        close_nhfile(nhfp);
        save_nhfp = (NHFILE *) 0;
        (void) delete_savefile();
        u.usteed_mid = u.ustuck_mid = 0;
        program_state.restoring = 0;
        return 0;
    }
    /* after restgamestate() -> restnames() so that 'bases[]' is populated */
    /* vampire heroes enable random blood potion generation at newgame
       by mutating oc_prob; objects[] is rebuilt from static data on
       every program start, so re-apply before recomputing the totals */
    if (Race_if(PM_VAMPIRE)) {
        objects[POT_BLOOD].oc_prob = 20;
        objects[POT_VAMPIRE_BLOOD].oc_prob = 5;
    }
    init_oclass_probs(); /* recompute go.oclass_prob_totals[] */

    restlevelstate();
    rtmp = restlevelfile(ledger_no(&u.uz));
    if (rtmp < 2)
        return rtmp; /* dorecover called recursively */

    program_state.restoring = REST_LEVELS;

    /* restgamestate() has already cleared these; keep upstream's
     * belt-and-braces clear here so they stay null while we process the
     * other levels, where a stale u.usteed would mislead place_monster()
     * (upstream's note about restlevelstate() resetting them afterwards
     * no longer applies - on 5.0 that function is a stub)
     */
    u.ustuck = (struct monst *) 0;
    u.usteed = (struct monst *) 0;

#ifdef MICRO
#ifdef AMII_GRAPHICS
    {
        extern struct window_procs amii_procs;
        if (WINDOWPORT(amii)) {
            extern winid WIN_BASE;
            clear_nhwindow(WIN_BASE); /* hack until there's a hook for this */
        }
    }
#else
        clear_nhwindow(WIN_MAP);
#endif
    clear_nhwindow(WIN_MESSAGE);
    You("return to level %d in %s%s.", depth(&u.uz),
        svd.dungeons[u.uz.dnum].dname,
        flags.debug ? " while in debug mode"
                    : flags.explore ? " while in explore mode" : "");
    curs(WIN_MAP, 1, 1);
    dotcnt = 0;
    dotrow = 2;
    if (!WINDOWPORT(X11))
        putstr(WIN_MAP, 0, "Restoring:");
#endif
    (void) memset((genericptr_t) read_in, 0, sizeof read_in);
    read_in[(uchar) ledger_no(&u.uz)] = TRUE;
    while (1) {
        /* the file may end here, but not in the middle of a level */
        restoreinfo.mread_flags = 1; /* return despite error */
        Sfi_xint8(nhfp, &ltmp, "gamestate-level_number");
        restoreinfo.mread_flags = 0;
        if (nhfp->eof)
            break;
        if (ltmp < 1 || ltmp > maxledgerno() || read_in[(uchar) ltmp])
            panic("dorecover: bad level number (%d)", (int) ltmp);
        getlev(nhfp, 0, ltmp);
        read_in[(uchar) ltmp] = TRUE;
#ifdef MICRO
        curs(WIN_MAP, 1 + dotcnt++, dotrow);
        if (dotcnt >= (COLNO - 1)) {
            dotrow++;
            dotcnt = 0;
        }
        if (!WINDOWPORT(X11)) {
            putstr(WIN_MAP, 0, ".");
        }
        mark_synch();
#endif
        rtmp = restlevelfile(ltmp);
        if (rtmp < 2)
            return rtmp; /* dorecover called recursively */
    }

    for (lev = 1; lev <= maxledgerno() && lev < SIZE(read_in); lev++)
        if ((svl.level_info[lev].flags & LFILE_EXISTS) && !read_in[lev])
            lost_level(lev);

    rewind_nhfile(nhfp);        /* return to beginning of file */
    (void) validate(nhfp, (char *) 0, FALSE, 0);
    plnres = get_plname_from_file(nhfp, plname, sizeof plname, TRUE);
    if (plnres < 0)
        plnabort(plnres);
    Snprintf(svp.plname, sizeof(svp.plname), "%s", plname);

    /* not 0 nor REST_GSTATE nor REST_LEVELS */
    program_state.restoring = REST_CURRENT_LEVEL;

    getlev(nhfp, 0, (xint8) 0);
    close_nhfile(nhfp);
    save_nhfp = (NHFILE *) 0;
    restlevelstate();
    /* check crowned infidels (demonic form) and high-level aasimar
       for their wings, ensure they stay tucked away under their body
       armor upon reload. This has to come after the getlev() above,
       which is where u.usteed is re-linked from u.usteed_mid: the
       first thing check_wings() reads is Flying, and Flying reads the
       steed. set_uasmon() defers its own call for the same
       reason, "until we have a steed" */
    check_wings(TRUE);
    program_state.something_worth_saving = 1; /* useful data now exists */

    if (gu.uplift_needed_rev0_to_rev1 == 1) {
        /* they've all been uplifted now */
        gu.uplift_needed_rev0_to_rev1 = 0;
    }

    /* the save file goes when there is a checkpoint, see below; the other
       modes ask whether to keep it */
    if (!wizard && !discover)
        keep_savefile();
#ifdef INSURANCE
    /* first checkpoint of the restored session; every level file has been
       written and the current level has been read back in, so recover has
       something to work with even if the player never changes level. It
       removes the save file when it is complete: a game that is cut off in
       between must have one or the other. The flag of a game that has just
       been recovered would prevent it */
    {
        int save_self_recover = program_state.in_self_recover,
            save_restoring = program_state.restoring;

        program_state.in_self_recover = 0;
        program_state.restoring = 0;
        (void) save_currentstate();
        program_state.restoring = save_restoring;
        program_state.in_self_recover = save_self_recover;
    }
#else
    drop_kept_savefile(FALSE);
#endif
    if (Is_rogue_level(&u.uz))
        assign_graphics(ROGUESET);
    reset_glyphmap(gm_levelchange);
    max_rank_sz(); /* to recompute gm.mrank_sz (botl.c) */

    if ((uball && !uchain) || (uchain && !uball)) {
        impossible("restgamestate: lost ball & chain");
        /* poor man's unpunish() */
        setworn((struct obj *) 0, W_CHAIN);
        setworn((struct obj *) 0, W_BALL);
    }

    /* in_use processing must be after:
     *    + The inventory has been read so that freeinv() works.
     *    + The current level has been restored so billing information
     *      is available.
     */
    inven_inuse(FALSE);

    /* Set up the vision internals, after levl[] data is loaded
       but before docrt(). */
    reglyph_darkroom();
    vision_reset();
    gv.vision_full_recalc = 1; /* recompute vision (not saved) */

    run_timers(); /* expire all timers that have gone off while away */
    program_state.restoring = 0; /* affects bot() so clear before docrt() */

    if (ge.early_raw_messages && !program_state.beyond_savefile_load) {
        /*
         * We're about to obliterate some potentially important
         * startup messages, so give the player a chance to see them.
         */
        ge.early_raw_messages = 0;
        wait_synch();
    }
    u.usteed_mid = u.ustuck_mid = 0;
    program_state.beyond_savefile_load = 1;

    /* a player's glyph customizations follow this game's shuffled
       looks; settle that before the map is first drawn, or the cells
       under the prompts below show an object's unshuffled look */
    maybe_shuffle_customizations();
    docrt();
    clear_nhwindow(WIN_MESSAGE);

    /* Success! */
    welcome(FALSE);
    tell_hup_lines();
    check_special_room(FALSE);
    /* a defeated Ice Queen kept dead by an idle checkpoint waited
       through the restore (dmonsfree()); she revives now, before the
       hero can act on her body */
    if (pending_icequeen())
        dmonsfree();
    return 1;
}
#endif /* !SFCTOOL */

staticfn void
rest_stairs(NHFILE *nhfp)
{
    int buflen = 0;
    stairway stway = UNDEFINED_VALUES;
#ifndef SFCTOOL
    stairway *newst;
#endif

#ifndef SFCTOOL
    stairway_free_all();
#endif
    while (1) {
        Sfi_int(nhfp, &buflen, "stairs-staircount");
        if (buflen == -1)
            break;

        Sfi_stairway(nhfp, &stway, "stairs-stairway");
        if (stway.sx < 0 || stway.sx >= COLNO
            || stway.sy < 0 || stway.sy >= ROWNO)
            panic("rest_stairs: bad position <%d,%d>",
                  (int) stway.sx, (int) stway.sy);
        if (program_state.restoring != REST_GSTATE
            && stway.tolev.dnum == u.uz.dnum) {
            /* stairway dlevel is relative, make it absolute */
            stway.tolev.dlevel += u.uz.dlevel;
        }
#ifndef SFCTOOL
        stairway_add(stway.sx, stway.sy, stway.up, stway.isladder,
                     &(stway.tolev));
        newst = stairway_at(stway.sx, stway.sy);
        if (newst)
            newst->u_traversed = stway.u_traversed;
#endif
    }
}

void
restcemetery(NHFILE *nhfp, struct cemetery **cemeteryaddr)
{
    struct cemetery *bonesinfo, **bonesaddr;
    int cflag = 0, entries = 0;
    boolean more;

    *cemeteryaddr = 0; /* also if reading ends in a panic */
    Sfi_int(nhfp, &cflag, "cemetery-cemetery_flag");
    if (cflag == 0) {
        bonesaddr = cemeteryaddr;
        do {
            /* each record's 'next' is whatever the file holds; a
               damaged one would have this loop allocate forever */
            if (++entries > 256)
                panic("restcemetery: too many bones entries");
            bonesinfo = (struct cemetery *) alloc(sizeof *bonesinfo);
            Sfi_cemetery(nhfp, bonesinfo, "cemetery-bonesinfo");
            /* the pointer from the file only says that there is another */
            more = (bonesinfo->next != (struct cemetery *) 0);
            bonesinfo->next = (struct cemetery *) 0;
            bonesinfo->who[sizeof bonesinfo->who - 1] = '\0';
            bonesinfo->how[sizeof bonesinfo->how - 1] = '\0';
            bonesinfo->when[sizeof bonesinfo->when - 1] = '\0';
            *bonesaddr = bonesinfo;
            bonesaddr = &bonesinfo->next;
        } while (more);
    } else {
        *cemeteryaddr = 0;
    }
    if (((nhfp->mode & CONVERTING) != 0)
         || ((nhfp->mode & UNCONVERTING) != 0)) {
        struct cemetery *thisbones, *nextbones;

        /* free the memory */
        nextbones = *cemeteryaddr;
        while ((thisbones = nextbones) != 0) {
            nextbones = thisbones->next;
            free((genericptr_t)thisbones);
        }
        *cemeteryaddr = 0;
    }
}

/*ARGSUSED*/
staticfn void
rest_levl(NHFILE *nhfp)
{
    int c, r;
#ifndef SFCTOOL
    int bad = 0;
#endif

    for (c = 0; c < COLNO; ++c) {
        for (r = 0; r < ROWNO; ++r) {
            Sfi_rm(nhfp, &levl[c][r], "location-rm");
#ifndef SFCTOOL
            if (levl[c][r].typ < 0 || levl[c][r].typ >= MAX_TYPE) {
                int typ = levl[c][r].typ;

                /* not left like that even for a panic: the save that it
                   writes has this map and couldn't be read either */
                levl[c][r].typ = STONE;
                if (!bad++)
                    impossible("rest_levl: bad terrain %d at <%d,%d>", typ,
                               c, r);
                else if (bad > COLNO)
                    panic("rest_levl: this is not a map");
            }
            /* that is only what the hero remembers */
            if (levl[c][r].glyph < 0 || levl[c][r].glyph >= MAX_GLYPH)
                levl[c][r].glyph = GLYPH_UNEXPLORED;
#endif
        }
    }
}

#ifndef SFCTOOL

void
trickery(char *reason)
{
    pline("Strange, this map is not as I remember it.");
    pline("Somebody is trying some trickery here...");
    pline("This game is void.");
    Strcpy(svk.killer.name, reason ? reason : "");
    done(TRICKED);
}

/* the count of used slots in svd.doors[], which is not saved. add_door()
   gives a room its block of slots when the room gets its first door, so
   the top block can belong to any room or subroom, and a room with no
   door still holds the count from when it was made */
staticfn int
rest_doorindex(void)
{
    struct mkroom *r;
    int i, top, count = 0;

    for (i = 0; i < svn.nroom + gn.nsubroom; i++) {
        r = (i < svn.nroom) ? &svr.rooms[i] : &gs.subrooms[i - svn.nroom];
        if (!r->doorct)
            continue;
        if (r->doorct < 0 || r->fdoor < 0
            || r->fdoor > svd.doors_alloc - r->doorct) {
            /* not a block this game makes; nothing after the rooms is
               misread, so the level is used without these doors */
            impossible("getlev: %s %d has doors %d + %d of %d",
                       (i < svn.nroom) ? "room" : "subroom",
                       (i < svn.nroom) ? i : i - svn.nroom,
                       r->fdoor, (int) r->doorct, svd.doors_alloc);
            continue;
        }
        top = r->fdoor + r->doorct;
        if (top > count)
            count = top;
    }
    return count;
}
#endif /* !SFCTOOL */

void
getlev(NHFILE *nhfp, int pid, xint8 lev)
{
    struct trap *trap;
#ifndef SFCTOOL
    struct monst *mtmp;
    branch *br;
    int x, y;
#endif
    long elapsed = 0L;
    int hpid = 0;
    xint8 dlvl = 0;
    int i, c, r;
    boolean ghostly = (nhfp->ftype == NHF_BONESFILE);
    coord *tmpc = 0;
#ifdef TOS
    short tlev;
#endif

    program_state.in_getlev = TRUE;
    level_status_init();
    level_status.loading = 1;
#ifndef SFCTOOL

    if (ghostly)
        clear_id_mapping();
#endif  /* !SFCTOOL */

#if 0
#if defined(MSDOS) || defined(OS2)
    if (nhfp->structlevel)
        setmode(nhfp->fd, O_BINARY);
#endif
#endif

    /* Load the old fruit info.  We have to do it first, so the
     * information is available when restoring the objects.
     */
    if (ghostly)
        go.oldfruit = loadfruitchn(nhfp);

    /* First some sanity checks */
    Sfi_int(nhfp, &hpid, "gamestate-hackpid");
/* CHECK:  This may prevent restoration */
    Sfi_xint8(nhfp, &dlvl, "gamestate-dlvl");
#ifndef SFCTOOL
    if ((pid && pid != hpid) || (lev && dlvl != lev)) {
        char trickbuf[BUFSZ];

        if (pid && pid != hpid)
            Sprintf(trickbuf, "PID (%d) doesn't match saved PID (%d)!", hpid,
                    pid);
        else
            Sprintf(trickbuf, "This is level %d, not %d!", dlvl, lev);
        if (program_state.restoring) /* a damaged save, see damaged_save() */
            panic("getlev: %s", trickbuf);
        if (wizard)
            pline1(trickbuf);
        trickery(trickbuf);
    }
#endif
    restcemetery(nhfp, &svl.level.bonesinfo);
    rest_levl(nhfp);

    for (c = 0; c < COLNO; ++c) {
        for (r = 0; r < ROWNO; ++r) {
            Sfi_schar(nhfp, &svl.lastseentyp[c][r], "lastseentyp");
        }
    }
    Sfi_long(nhfp, &svo.omoves, "lev-timestmp");
    if (ghostly)
        ga.articulo_mortis = svo.omoves;
    elapsed = (svm.moves - svo.omoves);

    rest_stairs(nhfp);
    Sfi_dest_area(nhfp, &svu.updest, "lev-updest");
    Sfi_dest_area(nhfp, &svd.dndest, "lev-dndest");
    Sfi_levelflags(nhfp, &svl.level.flags, "lev-level_flags");
    rest_adjust_levelflags(elapsed, ghostly);
    if (svd.doors) {
        free(svd.doors);
        svd.doors = 0;
    }

    Sfi_int(nhfp, &svd.doors_alloc, "lev-doors_alloc");
    /* not a game limit; it keeps a damaged count from wrapping the
       size of the allocation below while the loop after it still
       runs the full count */
    if (svd.doors_alloc < 0 || svd.doors_alloc > 100000) {
        int badcount = svd.doors_alloc;

        svd.doors_alloc = 0; /* svd.doors is null */
        panic("getlev: bad door count (%d)", badcount);
    }
    if (svd.doors_alloc) { /* avoid pointless alloc(0) */
        svd.doors = (coord *) alloc(svd.doors_alloc * sizeof (coord));
        tmpc = svd.doors;
        for (i = 0; i < svd.doors_alloc; ++i) {
            Sfi_nhcoord(nhfp, tmpc, "lev-doors");
            /* what looks for doors indexes the map with these; <0,0>,
               which a slot without a door has, is harmless */
            if (tmpc->x < 0 || tmpc->x >= COLNO
                || tmpc->y < 0 || tmpc->y >= ROWNO)
                tmpc->x = tmpc->y = 0;
            tmpc++;
        }
    }
    rest_rooms(nhfp); /* No joke :-) */
#ifndef SFCTOOL
    gd.doorindex = rest_doorindex();
#else
    gd.doorindex = 0;
#endif  /* !SFCTOOL */

    restore_timers(nhfp, RANGE_LEVEL, elapsed);
    restore_light_sources(nhfp);
    fmon = restmonchn(nhfp);
    rest_worm(nhfp);    /* restore worm information */

    gf.ftrap = 0;
    for (;;) {
        trap = newtrap();
        Sfi_trap(nhfp, trap, "trap");
        if (trap->tx != 0) {
            if (trap->tx < 0 || trap->tx >= COLNO
                || trap->ty < 0 || trap->ty >= ROWNO
                || trap->ttyp <= NO_TRAP || trap->ttyp >= TRAPNUM)
                panic("getlev: bad trap %d at <%d,%d>", (int) trap->ttyp,
                      (int) trap->tx, (int) trap->ty);
            if (program_state.restoring != REST_GSTATE
                && trap->dst.dnum == u.uz.dnum) {
                /* convert relative destination to absolute */
                trap->dst.dlevel += u.uz.dlevel;
            }
            /* trap->ammo will either be Null or a stale pointer from
               the previous game; we don't read the stale pointer, other
               than to see whether an object chain follows this trap */
            if (trap->ammo)
                trap->ammo = restobjchn(nhfp, FALSE);
            trap->ntrap = gf.ftrap;
            gf.ftrap = trap;
        } else
            break;
    }
    dealloc_trap(trap);

    fobj = restobjchn(nhfp, FALSE);
    /* more work needs to be done on fobj in find_lev_obj() further down,
     * but that needs to happen after set_residency() so that shop_keeper()
     * will return correct results during the processing.
     */

    /* restobjchn()'s `frozen' argument probably ought to be a callback
       routine so that we can check for objects being buried under ice */
    svl.level.buriedobjlist = restobjchn(nhfp, FALSE);
    gb.billobjs = restobjchn(nhfp, FALSE);
    rest_engravings(nhfp);

#ifndef SFCTOOL
    /* monster riders can be reattached to their steeds now that the
       whole fmon chain has been read */
    restmonsteeds(fmon, ghostly);

    /* reset level.monsters for new level */
    for (x = 0; x < COLNO; x++)
        for (y = 0; y < ROWNO; y++)
            svl.level.monsters[x][y] = (struct monst *) 0;
    for (mtmp = fmon; mtmp; mtmp = mtmp->nmon) {
        if ((mtmp->mstate & TERRAIN_FALLOUT_MASK) != 0)
            gp.pending_terrain_effects |= (mtmp->mstate & TERRAIN_FALLOUT_MASK);
        if (mtmp->isshk)
            set_residency(mtmp, FALSE);
        /* set some monst fields to sane values when coming from a bones file */
        if (ghostly) {
            mtmp->movement = 0;
        }
        /* being the hero's or a monster's mount is independent of being
           the monster that has hold of the hero */
        if (mtmp->m_id == u.ustuck_mid)
            set_ustuck(mtmp); /* set_ustuck clears u.ustuck_mid */
        if (mtmp->m_id == u.usteed_mid) {
            /* steed is kept on fmon list but off the map */
            u.usteed = mtmp;
            u.usteed_mid = 0;
        } else if (mtmp->ridden_by) {
            /* a monster's steed is also kept on fmon but off the map */
            ;
        } else {
            place_monster(mtmp, mtmp->mx, mtmp->my);
            if (mtmp->wormno)
                place_wsegs(mtmp, NULL);
            if (hides_under(mtmp->data) && mtmp->mundetected)
                (void) hideunder(mtmp);
        }
        /* regenerate monsters while on another level */
        if (!u.uz.dlevel || program_state.restoring == REST_LEVELS)
            continue;
        if (ghostly) {
            /* reset peaceful/malign relative to new character;
               shopkeepers will reset based on name; as in makemon(),
               an unaligned (A_NONE) hero has no coaligned unicorns */
            if (!mtmp->isshk)
                mtmp->mpeaceful = (is_unicorn(mtmp->data)
                                   && (u.ualign.type
                                       == mon_aligntyp(mtmp))) ? 1
                                  : peace_minded(mtmp);
            set_malign(mtmp);
        } else if (elapsed > 0L) {
            /* restmon() based hunger on now; account for time away */
            if (has_edog(mtmp))
                EDOG(mtmp)->hungrytime -= elapsed;
            mon_catchup_elapsed_time(mtmp, elapsed);
        }
        /* a genocided or extinct monster on a bones level is about to be
           removed by getbones(); a change of shape would give it new max HP
           in place of the marker that getbones() looks for */
        if (mtmp->mhpmax == DEFUNCT_MONSTER)
            continue;
        /* update shape-changers in case protection against
           them is different now than when the level was saved */
        restore_cham(mtmp);
        /* give hiders a chance to hide before their next move */
        if (ghostly || (elapsed > 0L && elapsed > (long) rnd(10)))
            hide_monst(mtmp);
    }
    level_status.shkready = 1;
    /* post-5.0.0: this is now postponed until here so that it takes place
       after set_residency() has been called */
    find_lev_obj();

#endif /* !SFCTOOL */

    restdamage(nhfp);
    rest_regions(nhfp);
    rest_bubbles(nhfp); /* for water and air; empty marker on other levels */
    load_exclusions(nhfp);
    rest_track(nhfp);

#ifndef SFCTOOL
    if (ghostly) {
        stairway *stway = gs.stairs;
        while (stway) {
            if (!stway->isladder && !stway->up
                && stway->tolev.dnum == u.uz.dnum)
                break;
            stway = stway->next;
        }

        /* Now get rid of all the temp fruits... */
        freefruitchn(go.oldfruit), go.oldfruit = 0;

        if (lev > ledger_no(&medusa_level)
            && lev < ledger_no(&stronghold_level) && !stway) {
            coord cc;
            d_level dest;

            dest.dnum = u.uz.dnum;
            dest.dlevel = u.uz.dlevel + 1;

            mazexy(&cc);
            stairway_add(cc.x, cc.y, FALSE, FALSE, &dest);
            levl[cc.x][cc.y].typ = STAIRS;
        }

        br = Is_branchlev(&u.uz);
        if (br && u.uz.dlevel == 1) {
            d_level ltmp;

            if (on_level(&u.uz, &br->end1))
                assign_level(&ltmp, &br->end2);
            else
                assign_level(&ltmp, &br->end1);

            switch (br->type) {
            case BR_STAIR:
            case BR_NO_END1:
            case BR_NO_END2:
                stway = gs.stairs;
                while (stway) {
                    if (stway->tolev.dnum != u.uz.dnum)
                        break;
                    stway = stway->next;
                }
                if (stway)
                    assign_level(&(stway->tolev), &ltmp);
                break;
            case BR_PORTAL: /* max of 1 portal per level */
                for (trap = gf.ftrap; trap; trap = trap->ntrap)
                    if (trap->ttyp == MAGIC_PORTAL)
                        break;
                if (!trap)
                    panic("getlev: need portal but none found");
                assign_level(&trap->dst, &ltmp);
                break;
            }
        } else if (!br) {
            struct trap *ttmp = 0;

            /* Remove any dangling portals. */
            for (trap = gf.ftrap; trap; trap = ttmp) {
                ttmp = trap->ntrap;
                if (trap->ttyp == MAGIC_PORTAL)
                    deltrap(trap);
            }
        }
    }
    /* must come after all mons & objs are restored */
    relink_timers(ghostly);
    relink_light_sources(ghostly);
    reset_oattached_mids(ghostly);

    if (ghostly)
        clear_id_mapping();
#endif
    if (ghostly)
        ga.articulo_mortis = 0L;
    level_status.loading = 0, level_status.ready = 1;
    program_state.in_getlev = FALSE;
#ifdef SFCTOOL
    nhUse(pid);
    nhUse(lev);
#endif /* !SFCTOOL */
}

void
rest_adjust_levelflags(long elapsed, boolean ghostly)
{
    /* adjust timestamps */
    if (!ghostly) {
        relative_time_to_moves(&svl.level.flags.stasis_until);
        svl.level.flags.stasis_until -= elapsed;
    } else {
        bones_time_adjust(&svl.level.flags.stasis_until);
    }
}

void
moves_to_relative_time(long *timestamp)
{
    long prevts = *timestamp;

    *timestamp = prevts - svm.moves;
}

void
relative_time_to_moves(long *timestamp)
{
    long prevts = *timestamp;

    *timestamp = svm.moves + prevts;
}

void
bones_time_adjust(long *timestamp)
{
    long prevts = *timestamp;

    /* svl.level.flags.stasis_until was already converted to relative offset
     * from ga.articulo_mortis on bones save */
    *timestamp = svm.moves + prevts;
}

/* "name-role-race-gend-algn" occurs very early in a save file; sometimes we
   want the whole thing, other times just "name" (for svp.plname[]) */
int
get_plname_from_file(
    NHFILE *nhfp,
    char *outbuf, /* size must be at least [PL_NSIZ_PLUS] even if name_only */
    size_t bufsz,   /* caller-passed size of outbuf */
    boolean name_only) /* True: just name; False: name-role-race-gend-algn */
{
    char plbuf[PL_NSIZ_PLUS], *cp;
    int pltmpsiz = 0;

    plbuf[0] = '\0';

    if (bufsz != PL_NSIZ_PLUS)
        return -1;
    Sfi_int(nhfp, &pltmpsiz, "plname-size");
    /* pltmpsiz should now be PL_NSIZ_PLUS; verify */
    if (pltmpsiz > PL_NSIZ_PLUS || pltmpsiz <= 0)
        return -2;
    Sfi_char(nhfp, plbuf, "plname", pltmpsiz);
    /* plbuf[PL_NSIZ_PLUS-2] should be '\0';
       plbuf[PL_NSIZ_PLUS-1] should be '-' or 'X' or 'D' */
    plbuf[PL_NSIZ_PLUS - 2] = '\0';
    cp = &plbuf[PL_NSIZ_PLUS - 1];
    if (!(*cp == '-' || *cp == 'X' || *cp == 'D'))
        return -3;
    /* "-race-role-gend-algn" is already present except that it has been
       hidden by replacing the initial dash with NUL; if we want that
       information, replace the NUL with a dash */
    if (!name_only) {
        cp = eos(plbuf);
        if (cp == &plbuf[PL_NSIZ_PLUS - 2])
            return -4;
        *cp = '-';
    }
    /* not simple strcpy(); playmode is in the last slot and could (probably
       will) be preceded by NULs */
    if (pltmpsiz > (int) bufsz || pltmpsiz < 0)
        pltmpsiz = (int) bufsz;
    (void) memcpy((genericptr_t) outbuf, (genericptr_t) plbuf, pltmpsiz);
    return 0;
}

ATTRNORETURN void
plnabort(int errcode)
{
    const char *plfunc = "get_plname_from_file()";

    switch (errcode) {
    case -1:
        panic("%s caller failed to provide PL_NSIZ_PLUS buffer",
              plfunc);
        break;
    case -2:
        panic("%s invalid plname size read",
              plfunc);
        break;
    case -3:
        panic("%s unexpected trailing plname indicator read",
              plfunc);
        break;
    case -4:
        panic("%s badly-formed plname read",
              plfunc);
        break;
    }
    /* this should never happen */
    panic("unspecified error to plnabort");
}

/* restore Plane of Water's air bubbles and Plane of Air's clouds */
#ifndef SFCTOOL
staticfn
#endif
void
rest_bubbles(NHFILE *nhfp)
{
    xint8 bbubbly;

    /* whether or not the Plane of Water's air bubbles or Plane of Air's
       clouds are present is recorded during save so that we don't have to
       know what level is being restored */
    bbubbly = 0;
    Sfi_xint8(nhfp, &bbubbly, "bubbles-bbubbly");
#if 0
    if (nhfp->structlevel)
        xxread(nhfp->fd, &bbubbly, sizeof bbubbly);
#endif
    if (bbubbly)
        restore_waterlevel(nhfp);
}

#ifndef SFCTOOL
staticfn
#endif
void
restore_gamelog(NHFILE *nhfp)
{
    int slen = 0;
    char msg[BUFSZ*2];
    struct gamelog_line tmp = { 0 };

    while (1) {
        Sfi_int(nhfp, &slen, "gamelog-length");
        if (slen == -1)
            break;
        /* a negative length other than the -1 end marker would
           turn into a huge read and write ahead of msg[] */
        if (slen < 0 || slen > ((BUFSZ*2) - 1))
            panic("restore_gamelog: bad msg length (%d)", slen);
        Sfi_char(nhfp, msg, "gamelog-gamelog_text", slen);
        msg[slen] = '\0';
        Sfi_gamelog_line(nhfp, &tmp, "gamelog-gamelog_line");
#ifndef SFCTOOL
        gamelog_add(tmp.flags, tmp.turn, msg);
#endif  /* !SFCTOOL */
    }
}

#ifndef SFCTOOL
staticfn
#endif
void
restore_msghistory(NHFILE *nhfp)
{
    int msgsize = 0;
#ifndef SFCTOOL
    int msgcount = 0;
#endif
    char msg[BUFSZ];

    while (1) {
        Sfi_int(nhfp, &msgsize, "msghistory-length");
        if (msgsize == -1)
            break;
        if (msgsize < 0 || msgsize > BUFSZ - 1)
            panic("restore_msghistory: bad msg length (%d)", msgsize);
        Sfi_char(nhfp, msg, "msghistory-msg", msgsize);
        msg[msgsize] = '\0';
#ifndef SFCTOOL
        putmsghistory(msg, TRUE);
        ++msgcount;
#endif /* !SFCTOOL */
    }
#ifndef SFCTOOL
    if (msgcount)
        putmsghistory((char *) 0, TRUE);
    debugpline1("Read %d messages from savefile.", msgcount);
#endif  /* !SFCTOOL */
}

/* messages from before a hangup save; dorecover() tells them */
#ifndef SFCTOOL
staticfn
#endif
void
restore_hup_lines(NHFILE *nhfp)
{
    int msgsize = 0;
    char msg[BUFSZ];

    while (1) {
        Sfi_int(nhfp, &msgsize, "hup_line-length");
        if (msgsize == -1)
            break;
        if (msgsize < 0 || msgsize > BUFSZ - 1)
            panic("restore_hup_lines: bad msg length (%d)", msgsize);
        Sfi_char(nhfp, msg, "hup_line-msg", msgsize);
        msg[msgsize] = '\0';
#ifndef SFCTOOL
        add_hup_line(msg);
#endif
    }
}

#ifndef SFCTOOL

/* Clear all structures for object and monster ID mapping. */
staticfn void
clear_id_mapping(void)
{
    struct bucket *curr;

    while ((curr = gi.id_map) != 0) {
        gi.id_map = curr->next;
        free((genericptr_t) curr);
    }
    gn.n_ids_mapped = 0;
}

/* Add a mapping to the ID map. */
staticfn void
add_id_mapping(unsigned int gid, unsigned int nid)
{
    int idx;

    idx = gn.n_ids_mapped % N_PER_BUCKET;
    /* idx is zero on first time through, as well as when a new bucket is */
    /* needed */
    if (idx == 0) {
        struct bucket *gnu = (struct bucket *) alloc(sizeof(struct bucket));
        gnu->next = gi.id_map;
        gi.id_map = gnu;
    }

    gi.id_map->map[idx].gid = gid;
    gi.id_map->map[idx].nid = nid;
    gn.n_ids_mapped++;
}

/* re-derive the mon_steed pointers that a savefile can't hold; a monster
   chain has just been read, so each stored steed m_id can be resolved to
   the monster it names */
staticfn void
restmonsteeds(struct monst *chain, boolean ghostly)
{
    struct monst *mon, *mtmp;
    /* initialize to 0 so a lookup_id_mapping() miss can't feed stack
       garbage into the m_id search below (0 matches no real monster) */
    unsigned steed_id = 0;

    for (mon = chain; mon; mon = mon->nmon) {
        if (!has_erid(mon))
            continue;
        /* the steed's id will have changed if this came from a bones file */
        if (ghostly) {
            if (!lookup_id_mapping(ERID(mon)->mid, &steed_id))
                steed_id = 0;
        } else {
            steed_id = ERID(mon)->mid;
        }

        for (mtmp = chain; mtmp; mtmp = mtmp->nmon)
            if (mtmp->m_id == steed_id)
                break;

        if (!mtmp) {
            /* can't use free_erid(); the pointer from the savefile is
               stale, so following it would touch freed memory */
            free((genericptr_t) ERID(mon));
            ERID(mon) = (struct erid *) 0;
            impossible("steed ID %u (ridden by %s) does not exist?",
                       steed_id, minimal_monnam(mon, FALSE));
        } else {
            ERID(mon)->mon_steed = mtmp;
            ERID(mon)->mid = mtmp->m_id;
            /* the steed's back-pointer holds the rider's id, which is
               also stale after a bones remap; nothing else rewrites it,
               and get_mon_rider() would either miss or, worse, name a
               different monster whose new id collides */
            mtmp->ridden_by = mon->m_id;
        }
    }
}

/*
 * Global routine to look up a mapping.  If found, return TRUE and fill
 * in the new ID value.  Otherwise, return false and return -1 in the new
 * ID.
 */
boolean
lookup_id_mapping(unsigned int gid, unsigned int *nidp)
{
    int i;
    struct bucket *curr;

    if (gn.n_ids_mapped)
        for (curr = gi.id_map; curr; curr = curr->next) {
            /* first bucket might not be totally full */
            if (curr == gi.id_map) {
                i = gn.n_ids_mapped % N_PER_BUCKET;
                if (i == 0)
                    i = N_PER_BUCKET;
            } else
                i = N_PER_BUCKET;

            while (--i >= 0)
                if (gid == curr->map[i].gid) {
                    *nidp = curr->map[i].nid;
                    return TRUE;
                }
        }

    /* give a caller that ignores the result a value no object or
       monster has */
    *nidp = (unsigned) -1;
    return FALSE;
}

staticfn void
reset_oattached_mids(boolean ghostly)
{
    struct obj *otmp;
    unsigned oldid, nid;

    for (otmp = fobj; otmp; otmp = otmp->nobj) {
        if (ghostly && has_omonst(otmp)) {
            struct monst *mtmp = OMONST(otmp);

            mtmp->m_id = 0;
            mtmp->mpeaceful = mtmp->mtame = 0; /* pet's owner died! */
        }
        if (ghostly && has_omid(otmp)) {
            oldid = OMID(otmp);
            if (lookup_id_mapping(oldid, &nid))
                OMID(otmp) = nid;
            else
                free_omid(otmp);
        }
    }
}

#ifdef SELECTSAVED
/* put up a menu listing each character from this player's saved games;
   returns 1: use svp.plname[], 0: new game, -1: quit */
int
restore_menu(
    winid bannerwin) /* if not WIN_ERR, clear window
                      * and show copyright in menu */
{
    winid tmpwin;
    anything any;
    char **saved, *next, mode, menutext[BUFSZ];
    char plholdingbuf[PL_NSIZ_PLUS];
    boolean all_normal;
    menu_item *chosen_game = (menu_item *) 0;
    int k, clet, ch = 0; /* ch: 0 => new game */
    int clr = NO_COLOR;

    *svp.plname = '\0';
    saved = get_saved_games(); /* array of character names */
    if (saved && *saved) {
        tmpwin = create_nhwindow(NHW_MENU);
        start_menu(tmpwin, MENU_BEHAVE_STANDARD);
        any = cg.zeroany; /* no selection */
        if (bannerwin != WIN_ERR) {
            /* for tty; erase copyright notice and redo it in the menu */
            clear_nhwindow(bannerwin);
            /* COPYRIGHT_BANNER_[ABCD] */
            for (k = 1; k <= 4; ++k)
                add_menu_str(tmpwin, copyright_banner_line(k));
            add_menu_str(tmpwin, "");
        }
        add_menu_str(tmpwin, "Select one of your saved games");
        /* if all the save files have a playmode of '-' then we'll just list
           their character name-role-race-gend-algn values, but if any are
           'X' or 'D', we'll list playmode along with name-role-&c values
           for every entry; first, figure out if they're all normal play */
        for (all_normal = TRUE, k = 0; all_normal && saved[k]; ++k) {
            next = saved[k];
            mode = next[PL_NSIZ_PLUS - 1]; /* fixed last char, beyond '\0' */
            if (mode != '-')
                all_normal = FALSE;
        }
        for (k = 0; saved[k]; ++k) {
            any.a_int = k + 1;
            next = saved[k];
            mode = next[PL_NSIZ_PLUS - 1];
            if (all_normal)
                Sprintf(menutext, "%.*s", PL_NSIZ_PLUS - 1, next);
            else
                Sprintf(menutext, "%c %.*s", mode, PL_NSIZ_PLUS - 1, next);
            add_menu(tmpwin, &nul_glyphinfo, &any, 0, 0, ATR_NONE, clr,
                     menutext, MENU_ITEMFLAGS_SKIPMENUCOLORS);
        }
        clet = (k <= 'n' - 'a') ? 'n'      /* new game */
               : (k <= 26 + 'N' - 'A') ? 'N' : 0;
        any.a_int = -1;                    /* not >= 0 */
        add_menu(tmpwin, &nul_glyphinfo, &any, clet, 'N', ATR_NONE, clr,
                 "Start a new character", MENU_ITEMFLAGS_NONE);
        clet = (k + 1 <= 'q' - 'a' && clet == 'n') ? 'q'  /* quit */
               : (k + 1 <= 26 + 'Q' - 'A' && clet == 'N') ? 'Q' : 0;
        any.a_int = -2;
        add_menu(tmpwin, &nul_glyphinfo, &any, clet, 'Q', ATR_NONE, clr,
                 "Never mind (quit)", MENU_ITEMFLAGS_SELECTED);
        /* no prompt on end_menu, as we've done our own at the top */
        end_menu(tmpwin, (char *) 0);
        if (select_menu(tmpwin, PICK_ONE, &chosen_game) > 0) {
            ch = chosen_game->item.a_int;
            if (ch > 0) {
                char *cp;

                Snprintf(plholdingbuf, sizeof plholdingbuf,
                         "%s", saved[ch - 1]);
                if ((cp = strchr(plholdingbuf, '-')))
                    *cp = '\0';
                Snprintf(svp.plname, sizeof svp.plname,
                         "%s", plholdingbuf);
            } else if (ch < 0) {
                ++ch; /* -1 -> 0 (new game), -2 -> -1 (quit) */
            }
            free((genericptr_t) chosen_game);
        } else {
            ch = -1; /* quit menu without making a selection => quit */
        }
        destroy_nhwindow(tmpwin);
        if (bannerwin != WIN_ERR) {
            /* for tty; clear the menu away and put subset of copyright back
             */
            clear_nhwindow(bannerwin);
            /* COPYRIGHT_BANNER_A, preceding "Who are you?" prompt */
            if (ch == 0)
                putstr(bannerwin, 0, copyright_banner_line(1));
        }
    }
    free_saved_games(saved);
    return (ch > 0) ? 1 : ch;
}
#endif /* SELECTSAVED */
#endif /* !SFCTOOL */

/*restore.c*/
