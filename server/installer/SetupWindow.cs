
using System;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace MashedNetplaySetup
{
    sealed class SetupWindow : Form
    {
        const string Upstream = "https://github.com/mashed-reverse-engineering/MFL-recomp";
        static readonly Color Page = Color.FromArgb(242, 246, 247);
        static readonly Color Ink = Color.FromArgb(23, 43, 56);
        static readonly Color Muted = Color.FromArgb(66, 88, 101);
        static readonly Color Accent = Color.FromArgb(24, 87, 107);
        static readonly Color Error = Color.FromArgb(135, 39, 30);

        [DllImport("shell32.dll", CharSet = CharSet.Unicode, ExactSpelling = true)]
        static extern uint ExtractIconExW(string file, int index, IntPtr large, IntPtr small, uint count);

        readonly TextBox folder;
        readonly Label folderState;
        readonly PictureBox gameIcon;
        readonly TextBox feedback;
        readonly Button browse;
        readonly Button install;
        readonly Button uninstall;
        readonly Icon setupIcon;
        string previewedExecutable;
        bool busy;

        public SetupWindow()
        {
            Text = "Mashed Netplay Setup";
            AutoScaleDimensions = new SizeF(96F, 96F);
            AutoScaleMode = AutoScaleMode.Dpi;
            ClientSize = new Size(760, 514);
            BackColor = Page;
            ForeColor = Ink;
            Font = new Font("Segoe UI", 10F);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            StartPosition = FormStartPosition.CenterScreen;
            MaximizeBox = false;
            setupIcon = Icon.ExtractAssociatedIcon(Assembly.GetExecutingAssembly().Location);
            Icon = setupIcon;

            var banner = new Banner { Bounds = new Rectangle(0, 0, 760, 169), TabStop = false };
            var title = Heading("Mashed Netplay", 30F);
            title.ForeColor = Color.White;
            title.BackColor = Color.Transparent;
            title.Location = new Point(29, 46);
            banner.Controls.Add(title);
            var byline = new LinkLabel {
                Text = "by Zaferius", AutoSize = true, ForeColor = Color.FromArgb(218, 231, 233),
                LinkColor = Color.FromArgb(177, 227, 244), ActiveLinkColor = Color.White,
                BackColor = Color.Transparent, Location = new Point(33, 110), TabStop = true,
                LinkArea = new LinkArea(3, "Zaferius".Length)
            };
            byline.LinkClicked += delegate { OpenProjectLink("https://github.com/Zaferius"); };
            banner.Controls.Add(byline);
            Controls.Add(banner);

            var fieldLabel = Heading("Game folder", 12F);
            fieldLabel.Location = new Point(31, 190);
            Controls.Add(fieldLabel);

            folder = new TextBox {
                AccessibleName = "Game folder",
                Bounds = new Rectangle(33, 224, 567, 32),
                TabIndex = 0, Font = new Font("Segoe UI", 11F)
            };
            browse = Action("Browse…", 610, 219, 117, false, 1);
            browse.Click += delegate { BrowseFolder(); };
            Controls.Add(folder);
            Controls.Add(browse);

            var selectedGame = new Panel {
                Bounds = new Rectangle(33, 273, 694, 70), BackColor = Color.FromArgb(227, 235, 238)
            };
            gameIcon = new PictureBox {
                Bounds = new Rectangle(15, 16, 36, 36), SizeMode = PictureBoxSizeMode.Zoom,
                AccessibleName = "Game icon", TabStop = false
            };
            var game = Heading("Mashed: Fully Loaded", 11F);
            game.Location = new Point(63, 10);
            folderState = new Label {
                Bounds = new Rectangle(64, 37, 610, 26), ForeColor = Muted, UseMnemonic = false
            };
            selectedGame.Controls.Add(gameIcon);
            selectedGame.Controls.Add(game);
            selectedGame.Controls.Add(folderState);
            Controls.Add(selectedGame);

            feedback = new TextBox {
                Bounds = new Rectangle(33, 356, 694, 69), Multiline = true, ReadOnly = true,
                BorderStyle = BorderStyle.None, BackColor = Page, ForeColor = Muted,
                AccessibleName = "Setup status", TabIndex = 2
            };
            Controls.Add(feedback);
            var divider = new Panel {
                Bounds = new Rectangle(33, 435, 694, 1), BackColor = Color.FromArgb(199, 214, 220),
                TabStop = false
            };
            Controls.Add(divider);

            var credits = new LinkLabel {
                Text = "Powered by MFL-recomp", AutoSize = true, LinkColor = Accent,
                ActiveLinkColor = Ink, VisitedLinkColor = Accent, TabIndex = 3,
                Location = new Point(33, 467)
            };
            credits.LinkClicked += delegate { OpenProjectLink(Upstream); };
            Controls.Add(credits);

            uninstall = Action("Uninstall", 482, 453, 116, false, 4);
            install = Action("Install", 611, 453, 116, true, 5);
            uninstall.Click += async delegate { await RunOperation(false); };
            install.Click += async delegate { await RunOperation(true); };
            Controls.Add(uninstall);
            Controls.Add(install);

            folder.TextChanged += delegate {
                UpdateFolderState();
                ShowFeedback("", false);
            };
            folder.Text = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86),
                                       @"Empire Interactive\Mashed Fully Loaded");
            ActiveControl = folder;
        }

        static Label Heading(string text, float size)
        {
            return new Label {
                AutoSize = true, Text = text,
                Font = new Font("Segoe UI Semibold", size, FontStyle.Bold)
            };
        }

        static Button Action(string text, int x, int y, int width, bool primary, int index)
        {
            var fill = primary ? Accent : Color.White;
            var button = new Button {
                Text = text, Bounds = new Rectangle(x, y, width, 39), TabIndex = index,
                FlatStyle = FlatStyle.Flat, UseVisualStyleBackColor = false,
                BackColor = fill, ForeColor = primary ? Color.White : Ink,
                Font = new Font("Segoe UI Semibold", 10F, FontStyle.Bold)
            };
            button.FlatAppearance.BorderColor = primary ? Accent : Color.FromArgb(161, 182, 191);
            button.FlatAppearance.MouseOverBackColor = primary ? Color.FromArgb(16, 70, 89) : Color.FromArgb(224, 235, 239);
            return button;
        }

        void OpenProjectLink(string url)
        {
            try { Process.Start(new ProcessStartInfo(url) { UseShellExecute = true }); }
            catch (System.ComponentModel.Win32Exception error) { ShowFeedback(error.Message, true); }
        }

        void BrowseFolder()
        {
            using (var dialog = new FolderBrowserDialog {
                Description = "Select the folder that contains MFL.exe.",
                SelectedPath = Directory.Exists(folder.Text) ? folder.Text : "",
                ShowNewFolderButton = false
            })
            {
                if (dialog.ShowDialog(this) == DialogResult.OK)
                    folder.Text = dialog.SelectedPath;
            }
        }

        string FolderPath
        {
            get { return folder.Text.Trim().Trim('"'); }
        }

        void UpdateFolderState()
        {
            var root = FolderPath;
            var executable = "";
            bool valid = false, installed = false;
            try
            {
                if (Directory.Exists(root))
                {
                    executable = Path.Combine(root, "MFL.exe");
                    valid = File.Exists(executable) && Directory.Exists(Path.Combine(root, "TOASTART"))
                        && Directory.Exists(Path.Combine(root, "toastaudio"));
                    installed = valid && Program.PatchInstalled(root);
                }
            }
            catch (ArgumentException) { }

            var iconPath = valid ? executable : "";
            if (previewedExecutable != iconPath)
            {
                previewedExecutable = iconPath;
                Icon stock = null;
                try
                {
                    if (valid)
                    {
                        var path = Path.GetFullPath(executable);
                        var embeddedIcons = ExtractIconExW(path, -1, IntPtr.Zero, IntPtr.Zero, 0);
                        if (embeddedIcons != 0 && embeddedIcons != UInt32.MaxValue)
                            stock = Icon.ExtractAssociatedIcon(path);
                    }
                }
                catch (ArgumentException) { }
                catch (System.ComponentModel.Win32Exception) { }
                var previous = gameIcon.Image;
                using (stock)
                {
                    var icon = stock ?? setupIcon;
                    gameIcon.Image = icon == null ? null : icon.ToBitmap();
                }
                if (previous != null)
                    previous.Dispose();
            }

            folderState.Text = !valid ? "Choose the folder that contains MFL.exe and the game data."
                : installed ? "Netplay is installed in this folder."
                : "Game files found. Ready to install.";
            SetActionEnabled(install, valid && !installed && !busy, true);
            SetActionEnabled(uninstall, installed && !busy, false);
            folder.ReadOnly = busy;
            browse.Enabled = !busy;
        }

        static void SetActionEnabled(Button button, bool enabled, bool primary)
        {
            button.Enabled = enabled;
            button.BackColor = enabled ? (primary ? Accent : Color.White) : Color.FromArgb(229, 237, 240);
            button.FlatAppearance.BorderColor = enabled && primary ? Accent : Color.FromArgb(161, 182, 191);
        }

        async Task RunOperation(bool installing)
        {
            if (busy)
                return;

            busy = true;
            UpdateFolderState();
            ShowFeedback(installing ? "Installing Mashed Netplay…" : "Removing Mashed Netplay…", false);
            try
            {
                var root = Path.GetFullPath(FolderPath);
                var result = await ApplyWithElevation(root, installing);
                if (result != null)
                    ShowFeedback(result, !installing && Program.PatchInstalled(root));
            }
            catch (Exception error)
            {
                ShowFeedback(error.Message, true);
            }
            finally
            {
                busy = false;
                UpdateFolderState();
            }
        }

        async Task<string> ApplyWithElevation(string root, bool installing)
        {
            try
            {
                return await Task.Run(() => Program.ApplyPatch(root, installing));
            }
            catch (UnauthorizedAccessException)
            {
                if (Program.IsAdministrator())
                    throw;
            }

            ShowFeedback("Waiting for Windows administrator approval…", false);
            var exit = await Task.Run(() => Program.RestartAsAdministrator(installing, root));
            if (!exit.HasValue)
            {
                ShowFeedback("Administrator approval was cancelled.", false);
                return null;
            }
            if (exit.Value != 0 || Program.PatchInstalled(root) != installing)
                throw new IOException("The change is incomplete. Check the folder and try again.");
            return installing ? "Installed. Open MFLng.netplay.exe to play."
                : "Mashed Netplay was removed.";
        }

        void ShowFeedback(string message, bool error)
        {
            feedback.ForeColor = error ? Error : Muted;
            var height = TextRenderer.MeasureText(message, feedback.Font,
                new Size(feedback.ClientSize.Width - 8, Int32.MaxValue),
                TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix).Height;
            feedback.ScrollBars = height > feedback.ClientSize.Height - 6 ? ScrollBars.Vertical : ScrollBars.None;
            feedback.Text = message;
            feedback.SelectionStart = 0;
            feedback.ScrollToCaret();
        }

        protected override void OnFormClosing(FormClosingEventArgs e)
        {
            e.Cancel = e.Cancel || busy;
            base.OnFormClosing(e);
        }

        protected override bool ProcessCmdKey(ref Message msg, Keys key)
        {
            if (key == Keys.Escape && !busy)
            {
                Close();
                return true;
            }
            return base.ProcessCmdKey(ref msg, key);
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing)
            {
                if (gameIcon != null && gameIcon.Image != null)
                    gameIcon.Image.Dispose();
                if (setupIcon != null)
                    setupIcon.Dispose();
            }
            base.Dispose(disposing);
        }

        sealed class Banner : Panel
        {
            readonly Image artwork;

            public Banner()
            {
                DoubleBuffered = true;
                artwork = LoadArtwork();
            }

            static Image LoadArtwork()
            {
                var setup = Assembly.GetExecutingAssembly();
                var local = Path.Combine(Path.GetDirectoryName(setup.Location), "setup-wallpaper.jpg");
                try
                {
                    var file = new FileInfo(local);
                    if (file.Exists && file.Length <= 8 * 1024 * 1024)
                    {
                        using (var stream = file.OpenRead())
                        using (var image = Image.FromStream(stream))
                            if (image.Width <= 4096 && image.Height <= 4096)
                                return new Bitmap(image);
                    }
                }
                catch (IOException) { }
                catch (UnauthorizedAccessException) { }
                catch (ArgumentException) { }
                catch (OutOfMemoryException) { } // GDI+ reports some invalid image files this way.

                using (var stream = setup.GetManifestResourceStream("MashedNetplayArtwork"))
                using (var image = Image.FromStream(stream))
                    return new Bitmap(image);
            }

            protected override void OnPaintBackground(PaintEventArgs e)
            {
                if (ClientSize.Width == 0 || ClientSize.Height == 0)
                    return;
                var fullBleed = artwork.Width >= 2.5F * artwork.Height;
                var navy = Color.FromArgb(13, 32, 44);
                e.Graphics.Clear(navy);
                var pictureWidth = fullBleed ? Width : Width * 0.65F;
                var scale = Math.Max(pictureWidth / artwork.Width, (float)Height / artwork.Height);
                var size = new SizeF(artwork.Width * scale, artwork.Height * scale);
                var position = new PointF(Width - size.Width, (Height - size.Height) * (fullBleed ? 0.5F : 0.82F));
                e.Graphics.InterpolationMode = InterpolationMode.HighQualityBicubic;
                e.Graphics.DrawImage(artwork, new RectangleF(position, size));
                if (!fullBleed)
                {
                    var fade = new RectangleF(position.X, 0, pictureWidth * 0.45F, Height);
                    using (var seam = new LinearGradientBrush(fade, navy, Color.FromArgb(0, navy), 0F))
                        e.Graphics.FillRectangle(seam, fade);
                }

                using (var shade = new LinearGradientBrush(ClientRectangle, Color.FromArgb(240, navy),
                                                            Color.FromArgb(0, navy), 0F))
                {
                    shade.Blend = new Blend {
                        Positions = new[] { 0F, 0.37F, 0.85F, 1F },
                        Factors = new[] { 0F, 0.16F, 1F, 1F }
                    };
                    e.Graphics.FillRectangle(shade, ClientRectangle);
                }
            }

            protected override void Dispose(bool disposing)
            {
                if (disposing && artwork != null)
                    artwork.Dispose();
                base.Dispose(disposing);
            }
        }
    }
}
