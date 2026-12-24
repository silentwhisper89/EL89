// SPDX-License-Identifier: MIT
using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;
using System.Windows.Forms;

namespace El89FontTool
{
    internal static class FontPackFile
    {
        public const string Magic = "EL89FONT";
        public static readonly string[] Keys = {
            "roboto-400.ttf", "roboto-600.ttf",
            "opensans-400.ttf", "opensans-600.ttf",
            "ubuntu-400.ttf", "ubuntu-700.ttf",
            "siemens.ttf"
        };
        public static readonly string[] Labels = {
            "Roboto Regular — roboto-400.ttf",
            "Roboto Bold — roboto-600.ttf",
            "Open Sans Regular — opensans-400.ttf",
            "Open Sans Bold — opensans-600.ttf",
            "Ubuntu Regular — ubuntu-400.ttf",
            "Ubuntu Bold — ubuntu-700.ttf",
            "Siemens — siemens.ttf"
        };

        public static bool ValidId(string id)
        {
            if (id == null || id.Length <= 5 || id.Length >= 32) return false;
            if (!id.StartsWith("el89.", StringComparison.Ordinal)) return false;
            return Regex.IsMatch(id, "^el89\\.[a-z0-9._-]+$");
        }

        public static bool ValidField(string value, int size)
        {
            return !String.IsNullOrEmpty(value) && Encoding.UTF8.GetByteCount(value) < size;
        }

        public static bool TtfMagic(byte[] data)
        {
            if (data == null || data.Length < 4) return false;
            if (data[0] == 0 && data[1] == 1 && data[2] == 0 && data[3] == 0) return true;
            return (data[0] == 'O' && data[1] == 'T' && data[2] == 'T' && data[3] == 'O') ||
                   (data[0] == 't' && data[1] == 'r' && data[2] == 'u' && data[3] == 'e') ||
                   (data[0] == 't' && data[1] == 't' && data[2] == 'c' && data[3] == 'f');
        }

        public static byte[] ReadTtf(string path)
        {
            byte[] data = File.ReadAllBytes(path);
            if (data.Length == 0 || data.Length > 2 * 1024 * 1024)
                throw new Exception("TTF must be between 1 byte and 2 MiB");
            if (!TtfMagic(data))
                throw new Exception("not a TrueType/OpenType file");
            return data;
        }

        private static string FixedString(byte[] buf, int offset, int size)
        {
            int end = offset;
            while (end < offset + size && buf[end] != 0) end++;
            if (end >= offset + size) throw new Exception("unterminated pack field");
            return Encoding.UTF8.GetString(buf, offset, end - offset);
        }

        public static byte[] Build(string id, string name, string version, byte[][] data)
        {
            if (!ValidId(id)) throw new Exception("pack id must be el89.<lowercase latin/digits/dots> (max 31 bytes)");
            if (!ValidField(name, 96)) throw new Exception("pack name is empty or too long");
            if (!ValidField(version, 16)) throw new Exception("pack version is empty or too long");
            int count = 0;
            int total = 160;
            for (int i = 0; i < data.Length; i++)
            {
                if (data[i] == null) continue;
                if (data[i].Length == 0 || data[i].Length > 2 * 1024 * 1024)
                    throw new Exception("font " + Keys[i] + " must be 1..2 MiB");
                if (!TtfMagic(data[i]))
                    throw new Exception("font " + Keys[i] + " is not a TrueType/OpenType file");
                count++;
                total += 64 + data[i].Length + ((-data[i].Length) & 3);
            }
            if (count == 0) throw new Exception("no fonts selected");
            if (count > 8) throw new Exception("too many fonts");
            if (total > 4 * 1024 * 1024) throw new Exception("pack is larger than 4 MiB");

            using (MemoryStream ms = new MemoryStream())
            using (BinaryWriter w = new BinaryWriter(ms))
            {
                byte[] magic = Encoding.ASCII.GetBytes(Magic);
                w.Write(magic, 0, 8);
                w.Write((ushort)1);
                w.Write((ushort)1);
                WriteFixed(w, id, 32);
                WriteFixed(w, name, 96);
                WriteFixed(w, version, 16);
                w.Write((ushort)count);
                w.Write((ushort)0);
                for (int i = 0; i < Keys.Length; i++)
                {
                    if (data[i] == null) continue;
                    WriteRecord(w, Keys[i], data[i]);
                }
                return ms.ToArray();
            }
        }

        private static void WriteFixed(BinaryWriter w, string value, int size)
        {
            byte[] b = Encoding.UTF8.GetBytes(value);
            w.Write(b, 0, b.Length);
            for (int i = b.Length; i < size; i++) w.Write((byte)0);
        }

