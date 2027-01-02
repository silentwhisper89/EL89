// SPDX-License-Identifier: MIT
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;
using System.IO.Compression;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;
using System.Windows.Forms;
using System.Xml;

namespace El89ThemeTool
{
    internal struct Rgba
    {
        public int R, G, B, A;
        public Rgba(int r, int g, int b, int a) { R = r; G = g; B = b; A = a; }
    }

    internal sealed class ThemeMeta
    {
        public Dictionary<string, string> Roles = new Dictionary<string, string>();
        public string Title = "";
        public string Version = "";
        public string Author = "";
    }

    internal sealed class PackEntry
    {
        public string Key;
        public int W, H, Format;
        public byte[] Data;
    }

    internal sealed class PlatformProfile
    {
        public string Key, Label, PackPrefix, SchemeSuffix;
        public int W, H;
        public Dictionary<string, int[]> Samples;
    }

    internal static class Platforms
    {
        private static int[] S(int w, int h) { return new[] { w, h }; }

        public static readonly PlatformProfile[] All = new[]
        {
            new PlatformProfile
            {
                Key = "el89", Label = "EL89 240x320", PackPrefix = "el89.theme.", SchemeSuffix = "",
                W = 240, H = 320,
                Samples = new Dictionary<string, int[]>
                {
                    { "wallpaper", S(240, 320) }, { "body", S(240, 320) }, { "header", S(240, 28) },
                    { "statusbar", S(240, 20) }, { "softbar", S(240, 26) },
                    { "selection1", S(240, 35) }, { "selection2", S(240, 49) },
                    { "selection3", S(240, 56) }
                }
            },
            new PlatformProfile
            {
                Key = "sgold132", Label = "SGOLD 132x176", PackPrefix = "el89.sg132.", SchemeSuffix = ".sg132",
                W = 132, H = 176,
                Samples = new Dictionary<string, int[]>
                {
                    { "wallpaper", S(132, 176) }, { "body", S(132, 176) }, { "header", S(132, 18) },
                    { "statusbar", S(132, 14) }, { "softbar", S(132, 16) },
                    { "selection1", S(132, 21) }, { "selection2", S(132, 32) },
                    { "selection3", S(132, 40) }
                }
            },
            new PlatformProfile
            {
                Key = "sgold130", Label = "SGOLD 130x130", PackPrefix = "el89.sg130.", SchemeSuffix = ".sg130",
                W = 130, H = 130,
                Samples = new Dictionary<string, int[]>
                {
                    { "wallpaper", S(130, 130) }, { "body", S(130, 130) }, { "header", S(130, 18) },
                    { "statusbar", S(130, 14) }, { "softbar", S(130, 16) },
                    { "selection1", S(130, 21) }, { "selection2", S(130, 32) },
                    { "selection3", S(130, 40) }
                }
            }
        };

        public static PlatformProfile Get(string key)
        {
            foreach (PlatformProfile p in All)
                if (String.Equals(p.Key, key, StringComparison.OrdinalIgnoreCase))
                    return p;
            return All[0];
        }
    }

    internal static class ThemeConverter
    {

        private static string[] RoleAliases(string key)
        {
            switch (key)
            {
                case "header":
                    return new[] { "background_picture_headline_default", "background_picture_headline_fullscreen" };
                case "statusbar":
                    return new[] { "statusbar_standard", "statusbar_fullscreen" };
                case "softbar":
                    return new[] { "background_picture_bottom_default", "background_picture_bottom_fullscreen" };
                case "body":
                    return new[] { "background_picture_body_default", "background_picture_body_tab" };
                case "selection1":
                    return new[] { "background_picture_selection_list" };
                case "selection2":
                    return new[] { "background_picture_selection_2lines" };
                case "selection3":
                    return new[] { "background_picture_selection_3lines" };
                case "wallpaper":
                    return new[] { "idle_wallpaper", "" };
                default:
                    return new[] { key };
            }
        }

        private static int Clamp(double v)
        {
            if (v < 0) return 0;
            if (v > 255) return 255;
            return (int)Math.Round(v);
        }

        private static int Clamp(int v)
        {
            if (v < 0) return 0;
            if (v > 255) return 255;
            return v;
        }

        private static Rgba Lerp(Rgba a, Rgba b, double t)
        {
            return new Rgba(Clamp(a.R + (b.R - a.R) * t), Clamp(a.G + (b.G - a.G) * t),
                Clamp(a.B + (b.B - a.B) * t), Clamp(a.A + (b.A - a.A) * t));
        }

        private static double Lin(int x)
        {
            double v = x / 255.0;
            return v <= 0.04045 ? v / 12.92 : Math.Pow((v + 0.055) / 1.055, 2.4);
        }

        private static double Luminance(Rgba c)
        {
            return 0.2126 * Lin(c.R) + 0.7152 * Lin(c.G) + 0.0722 * Lin(c.B);
        }

        private static double Contrast(Rgba a, Rgba b)
        {
            double la = Luminance(a);
            double lb = Luminance(b);
            return (Math.Max(la, lb) + 0.05) / (Math.Min(la, lb) + 0.05);
        }

