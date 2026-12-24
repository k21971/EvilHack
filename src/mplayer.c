/* $NHDT-Header: NetHack 5.0 mplayer.c 2026/10/31_22:59:35 NetHack-5.0:1.57 $ */
/*      Copyright (c) Michael Allison, 2023. */
/*      Copyright (c) Izchak Miller, 1992.                        */
/* NetHack may be freely redistributed.  See license for details. */

#include "hack.h"

staticfn void get_mplname(struct monst *, char *);

/* Human male struct - These are the names of those who
 * contributed to the development of NetHack 3.2 through 3.7.
 * Janet has been included in the human female struct. This
 * struct includes every name in alphabetical order, regardless
 * of which team they worked on */
static const char *human_male_names[] = {
    /* devteam et al */
    "Andy",         "Alex",        "Bart",       "Bill",       "Chris",
    "Dave",         "Dean",        "Derek",      "Dion",       "Eric",
    "Gregg",        "Helge",       "Izchak",     "Janne",      "Jessie",
    "Jon",          "Jonathan",    "Joshua",     "Keizo",      "Ken",
    "Keni",         "Kevin",       "Marvin",     "Michael",    "Mike",
    "Olaf",         "Pasi",        "Pat",        "Patric",     "Paul",
    "Richard",      "Ron",         "Sean",       "Stephen",    "Steve",
    "Timo",         "Wang",        "Warwick",    "Yitzhak",
    /* don't forget Carl */
    "Carl",
    0
};

static const char *human_female_names[] = {
    "Alexandria",   "Anna",        "Ariel",      "Betty",      "Charlotte",
    "Ella",         "Gabrielle",   "Inez",       "Isabella",   "Janet", /* devteam */
    "Lillianna",    "Joanna",      "Mary",       "Nancy",      "Natasha",
    "Olivia",       "Penny",       "Rosa",       "Sally",      "Sierra",
    "Sophia",       "Tabitha",     "Veronica",   "Yvette",     "Zoey",
    0
};

static const char *elf_male_names[] = {
    "Aelion",       "Aphedir",     "Caeleben",   "Eliion",     "Erwarthon",
    "Eston",        "Harnedir",    "Harnon",     "Laerchon",   "Lassendaer",
    "Meremen",      "Miluichon",   "Nimen",      "Nithor",     "Padrion",
    "Peldaer",      "Pendor",      "Silon",      "Sogrion",    "Tyalion",
    0
};

static const char *elf_female_names[] = {
    "Arthil",       "Calassel",    "Cureth",     "Dewrien",    "Eilianniel",
    "Gelinnasbes",  "Gwaerenil",   "Harnith",    "Hwiniril",   "Linnriel",
    "Liririen",     "Luthadis",    "Luthril",    "Mialel",     "Maechenebeth",
    "Raegeth",      "Remlasbes",   "Solnissien", "Theririen",  "Tolneth",
    0
};

static const char *dwarf_male_names[] = {
    "Brambin",      "Bromlar",     "Drandar",    "Dulbor",     "Dwusrun",
    "Flel",         "Flumbin",     "Frelrur",    "Frerbun",    "Glelrir",
    "Glomik",       "Glorvor",     "Grinir",     "Grundig",    "Khel",
    "Krandar",      "Tham",        "Tharlor",    "Thorak",     "Thrun",
    0
};

static const char *dwarf_female_names[] = {
    "Agahildr",     "Bryldana",    "Dourdoulin", "Erigruigit", "Glarnirgith",
    "Grordrabyrn",  "Hjara",       "Kanolsia",   "Kaldana",    "Kherebyrn",
    "Orirodeth",    "Radgrarra",   "Skafadrid",  "Thrurja",    "Umirsila",
    0
};

static const char *centaur_male_names[] = {
    "Ajalus",       "Cephagio",    "Danasius",   "Erymanus",   "Koretrius",
    "Linasio",      "Sofrasos",    "Tymysus",    "Yorgoneus",  "Zerelous",
    0
};

static const char *centaur_female_names[] = {
    "Agaraia",      "Eidone",      "Hekasia",    "Mellaste",   "Nemolea",
    "Olamna",       "Phaeraris",   "Rhodora",    "Theladina",  "Typheis",
    0
};

