// Real emblem/talent data scraped from mlbbhub.com/emblems (https://mlbbhub.com/emblems/<slug>),
// snapshot taken 2026-12-05. "Loadout" is mlbbhub's own editorial meta-call, not an in-game
// default. Icon files are each emblem's official icon, downloaded once into
// assets/emblem_icons/<slug>.png -- NOT yet wired into rendering (see heroes.h for the same
// caveat). Regenerate with tools/gen_emblems_h.py from tools/emblems_raw.txt if refreshed.
#pragma once
#include <string>
#include <vector>

namespace emblems {

struct Talent { const char* name; const char* effect; };
struct LoadoutPick { const char* name; bool core; };  // core=false means a Standard-pool pick

struct Emblem {
    const char* name;
    const char* slug;       // also assets/emblem_icons/<slug>.png
    const char* baseStats;  // mlbbhub's base-stat text, as written
    std::vector<LoadoutPick> loadout;  // mlbbhub's recommended 3-talent pick
    std::vector<Talent> standardTalents;
    std::vector<Talent> coreTalents;
};

inline const std::vector<Emblem>& Table() {
    static const std::vector<Emblem> t = {
        {"Basic Common", "common", "Hybrid Regen +12, HP +275, Adaptive Attack +22", {
            {"Thrill", false},
            {"Wilderness Blessing", false},
            {"Impure Rage", true},
        }, {
            {"Thrill", "Gain 16 Adaptive Attack."},
            {"Swift", "Gain 10% extra Attack Speed."},
            {"Wilderness Blessing", "Movement Speed in the Jungle and River is increased by 10%. This bonus is halved when in combat with enemy heroes, Lord or Turtle."},
            {"Seasoned Hunter", "Damage against Lord and Turtle is increased by 15%. This bonus is halved against regular Creeps and doesn't affect the damage of Retribution."},
        }, {
            {"Impure Rage", "Dealing damage with skills deals 4% of target's Max HP as extra Adaptive Damage and restores 2% Mana on hit. If the hero does not use Mana, recovers 1% HP instead. Extra damage to non-hero units capped at 120. Cooldown: 5s."},
            {"Quantum Charge", "Dealing damage to non-Turret targets with Basic Attacks increases Movement Speed by 30% for 1.5s and recovers 75-180 HP (scales with level). Cooldown: 10s."},
            {"War Cry", "After every 3 separate Basic Attacks or skills hit an enemy hero, all damage dealt increases by 8% for 6s. Cooldown: 6s."},
            {"Temporal Reign", "Casting an Ultimate reduces other active skills' remaining cooldowns by 1.5x within 4s, extended by 2s on kills/assists. Cooldown: 20s."},
        }},
        {"Tank", "tank", "HP +500, Hybrid Defense +10, HP Regen +4", {
            {"Vitality", false},
            {"Tenacity", false},
            {"Concussive Blast", true},
        }, {
            {"Vitality", "Gain 225 extra Max HP."},
            {"Tenacity", "When HP is below 50%, Damage Reduction is increased by 5%."},
        }, {
            {"Concussive Blast", "After the next Basic Attack, deals 100 (+8% Max HP) Magic Damage to nearby enemies (50% damage to minions). Cooldown: 15s."},
        }},
        {"Assassin", "assassin", "Adaptive Penetration +14, Adaptive Attack +10, Movement Speed +3%", {
            {"Rupture", false},
            {"Master Assassin", false},
            {"Killing Spree", true},
        }, {
            {"Rupture", "Gain 5 Adaptive Penetration. Gain Physical Penetration if extra Physical Attack is higher than extra Magic Power, otherwise Magic Penetration."},
            {"Master Assassin", "If there is only one enemy hero nearby, damage dealt to them is increased by 7%."},
        }, {
            {"Killing Spree", "When damaging heroes below 30% HP, instantly recover 15% of Lost HP and gain 20% Movement Speed for 3s, resets cooldown on kill. Cooldown: 30s."},
        }},
        {"Mage", "mage", "Magic Power +30, Cooldown Reduction +5%, Magic Penetration +8", {
            {"Inspire", false},
            {"Bargain Hunter", false},
            {"Lethal Ignition", true},
        }, {
            {"Inspire", "Cooldown Reduction is increased by 5% and Mana Regen by 2."},
            {"Bargain Hunter", "Equipment can be purchased at 95% of their base price."},
        }, {
            {"Lethal Ignition", "Dealing damage greater than 7% of an enemy hero's Max HP 3 times within 5s scorches the target for an additional 162-750 Adaptive Damage (scales with level). Cooldown: 15s."},
        }},
        {"Fighter", "fighter", "Hybrid Lifesteal +10%, Adaptive Attack +16, Hybrid Defense +8", {
            {"Firmness", false},
            {"Festival of Blood", false},
            {"Brave Smite", true},
        }, {
            {"Firmness", "Gain 8 extra Physical & Magic Defense."},
            {"Festival of Blood", "Gain 6% Spell Vamp. Each hero kill or assist grants an additional 0.5% Spell Vamp, up to 12 stacks."},
        }, {
            {"Brave Smite", "Dealing skill damage to an enemy hero recovers 5% of Max HP. Cooldown: 6s."},
        }},
        {"Support", "support", "Healing Effect +12%, Cooldown Reduction +10%, Movement Speed +6%", {
            {"Agility", false},
            {"Pull Yourself Together", false},
            {"Focusing Mark", true},
        }, {
            {"Agility", "Gain 4% extra Movement Speed."},
            {"Pull Yourself Together", "Cooldowns of Battle Spells and equipment's active skills are reduced by 12% initially, +1% per kill/assist up to 8 stacks."},
        }, {
            {"Focusing Mark", "After damaging an enemy hero, allied heroes deal 6% more damage to them and gain 10% Movement Speed for 3s. Cooldown: 4s."},
        }},
        {"Marksman", "marksman", "Attack Speed +15%, Adaptive Attack +16, Adaptive Penetration +10%", {
            {"Fatal", false},
            {"Weapon Master", false},
            {"Weakness Finder", true},
        }, {
            {"Fatal", "Gain 5% extra Crit Chance and 5% extra Crit Damage."},
            {"Weapon Master", "Physical Attack and Magic Power granted by equipment, emblems, and skills are increased by 8%."},
        }, {
            {"Weakness Finder", "Basic Attacks slow enemies by 50% and reduce their Attack Speed by 30% for 1s. Cooldown: 10s (each Basic Attack reduces it by 1s, down to 3s)."},
        }},
    };
    return t;
}

// Returns nullptr if this exact emblem name was never scraped.
inline const Emblem* Lookup(const std::string& name) {
    for (const Emblem& e : Table()) if (name == e.name) return &e;
    return nullptr;
}

} // namespace emblems
