using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;
using System.Reflection;
using System.Text;
using System.Windows.Forms;

namespace EL89IconPackTool
{
    internal sealed class SlotDef
    {
        public readonly string Slot;
        public readonly string Label;
        public readonly string Key;

        public SlotDef(string slot, string label, string key)
        {
            Slot = slot;
            Label = label;
            Key = key;
        }
    }

    internal static class Program
    {
        public static readonly SlotDef[] Slots = new SlotDef[]
        {
            new SlotDef("apps", "Приложения", "menu.installed"),
            new SlotDef("messages", "Сообщения", "app.org.7cmos.sms"),
            new SlotDef("browser", "Браузер", "app.org.7cmos.browser"),
            new SlotDef("camera", "Камера", "app.org.7cmos.camera"),
            new SlotDef("music", "Музыка", "app.org.7cmos.music"),
            new SlotDef("files", "Файлы", "app.org.7cmos.files"),
            new SlotDef("organizer", "Органайзер", "menu.organizer"),
            new SlotDef("games", "Развлечения", "menu.games"),
            new SlotDef("extras", "Дополнительно", "menu.extras"),
            new SlotDef("settings", "Настройки", "app.org.7cmos.settings"),
            new SlotDef("pictures", "Картинки", "app.org.7cmos.pictures"),
            new SlotDef("calculator", "Калькулятор", "app.org.7cmos.calculator")
        };

