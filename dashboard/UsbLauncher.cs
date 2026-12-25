// SPDX-License-Identifier: GPL-3.0-only
// Build with build-usb.ps1. No local web service, Python or adjacent files.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Windows.Forms;
using Microsoft.Win32;

[assembly: AssemblyTitle("Mini R1 USB")]
[assembly: AssemblyProduct("elrsFC Mini R1")]
[assembly: AssemblyDescription("USB flight console for the Mini R1")]
[assembly: AssemblyVersion("10.0.0.0")]

internal static class UsbLauncher
{
    private static IEnumerable<string> Browsers()
    {
        string[] roots = {
            Environment.GetEnvironmentVariable("ProgramW6432"),
            Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles),
            Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86),
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData)
        };
        foreach (var relative in new [] { @"Microsoft\Edge\Application\msedge.exe",
                                          @"Google\Chrome\Application\chrome.exe" })
        {
            foreach (var root in roots)
                if (!String.IsNullOrEmpty(root)) yield return Path.Combine(root, relative);

            string file = Path.GetFileName(relative);
            foreach (var hive in new [] { Registry.CurrentUser, Registry.LocalMachine })
            using (var key = hive.OpenSubKey(@"Software\Microsoft\Windows\CurrentVersion\App Paths\" + file))
            {
                string path = key == null ? null : key.GetValue(null) as string;
                if (String.IsNullOrEmpty(path)) continue;
                path = path.Trim('"');
                if (Path.IsPathRooted(path) && !new Uri(path).IsUnc &&
                    String.Equals(Path.GetFileName(path), file, StringComparison.OrdinalIgnoreCase))
                    yield return path;
            }
        }
    }

    private static string LocalPage()
    {
        // Keep a single reusable copy of the static resource in the user's temp folder.
        // Port data and passwords never pass through the launcher.
        byte[] page;
        using (Stream source = Assembly.GetExecutingAssembly().GetManifestResourceStream("MiniR1.html"))
        using (MemoryStream buffer = new MemoryStream())
        {
            source.CopyTo(buffer);
            page = buffer.ToArray();
        }
        string directory = Path.Combine(Path.GetTempPath(), "elrsFC");
        Directory.CreateDirectory(directory);
        string path = Path.Combine(directory, "MiniR1-USB.html");
        if (!File.Exists(path) || !File.ReadAllBytes(path).SequenceEqual(page))
        {
            string staged = Path.Combine(directory, Path.GetRandomFileName());
            try
            {
                File.WriteAllBytes(staged, page);
                if (File.Exists(path)) File.Replace(staged, path, null);
                else File.Move(staged, path);
            }
            finally
            {
                if (File.Exists(staged)) File.Delete(staged);
            }
        }
        return new Uri(path).AbsoluteUri;
    }

    [STAThread]
    private static int Main(string[] args)
    {
        bool check = args.Length == 1 && args[0] == "--check";
        try
        {
            string page = LocalPage();
            string browser = Browsers().FirstOrDefault(File.Exists);
            if (browser == null)
                throw new InvalidOperationException("Install Microsoft Edge or Google Chrome to use USB. The offline page is at " +
                    new Uri(page).LocalPath);
            if (check) return 0;
            Process.Start(new ProcessStartInfo(browser, "--app=\"" + page + "\"")
            {
                UseShellExecute = false,
                WorkingDirectory = Path.GetDirectoryName(browser)
            });
            return 0;
        }
        catch (Exception ex)
        {
            if (!check) MessageBox.Show(ex.Message, "Mini R1 USB", MessageBoxButtons.OK, MessageBoxIcon.Error);
            return 1;
        }
    }
}
