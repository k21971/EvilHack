# EvilHack -> NetHack 5.0: Removed Upstream Behavior

Companion to `doc/PORT_50_TRACKER.md`. This file lists the NetHack 5.0
features and behaviors that the `evilhack-50` branch has removed (or
replaced with master's shape), plus removals the maintainer has asked
for but that have not been implemented yet. The tracker stays the
source of truth for each slice's evidence; this file is the index.

Compiled 2026-10-17 from a full sweep of the tracker (Dashboard,
Phases 0-7, Decisions log) and the rulings memory. Headline items
spot-checked in source the same day: `STASIS`, `PARANOID_TRAP`,
`mwandexp` / `buzz_force_miss` and `special_throne_effect` are absent
from `src/` and `include/`; the mysterious force sits under `#if 0`
in `goto_level()`; the wish livelog has no `, got "<object>"` tail.

Maintenance: when a slice removes a 5.0 behavior, add a line under
section 2; when a planned item lands, move it from section 1 to
section 2 with its BUG ids and commit. Statuses: `[ ]` planned (no
code yet), `[x]` removed (landed), `[r]` reversed (5.0 kept after
all), `[?]` open ruling.

## 1. Planned removals (maintainer requests, 2026-10-17)

Nothing is planned at present. The six items asked for on 2026-10-17
(scopes ruled via AskUserQuestion that day; 1.4, 1.6 and 1.3's food
death-drops on 2026-10-18) have all landed and moved to section 2:
1.6 (section 2.5), 1.4 (section 2.3), 1.3 (sections 2.5 and 2.3),
1.2 (section 2.3), 1.1 (section 2.1) and 1.5 (section 2.1).

Order ruled 2026-12-06 (session 378), by weight in play: 1.4, 1.3,
1.2, 1.1, 1.5 (all done).

### 1.1 moved to section 2.1 (landed, session 382)

The maintainer also mentioned terrain and monsters when asking for
this one; the trace found no terrain or real-monster equivalent, only
monsters posing as these items. Re-check if a terrain or monster case
turns up in play.

### 1.2 moved to section 2.3 (landed, session 381)

### 1.3 moved to sections 2.5 and 2.3 (landed, session 380)

The census of the rest of upstream's 2023-12-02 early-game series,
which this item asked for at slice time, is under 2.3 with the
food death-drops.

### 1.4 moved to section 2.3 (landed, session 378)

### 1.5 moved to section 2.1 (landed, session 383)

## 2. Removed so far (landed)

All landed unless noted. BUG ids and commits as recorded in the
tracker; sNNN = port session.

### 2.1 Whole features, items and options

- [x] **Mysterious force**: the hero's Gehennom climb and the
  carrier's MUSE_UPSTAIRS trip, plus 5.0's decaying `mysteryforce`
  and its Infidel exemption. An Amulet carrier's own teleports are
  always refused (5.0: 2 in 3) (s140, BUG-1924..1929, f37a4fc10;
  master ad34e781a / f6063dcd8).
- [x] **Wand of stasis**: declined 2026-07-12. The `stasis_until`
  machinery is left dormant. Its side effect, covetous monsters exempt
  from no-teleport levels via `noteleport_level()`, was dropped too
  (s153, BUG-1985/1986, 0f66f9596; upstream 07fc4904c).
- [x] **paranoid_confirmation:trap**: both questions (trap and gas
  cloud), the 'trap' / 'move-trap' values, PARANOID_TRAP and
  `immune_to_trap()` (s237, BUG-2410, ac60731fc).
- [x] **First attack-wand zap always misses**: mwandexp,
  buzz_force_miss, `dobuzz()` forcemiss (s223, BUG-2330, 8d1bbbaa4;
  upstream 4d043a6f9).
- [x] **Worn-gear inventory shield**: 99% / 90% item protection from
  worn resistance sources, its ^X lines and the disn_prot arm (s147,
  BUG-1950, 6ace2e519; upstream 9942b65df + 7ca995199).
- [x] **Vlad's throne `special_throne_effect()`** (s161, BUG-2038,
  8bfa2121b; upstream 3fd30c4ec).
- [x] **ESC or empty answer at the wish prompt giving a random
  object**: now "Really forfeit this wish?" (s161, BUG-2033,
  8bfa2121b).
- [x] **Dragon scale mail objects**: declined 2026-07-12, superseded
  by EvilHack scale fusion; wishes redirect to scales.
- [x] **Monster bag rummaging** (MUSE_BAG / `mloot_container()`)
  (2026-08-27, 0ed4ae627).
- [x] **Plain-quarterstaff spellcasting bonus** (s165, BUG-2058,
  5f0fcc31a; upstream 780d30eca).
- [x] **Cloaks surviving an armor-bursting polymorph**: upstream
  ceaffcbd4 declined (s157, BUG-1997, dc3b7a129).
- [x] **Paranoid swim on by default with a silent refusal**: master's
  "Really enter...?" with a decline penalty, off by default (ruled
  s184, landed s234, BUG-2398, b6310f0e4; master 2c50b94ab).
- [x] **Paranoid quit on a plain 'y'**: master's typed "yes" default
  (s237, BUG-2411, ac60731fc; master 367af1633). Upstream's q at that
  question (0f22720ca) isn't taken either: Esc counts as q (s430).
- [x] **Permanent invisibility / see invisible** from potion, wand,
  fountain, throne and stalker corpse; 5.0's permchance; the cursed
  potion's strip; 5.0's magic-trap fates -> master's `domagictrap()`
  (s195, BUG-2203..2213, 911c03a78).
- [x] **Promptless area fireball / cone of cold**: master's "Cast
  advanced spell?" prompt with a decline refund (BUG-1638, c29302d7f).
- [x] **Catching thrown items** narrowed: only a Skilled+ Monk or
  Samurai with both hands empty; 5.0's any-free-hand catch and the
  Rogue bonus are gone (s172, BUG-2100, c1e2b1189).
- [x] **Queen ant eggs**: queen ants no longer lay eggs (beyond
  master, maintainer request) (s162, BUG-2040..2049, 4715c6077).
- [x] **First-touch Amulet wish** (`u.uevent.amulet_wish`; a Hardfought
  server patch, not vanilla 5.0): deleted, the bit left dormant
  (2026-07-22).
- [x] **wizweight**, wizard-only, with its ", N aum)" merge into the
  last parenthesis: master's invweight for every player, the weight
  always its own " (N aum)"; 5.0's removal of glob weights from shop
  prices (296548852) reverted (s249, BUG-2484..2486; master
  90c12021c).
- [x] **Small purses weightless for encumbrance**: 5.0's 90aded364
  gave 1..49 coins 1 aum in weight() only; inv_weight() and pickup's
  lift math now count it too (ruled s250, BUG-2493, 34b404ad1;
  beyond master, which counts 0 everywhere).
- [x] **Traditional identify re-asking on ESC**: ESC at "What kinds
  of thing do you want to identify?" now goes to the identify menu,
  so a hangup can no longer spin there (s250, BUG-2499, 34b404ad1;
  master 8966b35a7).
- [x] **A lone 'A' rejected in the drop and container category
  menus**: accepted when `autoall_menu` is on, where it leads to the
  item menu with everything selected; 5.0's "No relevant items
  selected." stays with the option off (ruled s329, BUG-3108,
  c9b8b4087).
- [x] **Upstream's GitHub workflow** (.github/workflows/build.yml,
  arrived with catch-up 4): dropped - it builds vanilla's hints and
  runs ./nethack; its Lua syntax check runs from evilhack-cpp.yml
  (ruled s352, 680e87a08, e86232f95).
- [x] **The tile tools' warning on a misnamed tile**: an error now,
  as on 0.9.3 - tile2x11, tile2bmp and the other tools that read the
  tile text files stop at a tile whose name does not match the
  monster, object or terrain list, and at a file that ends early.
  With it went vanilla's nine spare tile slots for names it has
  commented out (Cerberus, beholder, the shimmering dragons, vorpal
  jabberwock, vampire mage, Charon, Goblin King, shimmering dragon
  scales): all nine are real in EvilHack (ruled s371, BUG-3532 /
  3533, 843aaa4ba, 6a513800c).
- [x] **Generic-object display** (planned item 1.1; upstream
  85c908cb0 + 52a44b325): a potion, a gem or a spellbook not yet seen
  up close was drawn as a grey per-class placeholder and took its own
  look and colour only within about two squares. Every object now
  shows its own glyph and colour at any distance, as on 0.9.3: on the
  map, on a pile top, under object detection, and when a monster
  poses as one. `obj_is_generic()` and `generic_obj_to_glyph()` are
  gone; `map_object()` and the two fake mimic objects are vanilla's
  shape again (BUG-1862's lines in display.c and detect.c went with
  the glyph). Two parts stayed by ruling and are in section 3: the 17
  placeholder entries, unused, and the walk-by marking.
  `M_AP_F_DKNOWN` stayed as well: it is 0.9.3's and vanilla's bit,
  read by farlook, not something the display added. A monster's look
  is now marked the way a real object is, by a walk-by or a close
  farlook, whatever it poses as (BUG-3567). `distant_name()` is
  untouched: from afar farlook says "potion" until the object has
  been seen up close. A new upstream user of either deleted macro
  fails to build at a catch-up; upstream edits to the removed hunks
  conflict - keep the branch's side (ruled 2026-10-17 and
  2026-12-07, s382, BUG-3566, dbe8f4f18).
- [x] **Hitpointbar blink and dashes at critical HP** (planned item
  1.5; upstream 7da370d74, and e9c21a560 for the Amiga and the
  classic Mac): at critical HP the tty and curses bar blinked and
  the title's trailing space pairs turned into " -"; the Amiga and
  the classic Mac, which cannot blink, drew the dashes. The bar is
  0.9.3's again in all four: the filled part inverse in the HP
  colour, the rest plain, at any HP. `repad_with_dashes()` and the
  four critical-HP flags are gone, and nothing calls
  `critically_low_hp(TRUE)` any more (the function is vanilla's and
  stays for prayer and for the rule that follows). Kept by ruling:
  5.0's opt-in `criticalhp` status-hilite rule (df2799faf, e.g.
  `hilite_status:hitpoints/criticalhp/red&bold`), which still gives
  the bar its colour. The planned entry had two things wrong.
  0.9.3's curses bar never used the HP rule's attribute:
  `curs_HPbar()` draws with a fixed inverse there too, so the
  Guidebook's "video attributes ... ignored in favor of inverse"
  sentence holds and stays, and only the blink sentence went. And
  `repad_with_dashes()` had two more callers by the time of the
  slice: the Amiga and classic Mac status code came with the
  2026-10-29 catch-up (37559c359), after the entry was written.
  The same upstream commit had also moved the bar's colour and
  inverse into the title field's own slot, in tty and later the
  Amiga, so a status update of the title alone (a Priest putting on
  an amulet of change) left the bar plain until HP next changed.
  tty's bar code is 0.9.3's lines again, with its own `hpbar_color`
  and a fixed inverse, and the Amiga has its own `stat_hpbar_color`
  (BUG-3569, vanilla's, ruled 2026-12-07). A new upstream caller of
  `repad_with_dashes()` fails to build at a catch-up; upstream
  edits to the removed hunks or to tty's bar code conflict - keep
  the branch's side (ruled 2026-10-17 for tty and curses,
  2026-12-07 for the Amiga and the classic Mac, s383, BUG-3568,
  1f030be6f).
- [x] Altar colours as a build option (USE_GENERAL_ALTAR_COLORS,
  set only by a hints file's compiler flags, so that a build without
  it draws lawful, neutral and chaotic altars all gray) -> defined
  in include/config.h for every build: lawful white, neutral gray,
  chaotic black, as 0.9.3 draws them everywhere. The two server
  hints files still pass the flag, as vanilla's do; config.h's
  define is inside `#ifndef` (ruled s404, BUG-3681, 71427ff28).
- [x] **#saveoptions**: compiled out in every build, as upstream does
  since 5.0.1 (SAVECONFIG in include/config.h, off). The code and the
  branch's own fixes to it stay; defining SAVECONFIG brings it back
  (ruled s414, the 5.0.1 merge).

### 2.2 Monster AI

