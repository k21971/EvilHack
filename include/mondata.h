/* $NHDT-Header: NetHack 5.0 mondata.h 2026/06/20_22:26:43 NetHack-5.0:1.72 $ */
/* Copyright (c) 1989 Mike Threepoint                             */
/* NetHack may be freely redistributed.  See license for details. */

#ifndef MONDATA_H
#define MONDATA_H

/* The macros in here take a permonst * as an argument */

#define monsndx(ptr) ((ptr)->pmidx)

/* monster data with any racial overlay applied; erac carries the racial
   monster index in rmnum, otherwise this is just mon->data */
#define r_data(mon) (&mons[has_erac(mon) ? ERAC(mon)->rmnum : (mon)->mnum])

#define verysmall(ptr) ((ptr)->msize < MZ_SMALL)
#define r_verysmall(mon) (verysmall(r_data(mon)))
#define bigmonst(ptr) ((ptr)->msize >= MZ_LARGE)
#define r_bigmonst(mon) (bigmonst(r_data(mon)))
#define biggermonst(ptr) ((ptr)->msize > (gy.youmonst.data)->msize)
#define r_biggermonst(mon) (biggermonst(r_data(mon)))
/* too small to keep its head above even shallow water, with no way
   to fly or swim clear of it */
#define vs_cantflyorswim(ptr) \
    (verysmall(ptr) && !is_flyer(ptr) && !is_swimmer(ptr) && !amphibious(ptr))

#define pm_resistance(ptr, typ) (((ptr)->mresists & (typ)) != 0)

#define resists_slow(ptr) \
    ((ptr) == &mons[PM_BABY_BLUE_DRAGON] \
     || (ptr) == &mons[PM_BLUE_DRAGON])

/* species-level magic and drain resistance; the instance-level
   resists_magm() and resists_drli() also consult worn gear */
#define resists_mgc(ptr) \
    (dmgtype((ptr), AD_MAGM) || (ptr) == &mons[PM_BABY_GRAY_DRAGON] \
     || (ptr) == &mons[PM_ARCHON] || (ptr) == &mons[PM_ARCHANGEL]   \
     || (ptr) == &mons[PM_AASIMAR] || dmgtype((ptr), AD_RBRE)) /* Tiamat */

#define resists_drain(ptr) \
    (is_undead(ptr) || is_demon(ptr)                            \
     || is_were(ptr) || is_blight(ptr)                          \
     || (ptr) == &mons[PM_DEATH] || (ptr) == &mons[PM_CERBERUS] \
     || (ptr) == &mons[PM_BABY_SHADOW_DRAGON]                   \
     || (ptr) == &mons[PM_SHADOW_DRAGON]                        \
     || (ptr) == &mons[PM_OZZY]                                 \
     || (ptr) == &mons[PM_BOURBON]                              \
     || (ptr) == &mons[PM_KATHRYN_THE_ICE_QUEEN]                \
     || (ptr) == &mons[PM_KATHRYN_THE_ENCHANTRESS])

/* unique monsters, monsters that covet the Amulet, and various
   other creatures can't be tamed */
#define non_tameable(ptr) \
    (unique_corpstat(ptr) || ((ptr)->mflags3 & M3_WANTSARTI)              \
     || (ptr) == &mons[PM_BEHOLDER] || (ptr) == &mons[PM_FELL_BEAST]      \
     || (ptr) == &mons[PM_MAGICAL_EYE]                                    \
     || (ptr) == &mons[PM_ELDER_MINOTAUR]                                 \
     || (ptr) == &mons[PM_PALE_HORSE] || (ptr) == &mons[PM_WHITE_HORSE]   \
     || (ptr) == &mons[PM_BLACK_HORSE] || (ptr) == &mons[PM_SNOW_GOLEM]   \
     || (ptr) == &mons[PM_ALHOON] || (ptr) == &mons[PM_NEOTHELID]         \
     || (ptr) == &mons[PM_SHAMBLING_HORROR]                               \
     || (ptr) == &mons[PM_ARCHANGEL]                                      \
     || (ptr) == &mons[PM_CELESTIAL_DRAGON]                               \
     || (ptr) == &mons[PM_GULTHIAS_TREE]                                  \
     || (ptr) == &mons[PM_BABY_CELESTIAL_DRAGON])

#define immune_poisongas(ptr) ((ptr) == &mons[PM_HEZROU]        \
                               || (ptr) == &mons[PM_VROCK])

#define ptr_resists_sick(ptr) \
    ((ptr)->mlet == S_FUNGUS || nonliving(ptr)                            \
     || is_ent(ptr) || is_plant(ptr)                                      \
     || is_angel(ptr) || is_demon(ptr) || is_rider(ptr)                   \
     || (ptr) == &mons[PM_BABY_GREEN_DRAGON]                              \
     || (ptr) == &mons[PM_GREEN_DRAGON]                                   \
     || (ptr) == &mons[PM_GIANT_LEECH]                                    \
     || (ptr) == &mons[PM_GIANT_COCKROACH]                                \
     || (ptr) == &mons[PM_LOCUST]                                         \
     || (ptr) == &mons[PM_KATHRYN_THE_ICE_QUEEN]                          \
     || (ptr) == &mons[PM_KATHRYN_THE_ENCHANTRESS]                        \
     || (ptr) == &mons[PM_CONVICT]                                        \
     || (ptr) == &mons[PM_AIR_ELEMENTAL]                                  \
     || (ptr) == &mons[PM_EARTH_ELEMENTAL]                                \
     || (ptr) == &mons[PM_FIRE_ELEMENTAL]                                 \
     || (ptr) == &mons[PM_WATER_ELEMENTAL])

#define resists_sick(mon) \
    (ptr_resists_sick((mon)->data)                                       \
     || (has_erac(mon) ? ptr_resists_sick(&mons[ERAC(mon)->rmnum]) : 0))

#define resists_lycan(ptr) (is_undead(ptr))

#define resists_stun(ptr) \
    ((ptr) == &mons[PM_BABY_SHIMMERING_DRAGON] \
     || (ptr) == &mons[PM_SHIMMERING_DRAGON])

/* like resists_stun() but also honors a skeletal dragon's fixed stun
   breath; use at per-instance gates (resists_stun() stays for
   type-level checks) */
#define mon_resists_stun(mon) \
    (resists_stun((mon)->data) \
     || ((mon)->data == &mons[PM_SKELETAL_DRAGON] \
         && (mon)->mbreathtyp == AD_STUN))

#define is_jumper(ptr) \
    ((ptr) == &mons[PM_JUMPING_SPIDER] || (ptr) == &mons[PM_ZRUTY]           \
     || (ptr) == &mons[PM_GIANT_CENTIPEDE] || (ptr) == &mons[PM_CAVE_LIZARD] \
     || (ptr) == &mons[PM_LARGE_CAVE_LIZARD])
#define is_flyer(ptr) (((ptr)->mflags1 & M1_FLY) != 0L)
/* humanoid shape with big wings (flight blocked by most body armor);
   PM_AASIMAR is gated player-side by u_big_wings() on its racial flight,
   which lies dormant while polymorphed */
#define big_wings(ptr) \
    ((ptr) == &mons[PM_WINGED_GARGOYLE] || (ptr) == &mons[PM_DEMON]     \
     || (ptr) == &mons[PM_AMOROUS_DEMON]                                \
     || (ptr) == &mons[PM_HORNED_DEVIL] || (ptr) == &mons[PM_ERINYS]    \
     || (ptr) == &mons[PM_VROCK] || (ptr) == &mons[PM_PIT_FIEND]        \
     || (ptr) == &mons[PM_BALROG] || (ptr) == &mons[PM_ANGEL]           \
     || (ptr) == &mons[PM_ARCHANGEL] || (ptr) == &mons[PM_ARCHON]       \
     || (ptr) == &mons[PM_LUCIFER] || (ptr) == &mons[PM_AASIMAR])
