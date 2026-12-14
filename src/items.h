// Real item catalog scraped from mlbbhub.com/items (https://mlbbhub.com/items),
// snapshot taken 2026-12-05, mlbbhub's "Current patch: Patch 2.2.23". Icon files are each
// item's official icon, downloaded once into assets/item_icons/<slug>.png -- NOT yet wired
// into rendering (see heroes.h for the same caveat on hero icons). Regenerate with
// tools/gen_items_h.py from tools/items_raw.txt if the scrape is ever refreshed.
#pragma once
#include <string>
#include <vector>

namespace items {

struct Item {
    const char* name;
    const char* slug;        // also assets/item_icons/<slug>.png
    const char* category;    // Attack, Magic, Defense, Movement, Jungling, Roaming
    int tier;                // 1..3, mlbbhub's own tiering (see its own caveats on tier 1)
    int cost;                // gold; 0 means mlbbhub records no purchase price
    const char* stats;       // mlbbhub's stat-line text, as written
    const char* passives;    // mlbbhub's passive/active text, as written
    const char* restriction; // "" if none recorded
};

inline const std::vector<Item>& Table() {
    static const std::vector<Item> t = {
        {"Allow Throw", "allow-throw", "Movement", 1, 0, "None", "Trust (passive): Allow allied Jawhead to fling you.", "Only available when your team includes Jawhead."},
        {"Antique Cuirass", "antique-cuirass", "Defense", 3, 2170, "HP +920, HP Regen +4, Physical Defense +40", "Deter (passive): When hit by a skill, reduces the attacker's Physical Damage by 8% for 2s (this effect stacks up to 3 times).", ""},
        {"Arcane Boots", "arcane-boots", "Movement", 3, 720, "Magic Power +15, Flat Magic Penetration +10, Movement Speed +40", "None", ""},
        {"Ares Belt", "ares-belt", "Defense", 2, 700, "HP +600", "None", ""},
        {"Athena's Shield", "athenas-shield", "Defense", 3, 2150, "HP +900, HP Regen +2, Magic Defense +48", "Shield (passive): Upon taking Magic Damage from enemy hero skills or Basic Attacks, reduces Magic Damage taken by 25% for 3s (including the damage that triggers the effect). Regains this effect 5s after leaving combat.", ""},
        {"Azure Blade", "azure-blade", "Magic", 2, 600, "Mana Regen +5 per 5s, Cooldown Reduction +5%", "Judgement (passive): After casting a skill, the next Basic Attack within 3s deals 50 extra True Damage (1.5s cooldown).", ""},
        {"Berserker's Fury", "berserkers-fury", "Attack", 3, 2390, "Physical Attack +60, Critical Chance +25%, unique attribute: 30% Critical Damage", "Doom (passive): When Basic Attacks Crit, they deal extra True Damage equal to 12% of the damage before reduction.", ""},
        {"Black Ice Shield", "black-ice-shield", "Defense", 2, 780, "Physical Defense +20, Magic Defense +20", "Fortress Shield (passive): For each enemy hero within 5 units, Physical & Magic Defense is increased by 4, up to 20.", ""},
        {"Blade Armor", "blade-armor", "Defense", 3, 1910, "Physical Defense +80, unique attribute: 20% Critical Damage Reduction", "Bladed Armor (passive): When struck by a Basic Attack, deals Physical Damage equal to 30 (+2% Total Physical Defense)% of the incoming damage (calculated before Damage Reduction) to the attacker and slows them by 15% for 1s.", ""},
        {"Blade of Despair", "blade-of-despair", "Attack", 3, 3010, "Physical Attack +160, Movement Speed +5%", "Despair (passive): Dealing damage to non-Minion enemies below 50% HP increases Physical Attack by 25% for 2s (takes effect before the damage is dealt).", ""},
        {"Blade of the Heptaseas", "blade-of-the-heptaseas", "Attack", 3, 1950, "Physical Attack +70, HP +250, unique attribute: 15 Physical Penetration", "Ambush (passive): If no damage is taken or dealt within 5s (excluding from Minions or Creeps), the next Basic Attack will deal an additional 160 (+40% Total Physical Attack) Physical Damage and slow the target by 40% for 1.5s.", ""},
        {"Blood Wings", "blood-wings", "Magic", 3, 2100, "Magic Power +90", "Guard (passive): Gains a 800 (+100% Total Magic Power) Shield that will regenerate 20s after being damaged. The Shield also grants 30 Movement Speed while it lasts and 150 Movement Speed for 1s after it breaks.", ""},
        {"Bloody Retribution", "bloody-retribution", "Jungling", 1, 0, "None", "Hunter (passive): After dealing damage to a Creep, deal 40 (+3*Hero Level) + (+1% Max HP) True Damage to the target over 3s (damage is increased by 100% for non-Marksmen heroes). Bloody Retribution (active): When cast on an enemy hero, deals 100 True Damage and steals HP equal to 300 + 24% of the caster's extra HP for 3s. Cooldown: 35s.", ""},
        {"Book of Sages", "book-of-sages", "Magic", 1, 450, "Magic Power +8, Cooldown Reduction +5%", "None", ""},
        {"Boots", "boots", "Movement", 1, 250, "Movement Speed +20", "None", ""},
        {"Broken Heart", "broken-heart", "Movement", 1, 0, "None", "Heart Broken (passive): Become immune to allied Cecilion's Moonlit Waltz in this match.", "Only available to Carmilla when your team includes Cecilion."},
        {"Brute Force Breastplate", "brute-force-breastplate", "Defense", 3, 2070, "HP +800, Physical Defense +20, Cooldown Reduction +10%", "Brute Force (passive): After dealing damage, gain 1 stack every second for 4s, up to 6 stacks. Each stack grants 8 Adaptive Attack and 2% Movement Speed. At full stacks, gain extra 25% Control Duration Reduction.", ""},
        {"Chastise Pauldron", "chastise-pauldron", "Defense", 3, 2100, "HP +900, Physical Defense +40", "Chastise (passive): Taking damage will reduce the Attack Speed and Attack Speed cap of the attacker to 80% of normal for 2s. Redemption (passive): When incoming damage reduces HP below 30%, recover 20% Max HP over the next 2s. This effect has a 60s cooldown.", ""},
        {"Clock of Destiny", "clock-of-destiny", "Magic", 3, 2030, "Magic Power +45, HP +400, Mana +400, Cooldown Reduction +10%", "Destiny (passive): Gains 4.5 (+0.5*Hero Level) Hybrid Defense for 5s when dealing Magic Damage to enemy heroes, stacking up to 6 times (can gain 1 stack every 0.4s). Gift (passive): When HP drops below 50%, recovers 15% of HP over the next 3s. When Mana drops below 50%, restores 15% of Mana over the next 3s. Cooldown: 60s.", ""},
        {"Conceal", "conceal", "Roaming", 1, 0, "None", "Conceal (active): Conceals you and nearby allied heroes, granting 40% extra Movement Speed for 5s, or until taking or dealing damage. Grants bonus EXP/Gold near allies. Cooldown: 60s.", ""},
        {"Concentrated Energy", "concentrated-energy", "Magic", 3, 2020, "Magic Power +75, HP +400, unique attribute: 20% Hybrid Lifesteal", "Recharge (passive): Increases Magic Power by 5 after dealing Magic Damage (this effect stacks up to 6 times and can only gain 1 stack every 0.4s). When reaching full stacks, increases Magic Damage by 12% for 5s.", ""},
        {"Corrosion Scythe", "corrosion-scythe", "Attack", 3, 2050, "Physical Attack +30, Attack Speed +30%, Movement Speed +5%", "Corrosion (passive): Basic Attacks gain 80 extra Physical Damage and slow the target by 8% (halved for ranged Basic Attacks) for 1.5s. Stacks up to 5 times. Impulse (passive): Basic Attacks grant 6% extra Attack Speed for 3s, capped at 5 stacks.", ""},
        {"Cursed Helmet", "cursed-helmet", "Defense", 3, 1910, "HP +1200, Magic Defense +20", "Burning Soul (passive): Deals (1.2% Max HP) Magic Damage to nearby enemies per second. This damage is increased by 125 (+15*Hero Level)% against creeps and minions. Curse (passive): Dealing damage with Burning Soul will reduce the target's Hybrid Defense by 3 for 3s. Stacks up to 3 times.", ""},
        {"Dagger", "dagger", "Attack", 1, 250, "Physical Attack +15", "None", ""},
        {"Demon Boots", "demon-boots", "Movement", 3, 720, "Mana Regen +10 per 5s, Movement Speed +40", "Mysticism (passive): Getting a kill or assist on an enemy Minion will restore 4% Mana. (An assist occurs when a Minion dies within 2s after taking damage from the hero.)", ""},
        {"Demon Hunter Sword", "demon-hunter-sword", "Attack", 3, 2180, "Physical Attack +35, Attack Speed +20%", "Engulf (passive): Basic Attacks deal 8% of the target's current HP as extra Physical Damage (capped at 60 against minions). Devour (passive): Each Basic Attack recovers 10 (+4*Hero Level) HP. This effect is halved against minions.", ""},
        {"Dire Hit", "dire-hit", "Roaming", 1, 0, "None", "Dire Hit (passive): Gains Force while moving, gradually increasing Movement Speed (up to 40). At 20 stacks, next hit consumes all stacks for extra True Damage. Grants bonus EXP/Gold near allies.", ""},
        {"Divine Glaive", "divine-glaive", "Magic", 3, 1970, "Magic Power +60, unique attribute: 40% Magic Penetration", "Spellbreaker (passive): When attacking an enemy, gains 0.1% extra Magic Penetration for each point of the enemy's Magic Defense, capped at 20%.", ""},
        {"Dominance Ice", "dominance-ice", "Defense", 3, 2010, "Physical Defense +40, Magic Defense +40, Movement Speed +5%", "Fortress Shield (passive): For each enemy hero within 5 units, Physical & Magic Defense is increased by 8, up to 40. Lifebane (passive): Reduces shield and HP Regen of nearby enemies within 5 units to 60% of normal for 1s.", ""},
        {"Dreadnaught Armor", "dreadnaught-armor", "Defense", 2, 730, "Physical Defense +30", "Deter (passive): When hit by a skill, reduces the attacker's Physical Damage by 4% for 2s (this effect stacks up to 3 times).", ""},
        {"Elegant Gem", "elegant-gem", "Magic", 2, 700, "HP +300, Mana +380", "Gift (passive): When HP drops below 50%, recovers 15% of HP over the next 3s. When Mana drops below 50%, restores 15% of Mana over the next 3s. Cooldown: 60s.", ""},
        {"Enchanted Talisman", "enchanted-talisman", "Magic", 3, 2070, "Magic Power +75, HP +300, Cooldown Reduction +15%", "Mana Spring (passive): Regenerates 15% Max Mana every 10s. Magic Mastery (passive): Max Cooldown Reduction is increased by 5%.", ""},
        {"Encourage", "encourage", "Roaming", 1, 0, "None", "Encourage (passive): Grants you and nearby allied heroes 20 extra Hybrid Defense. Grants bonus EXP/Gold near allies.", ""},
        {"Endless Battle", "endless-battle", "Attack", 3, 2330, "Physical Attack +60, HP +250, Mana Regen +5 per 5s, Movement Speed +5%, Cooldown Reduction +10%", "Divine Justice (passive): After casting a skill, the next Basic Attack within 3s deals (60% Total Physical Attack) extra True Damage and recovers 80 (+40% Total Physical Attack) HP (1.5s cooldown).", ""},
        {"Exotic Veil", "exotic-veil", "Magic", 2, 600, "Magic Power +30, Movement Speed +5%", "None", ""},
        {"Expert Gloves", "expert-gloves", "Attack", 1, 500, "Adaptive Attack +30", "None", ""},
        {"Favor", "favor", "Roaming", 1, 0, "None", "Favor (passive): Every 15s, your next healing or shield skill recovers 400 extra HP to the lowest-HP allied hero within 5 units (including yourself). Grants bonus EXP/Gold near allies. Cooldown: 15s.", ""},
        {"Feather of Heaven", "feather-of-heaven", "Magic", 3, 2030, "Magic Power +60, Attack Speed +20%, Lifesteal +10%, Cooldown Reduction +5%", "Affliction (passive): Each Basic Attack deals extra 50 (+30% Total Magic Power) Magic Damage. Impulse (passive): Basic Attacks grant 6% extra Attack Speed for 3s, capped at 5 stacks.", ""},
        {"Flame Retribution", "flame-retribution", "Jungling", 1, 0, "None", "Hunter (passive): After dealing damage to a Creep, deal 40 (+3*Hero Level) + (+1% Max HP) True Damage to the target over 3s (damage is increased by 100% for non-Marksmen heroes). Flame Retribution (active): When cast on an enemy hero, deals 100 True Damage and steals 71-120 Physical Attack and Magic Power (scales with level) for 3s. Cooldown: 35s.", ""},
        {"Flask of the Oasis", "flask-of-the-oasis", "Magic", 3, 1850, "Magic Power +60, HP +300, Cooldown Reduction +10%, unique attribute: 12% Healing Effect", "Blessing (passive): When casting a healing or shield skill, if the target's HP is below 35% or falls below 35% within 3s, they will get a (100*Hero Level) shield that lasts 3s. When this effect triggers, it also reduces the cooldown of the caster's skills by 2s. This effect can only trigger once every 60s on the same target, and will not trigger on self-only healing and shield skills.", ""},
        {"Fleeting Time", "fleeting-time", "Attack", 3, 2050, "Adaptive Attack +30, HP +600, Cooldown Reduction +15%", "Timestream (passive): Hero kills or assists reduce the Ultimate's current cooldown by 30%.", ""},
        {"Flower of Hope", "flower-of-hope", "Magic", 1, 0, "Adaptive Attack +8%", "Flower of Hope (passive): Every 6s, the next skill or Basic Attack deals an additional 100 (+40% Total Physical Attack) (+30% Total Magic Power) Magic Damage.", "Only available from Floryn, who shares it with an allied hero."},
        {"Fury Hammer", "fury-hammer", "Attack", 2, 830, "Physical Attack +35, unique attribute: 12 Physical Penetration", "None", ""},
        {"Genius Wand", "genius-wand", "Magic", 3, 2000, "Magic Power +75, Movement Speed +5%, unique attribute: 10 Magic Penetration", "Magic (passive): Dealing Magic Damage to enemy heroes will reduce their Magic Defense by 2.5 (+0.5*Hero Level) for 2s. Stacks up to 3 times.", ""},
        {"Glowing Wand", "glowing-wand", "Magic", 3, 2050, "Magic Power +60, HP +300, Movement Speed +5%", "Scorch (passive): Dealing Magic Damage burns the targets for 3s, also dealing extra Magic Damage equal to 1% of the target's Max HP per second. Lifebane (passive): Dealing damage to a target will reduce the Shield and HP Regen effects on them to 60% of normal for 3s.", ""},
        {"Golden Staff", "golden-staff", "Attack", 3, 2000, "Physical Attack +55, Attack Speed +15%", "Swift (passive): Every 1% extra Crit Chance gained is converted into 1% extra Attack Speed. Endless Strike (passive): After every 2 non-Crit Basic Attacks, the Attack Speed of the next Basic Attack is increased by 80% (and Attack Speed cap is increased to 500%) and triggers Attack Effects an additional 2 time(s).", ""},
        {"Great Dragon Spear", "great-dragon-spear", "Attack", 3, 2140, "Physical Attack +70, Critical Chance +20%, Cooldown Reduction +10%", "Supreme Warrior (passive): After casting an Ultimate, increase Movement Speed by 30% for 7.5s. This effect has a 15s cooldown.", ""},
        {"Guardian Helmet", "guardian-helmet", "Defense", 3, 2500, "HP +1800, HP Regen +20", "Recovery (passive): After 5s out of combat, recover (2.5% Max HP) HP per second. Defender (passive): Upon taking more than 500 damage in a single instance, recover 30 (+0.3% Max HP)% HP from the excess damage beyond that amount.", ""},
        {"Haas's Claws", "haass-claws", "Attack", 3, 2020, "Physical Attack +40, Critical Chance +20%, Attack Speed +15%, unique attribute: 20% Lifesteal", "Frenzy (passive): Critical strikes grant 20% Attack Speed for 2s.", ""},
        {"Healing Necklace", "healing-necklace", "Defense", 1, 140, "HP Regen +4", "None", ""},
        {"Hero's Ring", "heros-ring", "Defense", 1, 450, "HP +150, Cooldown Reduction +5%", "None", ""},
        {"Holy Crystal", "holy-crystal", "Magic", 3, 3000, "Magic Power +165", "Mystery (passive): Gains 21%-35% extra Magic Power (scales with level).", ""},
        {"Hunter Strike", "hunter-strike", "Attack", 3, 2010, "Physical Attack +80, Cooldown Reduction +10%, unique attribute: 15 Physical Penetration", "Retribution (passive): Dealing damage to the same enemy hero or creep 5 times in a row grants 50% extra Movement Speed that decays over 3s (8s cooldown).", ""},
        {"Ice Queen Wand", "ice-queen-wand", "Magic", 3, 2040, "Magic Power +60, Spell Vamp +10%, HP +300, Movement Speed +7%", "Ice Bound (passive): When a skill deals damage to an enemy hero, it will also slow them by 10% for 2s (stacks up to 3 times). This effect has a 0.4s cooldown.", ""},
        {"Ice Retribution", "ice-retribution", "Jungling", 1, 0, "None", "Hunter (passive): After dealing damage to a Creep, deal 40 (+3*Hero Level) + (+1% Max HP) True Damage to the target over 3s (damage is increased by 100% for non-Marksmen heroes). Ice Retribution (active): When cast on an enemy hero, deals 100 True Damage and steals 52-80 Movement Speed (scales with level) for 3s. Cooldown: 35s.", ""},
        {"Immortality", "immortality", "Defense", 3, 2120, "HP +850, Physical Defense +15", "Immortal (passive): Resurrect 2.5s upon death and get 16% HP and a shield that can absorb 150 (+70*Hero Level) damage. Shield lasts 3s. This effect has a 210s cooldown.", ""},
        {"Iron Hunting Bow", "iron-hunting-bow", "Attack", 1, 450, "Physical Attack +10, Cooldown Reduction +5%", "None", ""},
        {"Javelin", "javelin", "Attack", 1, 320, "Critical Chance +8%", "None", ""},
        {"Knife", "knife", "Attack", 1, 280, "Attack Speed +10%", "None", ""},
        {"Lantern of Hope", "lantern-of-hope", "Magic", 1, 0, "Magic Power +20, Movement Speed +4%, Cooldown Reduction +2%", "Lantern of Hope (passive): The equipment's attributes scale with hero level.", "Only available to Floryn."},
        {"Leather Jerkin", "leather-jerkin", "Defense", 1, 220, "Physical Defense +14", "None", ""},
        {"Legion Sword", "legion-sword", "Attack", 2, 910, "Physical Attack +60", "None", ""},
        {"Lightning Truncheon", "lightning-truncheon", "Magic", 3, 2250, "Magic Power +75, Mana +400, Cooldown Reduction +10%", "Resonate (passive): Every 6s, the next skill echoes, dealing 255 (+85% Total Magic Power) extra Magic Damage to all enemies in range.", ""},
        {"Magic Blade", "magic-blade", "Attack", 2, 1050, "Physical Attack +25, Lifesteal +10%", "Lifeline (passive): When taking damage that reduces HP below 30%, gain a (60*Hero Level) shield and 50% Movement Speed that rapidly decays over 3s. This effect has a 60s cooldown.", ""},
        {"Magic Boots", "magic-boots", "Movement", 3, 720, "HP +150, Movement Speed +40, Cooldown Reduction +10%", "None", ""},
        {"Magic Necklace", "magic-necklace", "Magic", 1, 120, "Mana Regen +2 per 5s", "None", ""},
        {"Magic Potion", "magic-potion", "Magic", 3, 1500, "None", "Increase Power (passive): Upon purchase, grants 30 extra Magic Power and 10% Cooldown Reduction for 120s.", ""},
        {"Magic Resist Cloak", "magic-resist-cloak", "Defense", 1, 220, "Magic Defense +14", "None", ""},
        {"Magic Wand", "magic-wand", "Magic", 1, 820, "Magic Power +45", "None", ""},
        {"Malefic Gun", "malefic-gun", "Attack", 3, 2120, "Physical Attack +40, Attack Speed +20%", "Armor Buster (passive): Increase Physical Penetration by 30%. Malefic Energy (passive): Increases Basic Attack range by 12%. When hitting a target, gains 10% Movement Speed for 0.5s.", ""},
        {"Malefic Roar", "malefic-roar", "Attack", 3, 2060, "Physical Attack +60", "Armor Buster (passive): Increase Physical Penetration by 30%. Breaker (passive): When attacking an enemy, gains 0.1% extra Physical Penetration for each point of the enemy's Physical Defense, capped at 30%.", ""},
        {"Molten Essence", "molten-essence", "Defense", 2, 800, "HP +540", "Burning Soul (passive): Deals (0.6% Max HP) Magic Damage to nearby enemies per second. This damage is increased by 125 (+15*Hero Level)% against creeps and minions.", ""},
        {"Mystery Codex", "mystery-codex", "Magic", 1, 300, "Magic Power +15", "None", ""},
        {"Mystic Container", "mystic-container", "Magic", 2, 500, "Magic Power +15, Spell Vamp +8%", "None", ""},
        {"Ogre Tomahawk", "ogre-tomahawk", "Attack", 2, 650, "Physical Attack +25, HP +230", "None", ""},
        {"Oracle", "oracle", "Defense", 3, 1860, "HP +850, Physical Defense +20, Magic Defense +20, Cooldown Reduction +10%", "Bless (passive): Received Shield and HP Regen effects are increased by 25%.", ""},
        {"Power Crystal", "power-crystal", "Magic", 1, 220, "Mana +280", "None", ""},
        {"Power Potion", "power-potion", "Attack", 3, 1500, "None", "Increase Power (passive): Upon purchase, grants 30 Physical Attack and 15% Lifesteal for 120s.", ""},
        {"Queen's Wings", "queens-wings", "Defense", 3, 2250, "Adaptive Attack +30, Spell Vamp +10%, HP +750, Cooldown Reduction +10%", "Demonize (passive): When HP drops below 40%, gains 30% Damage Reduction for 3s and reduces skill cooldowns by 2s. The effect has a 60s cooldown. Defiance (passive): For every 1% HP lost, damage is increased by 0.25%, up to 15%.", ""},
        {"Radiant Armor", "radiant-armor", "Defense", 3, 1880, "HP +950, HP Regen +12, Magic Defense +40", "Holy Blessing (passive): Taking Magic Damage grants 5 (+1*Hero Level) Magic Defense for 5s, up to 6 stacks (can only gain 1 stack(s) every 0.4s).", ""},
        {"Rapid Boots", "rapid-boots", "Movement", 3, 720, "HP Regen +12, Slow Reduction +35%, Movement Speed +55", "None", ""},
        {"Regular Spear", "regular-spear", "Attack", 2, 600, "Physical Attack +20, Attack Speed +10%", "None", ""},
        {"Rock Potion", "rock-potion", "Defense", 3, 1500, "None", "Increase Power (passive): Upon purchase, grants 500 Max HP and 5% Damage Reduction for 120s.", ""},
        {"Rogue Meteor", "rogue-meteor", "Attack", 2, 900, "Critical Chance +10%, Attack Speed +15%", "None", ""},
        {"Rose Gold Meteor", "rose-gold-meteor", "Attack", 3, 2030, "Physical Attack +30, Attack Speed +20%, Lifesteal +10%", "Dragon Scale (passive): Every 4 extra Physical Attack increases Hybrid Defense by 1, up to 50 (effect is halved if Main Role is not Fighter). Lifeline (passive): When taking damage that reduces HP below 30%, gain a (120*Hero Level) shield and 50% Movement Speed that rapidly decays over 3s. This effect has a 60s cooldown.", ""},
        {"Sea Halberd", "sea-halberd", "Attack", 3, 2050, "Physical Attack +80, Attack Speed +20%", "Lifebane (passive): Dealing damage to a target will reduce the Shield and HP Regen effects on them to 60% of normal for 3s. Punish (passive): Increase damage by 8% against enemy heroes with higher extra HP.", ""},
        {"Silence Robe", "silence-robe", "Defense", 2, 1020, "HP +540, Magic Defense +23", "None", ""},
        {"Sky Piercer", "sky-piercer", "Attack", 3, 1500, "Adaptive Attack +60, Movement Speed +15", "Lethality (passive): After dealing damage to an enemy hero, executes the hero if their HP is lower than 4%. Gains 10 stack(s) of Lethality for each kill and loses 30% of current stack(s) for each death. Each stack of Lethality increases the HP threshold of the execute effect by 0.1%, stacking up to 80 times.", ""},
        {"Starlium Scythe", "starlium-scythe", "Magic", 3, 2120, "Magic Power +75, Hybrid Lifesteal +8%, Mana Regen +6 per 5s, Cooldown Reduction +10%", "Crisis (passive): After casting a skill, the next Basic Attack within 3s deals 90 (+60% Total Magic Power) extra True Damage and reduces the target's Movement Speed by 15% for 1.5s (1.5s cooldown).", ""},
        {"Steel Legplates", "steel-legplates", "Defense", 2, 630, "Physical Defense +35", "None", ""},
        {"Swift Boots", "swift-boots", "Movement", 3, 720, "Attack Speed +15%, Movement Speed +40", "None", ""},
        {"Swift Crossbow", "swift-crossbow", "Attack", 2, 1000, "Attack Speed +20%", "Crossbow (passive): Each Basic Attack deals 40 extra Adaptive Damage. Impulse (passive): Basic Attacks grant 3% extra Attack Speed for 3s, capped at 5 stacks.", ""},
        {"Throw Forbidden", "throw-forbidden", "Movement", 1, 0, "None", "Heavy Mountain (passive): Become immune to allied Jawhead's Ejector in this match.", "Only available when your team includes Jawhead."},
        {"Thunder Belt", "thunder-belt", "Defense", 3, 1820, "HP +600, Physical Defense +15, Magic Defense +15, Movement Speed +20", "Thunderbolt (passive): Every 4s, the next Basic Attack deals 50 (+100% Extra Physical Defense)(100% Extra Magic Defense) extra True Damage to the target and enemies around them, and briefly slows them by 99%. Hybrid Defense permanently increases by 1 each time the attack hits an enemy hero. This effect is reduced to 50% for Marksmen, Mages, and Assassins.", ""},
        {"Tome of Evil", "tome-of-evil", "Magic", 2, 950, "Magic Power +30, Mana Regen +2 per 5s, Cooldown Reduction +10%", "None", ""},
        {"Tough Boots", "tough-boots", "Movement", 3, 720, "Magic Defense +18, Movement Speed +40", "Fortitude (passive): CC and Slow Duration reduced by 25%", ""},
        {"Vampire Mallet", "vampire-mallet", "Attack", 1, 400, "Physical Attack +8, Lifesteal +8%", "None", ""},
        {"Vitality Crystal", "vitality-crystal", "Defense", 1, 300, "HP +230", "None", ""},
        {"War Axe", "war-axe", "Attack", 3, 2100, "Physical Attack +35, Hybrid Lifesteal +8%, HP +400, Cooldown Reduction +10%", "Fighting Spirit (passive): Attacks grant 12 extra Physical Attack per second for 4s, up to 6 stacks. Deals extra 10% True Damage based on the damage dealt (no damage reduction counted) at full stacks. Marksmen, Mages, and Supports only receive 50% of these stacked effects.", ""},
        {"Warrior Boots", "warrior-boots", "Movement", 3, 720, "Physical Defense +18, Movement Speed +40", "Valor (passive): Gain 4 extra Physical Defense for 3s when taking Physical Damage, up to 20.", ""},
        {"Wind of Nature", "wind-of-nature", "Attack", 3, 1910, "Physical Attack +30, Attack Speed +20%, Lifesteal +10%", "Wind Chant (active): Become immune to all Physical Damage for 2s (duration is halved if Main Role is not Marksman; 90s cooldown). Cooldown: 90s.", ""},
        {"Windtalker", "windtalker", "Attack", 3, 1880, "Critical Chance +20%, Attack Speed +35%, Movement Speed +20", "Typhoon (passive): Every 5-2s (reduced by 0.2s for each Basic Attack), the next Basic Attack will hit up to 3 enemy units for 150-362 Magic Damage. (This attack can Crit and the damage increases to 200% against Minions.)", ""},
        {"Winter Crown", "winter-crown", "Attack", 3, 1910, "Adaptive Attack +45, HP +400, Cooldown Reduction +5%", "Frozen (active): Becomes frozen, untargetable, and immune to damage for 2s (100s cooldown). Cannot move or cast skills while frozen, but skills already cast won't be interrupted. Cooldown: 100s.", ""},
        {"Wishing Lantern", "wishing-lantern", "Magic", 3, 2250, "Magic Power +75, Mana +400, Cooldown Reduction +10%", "Butterfly Goddess (passive): For every 900 Magic Damage dealt to an enemy hero (calculated before Damage Reduction), a Butterfly Goddess is summoned to attack the enemy hero, dealing Magic Damage equal to 8% of their current HP.", ""},
    };
    return t;
}

// Returns nullptr if this exact item name was never scraped.
inline const Item* Lookup(const std::string& name) {
    for (const Item& it : Table()) if (name == it.name) return &it;
    return nullptr;
}

} // namespace items
