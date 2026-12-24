// Run the page script against made-up game states and check what it sends.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");

const manifest = JSON.parse(fs.readFileSync(`${__dirname}/mod.json`));
let state, tick, time = 0, sent, listeners = {};
const window = { ipc: { postMessage: text => { sent = text; } } };
vm.runInNewContext(fs.readFileSync(`${__dirname}/src/signals.js`, "utf8"), {
  window, Date: { now: () => time }, setInterval: run => { tick = run; },
  addEventListener: (type, run) => { listeners[type] = run; },
});

function read(variables) {
  sent = undefined;
  state = variables;
  window.SugarCube = { State: { variables: state } };
  tick();
  return Object.fromEntries(sent.split("\n").filter(line => /^\w+=/.test(line)).map(line => {
    const [name, value] = line.split("=");
    return [name, Number(value)];
  }));
}
const scene = { combat: 1, enemyarousal: 0, enemyarousalmax: 100, arousal: 0, arousalmax: 100, orgasmdown: -5, orgasmstat: 0 };
const check = (variables, expected) => {
  const actual = read({ ...scene, ...variables });
  for (const name of Object.keys(expected)) assert.equal(actual[name], expected[name], `${name} for ${JSON.stringify(variables)}`);
};

// Nothing is sent before the game is ready, or by another game.
tick();
window.SugarCube = { State: { variables: {} } };
tick();
assert.equal(sent, undefined);

// The manifest and the script declare the same signals.
const values = read({ ...scene, combat: 0 });
assert.deepEqual(Object.keys(values).sort(), manifest.variables.map(v => v.name).sort());
const companion = fs.readFileSync(`${__dirname}/src/main.rs`, "utf8");
assert(companion.includes(`@game ${manifest.game}\n`));
for (const { name, min, max } of manifest.variables) assert(companion.includes(`@var ${name} ${min} ${max}\n`));
assert.deepEqual({ ...values, active: 0 }, Object.fromEntries(Object.keys(values).map(name => [name, 0])));

// Touch is 30-70, penetration is 60-100, and each body part stays separate.
check({ anususe: "penis", anusstate: "entrance" }, { back: 30, back_thrust: 0, front: 0, scene: 30, thrust: 0 });
check({ anususe: "penis", anusstate: "imminent", enemyarousal: 100 }, { back: 70, back_thrust: 0 });
check({ anususe: "penis", anusstate: "penetrated" }, { back: 60, back_thrust: 60, front: 0, thrust: 60 });
check({ anususe: "penis", anusstate: "penetrated", enemyarousal: 150 }, { back: 100, back_thrust: 100 });
check({ vaginause: "tentacle", vaginastate: "tentacledeep", enemyarousal: 50 }, { front: 80, front_thrust: 80, back: 0 });
check({ penisstate: "othermouth" }, { front: 60, front_thrust: 60 });
check({ vaginastate: "othermouth" }, { front: 30, front_thrust: 0 });
check({ mouthuse: "penis", mouthstate: "penetrated" }, { mouth: 60, thrust: 60, front: 0 });
check({ penisuse: "brand new contact" }, { front: 30, front_thrust: 0 });
for (const value of [0, "none", "cover", undefined]) check({ vaginause: value, vaginastate: 0 }, { front: 0, scene: 30 });

// A partner's hand, and contacts the state alone would miss.
check({ vaginause: 1 }, { front: 30, front_thrust: 0 });
check({ anususe: "struggle", anusstate: "struggle_pen" }, { back_thrust: 60 });
check({ anusstate: "othermouth", NPCList: [{ penis: "anus" }, {}] }, { back_thrust: 60, front: 0 });
check({ penisstate: "otherpenis", NPCList: [{ penis: "penis" }] }, { front: 30, front_thrust: 0 });
check({ NPCList: [{ lefthand: "vaginadildo", penis: 0 }] }, { front_thrust: 60, back: 0 });
check({ anususe: "hand", NPCList: [{ righthand: "anus" }] }, { back_thrust: 60, front: 0 });
check({ anususe: "hand", NPCList: [{ righthand: "anusentrance" }] }, { back: 30, back_thrust: 0 });
check({ mouthuse: "lefthand", NPCList: [{ lefthand: "mouth" }] }, { mouth: 30, thrust: 0 });
check({ leftarm: "dildoSelfAnus" }, { back_thrust: 60, front: 0 });
check({ leftarm: "dildoSelfPussyEntrance" }, { front: 30, front_thrust: 0 });

// Machines, X-Change partners and solo scenes each have their own pace.
check({ enemytype: "machine", machine: { speed: 3 }, anususe: "machine", anusstate: "penetrated" }, { back_thrust: 100 });
check({ enemypleasure: 250, enemypleasuremax: 500, vaginastate: "penetrated" }, { front_thrust: 80 });
check({ enemytype: "struggle", enemyarousal: 100, anusstate: "struggle_pen" }, { back_thrust: 60 });
check({ combat: 0, masturbating: 1, arousal: 50, leftarm: "mpenisentrance" }, { front: 50, front_thrust: 0, arousal: 50 });
check({ combat: 0, masturbating: 1, rightarm: "manusdildo", leftarm: "mvaginarub" }, { back_thrust: 60, front: 30 });
check({ combat: 0, masturbating: 1, vaginause: "mfingers", leftarm: "mvagina" }, { front_thrust: 60 });
check({ combat: 0, masturbating: 1, anususe: "manus", leftarm: "manus" }, { back_thrust: 60, front: 0 });
check({ combat: 0, masturbating: 1, leftarm: "manusentrance" }, { back: 30, back_thrust: 0 });
check({ combat: 0, masturbating: 1, leftarm: "mchastityparasiterub" }, { front: 30, front_thrust: 0 });
check({ combat: 0, masturbating: 1, pleasure: 50, pleasuremax: 100, leftarm: "mvaginadildo" }, { front_thrust: 80 });
check({ combat: 0, masturbating: 1, mouth: "mdildomouth" }, { mouth: 60, thrust: 60, front: 0 });
check({ combat: 0, masturbating: 1, mouth: "mpenis", penisuse: "mouth" }, { mouth: 60, front_thrust: 60 });
check({ combat: 0, masturbating: 1, mouth: "mpenisentrance", penisuse: "mouth" }, { mouth: 30, front: 30, thrust: 0 });
for (const mouth of [0, "disabled"]) check({ combat: 0, masturbating: 1, mouth, mouthstate: "penetrated" }, { mouth: 0, thrust: 0 });
check({ combat: 0, anusstate: "penetrated" }, { back: 0, scene: 0 });

check({ consensual: 0 }, { nonconsent: 1 });
check({ consensual: 1 }, { nonconsent: 0 });

// Orgasm maxes whatever is in contact and fires once.
check({ orgasmdown: 3, orgasmstat: 1, anusstate: "penetrated" }, { scene: 100, back: 100, back_thrust: 100, front: 0 });
assert(sent.endsWith("\n!orgasm"));
check({ orgasmdown: 2, orgasmstat: 1 }, { scene: 100 });
assert(!sent.includes("\n!orgasm"));

// Two minutes without a click rests everything except `active`.
const rested = { active: 1, scene: 0, back: 0, back_thrust: 0, arousal: 0 };
time = 119_999;
check({ anusstate: "penetrated", arousal: 50 }, { back: 60 });
time = 120_000;
check({ anusstate: "penetrated", arousal: 50 }, rested);
listeners.pointerdown();
check({ anusstate: "penetrated" }, { back: 60 });