#define is_floater(ptr) \
    ((ptr)->mlet == S_EYE                               \
     || (ptr)->mlet == S_LIGHT || (ptr)->mlet == S_ORB)
/* clinger: piercers, mimics, wumpus -- generally don't fall down holes */
#define is_clinger(ptr) (((ptr)->mflags1 & M1_CLING) != 0L)
#define grounded(ptr) (!is_flyer(ptr) && !is_floater(ptr) \
                       && (!is_clinger(ptr) || !has_ceiling(&u.uz)))
#define is_swimmer(ptr) (((ptr)->mflags1 & M1_SWIM) != 0L)
#define breathless(ptr) (((ptr)->mflags1 & M1_BREATHLESS) != 0L)
#define amphibious(ptr) (((ptr)->mflags1 & M1_AMPHIBIOUS) != 0L)
/* monster that is in or underwater */
#define mon_underwater(mon) \
    (is_swimmer((mon)->data) && is_pool((mon)->mx, (mon)->my))
#define cant_drown(ptr) (is_swimmer(ptr) || amphibious(ptr) || breathless(ptr))
/* monster that belongs in the water: eels plus anything that cannot drown;
   the same set as S_EEL || amphibious || is_swimmer would be with an
   amphibious() that also covers M1_BREATHLESS */
#define M_IN_WATER(ptr) ((ptr)->mlet == S_EEL || cant_drown(ptr))
#define passes_walls(ptr) (((ptr)->mflags1 & M1_WALLWALK) != 0L)
#define amorphous(ptr) (((ptr)->mflags1 & M1_AMORPHOUS) != 0L)
#define noncorporeal(ptr) ((ptr)->mlet == S_GHOST)
#define tunnels(ptr) (((ptr)->mflags1 & M1_TUNNEL) != 0L)
#define racial_tunnels(mon) \
    ((has_erac(mon) && (ERAC(mon)->mflags1 & M1_TUNNEL)) \
     || tunnels((mon)->data))
#define needspick(ptr) (((ptr)->mflags1 & M1_NEEDPICK) != 0L)
#define racial_needspick(mon) \
    ((has_erac(mon) && (ERAC(mon)->mflags1 & M1_NEEDPICK)) \
     || needspick((mon)->data))
/* hides_under() requires an object at the location in order to hide */
#define hides_under(ptr) (((ptr)->mflags1 & M1_CONCEAL) != 0L)
/* is_hider() is True for mimics but when hiding they appear as something
   else rather than become mon->mundetected, so use is_hider() with care */
#define is_hider(ptr) (((ptr)->mflags1 & M1_HIDE) != 0L)
/* piercers cling to the ceiling; lurkers above are hiders but they fly
   so aren't classified as clingers; unfortunately mimics are classified
   as both hiders and clingers but have nothing to do with ceilings;
   wumpuses (not wumpi :-) cling but aren't hiders */
#define ceiling_hider(ptr) \
    (is_hider(ptr) && ((is_clinger(ptr) && (ptr)->mlet != S_MIMIC) \
                       || is_flyer(ptr))) /* lurker above */
#define haseyes(ptr) (((ptr)->mflags1 & M1_NOEYES) == 0L)
/* used to decide whether plural applies so no need for 'more than 2' */
#define eyecount(ptr) \
    (!haseyes(ptr) ? 0                                                     \
     : ((ptr) == &mons[PM_CYCLOPS] || (ptr) == &mons[PM_FLOATING_EYE]) ? 1 \
       : 2)
#define nohands(ptr) (((ptr)->mflags1 & M1_NOHANDS) != 0L)
#define nolimbs(ptr) (((ptr)->mflags1 & M1_NOLIMBS) == M1_NOLIMBS)
#define notake(ptr) (((ptr)->mflags1 & M1_NOTAKE) != 0L)
#define has_head(ptr) (((ptr)->mflags1 & M1_NOHEAD) == 0L)
#define has_horns(ptr) (num_horns(ptr) > 0)
#define has_antlers(ptr) ((ptr) == &mons[PM_STAG])
#define is_whirly(ptr) \
    ((ptr)->mlet == S_VORTEX || (ptr) == &mons[PM_AIR_ELEMENTAL])
#define flaming(ptr) \
    ((ptr) == &mons[PM_FIRE_VORTEX] || (ptr) == &mons[PM_FLAMING_SPHERE]   \
     || (ptr) == &mons[PM_FIRE_ELEMENTAL] || (ptr) == &mons[PM_SALAMANDER] \
     || (ptr) == &mons[PM_LAVA_DEMON] || (ptr) == &mons[PM_LAVA_GREMLIN]   \
     || (ptr) == &mons[PM_BALROG] || (ptr) == &mons[PM_MEPHISTOPHELES]     \
     || (ptr) == &mons[PM_ORB_OF_FIRE])
#define is_silent(ptr) ((ptr)->msound == MS_SILENT)
#define unsolid(ptr) (((ptr)->mflags1 & M1_UNSOLID) != 0L)
#define mindless(ptr) (((ptr)->mflags1 & M1_MINDLESS) != 0L)
#define humanoid(ptr) (((ptr)->mflags1 & M1_HUMANOID) != 0L)
#define is_animal(ptr) (((ptr)->mflags1 & M1_ANIMAL) != 0L)
#define slithy(ptr) (((ptr)->mflags1 & M1_SLITHY) != 0L)
/* has_bark() covers the ents and the blights; it is defined further
   down this file, which is fine because macros resolve at the use site */
#define is_wooden(ptr) ((ptr) == &mons[PM_WOOD_GOLEM] || has_bark(ptr))
#define thick_skinned(ptr) (((ptr)->mflags1 & M1_THICK_HIDE) != 0L)
#define hug_throttles(ptr) ((ptr) == &mons[PM_ROPE_GOLEM])
#define digests(ptr) \
    (dmgtype_fromattack((ptr), AD_DGST, AT_ENGL) != 0) /* purple w*/
/* 5.0's enfolding trappers; EvilHack's trappers digest, so nothing
   matches for now, and its own AD_WRAP engulfers (water elemental, sea
   dragon, gelatinous cube, creeping mound) speak as ordinary engulfers */
#define enfolds(ptr) \
    ((ptr)->mlet == S_TRAPPER                                           \
     && dmgtype_fromattack((ptr), AD_WRAP, AT_ENGL) != 0) /* 't' */
#define slimeproof(ptr) \
    ((ptr) == &mons[PM_GREEN_SLIME] || flaming(ptr) || noncorporeal(ptr))
#define lays_eggs(ptr) (((ptr)->mflags1 & M1_OVIPAROUS) != 0L)
#define eggs_in_water(ptr) \
    (lays_eggs(ptr) && (ptr)->mlet == S_EEL && is_swimmer(ptr))
#define regenerates(ptr) (((ptr)->mflags1 & M1_REGEN) != 0L)
#define perceives(ptr) (((ptr)->mflags1 & M1_SEE_INVIS) != 0L)
#define racial_perceives(mon) \
    ((has_erac(mon) && (ERAC(mon)->mflags1 & M1_SEE_INVIS)) \
     || perceives((mon)->data))