static const char *giant_male_names[] = {
    "Agant",        "Clobos",      "Creswor",    "Cuzwar",     "Dlifur",
    "Dlimohr",      "Doxroch",     "Falwar",     "Fexsal",     "Grorlith",
    "Hefvog",       "Iziar",       "Jazbarg",    "Karog",      "Kolog",
    "Kruxfum",      "Vovog",       "Xalgi",      "Zovoq",      "Zuksag",
    0
};

static const char *giant_female_names[] = {
    "Asdius",       "Clewar",      "Clisor",     "Crerlog",    "Dithor",
    "Demhroq",      "Giwbog",      "Huwfur",     "Javar",      "Jowwor",
    "Larog",        "Lifgant",     "Riwbof",     "Talrion",    "Valas",
    "Vlinrion",     "Vrebog",      "Vrurym",     "Wenfir",     "Xenghaf",
    0
};

static const char *orc_male_names[] = {
    "Agbo",         "Auzzaf",      "Bolgorg",    "Cracbac",    "Crazza",
    "Dergi",        "Durcad",      "Gazru",      "Kozbugh",    "Oddugh",
    "Ogrogh",       "Orboth",      "Rozgi",      "Uglaudh",    "Urdi",
    0
};

static const char *orc_female_names[] = {
    "Athri",        "Auzgut",      "Azrauth",    "Becradh",    "Bridbosh",
    "Crilgi",       "Ghulgaf",     "Gihaush",    "Ohadiz",     "Rardith",
    "Sraglikh",     "Sruzdith",    "Sugdol",     "Udbe",       "Uggudh",
    0
};

static const char *gnome_male_names[] = {
    "Bengnomer",    "Clieddwess",  "Darbick",    "Frialewost", "Hembaz",
    "Hiempess",     "Knoobbrekur", "Slykwass",   "Smoofamurt", "Tivignap",
    0
};

static const char *gnome_female_names[] = {
    "Amanbin",      "Bluprell",    "Clamwal",    "Clekmit",    "Flegbibis",
    "Fobnass",      "Fyhipraal",   "Glidwi",     "Gninklidli", "Pyiqaglim",
    0
};

static const char *hobbit_male_names[] = {
    "Bilbo",        "Blutmund",    "Cyr",        "Faramond",   "Frodo",
    "Nob",          "Theodoric",   "Samwise",    "Uffo",       "Wulfram",
    0
};

static const char *hobbit_female_names[] = {
    "Athalia",      "Bave",        "Gerda",      "Guntheuc",   "Kunegund",
    "Malva",        "Menegilda",   "Merofled",   "Peony",      "Ruothilde",
    0
};

static const char *illithid_male_names[] = {
    "Druphrilt",    "Gzur",        "Gudanilz",   "Kaddudun",   "Reddin",
    "Tagangask",    "Usder",       "Vaggask",    "Vossk",      "Zuzchigoz",
    0
};

static const char *illithid_female_names[] = {
    "Cliloduzak",   "Druzzusk",    "Gusgamiyi",  "Qoss",       "Slilithindi",
    "Tazili",       "Tralq",       "Uthilith",   "Velbobar",   "Viduz",
    0
};

static const char *tortle_male_names[] = {
    "Baka",         "Damu",        "Gar",        "Jappa",      "Krull",
    "Lop",          "Nortle",      "Ploqwat",    "Queg",       "Quott",
    "Ubo",          "Xelbuk",      "Yog",
    0
};

static const char *tortle_female_names[] = {
    "Gura",         "Ini",         "Kinlek",     "Lim",        "Nukla",
    "Olo",          "Quee",        "Tibor",      "Uhok",       "Wabu",
    "Xopa",
    0
};

static const char *drow_male_names[] = {
    "Chanin",       "Dresmorlin",  "Gwydyn",     "Imaufein",   "Nadryn",
    "Ornamorlin",   "Seldszar",    "Torreldril", "Uhlsyln",    "Zaknafein",
    0
};

static const char *drow_female_names[] = {
    "Arduda",       "Balquiri",    "Drisinil",   "Ghirina",    "Jhulssysn",
    "Kiava",        "Nalin",       "Quarstin",   "Rilvra",     "Vierna",
    0
};

