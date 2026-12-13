using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Windows.Forms;
using Microsoft.Win32.SafeHandles;

namespace MashedNetplaySetup
{
    static class Program
    {
        const string StockHash = "d52ca4a5995875b6d052707188e2c6d065f41766";
        const string Receipt = "mflng/netplay-install-v1.txt";
        const string CurrentVersion = "unified";
        const string ShowResult = "--show-result";
        const int SharingViolation = 32;
        const int LockViolation = 33;

        sealed class PatchInUseException : IOException
        {
            public PatchInUseException(string path)
                : base("Close all Mashed Netplay game windows and the room tool, then retry."
                    + Environment.NewLine + "A program is using " + Path.GetFileName(path) + ".")
            {
            }
        }

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true, ExactSpelling = true)]
        static extern SafeFileHandle CreateFileW(string path, uint access, FileShare share,
            IntPtr security, FileMode mode, uint flags, IntPtr template);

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
                string root;
                if (chooseOptions)
                {
                    var action = MessageBox.Show(
                        "Choose Yes to install the Mashed Netplay patch, or No to uninstall it.",
                        "Mashed Netplay Setup", MessageBoxButtons.YesNoCancel, MessageBoxIcon.Question);
                    if (action == DialogResult.Cancel)
                        return 0;
                    install = action == DialogResult.Yes;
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
                        throw new ArgumentException("Run without arguments or use --install or --uninstall followed by the game directory.");
                    install = args[0] != "--uninstall";
                    switch (args[0])
                    {
                        case "--install": break;
                        case "--uninstall": break;
                        default: throw new ArgumentException("Unknown setup option.");
                    }
                    root = args[1];
                }
                root = Path.GetFullPath(root);
                string message;
                while (true)
                {
                    try
                    {
                        using (var data = Assembly.GetExecutingAssembly().GetManifestResourceStream("MashedNetplayPayload"))
                        using (var zip = new ZipArchive(data, ZipArchiveMode.Read))
                        {
                            message = install ? Install(root, ReadPayload(zip)) : Uninstall(root, zip);
                        }
                        break;
                    }
                    catch (PatchInUseException error)
                    {
                        if (!interactive)
                            throw;
                        var retry = MessageBox.Show(error.Message, "Mashed Netplay Setup",
                            MessageBoxButtons.RetryCancel, MessageBoxIcon.Warning);
                        if (retry != DialogResult.Retry)
                            return 0;
                    }
                    catch (UnauthorizedAccessException error)
                    {
                        if (!IsAdministrator())
                        {
                            if (chooseOptions)
                                return RestartAsAdministrator(install ? "--install" : "--uninstall", root);
                            if (!interactive)
                                throw new UnauthorizedAccessException(
                                    "Windows denied access. Run setup as administrator or select a writable game folder."
                                    + Environment.NewLine + error.Message, error);
                        }
                        throw;
                    }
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

        static Dictionary<string, ZipArchiveEntry> ReadPayload(ZipArchive zip)
        {
            return zip.Entries
                .Where(entry => entry.FullName.StartsWith("common/", StringComparison.Ordinal)
                    || entry.FullName.StartsWith(CurrentVersion + "/", StringComparison.Ordinal))
                .ToDictionary(entry => entry.FullName.Substring(entry.FullName.IndexOf('/') + 1),
                              StringComparer.OrdinalIgnoreCase);
        }

        static string Install(string root, IDictionary<string, ZipArchiveEntry> files)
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
                    writer.WriteLine(CurrentVersion);
                    foreach (var name in pending)
                        writer.WriteLine(DigestEntry(files[name]) + "\t" + name);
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
            return "Installed Mashed Netplay for two to four drivers (" + pending.Count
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
            if (lines.Length == 0 || (lines[0] != CurrentVersion && lines[0] != "v18" && lines[0] != "v19"))
                throw new IOException("Use the installer that originally installed this version.");
            var variant = lines[0];
            var files = ReadPayload(zip);
            var entries = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            foreach (var line in lines.Skip(1))
            {
                var fields = line.Split('\t');
                var name = fields[fields.Length - 1];
                var digest = fields.Length == 2 ? fields[0] : null;
                if (fields.Length > 2 || !files.ContainsKey(name) || entries.ContainsKey(name)
                    || (digest != null && (digest.Length != 64 || !digest.All(c =>
                        (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))))
                    throw new IOException("Use the installer for this patch version. The receipt contains invalid entries.");
                entries.Add(name, digest);
            }
            foreach (var name in entries.Keys.Where(name => name.EndsWith(".exe", StringComparison.OrdinalIgnoreCase)))
                CheckRunningProgram(Resolve(root, name));

            var retained = new List<string>();
            var removable = new List<string>();
            foreach (var record in entries)
            {
                var name = record.Key;
                var path = Resolve(root, name);
                if (!File.Exists(path))
                    continue;
                // Older previews recorded paths only. New receipts identify the
                // installed bytes even when a later setup has a different payload.
                var expected = record.Value ?? DigestEntry(files[name]);
                if (DigestForRemoval(path) != expected)
                {
                    retained.Add(record.Value == null ? name : record.Value + "\t" + name);
                    continue;
                }
                removable.Add(path);
            }

            foreach (var path in removable)
                CheckDeleteAccess(path);
            CheckDeleteAccess(receipt);
            if (retained.Count != 0)
            {
                // Confirm the receipt can be updated before removing any registered file.
                using (var stream = new FileStream(receipt, FileMode.Open, FileAccess.Write, FileShare.Read)) { }
            }
            foreach (var path in removable)
                DeletePatchFile(path);
            var removed = removable.Count;
            if (retained.Count == 0)
                DeletePatchFile(receipt);
            else
                File.WriteAllLines(receipt, new[] { variant }.Concat(retained));
            if (retained.Count != 0)
                return "Removal is incomplete. Removed " + removed + " patch files and preserved "
                    + retained.Count + " files that differ from this installation's recorded version."
                    + Environment.NewLine + "Installation remains blocked while these files are registered."
                    + Environment.NewLine + "For an older preview, run the setup that originally installed it."
                    + Environment.NewLine + string.Join(Environment.NewLine,
                        retained.Select(line => line.Substring(line.IndexOf('\t') + 1)));
            return "Removed " + removed + " patch files. Mashed Netplay can now be installed again.";
        }

        static void CheckRunningProgram(string path)
        {
            foreach (var process in Process.GetProcessesByName(Path.GetFileNameWithoutExtension(path)))
            {
                using (process)
                {
                    string running;
                    try { running = process.MainModule.FileName; }
                    catch (Win32Exception) { continue; }
                    catch (InvalidOperationException) { continue; }
                    if (String.Equals(running, path, StringComparison.OrdinalIgnoreCase))
                        throw new PatchInUseException(path);
                }
            }
        }

        static bool IsSharingError(int error)
        {
            var code = error & 0xffff;
            return code == SharingViolation || code == LockViolation;
        }

        static string DigestForRemoval(string path)
        {
            try { return DigestFile(path); }
            catch (IOException error)
            {
                if (IsSharingError(error.HResult))
                    throw new PatchInUseException(path);
                throw;
            }
        }

        static void CheckDeleteAccess(string path)
        {
            const uint Delete = 0x10000;
            const int AccessDenied = 5;
            using (var handle = CreateFileW(path, Delete, FileShare.ReadWrite | FileShare.Delete,
                IntPtr.Zero, FileMode.Open, 0, IntPtr.Zero))
            {
                if (!handle.IsInvalid)
                    return;
                var error = Marshal.GetLastWin32Error();
                if (IsSharingError(error))
                    throw new PatchInUseException(path);
                if (error == AccessDenied)
                    throw new UnauthorizedAccessException("Windows denied permission to remove " + path + ".");
                throw new IOException(new Win32Exception(error).Message + " " + path);
            }
        }

        static void DeletePatchFile(string path)
        {
            try { File.Delete(path); }
            catch (IOException error)
            {
                if (IsSharingError(error.HResult))
                    throw new PatchInUseException(path);
                throw;
            }
            catch (UnauthorizedAccessException)
            {
                if (path.EndsWith(".exe", StringComparison.OrdinalIgnoreCase))
                    CheckRunningProgram(path);
                throw;
            }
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