        private static Rgba ChooseText(Rgba src, Rgba[] backgrounds, double threshold)
        {
            double worst = double.MaxValue;
            foreach (Rgba bg in backgrounds)
                worst = Math.Min(worst, Contrast(src, bg));
            if (worst >= threshold)
                return new Rgba(src.R, src.G, src.B, 255);
            Rgba black = new Rgba(0, 0, 0, 255);
            Rgba white = new Rgba(255, 255, 255, 255);
            double cb = double.MaxValue, cw = double.MaxValue;
            foreach (Rgba bg in backgrounds)
            {
                cb = Math.Min(cb, Contrast(black, bg));
                cw = Math.Min(cw, Contrast(white, bg));
            }
            return cb >= cw ? black : white;
        }

        private static string ColorHex(Rgba c)
        {
            if (c.A < 255)
                return String.Format("#{0:X2}{1:X2}{2:X2}{3:X2}", c.R, c.G, c.B, c.A);
            return String.Format("#{0:X2}{1:X2}{2:X2}", c.R, c.G, c.B);
        }

        private static string JsonEscape(string s)
        {
            if (s == null) return "";
            StringBuilder sb = new StringBuilder();
            foreach (char ch in s)
            {
                switch (ch)
                {
                    case '"': sb.Append("\\\""); break;
                    case '\\': sb.Append("\\\\"); break;
                    case '\b': sb.Append("\\b"); break;
                    case '\f': sb.Append("\\f"); break;
                    case '\n': sb.Append("\\n"); break;
                    case '\r': sb.Append("\\r"); break;
                    case '\t': sb.Append("\\t"); break;
                    default:
                        if (ch < 32)
                            sb.AppendFormat("\\u{0:X4}", (int)ch);
                        else
                            sb.Append(ch);
                        break;
                }
            }
            return sb.ToString();
        }

        private static string TruncateUtf8(string s, int limit)
        {
            if (s == null) return "";
            int used = 0;
            StringBuilder sb = new StringBuilder();
            for (int i = 0; i < s.Length; i++)
            {
                int cp = s[i];
                int chars = 1;
                if (char.IsHighSurrogate(s[i]) && i + 1 < s.Length && char.IsLowSurrogate(s[i + 1]))
                {
                    cp = char.ConvertToUtf32(s[i], s[i + 1]);
                    chars = 2;
                }
                int n = cp < 0x80 ? 1 : cp < 0x800 ? 2 : cp < 0x10000 ? 3 : 4;
                if (used + n > limit) break;
                sb.Append(char.ConvertFromUtf32(cp));
                used += n;
                i += chars - 1;
            }
            return sb.ToString();
        }

        private static string Slugify(string text, string fallback)
        {
            string normalized;
            try { normalized = (text ?? "").Normalize(NormalizationForm.FormKD); }
            catch { normalized = text ?? ""; }
            StringBuilder ascii = new StringBuilder();
            foreach (char ch in normalized)
                if (ch < 128) ascii.Append(ch);
            string s = Regex.Replace(ascii.ToString(), "[^A-Za-z0-9]+", "_").Trim('_').ToLowerInvariant();
            if (s.Length == 0)
                s = Regex.Replace(fallback ?? "", "[^A-Za-z0-9]+", "_").Trim('_').ToLowerInvariant();
            if (s.Length == 0) s = "theme";
            if (s.Length > 18) s = s.Substring(0, 18);
            s = s.Trim('_');
            return s.Length == 0 ? "theme" : s;
        }

        private static string Stem(string path)
        {
            return Path.GetFileNameWithoutExtension(path ?? "");
        }

        private static ZipArchiveEntry FindEntry(ZipArchive zip, string src)
        {
            if (src == null) return null;
            string want = src.Replace('\\', '/').TrimStart('/').ToLowerInvariant();
            if (want.Length == 0) return null;
            int slash = want.LastIndexOf('/');
            string baseName = slash >= 0 ? want.Substring(slash + 1) : want;
            foreach (ZipArchiveEntry e in zip.Entries)
            {
                string en = e.FullName.Replace('\\', '/').TrimStart('/').ToLowerInvariant();
                if (en == want || en == baseName)
                    return e;
            }
            return null;
        }

        private static ZipArchiveEntry FindConfig(ZipArchive zip)
        {
            foreach (ZipArchiveEntry e in zip.Entries)
            {
                string en = e.FullName.Replace('\\', '/').ToLowerInvariant();
                if (en == "config.spc" || en.EndsWith("/config.spc"))
                    return e;
            }
            return null;
        }

        private static ZipArchiveEntry FindColors(ZipArchive zip)
        {
            foreach (ZipArchiveEntry e in zip.Entries)
            {
                string en = e.FullName.Replace('\\', '/').ToLowerInvariant();
                if (en == "skinscheme.col" || en.EndsWith("/skinscheme.col"))
                    return e;
            }
            return null;
        }

        private static byte[] ReadEntryBytes(ZipArchiveEntry e)
        {
            using (Stream s = e.Open())
            using (MemoryStream ms = new MemoryStream())
            {
                s.CopyTo(ms);
                return ms.ToArray();
            }
        }

        private static string ReadEntryText(ZipArchiveEntry e)
        {
            byte[] bytes = ReadEntryBytes(e);
            string text = Encoding.UTF8.GetString(bytes);
            return text.Length > 0 && text[0] == '\uFEFF' ? text.Substring(1) : text;
        }

