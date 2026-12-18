using System;
using System.IO;
using System.Linq;

// A fresh pair of consecutive snapshots is required after any gap, focus change
// or new recording. Only read the counter for the recording owner.
sealed class LossCounter
{
    int lastTime = -1, lastCount;
    string source;

    public void Reset() { lastTime = -1; }

    public int Update(string path, byte[] data, int owner, long clock)
    {
        if (data.Length != 44 || BitConverter.ToInt32(data, 0) != 20480201 ||
            BitConverter.ToInt32(data, 40) != 20480201 || owner < 1 || owner > 8)
        {
            Reset();
            return 0;
        }
        int time = BitConverter.ToInt32(data, 4);
        int count = BitConverter.ToInt32(data, 4 + owner * 4);
        if (time < 0 || Math.Abs(time * 1000L - clock) > 15000 || count < 0)
        {
            Reset();
            return 0;
        }
        if (path == source && time == lastTime && count == lastCount) return 0;
        bool consecutive = path == source && lastTime >= 0 && time > lastTime && time <= lastTime + 2;
        int lost = consecutive && count > lastCount ? count - lastCount : 0;
        source = path;
        lastTime = time;
        lastCount = count;
        return lost;
    }
}

// Map counters take precedence over estimates from the population display.
sealed class Losses
{
    readonly string profile;
    readonly LossCounter losses = new LossCounter();
    readonly PopulationLoss population = new PopulationLoss();
    bool hasMapCounters;
    long lastCounter = -100000;

    public Losses(string file)
    {
        profile = Path.Combine(Directory.GetParent(Path.GetDirectoryName(file)).FullName, "profile");
    }

    public void Reset()
    {
        losses.Reset();
        population.Reset();
    }

    public int Poll(long now, Replay replay, Func<Population> readPopulation)
    {
        if (now - lastCounter < 350) return 0;
        lastCounter = now;
        try { return Read(now, replay, readPopulation); }
        catch (IOException) { Reset(); return 0; }
        catch (UnauthorizedAccessException) { Reset(); return 0; }
    }

    int Read(long now, Replay replay, Func<Population> readPopulation)
    {
        var current = !Directory.Exists(profile) ? new FileInfo[0] : new DirectoryInfo(profile).GetFiles("FEG*.xsdat")
            .Where(f => f.Length == 44 && Math.Abs((DateTime.UtcNow - f.LastWriteTimeUtc).TotalSeconds) < 3)
            .ToArray();
        // Once a map provides its own counters, never fall back on a missed write.
        if (current.Length > 0) hasMapCounters = true;
        if (!hasMapCounters) return population.Update(readPopulation == null ? null : readPopulation(), now) ? 1 : 0;
        if (current.Length != 1)
        {
            losses.Reset();
            return 0;
        }
        var file = current[0];
        using (var stream = Companion.OpenShared(file.FullName))
        {
            var snapshot = new BinaryReader(stream).ReadBytes(44);
            return losses.Update(file.FullName, snapshot, replay.Owner, replay.Clock);
        }
    }
}
