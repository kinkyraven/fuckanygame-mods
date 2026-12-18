using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

sealed class Match
{
    readonly Replay replay;
    readonly string path;
    readonly Losses losses;
    readonly Dictionary<string, int> events = new Dictionary<string, int>();
    long size, advanced = -100000, lastPoll;
    bool active;

    public Match(string file)
    {
        replay = new Replay(file);
        path = file;
        size = new FileInfo(path).Length;
        losses = new Losses(file);
    }

    public bool Ended { get { return replay.Ended; } }

    // FAG coalesces repeated event names. Keep the count when a replay write batches orders.
    void Count(string name)
    {
        int n;
        events.TryGetValue(name, out n);
        events[name] = n + 1;
    }

    public string Poll(long now, bool focused, Func<Population> readPopulation = null)
    {
        events.Clear();
        bool resumed = now - lastPoll > 1500;
        lastPoll = now;
        long previous = replay.Clock;
        var length = new FileInfo(path).Length;
        if (length < size) throw new InvalidDataException("Recording truncated");
        if (length > size)
        {
            using (var stream = Companion.OpenShared(path))
                replay.Read(stream, Count);
            size = length;
            if (replay.Clock > previous) advanced = now;
        }

        // Never play a backlog on launch, alt-tab, resume or an old recording.
        bool ready = focused && !Ended && now - advanced < 7000 && replay.Clock > 0;
        if (!ready || !active || resumed || replay.Clock - previous > 15000)
        {
            losses.Reset();
            events.Clear();
            active = ready;
        }
        if (!ready) return "active=0";
        int lost = losses.Poll(now, replay, readPopulation);
        if (lost > 0) events["unit_death"] = lost;
        return "active=1" + string.Concat(events.Select(e =>
            "\n!" + e.Key + (e.Value == 1 ? "" : "=" + e.Value)));
    }
}
