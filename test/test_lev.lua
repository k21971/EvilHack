-- $NHDT-Header: NetHack 5.0 test_lev.lua 2021/07/24_07:49:06 NetHack-5.0:1.2 $
-- Copyright (c) Pasi Kallinen 2021.
-- NetHack may be freely redistributed.  See license for details.

-- Test all of the special levels

-- a level file's name, or a name and its number of variants
local levels = {
   "air",
   "astral",
   { "bigrm", 13 },
   { "castle", 3 },
   "earth",
   "fire",
   "forest",
   { "goblintown-1", 2 },
   "goblintown-2",
   "hdgn",
   { "hella", 4 },
   { "hellb", 3 },
   { "hellc", 3 },
   "hellfill",
   { "icequeen", 3 },
   { "knox", 3 },
   { "medusa", 4 },
   "minefill",
   { "minend", 5 },
   { "minetn", 8 },
   "nymph",
   { "oracle", 3 },
   "orcus",
   { "purgatory", 2 },
   "sanctum",
   { "soko1", 6 },
   { "soko2", 6 },
   { "soko3", 6 },
   { "soko4", 6 },
   "tower1",
   "tower2",
   "tower3",
   "tower4",
   { "tut", 2 },
   "valley",
   { "vecna", 3 },
   "water",
   "wizard1",
   "wizard2",
   "wizard3",
   "wizportal"
}

local roles = { "Arc", "Bar", "Cav", "Con", "Dkn", "Dru", "Hea", "Inf", "Kni",
                "Mon", "Pri", "Ran", "Rog", "Sam", "Tou", "Val", "Wiz" }
local questlevs = { "fila", "filb", "goal", "loca", "strt" }

local special_levels = {}

for _,lev in ipairs(levels) do
   if (type(lev) == "table") then
      for i = 1, lev[2] do
         table.insert(special_levels, lev[1] .. "-" .. i);
      end
   else
      table.insert(special_levels, lev);
   end
end

for _,role in ipairs(roles) do
   for _,qlev in ipairs(questlevs) do
      table.insert(special_levels, role .. "-" .. qlev);
   end
end

local failed = {}

-- the levels' own messages would each want an answer
nh.debug_flags({ prevent_pline = true });
for _,lev in ipairs(special_levels) do
   des.reset_level();
   if (not pcall(require, lev)) then
      table.insert(failed, lev);
   end
   des.finalize_level();
end
nh.debug_flags({ prevent_pline = false });

if (#failed > 0) then
   error("Cannot load " .. #failed .. " of " .. #special_levels
         .. " level files: " .. table.concat(failed, ", "));
end
nh.pline("test_lev: OK, " .. #special_levels .. " level files");
