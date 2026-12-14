// Real aggregated per-hero build data scraped from mlbb.io's "Lock this in before the
// match" build pages (https://mlbb.io/en/hero/<slug>/build), snapshot taken 2026-12-05.
// This is mlbb.io's own aggregation of community-submitted builds for that hero (fraction
// strings like "4 of 7 builds" are mlbb.io's own sample size, not a confidence score).
// 3 heroes (Diggie, Joy, Wanwan) had no aggregated build page at scrape time and are
// simply absent from Table() -- never fabricated. Item names are resolved to slugs/icons
// via items::Lookup(name) in items.h, not duplicated here. Regenerate with
// tools/gen_builds_h.py from tools/item_builds_raw.txt if the scrape is ever refreshed.
#pragma once
#include <string>
#include <vector>

namespace builds {

struct BuildItem { const char* name; bool powerSpike; };  // name resolves via items::Lookup
struct Swap { const char* condition; const char* itemName; int pct; };

struct HeroBuild {
    const char* heroName;
    const char* emblemName;
    const char* emblemFraction;   // mlbb.io's own sample string, e.g. "4 of 7 builds"
    const char* spellName;
    const char* spellFraction;    // e.g. "86% of 7 builds"
    std::vector<BuildItem> items; // buy order; at most one entry has powerSpike=true
    std::vector<Swap> swaps;      // situational alternatives, highest pct first
};

inline const std::vector<HeroBuild>& Table() {
    static const std::vector<HeroBuild> t = {
        {"Aamon", "Assassin", "4 of 6 builds", "Retribution", "60% of 5 builds", {
            {"Arcane Boots", false},
            {"Genius Wand", true},
            {"Feather of Heaven", false},
            {"Windtalker", false},
            {"Holy Crystal", false},
            {"Divine Glaive", false},
        }, {
        }},
        {"Akai", "Tank", "2 of 3 builds", "Revitalize", "33% of 3 builds", {
            {"Warrior Boots", false},
            {"Tough Boots", false},
            {"Guardian Helmet", true},
            {"Thunder Belt", false},
            {"Queen's Wings", false},
            {"Chastise Pauldron", false},
        }, {
        }},
        {"Aldous", "Assassin", "9 of 15 builds", "Flicker", "85% of 13 builds", {
            {"Tough Boots", false},
            {"Rapid Boots", false},
            {"Thunder Belt", true},
            {"Endless Battle", false},
            {"Brute Force Breastplate", false},
            {"Malefic Roar", false},
        }, {
            {"vs stacked resistances", "Blade of the Heptaseas", 33},
            {"vs healing", "Dominance Ice", 33},
            {"vs magic", "Oracle", 27},
        }},
        {"Alice", "Tank", "17 of 21 builds", "Flicker", "37% of 19 builds", {
            {"Magic Boots", false},
            {"Brute Force Breastplate", true},
            {"Oracle", false},
            {"Clock of Destiny", false},
            {"Chastise Pauldron", false},
            {"Queen's Wings", false},
        }, {
            {"vs magic", "Cursed Helmet", 29},
            {"vs healing", "Dominance Ice", 29},
            {"vs magic", "Radiant Armor", 24},
        }},
        {"Alpha", "Fighter", "25 of 28 builds", "Vengeance", "39% of 28 builds", {
            {"Tough Boots", false},
            {"War Axe", true},
            {"Queen's Wings", false},
            {"Oracle", false},
            {"Blade of Despair", false},
            {"Brute Force Breastplate", false},
        }, {
            {"vs healing", "Rose Gold Meteor", 32},
            {"vs physical", "Immortality", 29},
            {"vs stacked resistances", "Hunter Strike", 18},
        }},
        {"Alucard", "Assassin", "10 of 18 builds", "Retribution", "72% of 18 builds", {
            {"Tough Boots", false},
            {"Hunter Strike", true},
            {"War Axe", false},
            {"Endless Battle", false},
            {"Queen's Wings", false},
            {"Blade of Despair", false},
        }, {
            {"vs stacked resistances", "Malefic Roar", 39},
            {"vs healing", "Rose Gold Meteor", 33},
            {"vs physical", "Brute Force Breastplate", 17},
        }},
        {"Angela", "Support", "5 of 6 builds", "Flicker", "50% of 6 builds", {
            {"Demon Boots", false},
            {"Flask of the Oasis", true},
            {"Oracle", false},
            {"Fleeting Time", false},
            {"Glowing Wand", false},
            {"Holy Crystal", false},
        }, {
            {"when you need sustain", "Ice Queen Wand", 33},
            {"vs stacked resistances", "Divine Glaive", 33},
        }},
        {"Argus", "Marksman", "27 of 46 builds", "Petrify", "53% of 45 builds", {
            {"Windtalker", true},
            {"Corrosion Scythe", false},
            {"Haas's Claws", false},
            {"Berserker's Fury", false},
            {"Sea Halberd", false},
            {"Great Dragon Spear", false},
        }, {
            {"vs stacked resistances", "Malefic Roar", 39},
            {"when you need sustain", "Demon Hunter Sword", 30},
            {"vs stacked resistances", "Blade of the Heptaseas", 15},
        }},
        {"Arlott", "Fighter", "16 of 25 builds", "Petrify", "59% of 22 builds", {
            {"Tough Boots", false},
            {"War Axe", true},
            {"Dominance Ice", false},
            {"Queen's Wings", false},
            {"Oracle", false},
            {"Malefic Roar", false},
        }, {
            {"vs stacked resistances", "Blade of the Heptaseas", 32},
            {"vs healing", "Sea Halberd", 32},
            {"vs physical", "Brute Force Breastplate", 28},
        }},
        {"Atlas", "Tank", "5 of 7 builds", "Revitalize", "50% of 6 builds", {
            {"Rapid Boots", false},
            {"Demon Boots", false},
            {"Radiant Armor", true},
            {"Dominance Ice", false},
            {"Immortality", false},
            {"Guardian Helmet", false},
        }, {
            {"vs physical", "Brute Force Breastplate", 29},
            {"vs magic", "Thunder Belt", 29},
            {"vs magic", "Cursed Helmet", 29},
        }},
        {"Aulus", "Fighter", "16 of 22 builds", "Retribution", "35% of 20 builds", {
            {"Magic Boots", false},
            {"War Axe", true},
            {"Brute Force Breastplate", false},
            {"Rose Gold Meteor", false},
            {"Queen's Wings", false},
            {"Malefic Roar", false},
        }, {
            {"vs magic", "Oracle", 27},
        }},
        {"Aurora", "Mage", "2 of 2 builds", "Flicker", "100% of 2 builds", {
            {"Arcane Boots", false},
            {"Lightning Truncheon", true},
            {"Enchanted Talisman", false},
            {"Holy Crystal", false},
            {"Divine Glaive", false},
            {"Wishing Lantern", false},
        }, {
        }},
        {"Badang", "Support", "11 of 17 builds", "Flicker", "94% of 17 builds", {
            {"Rapid Boots", false},
            {"Demon Hunter Sword", true},
            {"Thunder Belt", false},
            {"Dominance Ice", false},
            {"Blade of the Heptaseas", false},
            {"Hunter Strike", false},
        }, {
            {"vs physical", "Chastise Pauldron", 29},
            {"vs stacked resistances", "Malefic Roar", 29},
            {"vs physical", "Antique Cuirass", 18},
        }},
        {"Balmond", "Fighter", "6 of 11 builds", "Vengeance", "40% of 10 builds", {
            {"Tough Boots", false},
            {"Cursed Helmet", true},
            {"War Axe", false},
            {"Queen's Wings", false},
            {"Oracle", false},
            {"Guardian Helmet", false},
        }, {
            {"vs healing", "Dominance Ice", 36},
            {"vs physical", "Chastise Pauldron", 27},
            {"vs physical", "Antique Cuirass", 27},
        }},
        {"Bane", "Support", "2 of 5 builds", "Retribution", "50% of 4 builds", {
            {"Tough Boots", false},
            {"Enchanted Talisman", true},
            {"War Axe", false},
            {"Endless Battle", false},
            {"Holy Crystal", false},
            {"Sea Halberd", false},
        }, {
            {"vs magic", "Oracle", 40},
            {"vs stacked resistances", "Malefic Roar", 40},
        }},
        {"Barats", "Fighter", "5 of 11 builds", "Flicker", "50% of 10 builds", {
            {"Rapid Boots", false},
            {"Tough Boots", false},
            {"War Axe", true},
            {"Thunder Belt", false},
            {"Brute Force Breastplate", false},
            {"Guardian Helmet", false},
        }, {
            {"vs physical", "Antique Cuirass", 36},
            {"vs physical", "Immortality", 36},
            {"vs magic", "Radiant Armor", 36},
        }},
        {"Baxia", "Tank", "4 of 6 builds", "Revitalize", "33% of 6 builds", {
            {"Tough Boots", false},
            {"Cursed Helmet", true},
            {"Dominance Ice", false},
            {"Antique Cuirass", false},
            {"Radiant Armor", false},
            {"Guardian Helmet", false},
        }, {
            {"vs healing", "Glowing Wand", 33},
        }},
        {"Beatrix", "Marksman", "5 of 10 builds", "Flicker", "90% of 10 builds", {
            {"Swift Boots", false},
            {"Corrosion Scythe", true},
            {"Malefic Gun", false},
            {"Blade of Despair", false},
            {"Rose Gold Meteor", false},
            {"Sea Halberd", false},
        }, {
            {"when you need sustain", "Wind of Nature", 30},
            {"vs stacked resistances", "Hunter Strike", 20},
            {"vs stacked resistances", "Malefic Roar", 20},
        }},
        {"Belerick", "Tank", "6 of 7 builds", "Flicker", "67% of 6 builds", {
            {"Rapid Boots", false},
            {"Blade Armor", true},
            {"Radiant Armor", false},
            {"Guardian Helmet", false},
            {"Chastise Pauldron", false},
            {"Cursed Helmet", false},
        }, {
            {"vs healing", "Dominance Ice", 43},
            {"vs physical", "Immortality", 29},
            {"vs magic", "Athena's Shield", 29},
        }},
        {"Benedetta", "Fighter", "9 of 15 builds", "Petrify", "93% of 14 builds", {
            {"Blade of the Heptaseas", true},
            {"Hunter Strike", false},
            {"Sea Halberd", false},
            {"Malefic Roar", false},
            {"Blade of Despair", false},
            {"Endless Battle", false},
        }, {
            {"when you need sustain", "War Axe", 40},
            {"vs magic", "Tough Boots", 33},
            {"vs healing", "Rose Gold Meteor", 27},
        }},
        {"Brody", "Fighter", "6 of 12 builds", "Flicker", "91% of 11 builds", {
            {"Tough Boots", false},
            {"Blade of the Heptaseas", true},
            {"Sky Piercer", false},
            {"Haas's Claws", false},
            {"Malefic Gun", false},
            {"Blade of Despair", false},
        }, {
            {"vs healing", "Rose Gold Meteor", 25},
            {"vs healing", "Sea Halberd", 17},
            {"vs physical", "Antique Cuirass", 17},
        }},
        {"Bruno", "Fighter", "3 of 4 builds", "Purify", "50% of 4 builds", {
            {"Warrior Boots", false},
            {"Haas's Claws", true},
            {"Berserker's Fury", false},
            {"Windtalker", false},
            {"Malefic Gun", false},
            {"Blade of Despair", false},
        }, {
        }},
        {"Carmilla", "Tank", "7 of 8 builds", "Petrify", "43% of 7 builds", {
            {"Rapid Boots", false},
            {"Dominance Ice", true},
            {"Radiant Armor", false},
            {"Chastise Pauldron", false},
            {"Guardian Helmet", false},
            {"Antique Cuirass", false},
        }, {
            {"vs physical", "Immortality", 50},
            {"vs magic", "Cursed Helmet", 38},
            {"vs magic", "Athena's Shield", 25},
        }},
        {"Cecilion", "Basic Common", "8 of 11 builds", "Flicker", "78% of 9 builds", {
            {"Demon Boots", false},
            {"Clock of Destiny", true},
            {"Glowing Wand", false},
            {"Enchanted Talisman", false},
            {"Divine Glaive", false},
            {"Wishing Lantern", false},
        }, {
            {"vs stacked resistances", "Arcane Boots", 18},
        }},
        {"Chang'e", "Marksman", "3 of 3 builds", "Flameshot", "67% of 3 builds", {
            {"Arcane Boots", false},
            {"Genius Wand", true},
            {"Lightning Truncheon", false},
            {"Blood Wings", false},
            {"Holy Crystal", false},
            {"Divine Glaive", false},
        }, {
        }},
        {"Chip", "Tank", "2 of 2 builds", "Flicker", "50% of 2 builds", {
            {"Tough Boots", false},
            {"Warrior Boots", false},
            {"Fleeting Time", true},
            {"Antique Cuirass", false},
            {"Dominance Ice", false},
            {"Athena's Shield", false},
        }, {
        }},
        {"Chou", "Mage", "23 of 37 builds", "Flicker", "94% of 36 builds", {
            {"Warrior Boots", false},
            {"Blade of the Heptaseas", true},
            {"Blade of Despair", false},
            {"Endless Battle", false},
            {"Hunter Strike", false},
            {"Malefic Roar", false},
        }, {
            {"vs magic", "Tough Boots", 30},
            {"when you need sustain", "War Axe", 16},
        }},
        {"Cici", "Fighter", "7 of 8 builds", "Vengeance", "100% of 8 builds", {
            {"Rapid Boots", false},
            {"War Axe", true},
            {"Brute Force Breastplate", false},
            {"Hunter Strike", false},
            {"Oracle", false},
            {"Malefic Roar", false},
        }, {
            {"vs healing", "Sea Halberd", 25},
            {"vs physical", "Immortality", 25},
            {"vs magic", "Tough Boots", 25},
        }},
        {"Claude", "Basic Common", "3 of 5 builds", "Purify", "60% of 5 builds", {
            {"Corrosion Scythe", true},
            {"Demon Hunter Sword", false},
            {"Tough Boots", false},
            {"Golden Staff", false},
            {"Malefic Gun", false},
            {"Wind of Nature", false},
        }, {
        }},
        {"Clint", "Basic Common", "4 of 9 builds", "Flicker", "78% of 9 builds", {
            {"Endless Battle", true},
            {"Malefic Gun", false},
            {"Blade of the Heptaseas", false},
            {"Berserker's Fury", false},
            {"Blade of Despair", false},
            {"Malefic Roar", false},
        }, {
            {"vs healing", "Sea Halberd", 33},
            {"vs stacked resistances", "Hunter Strike", 22},
            {"when you need sustain", "Wind of Nature", 22},
        }},
        {"Cyclops", "Basic Common", "6 of 8 builds", "Flicker", "43% of 7 builds", {
            {"Magic Boots", false},
            {"Enchanted Talisman", true},
            {"Concentrated Energy", false},
            {"Wishing Lantern", false},
            {"Divine Glaive", false},
            {"Holy Crystal", false},
        }, {
            {"vs healing", "Glowing Wand", 50},
            {"when you need sustain", "Queen's Wings", 38},
        }},
        {"Dyrroth", "Fighter", "14 of 27 builds", "Petrify", "33% of 27 builds", {
            {"Tough Boots", false},
            {"War Axe", true},
            {"Sea Halberd", false},
            {"Rose Gold Meteor", false},
            {"Oracle", false},
            {"Queen's Wings", false},
        }, {
            {"vs stacked resistances", "Hunter Strike", 30},
            {"vs stacked resistances", "Malefic Roar", 26},
            {"vs physical", "Brute Force Breastplate", 26},
        }},
        {"Edith", "Basic Common", "9 of 13 builds", "Inspire", "36% of 11 builds", {
            {"Tough Boots", false},
            {"Dominance Ice", true},
            {"Feather of Heaven", false},
            {"Thunder Belt", false},
            {"Radiant Armor", false},
            {"Blade Armor", false},
        }, {
            {"when you need sustain", "Queen's Wings", 23},
            {"vs physical", "Antique Cuirass", 23},
            {"vs physical", "Immortality", 15},
        }},
        {"Esmeralda", "Basic Common", "6 of 12 builds", "Vengeance", "27% of 11 builds", {
            {"Tough Boots", false},
            {"Enchanted Talisman", true},
            {"Feather of Heaven", false},
            {"Oracle", false},
            {"Dominance Ice", false},
            {"Brute Force Breastplate", false},
        }, {
            {"vs magic", "Radiant Armor", 25},
            {"when you need sustain", "Ice Queen Wand", 25},
            {"vs magic", "Athena's Shield", 17},
        }},
        {"Estes", "Support", "5 of 6 builds", "Revitalize", "60% of 5 builds", {
            {"Magic Boots", false},
            {"Flask of the Oasis", true},
            {"Enchanted Talisman", false},
            {"Dominance Ice", false},
            {"Holy Crystal", false},
            {"Blood Wings", false},
        }, {
        }},
        {"Eudora", "Mage", "4 of 6 builds", "Flicker", "67% of 6 builds", {
            {"Arcane Boots", false},
            {"Rapid Boots", false},
            {"Genius Wand", true},
            {"Lightning Truncheon", false},
            {"Holy Crystal", false},
            {"Divine Glaive", false},
        }, {
            {"vs healing", "Glowing Wand", 33},
        }},
        {"Fanny", "Assassin", "12 of 12 builds", "Retribution", "55% of 11 builds", {
            {"Tough Boots", false},
            {"Blade of the Heptaseas", true},
            {"Sky Piercer", false},
            {"Malefic Roar", false},
            {"War Axe", false},
            {"Queen's Wings", false},
        }, {
            {"vs stacked resistances", "Hunter Strike", 42},
            {"vs healing", "Rose Gold Meteor", 33},
            {"vs physical", "Antique Cuirass", 25},
        }},
        {"Faramis", "Basic Common", "3 of 3 builds", "Flicker", "100% of 3 builds", {
            {"Arcane Boots", false},
            {"Glowing Wand", true},
            {"Lightning Truncheon", false},
            {"Holy Crystal", false},
            {"Divine Glaive", false},
            {"Blood Wings", false},
        }, {
        }},
        {"Floryn", "Mage", "1 of 2 builds", "Flicker", "100% of 2 builds", {
            {"Arcane Boots", false},
            {"Demon Boots", false},
            {"Blade of the Heptaseas", true},
            {"Flask of the Oasis", false},
            {"Hunter Strike", false},
            {"Glowing Wand", false},
        }, {
        }},
        {"Gord", "Basic Common", "5 of 5 builds", "Flicker", "80% of 5 builds", {
            {"Magic Boots", false},
            {"Arcane Boots", false},
            {"Glowing Wand", true},
            {"Ice Queen Wand", false},
            {"Lightning Truncheon", false},
            {"Divine Glaive", false},
        }, {
        }},
        {"Granger", "Basic Common", "4 of 7 builds", "Flicker", "71% of 7 builds", {
            {"Rapid Boots", false},
            {"Hunter Strike", true},
            {"Sea Halberd", false},
            {"Sky Piercer", false},
            {"Malefic Roar", false},
            {"Blade of Despair", false},
        }, {
            {"vs stacked resistances", "Blade of the Heptaseas", 43},
            {"vs healing", "Rose Gold Meteor", 29},
        }},
        {"Grock", "Tank", "3 of 4 builds", "Flicker", "50% of 4 builds", {
            {"Rapid Boots", false},
            {"Dominance Ice", true},
            {"Antique Cuirass", false},
            {"Immortality", false},
            {"Guardian Helmet", false},
            {"Radiant Armor", false},
        }, {
            {"vs physical", "Chastise Pauldron", 50},
        }},
        {"Guinevere", "Basic Common", "4 of 9 builds", "Flicker", "78% of 9 builds", {
            {"Magic Boots", false},
            {"Concentrated Energy", true},
            {"Starlium Scythe", false},
            {"Divine Glaive", false},
            {"Queen's Wings", false},
            {"Holy Crystal", false},
        }, {
            {"vs stacked resistances", "Arcane Boots", 22},
            {"vs physical", "Brute Force Breastplate", 22},
        }},
        {"Gusion", "Assassin", "7 of 9 builds", "Retribution", "56% of 9 builds", {
            {"Arcane Boots", false},
            {"Genius Wand", true},
            {"Starlium Scythe", false},
            {"Lightning Truncheon", false},
            {"Holy Crystal", false},
            {"Divine Glaive", false},
        }, {
            {"when you need sustain", "Queen's Wings", 22},
        }},
        {"Hanabi", "Marksman", "11 of 16 builds", "Aegis", "69% of 16 builds", {
            {"Corrosion Scythe", true},
            {"Swift Boots", false},
            {"Demon Hunter Sword", false},
            {"Golden Staff", false},
            {"Malefic Gun", false},
            {"Rose Gold Meteor", false},
        }, {
            {"vs healing", "Sea Halberd", 25},
        }},
        {"Hanzo", "Assassin", "3 of 6 builds", "Retribution", "67% of 6 builds", {
            {"Rapid Boots", false},
            {"Golden Staff", true},
            {"Corrosion Scythe", false},
            {"Demon Hunter Sword", false},
            {"Blade of Despair", false},
            {"Malefic Roar", false},
        }, {
            {"vs physical", "Brute Force Breastplate", 33},
            {"when you need sustain", "Queen's Wings", 33},
        }},
        {"Harith", "Mage", "5 of 5 builds", "Purify", "75% of 4 builds", {
            {"Magic Boots", false},
            {"Feather of Heaven", true},
            {"Starlium Scythe", false},
            {"Holy Crystal", false},
            {"Concentrated Energy", false},
            {"Blood Wings", false},
        }, {
            {"vs stacked resistances", "Divine Glaive", 40},
        }},
        {"Harley", "Mage", "4 of 6 builds", "Retribution", "67% of 6 builds", {
            {"Arcane Boots", false},
            {"Concentrated Energy", true},
            {"Genius Wand", false},
            {"Lightning Truncheon", false},
            {"Holy Crystal", false},
            {"Divine Glaive", false},
        }, {
            {"vs physical", "Brute Force Breastplate", 33},
        }},
        {"Hayabusa", "Assassin", "8 of 8 builds", "Retribution", "50% of 8 builds", {
            {"Magic Boots", false},
            {"Hunter Strike", true},
            {"War Axe", false},
            {"Malefic Roar", false},
            {"Blade of Despair", false},
            {"Rose Gold Meteor", false},
        }, {
            {"vs healing", "Sea Halberd", 38},
            {"vs stacked resistances", "Blade of the Heptaseas", 38},
        }},
        {"Helcurt", "Assassin", "3 of 5 builds", "Petrify", "60% of 5 builds", {
            {"Rapid Boots", false},
            {"Blade of the Heptaseas", true},
            {"Corrosion Scythe", false},
            {"Demon Hunter Sword", false},
            {"Hunter Strike", false},
            {"Malefic Roar", false},
        }, {
        }},
        {"Hilda", "Tank", "1 of 3 builds", "Revitalize", "67% of 3 builds", {
            {"Tough Boots", false},
            {"Magic Boots", false},
            {"Dominance Ice", true},
            {"Oracle", false},
            {"Cursed Helmet", false},
            {"Guardian Helmet", false},
        }, {
        }},
        {"Hirara", "Assassin", "6 of 9 builds", "Retribution", "44% of 9 builds", {
            {"Magic Boots", false},
            {"Hunter Strike", true},
            {"Sky Piercer", false},
            {"War Axe", false},
            {"Malefic Roar", false},
            {"Queen's Wings", false},
        }, {
            {"vs physical", "Immortality", 22},
            {"vs physical", "Brute Force Breastplate", 22},
        }},
        {"Hylos", "Support", "1 of 1 builds", "Revitalize", "100% of 1 builds", {
            {"Clock of Destiny", true},
            {"Glowing Wand", false},
            {"Concentrated Energy", false},
            {"Immortality", false},
            {"Athena's Shield", false},
            {"Guardian Helmet", false},
        }, {
        }},
        {"Irithel", "Marksman", "3 of 4 builds", "Sprint", "50% of 4 builds", {
            {"Windtalker", true},
            {"Berserker's Fury", false},
            {"Haas's Claws", false},
            {"Malefic Gun", false},
            {"Great Dragon Spear", false},
            {"Malefic Roar", false},
        }, {
        }},
        {"Ixia", "Assassin", "1 of 2 builds", "Flicker", "100% of 2 builds", {
            {"Swift Boots", false},
            {"Sky Piercer", true},
            {"Corrosion Scythe", false},
            {"Sea Halberd", false},
            {"Demon Hunter Sword", false},
            {"Golden Staff", false},
        }, {
        }},
        {"Jawhead", "Assassin", "1 of 1 builds", "Retribution", "100% of 1 builds", {
            {"Rapid Boots", false},
            {"Sea Halberd", true},
            {"Antique Cuirass", false},
            {"Malefic Roar", false},
            {"Blade of the Heptaseas", false},
            {"Guardian Helmet", false},
        }, {
        }},
        {"Johnson", "Support", "1 of 4 builds", "Revitalize", "33% of 3 builds", {
            {"Arcane Boots", false},
            {"Glowing Wand", true},
            {"Cursed Helmet", false},
            {"Blade Armor", false},
            {"Guardian Helmet", false},
            {"Radiant Armor", false},
        }, {
        }},
        {"Julian", "Mage", "9 of 22 builds", "Inspire", "32% of 22 builds", {
            {"Arcane Boots", false},
            {"Feather of Heaven", true},
            {"Concentrated Energy", false},
            {"Windtalker", false},
            {"Divine Glaive", false},
            {"Holy Crystal", false},
        }, {
            {"when you need sustain", "Queen's Wings", 27},
            {"vs magic", "Oracle", 18},
        }},
        {"Kadita", "Mage", "3 of 6 builds", "Petrify", "83% of 6 builds", {
            {"Arcane Boots", false},
            {"Genius Wand", true},
            {"Lightning Truncheon", false},
            {"Wishing Lantern", false},
            {"Holy Crystal", false},
            {"Divine Glaive", false},
        }, {
            {"vs healing", "Glowing Wand", 33},
        }},
        {"Kagura", "Assassin", "5 of 9 builds", "Flameshot", "100% of 9 builds", {
            {"Arcane Boots", false},
            {"Genius Wand", true},
            {"Lightning Truncheon", false},
            {"Divine Glaive", false},
            {"Holy Crystal", false},
            {"Wishing Lantern", false},
        }, {
            {"vs healing", "Glowing Wand", 22},
        }},
        {"Kaja", "Support", "8 of 10 builds", "Flicker", "80% of 10 builds", {
            {"Rapid Boots", false},
            {"Clock of Destiny", true},
            {"Fleeting Time", false},
            {"Dominance Ice", false},
            {"Radiant Armor", false},
            {"Guardian Helmet", false},
        }, {
            {"vs physical", "Antique Cuirass", 40},
            {"vs physical", "Immortality", 20},
            {"vs magic", "Thunder Belt", 20},
        }},
        {"Kalea", "Fighter", "3 of 7 builds", "Flicker", "100% of 6 builds", {
            {"Rapid Boots", false},
            {"Tough Boots", false},
            {"Oracle", true},
            {"Fleeting Time", false},
            {"Antique Cuirass", false},
            {"Guardian Helmet", false},
        }, {
            {"vs healing", "Dominance Ice", 43},
            {"vs magic", "Cursed Helmet", 29},
            {"vs magic", "Radiant Armor", 29},
        }},
        {"Karina", "Mage", "5 of 9 builds", "Retribution", "78% of 9 builds", {
            {"Arcane Boots", false},
            {"Sky Piercer", true},
            {"Starlium Scythe", false},
            {"Concentrated Energy", false},
            {"Holy Crystal", false},
            {"Divine Glaive", false},
        }, {
            {"when you need sustain", "Queen's Wings", 33},
            {"vs stacked resistances", "Genius Wand", 22},
        }},
        {"Karrie", "Fighter", "1 of 1 builds", "Purify", "100% of 1 builds", {
            {"Corrosion Scythe", true},
            {"Demon Hunter Sword", false},
            {"Golden Staff", false},
            {"Endless Battle", false},
            {"Brute Force Breastplate", false},
            {"Malefic Roar", false},
        }, {
        }},
        {"Khaleed", "Basic Common", "7 of 8 builds", "Flicker", "38% of 8 builds", {
            {"Tough Boots", false},
            {"Thunder Belt", true},
            {"Blade of the Heptaseas", false},
            {"Dominance Ice", false},
            {"Oracle", false},
            {"Malefic Roar", false},
        }, {
            {"vs physical", "Antique Cuirass", 38},
            {"vs stacked resistances", "Hunter Strike", 25},
            {"vs magic", "Athena's Shield", 25},
        }},
        {"Khufra", "Fighter", "1 of 2 builds", "Revitalize", "100% of 1 builds", {
            {"Thunder Belt", true},
            {"Warrior Boots", false},
            {"Cursed Helmet", false},
            {"War Axe", false},
            {"Immortality", false},
            {"Guardian Helmet", false},
        }, {
        }},
        {"Kimmy", "Basic Common", "5 of 8 builds", "Flicker", "63% of 8 builds", {
            {"Arcane Boots", false},
            {"Feather of Heaven", true},
            {"Sky Piercer", false},
            {"Glowing Wand", false},
            {"Concentrated Energy", false},
            {"Blood Wings", false},
        }, {
            {"vs stacked resistances", "Divine Glaive", 38},
            {"when you need sustain", "Demon Hunter Sword", 25},
            {"vs stacked resistances", "Genius Wand", 25},
        }},
        {"Lancelot", "Basic Common", "3 of 4 builds", "Retribution", "50% of 4 builds", {
            {"Tough Boots", false},
            {"War Axe", true},
            {"Sky Piercer", false},
            {"Endless Battle", false},
            {"Hunter Strike", false},
            {"Brute Force Breastplate", false},
        }, {
            {"when you need sustain", "Queen's Wings", 50},
        }},
        {"Lapu-Lapu", "Basic Common", "9 of 16 builds", "Flicker", "75% of 12 builds", {
            {"Tough Boots", false},
            {"War Axe", true},
            {"Hunter Strike", false},
            {"Queen's Wings", false},
            {"Oracle", false},
            {"Immortality", false},
        }, {
            {"vs healing", "Sea Halberd", 31},
            {"vs physical", "Brute Force Breastplate", 25},
            {"vs stacked resistances", "Malefic Roar", 19},
        }},
        {"Layla", "Marksman", "7 of 12 builds", "Flicker", "82% of 11 builds", {
            {"Swift Boots", false},
            {"Windtalker", true},
            {"Haas's Claws", false},
            {"Berserker's Fury", false},
            {"Malefic Gun", false},
            {"Blade of Despair", false},
        }, {
            {"vs physical", "Warrior Boots", 33},
            {"vs healing", "Sea Halberd", 33},
            {"vs magic", "Tough Boots", 25},
        }},
        {"Leomord", "Assassin", "3 of 8 builds", "Retribution", "33% of 6 builds", {
            {"Tough Boots", false},
            {"War Axe", true},
            {"Endless Battle", false},
            {"Hunter Strike", false},
            {"Brute Force Breastplate", false},
            {"Queen's Wings", false},
        }, {
            {"vs stacked resistances", "Malefic Roar", 25},
            {"vs healing", "Rose Gold Meteor", 25},
            {"vs healing", "Sea Halberd", 25},
        }},
        {"Lesley", "Marksman", "9 of 12 builds", "Flicker", "100% of 12 builds", {
            {"Rapid Boots", false},
            {"Berserker's Fury", true},
            {"Sky Piercer", false},
            {"Malefic Gun", false},
            {"Endless Battle", false},
            {"Blade of Despair", false},
        }, {
            {"vs healing", "Sea Halberd", 42},
            {"vs stacked resistances", "Blade of the Heptaseas", 42},
            {"vs stacked resistances", "Hunter Strike", 33},
        }},
        {"Ling", "Basic Common", "3 of 6 builds", "Retribution", "40% of 5 builds", {
            {"Tough Boots", false},
            {"Berserker's Fury", true},
            {"Haas's Claws", false},
            {"Blade of Despair", false},
            {"Endless Battle", false},
            {"Rose Gold Meteor", false},
        }, {
            {"vs stacked resistances", "Malefic Roar", 33},
            {"vs physical", "Warrior Boots", 33},
            {"vs stacked resistances", "Hunter Strike", 33},
        }},
        {"Lolita", "Support", "2 of 2 builds", "Flicker", "50% of 2 builds", {
            {"Thunder Belt", true},
            {"Tough Boots", false},
            {"Cursed Helmet", false},
            {"Flask of the Oasis", false},
            {"Antique Cuirass", false},
            {"Dominance Ice", false},
        }, {
        }},
        {"Lukas", "Basic Common", "18 of 24 builds", "Retribution", "25% of 24 builds", {
            {"Tough Boots", false},
            {"Hunter Strike", true},
            {"War Axe", false},
            {"Queen's Wings", false},
            {"Oracle", false},
            {"Malefic Roar", false},
        }, {
            {"vs healing", "Rose Gold Meteor", 42},
            {"vs physical", "Brute Force Breastplate", 29},
        }},
        {"Lunox", "Assassin", "3 of 4 builds", "Flicker", "75% of 4 builds", {
            {"Arcane Boots", false},
            {"Glowing Wand", true},
            {"Genius Wand", false},
            {"Sky Piercer", false},
            {"Divine Glaive", false},
            {"Holy Crystal", false},
        }, {
        }},
        {"Luo Yi", "Assassin", "2 of 4 builds", "Flicker", "100% of 4 builds", {
            {"Arcane Boots", false},
            {"Enchanted Talisman", true},
            {"Genius Wand", false},
            {"Holy Crystal", false},
            {"Wishing Lantern", false},
            {"Blood Wings", false},
        }, {
            {"vs stacked resistances", "Divine Glaive", 50},
        }},
        {"Lylia", "Assassin", "1 of 2 builds", "Flameshot", "100% of 2 builds", {
            {"Magic Boots", false},
            {"Glowing Wand", true},
            {"Enchanted Talisman", false},
            {"Genius Wand", false},
            {"Ice Queen Wand", false},
            {"Divine Glaive", false},
        }, {
        }},
        {"Marcel", "Support", "7 of 7 builds", "Revitalize", "57% of 7 builds", {
            {"Rapid Boots", false},
            {"Thunder Belt", true},
            {"Dominance Ice", false},
            {"Flask of the Oasis", false},
            {"Guardian Helmet", false},
            {"Immortality", false},
        }, {
            {"vs magic", "Radiant Armor", 57},
            {"vs magic", "Oracle", 43},
            {"vs physical", "Antique Cuirass", 43},
        }},
        {"Martis", "Support", "6 of 15 builds", "Retribution", "47% of 15 builds", {
            {"Tough Boots", false},
            {"War Axe", true},
            {"Sky Piercer", false},
            {"Sea Halberd", false},
            {"Queen's Wings", false},
            {"Oracle", false},
        }, {
            {"vs physical", "Brute Force Breastplate", 27},
            {"vs healing", "Rose Gold Meteor", 27},
            {"vs stacked resistances", "Malefic Roar", 20},
        }},
        {"Masha", "Basic Common", "13 of 26 builds", "Flicker", "48% of 25 builds", {
            {"Rapid Boots", false},
            {"Thunder Belt", true},
            {"Corrosion Scythe", false},
            {"Sea Halberd", false},
            {"Demon Hunter Sword", false},
            {"Guardian Helmet", false},
        }, {
            {"vs stacked resistances", "Malefic Roar", 23},
            {"vs physical", "Brute Force Breastplate", 23},
            {"when you need sustain", "War Axe", 15},
        }},
        {"Mathilda", "Basic Common", "3 of 3 builds", "Revitalize", "67% of 3 builds", {
            {"Rapid Boots", false},
            {"Magic Boots", false},
            {"Flask of the Oasis", true},
            {"Enchanted Talisman", false},
            {"Blood Wings", false},
            {"Guardian Helmet", false},
        }, {
        }},
        {"Melissa", "Basic Common", "2 of 3 builds", "Inspire", "67% of 3 builds", {
            {"Windtalker", true},
            {"Demon Hunter Sword", false},
            {"Haas's Claws", false},
            {"Corrosion Scythe", false},
            {"Berserker's Fury", false},
            {"Malefic Gun", false},
        }, {
        }},
        {"Minotaur", "Tank", "5 of 7 builds", "Flicker", "71% of 7 builds", {
            {"Tough Boots", false},
            {"Flask of the Oasis", true},
            {"Dominance Ice", false},
            {"Oracle", false},
            {"Chastise Pauldron", false},
            {"Radiant Armor", false},
        }, {
            {"vs physical", "Immortality", 29},
            {"vs magic", "Athena's Shield", 29},
            {"vs physical", "Antique Cuirass", 29},
        }},
        {"Minsitthar", "Basic Common", "7 of 11 builds", "Flicker", "91% of 11 builds", {
            {"Rapid Boots", false},
            {"Tough Boots", false},
            {"Corrosion Scythe", true},
            {"Demon Hunter Sword", false},
            {"Golden Staff", false},
            {"Sea Halberd", false},
        }, {
            {"vs healing", "Rose Gold Meteor", 27},
            {"vs magic", "Thunder Belt", 18},
            {"vs physical", "Antique Cuirass", 18},
        }},
        {"Miya", "Marksman", "13 of 17 builds", "Inspire", "82% of 17 builds", {
            {"Swift Boots", false},
            {"Windtalker", true},
            {"Haas's Claws", false},
            {"Berserker's Fury", false},
            {"Demon Hunter Sword", false},
            {"Malefic Gun", false},
        }, {
            {"vs healing", "Sea Halberd", 29},
            {"vs stacked resistances", "Malefic Roar", 24},
            {"vs physical", "Warrior Boots", 18},
        }},
        {"Moskov", "Marksman", "7 of 10 builds", "Flicker", "50% of 10 builds", {
            {"Corrosion Scythe", true},
            {"Haas's Claws", false},
            {"Windtalker", false},
            {"Demon Hunter Sword", false},
            {"Golden Staff", false},
            {"Malefic Gun", false},
        }, {
            {"vs healing", "Rose Gold Meteor", 30},
            {"vs healing", "Sea Halberd", 20},
            {"when you need sustain", "Wind of Nature", 20},
        }},
        {"Nana", "Mage", "4 of 4 builds", "Flameshot", "100% of 4 builds", {
            {"Arcane Boots", false},
            {"Sky Piercer", true},
            {"Glowing Wand", false},
            {"Lightning Truncheon", false},
            {"Holy Crystal", false},
            {"Divine Glaive", false},
        }, {
            {"vs stacked resistances", "Genius Wand", 50},
        }},
        {"Natalia", "Assassin", "2 of 3 builds", "Execute", "67% of 3 builds", {
            {"Arcane Boots", false},
            {"Blade of the Heptaseas", true},
            {"Rapid Boots", false},
            {"Berserker's Fury", false},
            {"Sea Halberd", false},
            {"Great Dragon Spear", false},
        }, {
        }},
        {"Natan", "Marksman", "1 of 4 builds", "Aegis", "25% of 4 builds", {
            {"Feather of Heaven", true},
            {"Arcane Boots", false},
            {"Concentrated Energy", false},
            {"Windtalker", false},
            {"Divine Glaive", false},
            {"Holy Crystal", false},
        }, {
        }},
        {"Nolan", "Assassin", "15 of 16 builds", "Retribution", "50% of 14 builds", {
            {"Magic Boots", false},
            {"Blade of the Heptaseas", true},
            {"Hunter Strike", false},
            {"Malefic Roar", false},
            {"Endless Battle", false},
            {"Blade of Despair", false},
        }, {
            {"vs healing", "Rose Gold Meteor", 31},
            {"vs healing", "Sea Halberd", 25},
            {"vs magic", "Tough Boots", 19},
        }},
        {"Novaria", "Mage", "2 of 4 builds", "Flicker", "50% of 4 builds", {
            {"Arcane Boots", false},
            {"Demon Boots", false},
            {"Lightning Truncheon", true},
            {"Holy Crystal", false},
            {"Genius Wand", false},
            {"Divine Glaive", false},
        }, {
            {"vs healing", "Glowing Wand", 50},
        }},
        {"Obsidia", "Marksman", "10 of 20 builds", "Inspire", "30% of 20 builds", {
            {"Windtalker", true},
            {"Corrosion Scythe", false},
            {"Haas's Claws", false},
            {"Demon Hunter Sword", false},
            {"Berserker's Fury", false},
            {"Malefic Gun", false},
        }, {
            {"vs physical", "Warrior Boots", 40},
            {"vs healing", "Rose Gold Meteor", 25},
            {"vs stacked resistances", "Malefic Roar", 20},
        }},
        {"Odette", "Mage", "2 of 3 builds", "Flicker", "100% of 3 builds", {
            {"Arcane Boots", false},
            {"Magic Boots", false},
            {"Genius Wand", true},
            {"Winter Crown", false},
            {"Glowing Wand", false},
            {"Divine Glaive", false},
        }, {
        }},
        {"Paquito", "Assassin", "6 of 7 builds", "Retribution", "57% of 7 builds", {
            {"Rapid Boots", false},
            {"Hunter Strike", true},
            {"War Axe", false},
            {"Malefic Roar", false},
            {"Queen's Wings", false},
            {"Brute Force Breastplate", false},
        }, {
            {"vs stacked resistances", "Blade of the Heptaseas", 29},
            {"vs magic", "Tough Boots", 29},
            {"vs healing", "Rose Gold Meteor", 29},
        }},
        {"Pharsa", "Mage", "1 of 2 builds", "Flicker", "100% of 1 builds", {
            {"Magic Boots", false},
            {"Arcane Boots", false},
            {"Glowing Wand", true},
            {"Lightning Truncheon", false},
            {"Holy Crystal", false},
            {"Divine Glaive", false},
        }, {
        }},
        {"Phoveus", "Fighter", "6 of 9 builds", "Vengeance", "56% of 9 builds", {
            {"Tough Boots", false},
            {"War Axe", true},
            {"Queen's Wings", false},
            {"Chastise Pauldron", false},
            {"Radiant Armor", false},
            {"Antique Cuirass", false},
        }, {
            {"vs healing", "Dominance Ice", 44},
            {"vs magic", "Thunder Belt", 33},
            {"vs magic", "Athena's Shield", 22},
        }},
        {"Popol and Kupa", "Marksman", "5 of 10 builds", "Flicker", "33% of 9 builds", {
            {"Tough Boots", false},
            {"Corrosion Scythe", true},
            {"Windtalker", false},
            {"Blade of Despair", false},
            {"Berserker's Fury", false},
            {"Malefic Gun", false},
        }, {
            {"vs healing", "Sea Halberd", 40},
            {"when you need sustain", "Demon Hunter Sword", 40},
            {"vs healing", "Rose Gold Meteor", 40},
        }},
        {"Rafaela", "Support", "10 of 11 builds", "Revitalize", "44% of 9 builds", {
            {"Rapid Boots", false},
            {"Flask of the Oasis", true},
            {"Enchanted Talisman", false},
            {"Queen's Wings", false},
            {"Blood Wings", false},
            {"Ice Queen Wand", false},
        }, {
            {"vs healing", "Glowing Wand", 27},
            {"vs physical", "Immortality", 27},
            {"vs magic", "Oracle", 18},
        }},
        {"Roger", "Assassin", "8 of 9 builds", "Retribution", "33% of 9 builds", {
            {"Swift Boots", false},
            {"Windtalker", true},
            {"War Axe", false},
            {"Haas's Claws", false},
            {"Endless Battle", false},
            {"Blade of Despair", false},
        }, {
            {"vs physical", "Brute Force Breastplate", 22},
            {"vs magic", "Tough Boots", 22},
            {"vs healing", "Rose Gold Meteor", 22},
        }},
        {"Ruby", "Fighter", "8 of 10 builds", "Flicker", "80% of 10 builds", {
            {"Tough Boots", false},
            {"War Axe", true},
            {"Endless Battle", false},
            {"Queen's Wings", false},
            {"Brute Force Breastplate", false},
            {"Rose Gold Meteor", false},
        }, {
            {"vs magic", "Oracle", 40},
            {"vs physical", "Immortality", 20},
            {"vs healing", "Dominance Ice", 20},
        }},
        {"Saber", "Assassin", "10 of 12 builds", "Retribution", "45% of 11 builds", {
            {"Tough Boots", false},
            {"Hunter Strike", true},
            {"War Axe", false},
            {"Blade of the Heptaseas", false},
            {"Blade of Despair", false},
            {"Malefic Roar", false},
        }, {
            {"vs physical", "Immortality", 33},
            {"vs healing", "Rose Gold Meteor", 25},
            {"when you need sustain", "Queen's Wings", 25},
        }},
        {"Selena", "Mage", "12 of 14 builds", "Flicker", "85% of 13 builds", {
            {"Magic Boots", false},
            {"Enchanted Talisman", true},
            {"Starlium Scythe", false},
            {"Lightning Truncheon", false},
            {"Divine Glaive", false},
            {"Holy Crystal", false},
        }, {
            {"vs healing", "Glowing Wand", 43},
        }},
        {"Silvanna", "Mage", "3 of 3 builds", "Retribution", "67% of 3 builds", {
            {"Arcane Boots", false},
            {"Demon Boots", false},
            {"Enchanted Talisman", true},
            {"Genius Wand", false},
            {"Feather of Heaven", false},
            {"Concentrated Energy", false},
        }, {
        }},
        {"Sora", "Fighter", "9 of 14 builds", "Flicker", "85% of 13 builds", {
            {"Tough Boots", false},
            {"War Axe", true},
            {"Queen's Wings", false},
            {"Oracle", false},
            {"Dominance Ice", false},
            {"Guardian Helmet", false},
        }, {
            {"vs physical", "Chastise Pauldron", 36},
            {"vs physical", "Brute Force Breastplate", 36},
            {"vs physical", "Antique Cuirass", 29},
        }},
        {"Sun", "Assassin", "23 of 46 builds", "Petrify", "51% of 45 builds", {
            {"Rapid Boots", false},
            {"Corrosion Scythe", true},
            {"Windtalker", false},
            {"Demon Hunter Sword", false},
            {"Berserker's Fury", false},
            {"Malefic Roar", false},
        }, {
            {"vs healing", "Sea Halberd", 28},
            {"vs magic", "Thunder Belt", 26},
        }},
        {"Suyou", "Assassin", "11 of 15 builds", "Retribution", "42% of 12 builds", {
            {"Magic Boots", false},
            {"Hunter Strike", true},
            {"War Axe", false},
            {"Queen's Wings", false},
            {"Blade of Despair", false},
            {"Malefic Roar", false},
        }, {
            {"vs healing", "Rose Gold Meteor", 33},
            {"vs physical", "Brute Force Breastplate", 20},
        }},
        {"Terizla", "Fighter", "8 of 9 builds", "Flicker", "75% of 8 builds", {
            {"Tough Boots", false},
            {"War Axe", true},
            {"Hunter Strike", false},
            {"Dominance Ice", false},
            {"Queen's Wings", false},
            {"Radiant Armor", false},
        }, {
            {"vs stacked resistances", "Malefic Roar", 33},
            {"vs physical", "Chastise Pauldron", 33},
            {"vs physical", "Immortality", 22},
        }},
        {"Thamuz", "Fighter", "29 of 32 builds", "Vengeance", "70% of 30 builds", {
            {"Tough Boots", false},
            {"Corrosion Scythe", true},
            {"War Axe", false},
            {"Oracle", false},
            {"Queen's Wings", false},
            {"Guardian Helmet", false},
        }, {
            {"vs physical", "Brute Force Breastplate", 25},
            {"when you need sustain", "Demon Hunter Sword", 25},
            {"vs physical", "Chastise Pauldron", 22},
        }},
        {"Tigreal", "Tank", "4 of 7 builds", "Flicker", "86% of 7 builds", {
            {"Rapid Boots", false},
            {"Tough Boots", false},
            {"Dominance Ice", true},
            {"Fleeting Time", false},
            {"Antique Cuirass", false},
            {"Guardian Helmet", false},
        }, {
            {"vs magic", "Radiant Armor", 29},
            {"vs physical", "Immortality", 29},
            {"vs stacked resistances", "Blade of the Heptaseas", 29},
        }},
        {"Uranus", "Mage", "4 of 8 builds", "Revitalize", "83% of 6 builds", {
            {"Demon Boots", false},
            {"Enchanted Talisman", true},
            {"Oracle", false},
            {"Dominance Ice", false},
            {"Radiant Armor", false},
            {"Guardian Helmet", false},
        }, {
            {"vs magic", "Thunder Belt", 38},
            {"vs magic", "Cursed Helmet", 38},
            {"vs physical", "Chastise Pauldron", 25},
        }},
        {"Vale", "Mage", "2 of 2 builds", "Flicker", "100% of 1 builds", {
            {"Sky Piercer", true},
            {"Arcane Boots", false},
            {"Genius Wand", false},
            {"Blood Wings", false},
            {"Divine Glaive", false},
            {"Holy Crystal", false},
        }, {
        }},
        {"Valentina", "Mage", "2 of 4 builds", "Flicker", "75% of 4 builds", {
            {"Demon Boots", false},
            {"Magic Boots", false},
            {"Arcane Boots", false},
            {"Glowing Wand", true},
            {"Enchanted Talisman", false},
            {"Oracle", false},
        }, {
        }},
        {"Valir", "Basic Common", "5 of 11 builds", "Flicker", "67% of 9 builds", {
            {"Demon Boots", false},
            {"Glowing Wand", true},
            {"Ice Queen Wand", false},
            {"Concentrated Energy", false},
            {"Queen's Wings", false},
            {"Wishing Lantern", false},
        }, {
            {"vs magic", "Oracle", 27},
            {"vs stacked resistances", "Divine Glaive", 27},
            {"vs physical", "Immortality", 18},
        }},
        {"Vexana", "Mage", "2 of 3 builds", "Flameshot", "33% of 3 builds", {
            {"Glowing Wand", true},
            {"Genius Wand", false},
            {"Arcane Boots", false},
            {"Holy Crystal", false},
            {"Divine Glaive", false},
            {"Lightning Truncheon", false},
        }, {
        }},
        {"X.Borg", "Tank", "6 of 9 builds", "Flicker", "67% of 9 builds", {
            {"Warrior Boots", false},
            {"Tough Boots", false},
            {"War Axe", true},
            {"Immortality", false},
            {"Ice Queen Wand", false},
            {"Brute Force Breastplate", false},
        }, {
            {"vs magic", "Oracle", 33},
            {"vs healing", "Dominance Ice", 33},
            {"vs physical", "Antique Cuirass", 22},
        }},
        {"Xavier", "Mage", "1 of 1 builds", "Flicker", "100% of 1 builds", {
            {"Demon Boots", false},
            {"Genius Wand", true},
            {"Glowing Wand", false},
            {"Lightning Truncheon", false},
            {"Holy Crystal", false},
            {"Divine Glaive", false},
        }, {
        }},
        {"Yi Sun-shin", "Assassin", "10 of 10 builds", "Retribution", "50% of 10 builds", {
            {"Magic Boots", false},
            {"Hunter Strike", true},
            {"War Axe", false},
            {"Endless Battle", false},
            {"Blade of Despair", false},
            {"Malefic Roar", false},
        }, {
            {"vs magic", "Tough Boots", 30},
            {"vs healing", "Rose Gold Meteor", 20},
            {"vs physical", "Immortality", 20},
        }},
        {"Yin", "Assassin", "5 of 7 builds", "Retribution", "50% of 6 builds", {
            {"Blade of the Heptaseas", true},
            {"Sea Halberd", false},
            {"War Axe", false},
            {"Endless Battle", false},
            {"Malefic Roar", false},
            {"Blade of Despair", false},
        }, {
            {"vs stacked resistances", "Hunter Strike", 29},
            {"vs physical", "Warrior Boots", 29},
            {"vs healing", "Rose Gold Meteor", 29},
        }},
        {"Yu Zhong", "Fighter", "10 of 12 builds", "Petrify", "100% of 11 builds", {
            {"Tough Boots", false},
            {"War Axe", true},
            {"Hunter Strike", false},
            {"Queen's Wings", false},
            {"Oracle", false},
            {"Brute Force Breastplate", false},
        }, {
            {"vs physical", "Chastise Pauldron", 42},
            {"vs healing", "Dominance Ice", 33},
            {"vs magic", "Radiant Armor", 33},
        }},
        {"Yve", "Mage", "1 of 2 builds", "Flameshot", "100% of 1 builds", {
            {"Demon Boots", false},
            {"Tough Boots", false},
            {"Enchanted Talisman", true},
            {"Glowing Wand", false},
            {"Sky Piercer", false},
            {"Oracle", false},
        }, {
        }},
        {"Zetian", "Mage", "7 of 8 builds", "Flicker", "88% of 8 builds", {
            {"Arcane Boots", false},
            {"Glowing Wand", true},
            {"Lightning Truncheon", false},
            {"Divine Glaive", false},
            {"Fleeting Time", false},
            {"Wishing Lantern", false},
        }, {
        }},
        {"Zhask", "Mage", "5 of 7 builds", "Sprint", "43% of 7 builds", {
            {"Arcane Boots", false},
            {"Glowing Wand", true},
            {"Lightning Truncheon", false},
            {"Wishing Lantern", false},
            {"Holy Crystal", false},
            {"Divine Glaive", false},
        }, {
            {"vs stacked resistances", "Genius Wand", 43},
            {"when you need sustain", "Ice Queen Wand", 29},
        }},
        {"Zhuxin", "Basic Common", "5 of 8 builds", "Purify", "38% of 8 builds", {
            {"Demon Boots", false},
            {"Rapid Boots", false},
            {"Glowing Wand", true},
            {"Clock of Destiny", false},
            {"Wishing Lantern", false},
            {"Ice Queen Wand", false},
        }, {
            {"vs physical", "Brute Force Breastplate", 38},
            {"vs magic", "Cursed Helmet", 25},
        }},
        {"Zilong", "Assassin", "6 of 9 builds", "Inspire", "89% of 9 builds", {
            {"Rapid Boots", false},
            {"Blade of the Heptaseas", true},
            {"Corrosion Scythe", false},
            {"Windtalker", false},
            {"Haas's Claws", false},
            {"Berserker's Fury", false},
        }, {
            {"vs healing", "Sea Halberd", 33},
            {"vs stacked resistances", "Malefic Roar", 33},
            {"when you need sustain", "Demon Hunter Sword", 22},
        }},
    };
    return t;
}

// Returns nullptr if this exact hero name has no scraped build (never seen, or a hero
// whose build page had no aggregated data at scrape time).
inline const HeroBuild* Lookup(const std::string& heroName) {
    for (const HeroBuild& b : Table()) if (heroName == b.heroName) return &b;
    return nullptr;
}

} // namespace builds