#define can_teleport(ptr) (((ptr)->mflags1 & M1_TPORT) != 0L)
#define control_teleport(ptr) (((ptr)->mflags1 & M1_TPORT_CNTRL) != 0L)
#define telepathic(ptr)                                                \
    ((ptr) == &mons[PM_FLOATING_EYE] || (ptr) == &mons[PM_MIND_FLAYER] \
     || (ptr) == &mons[PM_MASTER_MIND_FLAYER]                          \
     || (ptr) == &mons[PM_GOBLIN_SHAMAN] || (ptr) == &mons[PM_KOBOLD_SHAMAN] \
     || (ptr) == &mons[PM_ORC_SHAMAN] || (ptr) == &mons[PM_HILL_GIANT_SHAMAN] \
     || (ptr) == &mons[PM_ELVEN_WIZARD] || (ptr) == &mons[PM_GNOMISH_WIZARD] \
     || (ptr) == &mons[PM_ALHOON] || (ptr) == &mons[PM_ILLITHID]       \
     || (ptr) == &mons[PM_GNOLL_CLERIC] || (ptr) == &mons[PM_NEOTHELID] \
     || (ptr) == &mons[PM_TORTLE_SHAMAN] || (ptr) == &mons[PM_DROW_MAGE] \
     || (ptr) == &mons[PM_DROW_CLERIC])
/* telepathy from the monster's own form or race, or acquired
   as an intrinsic or from worn gear */
#define has_telepathy(mon) \
    (telepathic(r_data(mon)) \
     || (mon_resistancebits(mon) & MR2_TELEPATHY) != 0)
/* displacement from worn gear; is_displaced() covers the species */
#define has_displacement(mon) \
    ((mon_resistancebits(mon) & MR2_DISPLACED) != 0)
#define can_jump(mon) \
    ((mon_resistancebits(mon) & MR2_JUMPING) != 0)
#define can_levitate(mon) \
    ((mon_resistancebits(mon) & MR2_LEVITATE) != 0)
#define can_fly(mon) \
    ((mon_resistancebits(mon) & MR2_FLY) != 0)
/* flies or floats, by nature, worn gear or a spell; clinging, which
   grounded() and m_in_air() also count, is not included */
#define mon_airborne(mon) \
    (is_flyer((mon)->data) || is_floater((mon)->data) \
     || can_fly(mon) || can_levitate(mon))
/* a monster carried by the flying or floating steed it rides, as the
   hero's steed carries the hero (the Flying macro's steed term) */
#define mon_steed_airborne(mon) \
    (has_erid(mon) && ERID(mon)->mon_steed                          \
     && !DEADMONSTER(ERID(mon)->mon_steed)                          \
     && mon_airborne(ERID(mon)->mon_steed))
#define can_wwalk(mon) \
    ((mon_resistancebits(mon) & MR2_WATERWALK) != 0)
#define has_claws(ptr) \
    (is_gnoll(ptr)                                                       \
     || (is_illithid(ptr)                                                \
         && !((ptr) == &mons[PM_MIND_FLAYER_LARVA]                       \
              || (ptr) == &mons[PM_NEOTHELID]))                          \
     || (ptr)->mlet == S_COCKATRICE || (ptr)->mlet == S_FELINE           \
     || (ptr)->mlet == S_GREMLIN || (ptr)->mlet == S_IMP                 \
     || (ptr)->mlet == S_MIMIC || (ptr)->mlet == S_SPIDER                \
     || (ptr)->mlet == S_ENT || (ptr)->mlet == S_BAT                     \
     || (ptr)->mlet == S_DRAGON || (ptr)->mlet == S_JABBERWOCK           \
     || (ptr)->mlet == S_RUSTMONST || (ptr)->mlet == S_TROLL             \
     || (ptr)->mlet == S_UMBER || (ptr)->mlet == S_YETI                  \
     || ((ptr)->mlet == S_DEMON && (ptr) != &mons[PM_AMOROUS_DEMON])     \
     || (ptr)->mlet == S_LIZARD || (ptr)->mlet == S_DOG                  \
     || is_blight(ptr) || (ptr) == &mons[PM_DIRE_WOLVERINE]              \
     || (ptr) == &mons[PM_WOLVERINE] || (ptr) == &mons[PM_HONEY_BADGER]  \
     || (ptr) == &mons[PM_GRIZZLY_BEAR] || (ptr) == &mons[PM_CAVE_BEAR])
#define has_claws_undead(ptr) \
    ((ptr)->mlet == S_MUMMY || (ptr)->mlet == S_ZOMBIE      \
     || (ptr)->mlet == S_WRAITH || (ptr)->mlet == S_VAMPIRE \
     || (ptr)->mlet == S_SKELETON)
#define is_armed(ptr) attacktype(ptr, AT_WEAP)
#define can_sting(ptr) attacktype(ptr, AT_STNG)
#define acidic(ptr) (((ptr)->mflags1 & M1_ACID) != 0L)
#define poisonous(ptr) (((ptr)->mflags1 & M1_POIS) != 0L)
#define carnivorous(ptr) (((ptr)->mflags1 & M1_CARNIVORE) != 0L)
#define herbivorous(ptr) (((ptr)->mflags1 & M1_HERBIVORE) != 0L)
#define metallivorous(ptr) (((ptr)->mflags1 & M1_METALLIVORE) != 0L)
#define inediate(ptr) (((ptr)->mflags1 & (M1_CARNIVORE | M1_HERBIVORE \
                                          | M1_METALLIVORE)) == 0L)
#define polyok(ptr) (((ptr)->mflags2 & M2_NOPOLY) == 0L)
#define is_shapeshifter(ptr) (((ptr)->mflags2 & M2_SHAPESHIFTER) != 0L)
#define is_undead(ptr) (((ptr)->mhflags & MH_UNDEAD) != 0L)
#define is_were(ptr) (((ptr)->mhflags & MH_WERE) != 0L)
#define is_elf(ptr) (((ptr)->mhflags & MH_ELF) != 0L)
#define is_dwarf(ptr) (((ptr)->mhflags & MH_DWARF) != 0L)
#define is_gnome(ptr) (((ptr)->mhflags & MH_GNOME) != 0L)
#define is_orc(ptr) (((ptr)->mhflags & MH_ORC) != 0L)
#define is_drow(ptr) (((ptr)->mhflags & MH_DROW) != 0L)
#define is_human(ptr) (((ptr)->mhflags & MH_HUMAN) != 0L)
#define is_hobbit(ptr) (((ptr)->mhflags & MH_HOBBIT) != 0L)
#define is_centaur(ptr) (((ptr)->mhflags & MH_CENTAUR) != 0L)
#define is_illithid(ptr) (((ptr)->mhflags & MH_ILLITHID) != 0L)
#define is_tortle(ptr) (((ptr)->mhflags & MH_TORTLE) != 0L)
#define is_gnoll(ptr) (((ptr)->mhflags & MH_GNOLL) != 0L)
#define your_race(ptr) (((ptr)->mhflags & gu.urace.selfmask) != 0L)

/* race checks that honor the erac racial overlay (and, for the hero,
   the unpolymorphed character race) */
#define mon_has_race(mon, rflag) \
    ((has_erac(mon) ? (ERAC(mon)->mrace & (rflag)) \
                    : ((mon)->data->mhflags & (rflag))) \
     || ((mon) == &gy.youmonst && !Upolyd \
         && (gu.urace.selfmask & (rflag))))
#define racial_elf(mon) mon_has_race(mon, MH_ELF)
#define racial_dwarf(mon) mon_has_race(mon, MH_DWARF)
#define racial_gnome(mon) mon_has_race(mon, MH_GNOME)
#define racial_orc(mon) mon_has_race(mon, MH_ORC)
#define racial_human(mon) mon_has_race(mon, MH_HUMAN)
#define racial_hobbit(mon) mon_has_race(mon, MH_HOBBIT)
#define racial_giant(mon) mon_has_race(mon, MH_GIANT)
#define racial_centaur(mon) mon_has_race(mon, MH_CENTAUR)
#define racial_illithid(mon) mon_has_race(mon, MH_ILLITHID)
#define racial_tortle(mon) mon_has_race(mon, MH_TORTLE)
#define racial_drow(mon) mon_has_race(mon, MH_DROW)
#define is_zombie(ptr) (((ptr)->mhflags & MH_ZOMBIE) != 0L)
#define racial_zombie(mon) mon_has_race(mon, MH_ZOMBIE)
#define can_become_zombie(ptr) \
    ((ptr)->mlet == S_KOBOLD || (ptr)->mlet == S_GIANT   \
     || (ptr)->mlet == S_HUMAN || (ptr)->mlet == S_KOP   \
     || ((ptr)->mlet == S_HUMANOID && !is_illithid(ptr)) \
     || (ptr)->mlet == S_GNOME || (ptr)->mlet == S_ORC)