static const char *draugr_male_names[] = {
    "Bjorn",        "Erik",        "Gorm",       "Halfdan",    "Leif",
    "Njal",         "Sten",        "Svend",      "Torsten",    "Ulf",
    0
};

static const char *draugr_female_names[] = {
    "Astrid",       "Frida",       "Gunhild",    "Helga",      "Sigrid",
    "Revna",        "Thyra",       "Thurid",     "Yrsa",       "Ulfhild",
    0
};

static const char *vampire_male_names[] = {
    "Antoine",      "Armand",      "Avicus",     "Azim",       "Daniel",
    "David",        "Enkil",       "Eric",       "Khayman",    "Lestat",
    "Louis",        "Mael",        "Magnus",     "Marius",     "Nicolas",
    "Rhoshamandes", "Santiago",    "Santino",    "Seth",       "Teskhamen",
    "Thorne",
    0
};

static const char *vampire_female_names[] = {
    "Akasha",       "Bianca",      "Claudia",    "Eudoxia",    "Gabrielle",
    "Jessica",      "Madeleine",   "Maharet",    "Mekare",     "Merrick",
    "Pandora",
    0
};

static const char *aasimar_male_names[] = {
    "Afriel",       "Hochmael",    "Kakabel",    "Munkar",     "Nephilim",
    "Ongkanon",     "Osmadiel",    "Rampel",     "Yefefiah",   "Zarall",
    0
};

static const char *aasimar_female_names[] = {
    "Aliyah",       "Azriel",      "Hanniah",    "Kasdeja",    "Lahabiel",
    "Maroth",       "Mumiah",      "Nanael",     "Pesagniyah", "Sahaqiel",
    0
};

struct mfnames {
    const char **male;
    const char **female;
};

/* indexing must match races[] in role.c */
static const struct mfnames namelists[] = {
    { human_male_names, human_female_names },
    { elf_male_names, elf_female_names },
    { dwarf_male_names, dwarf_female_names },
    { gnome_male_names, gnome_female_names },
    { orc_male_names, orc_female_names },
    { giant_male_names, giant_female_names },
    { hobbit_male_names, hobbit_female_names },
    { centaur_male_names, centaur_female_names },
    { illithid_male_names, illithid_female_names },
    { tortle_male_names, tortle_female_names },
    { drow_male_names, drow_female_names },
    { draugr_male_names, draugr_female_names },
    { vampire_male_names, vampire_female_names },
    { aasimar_male_names, aasimar_female_names }
};

staticfn void
get_mplname(struct monst *mtmp, char *nam)
{
    char *ttname = get_rnd_tt_name(TRUE); /* record file */
    const char **mp_names;
    int r_id = 0, ncnt;

    if (has_erac(mtmp) && ERAC(mtmp)->r_id >= 0
        && ERAC(mtmp)->r_id < SIZE(namelists))
        r_id = ERAC(mtmp)->r_id;

    mp_names = mtmp->female ? namelists[r_id].female : namelists[r_id].male;

    for (ncnt = 0; mp_names[ncnt]; ncnt++)
        ; /* count the number of names in the list */

    (void) snprintf(nam, PL_PSIZ, "%s the %s",
                    (In_endgame(&u.uz) && ttname != 0)
                        ? ttname : mp_names[rn2(ncnt)],
                    rank_of_mplayer((int) mtmp->m_lev, mtmp,
                                    (boolean) mtmp->female));
}

/* build a player monster's race record: its default attacks, a race
   (forcerace, or a random one the role allows when that is NON_PM), the
   role's traits and, unless noname, a name from that race's list */