- [x] Keep-away arms: ranged hang-back (BUG-1947), aklys preferred
  range (BUG-1948), polearm stand-off (BUG-1949) (s146, 654aaea2d /
  500e50988).
- [x] Resistance memory gates: gazers stop after a seen resist
  (BUG-1945; upstream 0a3d02b9d); `dochug()` ranged memory (BUG-1946;
  upstream 9a42d7090) (s145, a8988bd19); breath and spell casters
  stop after a seen reflection or resist (s136).
- [x] Covetous: the Gehennom demon court freezing covetous warps;
  5.0's distance harass (idling 4 turns in 5) -> master's pursuit
  (ruled s161, landed s169, BUG-2081..2087, 0547e1f4e).
- [x] Tengu-only random blink -> master's TELEPORT-property blink and
  `decide_to_teleport()` (s139, BUG-1920..1923, 349aa59b5).
- [x] Amulet carriers standing to fight and the HP gate on their
  escapes -> master 72134de80 (BUG-1934..1940, ff2ee33d4 / 69e3c6f3f).
- [x] Ungated pick-up-in-passing in postmov (s144, BUG-1942..1944,
  cb16d5cfe; upstream 6c9700ab2).
- [x] Jabberwocks generated asleep (s171, BUG-2098, 34ed5ca2a).
- [x] Vampire-bat form permanently stunned (s135, BUG-1895, 408713be5).
- [x] Monster-on-monster theft taking the first eligible item; now
  random (s159, BUG-2024, 0612d2a42).
- [x] Any swimmer attacking a submerged hero from dry land -> master's
  rule: only a monster that is in the water attacks one who is under
  it (s329, BUG-3097, 8bc94ee80; master 442a2ac22).
- [x] Salamanders roaming off lava -> master's `wantlava`: one beside
  lava goes in and stays, as an eel does with water; the frost
  salamander likewise with ice (s329, BUG-3107, dbbbbc605;
  master c839aa4a1, 113aae435).
- [x] A giant-, centaur- or tortle-race monster sized by its base
  form (a soldier is human-sized) -> by its race: as a pet it "won't
  fit through" a tight diagonal swap between rock or wall (s330,
  BUG-3112, 0d366453d; master 1e835fae5), and it does not walk
  that diagonal either (ruled s330, BUG-3118, 0d366453d; beyond
  master, whose walking test reads the base form).