/* Kathryn, in either form, is never a mind flayer larva's host */
#define can_become_flayer(ptr) \
    (!nonliving(ptr) && (ptr) != &mons[PM_KATHRYN_THE_ICE_QUEEN] \
     && (ptr) != &mons[PM_KATHRYN_THE_ENCHANTRESS]               \
     && ((ptr)->mlet == S_HUMAN || (ptr)->mlet == S_KOP          \
         || ((ptr)->mlet == S_HUMANOID && !is_illithid(ptr))     \
         || (ptr)->mlet == S_GNOME || (ptr)->mlet == S_ORC       \
         || (ptr)->mlet == S_GIANT))
#define is_skeletal_animal(ptr) \
    ((ptr) == &mons[PM_SMALL_SKELETAL_HOUND]    \
     || (ptr) == &mons[PM_SKELETAL_HOUND]       \
     || (ptr) == &mons[PM_LARGE_SKELETAL_HOUND] \
     || (ptr) == &mons[PM_SKELETAL_PONY]        \
     || (ptr) == &mons[PM_SKELETAL_HORSE]       \
     || (ptr) == &mons[PM_SKELETAL_WARHORSE]    \
     || (ptr) == &mons[PM_SKELETAL_DRAGON])
#define is_vampire(ptr) (((ptr)->mhflags & MH_VAMPIRE) != 0L)
#define racial_vampire(mon) mon_has_race(mon, MH_VAMPIRE)
#define is_aasimar(ptr) (((ptr)->mhflags & MH_AASIMAR) != 0L)
#define racial_aasimar(mon) mon_has_race(mon, MH_AASIMAR)
#define racial_match(mon) mon_has_race(mon, gu.urace.selfmask)
#define is_bat(ptr)                                         \
    ((ptr) == &mons[PM_BAT] || (ptr) == &mons[PM_GIANT_BAT] \
     || (ptr) == &mons[PM_VAMPIRE_BAT])
#define is_bird(ptr) ((ptr)->mlet == S_BAT && !is_bat(ptr))
#define is_blight(ptr) \
    ((ptr) == &mons[PM_TWIG_BLIGHT]       \
     || (ptr) == &mons[PM_TREE_BLIGHT]    \
     || (ptr) == &mons[PM_NEEDLE_BLIGHT]  \
     || (ptr) == &mons[PM_GULTHIAS_TREE])
/* deliberately excludes the petrified ent, which has stone, not bark */
#define has_bark(ptr) \
    (is_blight(ptr) || (ptr) == &mons[PM_ENT] \
     || (ptr) == &mons[PM_ELDER_ENT])
#define is_nymph(ptr) \
    ((ptr)->mlet == S_NYMPH && !is_satyr(ptr))
#define is_rogue(ptr) \
    ((ptr) == &mons[PM_ROGUE] \
     || (ptr) == &mons[PM_HOBBIT_PICKPOCKET] || (ptr) == &mons[PM_GOLLUM])
#define is_pseudodragon(ptr) \
    ((ptr) == &mons[PM_PSEUDODRAGON]             \
     || (ptr) == &mons[PM_ELDER_PSEUDODRAGON]    \
     || (ptr) == &mons[PM_ANCIENT_PSEUDODRAGON])
#define is_hawk(ptr) \
    ((ptr) == &mons[PM_HAWK]           \
     || (ptr) == &mons[PM_LARGE_HAWK]  \
     || (ptr) == &mons[PM_GIANT_HAWK])
#define has_beak(ptr) \
    (is_bird(ptr) || (ptr) == &mons[PM_TENGU] \
     || (ptr) == &mons[PM_VROCK]              \
     || (ptr) == &mons[PM_BABY_OWLBEAR]       \
     || (ptr) == &mons[PM_OWLBEAR]            \
     || (ptr) == &mons[PM_FELL_BEAST])
#define is_rat(ptr) \
    ((ptr) == &mons[PM_SEWER_RAT] || (ptr) == &mons[PM_GIANT_RAT]       \
     || (ptr) == &mons[PM_RABID_RAT] || (ptr) == &mons[PM_ENORMOUS_RAT] \
     || (ptr) == &mons[PM_RODENT_OF_UNUSUAL_SIZE])
/* Ice Queen branch defines */
#define is_iceq_only(ptr) \
    ((ptr) == &mons[PM_SNOW_GOLEM] || (ptr) == &mons[PM_WOOLLY_MAMMOTH]        \
     || (ptr) == &mons[PM_SABER_TOOTHED_TIGER] || (ptr) == &mons[PM_ICE_NYMPH] \
     || (ptr) == &mons[PM_FROST_SALAMANDER] || (ptr) == &mons[PM_REVENANT])
/* water, sewage and lava freeze under these as they walk; see
   has_cold_feet() and maybe_freeze_underfoot() */
#define freeze_step(ptr) \
    ((ptr) == &mons[PM_SNOW_GOLEM] || (ptr) == &mons[PM_FROST_SALAMANDER] \
     || (ptr) == &mons[PM_ABOMINABLE_SNOWMAN])
#define likes_iceq(ptr) \
    ((ptr) == &mons[PM_SNOW_GOLEM] || (ptr) == &mons[PM_OWLBEAR]                  \
     || (ptr) == &mons[PM_WOLF] || (ptr) == &mons[PM_WOLF_CUB]                    \
     || (ptr) == &mons[PM_WINTER_WOLF_CUB] || (ptr) == &mons[PM_WINTER_WOLF]      \
     || (ptr) == &mons[PM_WARG] || (ptr) == &mons[PM_FREEZING_SPHERE]             \
     || (ptr) == &mons[PM_LYNX] || (ptr) == &mons[PM_BLUE_JELLY]                  \
     || (ptr) == &mons[PM_GOBLIN_OUTRIDER] || (ptr) == &mons[PM_GOBLIN_CAPTAIN]   \
     || (ptr) == &mons[PM_MASTODON] || (ptr) == &mons[PM_WOOLLY_MAMMOTH]          \
     || (ptr) == &mons[PM_ICE_VORTEX] || (ptr) == &mons[PM_MOUNTAIN_CENTAUR]      \
     || (ptr) == &mons[PM_BABY_WHITE_DRAGON] || (ptr) == &mons[PM_WHITE_DRAGON]   \
     || (ptr) == &mons[PM_BABY_SILVER_DRAGON] || (ptr) == &mons[PM_SILVER_DRAGON] \
     || (ptr) == &mons[PM_BROWN_MOLD] || (ptr) == &mons[PM_FROST_GIANT]           \
     || (ptr) == &mons[PM_ICE_TROLL] || (ptr) == &mons[PM_YETI]                   \
     || (ptr) == &mons[PM_SASQUATCH] || (ptr) == &mons[PM_SABER_TOOTHED_TIGER]    \
     || (ptr) == &mons[PM_FROST_SALAMANDER] || (ptr) == &mons[PM_ICE_NYMPH]       \
     || (ptr) == &mons[PM_REVENANT] || (ptr) == &mons[PM_BABY_OWLBEAR]            \
     || (ptr) == &mons[PM_HUMAN_ZOMBIE] || (ptr) == &mons[PM_GIANT_ZOMBIE]        \
     || (ptr) == &mons[PM_LICH] || (ptr) == &mons[PM_CAVE_BEAR]                   \
     || (ptr) == &mons[PM_WOLVERINE] || (ptr) == &mons[PM_DIRE_WOLVERINE]         \
     || (ptr) == &mons[PM_WEREWOLF])
