using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;
using System.Reflection;
using System.Text;
using System.Windows.Forms;

namespace EL89StatusPackTool
{
    internal static class StatusKeys
    {
        public static readonly string[] Signal = new string[10];
        public static readonly string[] Battery = new string[66];
        public static readonly List<string> All = new List<string>();

        static StatusKeys()
        {
            for (int theme = 0; theme < 2; theme++)
                for (int level = 0; level < 5; level++)
                {
                    string key = "sig." + theme + "." + level;
                    Signal[theme * 5 + level] = key;
                    All.Add(key);
                }
            for (int theme = 0; theme < 2; theme++)
                for (int color = 0; color < 3; color++)
                    for (int level = 0; level < 11; level++)
                    {
                        string key = "bat." + theme + "." + color + "." + level;
                        Battery[(theme * 3 + color) * 11 + level] = key;
                        All.Add(key);
                    }
        }

        public static string SignalKey(int theme, int level)
        {
            return "sig." + theme + "." + level;
        }

        public static string BatteryKey(int theme, int color, int level)
        {
            return "bat." + theme + "." + color + "." + level;
        }
    }

    internal static class Program
    {
        [STAThread]
        private static int Main(string[] args)
        {
            if (args.Length >= 2 && args[0] == "--make-default")
            {
                try
                {
                    StatusPackWriter.WriteDefault(args[1]);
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
            Application.Run(new StatusMainForm());
            return 0;
        }
    }

    internal static class BaseArt
    {
        public static Image Load(string key)
        {
            Assembly asm = Assembly.GetExecutingAssembly();
            using (Stream stream = asm.GetManifestResourceStream("EL89StatusPackTool." + key + ".png"))
            {
                if (stream == null)
                    throw new InvalidOperationException("Нет ресурса " + key);
                using (Image image = Image.FromStream(stream))
                    return new Bitmap(image);
            }
        }
    }

    internal static class ImageSizing
    {
        public static Image Fit(Image source, int width, int height)
        {
            if (source == null)
                throw new ArgumentNullException("source");
            double scale = Math.Min((double)width / source.Width, (double)height / source.Height);
            int w = Math.Max(1, (int)Math.Round(source.Width * scale));
            int h = Math.Max(1, (int)Math.Round(source.Height * scale));
            Bitmap result = new Bitmap(width, height, PixelFormat.Format32bppArgb);
            try
            {
                using (Graphics g = Graphics.FromImage(result))
                {
                    g.Clear(Color.Transparent);
                    g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                    g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                    g.SmoothingMode = SmoothingMode.HighQuality;
                    g.CompositingQuality = CompositingQuality.HighQuality;
                    g.DrawImage(source, new Rectangle((width - w) / 2, (height - h) / 2, w, h));
                }
                return result;
            }
            finally
            {
                // result is returned; no temporary bitmap to dispose here.
            }
        }

        public static byte[] Encode565A8(Image image)
        {
            using (Bitmap bitmap = new Bitmap(image))
            {
                int w = bitmap.Width;
                int h = bitmap.Height;
                byte[] raw = new byte[w * h * 3];
                int p = 0;
                for (int y = 0; y < h; y++)
                    for (int x = 0; x < w; x++)
                    {
                        Color c = bitmap.GetPixel(x, y);
                        ushort v = (ushort)(((c.R >> 3) << 11) | ((c.G >> 2) << 5) | (c.B >> 3));
                        raw[p++] = (byte)(v & 0xff);
                        raw[p++] = (byte)(v >> 8);
                    }
                for (int y = 0; y < h; y++)
                    for (int x = 0; x < w; x++)
                        raw[p++] = bitmap.GetPixel(x, y).A;
                return raw;
            }
        }
    }

    internal static class StatusPackWriter
    {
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
            Dictionary<string, Image> icons)
        {
            id = NormalizeId(id);
            if (!ValidId(id))
                throw new ArgumentException("ID должен быть вида el89.имя (a-z, 0-9, . _ -).");
            if (string.IsNullOrEmpty(name) || Encoding.UTF8.GetByteCount(name) > 95)
                throw new ArgumentException("Название должно быть непустым и не длиннее 95 байт.");
            if (string.IsNullOrEmpty(version) || Encoding.UTF8.GetByteCount(version) > 15)
                throw new ArgumentException("Версия должна быть непустой и не длиннее 15 байт.");

            using (FileStream fs = File.Create(path))
            using (BinaryWriter w = new BinaryWriter(fs))
            {
                w.Write(Encoding.ASCII.GetBytes("EL89ICON"));
                w.Write((ushort)1);
                w.Write((ushort)2);
                WriteField(w, id, 32);
                WriteField(w, name, 96);
                WriteField(w, version, 16);
                w.Write((ushort)StatusKeys.All.Count);
                w.Write((ushort)0);
                foreach (string key in StatusKeys.All)
                {
                    Image image;
                    if (!icons.TryGetValue(key, out image) || image == null)
                        throw new ArgumentException("Нет иконки " + key);
                    byte[] raw = ImageSizing.Encode565A8(image);
                    w.Write(Fixed(Encoding.UTF8.GetBytes(key), 48));
                    w.Write((ushort)image.Width);
                    w.Write((ushort)image.Height);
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

        public static void WriteDefault(string path)
        {
            Dictionary<string, Image> icons = new Dictionary<string, Image>();
            foreach (string key in StatusKeys.All)
                icons[key] = BaseArt.Load(key);
            Write(path, "el89.statusbase", "S40v3", "1.0", icons);
        }
    }

    internal sealed class StatusMainForm : Form
    {
        private readonly Dictionary<string, Image> baseImages = new Dictionary<string, Image>();
        private readonly Dictionary<string, Image> currentImages = new Dictionary<string, Image>();
        private readonly TextBox idBox;
        private readonly TextBox nameBox;
        private readonly TextBox versionBox;
        private readonly ComboBox signalTheme;
        private readonly ComboBox batteryTheme;
        private readonly ComboBox batteryColor;
        private readonly FlowLayoutPanel signalPanel;
        private readonly FlowLayoutPanel batteryPanel;
        private readonly Label status;
        private readonly string[] themeNames = { "Тёмная", "Светлая" };
        private readonly string[] colorNames = { "Обычная", "Низкий заряд (≤20%)", "Критический (≤10%)" };

        public StatusMainForm()
        {
            Text = "EL89 Status Bar Pack Tool";
            StartPosition = FormStartPosition.CenterScreen;
            ClientSize = new Size(820, 700);
            MinimumSize = new Size(700, 600);
            Font = new Font("Segoe UI", 9f);
            AutoScaleMode = AutoScaleMode.Dpi;

            Label title = new Label();
            title.Text = "Сборщик наборов значков статусбара";
            title.Font = new Font("Segoe UI", 14f, FontStyle.Bold);
            title.AutoSize = true;
            title.Location = new Point(14, 10);
            Controls.Add(title);

            Label baseNote = new Label();
            baseNote.Text = "Базовый набор: S40v3. 5 уровней сигнала и 11 уровней заряда,\n" +
                            "тёмная/светлая темы и три цвета батареи. Картинки подгоняются под размер стока.";
            baseNote.AutoSize = true;
            baseNote.Location = new Point(16, 42);
            Controls.Add(baseNote);

            Label idLabel = new Label();
            idLabel.Text = "ID:";
            idLabel.AutoSize = true;
            idLabel.Location = new Point(16, 88);
            Controls.Add(idLabel);
            idBox = new TextBox();
            idBox.Text = "el89.status.custom";
            idBox.Location = new Point(58, 84);
            idBox.Width = 190;
            Controls.Add(idBox);

            Label nameLabel = new Label();
            nameLabel.Text = "Название:";
            nameLabel.AutoSize = true;
            nameLabel.Location = new Point(262, 88);
            Controls.Add(nameLabel);
            nameBox = new TextBox();
            nameBox.Text = "Мой набор статусбара";
            nameBox.Location = new Point(340, 84);
            nameBox.Width = 220;
            Controls.Add(nameBox);

            Label verLabel = new Label();
            verLabel.Text = "Версия:";
            verLabel.AutoSize = true;
            verLabel.Location = new Point(572, 88);
            Controls.Add(verLabel);
            versionBox = new TextBox();
            versionBox.Text = "1.0";
            versionBox.Location = new Point(634, 84);
            versionBox.Width = 60;
            Controls.Add(versionBox);

            TabControl tabs = new TabControl();
            tabs.Location = new Point(12, 120);
            tabs.Size = new Size(796, 520);
            Controls.Add(tabs);

            TabPage signalTab = new TabPage("Сигнал");
            Label sThemeLabel = new Label();
            sThemeLabel.Text = "Тема:";
            sThemeLabel.AutoSize = true;
            sThemeLabel.Location = new Point(12, 14);
            signalTab.Controls.Add(sThemeLabel);
            signalTheme = new ComboBox();
            signalTheme.DropDownStyle = ComboBoxStyle.DropDownList;
            signalTheme.Items.AddRange(themeNames);
            signalTheme.SelectedIndex = 0;
            signalTheme.Location = new Point(64, 10);
            signalTheme.Width = 140;
            signalTheme.SelectedIndexChanged += delegate { RefreshSignal(); };
            signalTab.Controls.Add(signalTheme);
            signalPanel = new FlowLayoutPanel();
            signalPanel.Location = new Point(8, 48);
            signalPanel.Size = new Size(772, 430);
            signalPanel.FlowDirection = FlowDirection.TopDown;
            signalPanel.WrapContents = false;
            signalPanel.AutoScroll = true;
            signalTab.Controls.Add(signalPanel);
            tabs.TabPages.Add(signalTab);

            TabPage batteryTab = new TabPage("Батарея");
            Label bThemeLabel = new Label();
            bThemeLabel.Text = "Тема:";
            bThemeLabel.AutoSize = true;
            bThemeLabel.Location = new Point(12, 14);
            batteryTab.Controls.Add(bThemeLabel);
            batteryTheme = new ComboBox();
            batteryTheme.DropDownStyle = ComboBoxStyle.DropDownList;
            batteryTheme.Items.AddRange(themeNames);
            batteryTheme.SelectedIndex = 0;
            batteryTheme.Location = new Point(64, 10);
            batteryTheme.Width = 140;
            batteryTheme.SelectedIndexChanged += delegate { RefreshBattery(); };
            batteryTab.Controls.Add(batteryTheme);
            Label bColorLabel = new Label();
            bColorLabel.Text = "Цвет:";
            bColorLabel.AutoSize = true;
            bColorLabel.Location = new Point(236, 14);
            batteryTab.Controls.Add(bColorLabel);
            batteryColor = new ComboBox();
            batteryColor.DropDownStyle = ComboBoxStyle.DropDownList;
            batteryColor.Items.AddRange(colorNames);
            batteryColor.SelectedIndex = 0;
            batteryColor.Location = new Point(284, 10);
            batteryColor.Width = 200;
            batteryColor.SelectedIndexChanged += delegate { RefreshBattery(); };
            batteryTab.Controls.Add(batteryColor);
            batteryPanel = new FlowLayoutPanel();
            batteryPanel.Location = new Point(8, 48);
            batteryPanel.Size = new Size(772, 430);
            batteryPanel.FlowDirection = FlowDirection.TopDown;
            batteryPanel.WrapContents = false;
            batteryPanel.AutoScroll = true;
            batteryTab.Controls.Add(batteryPanel);
            tabs.TabPages.Add(batteryTab);

            Button save = new Button();
            save.Text = "Сохранить .el89icons…";
            save.Location = new Point(16, 650);
            save.Width = 190;
            save.Height = 32;
            save.Click += SaveClick;
            Controls.Add(save);

            Button reset = new Button();
            reset.Text = "Вернуть все S40";
            reset.Location = new Point(216, 650);
            reset.Width = 150;
            reset.Height = 32;
            reset.Click += delegate { ResetAll(); };
            Controls.Add(reset);

            status = new Label();
            status.AutoSize = true;
            status.Location = new Point(380, 656);
            status.Text = "Установка: Настройки → Экран → Строка состояния → Набор иконок → Установить набор значков.";
            Controls.Add(status);

            LoadBase();
            RefreshSignal();
            RefreshBattery();
        }

        private void LoadBase()
        {
            foreach (string key in StatusKeys.All)
            {
                baseImages[key] = BaseArt.Load(key);
                currentImages[key] = baseImages[key];
            }
        }

        private void RefreshSignal()
        {
            int theme = signalTheme.SelectedIndex < 0 ? 0 : signalTheme.SelectedIndex;
            signalPanel.Controls.Clear();
            for (int level = 0; level < 5; level++)
                AddRow(signalPanel, StatusKeys.SignalKey(theme, level),
                    "Сигнал · " + themeNames[theme] + " · уровень " + level, 96, 40, RefreshSignal);
        }

        private void RefreshBattery()
        {
            int theme = batteryTheme.SelectedIndex < 0 ? 0 : batteryTheme.SelectedIndex;
            int color = batteryColor.SelectedIndex < 0 ? 0 : batteryColor.SelectedIndex;
            batteryPanel.Controls.Clear();
            for (int level = 0; level < 11; level++)
                AddRow(batteryPanel, StatusKeys.BatteryKey(theme, color, level),
                    "Батарея · " + themeNames[theme] + " · " + colorNames[color] +
                    " · " + (level * 10) + "%", 78, 34, RefreshBattery);
        }

        private void AddRow(FlowLayoutPanel parent, string key, string labelText,
            int previewWidth, int previewHeight, Action refresh)
        {
            Panel row = new Panel();
            row.Size = new Size(740, 48);
            row.Margin = new Padding(0, 2, 0, 2);

            Label label = new Label();
            label.Text = labelText;
            label.AutoSize = false;
            label.TextAlign = ContentAlignment.MiddleLeft;
            label.Location = new Point(4, 12);
            label.Size = new Size(300, 24);
            row.Controls.Add(label);

            PictureBox preview = new PictureBox();
            preview.Location = new Point(310, 4);
            preview.Size = new Size(previewWidth, previewHeight);
            preview.SizeMode = PictureBoxSizeMode.Zoom;
            preview.Image = currentImages[key];
            row.Controls.Add(preview);

            Button replace = new Button();
            replace.Text = "Заменить…";
            replace.Location = new Point(424, 8);
            replace.Size = new Size(110, 30);
            replace.Click += delegate { PickFile(key, refresh); };
            row.Controls.Add(replace);

            Button reset = new Button();
            reset.Text = "S40";
            reset.Location = new Point(544, 8);
            reset.Size = new Size(70, 30);
            reset.Click += delegate { ResetSlot(key); refresh(); };
            row.Controls.Add(reset);

            parent.Controls.Add(row);
        }

        private void PickFile(string key, Action refresh)
        {
            using (OpenFileDialog dialog = new OpenFileDialog())
            {
                dialog.Title = "Иконка статусбара";
                dialog.Filter = "Изображения (*.png;*.jpg;*.jpeg;*.bmp;*.gif)|*.png;*.jpg;*.jpeg;*.bmp;*.gif|Все файлы (*.*)|*.*";
                if (dialog.ShowDialog(this) != DialogResult.OK)
                    return;
                try
                {
                    Image baseline = baseImages[key];
                    using (Image source = Image.FromFile(dialog.FileName))
                    {
                        Image fitted = ImageSizing.Fit(source, baseline.Width, baseline.Height);
                        currentImages[key] = fitted;
                    }
                    status.Text = "Заменено: " + key;
                    refresh();
                }
                catch (Exception ex)
                {
                    MessageBox.Show(this, "Не удалось открыть картинку:\n" + ex.Message,
                        "EL89 Status Bar Pack Tool", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                }
            }
        }

        private void ResetSlot(string key)
        {
            currentImages[key] = baseImages[key];
        }

        private void ResetAll()
        {
            foreach (string key in StatusKeys.All)
                currentImages[key] = baseImages[key];
            RefreshSignal();
            RefreshBattery();
            status.Text = "Все слоты снова S40.";
        }

        private void SaveClick(object sender, EventArgs e)
        {
            string id = StatusPackWriter.NormalizeId(idBox.Text);
            if (!StatusPackWriter.ValidId(id))
            {
                MessageBox.Show(this,
                    "ID должен быть вида el89.имя (строчная латиница, цифры, . _ -; до 31 символа).",
                    "EL89 Status Bar Pack Tool", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                return;
            }
            string name = nameBox.Text.Trim();
            string version = versionBox.Text.Trim();
            if (name.Length == 0)
            {
                MessageBox.Show(this, "Введите название набора.", "EL89 Status Bar Pack Tool",
                    MessageBoxButtons.OK, MessageBoxIcon.Warning);
                return;
            }
            if (version.Length == 0)
                version = "1.0";

            using (SaveFileDialog dialog = new SaveFileDialog())
            {
                dialog.Title = "Сохранить набор значков статусбара";
                dialog.Filter = "EL89 icon pack (*.el89icons)|*.el89icons|Все файлы (*.*)|*.*";
                dialog.FileName = id + ".el89icons";
                if (dialog.ShowDialog(this) != DialogResult.OK)
                    return;
                try
                {
                    StatusPackWriter.Write(dialog.FileName, id, name, version, currentImages);
                    status.Text = "Сохранено: " + Path.GetFileName(dialog.FileName);
                    MessageBox.Show(this,
                        "Пакет сохранён:\n" + dialog.FileName +
                        "\n\nСкопируйте его на карту и установите:\n" +
                        "Настройки → Экран → Строка состояния → Набор иконок → Установить набор значков.",
                        "EL89 Status Bar Pack Tool", MessageBoxButtons.OK, MessageBoxIcon.Information);
                }
                catch (Exception ex)
                {
                    MessageBox.Show(this, "Не удалось сохранить пакет:\n" + ex.Message,
                        "EL89 Status Bar Pack Tool", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                }
            }
        }
    }
}
