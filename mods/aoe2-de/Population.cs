using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.WindowsRuntime;
using System.Text.RegularExpressions;
using Windows.Graphics.Imaging;
using Windows.Media.Ocr;

sealed class Population
{
    public readonly int Used, Cap;

    public Population(int used, int cap) { Used = used; Cap = cap; }
}

sealed class PopulationLoss
{
    Population previous, stable;
    long last;

    public void Reset() { previous = stable = null; }

    public bool Update(Population sample, long now)
    {
        if (sample == null || now - last > 1000 || previous == null || sample.Cap != previous.Cap)
            Reset();
        last = now;
        bool repeated = previous != null && previous.Used == sample.Used;
        previous = sample;
        if (!repeated) return false;
        bool death = stable != null && stable.Used - sample.Used == 1;
        stable = sample;
        return death;
    }
}

// Read the resource bar only while the Steam game is in front. No frames leave memory.
sealed class Hud
{
    [DllImport("user32.dll")] static extern bool GetClientRect(IntPtr window, out Rectangle bounds);
    [DllImport("user32.dll")] static extern bool ClientToScreen(IntPtr window, ref Point origin);
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();

    static readonly Regex Fraction = new Regex(@"^([0-9]{1,3})/([1-9][0-9]{0,2})$");
    OcrEngine engine;
    bool unavailable;
    bool alternateScale;

    public Population Read(IntPtr window)
    {
        if (unavailable || window == IntPtr.Zero || GetForegroundWindow() != window) return null;
        Rectangle bounds;
        var origin = new Point();
        if (!GetClientRect(window, out bounds) || !ClientToScreen(window, ref origin) ||
            bounds.Height < 480 || bounds.Width < 640) return null;
        try
        {
            int width = Math.Min(bounds.Width, bounds.Height);
            using (var strip = new Bitmap(width, bounds.Height / 12))
            {
                using (var g = Graphics.FromImage(strip))
                    g.CopyFromScreen(origin, Point.Empty, strip.Size);
                var reading = Recognize(strip, (alternateScale ? 2700.0 : 2160.0) / bounds.Height);
                if (reading == null) alternateScale = !alternateScale;
                return GetForegroundWindow() == window ? reading : null;
            }
        }
        catch (System.ComponentModel.Win32Exception) { return null; }
        catch (Exception ex)
        {
            unavailable = true;
            Console.Error.WriteLine("Population unavailable. " + ex.Message);
            return null;
        }
    }

    public Population Recognize(Bitmap strip, double scale)
    {
        if (engine == null) engine = OcrEngine.TryCreateFromUserProfileLanguages();
        if (engine == null) throw new InvalidOperationException("Windows OCR unavailable");
        int w = (int)Math.Round(strip.Width * scale), h = (int)Math.Round(strip.Height * scale);
        using (var scaled = new Bitmap(w, h))
        {
            using (var g = Graphics.FromImage(scaled)) g.DrawImage(strip, 0, 0, w, h);
            var pixels = new byte[w * h * 4];
            var bits = scaled.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
            try { Marshal.Copy(bits.Scan0, pixels, 0, pixels.Length); }
            finally { scaled.UnlockBits(bits); }
            // The game uses white, yellow and red for the same population label.
            for (int i = 0; i < pixels.Length; i += 4)
            {
                byte intensity = (byte)(255 - pixels[i + 2]);
                pixels[i] = pixels[i + 1] = pixels[i + 2] = intensity;
                pixels[i + 3] = 255;
            }
            using (var image = SoftwareBitmap.CreateCopyFromBuffer(pixels.AsBuffer(), BitmapPixelFormat.Bgra8, w, h))
            {
                Population found = null;
                foreach (var line in engine.RecognizeAsync(image).AsTask().Result.Lines)
                foreach (var word in line.Words)
                {
                    var fraction = Fraction.Match(word.Text);
                    if (!fraction.Success) continue;
                    // Default resource panel anchors the label at (910,60) in HUD units.
                    var rect = word.BoundingRect;
                    double ratio = rect.X / (rect.Y + rect.Height / 2);
                    if (ratio < 13 || ratio > 19 || rect.Height < 12) continue;
                    int used = int.Parse(fraction.Groups[1].Value);
                    int cap = int.Parse(fraction.Groups[2].Value);
                    if (found != null || used > cap || cap > 500) return null;
                    found = new Population(used, cap);
                }
                return found;
            }
        }
    }
}