void
init_mplayer_erac(struct monst *mtmp, boolean noname, short forcerace)
{
    char nam[PL_PSIZ];
    int race;
    struct erac *rptr;
    int mndx = mtmp->mnum;
    struct permonst *ptr = &mons[mndx];

    newerac(mtmp);
    rptr = ERAC(mtmp);
    /* note: mrace holds the full mhflags word (which can carry more
       than one MH_ bit, e.g. vampires are MH_UNZOMBIE | MH_VAMPIRE), so
       race tests below must be bitwise, never equality */
    rptr->mrace = ptr->mhflags;
    rptr->ralign = ptr->maligntyp;
    memcpy(rptr->mattk, ptr->mattk, sizeof (struct attack) * NATTK);

    /* default player monster attacks.
       [2] slot used for various special
       racial attacks (see mon.c) */
    rptr->mattk[0].aatyp = AT_WEAP;
    rptr->mattk[0].adtyp = AD_PHYS;
    rptr->mattk[0].damn = 1;
    rptr->mattk[0].damd = 6;
    rptr->mattk[1].aatyp = AT_WEAP;
    rptr->mattk[1].adtyp = AD_SAMU;
    rptr->mattk[1].damn = 1;
    rptr->mattk[1].damd = 6;

    race = (forcerace != NON_PM) ? forcerace : m_randrace(mndx);
    /* m_randrace() gives NON_PM when every allowed race is gone, and
       apply_race(NON_PM) would free the record rptr points to */
    if (race != NON_PM)
        apply_race(mtmp, race);

    switch (mndx) {
    case PM_ARCHEOLOGIST:
        /* flags for all archeologists regardless of race */
        rptr->mflags1 |= (M1_TUNNEL | M1_NEEDPICK);
        break;
    case PM_BARBARIAN:
        /* flags for all barbarians regardless of race */
        rptr->mflags3 |= M3_BERSERK;
        mtmp->mintrinsics |= MR_POISON;
        /* vampire only */
        if (rptr->mrace & MH_VAMPIRE)
            rptr->mflags1 |= M1_FLY;
        break;
    case PM_CAVE_DWELLER:
        /* flags for all cavepersons regardless of race */
        /* cavepeople only have a single attack, but it does 2d4 */
        rptr->mattk[0].damn = 2;
        rptr->mattk[0].damd = 4;
        rptr->mattk[0].adtyp = AD_SAMU;
        rptr->mattk[1].aatyp = rptr->mattk[1].adtyp = 0;
        rptr->mattk[1].damn = rptr->mattk[1].damd = 0;
        break;
    case PM_CONVICT:
        /* flags for all convicts regardless of race */
        mtmp->mintrinsics |= MR_POISON;
        /* illithid/vampire only */
        if (rptr->mrace & (MH_ILLITHID | MH_VAMPIRE))
            rptr->mflags1 |= M1_FLY;
        break;
    case PM_DRUID:
        /* flags for all druids regardless of race */
        rptr->mattk[0].adtyp = AD_SAMU;
        rptr->mattk[1].aatyp = AT_MAGC;
        rptr->mattk[1].adtyp = AD_CLRC;
        mtmp->mintrinsics |= MR_SLEEP;
        break;
    case PM_HEALER:
        /* flags for all healers regardless of race */
        rptr->mattk[0].adtyp = AD_SAMU;
        rptr->mattk[1].aatyp = AT_MAGC;
        rptr->mattk[1].adtyp = AD_CLRC;
        mtmp->mintrinsics |= MR_POISON;
        break;
    case PM_INFIDEL:
        /* flags for all infidels regardless of race */
        rptr->mattk[0].adtyp = AD_SAMU;
        if (rptr->mrace & MH_ZOMBIE) {
            rptr->mattk[1].aatyp = AT_CLAW;
            rptr->mattk[1].adtyp = AD_DRCO;
        } else {
            rptr->mattk[1].aatyp = AT_MAGC;
            rptr->mattk[1].adtyp = AD_SPEL;
        }
        /* illithid/vampire only */
        if (rptr->mrace & (MH_ILLITHID | MH_VAMPIRE))
            rptr->mflags1 |= M1_FLY;
        /* all except draugr/vampire */
        if (!(rptr->mrace & (MH_ZOMBIE | MH_VAMPIRE)))
            mtmp->mintrinsics |= MR_FIRE;
        break;
    case PM_KNIGHT:
        if (rptr->mrace & MH_VAMPIRE)
            rptr->mflags1 |= M1_FLY;
        break;
    case PM_MONK:
        /* flags for all monks regardless of race */
        rptr->mattk[0].adtyp = AD_SAMU;
        rptr->mattk[1].aatyp = AT_KICK;
        rptr->mattk[1].adtyp = AD_CLOB;
        /* monks do 1d8 instead of 1d6 */
        rptr->mattk[0].damn = rptr->mattk[1].damn = 1;
        rptr->mattk[0].damd = rptr->mattk[1].damd = 8;
        rptr->mflags1 |= M1_SEE_INVIS;
        mtmp->mintrinsics |= (MR_POISON | MR_SLEEP);
        /* vampire only */
        if (rptr->mrace & MH_VAMPIRE)
            rptr->mflags1 |= M1_FLY;
        break;
    case PM_CLERIC:
        /* flags for all priests regardless of race */
        rptr->mattk[0].adtyp = AD_SAMU;
        rptr->mattk[1].aatyp = AT_MAGC;
        rptr->mattk[1].adtyp = AD_CLRC;
        /* illithid only */
        if (rptr->mrace & MH_ILLITHID)
            rptr->mflags1 |= M1_FLY;
        break;
    case PM_RANGER:
        /* flags for all rangers regardless of race */
        rptr->mflags3 |= M3_ACCURATE;
        break;
    case PM_ROGUE:
        /* flags for all rogues regardless of race */
        rptr->mattk[0].adtyp = AD_SAMU;
        rptr->mattk[1].aatyp = AT_CLAW;
        rptr->mattk[1].adtyp = AD_SITM;
        rptr->mattk[1].damn = rptr->mattk[1].damd = 0;
        rptr->mflags3 |= M3_ACCURATE;
        /* vampire only */
        if (rptr->mrace & MH_VAMPIRE)
            rptr->mflags1 |= M1_FLY;
        break;
    case PM_SAMURAI:
        /* flags for all samurai regardless of race */
        /* samurai do 1d8 instead of 1d6 */
        rptr->mattk[0].damn = rptr->mattk[1].damn = 1;
        rptr->mattk[0].damd = rptr->mattk[1].damd = 8;
        break;
    case PM_TOURIST:
        /* nothing special based on role */
        break;
    case PM_VALKYRIE:
        /* flags for all valkyrie regardless of race */
        /* valkyries do 1d8 instead of 1d6 */
        rptr->mattk[0].damn = rptr->mattk[1].damn = 1;
        rptr->mattk[0].damd = rptr->mattk[1].damd = 8;
        mtmp->mintrinsics |= MR_COLD;
        break;
    case PM_WIZARD:
        /* flags for all wizards regardless of race */
        rptr->mattk[0].adtyp = AD_SAMU;
        rptr->mattk[1].aatyp = AT_MAGC;
        rptr->mattk[1].adtyp = AD_SPEL;
        /* illithid/vampire only */
        if (rptr->mrace & (MH_ILLITHID | MH_VAMPIRE))
            rptr->mflags1 |= M1_FLY;
        break;
    default:
        break;
    }

    if (!noname) {
        get_mplname(mtmp, nam);
        mtmp = christen_monst(mtmp, nam);
        nhUse(mtmp);
    }
}