/* Goblin Town branch defines */
#define likes_gtown(ptr) \
    ((ptr)->mlet == S_ORC || (ptr)->mlet == S_KOBOLD || is_rat(ptr))
/* Purgatory defines */
#define likes_purg(ptr) \
    ((ptr)->mlet == S_DRAGON || (ptr)->mlet == S_NYMPH                 \
     || (ptr)->mlet == S_UNICORN || (ptr)->mlet == S_CENTAUR           \
     || (ptr)->mlet == S_JABBERWOCK || (ptr)->mlet == S_ENT            \
     || ((ptr) >= &mons[PM_ARCHEOLOGIST] && (ptr) <= &mons[PM_WIZARD]) \
     || (ptr) == &mons[PM_SPECTRE] || (ptr) == &mons[PM_GHOST]         \
     || (ptr)->mlet == S_PLANT)
#define is_skeleton(ptr) ((ptr)->mlet == S_SKELETON)
#define is_bone_monster(ptr) \
    ((ptr) == &mons[PM_BONE_DEVIL] || is_skeleton(ptr))
#define is_giant(ptr) (((ptr)->mhflags & MH_GIANT) != 0L)
#define is_troll(ptr) (((ptr)->mhflags & MH_TROLL) != 0L)
#define is_spider(ptr) (((ptr)->mhflags & MH_SPIDER) != 0L)
#define is_ogre(ptr) (((ptr)->mhflags & MH_OGRE) != 0L)
#define is_dragon(ptr) (((ptr)->mhflags & MH_DRAGON) != 0L)
#define is_jabberwock(ptr) (((ptr)->mhflags & MH_JABBERWOCK) != 0L)
#define is_wraith(ptr) (((ptr)->mhflags & MH_WRAITH) != 0L)
#define is_ent(ptr) ((ptr)->mlet == S_ENT)
#define is_true_ent(ptr)                  \
    ((ptr) == &mons[PM_ENT]               \
     || (ptr) == &mons[PM_ELDER_ENT]      \
     || (ptr) == &mons[PM_PETRIFIED_ENT])
#define is_plant(ptr) ((ptr)->mlet == S_PLANT)
#define is_satyr(ptr) ((ptr) == &mons[PM_SATYR])
#define is_golem(ptr) ((ptr)->mlet == S_GOLEM)
#define is_domestic(ptr) (((ptr)->mflags2 & M2_DOMESTIC) != 0L)
#define is_angel(ptr) (((ptr)->mhflags & MH_ANGEL) != 0L)
#define is_demon(ptr) (((ptr)->mhflags & MH_DEMON) != 0L)
/* is_vampshifter(mon) is handled explicitly at call sites */
#define immune_death_magic(ptr) \
    (dmgtype((ptr), AD_DETH)                                   \
     || nonliving(ptr) || is_angel(ptr) || is_demon(ptr)       \
     || (ptr)->msound == MS_LEADER || (ptr) == &mons[PM_DEATH] \
     || (ptr) == &mons[PM_CERBERUS]                            \
     || (ptr) == &mons[PM_BABY_CELESTIAL_DRAGON]               \
     || (ptr) == &mons[PM_CELESTIAL_DRAGON])
#define is_mercenary(ptr) (((ptr)->mflags2 & M2_MERC) != 0L)
#define is_male(ptr) (((ptr)->mflags2 & M2_MALE) != 0L)
#define is_female(ptr) (((ptr)->mflags2 & M2_FEMALE) != 0L)
#define is_neuter(ptr) (((ptr)->mflags2 & M2_NEUTER) != 0L)
#define is_wanderer(ptr) (((ptr)->mflags2 & M2_WANDER) != 0L)
#define always_hostile(ptr) (((ptr)->mflags2 & M2_HOSTILE) != 0L)
#define always_peaceful(ptr) (((ptr)->mflags2 & M2_PEACEFUL) != 0L)
#define race_hostile(ptr) (((ptr)->mhflags & gu.urace.hatemask) != 0L)
#define race_peaceful(ptr) (((ptr)->mhflags & gu.urace.lovemask) != 0L)
#define erac_race_hostile(mon) \
    (((has_erac(mon) ? ERAC(mon)->mrace : (mon)->data->mhflags) \
     & gu.urace.hatemask) != 0L)
#define erac_race_peaceful(mon) \
    (((has_erac(mon) ? ERAC(mon)->mrace : (mon)->data->mhflags) \
     & gu.urace.lovemask) != 0L)
#define extra_nasty(ptr) (((ptr)->mflags2 & M2_NASTY) != 0L)
#define strongmonst(ptr) (((ptr)->mflags2 & M2_STRONG) != 0L)
#define can_breathe(ptr) attacktype(ptr, AT_BREA)
/* a form that can't hold a weapon at all */
#define form_cantwield(ptr) \
    (nohands(ptr) || verysmall(ptr) || is_ent(ptr) || is_plant(ptr))
/* only ever applied to the hero, so the shell check is safe here; a
   tortle can't take up a weapon inside the shell, but keeps hold of the
   one already in hand (see drop_weapon()) */
#define cantwield(ptr) (form_cantwield(ptr) || Hidinshell)
/* Does this type of monster have multiple weapon attacks?  If so,
   hero poly'd into this form can use two-weapon combat.  It used
   to just check mattk[1] and assume mattk[0], which was suitable
   for mons[] at the time but somewhat fragile.  This is more robust
   without going to the extreme of checking all six slots. */
#define could_twoweap(ptr) \
    ((  ((ptr)->mattk[0].aatyp == AT_WEAP)              \
      + ((ptr)->mattk[1].aatyp == AT_WEAP)              \
      + ((ptr)->mattk[2].aatyp == AT_WEAP)  ) > 1)
#define cantweararm(mon) (breakarm(mon) || sliparm(mon))
#define throws_rocks(ptr) (((ptr)->mflags2 & M2_ROCKTHROW) != 0L)
#define racial_throws_rocks(mon) \
    ((has_erac(mon) && (ERAC(mon)->mflags2 & M2_ROCKTHROW)) \
     || throws_rocks((mon)->data) \
     || ((mon) == &gy.youmonst && !Upolyd && Race_if(PM_GIANT)))
#define type_is_pname(ptr) (((ptr)->mflags2 & M2_PNAME) != 0L)
#define is_lord(ptr) (((ptr)->mflags2 & M2_LORD) != 0L)
#define is_prince(ptr) (((ptr)->mflags2 & M2_PRINCE) != 0L)
#define is_ndemon(ptr) \
    (is_demon(ptr) && (((ptr)->mflags2 & (M2_LORD | M2_PRINCE)) == 0L))
#define is_dlord(ptr) (is_demon(ptr) && is_lord(ptr))
#define is_dprince(ptr) (is_demon(ptr) && is_prince(ptr))
#define is_minion(ptr) (((ptr)->mflags2 & M2_MINION) != 0L)
#define likes_gold(ptr) (((ptr)->mflags2 & M2_GREEDY) != 0L)
#define likes_gems(ptr) (((ptr)->mflags2 & M2_JEWELS) != 0L)
#define likes_objs(ptr) (((ptr)->mflags2 & M2_COLLECT) != 0L || is_armed(ptr))
#define likes_magic(ptr) (((ptr)->mflags2 & M2_MAGIC) != 0L)
/* every spider is at home in a web: the true spiders, driders, Lolth */
#define webmaker(ptr) (is_spider(ptr))
#define is_unicorn(ptr) ((ptr)->mlet == S_UNICORN && likes_gems(ptr))
#define is_cavelizard(ptr) \
    ((ptr) == &mons[PM_CAVE_LIZARD] || (ptr) == &mons[PM_LARGE_CAVE_LIZARD])
