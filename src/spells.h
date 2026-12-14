// Real battle spell data scraped from mlbbdex.com/en/spells (https://mlbbdex.com/en/spells/<slug>),
// snapshot taken 2026-12-05, mlbbdex's patch 2.2.32. Icon files are each spell's official
// icon, downloaded (and converted from .webp) once into assets/spell_icons/<slug>.png --
// NOT yet wired into rendering (see heroes.h for the same caveat). Regenerate with
// tools/gen_spells_h.py from tools/spells_raw.txt if the scrape is ever refreshed.
#pragma once
#include <string>
#include <vector>

namespace spells {

struct Spell {
    const char* name;
    const char* slug;     // also assets/spell_icons/<slug>.png
    int cooldownSec;
    const char* effect;
    const char* whoFor;   // mlbbdex's "who it's for" one-liner
};

inline const std::vector<Spell>& Table() {
    static const std::vector<Spell> t = {
        {"Flicker", "flicker", 120, "Teleports the hero a short distance.", "Almost everyone: initiating, escaping, animation canceling."},
        {"Retribution", "retribution", 35, "Deals heavy damage to a monster and speeds up jungle farming.", "Mandatory for the jungler."},
        {"Revitalize", "revitalize", 60, "Creates an area that heals allies inside it.", "Supports against damage spread over time."},
        {"Petrify", "petrify", 60, "Slows, then immobilizes nearby enemies.", "Tanks without reliable crowd control."},
        {"Vengeance", "vengeance", 75, "Reflects part of the damage taken for the duration.", "EXP lane fighters."},
        {"Purify", "purify", 90, "Removes crowd control effects and grants brief immunity.", "Carries targeted by a single crowd control: against Chou, Franco, Kaja."},
        {"Flameshot", "flameshot", 50, "Fires a flaming shot that knocks back nearby enemies and deals Magic Damage that grows with distance.", "Mages and marksmen who need to finish from range or peel."},
        {"Inspire", "inspire", 75, "Greatly increases attack speed and ignores part of the target's armor.", "Marksmen that rely on basic attacks."},
        {"Aegis", "aegis", 75, "Grants a shield to yourself and nearby allies.", "Supports and protective tanks."},
        {"Sprint", "sprint", 100, "Increases movement speed and removes slows.", "Heroes without mobility who need to reposition."},
        {"Execute", "execute", 60, "Deals damage based on the target's missing HP.", "Junglers and assassins who need to secure kills."},
        {"Arrival", "arrival", 90, "Teleports the hero to an allied turret or minion.", "Solo lane heroes who need to get back fast after recalling."},
    };
    return t;
}

// Returns nullptr if this exact spell name was never scraped.
inline const Spell* Lookup(const std::string& name) {
    for (const Spell& s : Table()) if (name == s.name) return &s;
    return nullptr;
}

} // namespace spells