        private static string GetAttr(XmlNode node, string name)
        {
            if (node == null || node.Attributes == null) return "";
            XmlAttribute a = node.Attributes[name];
            return a == null ? "" : a.Value;
        }

        private static ThemeMeta ParseMeta(ZipArchive zip, string path)
        {
            ThemeMeta meta = new ThemeMeta();
            ZipArchiveEntry config = FindConfig(zip);
            if (config == null) throw new Exception("config.spc missing");
            string xml = ReadEntryText(config);
            try
            {
                XmlDocument doc = new XmlDocument();
                doc.XmlResolver = null;
                doc.LoadXml(xml);
                foreach (XmlNode node in doc.GetElementsByTagName("res"))
                {
                    string name = GetAttr(node, "name");
                    if (name.Length > 0) meta.Roles[name] = GetAttr(node, "src");
                }
                foreach (XmlNode node in doc.GetElementsByTagName("txt"))
                {
                    string name = GetAttr(node, "name").Trim();
                    if (name.EndsWith(":")) name = name.Substring(0, name.Length - 1).Trim();
                    name = name.ToLowerInvariant();
                    string content = GetAttr(node, "content");
                    if (name == "title") meta.Title = content;
                    else if (name == "version") meta.Version = content;
                    else if (name == "author") meta.Author = content;
                }
            }
            catch (XmlException) { }
            if (String.IsNullOrEmpty(meta.Title)) meta.Title = Stem(path);
            return meta;
        }

        private static List<Rgba> ReadColors(ZipArchive zip)
        {
            ZipArchiveEntry col = FindColors(zip);
            if (col == null) throw new Exception("SkinScheme.col missing");
            string text = ReadEntryText(col);
            List<Rgba> colors = new List<Rgba>();
            using (StringReader sr = new StringReader(text))
            {
                string line;
                while ((line = sr.ReadLine()) != null)
                {
                    string[] parts = line.Split(new char[] { ' ', '\t', '\r' }, StringSplitOptions.RemoveEmptyEntries);
                    if (parts.Length != 4) continue;
                    int r, g, b, a;
                    if (!int.TryParse(parts[0], out r) || !int.TryParse(parts[1], out g) ||
                        !int.TryParse(parts[2], out b) || !int.TryParse(parts[3], out a))
                        continue;
                    colors.Add(new Rgba(Clamp(r), Clamp(g), Clamp(b), Clamp((int)Math.Round(a * 255.0 / 100.0))));
                }
            }
            if (colors.Count < 60)
                throw new Exception("SkinScheme.col: expected 60 colours, found " + colors.Count);
            return colors.GetRange(0, 60);
        }

        private static Bitmap LoadImage(ZipArchive zip, ThemeMeta meta, string key)
        {
            foreach (string role in RoleAliases(key))
            {
                string src;
                if (role.Length == 0 || !meta.Roles.TryGetValue(role, out src) || String.IsNullOrEmpty(src))
                    continue;
                ZipArchiveEntry e = FindEntry(zip, src);
                if (e == null) continue;
                try
                {
                    byte[] bytes = ReadEntryBytes(e);
                    using (MemoryStream ms = new MemoryStream(bytes))
                    using (Image img = Image.FromStream(ms))
                    {
                        return new Bitmap(img);
                    }
                }
                catch { }
            }
            return null;
        }

        private static Bitmap Fit(Image src, int tw, int th)
        {
            if (src == null) return null;
            Bitmap bmp = new Bitmap(tw, th, PixelFormat.Format32bppArgb);
            using (Graphics g = Graphics.FromImage(bmp))
            {
                g.Clear(Color.Transparent);
                g.CompositingMode = CompositingMode.SourceOver;
                g.CompositingQuality = CompositingQuality.HighQuality;
                g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                g.SmoothingMode = SmoothingMode.HighQuality;
                float sw = src.Width, sh = src.Height, sx = 0, sy = 0;
                double sa = (double)src.Width / src.Height;
                double da = (double)tw / th;
                if (sa > da)
                {
                    sw = (float)(src.Height * da);
                    sx = (src.Width - sw) / 2f;
                }
                else if (sa < da)
                {
                    sh = (float)(src.Width / da);
                    sy = (src.Height - sh) / 2f;
                }
                g.DrawImage(src, new Rectangle(0, 0, tw, th), sx, sy, sw, sh, GraphicsUnit.Pixel);
            }
            return bmp;
        }

        private static Bitmap Flatten(Image src, int tw, int th, Rgba bg)
        {
            Bitmap bmp = new Bitmap(tw, th, PixelFormat.Format32bppArgb);
            using (Graphics g = Graphics.FromImage(bmp))
            {
                g.Clear(Color.FromArgb(255, bg.R, bg.G, bg.B));
                if (src != null)
                {
                    using (Bitmap fit = Fit(src, tw, th))
                    {
                        g.CompositingMode = CompositingMode.SourceOver;
                        g.CompositingQuality = CompositingQuality.HighQuality;
                        g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                        g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                        g.DrawImage(fit, new Rectangle(0, 0, tw, th));
                    }
                }
            }
            return bmp;
        }