- [x] A zombie moaning 1 time in 10 when the hero's zap or boomerang
  reaches it (5.0 moved dochug()'s roll into m_respond()) -> every
  time; 1 in 10 on its own turns (s330, BUG-3116, 1fda3c886;
  master's m_respond()).
- [x] Warning: the weakest zombies (base level 0-3) never shown, a
  beholder shown by its level -> every hostile zombie in range warns
  as at least a 1, a beholder as a 5 (s330, BUG-3114, 3115,
  1fda3c886; master 785716ffd, f059a60fd).
- [x] summonmu()'s "no such thing as a demon were creature" return ->
  a weredemon in demon form goes on to the were handling: it can
  change into its hell hound form in melee and call hell hounds
  (s332, BUG-3121, 557705adb; master's mattacku(), effd3acf9).
- [x] normal_shape() forcing every non-human were creature to change
  form when cancelled or met again under cancellation -> not the
  weredemon's demon form, which is its base form (ruled s332,
  BUG-3125, 557705adb; beyond master, whose restore_cham()
  flips it too).
- [x] A spellcaster that is not attacking sliding down to the next
  lower spell when its pick is useless (5.0's picker, upstream
  3917f5493) -> one pick, cast or dropped, as in 3.6 and master; an
  attack cast kept the slide until s340, below (ruled s339,
  BUG-3168, 24d09a930; the vanilla fix is upstream PR #1745).
- [x] Open wounds as an aimed spell using the caster's attack dice,
  halved by Half_spell_damage -> master's ranged open wounds: a
  caster that is not attacking throws it from up to 7 squares, for
  (level / 2 + 1)d6 that only magic resistance halves (ruled s339,
  BUG-3166, b72c842c5; master 7fce5fb98).
- [x] The clerical spell ladder: summon insects at 5.0's level 8
  -> level 7, a rung of its own under call undead; 5.0's one-shot
  re-roll of an over-level pick -> master's loop, with its two
  steps above summon minion that pick open wounds 2 times in 3
  (s339, BUG-3165, BUG-3167, b72c842c5).
- [x] An attacking spellcaster sliding down to the next lower spell
  when its pick is useless (5.0's picker, upstream 3917f5493) ->
  master's re-roll: the pick is thrown out and the level rolled
  again, up to 40 times, and a cast can come up empty (ruled s340,
  BUG-3170, 305c42b08).
- [x] Geyser counting as useless one time in five, so that the
  slide handed its roll to fire pillar (upstream 3917f5493) ->
  never useless, as on master (ruled s340 with the re-roll,
  BUG-3171, 305c42b08).
- [x] 5.0's shared spell-level table where master's ladders differ:
  clerical confuse on rolls 2-3, curse items 10, lightning 11, fire
  pillar 12, geyser 13 -> 3, 9, 10, 11, 12; wizard curse items on
  rolls 10-12 -> 11-12, with destroy armor on 8-10; the wizard
  list's single re-roll of an over-level pick -> master's loop,
  rolls 23-24 the bolt roll and a roll left above 24 the first
  spell; the level roll on the caster's full level -> capped at 50
  (ruled s340, BUG-3172, BUG-3173, BUG-3174, 4bd0e25bf).
- [x] Vanilla's two web-makers (cave and giant spider) -> every
  spider, drider and Lolth at home in webs; 5.0's wandering web-spin
  for the five true spiders when wild, never a pet, a drider or Lolth
  (ruled s348 twice, BUG-3230, 36aa55afe; master fdea9fa18,
  d390d4d62). A tame cave or giant spider no longer spins.
- [x] 5.0's bone devil summon (always one skeleton, upstream
  f0698e1dc; on the branch the weak level 4 one) -> none, as 0.9.3: a
  bone devil gates in demons like any lesser devil (ruled s349,
  BUG-3251, c8c947cb4).
- [x] A vampire killed as a fog cloud under a closed door smashing
  that door when it re-forms (5.0's vamprises()) -> at a trapped
  Sokoban prize door it re-forms beside the door and the door holds,
  0.9.3's shape at any closed door; elsewhere 5.0's smash stays
  (s359, BUG-3434, 2d169c4d1).
- [x] A monster carrying the Master Key of Thievery disarming any
  trapped door it steps onto -> not a Sokoban prize door (s359,
  BUG-3433, 2d169c4d1).
- [x] A hurt monster zapping its wand of digging down wherever it
  stands -> not in a trapped Sokoban prize doorway, where no pit or
  hole can be made (s359, BUG-3430, 6027a6cc4).
- [x] A vault guard who has vanished (parked off the map until his
  corridor can go) still inside a gas cloud he had stood in: angered
  by the hero's cloud, hurt and killed by it out of sight -> out of
  every cloud when parked (ruled s360, BUG-3449, 520b5ce45;
  vanilla's own gap).
- [x] A long worm with no square to move to keeping its tail for good
  (the early no-moves return of 82f0b1e8e sits ahead of the shrink) ->
  it loses a segment and 2 to 4 hit points per failed move, tame worms
  too (ruled s361 / s362, BUG-3466, 2738392d0; vanilla's own gap).
- [x] The genetic engineer's pause of 1 or 2 turns after it changes
  something (`mspec_used`) -> none: every landed hit the hero's armor
  does not negate polymorphs (ruled s362, BUG-3474, c049a6a55).
- [x] A hezrou's stench only on the squares it walks off (upstream's
  2024 form) -> on its own square every move, standing or walking
  (ruled s362, BUG-3475, 728eb52a3). The cloud blocks line of
  sight on this base.
- [x] Trap watchers limited to non-animals with eyes within 7 squares
  of a lit trap, or adjacent to an unlit one -> every monster with a
  mind and a clear line; 5.0's learning from a hero-sprung trap stays
  (ruled s362, BUG-3476, 728eb52a3).
- [x] A random or self-polymorphing monster's dragon armor read from
  the suit slot only -> armor_to_dragon(): scales worn as a cloak
  count, chromatic gives red and celestial blue (ruled s362,
  BUG-3479, 728eb52a3).
- [x] A wounded monster's charged wand of create monster ranked above
  its potion of healing, vampire blood, eucalyptus leaf and bag of
  tricks (vanilla's order of defensive items) -> below all of them,
  0.9.3's "any source of healing before summoning" (ruled s384,
  BUG-3572, c467e45d1).
- [x] A shopkeeper already polymorphed into something weak zapping or
  quaffing polymorph on himself -> never; 0.9.3's `!mtmp->isshk`
  (s384, BUG-3571, 3f11bff1e).
- [x] A monster with a melee weapon drawing its polearm whenever it is
  two squares from the hero -> only when it has no free square to step
  up to, or when the hero walks away. Neither 5.0's nor 0.9.3's rule
  (ruled s410, BUG-3725, 48c262379). An archer that can't step up
  keeps its bow instead of drawing a melee weapon within two squares,
  the same way (ruled s410, BUG-3734, f72db4d28).
- [x] An archer drawing its melee weapon as soon as the hero is two
  squares off, and its bow again at three -> it keeps the bow until the
  hero is next to it (at two squares it shoots a hero who has just
  moved and steps up to one who stands), then the melee weapon until
  the hero is three squares off. Neither 5.0's nor 0.9.3's rule (ruled
  s415, BUG-3778, 92753c261).
- [x] A monster with missiles holding its fire at a hero whose last step
  was away from it -> only while he is still walking. Neither 5.0's nor
  0.9.3's rule (ruled s415, BUG-3781, cdc573a3e).

### 2.3 Combat and magic rules -> master's

- [x] The Tsurugi of Muramasa's natural 1 cutting a giant-, centaur-
  or tortle-race monster in half -> "You slice deeply into" it for
  double damage, as for any big monster (s330, BUG-3111,
  0d366453d; master 1e835fae5).
- [x] Knockback: 5.0's size-gated knockback, Ogresmasher's 1 in 2, the
  hero knocking monsters back, the post-hurtle stun. Only AD_CLOB
  knocks back (s109, BUG-1819..1824).
- [x] Reflection / magic resistance (s136, BUG-1900..1911): full
  reflection -> partial (half dice); MR vs death ray ("You aren't
  affected.") -> drain; touch of death's escape roll and 50+8d6 drain;
  MR blocking magic missiles -> halving; the gas deferral in
  `dobuzz()`.
- [x] Luckstone stopping the luck timeout -> slowing it (s137,
  BUG-1912/1913, 7583fc0dd; the lucky fedora was KEPT).
- [x] Lava burn: 5.0's damage-capped `destroy_items()` that spared a
  fire-resistant hero -> master's `fire_damage()` chain (s149,
  BUG-1961..1971, dfedd36aa).
- [x] Amnesia and traps: 5.0 04c59fff0's no-trap-forgetting reverted
  (BUG-2051); mind flayer AD_DRIN odds (d6dd5c743) -> master's
  (BUG-2052) (s163, 2e994ba6e).
- [x] Throne effect 6 wish -> master's 1 in 5 with the throne vanishing
  (BUG-2036/2037); water demon wish may dry the fountain (BUG-2039)
  (s161, 8bfa2121b).
- [x] `onscary()`'s magical-only gate (`magical_scare`) (s131,
  BUG-1876/1877).
- [x] Wrap attacks: 5.0's flat 1 in 10 grab -> master's odds and texts
  (s158, BUG-2012..2020, 77a47c48e).
- [x] Thrown potion of paralysis on monsters: `rnd(25)` -> master's
  dilution-aware dice (s110, BUG-1826; master 32af2161a).
- [x] Bag of holding explosion: master's odds, d(8,10) damage, scatter
  and fracture (BUG-2388..2391, ac28cb13e).
- [x] Random artifact odds -> master's (BUG-2387, a6e658347).
- [x] #turn undead ladder -> master's (s204, BUG-2247, 70b24f8e9).
- [x] Alchemy: enlightenment + levitation -> gain level 1 in 3
  (s196, BUG-2215, cd0d26a56).
- [x] Dragon-scale secondary properties -> EvilHack's table
  (BUG-1772, BUG-1782..1794).
- [x] Medusa vs an applied mirror from any distance -> master's
  distance and averting guards (s124, BUG-1854, 9bce89466).
- [x] Excalibur dip: any lawful 1 in 30 -> Knight-only 1 in 6 with
  confiscation (2026-08-07, 9338a9515).
- [x] Teleport scroll with the Amulet or in the Wizard's Tower: 5.0's
  2 in 3 success dropped; always fails with disorientation.
- [x] #jump into iron bars: "You crash into some iron bars" -> a
  refusal (s138, BUG-1918, a8f62f78c).
- [x] `poisoned()`: 5.0's survivable deadly poison (survive with more
  HP than 6 + 4d6, at -1 Con and -3 to the poison's stat) -> master's
  instant death below 35% poison resistance, the toxic arm draining no
  stat (partial-intrinsics port; ratified 2026-10-18).
- [x] Strength damage bonus on two-handed and dual hits: 5.0's 3/2 of
  the bonus for melee with a two-hander held in both hands (no giants,
  no applied polearms), and 3/4 on each hit of a two-weapon attack or
  double punch -> master's 1.5x for any blow struck with a two-handed
  weapon, and the full bonus on each hit (s252, BUG-2520 / 2521,
  8814d900a).
- [x] Wish spreading, the wand half: 5.0's (0:1) random wand of
  wishing and its one-charge recharge ("glows feebly") -> master's
  (1:1..3), already recharged outside explore mode, so charging one
  blows it up; a never-recharged one recharges to 1..3 (ruled s285,
  BUG-2796, 059962eb1; upstream 615edb1c7; master 80ab6d9dc). The other
  wish-spreading parts (Vlad's throne, the Amulet wish) went earlier.
- [x] Monster hit points: 5.0's flat d8 per level and its adult-dragon
  formula (4 per level + d(level,4), 8 per level in the endgame) ->
  master's dice by size, Rider and demon lord bonuses (s315,
  BUG-2952..2957). Kept from 5.0: the raised golem values and the
  2 HP floor (see section 3).
- [x] Force bolt: 5.0's flat 2d12, to-hit base 10 and 5 Pw ->
  master's attack-spell-skill scale: 2d6 / 2d12 / 2d16 / 2d20, base
  8 / 10 / 20 / 30, and a Wizard pays 1 / 1 / 2 / 3 Pw (s316,
  BUG-2958/2959, c1bec4a3c; listed by the 2026-11-11 audit). An
  unskilled caster hits for less than on 5.0.
- [x] Bare-handed stagger: 5.0's `!bigmonst` gate -> master's proc
  on any size, half the time a "knocks ... senseless" confusion in
  place of the stagger (s316, BUG-2965, c1bec4a3c; listed by the
  2026-11-11 audit). `mhurtle()` still refuses to move a huge
  monster.
- [x] Iron bars: 5.0's water elemental "eats through the iron bars"
  (by its rust attack) and so does its xorn (as a metal eater) ->
  both go through and the bars stay standing, monster or hero
  form; the water bodies pass undiggable bars too (s321,
  BUG-2995..2997, e18f68c13; master 6529613d9 for the monster
  water bodies, rulings for the rest). A rock mole's bar eating is
  kept (see section 3).
- [x] Passive counter-effects: vanilla's "only when a weapon, glove
  or boot object was passed in" test on the fire, acid, rust and
  corrosion arms -> master's: a bare-handed hit reaches the worn
  gloves (s321, BUG-2992, e18f68c13; master 501e23bec).
- [x] Ray to-hit: vanilla's `3 - chance < AC + bonus` roll, with
  no bonus at all for a wand -> master's `-chance` roll, so a ray
  lands up to 15 points more often against AC 2 or better, the
  ones aimed at the hero included (AC 0: 80% -> 95%, AC -20: 30%
  -> 43%; no change at AC 3 or worse); the hero's ray spells add
  their level up to 15; and by ruling the hero's own wand rays and
  horn blasts get that level term, the Dex adjustment and +3 with
  empty hands, the arm master wrote but never reached for a wand
  (s322, BUG-3000..3002, 4542b9892; master cd5c574bb).
- [x] Engulfing over a hazard: any walking engulfer swallowed a hero
  who was above water, lava or open air and died there ("sinks as
  water rushes in and flushes you out") -> master's test that the
  engulfer can stand on the hero's square; by ruling only a stunned
  or confused engulfer still lunges, and its lava death, silent in
  5.0, has a line (s323, BUG-3004 / 3019, 34b506fea; master
  3a0948837 + 23a2594bf).
- [x] A phasing hero stayed inside an engulfer -> master's exit, on
  the engulfer's turn or the hero's own
  (s323, BUG-3005..3007, 34b506fea; master b45cbbcad +
  4c52be0cd).
- [x] A rock-thrower in Sokoban stepped over a stuck boulder and took
  the Luck penalty unasked -> master's "could maneuver over it" and
  "Do so?" (s323, BUG-3010, 34b506fea; master f03ad32ba).
- [x] A disturbed grave's zombie or mummy rolled for peacefulness ->
  always hostile (s323, BUG-3011, 34b506fea; master c1cd71c2f).
- [x] A slowing blow slowed on every hit -> master's one time in
  three, gazes excepted, for the hero's blows and between monsters
  (s323, BUG-3017, 34b506fea; master 641e9bd79).
- [x] Invoked ammo copied only the launcher's bless knowledge ->
  master's known / dknown / rknown too
  (s323, BUG-3015, 34b506fea; master 042a0c296).
- [x] A blessed scroll of genocide wiped every genocidable species
  of the class -> two species plus the hero's own role or race.
  Master's limit; by ruling the two are picked at even odds, not by
  master's loop, which favored the end of the class and could never
  pick some species (s324, BUG-3042, f4d0860b9; master's
  SporkHack-derived do_class_genocide()).
- [x] Digging down turned an ordinary trap into a pit with no word,
  and blew up a magical one with no "Boom!" -> master's rule on
  every level: the trap is destroyed first ("You destroy the dart
  trap with your pick-axe."), a falling rock trap excepted
  (s324, BUG-3033, f4d0860b9; master 5666a8ef3 + 7ba42c5be +
  7f328d740).
- [x] A hard helmet stopped a scroll of earth's boulder at 2 damage
  and the falling iron ball at 3 -> master's 2 off ("Your helmet
  only slightly protects you."); rocks keep the cap. A helmet was
  ignored under a cursed scroll -> it counts
  (s324, BUG-3029..3031, f4d0860b9; master eb73649b9 +
  b9fe36fbc).
- [x] Joust bonus a flat 2d10 -> master's 2d(5 + level / 3); a
  ghost or vortex could be jousted and knocked back -> an ordinary
  hit (s324, BUG-3024 / 3025, f4d0860b9; master 6667cac6c +
  daf50114f).
- [x] A magic whistle was identified only when a pet was seen to
  answer -> identified when blown, like the pea whistle, with "This
  must be a magic whistle." (s324, BUG-3037, f4d0860b9; master
  65cd648f1).
- [x] A magical eye corpse gave 200 turns of hallucination (its stun
  gaze) -> master's Luck shift and nothing else
  (s324, BUG-3027, f4d0860b9; master ae8bf25d6 + 7f3663163).
- [x] Jumping cost a Knight rnd(25) nutrition like everyone else ->
  master's rnd(10) (s324, BUG-3021, f4d0860b9; master
  0085e9669).
- [x] A corpse about to rise as a zombie eaten as five points more
  rotten, and refused by every pet (upstream acfb7ea97, arrived with
  catch-up 3) -> EvilHack's own rule, harsher than both trees by
  ruling: the corpse of a zombie's kill carries the zombie sickness
  for as long as it has its rising timer, as a real zombie's corpse
  does; pets refuse it unless they resist sickness; a vampire is told
  "The blood in this corpse is tainted!"; it does not stack, so the
  timer cannot be shed that way (an ice box still stops it)
  (s325, BUG-3050 / 3055, f4ba98734).
- [x] A monster was turned to stone at once by another monster's
  stoning touch, bite or corpse weapon, by the hero's cockatrice
  corpse or egg, by a thrown egg and by a petrifying meal -> master's
  five-turn countdown with its message ladder, cures and hero credit.
  Medusa's gaze, a polymorphed hero's own touch and a monster
  touching a petrifier stay instant. By ruling "<Monster> is slowing
  down." shows once, at the hit
  (s326, BUG-3056..3061, 3f3dbf7ed; master 2f58ace93 and the
  commits that shaped it since).
- [x] A beholder's or Tal'Gath's gaze turned a monster to stone on
  every gaze -> master's 1 time in 3, and gradual
  (s326, BUG-3058, 3f3dbf7ed; master 903bff9ee + 1c704a9a7).
- [x] A monster's wielded petrifying corpse also did weapon damage,
  with the gauntlet, artifact, rust and poison riders -> master's
  flat 1 (s326, BUG-3057, 3f3dbf7ed).
- [x] A submerged hero fighting across the waterline -> master's
  rule: no attack on a monster on dry land (the hero climbs out
  toward it), one above the water is swum under, one over lava cannot
  be reached (the last by ruling; master steps into the lava)
  (s329, BUG-3098, 3099, 8bc94ee80; master 442a2ac22 and the
  commits that shaped it since).
- [x] "Wait!  There's something there you can't see!" on every move
  of a submerged hero at an unseen monster on the bank -> once; the
  second move climbs out (ruled s329, BUG-3102, 8bc94ee80;
  beyond master, which repeats it too).
- [x] A kick under water landing half the time -> never
  (s329, BUG-3100, 8bc94ee80; master 95ed3591f).
- [x] The undead-corpse offering bonus for every non-chaotic hero ->
  lawful and neutral heroes for any undead corpse; an unaligned
  Infidel only for a wraith it would have eaten, like a chaotic hero
  (ruled s332, BUG-3122, 557705adb; master 6972e3e62 gives the
  Infidel none - the wraith arm is the follow-up ruling, BUG-3133,
  f22d8ff9a, section 3).
- [x] Helmet_on() negating the hero's alignment value (128 for an
  unaligned hero: no change, the penalties anyway, and a livelog line
  read from outside aligns[]) -> its sign; a helm of opposite
  alignment makes an Infidel lawful until it comes off (s332,
  BUG-3134, ddaca8926; master 6972e3e62).
- [x] A stale corpse being worth nothing toward Moloch's deadline ->
  an Infidel's own-race corpse counts at any age (ruled s332,
  BUG-3127, 557705adb; master 6972e3e62).
- [x] Starting gear losing a random poison coat for every non-chaotic
  hero -> for lawful and neutral heroes only; an Infidel keeps the
  1-in-100 poisoned dagger (ruled s332, BUG-3128, 557705adb;
  master 6972e3e62).
- [x] A fire gaze burning a monster under water -> "but nothing
  happens." (s332, BUG-3123, 557705adb; master 61fbffdee).
- [x] Death growing to 999 hit points under death rays -> master's
  ceiling of 500, with the shield flash (s341, BUG-3178, a32477bdb;
  master 42471dfca).
- [x] A dead hero's corpse being a plain corpse of the race monster,
  and the bones statue carrying no race -> the role monster's corpse
  and statue with the sex and the race recorded (s341, BUG-3179,
  ae0dc8397; master 21a1453b6).
- [x] A pet passing 5.0's level roll (the corpse's level in 15) before
  it gains a corpse intrinsic -> a tame monster gains what it picks,
  and can pick the energy boost of a spellcaster's corpse; monsters
  that are not tame keep the roll (ruled s341, BUG-3187, 3b75f14b7;
  master 49c2a81e1 / 1daeccb4e).
- [x] A tame engulfer gaining a corpse intrinsic from every digestion
  kill, prey that leaves no corpse and tame minions included -> only
  from a meal that fed it (tame, not a minion, a corpse possible);
  an engulfer that is not tame keeps 5.0's call (under the s341
  ruling, s343, BUG-3193, d96c11890; master c37746364).
