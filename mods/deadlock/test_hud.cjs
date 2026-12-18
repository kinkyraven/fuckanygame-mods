// Run the script recovered from the built VPK against a minimal Panorama panel tree.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");

function panel(id, ...classes) {
    const children = [];
    const flags = new Set(classes);
    return {
        id, flags, children,
        IsValid: () => true,
        Children: () => children,
        BHasClass: name => flags.has(name),
        FindChildTraverse: name => children.find(child => child.id === name),
        FindChildrenWithClassTraverse: name => children.filter(child => child.BHasClass(name)),
    };
}

const hud = panel("Hud");
const top = panel("TopBar");
const signature = panel("hud_signature");
const impact = panel("damageImpactInfo");
const hero = panel("hero", "LocalPlayer");
const spell = panel("spell", "ability_container", "trained");
const row = panel("impact", "damageImpactInstance", "killed");
hud.children.push(top, signature, impact);
top.children.push(hero);
signature.children.push(spell);
impact.children.push(row);

let now = Date.now();
let tick;
const messages = [];
const $ = {
    GetContextPanel: () => ({ IsValid: () => true, GetParent: () => hud }),
    Schedule: (_, fn) => { tick = fn; },
    Msg: text => messages.push(text),
};
vm.runInNewContext(fs.readFileSync(0, "utf8"), { $, Date: { now: () => now } });
function expect(...events) {
    assert.deepEqual(messages.splice(0).map(line => {
        assert.match(line, /^\[FEG-DL\/1\] \d+ \d+ \d+ \w+$/);
        return line.split(" ").at(-1);
    }), events);
}
expect("heartbeat");
tick();
expect();
impact.children.push(panel("another", "damageImpactInstance", "killed"));
tick();
impact.children.push(panel("third", "damageImpactInstance", "killed", "assist"));
tick();
spell.flags.add("active");
tick();
spell.flags.delete("active");
spell.flags.add("cooling_down");
tick();
spell.flags.delete("cooling_down");
tick();
hero.flags.add("Dead");
tick();
tick();
expect("kill", "assist", "ability_used", "cooldown_ready", "death");

// The feed must establish a fresh baseline after spectating or replacing a hero.
spell.flags.add("cooling_down");
tick();
hero.flags.delete("Dead");
tick();
hud.flags.add("spec_mode");
spell.flags.delete("cooling_down");
tick();
hud.flags.delete("spec_mode");
top.children[0] = panel("next", "LocalPlayer", "Dead");
tick();
top.children[0].flags.delete("Dead");
const meter = panel("meter", "stack_charges");
meter.lowervalue = 2;
spell.flags.add("trained").add("has_stack_charges");
spell.children.push(meter);
tick();
expect();
meter.lowervalue = 1;
tick();
meter.lowervalue = 2;
tick();
expect("ability_used", "cooldown_ready");

now += 2001;
tick();
expect("heartbeat");
hud.flags.add("replay_playback");
now += 2001;
tick();
expect();
