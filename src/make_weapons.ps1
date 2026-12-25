param(
    [string]$Root = "",
    [switch]$NoPreview
)

$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing

if (-not $Root) { $Root = Split-Path -Parent $PSScriptRoot }
$assets = Join-Path $Root "assets"
$build = Join-Path $Root "build"
if (-not (Test-Path -LiteralPath $build)) { New-Item -ItemType Directory -Path $build | Out-Null }

# Every weapon lands on the same canvas so the app can scale them uniformly into slot cells.
$canvasW = 256
$canvasH = 192
# Target widths of the visible weapon (tip to pommel/butt) on the canvas. Widths are tuned for
# balanced visual weight rather than filling the canvas: the 2.1:1 axe would otherwise dwarf the 9.3:1 spear.
# AlphaGamma < 1 lifts mid-alpha edge pixels so thin shafts stay readable at small slot sizes.
$weapons = @(
    @{ Name = "sword"; File = "sword_nobg.png";     Width = 212; Recolor = $false; AlphaGamma = 0.85 },
    @{ Name = "spear"; File = "spear_nobg.png";     Width = 228; Recolor = $false; AlphaGamma = 0.70 },
    @{ Name = "axe";   File = "frost_axe_nobg.png"; Width = 166; Recolor = $true;  AlphaGamma = 1.00 }
)

Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @"
using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;

public static class WrcWeapons {
    public static Bitmap Load(string path) {
        using (var raw = new Bitmap(path)) {
            var src = new Bitmap(raw.Width, raw.Height, PixelFormat.Format32bppArgb);
            using (var g = Graphics.FromImage(src)) {
                g.CompositingMode = CompositingMode.SourceCopy;
                g.DrawImage(raw, 0, 0, raw.Width, raw.Height);
            }
            return src;
        }
    }

    static byte[] Lock(Bitmap b, out BitmapData data, ImageLockMode mode) {
        data = b.LockBits(new Rectangle(0, 0, b.Width, b.Height), mode, PixelFormat.Format32bppArgb);
        var bytes = new byte[Math.Abs(data.Stride) * b.Height];
        Marshal.Copy(data.Scan0, bytes, 0, bytes.Length);
        return bytes;
    }

    static void Unlock(Bitmap b, BitmapData data, byte[] bytes, bool write) {
        if (write) Marshal.Copy(bytes, 0, data.Scan0, bytes.Length);
        b.UnlockBits(data);
    }

    public static Rectangle Bounds(Bitmap b, int threshold) {
        BitmapData data;
        var bytes = Lock(b, out data, ImageLockMode.ReadOnly);
        int stride = Math.Abs(data.Stride);
        int minX = b.Width, minY = b.Height, maxX = -1, maxY = -1;
        for (int y = 0; y < b.Height; y++) {
            int row = y * stride;
            for (int x = 0; x < b.Width; x++) {
                if (bytes[row + x * 4 + 3] > threshold) {
                    if (x < minX) minX = x;
                    if (y < minY) minY = y;
                    if (x > maxX) maxX = x;
                    if (y > maxY) maxY = y;
                }
            }
        }
        Unlock(b, data, bytes, false);
        if (maxX < minX) return Rectangle.Empty;
        return new Rectangle(minX, minY, maxX - minX + 1, maxY - minY + 1);
    }

    static double SmoothStep(double e0, double e1, double x) {
        double t = (x - e0) / (e1 - e0);
        if (t < 0) t = 0;
        if (t > 1) t = 1;
        return t * t * (3 - 2 * t);
    }

    static double Lerp(double a, double b, double t) { return a + (b - a) * t; }

    static void RgbToHsl(double r, double g, double b, out double h, out double s, out double l) {
        double max = Math.Max(r, Math.Max(g, b));
        double min = Math.Min(r, Math.Min(g, b));
        l = (max + min) / 2;
        double d = max - min;
        if (d < 1e-9) { h = 0; s = 0; return; }
        s = l > 0.5 ? d / (2 - max - min) : d / (max + min);
        if (max == r) h = (g - b) / d + (g < b ? 6 : 0);
        else if (max == g) h = (b - r) / d + 2;
        else h = (r - g) / d + 4;
        h *= 60;
    }

    static double HueToRgb(double p, double q, double t) {
        if (t < 0) t += 1;
        if (t > 1) t -= 1;
        if (t < 1.0 / 6) return p + (q - p) * 6 * t;
        if (t < 0.5) return q;
        if (t < 2.0 / 3) return p + (q - p) * (2.0 / 3 - t) * 6;
        return p;
    }