#define is_longworm(ptr)                                                   \
    (((ptr) == &mons[PM_BABY_LONG_WORM]) || ((ptr) == &mons[PM_LONG_WORM]) \
     || ((ptr) == &mons[PM_LONG_WORM_TAIL]))
#define is_covetous(ptr) (((ptr)->mflags3 & M3_COVETOUS))
#define is_accurate(ptr) \
    (((ptr)->mflags3 & M3_ACCURATE) \
     || ((ptr) == gy.youmonst.data && !Upolyd && Race_if(PM_CENTAUR)))
#define infravision(ptr) (((ptr)->mflags3 & M3_INFRAVISION))
#define infravisible(ptr) (((ptr)->mflags3 & M3_INFRAVISIBLE))
#define ultravision(ptr) (((ptr)->mflags3 & M3_ULTRAVISION))
#define is_displacer(ptr) (((ptr)->mflags3 & M3_DISPLACES) != 0L)
#define is_displaced(ptr) \
    ((ptr) == &mons[PM_SHIMMERING_DRAGON]         \
     || (ptr) == &mons[PM_BABY_SHIMMERING_DRAGON] \
     || (ptr) == &mons[PM_DISPLACER_BEAST])
#define is_mplayer(ptr) \
    (((ptr) >= &mons[PM_ARCHEOLOGIST]) && ((ptr) <= &mons[PM_WIZARD]))
#define is_watch(ptr) \
    ((ptr) == &mons[PM_WATCHMAN] || (ptr) == &mons[PM_WATCH_CAPTAIN])
#define is_priest(ptr) \
    ((ptr) == &mons[PM_CLERIC] || (ptr) == &mons[PM_HIGH_PRIEST]        \
     || (ptr) == &mons[PM_ARCH_PRIEST] || (ptr) == &mons[PM_ACOLYTE]    \
     || (ptr) == &mons[PM_ALIGNED_PRIEST])
#define is_stationary(ptr) (((ptr)->mflags3 & M3_STATIONARY) != 0)
#define is_skittish(ptr) (((ptr)->mflags3 & M3_SKITTISH) != 0)
#define is_berserker(ptr) (((ptr)->mflags3 & M3_BERSERK) != 0)
/* monsters not technically killed, but defeated instead */
#define is_defeated(ptr) \
    ((ptr) == &mons[PM_KATHRYN_THE_ICE_QUEEN]                  \
     || (ptr) == &mons[PM_BOURBON] || (ptr) == &mons[PM_OZZY])
#define is_racialmon(ptr) (is_mplayer(ptr) || is_mercenary(ptr))
/* monsters makemon() affiliates with a deity, which follows their race
   when they have one (only a racial ^G gives them one) */
#define is_holy_warrior(ptr) \
    ((ptr) == &mons[PM_PALADIN] || (ptr) == &mons[PM_TEMPLAR]          \
     || (ptr) == &mons[PM_CHAMPION] || (ptr) == &mons[PM_AGENT])
/* NON_PM-safe lookup into mons[] for corpsenm/rmnum-derived indices.
   Falls back to PM_HUMAN on corruption so a corrupt index degrades to
   human semantics rather than crashing on &mons[-1] pointer-formation
   UB. Use as safe_mons(X).field or &safe_mons(X). Macro argument is
   evaluated twice; pass side-effect-free expressions only */
#define safe_mons(mnum) \
    (mons[((mnum) >= LOW_PM && (mnum) < NUMMONS) ? (mnum) : PM_HUMAN])
/* corpsenm-form NON_PM-safe wrapper around touch_petrifies();
   prevents pointer-formation UB when corpsenm == NON_PM (-1) */
#define safe_touch_petrifies(mnum) \
    ((mnum) != NON_PM && touch_petrifies(&mons[mnum]))
#define is_rider(ptr)                                      \
    ((ptr) == &mons[PM_DEATH] || (ptr) == &mons[PM_FAMINE] \
     || (ptr) == &mons[PM_PESTILENCE])
#define is_support(ptr) \
    ((ptr) == &mons[PM_GNOLL_CLERIC] || (ptr) == &mons[PM_KOBOLD_SHAMAN] \
     || (ptr) == &mons[PM_GOBLIN_SHAMAN] || (ptr) == &mons[PM_ORC_SHAMAN] \
     || (ptr) == &mons[PM_HILL_GIANT_SHAMAN]                              \
     || (ptr) == &mons[PM_DROW_CLERIC] || (ptr) == &mons[PM_TORTLE_SHAMAN])
/* placeholder monsters are the level-0 G_NOGEN race archetypes (the
   corpsenm of racial corpses via undead_to_corpse() and the racial
   machinery's mons[] anchors); none is ever randomly generated, chosen
   by mkclass() or taken as a polymorph form */
#define is_placeholder(ptr) \
    ((ptr) == &mons[PM_ORC] || (ptr) == &mons[PM_GIANT]         \
     || (ptr) == &mons[PM_ELF] || (ptr) == &mons[PM_HUMAN]      \
     || (ptr) == &mons[PM_CENTAUR] || (ptr) == &mons[PM_DEMON]  \
     || (ptr) == &mons[PM_DWARF] || (ptr) == &mons[PM_GNOME]    \
     || (ptr) == &mons[PM_ILLITHID] || (ptr) == &mons[PM_NYMPH] \
     || (ptr) == &mons[PM_DROW] || (ptr) == &mons[PM_AASIMAR]   \
     || (ptr) == &mons[PM_DRAUGR] || (ptr) == &mons[PM_VAMPIRE] \
     || (ptr) == &mons[PM_TORTLE])
/* return TRUE if the monster tends to revive */
#define is_reviver(ptr) (is_rider(ptr) || (ptr)->mlet == S_TROLL)
/* monsters whose corpses and statues need special handling;
   note that high priests and the Wizard of Yendor are flagged
   as unique even though they really aren't; that's ok here */
#define unique_corpstat(ptr) (((ptr)->geno & G_UNIQ) != 0)

/* monsters that cannot be genocided until Vecna has been destroyed */
#define no_geno_vecna(ptr) (((ptr)->geno & G_VECNA) != 0)

/* monsters that cannot be genocided until Vlad the Impaler has been
   destroyed */
#define no_geno_vlad(ptr) (((ptr)->geno & G_VLAD) != 0)

/* monsters that cannot be genocided until Tal'Gath has been destroyed */
#define no_geno_talgath(ptr) (((ptr)->geno & G_TALG) != 0)

/* this returns the light's range, or 0 if none; if we add more light-emitting
   monsters, we'll likely have to add a new light range field to mons[].
   shadow dragon types emit darkness instead of light, see do_light_sources()
   in light.c */
#define emits_light(ptr)                                          \
    (((ptr)->mlet == S_LIGHT || (ptr) == &mons[PM_FLAMING_SPHERE] \
      || (ptr) == &mons[PM_ORB_OF_FIRE]                           \
      || (ptr) == &mons[PM_SHOCKING_SPHERE]                       \
      || (ptr) == &mons[PM_FIRE_VORTEX])                          \
         ? 1                                                      \
         : ((ptr) == &mons[PM_FIRE_ELEMENTAL]                     \
            || (ptr) == &mons[PM_BABY_GOLD_DRAGON]                \
            || (ptr) == &mons[PM_BABY_SHADOW_DRAGON])             \
           ? 2                                                    \
           : ((ptr) == &mons[PM_LUCIFER]                          \
              || (ptr) == &mons[PM_GOLD_DRAGON]                   \
              || (ptr) == &mons[PM_SHADOW_DRAGON]                 \
              || (ptr) == &mons[PM_TIAMAT])                       \
             ? 3 : 0)
    /* [Note: the light ranges above were reduced to 1 for performance,
     *  otherwise screen updating on the plane of fire slowed to a crawl.
     *  Note too: that was with 1990s hardware and before fumarole smoke
     *  blocking line of sight was added, so might no longer be necessary.] */
