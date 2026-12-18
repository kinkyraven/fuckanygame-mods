using System;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

static class Companion
{
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr hwnd, out int pid);
    static volatile bool stop;

    static bool InGame(IntPtr window)
    {
        int pid;
        GetWindowThreadProcessId(window, out pid);
        if (pid == 0) return false;
        try
        {
            using (var process = Process.GetProcessById(pid))
                return string.Equals(process.ProcessName, "AoE2DE_s", StringComparison.OrdinalIgnoreCase);
        }
        catch (ArgumentException) { return false; }
        catch (InvalidOperationException) { return false; }
        catch (System.ComponentModel.Win32Exception) { return false; }
    }

    public static FileStream OpenShared(string file)
    {
        return File.Open(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
    }

    static string Latest(string root)
    {
        if (!Directory.Exists(root)) return null;
        return Directory.GetDirectories(root).Select(dir => new DirectoryInfo(Path.Combine(dir, "savegame")))
            .Where(dir => dir.Exists)
            .SelectMany(dir => dir.GetFiles("MP Replay *.aoe2record"))
            .OrderByDescending(file => file.CreationTimeUtc)
            .Select(file => file.FullName).FirstOrDefault();
    }

    const string Game = "@game age-of-empires-ii-definitive-edition\n";
    const string Declarations = "@var active 0 1\n@var pace 0 100\n@event order\n@event build\n@event gather\n" +
        "@event villager\n@event train\n@event market\n@event research\n@event advance\n@event attack\n@event unit_death\n";

    static void Send(UdpClient udp, string message, bool heartbeat)
    {
        var bytes = Encoding.ASCII.GetBytes(Game + (heartbeat ? Declarations : "") + message);
        udp.Send(bytes, bytes.Length, new IPEndPoint(IPAddress.Loopback, 42425));
    }

    public static void Main(string[] args)
    {
        bool first;
        using (var instance = new Mutex(true, @"Local\FegAoE2DE", out first))
        using (var udp = new UdpClient())
        {
            if (!first) return;
            // The app owns the write end. A crash also closes the pipe.
            if (args.Length == 1 && args[0] == "--managed")
                new Thread(() => { Console.ReadLine(); stop = true; }) { IsBackground = true }.Start();
            Console.CancelKeyPress += (s, e) => { e.Cancel = true; stop = true; };
            var root = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Games", "Age of Empires 2 DE");
            Console.WriteLine("Waiting for recorded multiplayer. Ctrl+C to stop.");
            var timer = Stopwatch.StartNew();
            var hud = new Hud();
            string path = null;
            Match match = null;
            long scan = 0, heartbeat = 0;
            bool playing = false;
            try
            {
                while (!stop)
                {
                    long now = timer.ElapsedMilliseconds;
                    string message = "active=0\npace=0";
                    try
                    {
                        if (now >= scan)
                        {
                            scan = now + 2000;
                            string latest = Latest(root);
                            if (latest != path)
                            {
                                path = latest;
                                match = null;
                                if (path != null) match = new Match(path);
                            }
                        }
                        if (match != null && !match.Ended)
                        {
                            var window = GetForegroundWindow();
                            message = match.Poll(now, InGame(window), () => hud.Read(window));
                            if (window != GetForegroundWindow()) message = match.Poll(now, false);
                        }
                    }
                    catch (InvalidDataException ex) { Console.WriteLine(ex.Message); match = null; }
                    catch (IOException) { match = null; path = null; }
                    catch (UnauthorizedAccessException) { match = null; path = null; }
                    bool running = message.StartsWith("active=1", StringComparison.Ordinal);
                    if (running != playing) Console.WriteLine(running ? "Playing" : "Idle");
                    if (running || playing || now >= heartbeat) Send(udp, message, now >= heartbeat);
                    if (now >= heartbeat) heartbeat = now + 2000;
                    playing = running;
                    Thread.Sleep(125);
                }
            }
            finally { Send(udp, "active=0\npace=0", false); }
        }
    }
}
