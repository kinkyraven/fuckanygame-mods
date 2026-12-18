using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

// A fresh pair of consecutive snapshots is required after any gap, focus change
// or new recording. Only read the counter for the recording owner.
sealed class LossCounter
{
    int lastTime = -1, lastCount;
    string source;
    long nextAllowed;

    public void Reset() { lastTime = -1; }

    public bool Update(string path, byte[] data, int owner, long clock, long now)
    {
        if (data.Length != 44 || BitConverter.ToInt32(data, 0) != 20480201 ||
            BitConverter.ToInt32(data, 40) != 20480201 || owner < 1 || owner > 8)
        {
            Reset();
            return false;
        }
        int time = BitConverter.ToInt32(data, 4);
        int count = BitConverter.ToInt32(data, 4 + owner * 4);
        if (time < 0 || Math.Abs(time * 1000L - clock) > 15000 || count < 0)
        {
            Reset();
            return false;
        }
        if (path == source && time == lastTime && count == lastCount) return false;
        bool lost = path == source && lastTime >= 0 && time > lastTime && time <= lastTime + 2 &&
                    count > lastCount && now >= nextAllowed;
        source = path;
        lastTime = time;
        lastCount = count;
        if (lost) nextAllowed = now + 5000;
        return lost;
    }
}

sealed class Match
{
    readonly Replay replay;
    readonly string path;
    readonly string profile;
    readonly LossCounter losses = new LossCounter();
    readonly PopulationLoss population = new PopulationLoss();
    readonly HashSet<string> events = new HashSet<string>();
    long size, advanced = -100000, lastPoll, lastCounter = -100000;
    double activity, phase;
    bool active, hasMapCounters;
    long nextDeath;

    public Match(string file)
    {
        replay = new Replay(file);
        path = file;
        size = new FileInfo(path).Length;
        profile = Path.Combine(Directory.GetParent(Path.GetDirectoryName(file)).FullName, "profile");
    }

    public bool Ended { get { return replay.Ended; } }

    bool CheckLosses(long now, Func<Population> readPopulation)
    {
        var current = !Directory.Exists(profile) ? new FileInfo[0] : new DirectoryInfo(profile).GetFiles("FEG*.xsdat")
            .Where(f => f.Length == 44 && Math.Abs((DateTime.UtcNow - f.LastWriteTimeUtc).TotalSeconds) < 3)
            .ToArray();
        // Once a map provides its own counters, never fall back on a missed write.
        if (current.Length > 0) hasMapCounters = true;
        if (!hasMapCounters) return population.Update(readPopulation == null ? null : readPopulation(), now);
        if (current.Length != 1)
        {
            losses.Reset();
            return false;
        }
        var file = current[0];
        using (var stream = Companion.OpenShared(file.FullName))
        {
            var snapshot = new BinaryReader(stream).ReadBytes(44);
            return losses.Update(file.FullName, snapshot, replay.Owner, replay.Clock, now);
        }
    }

    public string Poll(long now, bool focused, Func<Population> readPopulation = null)
    {
        events.Clear();
        bool resumed = now - lastPoll > 1500;
        double elapsed = Math.Min(0.5, (now - lastPoll) / 1000.0);
        lastPoll = now;
        long previous = replay.Clock;
        var length = new FileInfo(path).Length;
        if (length < size) throw new InvalidDataException("Recording truncated");
        if (length > size)
        {
            using (var stream = Companion.OpenShared(path))
                replay.Read(stream, name => events.Add(name));
            size = length;
            if (replay.Clock > previous) advanced = now;
        }

        // Never play a backlog on launch, alt-tab, resume or an old recording.
        bool ready = focused && !Ended && now - advanced < 7000 && replay.Clock > 0;
        if (!ready || !active || resumed || replay.Clock - previous > 15000)
        {
            losses.Reset();
            population.Reset();
            events.Clear();
            activity = 0;
            active = ready;
        }
        if (!ready) return "active=0\npace=0";
        if (now - lastCounter >= 350)
        {
            lastCounter = now;
            try
            {
                if (CheckLosses(now, readPopulation) && now >= nextDeath)
                {
                    events.Add("unit_death");
                    nextDeath = now + 5000;
                }
            }
            catch (IOException) { losses.Reset(); population.Reset(); }
        }

        // Orders lift the rhythm, then decay gradually while villagers work.
        // A second, slower wave varies the strength between construction bursts.
        activity = Math.Min(1, activity * Math.Exp(-elapsed / 7) + 0.19 * events.Count);
        phase += elapsed * (0.30 + activity * 0.61) * Math.PI * 2;
        double swell = 0.5 + 0.5 * Math.Sin(now / 6900.0);
        int pace = (int)Math.Round(10 + 18 * activity + 7 * swell +
            (6 + 6 * activity) * (1 + Math.Sin(phase)));
        return "active=1\npace=" + pace + string.Concat(events.Select(name => "\n!" + name));
    }
}