        [STAThread]
        private static int Main(string[] args)
        {
            if (args.Length >= 2 && args[0] == "--make-default")
            {
                try
                {
                    PackWriter.WriteDefault(args[1]);
                    return 0;
                }
                catch (Exception ex)
                {
                    try { File.WriteAllText(args[1] + ".error.txt", ex.ToString()); }
                    catch { }
                    return 1;
                }
            }

            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new MainForm());
            return 0;
        }
    }

    internal static class BaseArt
    {
        private static Image LoadResource(string name)
        {
            Assembly asm = Assembly.GetExecutingAssembly();
            using (Stream stream = asm.GetManifestResourceStream("EL89IconPackTool." + name))
            {
                if (stream == null)
                    throw new InvalidOperationException("Нет ресурса " + name);
                using (Image image = Image.FromStream(stream))
                    return new Bitmap(image);
            }
        }

        public static Image Icon40(int slot)
        {
            return LoadResource(string.Format("slot{0:00}_40.png", slot + 1));
        }

        public static Image Icon28(int slot)
        {
            return LoadResource(string.Format("slot{0:00}_28.png", slot + 1));
        }
    }

    internal static class ImageSizing
    {
        public static Image MakeSize(Image source, int size)
        {
            if (source == null)
                throw new ArgumentNullException("source");

            int w = source.Width;
            int h = source.Height;
            int side = Math.Min(w, h);
            int sx = (w - side) / 2;
            int sy = (h - side) / 2;

            Bitmap crop = new Bitmap(side, side, PixelFormat.Format32bppArgb);
            try
            {
                using (Graphics g = Graphics.FromImage(crop))
                {
                    g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                    g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                    g.SmoothingMode = SmoothingMode.HighQuality;
                    g.CompositingQuality = CompositingQuality.HighQuality;
                    g.DrawImage(source,
                        new Rectangle(0, 0, side, side),
                        new Rectangle(sx, sy, side, side),
                        GraphicsUnit.Pixel);
                }

                Bitmap result = new Bitmap(size, size, PixelFormat.Format32bppArgb);
                using (Graphics g = Graphics.FromImage(result))
                {
                    g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                    g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                    g.SmoothingMode = SmoothingMode.HighQuality;
                    g.CompositingQuality = CompositingQuality.HighQuality;
                    g.DrawImage(crop, new Rectangle(0, 0, size, size));
                }
                return result;
            }
            finally
            {
                crop.Dispose();
            }
        }

        public static byte[] Encode565A8(Image image)
        {
            using (Bitmap bitmap = new Bitmap(image))
            {
                int w = bitmap.Width;
                int h = bitmap.Height;
                byte[] raw = new byte[w * h * 3];
                int alphaAt = w * h * 2;
                int p = 0;

                for (int y = 0; y < h; y++)
                {
                    for (int x = 0; x < w; x++)
                    {
                        Color c = bitmap.GetPixel(x, y);
                        ushort v = (ushort)(((c.R >> 3) << 11) | ((c.G >> 2) << 5) | (c.B >> 3));
                        raw[p++] = (byte)(v & 0xff);
                        raw[p++] = (byte)(v >> 8);
                    }
                }

                p = alphaAt;
                for (int y = 0; y < h; y++)
                    for (int x = 0; x < w; x++)
                        raw[p++] = bitmap.GetPixel(x, y).A;
                return raw;
            }
        }
    }

    internal static class PackWriter
    {
        private static readonly string[] Base40 = new string[]
        {
            "slot01_40.png", "slot02_40.png", "slot03_40.png", "slot04_40.png",
            "slot05_40.png", "slot06_40.png", "slot07_40.png", "slot08_40.png",
            "slot09_40.png", "slot10_40.png", "slot11_40.png", "slot12_40.png"
        };

        private static readonly string[] Base28 = new string[]
        {
            "slot01_28.png", "slot02_28.png", "slot03_28.png", "slot04_28.png",
            "slot05_28.png", "slot06_28.png", "slot07_28.png", "slot08_28.png",
            "slot09_28.png", "slot10_28.png", "slot11_28.png", "slot12_28.png"
        };

        public static bool ValidId(string id)
        {
            if (id == null || !id.StartsWith("el89.", StringComparison.Ordinal))
                return false;
            if (id.Length <= 5 || id.Length >= 32)
                return false;
            for (int i = 5; i < id.Length; i++)
            {
                char c = id[i];
                bool ok = (c >= 'a' && c <= 'z') ||
                          (c >= '0' && c <= '9') ||
                          c == '.' || c == '_' || c == '-';
                if (!ok)
                    return false;
            }
            return true;
        }

        public static string NormalizeId(string id)
        {
            id = (id ?? "").Trim();
            if (!id.StartsWith("el89.", StringComparison.Ordinal))
                id = "el89." + id;
            return id;
        }

        private static byte[] Fixed(byte[] bytes, int length)
        {
            if (bytes.Length >= length)
                throw new ArgumentException("Поле не помещается");
            byte[] result = new byte[length];
            Buffer.BlockCopy(bytes, 0, result, 0, bytes.Length);
            return result;
        }

        private static void WriteField(BinaryWriter w, string text, int length)
        {
            w.Write(Fixed(Encoding.UTF8.GetBytes(text), length));
        }

        public static void Write(string path, string id, string name, string version,
            Image[] icons40, Image[] icons28)
        {
            id = NormalizeId(id);
            if (!ValidId(id))
                throw new ArgumentException("ID должен быть вида el89.имя (a-z, 0-9, . _ -).");
            if (string.IsNullOrEmpty(name) || Encoding.UTF8.GetByteCount(name) > 95)
                throw new ArgumentException("Название должно быть непустым и не длиннее 95 байт.");
            if (string.IsNullOrEmpty(version) || Encoding.UTF8.GetByteCount(version) > 15)
                throw new ArgumentException("Версия должна быть непустой и не длиннее 15 байт.");
            if (icons40 == null || icons28 == null ||
                icons40.Length != Program.Slots.Length || icons28.Length != Program.Slots.Length)
                throw new ArgumentException("Нужны двенадцать иконок 40 и 28 пикселей.");

            using (FileStream fs = File.Create(path))
            using (BinaryWriter w = new BinaryWriter(fs))
            {
                w.Write(Encoding.ASCII.GetBytes("EL89ICON"));
                w.Write((ushort)1);
                w.Write((ushort)1);
                WriteField(w, id, 32);
                WriteField(w, name, 96);
                WriteField(w, version, 16);
                w.Write((ushort)(Program.Slots.Length * 2));
                w.Write((ushort)0);

                for (int i = 0; i < Program.Slots.Length; i++)
                {
                    for (int sizeIndex = 0; sizeIndex < 2; sizeIndex++)
                    {
                        int size = sizeIndex == 0 ? 40 : 28;
                        Image image = sizeIndex == 0 ? icons40[i] : icons28[i];
                        byte[] raw = ImageSizing.Encode565A8(image);

                        w.Write(Fixed(Encoding.UTF8.GetBytes(Program.Slots[i].Key), 48));
                        w.Write((ushort)size);
                        w.Write((ushort)size);
                        w.Write((byte)1);
                        w.Write((byte)0);
                        w.Write((ushort)0);
                        w.Write((uint)raw.Length);
                        w.Write((uint)0);
                        w.Write(raw);
                        int pad = (-raw.Length) & 3;
                        if (pad != 0)
                            w.Write(new byte[pad]);
                    }
                }
            }
        }

        public static void WriteDefault(string path)
        {
            Image[] icons40 = new Image[Program.Slots.Length];
            Image[] icons28 = new Image[Program.Slots.Length];
            try
            {
                for (int i = 0; i < Program.Slots.Length; i++)
                {
                    icons40[i] = Image.FromStream(
                        Assembly.GetExecutingAssembly().GetManifestResourceStream(
                            "EL89IconPackTool." + Base40[i]));
                    icons28[i] = Image.FromStream(
                        Assembly.GetExecutingAssembly().GetManifestResourceStream(
                            "EL89IconPackTool." + Base28[i]));
                }
                Write(path, "el89.s40base", "S40v3", "1.0", icons40, icons28);
            }
            finally
            {
                for (int i = 0; i < icons40.Length; i++)
                {
                    if (icons40[i] != null) icons40[i].Dispose();
                    if (icons28[i] != null) icons28[i].Dispose();
                }
            }
        }
    }

    internal sealed class MainForm : Form
    {
        private readonly Image[] icons40 = new Image[Program.Slots.Length];
        private readonly Image[] icons28 = new Image[Program.Slots.Length];
        private readonly Image[] base40 = new Image[Program.Slots.Length];
        private readonly Image[] base28 = new Image[Program.Slots.Length];
        private readonly PictureBox[] preview40 = new PictureBox[Program.Slots.Length];
        private readonly PictureBox[] preview28 = new PictureBox[Program.Slots.Length];
        private readonly TextBox idBox;
        private readonly TextBox nameBox;
        private readonly TextBox versionBox;
        private readonly Label status;

        public MainForm()
        {
            Text = "EL89 Icon Pack Tool";
            StartPosition = FormStartPosition.CenterScreen;
            ClientSize = new Size(780, 675);
            MinimumSize = new Size(660, 560);
            Font = new Font("Segoe UI", 9f);
            AutoScaleMode = AutoScaleMode.Dpi;

            Label title = new Label();
            title.Text = "Сборщик наборов значков главного меню";
            title.Font = new Font("Segoe UI", 14f, FontStyle.Bold);
            title.AutoSize = true;
            title.Location = new Point(14, 10);
            Controls.Add(title);

            Label baseNote = new Label();
            baseNote.Text = "Базовый набор: S40v3, 12 иконок. 48×48 и больше автоматически\n" +
                            "подгоняется под 40×40 и 28×28; фон PNG сохраняется.";
            baseNote.AutoSize = true;
            baseNote.Location = new Point(16, 42);
            Controls.Add(baseNote);

            Label idLabel = new Label();
            idLabel.Text = "ID:";
            idLabel.AutoSize = true;
            idLabel.Location = new Point(16, 90);
            Controls.Add(idLabel);
            idBox = new TextBox();
            idBox.Text = "el89.custom";
            idBox.Location = new Point(58, 86);
            idBox.Width = 180;
            Controls.Add(idBox);

            Label nameLabel = new Label();
            nameLabel.Text = "Название:";
            nameLabel.AutoSize = true;
            nameLabel.Location = new Point(252, 90);
            Controls.Add(nameLabel);
            nameBox = new TextBox();
            nameBox.Text = "Мой набор значков";
            nameBox.Location = new Point(330, 86);
            nameBox.Width = 210;
            Controls.Add(nameBox);

            Label verLabel = new Label();
            verLabel.Text = "Версия:";
            verLabel.AutoSize = true;
            verLabel.Location = new Point(552, 90);
            Controls.Add(verLabel);
            versionBox = new TextBox();
            versionBox.Text = "1.0";
            versionBox.Location = new Point(614, 86);
            versionBox.Width = 60;
            Controls.Add(versionBox);

            FlowLayoutPanel grid = new FlowLayoutPanel();
            grid.Location = new Point(12, 122);
            grid.Size = new Size(756, 452);
            grid.AutoScroll = true;
            grid.WrapContents = true;
            grid.Padding = new Padding(2);
            Controls.Add(grid);

            for (int i = 0; i < Program.Slots.Length; i++)
                grid.Controls.Add(BuildSlotCard(i));

            Button save = new Button();
            save.Text = "Сохранить .el89icons…";
            save.Location = new Point(16, 590);
            save.Width = 190;
            save.Height = 32;
            save.Click += SaveClick;
            Controls.Add(save);

            Button reset = new Button();
            reset.Text = "Вернуть все S40";
            reset.Location = new Point(216, 590);
            reset.Width = 150;
            reset.Height = 32;
            reset.Click += delegate { ResetAll(); };
            Controls.Add(reset);

            status = new Label();
            status.AutoSize = true;
            status.Location = new Point(380, 597);
            status.Text = "Установка: Настройки → Экран → Иконки → Установить набор значков.";
            Controls.Add(status);

            for (int i = 0; i < Program.Slots.Length; i++)
            {
                base40[i] = BaseArt.Icon40(i);
                base28[i] = BaseArt.Icon28(i);
            }
            LoadBase();
        }

        private Panel BuildSlotCard(int index)
        {
            Panel card = new Panel();
            card.BorderStyle = BorderStyle.FixedSingle;
            card.Size = new Size(238, 98);
            card.Margin = new Padding(4);

            Label label = new Label();
            label.Text = string.Format("{0}. {1}", index + 1, Program.Slots[index].Label);
            label.AutoSize = true;
            label.Location = new Point(8, 6);
            card.Controls.Add(label);

            PictureBox p40 = new PictureBox();
            p40.Location = new Point(8, 28);
            p40.Size = new Size(40, 40);
            p40.SizeMode = PictureBoxSizeMode.Zoom;
            p40.AllowDrop = true;
            p40.DragEnter += delegate(object sender, DragEventArgs e) {
                e.Effect = e.Data.GetDataPresent(DataFormats.FileDrop) ? DragDropEffects.Copy : DragDropEffects.None;
            };
            p40.DragDrop += delegate(object sender, DragEventArgs e) {
                string[] files = e.Data.GetData(DataFormats.FileDrop) as string[];
                if (files != null && files.Length > 0) SetSlotFromFile(index, files[0]);
            };
            card.Controls.Add(p40);
            preview40[index] = p40;

            PictureBox p28 = new PictureBox();
            p28.Location = new Point(54, 36);
            p28.Size = new Size(28, 28);
            p28.SizeMode = PictureBoxSizeMode.Zoom;
            card.Controls.Add(p28);
            preview28[index] = p28;

            Button replace = new Button();
            replace.Text = "Заменить…";
            replace.Location = new Point(92, 24);
            replace.Size = new Size(128, 28);
            replace.Click += delegate { PickFile(index); };
            card.Controls.Add(replace);

            Button baseButton = new Button();
            baseButton.Text = "S40";
            baseButton.Location = new Point(92, 58);
            baseButton.Size = new Size(128, 26);
            baseButton.Click += delegate { ResetSlot(index); };
            card.Controls.Add(baseButton);

            return card;
        }

        private void LoadBase()
        {
            for (int i = 0; i < Program.Slots.Length; i++)
            {
                if (icons40[i] != null && !ReferenceEquals(icons40[i], base40[i]))
                    icons40[i].Dispose();
                if (icons28[i] != null && !ReferenceEquals(icons28[i], base28[i]))
                    icons28[i].Dispose();
                SetSlotImages(i, base40[i], base28[i]);
            }
        }

        private void SetSlotImages(int index, Image large, Image small)
        {
            icons40[index] = large;
            icons28[index] = small;
            preview40[index].Image = large;
            preview28[index].Image = small;
        }

        private void ResetSlot(int index)
        {
            if (icons40[index] != null && !ReferenceEquals(icons40[index], base40[index]))
                icons40[index].Dispose();
            if (icons28[index] != null && !ReferenceEquals(icons28[index], base28[index]))
                icons28[index].Dispose();
            SetSlotImages(index, base40[index], base28[index]);
        }

        private void ResetAll()
        {
            LoadBase();
            status.Text = "Все слоты снова S40.";
        }

        private void PickFile(int index)
        {
            using (OpenFileDialog dialog = new OpenFileDialog())
            {
                dialog.Title = "Иконка: " + Program.Slots[index].Label;
                dialog.Filter = "Изображения (*.png;*.jpg;*.jpeg;*.bmp;*.gif)|*.png;*.jpg;*.jpeg;*.bmp;*.gif|Все файлы (*.*)|*.*";
                if (dialog.ShowDialog(this) == DialogResult.OK)
                    SetSlotFromFile(index, dialog.FileName);
            }
        }

        private void SetSlotFromFile(int index, string path)
        {
            try
            {
                using (Image source = Image.FromFile(path))
                {
                    Image large = ImageSizing.MakeSize(source, 40);
                    Image small = ImageSizing.MakeSize(source, 28);
                    SetSlotImages(index, large, small);
                }
                status.Text = "Заменено: " + Program.Slots[index].Label;
            }
            catch (Exception ex)
            {
                MessageBox.Show(this, "Не удалось открыть картинку:\n" + ex.Message,
                    "EL89 Icon Pack Tool", MessageBoxButtons.OK, MessageBoxIcon.Warning);
            }
        }

        private void SaveClick(object sender, EventArgs e)
        {
            string id = PackWriter.NormalizeId(idBox.Text);
            if (!PackWriter.ValidId(id))
            {
                MessageBox.Show(this,
                    "ID должен быть вида el89.имя (строчная латиница, цифры, . _ -; до 31 символа).",
                    "EL89 Icon Pack Tool", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                return;
            }
            string name = nameBox.Text.Trim();
            string version = versionBox.Text.Trim();
            if (name.Length == 0)
            {
                MessageBox.Show(this, "Введите название набора.", "EL89 Icon Pack Tool",
                    MessageBoxButtons.OK, MessageBoxIcon.Warning);
                return;
            }
            if (version.Length == 0)
                version = "1.0";

            using (SaveFileDialog dialog = new SaveFileDialog())
            {
                dialog.Title = "Сохранить набор значков";
                dialog.Filter = "EL89 icon pack (*.el89icons)|*.el89icons|Все файлы (*.*)|*.*";
                dialog.FileName = id + ".el89icons";
                if (dialog.ShowDialog(this) != DialogResult.OK)
                    return;
                try
                {
                    PackWriter.Write(dialog.FileName, id, name, version, icons40, icons28);
                    status.Text = "Сохранено: " + Path.GetFileName(dialog.FileName);
                    MessageBox.Show(this,
                        "Пакет сохранён:\n" + dialog.FileName +
                        "\n\nСкопируйте его на карту и установите:\n" +
                        "Настройки → Экран → Иконки → Установить набор значков.\n" +
                        "Затем выберите набор в Настройки главного меню → Набор значков.",
                        "EL89 Icon Pack Tool", MessageBoxButtons.OK, MessageBoxIcon.Information);
                }
                catch (Exception ex)
                {
                    MessageBox.Show(this, "Не удалось сохранить пакет:\n" + ex.Message,
                        "EL89 Icon Pack Tool", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                }
            }
        }
    }
}