#define likes_lava(ptr) \
    ((ptr) == &mons[PM_FIRE_ELEMENTAL] || (ptr) == &mons[PM_SALAMANDER]   \
     || (ptr) == &mons[PM_LAVA_DEMON] || (ptr) == &mons[PM_LAVA_GREMLIN])
#define pm_invisible(ptr) \
    ((ptr) == &mons[PM_STALKER] || (ptr) == &mons[PM_BLACK_LIGHT])

/* could probably add more */
#define likes_fire(ptr)                                                  \
    ((ptr) == &mons[PM_FIRE_VORTEX] || (ptr) == &mons[PM_FLAMING_SPHERE] \
     || (ptr) == &mons[PM_ORB_OF_FIRE] || likes_lava(ptr))

#define touch_petrifies(ptr) \
    ((ptr) == &mons[PM_COCKATRICE] || (ptr) == &mons[PM_CHICKATRICE] \
     || (ptr) == &mons[PM_BASILISK])
/* Medusa doesn't pass touch_petrifies() but does petrify if eaten */
#define flesh_petrifies(pm) (touch_petrifies(pm) || (pm) == &mons[PM_MEDUSA])

/* missiles made of rocks don't harm these: xorns and earth elementals
   (but not ghosts and shades because that would impact all missile use
   and also require an exception for blessed rocks/gems/boulders) */
#define passes_rocks(ptr) (passes_walls(ptr) && !unsolid(ptr))

#define is_mind_flayer(ptr) \
    ((ptr) == &mons[PM_MIND_FLAYER] || (ptr) == &mons[PM_MASTER_MIND_FLAYER] \
     || (ptr) == &mons[PM_ALHOON])

#define hates_light(ptr) \
    ((ptr) == &mons[PM_GREMLIN] || is_drow(ptr) \
     || (ptr) == &mons[PM_BABY_SHADOW_DRAGON]   \
     || (ptr) == &mons[PM_SHADOW_DRAGON])

/* used to vary a few messages */
#define weirdnonliving(ptr) \
    (is_golem(ptr) || (ptr)->mlet == S_VORTEX || (ptr)->mlet == S_ORB)
#define nonliving(ptr) \
    (is_undead(ptr) || (ptr) == &mons[PM_MANES] || weirdnonliving(ptr))

/* no corpse (ie, blank scrolls) if killed by fire; special case instakill  */
#define completelyburns(ptr) \
    ((ptr) == &mons[PM_PAPER_GOLEM] || (ptr) == &mons[PM_STRAW_GOLEM])
#define completelyrots(ptr) \
    ((ptr) == &mons[PM_WOOD_GOLEM] || (ptr) == &mons[PM_LEATHER_GOLEM])
#define completelyrusts(ptr) ((ptr) == &mons[PM_IRON_GOLEM])

/* instantly extinguished by a significant water attack
   (sea dragon breath, monster geyser spell) */
#define completelydoused(ptr) \
    ((ptr) == &mons[PM_FLAMING_SPHERE]     \
     || (ptr) == &mons[PM_ORB_OF_FIRE]     \
     || (ptr) == &mons[PM_FIRE_VORTEX]     \
     || (ptr) == &mons[PM_FIRE_ELEMENTAL])

/* monster can mount and ride another monster */
#define mon_can_ride(mon) \
    (!(mon)->mtame && (mon) != u.ustuck && !(mon)->mpeaceful                 \
     && !(mon)->mtrapped && humanoid((mon)->data) && !is_zombie((mon)->data) \
     && !r_bigmonst(mon) && !is_animal((mon)->data) && !is_were((mon)->data) \
     && (mon)->data->mlet != S_MUMMY && (mon)->data->mlet != S_LIZARD        \
     && !r_verysmall(mon) && !is_shapeshifter((mon)->data)                   \
     && (mon)->mcanmove && !(mon)->msleeping && (mon)->cham == NON_PM        \
     && !unsolid((mon)->data) && !((mon)->mstrategy & STRAT_WAITFORU)        \
     && !is_covetous((mon)->data) && !is_skeleton((mon)->data)               \
     && !is_ent((mon)->data) && !is_plant((mon)->data))

/* monster can be ridden by another monster */
#define mon_can_be_ridden(mon) \
    (can_saddle(mon) && !DEADMONSTER(mon) && !is_covetous((mon)->data)       \
     && !(mon)->mtame && (mon) != u.ustuck && !(mon)->mpeaceful              \
     && !(mon)->mtrapped && (mon)->mcanmove && !(mon)->msleeping             \
     && !is_shapeshifter((mon)->data) && !is_were((mon)->data)               \
     && !(mon)->isshk && (mon)->cham == NON_PM                               \
     && !((mon)->mstrategy & STRAT_WAITFORU))

/* macros for various monsters affected by specific types of damage */
#define can_vaporize(ptr) \
    ((ptr) == &mons[PM_WATER_ELEMENTAL] || (ptr) == &mons[PM_ICE_VORTEX]     \
     || (ptr) == &mons[PM_BABY_SEA_DRAGON] || (ptr) == &mons[PM_SEA_DRAGON])

#define can_freeze(ptr) \
    ((ptr) == &mons[PM_WATER_ELEMENTAL]                                      \
     || (ptr) == &mons[PM_BABY_SEA_DRAGON] || (ptr) == &mons[PM_SEA_DRAGON])

#define can_corrode(ptr) \
    ((ptr) == &mons[PM_IRON_GOLEM] || (ptr) == &mons[PM_IRON_PIERCER])

/* a body made almost entirely of water: its blows rust what they
   strike and it flows through iron bars rather than eating them */
#define is_watery(ptr) \
    ((ptr) == &mons[PM_WATER_ELEMENTAL]                                      \
     || (ptr) == &mons[PM_BABY_SEA_DRAGON] || (ptr) == &mons[PM_SEA_DRAGON])

/* various monsters move faster underwater vs on land */
#define is_fast_underwater(ptr) \
    (is_tortle(ptr) || (ptr) == &mons[PM_WATER_TROLL]                        \
     || (ptr) == &mons[PM_GIANT_TURTLE] || (ptr) == &mons[PM_BABY_CROCODILE] \
     || (ptr) == &mons[PM_CROCODILE] || (ptr) == &mons[PM_GIANT_CROCODILE]   \
     || (ptr) == &mons[PM_BABY_SEA_DRAGON] || (ptr) == &mons[PM_SEA_DRAGON])

/* Used for conduct with corpses, tins, and digestion attacks */
/* G_NOCORPSE monsters might still be swallowed as a purple worm */
/* Maybe someday this could be in mflags... */
#define vegan(ptr)                                                 \
    ((ptr)->mlet == S_BLOB || (ptr)->mlet == S_JELLY               \
     || (ptr)->mlet == S_FUNGUS || (ptr)->mlet == S_VORTEX         \
     || (ptr)->mlet == S_LIGHT || (ptr)->mlet == S_PLANT           \
     || ((ptr)->mlet == S_ELEMENTAL && (ptr) != &mons[PM_STALKER]) \
     || ((ptr)->mlet == S_ENT && (ptr) != &mons[PM_PETRIFIED_ENT]) \
     || ((ptr)->mlet == S_GOLEM && (ptr) != &mons[PM_FLESH_GOLEM]  \
         && (ptr) != &mons[PM_LEATHER_GOLEM]) || noncorporeal(ptr))
#define vegetarian(ptr) \
    (vegan(ptr)         \
     || ((ptr)->mlet == S_PUDDING && (ptr) != &mons[PM_BLACK_PUDDING]))
/* creatures with blood a vampire hero can drain */
#define has_blood(ptr) \
    (!vegetarian(ptr) && (!is_undead(ptr) || is_vampire(ptr))       \
     && ((ptr)->mlet != S_GOLEM || (ptr) == &mons[PM_FLESH_GOLEM]))