- [x] The Gehennom demon court for the hero: every hero teleport
  refused on a Gehennom level holding a demon lord or prince ("A
  mysterious force ...", the wrenching sensation on a trap) and
  none refused outside Gehennom -> master's roll on any level, 9
  in 10 for each lord and 19 in 20 for each prince ("Demonic
  forces prevent you from teleporting."); a steed carrying the
  hero follows the hero, monsters keep the court (ruled s345,
  BUG-3201, 80b8c1c01; master 828b155d5).
- [x] 5.0's 1-in-10 stoning roll after a cockatrice's hiss -> 0.9.3's
  1 in 6; 5.0's new moon stays, a carried lizard corpse changes
  nothing (ruled s348, BUG-3222, d6d3a173e; master 8c76416ca).
- [x] 5.0's exemption of a monster that does not eat from Famine's
  touch (no damage) -> 0.9.3's arm: every target is hurt, a pet goes
  hungry, the rest take rnd(10) more (plan-approved s348, BUG-3225,
  cdafc61e1).
- [x] Cleaver always sweeping three squares -> held back when a
  peaceful or pet the hero can see is on a flank, unless cursed or
  force-fighting (ruled s348, BUG-3226, 81279930e; master
  20b6cd504).
- [x] Vanilla's altar-conversion minion roll (rnl(level) > 6 and
  rnd(record) > 3/4 of ALIGNLIM) -> SporkHack's, as 0.9.3 (ruled s348,
  BUG-3233, 166c92cc6; master 69aa782d9).
- [x] 5.0's fixed golem remains (iron chains; worthless glass; a
  quarterstaff, small shield, club, elven spear or boomerang; armor,
  cloak or saddle; blank scrolls) -> 0.9.3's random objects forced to
  the golem's material, with stock items as the fallback; the rope
  golem's remains stay (ruled s349, BUG-3235, aa37c7bd1; master
  03e87e1bd, a015700da).
- [x] 5.0's "no revive" mark on the corpse of every cancelled monster
  that keeps its traits -> trolls, zombies and zombie-race monsters
  only, so a cancelled monster a zombie kills still rises (ruled
  s349, BUG-3236, 32d244d08).
- [x] A cursed wand of light lighting the room like any other ->
  darkness for every cursed wand, zapped, engraved with or broken
  (ruled s349, BUG-3247, 78e6deab5; master 9094ce27a).
- [x] A confused scroll of light surrounding the hero with tame,
  cancelled lights, and "Tiny lights sparkle in the air momentarily."
  when lights are extinct -> 0.9.3's: darkness 4 times in 5, else one
  ordinary yellow light, black if cursed, and no line when none can
  be made (ruled s348, landed s350, BUG-3254, 7adb97323).
- [x] Walking out of a shop on an open bill going unnoticed while its
  shopkeeper stands outside the shop -> robbery wherever he stands,
  so no bill stays open outside; vanilla's bad bill pointer for an
  untended shop ("dump core when referenced") is gone with it (ruled
  s350, BUG-3268, c3d5f192a; beyond 0.9.3).
- [x] A peaceful shopkeeper outside his shop refusing payment for an
  open bill ("You do not owe ... anything.") -> he takes normal
  payment from a hero next to him (ruled s351, BUG-3281,
  e59b1c218; beyond 0.9.3).
- [x] A shop bill leaving the level open with its shopkeeper - unpaid
  goods with nobody to pay and a free exit -> settled as past due as
  he leaves, into what the hero owes him (ruled s351, BUG-3282,
  d2dcd9c12; beyond 0.9.3).
- [x] A peaceful shopkeeper knocked or swapped out of his own shop by
  a blow, a pull or a displacer -> he stops at his door; an angry one
  still goes (ruled s351, BUG-3279, BUG-3280, 3a53e7ff6, dcfcf7b99;
  beyond 0.9.3).
- [x] Unpaid goods thrown, or flung by the hero's blast, while the
  shopkeeper is out of his shop being an impossible, a crash or off
  the bill free -> on his floor they stay billed, elsewhere they are
  charged, and one paid for where it lies is the hero's (ruled s351,
  BUG-3278, 7a140b9d9; beyond 0.9.3).
- [x] Gold picked up in a shop counted twice when a bill goes past due
  (debit + loan) -> once (ruled s351, BUG-3277, d8f79def8; beyond
  0.9.3).
- [x] One gift to a robbed shop clearing the whole robbery debt, and a
  container's gold counting as 1 -> the gift's value comes off the
  debt (s351, BUG-3271, BUG-3272, 31c59be0e, 0f1e30c23; the first is
  0.9.3's 7c525e07c).
- [x] Upstream's rewritten throw ranges (c0b100f7d, arrived with
  catch-up 4: launcher shots ignore weight, a crossbow reaches
  BOLT_LIM, and a levitating thrower is pushed back by the throwing
  power less the range - a 100-weight object pushes back 4 instead of
  2, a 200-weight one 8 instead of 5, a boulder flies 10 and pushes
  back 10) -> EvilHack's ranges inside upstream's
  calc_othrow_ranges(); only the fix for hand-thrown ammunition's
  recoil is taken (ruled s352, BUG-3284, 680e87a08, e72228b2f).
- [x] A monster coughing in the hero's own gas cloud counting as an
  attack made from Elbereth (hypocrite, alignment loss, the engraving
  erased) -> not an attack; a peaceful still turns hostile with the
  ordinary guilt (s353, BUG-3301, 63390eb45; 0.9.3's a6c911649, a
  design call there).
- [x] Unidentified gems and glass sold at a flat 3-8 zm with no sell
  divisor (which on the branch left EvilHack's material multiplier
  in the price: 60-160 for glass, 2500 for a ruby) -> 0.9.3's rule,
  the lowball goes through the ordinary divisors: about 2-4 zm
  (ruled s353, BUG-3306, 440a5a696).
- [x] A storm bolt whose random direction comes up <0,0> being
  dropped, 1 in 9 -> re-rolled (s353, BUG-3305, 5d4ab3881; 0.9.3's
  7ddc880c3).
- [x] Capital letters for the races and alignments in the role
  filter's reset menu (with EvilHack's races C was Convict, centaur
  and chaotic, L illithid and lawful, R Ranger and drow) -> 0.9.3's
  keys there: races u e U g o G H 4 I T D Z V A, alignments + = -;
  the race picker is untouched (ruled s354, BUG-3308, 961131ddc).
- [x] make_grave() refusing a corridor square (des.grave() could
  already put a grave on one) -> allowed, with 0.9.3's rule that the
  vault guard makes no grave in its own temporary corridor (ruled
  s354, BUG-3312, 053b9dc49; 0.9.3's 40524f9ad).
- [x] invoke_healing() printing "You feel better." twice -> once
  (ruled s354, BUG-3315, 45192fb4c; recorded 2026-07-23 as left
  as-is).
- [x] "eat" in a vampire hero's feeding prompt -> "drain" (s354,
  BUG-3316, 710a2dd06).
- [x] curses switching use_inverse on at startup (5.0's own FIXME)
  -> the player's setting stands; with it off, detected monsters and
  the no-colour marks for lava, ice, sinks and engravings are not
  inverse (s355, BUG-3375, 78d17977c).
- [x] 5.0's blocking wait on the message window at the end of a game
  (one more keypress under curses) -> none, as on 0.9.3 (ruled s355,
  BUG-3371, 3bec2be69).
- [x] curses switching the splash_screen option off on a terminal
  too small for the splash -> the option is left alone (s355,
  BUG-3379, 78d17977c).
- [x] max_passive_dmg() weighing only a monster's first passive
  attack -> the worst of them, 0.9.3's rule (s355, BUG-3328,
  17ea25f47; no monster differs today).
- [x] An energy-boost invoke with energy above its maximum lowering
  it and saying "re-energized" -> nothing happens (s355, BUG-3333,
  c55da7207).
- [x] A click one square past the map's edge searching -> it rests a
  turn, 0.9.3's choice (s355, BUG-3343, c55da7207).
- [x] place_wsegs() placing a worm segment over another monster
  after warning about it -> the segment is dropped (s355, BUG-3318,
  71981b848).
- [x] A phasing hero (xorn form, the Iron Ball of Liberation, a
  prayer) squeezing diagonally between two Sokoban boulders -> refused,
  "You cannot pass that way."; phasing still excuses the size and load
  checks (ruled s356, BUG-3391, 7ddbc1343; 5.0 1c9096555).
- [x] Worn gauntlets of dexterity or a helm of brilliance staying
  unidentified when cancelled or drained -> they become known when
  the bonus changes, through adj_abon() as on 0.9.3 (s356, BUG-3385 /
  3386, bf6882cde).

- [x] A monster's wand beam hitting the hero or monster on a square
  before the objects there, so that a polymorph zap also polymorphed
  the armor and weapon the hero's new form had just shed -> objects
  first, 0.9.3's order (s357, BUG-3408, b34a6c189).
- [x] Every monster with a passive chill multiplying from its
  attacker's heat once over the hit point cap - on EvilHack that was
  the white dragon, about 86% of the time at the first chill -> only
  blue jellies and brown molds multiply; the healing stays for all
  (ruled s357, BUG-3406, fbf6ea5a4; 0.9.3 93f000a87).
- [x] A green slime being safe to hit in melee -> 1 hit in 3 splashes
  its slime on the hero, 0.9.3's passive (s357, BUG-3405,
  fbf6ea5a4).
- [x] A polypiled stack turning into gems or glass freely, with only
  rocks and gray stones backfiring -> any stack that comes out as
  gems or glass turns to rocks when bigger than 1d4 and loses half
  of itself, 0.9.3's rule (ruled s357, BUG-3413, e1d1e4f5b).
- [x] Riding exercised every 100 mounted moves -> every 51, 0.9.3's
  number from SporkHack (s357, BUG-3414, 76b21c12c).
- [x] An unpaid item coming off the hero's bill whenever a monster
  picks it up -> not when the hero's pet does: what the pet carries
  he still owes for, until it is put down inside its shop (ruled
  s357, BUG-3411 / 3412, 997f5d504).
- [x] A polymorph trap staying in place after a monster jumps onto
  it on purpose -> the jump uses it up, 0.9.3's rule; a monster
  that walks in still leaves it (ruled s358, BUG-3422, 100ddb3d7).
- [x] Handless monsters jumping onto polymorph traps (vanilla tests
  nohands() after find_misc()'s trap arm) -> they never do, 0.9.3's
  order (ruled s358, BUG-3423, 100ddb3d7).
- [x] mattackm()'s own `is_elf(pa) && is_orc(pd)` to-hit line -> gone:
  EvilHack's racial test above it already gives the bonus, and the
  two together gave it twice. A catch-up merge must not bring the
  vanilla line back (s358, BUG-3425, 1a1006743).
- [x] A phasing hero walking through any closed door, and an
  amorphous one oozing under it -> refused at a trapped Sokoban prize
  door: "The door resists your ability." / "You try to ooze under the
  door, but it is sealed tight."; a phasing hero's #jump at one stops
  short with "Ouch!". An EvilHack rule, not 0.9.3's: the door has to
  be opened or broken down, which seals the other closets (ruled
  s359, BUG-3435 / 3436, df7621bf6).
- [x] A pit or hole dug under any door (a broken wand of digging,
  digging down) taking the door with it -> not under a trapped
  Sokoban prize door: the square is skipped, or "too hard to dig in"
  (s359, BUG-3429, 6027a6cc4).
- [x] A run pushing a boulder (a Shift-run one square, a blind or
  hallucinating hero in any run mode, Sokoban too) -> no run made
  without the no-pickup prefix pushes: it stops beside the boulder and
  uses no turn; 5.0's travel step-over stays, section 3 (s361, BUG-3450,
  56152124e).
- [x] Prayer returning a hero stuck in an undead form by intrinsic
  Unchanging (risen from the grave) to their own form for rnd(20) ->
  destroyed, "killed while stuck in creature form" (s361, BUG-3451,
  2457099f9).
- [x] A heavy iron ball hitting as a non-weapon (no skill training, no
  skill damage modifier) -> the weapon path, so a Convict trains flail
  with it (s361, BUG-3452, 4bf34d7aa).
- [x] #tip while blind and gloveless on a cockatrice corpse's square
  being safe -> the corpse is felt first, as for #loot, unless the m
  prefix skips the floor or the hero could not touch it; 0.9.3's literal
  order (the feel ahead of every reach test) is not taken, by ruling
  (s361, BUG-3453, 0b5fee147).