    static void HslToRgb(double h, double s, double l, out double r, out double g, out double b) {
        if (s <= 0) { r = g = b = l; return; }
        double q = l < 0.5 ? l * (1 + s) : l + s - l * s;
        double p = 2 * l - q;
        double hn = h / 360.0;
        r = HueToRgb(p, q, hn + 1.0 / 3);
        g = HueToRgb(p, q, hn);
        b = HueToRgb(p, q, hn - 1.0 / 3);
    }

    // Lightness curve for the ice body: darkens pale ice into a saturated amber, while the
    // brightest specular streaks stay near-white gold.
    static double IceLightness(double l) {
        double[] xs = { 0.00, 0.40, 0.60, 0.75, 0.90, 1.00 };
        double[] ys = { 0.00, 0.30, 0.46, 0.57, 0.72, 0.93 };
        for (int i = 1; i < xs.Length; i++) {
            if (l <= xs[i]) return Lerp(ys[i - 1], ys[i], (l - xs[i - 1]) / (xs[i] - xs[i - 1]));
        }
        return ys[ys.Length - 1];
    }

    public static void RecolorFire(Bitmap b) {
        BitmapData data;
        var bytes = Lock(b, out data, ImageLockMode.ReadWrite);
        int stride = Math.Abs(data.Stride);
        for (int y = 0; y < b.Height; y++) {
            int row = y * stride;
            for (int x = 0; x < b.Width; x++) {
                int i = row + x * 4;
                if (bytes[i + 3] == 0) continue;
                double h, s, l;
                RgbToHsl(bytes[i + 2] / 255.0, bytes[i + 1] / 255.0, bytes[i] / 255.0, out h, out s, out l);

                double hi = 22 + 18 * SmoothStep(0.55, 1.0, l);
                double si = 0.88 - 0.25 * SmoothStep(0.88, 1.0, l);
                double li = IceLightness(l);

                double hg = 26;
                double sg = Math.Min(0.45, 0.22 + s * 0.4);
                double lg = l * 0.72;

                double w = SmoothStep(0.40, 0.58, l);
                double nh = Lerp(hg, hi, w);
                double ns = Lerp(sg, si, w);
                double nl = Lerp(lg, li, w);

                double r, g, bl;
                HslToRgb(nh, ns, nl, out r, out g, out bl);
                bytes[i + 2] = (byte)Math.Max(0, Math.Min(255, Math.Round(r * 255)));
                bytes[i + 1] = (byte)Math.Max(0, Math.Min(255, Math.Round(g * 255)));
                bytes[i] = (byte)Math.Max(0, Math.Min(255, Math.Round(bl * 255)));
            }
        }
        Unlock(b, data, bytes, true);
    }

    public static Bitmap Crop(Bitmap src, Rectangle r) {
        var dst = new Bitmap(r.Width, r.Height, PixelFormat.Format32bppArgb);
        using (var g = Graphics.FromImage(dst)) {
            g.Clear(Color.Transparent);
            g.CompositingMode = CompositingMode.SourceCopy;
            g.InterpolationMode = InterpolationMode.NearestNeighbor;
            g.DrawImage(src, new Rectangle(0, 0, r.Width, r.Height), r, GraphicsUnit.Pixel);
        }
        return dst;
    }

    static Bitmap Resample(Bitmap src, int w, int h) {
        var dst = new Bitmap(w, h, PixelFormat.Format32bppArgb);
        using (var g = Graphics.FromImage(dst))
        using (var attr = new ImageAttributes()) {
            attr.SetWrapMode(WrapMode.TileFlipXY);
            g.Clear(Color.Transparent);
            g.InterpolationMode = InterpolationMode.HighQualityBicubic;
            g.PixelOffsetMode = PixelOffsetMode.HighQuality;
            g.CompositingQuality = CompositingQuality.HighQuality;
            g.CompositingMode = CompositingMode.SourceCopy;
            g.DrawImage(src, new Rectangle(0, 0, w, h), 0, 0, src.Width, src.Height, GraphicsUnit.Pixel, attr);
        }
        return dst;
    }

    // Halve repeatedly with HighQualityBicubic, then do one final resample, so thin details stay crisp.
    public static Bitmap Scale(Bitmap src, int w, int h) {
        Bitmap current = src;
        bool owned = false;
        while (current.Width > w * 2 && current.Height > h * 2) {
            int nw = Math.Max(w, current.Width / 2);
            int nh = Math.Max(h, current.Height / 2);
            var step = Resample(current, nw, nh);
            if (owned) current.Dispose();
            current = step;
            owned = true;
        }
        var final = Resample(current, w, h);
        if (owned) current.Dispose();
        return final;
    }