        private static void WriteRecord(BinaryWriter w, string key, byte[] data)
        {
            byte[] kb = Encoding.ASCII.GetBytes(key);
            w.Write(kb, 0, kb.Length);
            for (int i = kb.Length; i < 48; i++) w.Write((byte)0);
            w.Write((ushort)0);
            w.Write((ushort)0);
            w.Write((byte)1);
            w.Write((byte)0);
            w.Write((ushort)0);
            w.Write((uint)data.Length);
            w.Write((uint)0);
            w.Write(data, 0, data.Length);
            int pad = (-data.Length) & 3;
            for (int i = 0; i < pad; i++) w.Write((byte)0);
        }

        private static ushort U16(byte[] b, int off)
        {
            return (ushort)(b[off] | (b[off + 1] << 8));
        }

        private static uint U32(byte[] b, int off)
        {
            return (uint)b[off] | ((uint)b[off + 1] << 8) |
                   ((uint)b[off + 2] << 16) | ((uint)b[off + 3] << 24);
        }

        public static byte[][] Load(string path, out string id, out string name, out string version)
        {
            byte[] buf = File.ReadAllBytes(path);
            if (buf.Length < 160 || buf.Length > 4 * 1024 * 1024)
                throw new Exception("pack size is invalid");
            if (Encoding.ASCII.GetString(buf, 0, 8) != Magic ||
                U16(buf, 8) != 1 || U16(buf, 10) != 1)
                throw new Exception("not an EL89 font pack");
            id = FixedString(buf, 12, 32);
            name = FixedString(buf, 44, 96);
            version = FixedString(buf, 140, 16);
            if (!ValidId(id) || !ValidField(name, 96) || !ValidField(version, 16))
                throw new Exception("invalid pack header");
            int count = U16(buf, 156);
            if (count < 1 || count > 8) throw new Exception("invalid font count");
            byte[][] slots = new byte[Keys.Length][];
            int at = 160;
            for (int i = 0; i < count; i++)
            {
                if (at + 64 > buf.Length) throw new Exception("truncated record");
                byte[] key = new byte[48];
                Array.Copy(buf, at, key, 0, 48);
                string keyName = Encoding.ASCII.GetString(key, 0, Array.IndexOf(key, (byte)0) >= 0 ? Array.IndexOf(key, (byte)0) : 48);
                int ki = Array.IndexOf(Keys, keyName);
                if (ki < 0) throw new Exception("unknown font key: " + keyName);
                if (slots[ki] != null) throw new Exception("duplicate font key: " + keyName);
                if (U16(buf, at + 48) != 0 || U16(buf, at + 50) != 0 || buf[at + 52] != 1)
                    throw new Exception("invalid font record: " + keyName);
                uint bytes = U32(buf, at + 56);
                if (bytes == 0 || bytes > 2 * 1024 * 1024) throw new Exception("invalid font size");
                at += 64;
                if ((at & 3) != 0 || at + bytes > buf.Length) throw new Exception("invalid font data");
                byte[] data = new byte[bytes];
                Array.Copy(buf, at, data, 0, (int)bytes);
                if (!TtfMagic(data)) throw new Exception("font " + keyName + " is not TrueType/OpenType");
                slots[ki] = data;
                at += (int)bytes;
                at = (at + 3) & ~3;
            }
            return slots;
        }
    }

    internal sealed class Slot
    {
        public byte[] Data;
        public string Source = "";
    }

    internal sealed class MainForm : Form
    {
        private TextBox idBox, nameBox, versionBox;
        private TextBox[] sourceBoxes = new TextBox[7];
        private Slot[] slots = new Slot[7];
        private Button[] pickButtons = new Button[7];
        private Button folderButton, openButton, clearButton, buildButton;