- [x] A stun-resistance cure (Snickersnee seated, shimmering dragon
  scales melded) clearing only a timed stun -> a stun from the hero's
  form is cleared too (s361, BUG-3454, 3fd58de3f).
- [x] An object a monster launched landing intact (a missed potion left
  for the hero, a lit oil flask left burning, glass weapons surviving)
  -> it breaks on hard ground, whoever threw it (s361, BUG-3455,
  ad594caf6).
- [x] A shriek's 1-in-13 purple worm for any shrieking monster, and a
  baby purple worm when the adult is too difficult for the level -> a
  real shrieker only, always the adult (s361, BUG-3457, bb14fd657).
- [x] Regeneration from worn artifact armor (the Hand of Vecna, Ashmar)
  burning nutrition on odd turns -> free, as from a wielded or carried
  artifact (s361, BUG-3458, f3acc7b29).
- [x] Portal arrival on the first magic portal of the level -> on the
  portal that leads back where the hero came from; and a level region
  given backwards refused with an impossible() -> swapped. Neither has a
  case in today's levels (s361, BUG-3463 / 3464, ea101d715 / 894f5013b).
- [x] Clobbering knockback's 5.0 numbers -> 0.9.3's: 1 or 2 squares at
  even odds (was 1 two times in three); the hero's stun stacks, 2 or 3
  turns on top of one already running (was skipped when stunned); a
  blow must do damage, and must not kill a monster victim, to push
  (ruled s362, BUG-3471..3473, c049a6a55).
- [x] Vanilla's refusal to proof a wielded piece of armor with a
  confused scroll of enchant weapon -> proofed and repaired (ruled
  s362, BUG-3484, 29f4d1ba0).
- [x] A hero knocked through the air dropping into the first water
  square, with a crawl out of it, and nothing happening where the
  flight ends -> a pool, a moat or lava is flown over, and the square
  the flight ends on is met at once (water, lava, open air, any trap)
  by a hero still helpless from the flight: no crawl out of water, as
  0.9.3 plays (ruled s363; the fumbling slip on ice keeps its crawl).
  The grappling hook's own landing after its yank went with it (s363,
  BUG-3489 / 3490 / 3491, ac2160f10).
- [x] An attempt to #name an artifact the hero has not discovered
  identifying it in full after "resists the attempt" - enchantment,
  curse state, rustproofing and object properties for one keystroke
  (upstream 7388ee0d2; it arrived with catch-up 5 and was never
  played on the branch) -> the resists line and nothing more, as
  0.9.3. The other half of that commit is kept: the #name item list
  offers such an artifact like any other item (ruled s367, the
  catch-up 5 merge, be9f6e2cc).
- [x] Hit point regeneration (planned item 1.4): 5.0's roll (upstream
  f3408b87b: an (XL + Con)% chance of 1 HP every turn, Regeneration
  adding 1 on top) -> master's interval formula exactly. XL 1-9: 1 HP
  every `42 / (XL + 2) + 1` turns. XL 10+: every 3 turns, 1 HP at Con
  12 or less, else `rnd(Con)` capped at XL - 9. Regeneration only
  fills a turn that healed nothing. The drow-in-light term (interval
  x3) and the Druid near-vegetation term (interval - 1) are master's
  forms again, which retires the 2026-09-18 `rn2(300)` adaptation.
  Restful sleep healing (upstream 91c46ab54) is gone from both the
  `u.uhp` and the polymorphed `u.mh` arms. 5.0 had paired its roll
  with commoner healing potions (never landed) and the supply chests
  (planned item 1.3). HP per turn, unencumbered, no Regeneration:

  | XL | Con | master, now the branch | 5.0 | 5.0 vs master |
  |----|-----|------------------------|------|---------------|
  | 1  | 16  | 0.07                   | 0.17 | 2.5x faster   |
  | 5  | 16  | 0.14                   | 0.21 | 1.5x faster   |
  | 9  | 16  | 0.25                   | 0.25 | even          |
  | 10 | 16  | 0.33                   | 0.26 | 0.8x          |
  | 14 | 16  | 1.46                   | 0.30 | 5x slower     |
  | 20 | 18  | 2.65                   | 0.38 | 7x slower     |
  | 30 | 18  | 3.17                   | 0.48 | 6.6x slower   |
  | 20 | 10  | 0.33                   | 0.30 | about even    |

  regen_hp() is master's text again, the tortle's shell line
  included (1 turn in 5 it sets the turn's healing to 1; ruled s378
  after a first ruling for the branch's `!heal` form was made on
  wrong numbers of mine - a tortle has Regeneration from XL 12, so
  the two forms differ at XL 11 with Con 13+ only). Ruled 2026-10-18
  and s378, BUG-3553 / 3554, 23192aab4.
- [x] Food in a kill's treasure drop (planned item 1.3): upstream
  39a7dc1c5 deleted the 1-in-6 random object of `xkilled()` when it
  was food, unless the dead monster's species is M2_COLLECT -> food
  drops from any monster, as 0.9.3 (ruled 2026-10-18, s380, BUG-3562,
  39f681378). The supply chests and the Mines food that 5.0 set
  against it are under 2.5.
- [x] Wizards and spellbooks (found by 1.3's series census): upstream
  319dfbdaa + 495a1a9b0 let a Wizard recognize every level-1 spellbook
  from the start and a school's books up to level 3 / 5 / 7 at Basic /
  Skilled / Expert, and took away the Wizard's `rnl(5)` when writing
  an unknown spellbook by name (`rnl(15)`, as other roles) ->
  `skill_based_spellbook_id()` and its two calls are gone and
  `dowrite()` gives a Wizard `rnl(5)` for books and scrolls alike, as
  0.9.3. 5.0's route by the hero's own memory of the spell (upstream
  72213bf48) is not part of that series and stays (ruled s380,
  BUG-3563, 3aa9233ed). Upstream's later edits to the removed
  function went with it: 8c29b2001 (the four-argument
  `discover_object()` call), 96787441e (the pauper gate in
  `skill_init()`), ceec9fda4 (the spell-skill gate in
  `skill_advance()`), cfdee2749 (the pauper tier). A new upstream
  caller of `skill_based_spellbook_id()` would merge clean and fail
  at link.
- 1.3's census of the series (upstream 2023-12-02), for the record:
  ae3e5d281 + fe2d8faed and 39a7dc1c5 removed (2.5 and above);
  319dfbdaa + 495a1a9b0 removed (above); 6acf5a778 + 4a00b66b3 kept
  (section 3); 87f3b4809 kept (section 3); e8ca614e5 kept (the
  diluted-stack mix yield, ruled 2026-10-10); 62fb87593 never landed
  (the objects table is master's); 9d910773d has nothing to act on
  (neither tree gives a starting magic marker).
- [x] Metal boots against traps (planned item 1.2): upstream
  b6df17f34 + 89473216a let iron footwear (on the branch since
  BUG-2826: boots of any metal) protect the wearer from floor traps
  -> no boots rule at all, as 0.9.3. All six arms went. A bear trap
  wounds the leg and does its d(2,4), to hero and monster. A spiked
  pit's spikes land on the hero (poison included) and do a monster
  rnd(10). An anti-magic field acts on the wearer, not on the boots'
  enchantment (BUG-3387's Charisma line went with the arm). A
  polymorph trap polymorphs the wearer, magic resistance and
  Unchanging excepted, where it used to swap dwarvish boots and
  kicking boots. A land mine does its full rnd(16). A monster in
  metal boots picks a polymorph trap in `find_misc()` again.
  `wearing_iron_shoes()` is gone. Upstream's later 73e1214e4 (no
  spike protection for a rider, hand-ported as BUG-3546) went with
  the pit arm: at the next catch-up its one-line hunk in
  `trapeffect_pit()` conflicts - keep the branch's side - and a new
  upstream caller of `wearing_iron_shoes()` would merge clean and
  fail to build (ruled 2026-10-17 and 2026-12-06, s381, BUG-3565,
  503fdad97). Four 5.0 rules found beside the arms were
  ruled kept the same day and are in section 3.
- [x] #tip offering only carried containers as the place to pour into
  -> 0.9.3's question about the containers on the hero's square first
  ("There is a chest here; tip into it?", or a "Tip into which
  container?" menu), the magic chest among them; the m prefix skips
  it. Beyond 0.9.3, by ruling: reach and a free hand are needed, q
  cancels, and in a shop each item is settled as it goes in (ruled
  s385, BUG-3578..3581, 643f08882).
- [x] Backing out of #tip's "Where to tip the contents" menu using up
  the move -> free, like backing out of the first question. Not
  0.9.3's either, which charges the move too (ruled s385, BUG-3583,
  35e89ce45).
- [x] A doorway with no door, or a broken one, always drawing as a
  doorway -> 0.9.3's: it draws as dark floor when unlit or out of
  sight, on the map, under magic mapping and when felt, and the
  d / D door keys and farlook then treat it as dark floor. Beyond
  0.9.3, by ruling: the Rogue level keeps 5.0's doorways, a blind
  hero who cannot reach the floor feels one as dark every time, and
  toggling dark_room keeps doorways, sand and grass (ruled s388,
  BUG-3594, BUG-3595, 7aef8b923).
- [x] Every wall gray -> 0.9.3's: a wall takes a color from its
  place (Vlad's Tower, Sokoban, the Valley and Gehennom, the Mines,
  the Astral Plane) or from the kind of room it belongs to, and lit
  floor in Gehennom is green on the hella levels and orange
  elsewhere. 5.0's per-branch wall glyph sets and its wallcolors[]
  table stay as they are underneath. Not carried, by ruling: 0.9.3's
  magenta test for the Wizard's Tower, dead there since the Tower
  became its own branch (ruled s389, 997446d9d).
- [x] The hero drawn white only with showrace on -> 0.9.3's: the
  hero in normal form is always white and player monsters keep
  their own yellow. The Rogue level keeps 5.0's rule (ruled s389,
  8c7b34c28).
- [x] Sixteen colors for materials, monsters and terrain -> 0.9.3's
  256-color palette, on every interface that can draw it; without it
  0.9.3's hand-picked basic colors (puddles cyan, sewage green, walls
  of water blue). `use_256color` turns it off (s424, BUG-3871,
  4c96581df).
- [x] Color numbers above 15 refused in status highlights, menu colors
  and menu_headings -> taken, as on 0.9.3 (s424, BUG-3879, 4c96581df).
- [x] The #order menu's toggles colored over the whole line -> only the
  word in brackets, on tty and curses, as on 0.9.3 (s425, BUG-3882,
  776df4d7d).
- [x] glyph: colors refused with the default symbols -> they work with
  any symbols and in any order of the lines (s424, BUG-3876,
  4c96581df).
- [x] Wall colors in the line-drawing symsets (vanilla's dat/symbols
  gives DECgraphics, curses, the three IBMgraphics sets, Enhanced1
  and Enhanced2 wall colors of their own - Sokoban blue, the Valley
  and Gehennom red, Fort Ludios yellow, the Mines brown - and a
  symset's color is drawn ahead of the game's) -> gone from all
  seven, so 0.9.3's place colors show with every symset. A glyph
  color line of the player's own still wins, with any symbols
  since session 424.
  Kept by ruling, as a rule of the place in themed_color(): Fort
  Ludios's walls are yellow, now with any symbols (0.9.3: gray).
  After a catch-up `rg -n 'G_.*/' dat/symbols` must list the two
  G_fountain lines and nothing else (ruled s401, BUG-3655,
  3f1a763b8 and 73c3de671).
- [x] Summoning toned down to make up for the cast rate (upstream
  8790cae03, 2026-12-13; it arrived with catch-up 8 and was never
  played on the branch): summon insects making at most a quarter of
  the caster's level, never fewer than 2, and 4 added to a caster's
  spell cooldown after summon nasties while that cooldown is below
  a roll of rn2(10) -> neither.
  The branch fixed the rate itself where the spell is picked
  (BUG-3164 to 3170; PR #1745 upstream), so insects stay at 0.9.3's
  half the level, never fewer than 3. A catch-up hunk on those lines
  of mcast_insects() or at the end of the nasties spell is dropped
  (ruled s392, the maintainer unasked; d7662ebc0).
- [x] Riders reviving later (upstream 489ac7380, 2026-12-13, arrived
  with catch-up 8 and never played): Death from turn 12 and the other
  three from turn 18, 1 chance in 4 each turn -> 5.0.0's timing kept:
  Death from 6, the others from 12, 1 in 3, always by 67.
  rider_revival_time() is as it was; a catch-up hunk there keeps the
  branch's numbers (ruled s392, d7662ebc0).
- [x] A kick, and a polymorphed hero's natural attack, angering
  its target before the damage (kick_monster()'s opening
  setmangry(); hmonas()'s wakeup() ahead of the claw, hug,
  explosion and engulf) -> the anger comes after the attack, for
  a target that is still alive; one the attack killed is angered
  by nothing and its death is scored on what it was, a murder for
  a peaceful. A weapon blow already worked that way in 5.0. A
  catch-up hunk at either place keeps the branch's order (ruled
  s403, BUG-3665; 5fb8cdfd6).