    public static Bitmap Center(Bitmap weapon, int cw, int ch) {
        var canvas = new Bitmap(cw, ch, PixelFormat.Format32bppArgb);
        using (var g = Graphics.FromImage(canvas)) {
            g.Clear(Color.Transparent);
            g.CompositingMode = CompositingMode.SourceCopy;
            g.InterpolationMode = InterpolationMode.NearestNeighbor;
            g.DrawImage(weapon, new Rectangle((cw - weapon.Width) / 2, (ch - weapon.Height) / 2,
                weapon.Width, weapon.Height), 0, 0, weapon.Width, weapon.Height, GraphicsUnit.Pixel);
        }
        return canvas;
    }

    public static void BoostAlpha(Bitmap b, double gamma) {
        if (gamma >= 0.999) return;
        BitmapData data;
        var bytes = Lock(b, out data, ImageLockMode.ReadWrite);
        for (int i = 3; i < bytes.Length; i += 4) {
            int a = bytes[i];
            if (a == 0 || a == 255) continue;
            bytes[i] = (byte)Math.Min(255, Math.Round(255 * Math.Pow(a / 255.0, gamma)));
        }
        Unlock(b, data, bytes, true);
    }

    // Matches blend_color() in app.c.
    static Color Blend(Color a, Color b, int t) {
        int u = 255 - t;
        return Color.FromArgb((a.R * u + b.R * t) / 255, (a.G * u + b.G * t) / 255, (a.B * u + b.B * t) / 255);
    }

    static GraphicsPath RoundRect(Rectangle r, int radius) {
        var p = new GraphicsPath();
        int d = radius * 2;
        p.AddArc(r.Left, r.Top, d, d, 180, 90);
        p.AddArc(r.Right - d, r.Top, d, d, 270, 90);
        p.AddArc(r.Right - d, r.Bottom - d, d, d, 0, 90);
        p.AddArc(r.Left, r.Bottom - d, d, d, 90, 90);
        p.CloseFigure();
        return p;
    }

    // Renders the three slots at native pixel size for one DPI scale.
    static Bitmap SlotRow(Bitmap[] icons, double scale) {
        Color bg = Color.FromArgb(18, 20, 26);
        Color panel2 = Color.FromArgb(37, 43, 61);
        Color border = Color.FromArgb(58, 66, 88);
        Color[] accents = { Color.FromArgb(79, 140, 255), Color.FromArgb(62, 207, 142), Color.FromArgb(255, 122, 69) };
        int sw = (int)Math.Round(65 * scale), sh = (int)Math.Round(50 * scale);
        int gap = (int)Math.Round(6 * scale);
        int inset = (int)Math.Round(4 * scale);
        int radius = Math.Max(1, (int)Math.Round(3 * scale));
        var row = new Bitmap(sw * 3 + gap * 4, sh + gap * 2, PixelFormat.Format32bppArgb);
        using (var g = Graphics.FromImage(row)) {
            g.Clear(bg);
            for (int i = 0; i < 3; i++) {
                var cell = new Rectangle(gap + i * (sw + gap), gap, sw - 1, sh - 1);
                using (var path = RoundRect(cell, radius))
                using (var brush = new SolidBrush(Blend(panel2, accents[i], 72)))
                using (var pen = new Pen(Blend(border, accents[i], 180), 1)) {
                    g.SmoothingMode = SmoothingMode.AntiAlias;
                    g.FillPath(brush, path);
                    g.DrawPath(pen, path);
                }
                int iw = sw - inset * 2, ih = sh - inset * 2;
                double fit = Math.Min((double)iw / icons[i].Width, (double)ih / icons[i].Height);
                int dw = (int)Math.Round(icons[i].Width * fit), dh = (int)Math.Round(icons[i].Height * fit);
                using (var small = Scale(icons[i], dw, dh)) {
                    g.CompositingMode = CompositingMode.SourceOver;
                    g.DrawImage(small, cell.Left + (sw - dw) / 2, cell.Top + (sh - dh) / 2, dw, dh);
                }
            }
        }
        return row;
    }

    static Bitmap Magnify(Bitmap src, int factor) {
        var big = new Bitmap(src.Width * factor, src.Height * factor, PixelFormat.Format32bppArgb);
        using (var g = Graphics.FromImage(big)) {
            g.InterpolationMode = InterpolationMode.NearestNeighbor;
            g.PixelOffsetMode = PixelOffsetMode.Half;
            g.DrawImage(src, new Rectangle(0, 0, big.Width, big.Height));
        }
        return big;
    }