        private static byte[] GetBgra(Bitmap bmp, out int w, out int h, out int stride)
        {
            w = bmp.Width;
            h = bmp.Height;
            Rectangle rect = new Rectangle(0, 0, w, h);
            BitmapData bd = bmp.LockBits(rect, ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
            try
            {
                stride = Math.Abs(bd.Stride);
                byte[] data = new byte[stride * h];
                Marshal.Copy(bd.Scan0, data, 0, data.Length);
                return data;
            }
            finally
            {
                bmp.UnlockBits(bd);
            }
        }

        private static Rgba MeanRgb(Bitmap bmp)
        {
            int w, h, stride;
            byte[] data = GetBgra(bmp, out w, out h, out stride);
            double sr = 0, sg = 0, sb = 0;
            for (int y = 0; y < h; y++)
            {
                int row = y * stride;
                for (int x = 0; x < w; x++)
                {
                    int p = row + x * 4;
                    sb += data[p];
                    sg += data[p + 1];
                    sr += data[p + 2];
                }
            }
            int n = w * h;
            return new Rgba(Clamp(sr / n), Clamp(sg / n), Clamp(sb / n), 255);
        }

        private static Rgba MeanOver(Image src, Rgba baseColor, int w, int h)
        {
            using (Bitmap flat = Flatten(src, w, h, baseColor))
                return MeanRgb(flat);
        }

        private static byte[] ToRgb565(Bitmap bmp, bool alpha)
        {
            int w, h, stride;
            byte[] data = GetBgra(bmp, out w, out h, out stride);
            int n = w * h;
            byte[] outb = new byte[n * (alpha ? 3 : 2)];
            int pos = 0;
            int aoff = n * 2;
            for (int y = 0; y < h; y++)
            {
                int row = y * stride;
                for (int x = 0; x < w; x++)
                {
                    int p = row + x * 4;
                    int b = data[p], g = data[p + 1], r = data[p + 2], a = data[p + 3];
                    int v = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
                    outb[pos++] = (byte)(v & 0xFF);
                    outb[pos++] = (byte)((v >> 8) & 0xFF);
                    if (alpha) outb[aoff + y * w + x] = (byte)a;
                }
            }
            return outb;
        }

        private static void WriteFixed(BinaryWriter w, string value, int size)
        {
            byte[] bytes = Encoding.UTF8.GetBytes(value ?? "");
            int n = Math.Min(bytes.Length, size - 1);
            w.Write(bytes, 0, n);
            for (int i = n; i < size; i++) w.Write((byte)0);
        }

        private static void WriteRecord(BinaryWriter w, PackEntry e)
        {
            byte[] key = Encoding.ASCII.GetBytes(e.Key);
            if (key.Length > 47) throw new Exception("record key too long: " + e.Key);
            w.Write(key, 0, key.Length);
            for (int i = key.Length; i < 48; i++) w.Write((byte)0);
            w.Write((ushort)e.W);
            w.Write((ushort)e.H);
            w.Write((byte)e.Format);
            w.Write((byte)0);
            w.Write((ushort)0);
            w.Write((uint)e.Data.Length);
            w.Write((uint)0);
            w.Write(e.Data, 0, e.Data.Length);
            int pad = (-e.Data.Length) & 3;
            for (int i = 0; i < pad; i++) w.Write((byte)0);
        }

        private static string ReadTitle(string path)
        {
            using (FileStream fs = File.OpenRead(path))
            using (ZipArchive zip = new ZipArchive(fs, ZipArchiveMode.Read))
            {
                ThemeMeta meta = ParseMeta(zip, path);
                return (meta.Title ?? "").Trim();
            }
        }

        public static int ConvertMany(string[] files, string outDir, PlatformProfile platform, Action<string> log, out int failed)
        {
            failed = 0;
            int ok = 0;
            Dictionary<string, int> counts = new Dictionary<string, int>();
            string[] titles = new string[files.Length];
            for (int i = 0; i < files.Length; i++)
            {
                string t;
                try { t = ReadTitle(files[i]); }
                catch { t = Stem(files[i]); }
                if (t.Length == 0) t = Stem(files[i]);
                titles[i] = t;
                int c;
                counts.TryGetValue(t, out c);
                counts[t] = c + 1;
            }
            HashSet<string> used = new HashSet<string>();
            Directory.CreateDirectory(outDir);
            for (int i = 0; i < files.Length; i++)
            {
                string display = counts[titles[i]] > 1 ? Stem(files[i]) : titles[i];
                try
                {
                    string line = ConvertOne(files[i], outDir, used, display, platform);
                    log(line);
                    ok++;
                }
                catch (Exception ex)
                {
                    failed++;
                    log("ОШИБКА " + Path.GetFileName(files[i]) + ": " + ex.Message);
                }
            }
            return ok;
        }

        private static string ConvertOne(string path, string outDir, HashSet<string> usedSlugs, string displayTitle, PlatformProfile platform)
        {
            int W = platform.W;
            int H = platform.H;
            List<Rgba> colors;
            ThemeMeta meta;
            Dictionary<string, Bitmap> images = new Dictionary<string, Bitmap>();
            using (FileStream fs = File.OpenRead(path))
            using (ZipArchive zip = new ZipArchive(fs, ZipArchiveMode.Read))
            {
                colors = ReadColors(zip);
                meta = ParseMeta(zip, path);
                string[] keys = { "wallpaper", "body", "header", "statusbar", "softbar",
                                  "selection1", "selection2", "selection3" };
                foreach (string key in keys)
                {
                    Bitmap bmp = LoadImage(zip, meta, key);
                    if (bmp != null) images[key] = bmp;
                }
            }
            try
            {
                string title = String.IsNullOrEmpty(displayTitle) ? meta.Title : displayTitle;
                title = (title ?? "").Trim();
                if (title.Length == 0) title = Stem(path);
                string slug = Slugify(title, Stem(path));
                if (usedSlugs.Contains(slug))
                {
                    int n = 2;
                    while (usedSlugs.Contains(slug.Substring(0, Math.Min(slug.Length, 16)) + "_" + n))
                        n++;
                    slug = slug.Substring(0, Math.Min(slug.Length, 16)) + "_" + n;
                }
                usedSlugs.Add(slug);
                title = TruncateUtf8(title, 90);
                string version = (meta.Version ?? "").Trim();
                if (version.Length == 0) version = "1.0";
                version = TruncateUtf8(version, 30);
                string author = TruncateUtf8((meta.Author ?? "").Trim(), 80);

                Rgba c2 = colors[1];
                Rgba c20 = colors[19];
                Rgba c16 = colors[15];
                Rgba c7 = colors[6];
                Rgba c12 = colors[11];
                Rgba c17 = colors[16];
                Rgba c18 = colors[17];
                Rgba c19 = colors[18];
                Rgba c10 = colors[9];
                Rgba c14 = colors[13];

                Rgba bgBase = new Rgba(c2.R, c2.G, c2.B, 255);
                if (c2.A < 128)
                    bgBase = Luminance(c2) > 0.5 ? new Rgba(255, 255, 255, 255) : new Rgba(0, 0, 0, 255);

                if (!images.ContainsKey("body") && images.ContainsKey("wallpaper"))
                    images["body"] = images["wallpaper"];
                if (!images.ContainsKey("wallpaper") && images.ContainsKey("body"))
                    images["wallpaper"] = images["body"];

                Rgba bodyAvg = bgBase;
                if (images.ContainsKey("body"))
                {
                    using (Bitmap flat = Flatten(images["body"], W, H, bgBase)) bodyAvg = MeanRgb(flat);
                }
                Rgba wallAvg = bodyAvg;
                if (images.ContainsKey("wallpaper"))
                {
                    using (Bitmap flat = Flatten(images["wallpaper"], W, H, bgBase)) wallAvg = MeanRgb(flat);
                }
                Rgba selAvg = bodyAvg;
                if (images.ContainsKey("selection1"))
                    selAvg = MeanOver(images["selection1"], bodyAvg, W, H);

                Rgba text = ChooseText(c20, new[] { bodyAvg }, 2.5);
                Rgba text2 = Lerp(text, bodyAvg, 0.28);
                Rgba text3 = Lerp(text, bodyAvg, 0.55);
                Rgba c21 = colors[20];
                Rgba surface = c21.A >= 128 ? new Rgba(c21.R, c21.G, c21.B, 255) : Lerp(bodyAvg, text, 0.12);
                Rgba raised = Lerp(bodyAvg, text, 0.20);
                Rgba accent = Lerp(text, bodyAvg, 0.5);
                foreach (int idx in new[] { 16, 11, 25, 15 })
                {
                    Rgba c = colors[idx];
                    if (c.A >= 128) { accent = new Rgba(c.R, c.G, c.B, 255); break; }
                }
                Rgba onAccent = ChooseText(c16, new[] { accent, selAvg }, 2.5);
                Rgba accentSoft = Lerp(accent, bodyAvg, 0.35);
                Rgba bar;
                if (c7.A >= 128) bar = new Rgba(c7.R, c7.G, c7.B, 255);
                else if (images.ContainsKey("header"))
                {
                    using (Bitmap flat = Flatten(images["header"], W, platform.Samples["header"][1], bodyAvg)) bar = MeanRgb(flat);
                }
                else bar = bodyAvg;
                Rgba line;
                if (c18.A > 0) line = c18;
                else { Rgba l = Lerp(text, bodyAvg, 0.5); line = new Rgba(l.R, l.G, l.B, 160); }
                Rgba scrim = c19.A > 0 ? c19 : new Rgba(0, 0, 0, 166);

                List<KeyValuePair<string, string>> common = new List<KeyValuePair<string, string>>();
                common.Add(new KeyValuePair<string, string>("bg", ColorHex(new Rgba(bodyAvg.R, bodyAvg.G, bodyAvg.B, 255))));
                common.Add(new KeyValuePair<string, string>("surface", ColorHex(new Rgba(surface.R, surface.G, surface.B, 255))));
                common.Add(new KeyValuePair<string, string>("raised", ColorHex(new Rgba(raised.R, raised.G, raised.B, 255))));
                common.Add(new KeyValuePair<string, string>("line", ColorHex(line)));
                common.Add(new KeyValuePair<string, string>("bar", ColorHex(new Rgba(bar.R, bar.G, bar.B, 255))));
                common.Add(new KeyValuePair<string, string>("text", ColorHex(new Rgba(text.R, text.G, text.B, 255))));
                common.Add(new KeyValuePair<string, string>("text2", ColorHex(new Rgba(text2.R, text2.G, text2.B, 255))));
                common.Add(new KeyValuePair<string, string>("text3", ColorHex(new Rgba(text3.R, text3.G, text3.B, 255))));
                common.Add(new KeyValuePair<string, string>("accent", ColorHex(new Rgba(accent.R, accent.G, accent.B, 255))));
                common.Add(new KeyValuePair<string, string>("accent.foreground", ColorHex(new Rgba(onAccent.R, onAccent.G, onAccent.B, 255))));
                common.Add(new KeyValuePair<string, string>("accentSoft", ColorHex(new Rgba(accentSoft.R, accentSoft.G, accentSoft.B, 255))));
                common.Add(new KeyValuePair<string, string>("scrim", ColorHex(scrim)));
                common.Add(new KeyValuePair<string, string>("wallTop", ColorHex(new Rgba(wallAvg.R, wallAvg.G, wallAvg.B, 255))));
                common.Add(new KeyValuePair<string, string>("wallBottom", ColorHex(new Rgba(bodyAvg.R, bodyAvg.G, bodyAvg.B, 255))));
                common.Add(new KeyValuePair<string, string>("wallGlow", ColorHex(new Rgba(accent.R, accent.G, accent.B, 255))));
                common.Add(new KeyValuePair<string, string>("bootGlow", ColorHex(new Rgba(accent.R, accent.G, accent.B, 255))));
                if (c10.A >= 128) common.Add(new KeyValuePair<string, string>("danger", ColorHex(new Rgba(c10.R, c10.G, c10.B, 255))));
                if (c14.A >= 128) common.Add(new KeyValuePair<string, string>("warn", ColorHex(new Rgba(c14.R, c14.G, c14.B, 255))));

                StringBuilder sb = new StringBuilder();
                sb.Append("{\n");
                sb.Append("  \"schema_version\": 1,\n");
                string themeId = "user." + slug + platform.SchemeSuffix;
                sb.Append("  \"id\": \"").Append(JsonEscape(themeId)).Append("\",\n");
                sb.Append("  \"name\": \"").Append(JsonEscape(title)).Append("\",\n");
                sb.Append("  \"version\": \"").Append(JsonEscape(version)).Append("\",\n");
                sb.Append("  \"author\": \"").Append(JsonEscape(author)).Append("\",\n");
                sb.Append("  \"description\": \"Converted from a Siemens EL71 .sdt theme\",\n");
                sb.Append("  \"inherits\": \"builtin.fw89\",\n");
                sb.Append("  \"common\": {\n");
                for (int i = 0; i < common.Count; i++)
                {
                    sb.Append("    \"").Append(JsonEscape(common[i].Key)).Append("\": \"")
                      .Append(JsonEscape(common[i].Value)).Append("\"");
                    sb.Append(i + 1 < common.Count ? ",\n" : "\n");
                }
                sb.Append("  },\n");
                sb.Append("  \"variants\": {\n    \"dark\": {},\n    \"light\": {}\n  }\n}\n");
                byte[] json = Encoding.UTF8.GetBytes(sb.ToString());
                if (json.Length > 64 * 1024) throw new Exception("generated .7cscheme is too large");

                List<PackEntry> records = new List<PackEntry>();
                records.Add(new PackEntry { Key = "theme.7cscheme", W = 0, H = 0, Format = 3, Data = json });
                foreach (string key in new[] { "wallpaper", "body", "header", "statusbar", "softbar" })
                {
                    if (!images.ContainsKey(key)) continue;
                    int[] size = platform.Samples[key];
                    Rgba bg = (key == "header" || key == "statusbar" || key == "softbar") ? bar : bgBase;
                    using (Bitmap flat = Flatten(images[key], size[0], size[1], bg))
                    {
                        records.Add(new PackEntry { Key = key, W = size[0], H = size[1], Format = 1, Data = ToRgb565(flat, false) });
                    }
                }
                foreach (string key in new[] { "selection1", "selection2", "selection3" })
                {
                    if (!images.ContainsKey(key)) continue;
                    int[] size = platform.Samples[key];
                    using (Bitmap fit = Fit(images[key], size[0], size[1]))
                    {
                        records.Add(new PackEntry { Key = key, W = size[0], H = size[1], Format = 2, Data = ToRgb565(fit, true) });
                    }
                }

                string packId = platform.PackPrefix + slug;
                if (packId.Length >= 32 || themeId.Length >= 47)
                    throw new Exception("generated id is too long: " + packId + " / " + themeId);
                string dest = Path.Combine(outDir, packId + ".el89theme");
                using (FileStream fs = File.Create(dest))
                using (BinaryWriter w = new BinaryWriter(fs))
                {
                    w.Write(Encoding.ASCII.GetBytes("EL89THEM"), 0, 8);
                    w.Write((ushort)1);
                    w.Write((ushort)1);
                    WriteFixed(w, packId, 32);
                    WriteFixed(w, title, 96);
                    WriteFixed(w, version, 16);
                    w.Write((ushort)records.Count);
                    w.Write((ushort)0);
                    foreach (PackEntry e in records) WriteRecord(w, e);
                }
                return String.Format("{0}: {1} ({2} bytes), theme={3}, platform={4}, colours=bg {5} accent {6} text {7}",
                    Path.GetFileName(path), Path.GetFileName(dest), new FileInfo(dest).Length, themeId, platform.Label,
                    ColorHex(new Rgba(bodyAvg.R, bodyAvg.G, bodyAvg.B, 255)), ColorHex(accent), ColorHex(text));
            }
            finally
            {
                HashSet<Bitmap> disposed = new HashSet<Bitmap>();
                foreach (Bitmap bmp in images.Values)
                    if (disposed.Add(bmp)) bmp.Dispose();
            }
        }
    }

