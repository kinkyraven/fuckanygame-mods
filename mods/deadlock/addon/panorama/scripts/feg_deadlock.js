(function () {
    "use strict";

    var context = $.GetContextPanel();
    var started = Date.now();
    var serial = 0;
    var nextBeat = 0;
    var hud, top, impact, signature, previous;

    function report(name) {
        $.Msg(["[FEG-DL/1]", started, ++serial, Date.now(), name].join(" "));
    }

    function valid(panel) {
        return panel && panel.IsValid();
    }

    function locate() {
        hud = context;
        while (valid(hud) && hud.paneltype !== "CitadelHud" && hud.id !== "Hud") {
            hud = hud.GetParent();
        }
        if (!valid(hud)) return;
        top = hud.FindChildTraverse("TopBar");
        impact = hud.FindChildTraverse("damageImpactInfo");
        signature = hud.FindChildTraverse("hud_signature");
    }

    // Keep only the visible outcome. Neither names nor target IDs leave the HUD.
    function outcomes() {
        var result = new Map();
        impact.Children().forEach(function (row) {
            if (!row.BHasClass("damageImpactInstance")) return;
            if (row.BHasClass("assist")) result.set(row, "assist");
            else if (row.BHasClass("killed")) result.set(row, "kill");
        });
        return result;
    }

    function charges(icon) {
        if (icon.BHasClass("has_stack_charges")) {
            var meter = icon.FindChildrenWithClassTraverse("stack_charges")[0];
            if (meter && typeof meter.lowervalue === "number") return Math.floor(meter.lowervalue);
        }
        if (icon.BHasClass("cooldown_refills_all_charges")) {
            var label = icon.FindChildrenWithClassTraverse("unifiedChargeCounter")[0];
            if (label && /^\d+$/.test(label.text)) return Number(label.text);
        }
        return null;
    }

    function abilities(last) {
        var state = new Map();
        signature.FindChildrenWithClassTraverse("ability_container").forEach(function (icon) {
            if (!icon.BHasClass("trained")) return;
            var count = charges(icon);
            var active = icon.BHasClass("active");
            var cooling = icon.BHasClass("cooling_down");
            var before = last && last.get(icon);
            state.set(icon, { count: count, active: active, cooling: cooling });
            if (!before) return;
            if (count !== null || before.count !== null) {
                if (count === null || before.count === null) return;
                if (count < before.count) report("ability_used");
                if (count > before.count) report("cooldown_ready");
            } else {
                // Activation and cooldown can start on different frames for one cast.
                if (!before.active && !before.cooling && (active || cooling)) report("ability_used");
                if (before.cooling && !cooling) report("cooldown_ready");
            }
        });
        return state;
    }

    function sample() {
        if (!valid(top) || !valid(impact) || !valid(signature) || !valid(hud)) {
            previous = null;
            locate();
            if (!valid(hud) || !valid(top) || !valid(impact) || !valid(signature)) return;
        }
        if (hud.BHasClass("replay_playback") || hud.BHasClass("TeamSpectator") ||
            hud.BHasClass("GameStatePreGame") || hud.BHasClass("GameStatePreGameWait")) {
            previous = null;
            return;
        }
        var player = top.FindChildrenWithClassTraverse("LocalPlayer")[0];
        if (!valid(player)) {
            previous = null;
            return;
        }
        var samePlayer = previous && previous.player === player;
        var dead = player.BHasClass("Dead");
        if (samePlayer && !previous.dead && dead) report("death");
        var observing = dead || hud.BHasClass("spec_mode") || hud.BHasClass("deathReplayActive");
        var continuing = samePlayer && !previous.observing && !observing;
        var results = observing ? null : outcomes();
        if (continuing) {
            results.forEach(function (event, row) {
                if (!previous.results.has(row)) report(event);
            });
        }
        previous = {
            player: player, dead: dead, observing: observing, results: results,
            abilities: observing ? null : abilities(continuing && previous.abilities)
        };
        if (Date.now() >= nextBeat) {
            report("heartbeat");
            nextBeat = Date.now() + 2000;
        }
    }

    function tick() {
        if (!valid(context)) return;
        try {
            sample();
        } catch (error) {
            // Panels can disappear during a HUD rebuild. Reacquire without firing edges.
            previous = hud = null;
        }
        $.Schedule(previous ? 0.1 : 0.5, tick);
    }

    tick();
})();