    public static Bitmap Preview(Bitmap[] icons) {
        using (var row100 = SlotRow(icons, 1.0))
        using (var row150 = SlotRow(icons, 1.5))
        using (var big100 = Magnify(row100, 4))
        using (var big150 = Magnify(row150, 3)) {
            int pad = 12, label = 18;
            int w = pad * 2 + Math.Max(Math.Max(big100.Width, big150.Width), row100.Width + pad + row150.Width);
            int h = pad + label + row150.Height + pad + label + big100.Height + pad + label + big150.Height + pad;
            var img = new Bitmap(w, h, PixelFormat.Format32bppArgb);
            using (var g = Graphics.FromImage(img))
            using (var font = new Font("Segoe UI", 9f, FontStyle.Bold, GraphicsUnit.Point))
            using (var text = new SolidBrush(Color.FromArgb(154, 163, 184))) {
                g.Clear(Color.FromArgb(18, 20, 26));
                g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.ClearTypeGridFit;
                int y = pad;
                g.DrawString("100% (65x50)", font, text, pad, y);
                g.DrawString("150% (98x75)", font, text, pad * 2 + row100.Width, y);
                y += label;
                g.DrawImageUnscaled(row100, pad, y);
                g.DrawImageUnscaled(row150, pad * 2 + row100.Width, y);
                y += row150.Height + pad;
                g.DrawString("100% magnified x4", font, text, pad, y);
                y += label;
                g.DrawImageUnscaled(big100, pad, y);
                y += big100.Height + pad;
                g.DrawString("150% magnified x3", font, text, pad, y);
                y += label;
                g.DrawImageUnscaled(big150, pad, y);
            }
            return img;
        }
    }
}
"@

$canvases = @()
try {
    foreach ($w in $weapons) {
        $srcPath = Join-Path $assets $w.File
        if (-not (Test-Path -LiteralPath $srcPath)) { throw "Missing weapon image: $srcPath" }
        $src = [WrcWeapons]::Load($srcPath)
        try {
            if ($w.Recolor) { [WrcWeapons]::RecolorFire($src) }
            $box = [WrcWeapons]::Bounds($src, 16)
            if ($box.IsEmpty) { throw "Weapon image has no visible pixels: $srcPath" }

            # Keep a small transparent margin around the alpha>16 box so faint anti-aliased edges survive.
            $pad = 4
            $left = [Math]::Max(0, $box.X - $pad)
            $top = [Math]::Max(0, $box.Y - $pad)
            $right = [Math]::Min($src.Width, $box.Right + $pad)
            $bottom = [Math]::Min($src.Height, $box.Bottom + $pad)
            $crop = New-Object System.Drawing.Rectangle($left, $top, ($right - $left), ($bottom - $top))
            $scale = $w.Width / $box.Width
            $outW = [int][Math]::Round($crop.Width * $scale)
            $outH = [int][Math]::Round($crop.Height * $scale)
            $visW = [int][Math]::Round($box.Width * $scale)
            $visH = [int][Math]::Round($box.Height * $scale)
            if ($visW -gt ($canvasW - 24) -or $visH -gt ($canvasH - 32)) {
                throw "$($w.Name) ${visW}x${visH} exceeds the ${canvasW}x${canvasH} safe area"
            }

            $cropped = [WrcWeapons]::Crop($src, $crop)
            try {
                $scaled = [WrcWeapons]::Scale($cropped, $outW, $outH)
            } finally { $cropped.Dispose() }
            try {
                $canvas = [WrcWeapons]::Center($scaled, $canvasW, $canvasH)
            } finally { $scaled.Dispose() }
            [WrcWeapons]::BoostAlpha($canvas, $w.AlphaGamma)

            $dest = Join-Path $build ("weapon_" + $w.Name + ".png")
            $canvas.Save($dest, [System.Drawing.Imaging.ImageFormat]::Png)
            $canvases += $canvas
            $final = [WrcWeapons]::Bounds($canvas, 16)
            if ($final.X -lt 12 -or $final.Right -gt ($canvasW - 12) -or $final.Y -lt 16 -or $final.Bottom -gt ($canvasH - 16)) {
                throw "$($w.Name) visible pixels $final break the 12px/16px canvas margins"
            }
            Write-Output ("{0}: src={1}x{2} visible={3}x{4} -> {5}x{6} at ({7},{8}) bytes={9}" -f `
                $w.Name, $box.Width, $box.Height, $visW, $visH, $final.Width, $final.Height, $final.X, $final.Y,
                (Get-Item -LiteralPath $dest).Length)
        } finally {
            $src.Dispose()
        }
    }

    if (-not $NoPreview) {
        $preview = [WrcWeapons]::Preview([System.Drawing.Bitmap[]]$canvases)
        try {
            $previewPath = Join-Path $build "weapon_slots_preview.png"
            $preview.Save($previewPath, [System.Drawing.Imaging.ImageFormat]::Png)
            Write-Output ("preview=" + $previewPath)
        } finally {
            $preview.Dispose()
        }
    }
} finally {
    foreach ($c in $canvases) { $c.Dispose() }
}
