// PilotAssist setup: copies the PilotAssist folder into the Zero Hour game folder and makes a desktop shortcut.
// It adds one folder and one shortcut, changes no game file, writes nothing to the registry and uses no network.
// Part of PilotAssist, free software under the GNU GPL version 3 or later (see LICENSE.md).
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Reflection;
using System.Text.RegularExpressions;
using System.Windows.Forms;
using Microsoft.Win32;

[assembly: AssemblyTitle("PilotAssist Setup")]
[assembly: AssemblyProduct("PilotAssist")]
[assembly: AssemblyDescription("Installs PilotAssist for Zero Hour (fan-made, not affiliated with Electronic Arts)")]
[assembly: AssemblyVersion("0.1.0.0")]

static class Core
{
    public const string Folder = "PilotAssist", Marker = "INIZH.big", Exe = "Generals - PilotAssist.exe", Link = "Generals - PilotAssist.lnk";
    public static string Desktop = Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory);

    static string[] Files()
    {
        var r = new List<string>();
        foreach (string n in Assembly.GetExecutingAssembly().GetManifestResourceNames()) if (n.StartsWith("files/")) r.Add(n.Substring(6));
        return r.ToArray();
    }
    public static bool IsGame(string d) { try { return !string.IsNullOrEmpty(d) && File.Exists(Path.Combine(d, Marker)); } catch (ArgumentException) { return false; } }
    public static bool Installed(string d) { return IsGame(d) && File.Exists(Path.Combine(d, Folder, Exe)); }

    static string Reg(string key, string name)
    {
        foreach (RegistryHive h in new[] { RegistryHive.LocalMachine, RegistryHive.CurrentUser })
            foreach (RegistryView v in new[] { RegistryView.Registry32, RegistryView.Registry64 })
                try { using (var b = RegistryKey.OpenBaseKey(h, v)) using (var k = b.OpenSubKey(key)) { var s = k == null ? null : k.GetValue(name) as string; if (!string.IsNullOrEmpty(s)) return s; } }
                catch (Exception e) { if (!(e is IOException || e is UnauthorizedAccessException || e is System.Security.SecurityException)) throw; }
        return null;
    }
    // Looks where the setup is, in the game's own registry entry and in every Steam library.
    public static List<string> Find()
    {
        var c = new List<string>(); string here = AppDomain.CurrentDomain.BaseDirectory; c.Add(here); c.Add(Path.GetDirectoryName(here.TrimEnd('\\')));
        c.Add(Reg(@"SOFTWARE\Electronic Arts\EA Games\Command and Conquer Generals Zero Hour", "InstallPath"));
        c.Add(Reg(@"SOFTWARE\EA Games\Command and Conquer Generals Zero Hour", "Install Dir"));
        string steam = Reg(@"SOFTWARE\Valve\Steam", "InstallPath");
        if (steam != null)
        {
            var libs = new List<string> { steam }; string vdf = Path.Combine(steam, @"steamapps\libraryfolders.vdf");
            if (File.Exists(vdf)) foreach (Match m in Regex.Matches(File.ReadAllText(vdf), "\"path\"\\s+\"([^\"]+)\"")) libs.Add(m.Groups[1].Value.Replace(@"\\", @"\"));
            foreach (string l in libs) c.Add(Path.Combine(l, @"steamapps\common\Command & Conquer Generals - Zero Hour"));
        }
        var r = new List<string>();
        foreach (string d in c) if (IsGame(d)) { string p = Path.GetFullPath(d).TrimEnd('\\'); if (!r.Exists(x => string.Equals(x, p, StringComparison.OrdinalIgnoreCase))) r.Add(p); }
        return r;
    }
    public static void Install(string game, bool shortcut)
    {
        string to = Path.Combine(game, Folder); Directory.CreateDirectory(to);
        foreach (string f in Files())
            using (Stream s = Assembly.GetExecutingAssembly().GetManifestResourceStream("files/" + f)) using (var o = File.Create(Path.Combine(to, f))) s.CopyTo(o);
        if (shortcut) MakeLink(game);
    }
    static void MakeLink(string game)
    {
        string dir = Path.Combine(game, Folder); dynamic sh = Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell")); dynamic l = sh.CreateShortcut(Path.Combine(Desktop, Link));
        l.TargetPath = Path.Combine(dir, Exe); l.Arguments = Args(game); l.WorkingDirectory = game; string own = Path.Combine(game, "Generals.exe"); l.IconLocation = (File.Exists(own) ? own : Path.Combine(dir, Exe)) + ",0"; // the icon of the player's own Zero Hour
        l.Description = "Generals - PilotAssist"; l.Save();
    }
    static string Args(string game) { return "-setCwd \"" + game + "\" -mod \"" + Path.Combine(game, Folder, "PilotAssist.big") + "\""; }
    public static void Play(string game) { Process.Start(new ProcessStartInfo(Path.Combine(game, Folder, Exe), Args(game)) { WorkingDirectory = game, UseShellExecute = false }); }
    // Removes only the files this setup put there; the folder goes too when nothing else is in it.
    public static bool Remove(string game)
    {
        string d = Path.Combine(game, Folder); foreach (string f in Files()) File.Delete(Path.Combine(d, f));
        bool gone = true; if (Directory.Exists(d)) { gone = Directory.GetFileSystemEntries(d).Length == 0; if (gone) Directory.Delete(d); }
        string l = Path.Combine(Desktop, Link);
        if (File.Exists(l)) { dynamic sh = Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell")); string t = sh.CreateShortcut(l).TargetPath; if (t.StartsWith(d, StringComparison.OrdinalIgnoreCase)) File.Delete(l); }
        return gone;
    }
}

class Window : Form
{
    TextBox path = new TextBox(); CheckBox link = new CheckBox(); Label state = new Label(); Button install = new Button(), remove = new Button(), play = new Button();
    public Window(string start, string message, float scale)
    {
        // everything is laid out for 96 dpi, with fonts in pixels, and scaled once at the end
        SuspendLayout();
        Text = "PilotAssist 0.1 Setup"; AutoScaleMode = AutoScaleMode.None; Font = new Font("Segoe UI", 12f * scale, GraphicsUnit.Pixel); ClientSize = new Size(560, 362);
        FormBorderStyle = FormBorderStyle.FixedDialog; MaximizeBox = false; StartPosition = FormStartPosition.CenterScreen; Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); BackColor = Color.White;
        var pic = new PictureBox { Bounds = new Rectangle(0, 0, 560, 88), SizeMode = PictureBoxSizeMode.StretchImage, Image = Image.FromStream(Assembly.GetExecutingAssembly().GetManifestResourceStream("header")) };
        var l = new Label { Bounds = new Rectangle(20, 106, 520, 20), Text = "Your Zero Hour game folder (it contains INIZH.big):" };
        path.Bounds = new Rectangle(20, 128, 420, 25); path.TextChanged += delegate { Refresh2(null); };
        var browse = new Button { Bounds = new Rectangle(450, 127, 90, 27), Text = "Browse...", UseVisualStyleBackColor = true };
        browse.Click += delegate { using (var d = new FolderBrowserDialog { Description = "Choose the Zero Hour folder that contains INIZH.big", SelectedPath = path.Text, ShowNewFolderButton = false }) if (d.ShowDialog(this) == DialogResult.OK) path.Text = d.SelectedPath; };
        link.Bounds = new Rectangle(20, 162, 520, 24); link.Text = "Put a PilotAssist shortcut on the desktop"; link.Checked = true;
        state.Bounds = new Rectangle(20, 194, 520, 44);
        install.Bounds = new Rectangle(20, 246, 120, 34); remove.Bounds = new Rectangle(150, 246, 120, 34); remove.Text = "Remove"; play.Bounds = new Rectangle(420, 246, 120, 34); play.Text = "Play";
        foreach (Button b in new[] { install, remove, play }) b.UseVisualStyleBackColor = true;
        install.Click += delegate { Run("--install", delegate { Core.Install(Game, link.Checked); return "PilotAssist is installed." + (link.Checked ? " Start it with the new desktop shortcut or with Play." : " Start it with Play, or with \"Play PilotAssist.bat\" in the PilotAssist folder."); }); };
        remove.Click += delegate { Run("--remove", delegate { return Core.Remove(Game) ? "PilotAssist is removed. Your game is as it was before." : "PilotAssist is removed. The PilotAssist folder still holds other files, so it was kept."; }); };
        play.Click += delegate { try { Core.Play(Game); Close(); } catch (System.ComponentModel.Win32Exception e) { Refresh2("PilotAssist did not start: " + e.Message); } };
        var by = new Label { Bounds = new Rectangle(20, 294, 520, 20), Text = "Developed by cheburashka7498@gmail.com" };
        var foot = new Label { Bounds = new Rectangle(20, 320, 520, 34), ForeColor = Color.DimGray, Font = new Font("Segoe UI", 11f * scale, GraphicsUnit.Pixel), Text = "Fan-made, not made or supported by Electronic Arts. Free software under the GNU GPL version 3 or later, without any warranty." };
        Controls.AddRange(new Control[] { pic, l, path, browse, link, state, install, remove, play, by, foot }); Scale(new SizeF(scale, scale)); ResumeLayout(true);
        if (start == null) { var f = Core.Find(); start = f.Count > 0 ? f[0] : ""; }
        path.Text = start; Refresh2(message); AcceptButton = install;
    }
    string Game { get { return path.Text.Trim().Trim('"').TrimEnd('\\'); } }
    void Refresh2(string message)
    {
        bool ok = Core.IsGame(Game), have = Core.Installed(Game); install.Enabled = ok; remove.Enabled = play.Enabled = have; install.Text = have ? "Reinstall" : "Install";
        state.Text = message ?? (have ? "PilotAssist is installed in this folder." : ok ? "Zero Hour found. Ready to install." : path.Text == "" ? "Zero Hour was not found by itself. Please choose its folder with Browse." : "INIZH.big is not in this folder, so this is not the Zero Hour game folder.");
        state.ForeColor = ok ? Color.FromArgb(20, 90, 40) : Color.Firebrick;
    }
    void Run(string verb, Func<string> work)
    {
        try { Refresh2(work()); }
        catch (UnauthorizedAccessException)
        {   // the game folder needs administrator rights: ask Windows for them, only for this one step
            string flag = verb == "--install" && !link.Checked ? " --no-shortcut" : "";
            try { using (var p = Process.Start(new ProcessStartInfo(Application.ExecutablePath, verb + " \"" + Game + "\"" + flag + " --desktop \"" + Core.Desktop + "\"") { Verb = "runas", UseShellExecute = true })) { p.WaitForExit(); Refresh2(p.ExitCode == 0 ? "Done." : "That did not work. Is PilotAssist still running?"); } }
            catch (System.ComponentModel.Win32Exception) { Refresh2("Nothing was changed: Windows did not give permission to write to this folder."); }
        }
        catch (IOException e) { Refresh2("That did not work. Close PilotAssist if it is running and try again. (" + e.Message + ")"); }
    }
}

static class Program
{
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern bool SetProcessDPIAware();
    [STAThread]
    static int Main(string[] a)
    {
        string verb = null, game = null; bool link = true;
        for (int i = 0; i < a.Length; i++)
        {
            if ((a[i] == "--install" || a[i] == "--remove") && i + 1 < a.Length) { verb = a[i]; game = a[++i].TrimEnd('\\'); }
            else if (a[i] == "--desktop" && i + 1 < a.Length) Core.Desktop = a[++i];
            else if (a[i] == "--no-shortcut") link = false;
            else if (a[i] == "--find" && i + 1 < a.Length) { File.WriteAllLines(a[++i], Core.Find()); return 0; }
        }
        if (verb != null)
        {
            if (!Core.IsGame(game)) return 2;
            try { if (verb == "--install") Core.Install(game, link); else Core.Remove(game); return 0; }
            catch (IOException) { return 1; } catch (UnauthorizedAccessException) { return 1; }
        }
        SetProcessDPIAware(); Application.EnableVisualStyles(); Application.SetCompatibleTextRenderingDefault(false); float dpi; using (var g = Graphics.FromHwnd(IntPtr.Zero)) dpi = g.DpiX;
        Application.Run(new Window(null, null, dpi / 96f)); return 0;
    }
}