    internal sealed class MainForm : Form
    {
        private ListBox fileList;
        private TextBox outputBox;
        private TextBox logBox;
        private Button addButton, clearButton, browseButton, convertButton, openButton;
        private ComboBox platformBox;

        public MainForm(string[] initialFiles)
        {
            Text = "EL89 Theme Tool";
            ClientSize = new Size(800, 600);
            MinimumSize = new Size(700, 500);
            StartPosition = FormStartPosition.CenterScreen;
            AllowDrop = true;

            Label header = new Label();
            header.Text = "EL89 Theme Tool — .sdt → .el89theme";
            header.Font = new Font("Segoe UI", 13f, FontStyle.Bold);
            header.Location = new Point(16, 12);
            header.Size = new Size(760, 28);
            header.Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right;
            Controls.Add(header);

            Label filesLabel = new Label();
            filesLabel.Text = "Темы Siemens (.sdt):";
            filesLabel.Location = new Point(16, 46);
            filesLabel.Size = new Size(400, 20);
            Controls.Add(filesLabel);

            fileList = new ListBox();
            fileList.Location = new Point(16, 68);
            fileList.Size = new Size(536, 220);
            fileList.Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right;
            fileList.SelectionMode = SelectionMode.MultiExtended;
            Controls.Add(fileList);

            addButton = new Button();
            addButton.Text = "Добавить .sdt...";
            addButton.Location = new Point(568, 68);
            addButton.Size = new Size(216, 32);
            addButton.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            addButton.Click += delegate { AddFiles(); };
            Controls.Add(addButton);

            clearButton = new Button();
            clearButton.Text = "Очистить список";
            clearButton.Location = new Point(568, 106);
            clearButton.Size = new Size(216, 32);
            clearButton.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            clearButton.Click += delegate { fileList.Items.Clear(); logBox.Clear(); };
            Controls.Add(clearButton);

            Label platformLabel = new Label();
            platformLabel.Text = "Платформа:";
            platformLabel.Location = new Point(568, 144);
            platformLabel.Size = new Size(216, 20);
            platformLabel.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            Controls.Add(platformLabel);

            platformBox = new ComboBox();
            platformBox.Location = new Point(568, 166);
            platformBox.Size = new Size(216, 24);
            platformBox.DropDownStyle = ComboBoxStyle.DropDownList;
            platformBox.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            foreach (PlatformProfile profile in Platforms.All)
                platformBox.Items.Add(profile.Label);
            platformBox.SelectedIndex = 0;
            Controls.Add(platformBox);

            Label outLabel = new Label();
            outLabel.Text = "Папка для готовых .el89theme:";
            outLabel.Location = new Point(16, 302);
            outLabel.Size = new Size(400, 20);
            Controls.Add(outLabel);

            outputBox = new TextBox();
            outputBox.Location = new Point(16, 324);
            outputBox.Size = new Size(620, 24);
            outputBox.Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right;
            outputBox.Text = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "EL89Themes");
            Controls.Add(outputBox);