/* mmflags carries MM_MALE / MM_FEMALE from a level file, so the name and
   rank are drawn for the sex the monster ends up with */
struct monst *
mk_mplayer(struct permonst *ptr, coordxy x, coordxy y, boolean special,
           mmflags_nht mmflags)
{
    struct monst *mtmp;
    boolean ascending = special && (In_endgame(&u.uz) || u.uhave.amulet);
    char nam[PL_PSIZ];

    if (MON_AT(x, y))
        (void) rloc(m_at(x, y), RLOC_ERR|RLOC_NOMSG); /* insurance */

    if ((mtmp = makemon(ptr, x, y,
                        (special ? (MM_NOMSG | MM_NONAME)
                                 : MM_NONAME) | mmflags)) != 0) {
        /* min() evaluates its arguments twice, so roll first */
        int mlev = !special ? rnd(16)
                   : ascending ? rn1(16, 15)
                     : u.ulevel + rn1(4, 4);

        mtmp->m_lev = min(30, mlev);
        mtmp->mhp = mtmp->mhpmax = d((int) mtmp->m_lev, 10)
                                   + (ascending ? (30 + rnd(30)) : 30);
        if (ascending) {
            /* that's why they are "stuck" in the endgame :-) */
            (void) mongets(mtmp, FAKE_AMULET_OF_YENDOR);
        }
        get_mplname(mtmp, nam);
        mtmp = christen_monst(mtmp, nam);
        mtmp->mpeaceful = 0;
        set_malign(mtmp); /* peaceful may have changed again */
        update_monsteed(mtmp); /* the steed follows its rider */
        newsym(mtmp->mx, mtmp->my); /* clear peaceful glyph */

        /* non-mplayer summons (quest leaders wished back by their own
           artifact) keep the gear makemon gave them; role kit for real
           mplayers comes from the makemon inventory tables */
        if (!is_mplayer(ptr))
            return mtmp;

        /* mplayers arriving in Purgatory sometimes control their fall */
        if (on_level(&purgstart_level, &u.uz) && rn2(2)) {
            (void) mongets(mtmp, RIN_TELEPORT_CONTROL);
            m_dowear(mtmp, TRUE);
        }

        if (ascending) {
            if (!rn2(10))
                (void) mongets(mtmp, rn2(3) ? LUCKSTONE : LOADSTONE);

            /* extra ring */
            if (rn2(8) || monsndx(ptr) == PM_WIZARD) {
                int i, ring;

                for (i = 0;
                     i < 2 && (rn2(2) || monsndx(ptr) == PM_WIZARD); i++) {
                    int tryct = 0;

                    do {
                        ring = !rn2(9) ? RIN_INVISIBILITY
                               : !rn2(8) ? RIN_TELEPORT_CONTROL
                                 : !rn2(7) ? RIN_FIRE_RESISTANCE
                                   : !rn2(6) ? RIN_COLD_RESISTANCE
                                     : !rn2(5) ? RIN_SHOCK_RESISTANCE
                                       : !rn2(4) ? RIN_POISON_RESISTANCE
                                         : !rn2(3) ? RIN_INCREASE_ACCURACY
                                           : !rn2(2) ? RIN_INCREASE_DAMAGE
                                             : RIN_PROTECTION;
                    } while (((resists_poison(mtmp)
                               && ring == RIN_POISON_RESISTANCE)
                              || (resists_elec(mtmp)
                                  && ring == RIN_SHOCK_RESISTANCE)
                              || (resists_fire(mtmp)
                                  && ring == RIN_FIRE_RESISTANCE)
                              || (resists_cold(mtmp)
                                  && ring == RIN_COLD_RESISTANCE)
                              || (mtmp->minvis
                                  && ring == RIN_INVISIBILITY))
                             && tryct++ <= 500);
                    if (tryct > 500)
                        ring = RIN_PROTECTION;
                    (void) mongets(mtmp, ring);
                }
                m_dowear(mtmp, TRUE);
            }
        }
    }

    return (mtmp);
}