- [x] Conflict making a monster that fails the one Charisma roll
  attack ANY monster beside it, pets and covetous monsters included
  (fightm()) -> 0.9.3's rule of 2019 to April 2025: it attacks a
  neighbour only if it also fails a second, magic-resistance roll
  (`resist(mtmp, RING_CLASS, 0, 0)`), or holds a grudge against that
  neighbour (mm_aggression()); a pet or a covetous monster joins in
  only on the second failed roll. NOT 0.9.3's present line
  (c5366037b, 2025-04-12: both conditions at once, so that monsters
  all but never fight each other; the commit does not mention
  it), which was offered beside it and not taken. Monsters
  attacking the hero are unchanged (ruled s404, BUG-3682,
  393816ff0).
- [x] #name accepting an item the hero has never seen (5.0 only
  moves it down the prompt's list) -> "You would never recognize it
  later.", 0.9.3's a60257bfa; an unseen artifact no longer answers
  with its own name (ruled s404, BUG-3678, 25b128f0e).
- [x] An elemental on its home plane doing double damage -> TRIPLE,
  for every attack and against everyone; 5.0's armor reduction of
  engulf damage stays. Neither 5.0's nor 0.9.3's rule (ruled s405,
  BUG-3686, e8ce6d7e2).
- [x] engulf_target()'s two tests of each monster against its own
  square -> 0.9.3's one test of the engulfer against its victim's
  square; a phasing engulfer is exempt (s405, BUG-3685,
  d2591e508).
- [x] Engraving on an undisturbed grave taking no time -> it takes
  the turn (ruled s405, BUG-3689, 518d5d711).
- [x] A god's spellbook for a forgotten spell -> a forgotten spell
  counts as known (ruled s405, BUG-3688, 21cd4f560).
- [x] An abused pet (tameness 1) eating a shapeshifter's corpse, and
  a starving plant eater refusing it -> no pet eats one unless it is
  starving, then any does; 5.0's wider list of such corpses stays
  (ruled s405, BUG-3690, 45a94818f).
- [x] A shopkeeper clearing the no-charge mark on what pets carry
  (clear_no_charge_pets(), and the clearing in mon_leave() and
  rloc_to_core() for a pet) -> gone: the mark on anything in a pet's
  pack means that it is the hero's own (ruled s405, BUG-3694,
  866bfa5c1).
- [x] The refund for a kicked container's gold on every kick inside a
  shop -> only for a container that was on the bill (ruled s405,
  BUG-3702, a01966e71).
- [x] The hero called a thief, or billed, for shop goods that a
  monster's teleport beam moves -> he owes nothing wherever they land,
  and an unpaid thing comes off that shopkeeper's bill; goods in the
  street are free to take. Neither 5.0's nor 0.9.3's rule (ruled s406,
  BUG-3705, b90a254ac). The same for goods a missile knocks down a
  hole while a monster is acting (ruled s406, BUG-3707, b90a254ac).
- [x] #loot refused on a container under water, the hero down there
  with it -> it opens; from above the water and at lava it is still
  refused (ruled s422, BUG-3855, a0f62fc69).
- [x] Spells that ask for a target (skilled fireball, cone of cold and
  the like) refused on the Plane of Water -> allowed, unless the hero
  is in the water itself (ruled s422, BUG-3856, a0f62fc69).
- [x] Croesus's two-handed sword from makemon() -> only his golden one
  (ruled s422, BUG-3857, a0f62fc69).
- [x] The Bell of Opening for every quest nemesis -> for the hero's own
  (wizard mode only; ruled s422, BUG-3858, a0f62fc69).
- [x] Winged gargoyles breaking out of body armor -> they wear it, and
  a hard suit folds the hero's wings (ruled s422, BUG-3859, a0f62fc69).
- [x] The hero's own container, thrown inside a shop with an unpaid
  thing in it, becoming the shop's -> settled like his other throws.
  0.9.3 had vanilla's rule (ruled s423, BUG-3867, 7d044573c).
- [x] Scuffing that turns a misspelling into Elbereth -> it never
  finishes the word. 0.9.3 had vanilla's wear (ruled s423, BUG-3869,
  ae7ae6c5e).
- [x] Grimtooth's permanent poison -> none. It has 0.9.3's disease
  attack, takes a coating like any other dagger, and the coating wears
  off. 5.0's protection from poison and its invoke never were on the
  branch's Grimtooth (ruled s451, BUG-4054, 162cdd296).

### 2.4 Text and logs