            browseButton = new Button();
            browseButton.Text = "Обзор...";
            browseButton.Location = new Point(644, 322);
            browseButton.Size = new Size(140, 28);
            browseButton.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            browseButton.Click += delegate
            {
                FolderBrowserDialog dlg = new FolderBrowserDialog();
                dlg.Description = "Папка для .el89theme";
                if (Directory.Exists(outputBox.Text)) dlg.SelectedPath = outputBox.Text;
                if (dlg.ShowDialog(this) == DialogResult.OK) outputBox.Text = dlg.SelectedPath;
            };
            Controls.Add(browseButton);

            convertButton = new Button();
            convertButton.Text = "Конвертировать";
            convertButton.Location = new Point(644, 360);
            convertButton.Size = new Size(140, 38);
            convertButton.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            convertButton.Click += delegate { ConvertFiles(); };
            Controls.Add(convertButton);

            openButton = new Button();
            openButton.Text = "Открыть папку";
            openButton.Location = new Point(644, 404);
            openButton.Size = new Size(140, 32);
            openButton.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            openButton.Click += delegate
            {
                if (Directory.Exists(outputBox.Text)) Process.Start(outputBox.Text);
            };
            Controls.Add(openButton);

            Label logLabel = new Label();
            logLabel.Text = "Журнал:";
            logLabel.Location = new Point(16, 356);
            logLabel.Size = new Size(400, 20);
            Controls.Add(logLabel);