/* create the indicated number (num) of monster-players,
 * randomly chosen, and in randomly chosen (free) locations
 * on the level
 */
void
create_mplayers(int num, boolean special)
{
    int pm, x, y;
    struct monst fakemon;

    fakemon = cg.zeromonst;
    while (num) {
        int tryct = 0;

        /* roll for character class */
        pm = rn1(PM_WIZARD - PM_ARCHEOLOGIST + 1, PM_ARCHEOLOGIST);
        set_mon_data(&fakemon, &mons[pm]);

        /* roll for an available location */
        do {
            x = rn1(COLNO - 4, 2);
            y = rnd(ROWNO - 2);
        } while (!goodpos(x, y, &fakemon, 0) && tryct++ <= 500);

        /* if pos not found in 500 tries, don't bother to continue */
        if (tryct > 500)
            return;

        (void) mk_mplayer(&mons[pm], (coordxy) x, (coordxy) y, special,
                          NO_MM_FLAGS);
        num--;
    }
}

void
mplayer_talk(struct monst *mtmp)
{
    static const char
        *same_class_msg[3] = {
            "I can't win, and neither will you!",
            "You don't deserve to win!",
            "Mine should be the honor, not yours!",
        },
        *other_class_msg[3] = {
            "The low-life wants to talk, eh?",
            "Fight, scum!",
            "Here is what I have to say!",
        };

    if (mtmp->mpeaceful)
        return; /* will drop to humanoid talk */

    SetVoice(mtmp, 0, 80, 0);
    verbalize("Talk? -- %s", mtmp->data == &mons[gu.urole.mnum]
                                ? same_class_msg[rn2(3)]
                                : other_class_msg[rn2(3)]);
}

/*mplayer.c*/