/* woodland animals and plants */
#define is_woodland_creature(ptr) \
    ((is_plant(ptr) && !is_blight(ptr)) || is_bird(ptr)                    \
     || is_pseudodragon(ptr) || is_unicorn(ptr) || is_cavelizard(ptr)      \
     || (ptr) == &mons[PM_LICHEN] || (ptr) == &mons[PM_FOX]                \
     || (ptr) == &mons[PM_WOLF] || (ptr) == &mons[PM_WINTER_WOLF_CUB]      \
     || (ptr) == &mons[PM_WINTER_WOLF] || (ptr) == &mons[PM_LYNX]          \
     || (ptr) == &mons[PM_GRIZZLY_BEAR] || (ptr) == &mons[PM_CAVE_BEAR]    \
     || (ptr) == &mons[PM_WOLVERINE] || (ptr) == &mons[PM_DIRE_WOLVERINE]  \
     || (ptr) == &mons[PM_TIGER] || (ptr) == &mons[PM_SABER_TOOTHED_TIGER] \
     || (ptr) == &mons[PM_WOODCHUCK] || (ptr) == &mons[PM_HONEY_BADGER]    \
     || (ptr) == &mons[PM_DEER] || (ptr) == &mons[PM_STAG]                 \
     || (ptr) == &mons[PM_GARTER_SNAKE] || (ptr) == &mons[PM_SNAKE]        \
     || (ptr) == &mons[PM_NEWT] || (ptr) == &mons[PM_LIZARD]               \
     || (ptr) == &mons[PM_GIANT_BEETLE] || (ptr) == &mons[PM_ROTHE]        \
     || (ptr) == &mons[PM_CENTIPEDE] || (ptr) == &mons[PM_GIANT_CENTIPEDE] \
     || (ptr) == &mons[PM_PEGASUS] || (ptr) == &mons[PM_GREATER_PEGASUS]   \
     || (ptr) == &mons[PM_COBRA] || (ptr) == &mons[PM_GIANT_ANACONDA]      \
     || (ptr) == &mons[PM_WOLF_CUB])

/* woodland beings */
#define is_woodland_being(ptr) \
    (is_nymph(ptr) || is_satyr(ptr) || is_true_ent(ptr)   \
     || is_hobbit(ptr) || is_elf(ptr) || is_centaur(ptr))

#define has_trunk(ptr) \
    ((ptr) == &mons[PM_MUMAK] || (ptr) == &mons[PM_MASTODON] \
     || (ptr) == &mons[PM_WOOLLY_MAMMOTH])
#define is_quadruped(ptr) ((ptr)->mlet == S_QUADRUPED)

/* grazers; will crop a patch of grass down to bare floor */
#define can_eat_grass(ptr) \
    (((ptr)->mlet == S_UNICORN && !is_undead(ptr)) \
     || has_trunk(ptr) || (ptr) == &mons[PM_ROTHE] \
     || (ptr) == &mons[PM_TITANOTHERE]             \
     || (ptr) == &mons[PM_BALUCHITHERIUM]          \
     || (ptr) == &mons[PM_WOODCHUCK]               \
     || (ptr) == &mons[PM_GIANT_TURTLE]            \
     || (ptr) == &mons[PM_CREEPING_MOUND]          \
     || (ptr) == &mons[PM_GELATINOUS_CUBE])

#define corpse_eater(ptr)                    \
    (ptr == &mons[PM_PURPLE_WORM]            \
     || ptr == &mons[PM_BABY_PURPLE_WORM]    \
     || ptr == &mons[PM_GHOUL]               \
     || ptr == &mons[PM_PIRANHA])

/* monkeys are tamable via bananas but not pacifiable via food,
   otherwise their theft attack could be nullified too easily;
   dogs and cats can be tamed by anything they like to eat and are
   pacified by any other food;
   horses can be tamed by always-veggy food or lichen corpses but
   not tamed or pacified by other corpses or tins of veggy critters;
   convict heroes can also befriend rats;
   druid heroes can also befriend hawks;
   drow heroes can also befriend spiders and cave lizards;
   vampire heroes can also befriend wargs, wolves, and wolf cubs;
   cave dweller heroes can also befriend saber-toothed tigers */
#define befriend_with_obj(ptr, obj) \
    (((ptr) == &mons[PM_MONKEY] || (ptr) == &mons[PM_APE])               \
     ? (obj)->otyp == BANANA                                             \
     : ((is_domestic(ptr)                                                \
         || (is_rat(ptr) && Role_if(PM_CONVICT))                         \
         || (is_hawk(ptr) && Role_if(PM_DRUID))                          \
         || (((is_spider(ptr) && (ptr) != &mons[PM_DRIDER])              \
              || is_cavelizard(ptr)) && Race_if(PM_DROW))                \
         || ((ptr) == &mons[PM_WARG]                                     \
             && (Race_if(PM_ORC) || Race_if(PM_VAMPIRE)))                \
         || ((ptr) == &mons[PM_WOLF] && Race_if(PM_VAMPIRE))             \
         || ((ptr) == &mons[PM_WOLF_CUB] && Race_if(PM_VAMPIRE))         \
         || ((ptr) == &mons[PM_SABER_TOOTHED_TIGER]                      \
             && Role_if(PM_CAVE_DWELLER)))                               \
        && (obj)->oclass == FOOD_CLASS                                   \
        && ((ptr)->mlet != S_UNICORN                                     \
            || (obj)->material == VEGGY                                  \
            || ((obj)->otyp == CORPSE && (obj)->corpsenm == PM_LICHEN))))

#ifdef PMNAME_MACROS
#define pmname(ptr,g) ((((g) == MALE || (g) == FEMALE) && (ptr)->pmnames[g]) \
                        ? (ptr)->pmnames[g] : (ptr)->pmnames[NEUTRAL])
#endif
#define monsym(ptr) (def_monsyms[(int) (ptr)->mlet].sym)

/* jello-like creatures flollop rather than wince */
#define can_flollop(ptr) \
    ((ptr)->mlet == S_BLOB || (ptr)->mlet == S_JELLY \
     || (ptr)->mlet == S_PUDDING)

/* valid Druid #wildshape forms */
#define druid_form_A(mndx) \
    ((mons[mndx].mflags2 & M2_DRUID_FORM_A) != 0L)
#define druid_form_B(mndx) \
    ((mons[mndx].mflags2 & M2_DRUID_FORM_B) != 0L)
#define druid_form_C(mndx) \
    ((mons[mndx].mflags2 & M2_DRUID_FORM_C) != 0L)
#define druid_form_D(mndx) \
    ((mons[mndx].mflags2 & M2_DRUID_FORM_D) != 0L)

#define all_druid_forms(mndx) \
    (((mons[mndx].mflags2 & M2_DRUID_FORM_A) != 0L)     \
     || ((mons[mndx].mflags2 & M2_DRUID_FORM_B) != 0L)  \
     || ((mons[mndx].mflags2 & M2_DRUID_FORM_C) != 0L)  \
     || ((mons[mndx].mflags2 & M2_DRUID_FORM_D) != 0L))

/* valid vampire race #shapechange forms */
#define all_vampire_forms(mndx) \
    ((mons[mndx].mflags2 & M2_VAMPIRE_FORM) != 0L)

/* Noise that a monster makes when engaged in combat. Assume that vocalizations
 * account for some noise, so monsters capable of vocalizing make more.
 * This gets used as an argument to wake_nearto, which expects a squared value,
 * so we square the result. */
#define combat_noise(ptr) \
    ((ptr)->msound ? ((ptr)->msize * 2 + 1) * ((ptr)->msize * 2 + 1) \
                   : ((ptr)->msize + 1) * ((ptr)->msize + 1))

#endif /* MONDATA_H */
