using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

static class Tests
{
    static void Check(bool ok, string error)
    {
        if (!ok) throw new Exception(error);
    }

    static void FragmentedReplay()
    {
        var replay = new Replay("MP Replay test (2).aoe2record");
        var data = new MemoryStream();
        var writer = new BinaryWriter(data);
        foreach (var word in new[] { 8, 0, 5, 500, 1, 1, 2, 0, 0, 0, 2, 104 }) writer.Write(word);
        foreach (var actor in new byte[] { 1, 2 })
        {
            writer.Write(1);
            writer.Write(4);
            writer.Write(new byte[] { 102, actor, 0, 0 });
            writer.Write(0);
        }
        writer.Write(6);
        var events = new List<string>();
        var tail = new MemoryStream();
        foreach (byte b in data.ToArray())
        {
            tail.Position = tail.Length;
            tail.WriteByte(b);
            replay.Read(tail, events.Add);
        }
        Check(replay.Ended && replay.Clock == 104 && events.SequenceEqual(new[] { "build" }), "partial records or owner filter");
    }

    static void Deaths()
    {
        var deaths = new LossCounter();
        var sample = new byte[44];
        BitConverter.GetBytes(20480201).CopyTo(sample, 0);
        BitConverter.GetBytes(20480201).CopyTo(sample, 40);
        Func<int, int, int> tick = (time, count) => {
            BitConverter.GetBytes(time).CopyTo(sample, 4);
            BitConverter.GetBytes(time * 2).CopyTo(sample, 8); // other player's casualties
            BitConverter.GetBytes(count).CopyTo(sample, 12);
            return deaths.Update("map", sample, 2, time * 1000L);
        };
        Check(tick(20, 8) == 0 && tick(21, 8) == 0, "baseline or opponent loss");
        Check(tick(22, 9) == 1 && tick(22, 9) == 0 && tick(23, 19) == 10, "consecutive death counts");
        Check(tick(39, 22) == 0 && tick(40, 23) == 1, "gap must rebaseline");
        deaths.Reset();
        Check(tick(41, 24) == 0 && tick(42, -1) == 0, "focus or defeat");
        Check(deaths.Update("map", new byte[20], 2, 42000) == 0, "short file");
        Check(tick(52, 25) == 0 && deaths.Update("map", sample, 2, 900000) == 0, "stale snapshot");
        Check(tick(53, 26) == 0, "stale sample left an armed counter");
    }

    static void StandardMaps()
    {
        var loss = new PopulationLoss();
        int time = 0;
        Func<int, bool> read = n => loss.Update(new Population(n, 100), time += 375);
        Check(!read(30) && !read(30) && !read(29) && read(29), "single drop");
        Check(!read(29) && !read(25) && !read(25), "duplicate or bulk deletion");
        Check(!read(26) && !read(26) && !read(25) && !read(24) && !read(24), "growth or staggered deletion");
        Check(!read(23) && !read(24) && !read(24), "one-frame misread");
        Check(!loss.Update(null, time += 375) && !read(23) && !read(23), "missing HUD");
        time += 1500;
        Check(!read(22) && !read(22), "stale baseline");
        Check(!loss.Update(new Population(21, 105), time += 375) &&
              !loss.Update(new Population(21, 105), time += 375), "housing change");
    }

    static void Playback()
    {
        var dir = Directory.CreateDirectory(Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString()));
        try
        {
            var path = Path.Combine(dir.CreateSubdirectory("savegame").FullName, "MP Replay test (1).aoe2record");
            using (var writer = new BinaryWriter(File.Create(path)))
                foreach (var n in new[] { 8, 0, 5, 500, 1, 1, 1, 0, 0, 0, 2, 104 }) writer.Write(n);
            var match = new Match(path);
            Action append = () => {
                using (var writer = new BinaryWriter(File.Open(path, FileMode.Append)))
                    foreach (var n in new[] { 1, 4, 102 + 256, 0, 2, 104, 3, 0, 0, 0 }) writer.Write(n);
            };
            Check(match.Poll(0, true).Contains("active=0"), "old replay");
            append();
            Check(!match.Poll(100, true).Contains("!"), "launch backlog");
            append();
            append();
            Check(match.Poll(200, true) == "active=1\n!build=2", "batched construction");
            Check(!match.Poll(300, true).Contains("!"), "duplicate construction");
            var counters = Path.Combine(dir.CreateSubdirectory("profile").FullName, "FEG Arena.xsdat");
            Action<int, int> snapshot = (time, count) => {
                using (var writer = new BinaryWriter(File.Create(counters)))
                    foreach (int n in new[] { 20480201, time, count, 1, -1, -1, -1, -1, -1, -1, 20480201 })
                        writer.Write(n);
            };
            snapshot(1, 5);
            Check(!match.Poll(500, true).Contains("!unit_death"), "first snapshot");
            snapshot(2, 6);
            Check(match.Poll(1000, true).Contains("!unit_death"), "death not forwarded");
            snapshot(3, 9);
            Check(match.Poll(1400, true) == "active=1\n!unit_death=3", "consecutive map losses");
            append();
            Check(match.Poll(1500, false).Contains("active=0"), "unfocused");
            Check(!match.Poll(1600, true).Contains("!"), "refocus backlog");
            Check(match.Poll(8600, true).Contains("active=0"), "stale replay");
            File.Delete(counters);
            var standard = new Match(path);
            int used = 18;
            Func<Population> hud = () => new Population(used, 25);
            append();
            standard.Poll(9000, true, hud);
            standard.Poll(9400, true, hud);
            used--;
            standard.Poll(9800, true, hud);
            Check(standard.Poll(10200, true, hud).Contains("!unit_death"), "HUD loss not forwarded");
            used--;
            standard.Poll(10600, true, hud);
            Check(standard.Poll(11000, true, hud) == "active=1\n!unit_death", "consecutive HUD losses");
            Check(standard.Poll(11400, true, hud) == "active=1", "idle match");
        }
        finally { dir.Delete(true); }
    }

    // Optional local audit. Never open a UDP socket or print file or player names.
    static void Audit(string dir)
    {
        int completed = 0, failed = 0, early = 0, active = 0;
        var counts = new Dictionary<string, int>();
        foreach (string file in Directory.GetFiles(dir, "MP Replay *.aoe2record").OrderByDescending(File.GetCreationTimeUtc))
        {
            var replay = new Replay(file);
            var opening = new List<string>();
            try
            {
                using (var stream = File.OpenRead(file))
                    replay.Read(stream, name => {
                        if (replay.Clock < 900000) opening.Add(name);
                    });
            }
            catch (InvalidDataException e)
            {
                failed++;
                Console.WriteLine("Skipped at {0} seconds: {1}", replay.Clock/1000, e.Message);
                continue;
            }
            if (replay.Clock < 900000) continue;
            completed++;
            if (opening.Contains("attack")) continue;
            early++;
            if (opening.Contains("build") && opening.Contains("villager")) active++;
            foreach (var name in opening)
            {
                int n;
                counts.TryGetValue(name, out n);
                counts[name] = n + 1;
            }
        }
        Console.WriteLine("{0} reached 15m, {1} without explicit attack orders, {2} with building and villagers, {3} unreadable", completed, early, active, failed);
        foreach (var kv in counts) Console.WriteLine("{0} {1}", kv.Key, kv.Value);
    }

    public static void Main(string[] args)
    {
        FragmentedReplay();
        Deaths();
        StandardMaps();
        Playback();
        if (args.Length > 0) Audit(args[0]);
        Console.WriteLine("OK");
    }
}