        public MainForm()
        {
            Text = "EL89 Font Tool";
            ClientSize = new Size(880, 490);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = false;
            StartPosition = FormStartPosition.CenterScreen;

            Label header = new Label();
            header.Text = "EL89 Font Tool — .el89font";
            header.Font = new Font(header.Font.FontFamily, 13f, FontStyle.Bold);
            header.Location = new Point(16, 12);
            header.Size = new Size(840, 26);
            Controls.Add(header);

            Label idLabel = new Label();
            idLabel.Text = "ID:";
            idLabel.Location = new Point(16, 54);
            idLabel.Size = new Size(30, 20);
            Controls.Add(idLabel);
            idBox = new TextBox();
            idBox.Text = "el89.fonts";
            idBox.Location = new Point(52, 50);
            idBox.Size = new Size(170, 24);
            Controls.Add(idBox);

            Label nameLabel = new Label();
            nameLabel.Text = "Имя:";
            nameLabel.Location = new Point(238, 54);
            nameLabel.Size = new Size(40, 20);
            Controls.Add(nameLabel);
            nameBox = new TextBox();
            nameBox.Text = "EL89 fonts";
            nameBox.Location = new Point(282, 50);
            nameBox.Size = new Size(310, 24);
            Controls.Add(nameBox);

            Label versionLabel = new Label();
            versionLabel.Text = "Версия:";
            versionLabel.Location = new Point(610, 54);
            versionLabel.Size = new Size(55, 20);
            Controls.Add(versionLabel);
            versionBox = new TextBox();
            versionBox.Text = "1.0";
            versionBox.Location = new Point(670, 50);
            versionBox.Size = new Size(100, 24);
            Controls.Add(versionBox);

            for (int i = 0; i < 7; i++)
            {
                slots[i] = new Slot();
                Label label = new Label();
                label.Text = FontPackFile.Labels[i];
                label.Location = new Point(16, 94 + i * 36);
                label.Size = new Size(250, 20);
                Controls.Add(label);

                sourceBoxes[i] = new TextBox();
                sourceBoxes[i].ReadOnly = true;
                sourceBoxes[i].Text = "не выбран";
                sourceBoxes[i].Location = new Point(270, 90 + i * 36);
                sourceBoxes[i].Size = new Size(520, 24);
                Controls.Add(sourceBoxes[i]);

                int index = i;
                pickButtons[i] = new Button();
                pickButtons[i].Text = "...";
                pickButtons[i].Location = new Point(796, 90 + i * 36);
                pickButtons[i].Size = new Size(64, 26);
                pickButtons[i].Click += delegate { PickFile(index); };
                Controls.Add(pickButtons[i]);
            }

            folderButton = new Button();
            folderButton.Text = "Из папки...";
            folderButton.Location = new Point(16, 356);
            folderButton.Size = new Size(140, 32);
            folderButton.Click += delegate { FillFromFolder(); };
            Controls.Add(folderButton);

            openButton = new Button();
            openButton.Text = "Открыть .el89font...";
            openButton.Location = new Point(164, 356);
            openButton.Size = new Size(170, 32);
            openButton.Click += delegate { OpenPack(); };
            Controls.Add(openButton);

            clearButton = new Button();
            clearButton.Text = "Очистить";
            clearButton.Location = new Point(342, 356);
            clearButton.Size = new Size(110, 32);
            clearButton.Click += delegate { ClearSlots(); };
            Controls.Add(clearButton);

            buildButton = new Button();
            buildButton.Text = "Собрать .el89font...";
            buildButton.Location = new Point(460, 356);
            buildButton.Size = new Size(190, 32);
            buildButton.Click += delegate { BuildPack(); };
            Controls.Add(buildButton);

            Label info = new Label();
            info.Text = "Слоты соответствуют именам файлов, которые ищет прошивка в /data/Fonts. " +
                        "Пустые слоты в пакет не попадут. TTF: .ttf/.otf/.ttc до 2 МиБ; пакет до 4 МиБ.";
            info.Location = new Point(16, 410);
            info.Size = new Size(840, 42);
            Controls.Add(info);
        }

        private void PickFile(int index)
        {
            OpenFileDialog dlg = new OpenFileDialog();
            dlg.Title = "Выберите шрифт для " + FontPackFile.Keys[index];
            dlg.Filter = "Шрифты (*.ttf;*.otf;*.ttc)|*.ttf;*.otf;*.ttc|Все файлы (*.*)|*.*";
            if (dlg.ShowDialog(this) != DialogResult.OK) return;
            try
            {
                slots[index].Data = FontPackFile.ReadTtf(dlg.FileName);
                slots[index].Source = dlg.FileName;
                sourceBoxes[index].Text = dlg.FileName;
            }
            catch (Exception ex)
            {
                MessageBox.Show(this, ex.Message, "EL89 Font Tool", MessageBoxButtons.OK, MessageBoxIcon.Warning);
            }
        }