            logBox = new TextBox();
            logBox.Location = new Point(16, 378);
            logBox.Size = new Size(616, 206);
            logBox.Multiline = true;
            logBox.ReadOnly = true;
            logBox.ScrollBars = ScrollBars.Vertical;
            logBox.Anchor = AnchorStyles.Top | AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right;
            Controls.Add(logBox);

            DragEnter += delegate(object sender, DragEventArgs e)
            {
                if (e.Data.GetDataPresent(DataFormats.FileDrop)) e.Effect = DragDropEffects.Copy;
            };
            DragDrop += delegate(object sender, DragEventArgs e)
            {
                object d = e.Data.GetData(DataFormats.FileDrop);
                string[] files = d as string[];
                if (files != null) AddFilePaths(files);
            };

            if (initialFiles != null && initialFiles.Length > 0)
            {
                List<string> files = new List<string>();
                foreach (string s in initialFiles)
                    if (File.Exists(s)) files.Add(s);
                AddFilePaths(files.ToArray());
            }
        }

        private void AddFiles()
        {
            OpenFileDialog dlg = new OpenFileDialog();
            dlg.Title = "Выберите темы Siemens .sdt";
            dlg.Filter = "Темы Siemens (*.sdt)|*.sdt|Все файлы (*.*)|*.*";
            dlg.Multiselect = true;
            if (dlg.ShowDialog(this) == DialogResult.OK) AddFilePaths(dlg.FileNames);
        }