- [x] Wish livelog `, got "<object>"` tail (s231, BUG-2385, 5e9136d4a;
  5.0's "declined to make a wish" line KEPT and tagged).
- [x] Upstream's livelog line for every wish, `made a wish -
  "<request>"` with the conduct flag (upstream 71668eb0c and
  eb7a231d7, 2026-12-15, arrived with catch-up 9 and never played) ->
  the branch's own line kept: `wished for "<request>"` for every wish
  after the first, 0.9.3's wording. A catch-up hunk in makewish() or
  tally_wish() keeps the branch's side (in the plan, s394, 69af31854).
- [x] "<unique> has been killed" livelog for kills by neither hero
  nor pet (692008bd7).
- [x] "invisible " before a unique in death reasons (BUG-1857,
  428abc0f0; master 113aae435).
- [x] Unseen explosion death reason: bare "explosion" -> master's full
  name (s177, BUG-2118).
- [x] Melee verbs: the delayed m-v-m "hits" fallback; master's verb
  tables (s132, BUG-1879/1880).
- [x] Boots refusal "You have too many hooves..." -> master's "not
  shaped correctly" (BUG-1874, 87e1b5dea).
- [x] Player-monster rank title printed twice in death messages;
  vanilla Adam/Eve names -> master's racial lists (BUG-1555,
  41970ffcd).
- [x] Vlad rumor "near the mazes" -> master's "in hell"; oracle
  dragon-scale passage -> master's (s123, 29528f0f9).
- [x] Blind confused enchant weapon "Your weapon feels warm" ->
  names the item (s222, BUG-2325/2326, add5e9b91).
- [x] xlogfile conduct tokens -> master's names (2026-07-17).
- [x] -nethackrc / NETHACKOPTIONS / .nethackrc -> EvilHack names
  (2026-07-12).
- [x] MS-DOS no longer reads nethack.cnf, nor the Amiga NetHack.cnf:
  the fallback / default config name is evilhack.cnf, the file each
  package ships (s372, BUG-3536, 196d0f742; RULED 2026-12-04).
  MS-DOS still tries defaults.nh first. Atari and VMS still read
  NetHack.cnf, the classic Mac "NetHack Defaults".
- [x] The Atari no longer reads NetHack.cnf, nor the classic Mac
  "NetHack Defaults" and "NetHack Preferences": the names are
  evilhack.cnf, "EvilHack Defaults" and "EvilHack Preferences", the
  files each package ships or writes (s374, BUG-3542,
  319ea1d52; under the 2026-12-04 ruling). VMS still reads
  NetHack.cnf.
- [x] macOS no longer falls back to vanilla's
  "Library/Preferences/NetHack Defaults" (or that name with .txt)
  when there is no ~/.evilhackrc: the names are "EvilHack Defaults"
  and "EvilHack Defaults.txt". Windows save files end in
  ".EvilHack-saved-game", not ".NetHack-saved-game". The MS-DOS and
  Atari usage text and the man page's title, synopsis, example and
  playground path name the program EvilHack / evilhack (s376,
  BUG-3547, 797285720; RULED 2026-12-06; 0.9.3 had vanilla's names
  in all of them).
- [x] The macOS bundle is EvilHackTerm.app (identifier
  org.evilhack.macos, not org.nethack.macos) and the package files
  and helper applications are EvilHack-...-mac-Term.pkg / .dmg,
  EvilHackTerm, EvilHackRecover and EvilHackGuidebook, not
  NetHack's; `make archives` writes evilhack-100-src.tar.gz / .zip
  under EvilHack-1.0.0/, not nethack-501-src.* under NetHack-5.0.1/;
  the two VMS install documents are titled EvilHack 1.0.0 (s377,
  BUG-3550, BUG-3551; 64bcfffc2, 6aa7c72e4, ea47eb2af; RULED
  2026-12-06; 0.9.3 kept vanilla's names
  for the package files and the VMS document and had no archives
  target).
- [x] "Boom!" before every explosion the hero sees (s258, BUG-2560,
  81f2eaeef; master never printed it; an unseen blast still reads
  "You hear a blast.").
- [x] "You die..." on total digestion: a hero digested in their own
  form gets the engulfer's belch and the death reason "digested by
  <monster>", as master's direct done(); other engulf deaths keep the
  line (s319, BUG-2985; master 848be16a0).
- [x] Record file version test: 5.0's "older than 3.3" layout test ->
  master's EvilHack-version test, so entries keep role, race, gender
  and alignment codes (s319, BUG-2982; master 8817d4e8a).
- [x] `not_fully_identified()`: 5.0's "only armor, weapons and
  weapon-tools need rknown" -> master's "everything damageable but
  scrolls, spellbooks and potions" (s319, BUG-2979; master bfefc9a34).
- [x] An angry shopkeeper's fixed "scum" in a price quote -> master's
  eight-way insult, also used by a shopkeeper whose race the hero's
  race hates or who faces an Infidel (s318, BUG-2974, 4f949ab6a;
  listed by the 2026-11-11 audit).
- [x] "There doesn't seem to be any sort of lock here." -> master's
  "...any sort of pickable lock here." (s320, BUG-2987, da9110cab;
  master 7acedb22e; listed by the 2026-11-11 audit).
- [x] "<Golem> falls to pieces!" from the hero's rust or rot hit,
  printed even for a golem the hero cannot see ("It falls to
  pieces!") -> shown only when the hero sees it (s321, BUG-2999,
  e18f68c13; master ba46f54c8).
- [x] Class genocide's "genocided class <c>" livelog and its one
  refusal line per species -> master's livelog naming the species
  and three grouped lines after the wipes
  (s324, BUG-3042, f4d0860b9; master 979fac14c + 6e7694b0e).
  5.0's prompt, `?` list and
  "declined to perform class genocide" line KEPT.
- [x] "<Demon> appears in a cloud of smoke!" -> "cloud of
  brimstone", and master's stench line for a blind hero. By ruling
  5.0's frame stays: one line per summon, keyed on the arriving
  monster, flash of light / vapor / flame for the others
  (s324, BUG-3040, f4d0860b9; master e197133c0).
- [x] Monster class texts "umber hulk" and "human or elf" -> master's
  "umber hulk or shambling horror" and "human or other humanoid",
  Guidebook table included (s324, BUG-3047, f4d0860b9).
- [x] "You have turned to stone." as the fourth line of the hero's
  stoning countdown -> master's "You have almost completely turned to
  stone." (s324, BUG-3043, f4d0860b9; master dacf253d8).
- [x] "You die from your illness." for food poisoning -> master's
  "sickness" (s324, BUG-3044, f4d0860b9; master 65ed594dd).
- [x] "<Monster> is slowing down." just before "<Monster> turns to
  stone." on an instant petrification, and again when a monster ate
  or drank its cure -> gone, as on master; the line belongs to the
  start of the countdown
  (s326, BUG-3062 / 3068, 3f3dbf7ed; master 17488cfcc).
- [x] A shopkeeper's price quote calling a non-human hero "sir" /
  "lady" (5.0 tests the role monster, which is always human) ->
  master's "creature"; elves, vampires and humans as before
  (s331, BUG-3120, 362d8207a; master f18028dee).
- [x] A restore that cannot link a timer or a light source back to
  its object or monster: 5.0's panic -> the entry is dropped with
  an impossible() and the load goes on, master's shape (a bones
  timer with no id mapping too, beyond master)
  (s333, BUG-3138, 09af54b4f; master cf9d35493 / 7ddc880c3).
- [x] "Somebody is trying some trickery here...  This game is void."
  for a hero who comes upon a bones file that was given another name
  (vanilla's and 0.9.3's) -> the file is discarded; trickery() stays
  for the game's own level files (ruled s446, BUG-4036,
  c35040867).
- [x] A saved game that is cut off being deleted ("Error restoring old
  game.", vanilla's and 0.9.3's), and a panic at every start over a
  damaged one -> "Your saved game is damaged.  Give it up?" (ruled
  s446, BUG-4038, c35040867). A catch-up hunk in mread() or in
  dorecover()'s loop over the levels meets this.
- [x] "<The priest> casts a spell!" for a peaceful priest casting
  in his own temple -> no cast line, master's "cut down on the
  temple spam" (ruled s340, BUG-3177, aed92c0fe).
- [x] "sky" overhead for the open air inside Vlad's Tower -> "rock
  cavern" (s341, BUG-3184, 4fd514f4b; master 58dbad406).
- [x] "<Monster> slows down." after mon_adjust_speed()'s "seems to be
  moving slower." -> gone at the hero's hit, a monster's hit and a
  monster's wand or spell of slow monster; one line, and none for a
  monster sensed but not seen (ruled s347, BUG-3215, cddb0c9f6;
  master e01d2306b, the wand site beyond master).
- [x] 5.0's trapper wording ("folds itself around you", "unfolds and
  you are released", "encloses", "release", "folds") for EvilHack's
  AD_WRAP engulfers -> the ordinary engulfer lines with fitted expel
  tails; the code stays for a trapper that enfolds, which the branch
  does not have (ruled s347, BUG-3216, 8d55b03ec).
- [x] The bare "You get expelled!" / "You get released!" when an
  engulfer's timer runs out -> master's full line with its tail
  (ruled s347, BUG-3217, 19c12e6d9; master 5f5567f6e).
- [x] 5.0's animals-only test for a swallower at seven sites -> any
  digester, so a dragon's stomach is a maw: no engraving, web fluid
  and a thrown cockatrice corpse work as inside a purple worm
  (ruled s347, BUG-3218, 77c193867; master 96c9d9294).
- [x] 5.0's "(weapon in right hand)" / "(wielded)" for an object a
  MONSTER wields, worded by the hero's handedness and build -> 0.9.3's
  "(weapon in hand)" or "hands" by the monster's own, "(wielded)" for
  a stack only; the hero's own text keeps 5.0's left / right (ruled
  s350, BUG-3259, a00b2d57b).
- [x] #tip keeping its "a, b, c." list after the floor took an item
  without a word (lava or open air under a blind hero) -> full
  sentences from the next item on, 0.9.3's text (s355, BUG-3338,
  c55da7207).
- [x] "You plummet a few thousand feet to your death." on a level
  teleport out of the dungeon's top -> "several thousand feet", like
  every other fall (s356, BUG-3396, 7c328e00a).
- [x] "Strange... I didn't know you had that ring." reported for any
  ring whose property bit is missing -> not for a ring of stealth,
  whose bit EvilHack takes away from a giant on purpose; the check
  stays for the other rings (s356, BUG-3393, 7c328e00a; 0.9.3 deleted
  the check).

- [x] impossible("bad shade attack function flow?") for a weapon
  attack that reaches a ghost with no special damage -> removed, as
  0.9.3 did; a stunning or healing weapon attack gets there honestly
  (s357, BUG-3407, fbf6ea5a4).
- [x] An object or a seen trap on the span of a raised drawbridge
  over lava drawn on the map -> hidden, as over a moat; 0.9.3's
  covers_objects() since its BUG-342 (s360, BUG-3446, 2d81a98cc).
- [x] ACH_HELL and the "entered Gehennom" livelog line on arriving in
  the Valley -> on answering yes at the Valley's stairs down, or once on
  first arriving below the Valley another way; 0.9.3 credits only at the
  stairs (s361, BUG-3465, ea101d715).
- [x] Achievements listed only at the end of the game or in wizard
  mode ("it would give away the ID of luckstone ... and of real Amulet
  of Yendor") -> #conduct lists them during play as well, with a
  heading and " You have no achievements." for a hero with none
  (" You had ..." at game end); 0.9.3's c7c9b5679. 5.0's list, order
  and wording stay (ruled s384, BUG-3570, 3c2104d11).
- [x] The Guidebook's "(As of this writing, the other container must
  be carried rather than on the floor.)" about #tip -> "The other
  container can be one you are carrying or one on the floor where you
  stand." (s385, BUG-3578, 643f08882).
- [x] "Be seeing you..." after saving -> "Well... bye." (ruled s422,
  BUG-3862, a4e260c58).
- [x] Dark corridors in plain gray -> in the dark color, as dark room
  squares; lit ones stay gray or white (ruled s422,
  BUG-3863, a4e260c58).
- [x] #overview lines cut off at the edge of a tty screen -> continued
  on the next line; 0.9.3 showed all of them too (ruled s425,
  BUG-3886, d4678a7b9).
- [x] The HTML dump's plain class and dungeon names, terminal characters
  for doors, floor and features, and bulleted overview -> 0.9.3's
  headings, symbols and indented lines (s425, BUG-3883 to 3886,
  6f84349d5, d4678a7b9).
- [x] The NetHack art of the curses title -> EvilHack's (ruled s422,
  BUG-3864, a4e260c58).
- [x] The 3DS port's two status rows, its fourth help line, one-page texts
  and 16 map colors -> three rows, pages and the 256-color palette (ruled
  s428, BUG-3902, BUG-3903, f247a1458).
- [x] Farlook listing what the default character of a symbol stands for
  while a Unicode symset is in use (do_screen_description()) -> what
  looks like the symbol on the screen, as on 0.9.3 (s438, BUG-3981,
  cbfd8417d). A catch-up hunk there goes through sym_matches().
- [x] The letters of the ^V list, given out by the core from a to Z and
  on -> none, each interface letters its pages; the list has more than
  52 entries here (s438, BUG-3988, 57263ef4b).

### 2.5 Levels and content

- [x] Sokoban: rolling-boulder traps and spawn-exclusion zones
  stripped, all 24 levels no-flip, the prizes' "not-cursed" dropped
  (2026-08-02).
- [x] Castle wand chest: the extra potion of gain level (2026-08-01;
  upstream a8800a9ac).
- [x] Gehennom (2026-08-05): `hell_tweaks` stripped from Orcus and
  hella-2; Valley, hella-1/2/3, Sanctum and Orcus Town to master's
  shape; dungeon (20,5) -> (16,5).
- [x] Vlad's Tower: 5.0's 3 levels -> master's 4-level climb
  (2026-08-02).
- [x] Wizard's Tower: in-Gehennom levels -> master's portal dungeon;
  fakewiz1/2 deleted (2026-08-05).
- [x] Elemental planes order randomized again (s47).
- [x] Mines: minend luckstones can be cursed; minetn-6 Bustling Town
  -> Zoo Town; Orcish Town and minend-2 regions (2026-08-02).
- [x] Ludios portal's 2 in 3 deferral (2026-08-01).
- [x] Quest kits: Arthur's Excalibur / plate / warhorse and
  Twoflower's upstream kit; Barbarian and Monk siege floodfills ->
  master's fixed coordinates.
- [x] 5.0-only monster names and rank tiers not adopted; Caveman
  nemesis Chromatic Dragon -> Annam (BUG-1367).
- [x] Player-monster gear switch (including dragon scale mail) ->
  master's kit (BUG-1552..1557).
- [x] Fountain gush / swamp make PUDDLE, not 5.0's POOL.
- [x] Summon nasties: 5.0's 44-entry `nasties[]` -> master's curated
  50 (ruled 2026-10-18 as planned item 1.6), with the Double Trouble
  clone's `wizapp[]` disguises -> master's 12, the other half of
  master 04518bab7 (s259, BUG-2569 / 2570, 8b03f5d2c).
- [x] Monk locate level: the lava formation drawn as water three
  games in four (upstream acb0988fd, arrived with catch-up 3) ->
  always lava. The second formation and the random pick KEPT
  (s325, ruled, f4ba98734).
- [x] A giant spider on every web -> a jumping, cave, large or giant
  spider, 1 in 4 each, level-file webs included; this replaces the
  2026-08-08 note that 0.9.3 adds none there (ruled s348, BUG-3231,
  c7055c897; master 47640bd3b).
- [x] The ordinary levels between Medusa's island and the Castle
  built as a maze four times in five -> rooms and corridors always,
  0.9.3's choice since 2022 (ruled s356, BUG-3390, 3c48af528).
- [x] A random altar in an ordinary room on dungeon levels 1 and 2
  (1 in 60 per room at any depth) -> none above level 3, 0.9.3's
  rule since 2025-01 (ruled s360, BUG-3440, c8fd3ebe2; master
  24af3bb53).
- [x] The themed room "Temple of the gods" (three altars, one of
  each alignment, at any depth) -> removed; 0.9.3 has no such room
  (ruled s360, BUG-3441, c8fd3ebe2).
- [x] Early-game supply chests and Mines food (planned item 1.3;
  upstream ae3e5d281 with its fix fe2d8faed): on 2 of 3 Dungeons
  levels above the Oracle a chest or large box holding a potion of
  healing half the time, else one of nine other survival items; on
  the level with the Mines stairs a food ration, cram ration or
  lembas wafer -> neither. `fill_ordinary_room()` lost its
  `bonus_items` parameter and `makelevel()` its room countdown;
  boxes come at 0.9.3's rate (ruled 2026-10-17, s380, BUG-3561,
  39f681378). Upstream's later edits inside the removed text
  went with it (5dc94f3d8, f2671fd1a, 267daeaa0, 1d165f20e and the
  c41cb1a7f reformat); a catch-up hunk on those lines is dropped.
- [x] The class of a random object outside Gehennom: armor 11 in
  100 and gems 7 (upstream 26fd5e7d7, 2026-03-21, "Armor probability
  tweaks") -> 10 and 8, `mkobjprobs[]` as 0.9.3. The commit's other
  half, new odds for each armor piece, never landed: the armor table
  is master's. Found by the reviewer of s380 (ruled s380, BUG-3564,
  975f5939c).
- [x] `stock_room()`: the square outside a locked shop door turned into
  floor or corridor whatever was there -> stairs and furniture stay, as
  in 0.9.3, which never touches it; 5.0's rewrite is left for squares
  nobody could stand on (ruled s444, BUG-4022).

## 3. Reversed (5.0 kept after a removal was ruled or proposed)

- [r] Charged-ring shock recharge: dropped (BUG-1951), then kept and
  made symmetric for monsters (BUG-1956, 5e2c0a3f2).
- [r] `losexp()` max HP floor: master's 1 ruled, then reversed; 5.0's
  max(XL, 10) and the fire-trap coupling (d53c1a7a6) kept (s198).
- [r] Human-form lycanthrope drain resistance kept (BUG-1899; master's
  loss was a regression).
- Ended up removed after a first keep: polearm stand-off (kept, then
  BUG-1949), paranoid trap (kept s184, removed s237), the mysterious
  force decay term (kept 2026-07-23, removed s140).
- [r] Gold weight minimum: 1..49 coins weigh 1 aum (5.0 90aded364)
  kept over master's 0 (ruled 2026-10-21, s249); extended to
  encumbrance in s250 (2.1).
- [r] Strength to-hit at exactly 18/50: abon()'s +2 (5.0, so gnomes and
  orcs gain a point at their cap) kept over master's / vanilla 3.6's +1
  (ruled 2026-10-23, s252).
- [r] Count-less wishes: 5.0 treats a wish with no number as one
  ("arrow" gives 1, "arrows" 2; sling bullets 1 five times in 6)
  where 0.9.3 gives the item's natural stack; kept (ruled
  2026-11-18, s346). A typed number works the same on both.
- [r] Gazes on a helpless hero: 5.0's gazemu() cancels every gaze
  while the hero is asleep, fainted or unconscious; kept over
  master's form, where a sleeper is stoned or burned (ruled
  2026-11-09, s314: closed eyes protect as blindness does).
- [r] Golem hit points and the 2 HP floor: the maintainer kept 5.0's
  raised golem values (gold 60, clay 70, stone 100, glass 80, iron
  120; master 40 / 50 / 60 / 60 / 80) and 5.0's "every die rolled a 1
  gets +1" floor when master's hit dice were ported (s315,
  2026-11-09).
- [r] Rock moles eat iron bars: 5.0's metal-eater rule kept for the
  rock mole, monster and hero form, over master's "bars stop a rock
  mole"; undiggable bars now stop it (they did not on 5.0). A
  xorn-form hero's deliberate bar meal (the eat command while
  standing on bars) is kept too (ruled 2026-11-11, s321).
- [r] Bare-handed training on a minimum roll: 5.0 trains nothing
  when a bare-handed or martial arts hit rolls its minimum (one hit
  in four for martial arts, one in two bare-handed); kept over
  master's every-hit training, the damage bonus being given either
  way (ruled 2026-11-11, s323).
- [r] A dazed engulfer over a hazard: 5.0 lets any walking engulfer
  swallow a hero above water, lava or open air and die there; kept
  for a stunned or confused engulfer only, master's refusal for the
  rest (ruled 2026-11-11, s323; see 2.3).
- [r] Surviving fatal food poisoning: 5.0's Con-in-100 save
  (63d3d7b68) kept, though master has none and removal was
  recommended; its cost raised from Con -1 to Con -3 by the same
  ruling (2026-11-11, s324, BUG-3044).
- [r] The whip flicked down over water or lava: 5.0's "You cause a
  small splash." kept over master's grab from the liquid and the
  whip's lava damage (ruled s329, against the recommendation).
- [r] The chaotic wraith offering: 5.0's +1 for a chaotic hero with
  broken vegetarian conduct who offers a wraith corpse kept beside
  master's lawful / neutral rule (ruled s332, against the
  recommendation), then extended to the unaligned Infidel, for whom
  it also moves Moloch's deadline by 500 turns (follow-up ruling
  s332, BUG-3133, f22d8ff9a; beyond master).
- [r] A wand of death zapped at other monsters: the branch's monster
  keeps zapping after it has seen the hero reflect; master's stop
  (a side effect of its M_SEEN_REFL term, which spared pets) is not
  ported (ruled s332, record only).
- [r] Summon nasties, aggravation and double trouble cast at the
  hero from up to 7 squares: removed with master's close-range list
  (s296, BUG-2868), back by ruling for a caster that is not
  attacking - vanilla's and old master's not-attacking pick; the
  lined-up attack cast and monster targets keep master's rule
  (ruled s339, BUG-3164, a6d54bbaf; beyond master, whose
  2025-12 refactor carried a monster-vs-monster list onto the
  hero).
- [r] Rope golem remains: 5.0's 0 to 2 of leash, bullwhip or
  grappling hook kept when the other golems' remains went back to
  0.9.3's, which leaves nothing for a rope golem (ruled s349).
- [r] A blocked monster-against-monster gaze: 5.0's lower-case "but
  nothing happens." after the "gazes at..." frame kept; 0.9.3 prints
  "But nothing happens." (ruled s356, against the recommendation).
- [r] A pet picking up the hero's own item off a shop floor: 5.0's
  rule kept - mpickobj() clears the no-charge mark for pets as for
  any monster (vanilla 3ffbfc724), so the shopkeeper owns the item
  once the pet drops it and taking it back from the pet inside the
  shop puts it on the bill; 0.9.3 keeps the mark while a pet carries
  it (ruled s356).

- [r] A wish with nothing left after its prefixes ("2", "(lit)"):
  5.0's "Nothing fitting that description exists in the game." and
  a new prompt kept; 0.9.3 and vanilla 3.6 grant a random object and
  the wish is spent (ruled s357, against the recommendation; the
  impossible() it raised is gone, BUG-3418, 8b5a62d89).

- [r] burnarmor()'s shield roll: vanilla's rule kept - the roll burns
  the shield, or rerolls another slot when there is none or it
  cannot burn, and is never a body hit; 0.9.3 since 3a452ae45
  (2024-12, a null guard) counts every shield roll as a body hit,
  so fire reaches the inventory more often (ruled s358; a master
  quirk left as it is on master).

- [r] A quest leader angered through #chat (banished for a changed
  alignment, or refused the quest artifact): 5.0's setmangry() kept -
  "You feel guilty.", -5 alignment (-1 for a chaotic), the abuse
  record, "<Leader> gets angry!" and the quest guardians turned
  hostile; 0.9.3 turns him hostile quietly, as walking up to him
  still does here (ruled s360, against the recommendation).

- [r] `_` travel walking a hero who can occupy a boulder's square (Giant
  race, a tiny form, nearly empty-handed) over the boulder without
  pushing: 5.0's could_move_onto_boulder() kept; 0.9.3 never enters a
  boulder's square in a run or in travel (ruled s361, against the
  recommendation).
- [r] A wish with no count for something made in stacks ("blessed +2
  silver arrow") gives exactly one: vanilla's `cnt > 0` kept; 0.9.3's
  `cnt > 1` leaves the rolled stack of 6 to 11 (ruled s361, against the
  recommendation).
- [r] A random level teleport inside Vlad's Tower can come up "stays on
  this level" 1 time in 5, as everywhere else: 0.9.3's `!In_V_tower()`
  in random_teleport_level(), a leftover of 841652730 whose own purpose
  is served elsewhere, is not ported (ruled s361, against the
  recommendation).
- [r] Random floor engravings are made on plain floor only (5.0's
  `typ == ROOM`); 0.9.3 engraves any room square that is not water,
  lava or furniture, so sand, grass and ice rooms got them (ruled
  s362; offered as thin).
- [r] A partly eaten corpse scales only the base sacrifice value; the
  undead +1, the unicorn +3 and Secespita's half again are added
  whole. 0.9.3 scales the sum (ruled s362; offered as thin).
- [r] Gloves do not protect a hero who eats a carried item of a hated
  material: the branch passes direct contact ("mouth contact"), its
  own choice since the materials port; 0.9.3 9168f7856 passes
  `!uarmg` (ruled s362, as suggested).
- [r] "You yawn." four turns' warning before restful sleep puts the
  hero to sleep (upstream 5b5e54779); 0.9.3 gives no warning. Kept,
  and fixed so that a hero who is already asleep or fainted does not
  yawn (ruled s378, against the recommendation to remove it;
  BUG-3555, 548f6f302).
- [r] Potions on hot ground (upstream 6acf5a778 + 4a00b66b3, found by
  1.3's series census): a potion that lands on room or corridor floor
  in Gehennom or on the Plane of Fire shatters half the time (30% if
  blessed, Luck-adjusted for one the hero has carried; oil never).
  0.9.3 has no such rule. Kept (ruled s380, against the
  recommendation to remove it; no code change).
- [r] Monk quest home level: the 4 food rations (upstream 87f3b4809,
  same series) and the spinach tins of c2894a422 stay, kept as
  content by the 2026-08-07 Monk quest scope ruling. 1.3's census
  did not reopen it, though upstream's reason for the rations was the
  food death-drop ban that s380 removed.
- [r] The anti-magic field (upstream 5ad45fc69 + 5c7c9d10a, fixed up
  by 14d003c4b + bbd76562b; found by the reviewer of 1.2): every hero
  who steps on one loses 2 to 12 energy, and when maximum energy is
  above the roll up to half of it comes off the maximum for good; a
  hero with magic resistance takes the 1-4 damage as well. With it
  stays `drain_en()`'s throttle, so an energy vortex drains more from
  a hero with a large pool. 0.9.3: without magic resistance
  `rnd(XL) + 1` energy and the maximum only when the current runs
  out, with it the damage alone, and any drain above the hero's
  level rolled again. Kept (ruled s381, against the recommendation;
  5.0's is the harsher side; no code change).
- [r] The mild buzz from a spellcaster's corpse (the eat.c part of
  5ad45fc69, upstream's makeweight for the field above): the corpse
  of any monster with a spell attack gives the newt's "You feel a
  mild buzz." (1 to 3 energy, now and then a point of maximum).
  0.9.3: newts only. Kept (ruled s381, against the recommendation;
  no code change).
- [r] Monsters and land mines (upstream 141b56894, found by the
  reviewer of 1.2): a monster sets a mine off by body weight -
  never under 400 (newts, jackals, kittens), a gnome 39%, a dwarf
  56%, a hill orc 60%, a human 72%, a hill giant 82%, a dragon 91%.
  0.9.3: 1 time in 3 whatever the monster. Kept (ruled s381, against
  the recommendation; no code change).
- [r] "<Monster> turns into <a monster>!" when a monster the hero can
  see steps on a polymorph trap (upstream 041a07468, found by the
  reviewer of 1.2); 0.9.3 prints the line for a zapped wand and
  nothing for the trap. Kept (ruled s381; offered without a
  recommendation; no code change).
- [r] The 17 placeholder objects of the generic-object display
  ("generic potion" and the rest, `objects[1..17]`), their glyph
  numbers and their tiles in win/share/objects.txt: kept, never
  mapped. Object, glyph and tile numbers stay vanilla's, and the
  vanilla code that expects real objects to start at `FIRST_OBJECT`
  is untouched (ruled s382, as recommended; offered: remove them and
  take 0.9.3's object numbering; no code change).
- [r] The walk-by marking of `see_nearby_objects()` (the other half
  of 85c908cb0): coming within about two squares of an object in
  view marks it as seen up close, so a farlook from afar then gives
  its description and its type joins the discoveries list. 0.9.3
  marks an object only when it is stepped on or looked at from close
  by. Kept (ruled s382, against the recommendation); only the redraw
  went (2.1).
- [r] The line a pet gets on gaining a resistance it already has from
  worn gear ("looks healthy." and the like; mon_give_prop() silences
  it only for a resistance the pet has by itself, by 5.0's stated
  choice). 0.9.3's dog_givit() prints nothing there. Kept (ruled s384,
  against the recommendation; no code change).
- [r] One Oracle achievement line (ACH_ORCL, "consulted the Oracle of
  Delphi"), where 0.9.3 lists a minor and a major consultation
  apart. Kept (ruled s384, as recommended; no code change).
- [r] Around the achievements list (2.4): the end-of-game question
  that says "conduct and achievements" only when the hero has some
  (0.9.3 always asks for the conduct alone), and #chronicle's hiding
  of the two prize events during play, whose text names the item.
  Both kept (ruled s384, as recommended; no code change).

## 4. Open

None. The last two were ruled 2026-10-18: `nasties[]` became 1.6
(landed s259, now under 2.5), and `poisoned()`'s survivor drains were
ratified (listed under 2.3).

## 5. Not counted: vanilla rules replaced by EvilHack's own systems

These remove vanilla behavior too, but they are master's systems
coming back, not 5.0 additions taken out. Examples: weapon-skill and
hero to-hit tables (BUG-1660..1671), spawn pacing (BUG-1691..1696),
finite trap ammo, erosion destroying armor (BUG-1410/1414), hard
helmets (BUG-1684), monster poisoned weapons (BUG-1680/1681), launcher
ranges (BUG-1685), the XP curve and other numeric constants
(BUG-1714, ea8a75559), monster spell cooldowns (BUG-1642), Wizard's
`intervene()` (BUG-1558..1561), role intrinsic tables (BUG-1760; Arc
and Val keep 5.0's by ruling), life-saving HP (a maintainer-designed
Con curve, s198), magic fountains and restore ability (BUG-2228..2244),
the Astral Red Horse in place of the guardian Angel and its Conflict
Angels (BUG-2448), master's random-saddle odds (BUG-2451), the
sparkle frame count (BUG-2487), the inventory weight / slots header
(BUG-2490), the strength damage table (BUG-2520), a free hand for
throwing and firing (BUG-3202), one wresting attempt on an empty
wand (BUG-3204), the cursed-wand backfire zap and 1-in-30
explosion (BUG-3205 / 3206), sling bullet stacks of 8-14 and their
3-in-4 save from breaking (BUG-3209 / 3211), the Sokoban boulder
penalty (BUG-3212).
