// Runs in the game's page. Reads the game's state and never changes it.
(() => {
  // Touch runs at 30-70 and penetration at 60-100. Players set limits on their toys.
  const TOUCH = [30, 70], THRUST = [60, 100], IDLE_MS = 120_000;
  const INSIDE = /^(double)?penetrated$|^tentacle(deep)?$/;
  const HELD = /penetrate$|^(mfingers|mvaginafist|manus)$/;
  const NAMES = ["active", "scene", "thrust", "front", "front_thrust", "back", "back_thrust", "mouth", "arousal", "nonconsent"];

  const share = (value, max) => Math.min(Math.max(value / max || 0, 0), 1);
  // Unknown contacts count as touch, so new partners in modded copies still work.
  const contact = value => typeof value === "string" && !/^(none|cover|gagged|)$/.test(value);

  function read(V) {
    const hands = [V.leftarm, V.rightarm].filter(hand => typeof hand === "string");
    const holds = pattern => hands.some(hand => pattern.test(hand));
    const touching = part => contact(V[part + "use"]) || contact(V[part + "state"]);
    const inside = part => INSIDE.test(V[part + "state"]) || HELD.test(V[part + "use"]);

    // Partner arousal sets the game's own thrust animation. X-Change calls it pleasure.
    const pace = V.enemytype === "machine" ? share(V.machine?.speed ?? 3, 3)
      : V.combat ? share(V.enemypleasure ?? V.enemyarousal, V.enemypleasuremax ?? V.enemyarousalmax)
      : share(V.arousal, V.arousalmax);
    const climax = V.orgasmdown > 0;
    const level = (on, [low, high]) => !on ? 0 : Math.round(climax ? high : low + (high - low) * pace);
    const zone = (touched, entered) =>
      [climax && touched ? 100 : Math.max(level(touched, TOUCH), level(entered, THRUST)), level(entered, THRUST)];

    const [front, front_thrust] = zone(
      touching("vagina") || touching("penis") || holds(/^m(vagina|penis|balls)/),
      inside("vagina") || inside("penis") || /^other(vagina|anus|mouth)$/.test(V.penisstate) || holds(/^mvaginadildo/));
    const [back, back_thrust] = zone(touching("anus") || holds(/^manus/), inside("anus") || holds(/^manusdildo/));
    const [mouth, mouth_thrust] = zone(touching("mouth"), inside("mouth"));
    return {
      scene: Math.max(front, back, mouth, climax ? 100 : level(true, TOUCH)),
      thrust: Math.max(front_thrust, back_thrust, mouth_thrust),
      front, front_thrust, back, back_thrust, mouth,
      nonconsent: V.combat && V.consensual === 0 ? 1 : 0,
    };
  }

  let clicked = Date.now(), orgasm = 0;
  for (const type of ["pointerdown", "keydown"]) addEventListener(type, () => { clicked = Date.now(); }, true);

  const post = (values, events = []) =>
    window.ipc.postMessage([...NAMES.map(name => `${name}=${values[name] ?? 0}`), ...events].join("\n"));

  function send() {
    const V = window.SugarCube?.State?.variables;
    if (V?.combat === undefined) return;
    const awake = Date.now() - clicked < IDLE_MS;
    const values = {
      active: 1,
      ...(awake && (V.combat || V.masturbating) ? read(V) : {}),
      arousal: awake ? Math.round(100 * share(V.arousal, V.arousalmax)) : 0,
    };
    post(values, V.orgasmdown > Math.max(orgasm, 0) ? ["!orgasm"] : []);
    orgasm = V.orgasmdown;
  }

  setInterval(send, 250);
  // Rest the toys while the page reloads.
  addEventListener("pagehide", () => post({}));
})();
