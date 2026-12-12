using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Security.Cryptography;
using System.Windows.Forms;

namespace MashedNetplaySetup
{
    static class Program
    {
        const string StockHash = "d52ca4a5995875b6d052707188e2c6d065f41766";
        const string Receipt = "mflng/netplay-install-v1.txt";
        const string ShowResult = "--show-result";

        [STAThread]
        static int Main(string[] args)
        {
            var chooseOptions = args.Length == 0;
            var interactive = chooseOptions || (args.Length == 3 && args[2] == ShowResult);
            try
            {
                if (interactive)
                    Application.EnableVisualStyles();
                bool install;
                string variant = null;
                string root;
                if (chooseOptions)
                {
                    var action = MessageBox.Show(
                        "Choose Yes to install the Mashed Netplay patch, or No to uninstall it.",
                        "Mashed Netplay Setup", MessageBoxButtons.YesNoCancel, MessageBoxIcon.Question);
                    if (action == DialogResult.Cancel)
                        return 0;
                    install = action == DialogResult.Yes;
                    if (install && (variant = ChooseVariant()) == null)
                        return 0;
                    using (var folder = new FolderBrowserDialog {
                        Description = "Select the folder with your original Mashed: Fully Loaded MFL.exe",
                        ShowNewFolderButton = false,
                        SelectedPath = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86),
                                                    @"Empire Interactive\Mashed Fully Loaded"),
                    })
                    {
                        if (folder.ShowDialog() != DialogResult.OK)
                            return 0;
                        root = folder.SelectedPath;
                    }
                }
                else
                {
                    if (!interactive && args.Length != 2)
                        throw new ArgumentException("Run without arguments or use --install-v18, --install-v19 or --uninstall followed by the game directory.");
                    install = args[0] != "--uninstall";
                    switch (args[0])
                    {
                        case "--install":
                        case "--install-v18": variant = "v18"; break;
                        case "--install-v19": variant = "v19"; break;
                        case "--uninstall": break;
                        default: throw new ArgumentException("Unknown setup option.");
                    }
                    root = args[1];
                }
                root = Path.GetFullPath(root);
                string message;
                try
                {
                    using (var data = Assembly.GetExecutingAssembly().GetManifestResourceStream("MashedNetplayPayload"))
                    using (var zip = new ZipArchive(data, ZipArchiveMode.Read))
                    {
                        message = install ? Install(root, variant, ReadPayload(zip, variant)) : Uninstall(root, zip);
                    }
                }
                catch (UnauthorizedAccessException error)
                {
                    if (!IsAdministrator())
                    {
                        if (chooseOptions)
                            return RestartAsAdministrator(install ? "--install-" + variant : "--uninstall", root);
                        if (!interactive)
                            throw new UnauthorizedAccessException(
                                "Windows denied access. Run setup as administrator or select a writable game folder."
                                + Environment.NewLine + error.Message, error);
                    }
                    throw;
                }
                if (interactive)
                    MessageBox.Show(message, "Mashed Netplay Setup", MessageBoxButtons.OK, MessageBoxIcon.Information);
                else
                    Console.WriteLine(message);
                return 0;
            }
            catch (Exception error)
            {
                if (interactive)
                    MessageBox.Show(error.Message, "Mashed Netplay Setup", MessageBoxButtons.OK, MessageBoxIcon.Error);
                else
                    Console.Error.WriteLine(error.Message);
                return 1;
            }
        }

        static bool IsAdministrator()
        {
            using (var identity = System.Security.Principal.WindowsIdentity.GetCurrent())
            {
                var principal = new System.Security.Principal.WindowsPrincipal(identity);
                return principal.IsInRole(System.Security.Principal.WindowsBuiltInRole.Administrator);
            }
        }

        static int RestartAsAdministrator(string command, string root)
        {
            var exe = Application.ExecutablePath;
            // Windows command-line parsing treats backslashes before the closing quote as escapes.
            var trailingSlashes = root.Length - root.TrimEnd('\\').Length;
            var start = new ProcessStartInfo(exe,
                command + " \"" + root + new string('\\', trailingSlashes) + "\" " + ShowResult) {
                UseShellExecute = true, Verb = "runas", WorkingDirectory = Path.GetDirectoryName(exe),
            };
            try
            {
                using (var child = Process.Start(start))
                {
                    child.WaitForExit();
                    return child.ExitCode;
                }
            }
            catch (Win32Exception error)
            {
                const int ErrorCancelled = 1223;
                if (error.NativeErrorCode != ErrorCancelled)
                    throw;
                return 0;
            }
        }

        static string ChooseVariant()
        {
            using (var dialog = new Form {
                Text = "Choose a Mashed Netplay version", StartPosition = FormStartPosition.CenterScreen,
                FormBorderStyle = FormBorderStyle.FixedDialog, MinimizeBox = false, MaximizeBox = false,
                AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink,
            })
            {
                var buttons = new FlowLayoutPanel { AutoSize = true, Padding = new Padding(12), WrapContents = false };
                var legacy = new Button { Text = "v18 (2 drivers)", AutoSize = true, DialogResult = DialogResult.Yes };
                var group = new Button { Text = "v19 (3 or 4 drivers)", AutoSize = true, DialogResult = DialogResult.No };
                var cancel = new Button { Text = "Cancel", AutoSize = true, DialogResult = DialogResult.Cancel };
                buttons.Controls.AddRange(new Control[] { legacy, group, cancel });
                dialog.Controls.Add(buttons);
                dialog.CancelButton = cancel;
                switch (dialog.ShowDialog())
                {
                    case DialogResult.Yes: return "v18";
                    case DialogResult.No: return "v19";
                    default: return null;
                }
            }
        }

        static Dictionary<string, ZipArchiveEntry> ReadPayload(ZipArchive zip, string variant)
        {
            return zip.Entries
                .Where(entry => entry.FullName.StartsWith("common/", StringComparison.Ordinal)
                    || entry.FullName.StartsWith(variant + "/", StringComparison.Ordinal))
                .ToDictionary(entry => entry.FullName.Substring(entry.FullName.IndexOf('/') + 1),
                              StringComparer.OrdinalIgnoreCase);
        }

        static string Install(string root, string variant, IDictionary<string, ZipArchiveEntry> files)
        {
            ValidateRoot(root);
            var receipt = Resolve(root, Receipt);
            if (File.Exists(receipt))
                throw new IOException("A Mashed Netplay patch is already installed. Uninstall it first.");
            var pending = new List<string>();
            foreach (var file in files)
            {
                var path = Resolve(root, file.Key);
                if (!File.Exists(path))
                    pending.Add(file.Key);
                else if (DigestFile(path) != DigestEntry(file.Value))
                    throw new IOException("An existing file differs from the patch. No files were changed. " + file.Key);
            }
            var created = new List<string>();
            try
            {
                foreach (var name in pending)
                {
                    var path = Resolve(root, name);
                    Directory.CreateDirectory(Path.GetDirectoryName(path));
                    using (var output = new FileStream(path, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                    {
                        created.Add(path);
                        using (var source = files[name].Open())
                            source.CopyTo(output);
                    }
                }
                using (var output = new FileStream(receipt, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                using (var writer = new StreamWriter(output))
                {
                    created.Add(receipt);
                    writer.WriteLine(variant);
                    foreach (var name in pending)
                        writer.WriteLine(name);
                }
            }
            catch
            {
                foreach (var path in created.AsEnumerable().Reverse())
                {
                    try { File.Delete(path); }
                    catch (IOException) { }
                    catch (UnauthorizedAccessException) { }
                }
                throw;
            }
            return "Installed Mashed Netplay " + variant + " (" + pending.Count
                + " files). Open MFLng.netplay.exe in the selected folder and choose Online Multiplayer.";
        }

        static string Uninstall(string root, ZipArchive zip)
        {
            ValidateRoot(root);
            var receipt = Resolve(root, Receipt);
            if (!File.Exists(receipt))
                return "The patch is not installed in this folder.";
            if (new FileInfo(receipt).Length > 32768)
                throw new IOException("The installation receipt is invalid.");
            var lines = File.ReadAllLines(receipt);
            if (lines.Length == 0 || (lines[0] != "v18" && lines[0] != "v19"))
                throw new IOException("Use the installer that originally installed this version.");
            var variant = lines[0];
            var files = ReadPayload(zip, variant);
            var entries = lines.Skip(1).ToArray();
            if (entries.Any(name => !files.ContainsKey(name)) ||
                entries.Distinct(StringComparer.OrdinalIgnoreCase).Count() != entries.Length)
                throw new IOException("Use the installer for this patch version. The receipt contains unknown files.");
            var retained = new List<string>();
            var removed = 0;
            foreach (var name in entries)
            {
                var entry = files[name];
                var path = Resolve(root, name);
                if (!File.Exists(path))
                    continue;
                if (DigestFile(path) != DigestEntry(entry))
                {
                    retained.Add(name);
                    continue;
                }
                File.Delete(path);
                ++removed;
            }
            if (retained.Count == 0)
                File.Delete(receipt);
            else
                File.WriteAllLines(receipt, new[] { variant }.Concat(retained));
            return "Removed " + removed + " patch files. Preserved " + retained.Count + " modified files.";
        }

        static void ValidateRoot(string root)
        {
            RejectLink(root);
            var stock = Resolve(root, "MFL.exe");
            if (!File.Exists(stock) || !Directory.Exists(Resolve(root, "TOASTART"))
                || !Directory.Exists(Resolve(root, "toastaudio")))
                throw new IOException("Select a complete Mashed: Fully Loaded PC installation.");
            using (var hash = SHA1.Create())
            using (var stream = File.OpenRead(stock))
                if (Hex(hash.ComputeHash(stream)) != StockHash)
                    throw new IOException("This Mashed executable is outside the supported PC revision.");
        }

        static string Resolve(string root, string name)
        {
            var current = root;
            foreach (var component in name.Split('/'))
            {
                if (component.Length == 0 || component == "." || component == ".." ||
                    component.EndsWith(".") || component.EndsWith(" ") ||
                    component.IndexOfAny(Path.GetInvalidFileNameChars()) >= 0)
                    throw new IOException("Invalid patch path.");
                current = Path.Combine(current, component);
                RejectLink(current);
            }
            return current;
        }

        static void RejectLink(string path)
        {
            try
            {
                if ((File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0)
                    throw new IOException("The selected installation or patch path contains a filesystem link.");
            }
            catch (FileNotFoundException) { }
            catch (DirectoryNotFoundException) { }
        }

        static string DigestFile(string file)
        {
            using (var stream = File.OpenRead(file))
            using (var hash = SHA256.Create())
                return Hex(hash.ComputeHash(stream));
        }

        static string DigestEntry(ZipArchiveEntry entry)
        {
            using (var stream = entry.Open())
            using (var hash = SHA256.Create())
                return Hex(hash.ComputeHash(stream));
        }

        static string Hex(byte[] bytes)
        {
            return BitConverter.ToString(bytes).Replace("-", "").ToLowerInvariant();
        }
    }
}