        private void AddFilePaths(string[] files)
        {
            foreach (string f in files)
            {
                if (!File.Exists(f)) continue;
                if (!String.Equals(Path.GetExtension(f), ".sdt", StringComparison.OrdinalIgnoreCase) &&
                    !String.Equals(Path.GetExtension(f), ".SDT", StringComparison.OrdinalIgnoreCase))
                    continue;
                if (!fileList.Items.Contains(f)) fileList.Items.Add(f);
            }
        }

        private void ConvertFiles()
        {
            if (fileList.Items.Count == 0)
            {
                MessageBox.Show(this, "Добавьте хотя бы один .sdt.", "EL89 Theme Tool", MessageBoxButtons.OK, MessageBoxIcon.Information);
                return;
            }
            string outDir = outputBox.Text.Trim();
            if (outDir.Length == 0)
            {
                MessageBox.Show(this, "Укажите папку для готовых пакетов.", "EL89 Theme Tool", MessageBoxButtons.OK, MessageBoxIcon.Information);
                return;
            }
            string[] files = new string[fileList.Items.Count];
            fileList.Items.CopyTo(files, 0);
            addButton.Enabled = clearButton.Enabled = browseButton.Enabled = convertButton.Enabled = openButton.Enabled = false;
            Cursor = Cursors.WaitCursor;
            logBox.Clear();
            PlatformProfile platform = Platforms.All[Math.Max(0, platformBox.SelectedIndex)];
            logBox.AppendText("Конвертирую " + files.Length + " файл(ов), " + platform.Label + "..." + Environment.NewLine);
            Application.DoEvents();
            int failed;
            try
            {
                int ok = ThemeConverter.ConvertMany(files, outDir, platform, delegate(string line)
                {
                    logBox.AppendText(line + Environment.NewLine);
                    Application.DoEvents();
                }, out failed);
                string sum = "Готово: " + ok + ", ошибок: " + failed + ".";
                logBox.AppendText(sum + Environment.NewLine);
                MessageBox.Show(this, sum, "EL89 Theme Tool", MessageBoxButtons.OK,
                    failed == 0 ? MessageBoxIcon.Information : MessageBoxIcon.Warning);
            }
            catch (Exception ex)
            {
                failed = files.Length;
                logBox.AppendText("ОШИБКА: " + ex.Message + Environment.NewLine);
                MessageBox.Show(this, ex.Message, "EL89 Theme Tool", MessageBoxButtons.OK, MessageBoxIcon.Error);
            }
            finally
            {
                addButton.Enabled = clearButton.Enabled = browseButton.Enabled = convertButton.Enabled = openButton.Enabled = true;
                Cursor = Cursors.Default;
            }
        }
    }

    internal static class Program
    {
        private static int Batch(string[] args, string platformKey)
        {
            PlatformProfile platform = Platforms.Get(platformKey);
            string outDir = args[1];
            string[] files = new string[args.Length - 2];
            Array.Copy(args, 2, files, 0, files.Length);
            Directory.CreateDirectory(outDir);
            string logPath = Path.Combine(outDir, "batch.log");
            using (StreamWriter log = new StreamWriter(logPath, false, new UTF8Encoding(false)))
            {
                int failed;
                log.WriteLine("Платформа: " + platform.Label);
                int ok = ThemeConverter.ConvertMany(files, outDir, platform, delegate(string line)
                {
                    log.WriteLine(line);
                    log.Flush();
                }, out failed);
                log.WriteLine("Готово: " + ok + ", ошибок: " + failed + ".");
                return failed == 0 ? 0 : 1;
            }
        }

        [STAThread]
        private static int Main(string[] args)
        {
            string platformKey = "el89";
            List<string> rest = new List<string>();
            for (int i = 0; i < args.Length; i++)
            {
                if (args[i] == "--platform" && i + 1 < args.Length)
                {
                    platformKey = args[i + 1];
                    i++;
                }
                else if (args[i].StartsWith("--platform=", StringComparison.OrdinalIgnoreCase))
                    platformKey = args[i].Substring("--platform=".Length);
                else
                    rest.Add(args[i]);
            }
            if (rest.Count >= 3 && rest[0] == "--batch")
                return Batch(rest.ToArray(), platformKey);
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new MainForm(rest.ToArray()));
            return 0;
        }
    }
}