        private void FillFromFolder()
        {
            FolderBrowserDialog dlg = new FolderBrowserDialog();
            dlg.Description = "Папка с roboto-400.ttf, opensans-400.ttf, ubuntu-400.ttf, siemens.ttf и т.д.";
            if (dlg.ShowDialog(this) != DialogResult.OK) return;
            int found = 0;
            for (int i = 0; i < 7; i++)
            {
                string path = Path.Combine(dlg.SelectedPath, FontPackFile.Keys[i]);
                if (!File.Exists(path)) continue;
                try
                {
                    slots[i].Data = FontPackFile.ReadTtf(path);
                    slots[i].Source = path;
                    sourceBoxes[i].Text = path;
                    found++;
                }
                catch (Exception ex)
                {
                    MessageBox.Show(this, FontPackFile.Keys[i] + ": " + ex.Message, "EL89 Font Tool",
                        MessageBoxButtons.OK, MessageBoxIcon.Warning);
                }
            }
            MessageBox.Show(this, "Найдено файлов: " + found + " из 7. Отсутствующие слоты оставлены как были.",
                "EL89 Font Tool", MessageBoxButtons.OK, MessageBoxIcon.Information);
        }

        private void OpenPack()
        {
            OpenFileDialog dlg = new OpenFileDialog();
            dlg.Title = "Открыть .el89font";
            dlg.Filter = "EL89 font pack (*.el89font)|*.el89font|Все файлы (*.*)|*.*";
            if (dlg.ShowDialog(this) != DialogResult.OK) return;
            string id, name, version;
            byte[][] data;
            try
            {
                data = FontPackFile.Load(dlg.FileName, out id, out name, out version);
            }
            catch (Exception ex)
            {
                MessageBox.Show(this, ex.Message, "EL89 Font Tool", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                return;
            }
            idBox.Text = id;
            nameBox.Text = name;
            versionBox.Text = version;
            for (int i = 0; i < 7; i++)
            {
                slots[i].Data = data[i];
                slots[i].Source = data[i] == null ? "" : "из пакета (" + data[i].Length + " байт)";
                sourceBoxes[i].Text = data[i] == null ? "не выбран" : slots[i].Source;
            }
        }

        private void ClearSlots()
        {
            for (int i = 0; i < 7; i++)
            {
                slots[i].Data = null;
                slots[i].Source = "";
                sourceBoxes[i].Text = "не выбран";
            }
        }

        private void BuildPack()
        {
            byte[][] data = new byte[7][];
            for (int i = 0; i < 7; i++) data[i] = slots[i].Data;
            byte[] pack;
            try
            {
                pack = FontPackFile.Build(idBox.Text.Trim(), nameBox.Text.Trim(), versionBox.Text.Trim(), data);
            }
            catch (Exception ex)
            {
                MessageBox.Show(this, ex.Message, "EL89 Font Tool", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                return;
            }
            SaveFileDialog dlg = new SaveFileDialog();
            dlg.Title = "Сохранить .el89font";
            dlg.Filter = "EL89 font pack (*.el89font)|*.el89font|Все файлы (*.*)|*.*";
            dlg.FileName = idBox.Text.Trim() + ".el89font";
            dlg.InitialDirectory = Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments);
            if (dlg.ShowDialog(this) != DialogResult.OK) return;
            File.WriteAllBytes(dlg.FileName, pack);
            int count = 0;
            for (int i = 0; i < 7; i++) if (data[i] != null) count++;
            MessageBox.Show(this, "Сохранено: " + dlg.FileName + "\nШрифтов: " + count + ", байт: " + pack.Length,
                "EL89 Font Tool", MessageBoxButtons.OK, MessageBoxIcon.Information);
        }
    }

    internal static class Program
    {
        private static int Batch(string[] args)
        {
            string outFile = args[1];
            string source = args[2];
            try
            {
                string id = "el89.fonts", name = "EL89 fonts", version = "1.0";
                byte[] pack;
                if (Directory.Exists(source))
                {
                    byte[][] slots = new byte[7][];
                    for (int i = 0; i < 7; i++)
                    {
                        string p = Path.Combine(source, FontPackFile.Keys[i]);
                        if (File.Exists(p)) slots[i] = FontPackFile.ReadTtf(p);
                    }
                    pack = FontPackFile.Build(id, name, version, slots);
                }
                else if (File.Exists(source))
                {
                    byte[][] slots = FontPackFile.Load(source, out id, out name, out version);
                    pack = FontPackFile.Build(id, name, version, slots);
                }
                else throw new Exception("source not found: " + source);
                Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(outFile)));
                File.WriteAllBytes(outFile, pack);
                File.WriteAllText(outFile + ".log", "OK " + pack.Length + " bytes", new UTF8Encoding(false));
                return 0;
            }
            catch (Exception ex)
            {
                File.WriteAllText(outFile + ".log", "ERROR: " + ex.Message, new UTF8Encoding(false));
                return 1;
            }
        }

        [STAThread]
        private static int Main(string[] args)
        {
            if (args.Length >= 3 && args[0] == "--batch")
                return Batch(args);
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new MainForm());
            return 0;
        }
    }
}
