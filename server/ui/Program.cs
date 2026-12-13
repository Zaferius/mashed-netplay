using System;
using System.Collections;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Net;
using System.Text;
using System.Web.Script.Serialization;
using System.Windows.Forms;

namespace MashedRooms
{
    static class Program
    {
        [STAThread]
        static void Main(string[] args)
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            var joining = args.Length == 2 && (args[0] == "--join" || args[0] == "--join-local");
            Application.Run(new RoomWindow(joining ? args[1] : args.Length == 1 ? args[0] : null,
                                           joining, joining && args[0] == "--join-local"));
        }
    }

    sealed class RoomWindow : Form
    {
        readonly JavaScriptSerializer json = new JavaScriptSerializer { MaxJsonLength = 8192 };
        readonly TextBox room = new TextBox { Text = "Private race" };
        readonly TextBox owner = new TextBox { Text = "Host" };
        readonly TextBox invite = new TextBox { UseSystemPasswordChar = true, MaxLength = 2048 };
        readonly Button paste = new Button { Text = "Paste invitation" };
        readonly Button reconnect = new Button { Text = "Reconnect", Enabled = false };
        readonly Button suspend = new Button { Text = "Disconnect", Enabled = false };
        readonly NumericUpDown vehicle = new NumericUpDown { Minimum = 0, Maximum = 3 };
        readonly TextBox password = new TextBox { UseSystemPasswordChar = true, MaxLength = 64 };
        readonly TextBox bind = new TextBox { Text = "127.0.0.1" };
        readonly TextBox gateway = new TextBox();
        readonly TextBox stun = new TextBox();
        readonly TextBox game = new TextBox();
        readonly CheckBox network = new CheckBox { Text = "Allow network connections", AutoSize = true };
        readonly CheckBox map = new CheckBox { Text = "Map server port on the router", AutoSize = true };
        readonly NumericUpDown port = new NumericUpDown { Minimum = 1, Maximum = 65535, Value = 35783 };
        readonly Label state = new Label { Text = "Server stopped", AutoSize = true };
        readonly Label seats = new Label { Text = "0 joined", AutoSize = true };
        readonly ListView players = new ListView { View = View.Details, HeaderStyle = ColumnHeaderStyle.Nonclickable, FullRowSelect = true };
        readonly TextBox connectivity = new TextBox { Multiline = true, ReadOnly = true, ScrollBars = ScrollBars.Vertical };
        readonly TextBox logs = new TextBox { Multiline = true, ReadOnly = true, ScrollBars = ScrollBars.Vertical };
        readonly Button start = new Button { Text = "Start server", Enabled = true };
        readonly Button stop = new Button { Text = "Stop server", Enabled = false };
        readonly Button launch = new Button { Text = "Launch game", Enabled = false };
        readonly Button copy = new Button { Text = "Copy invitation", Enabled = false };
        readonly Button publicInvite = new Button { Text = "Copy public invitation", Enabled = false };
        readonly Button choose = new Button { Text = "Browse" };
        readonly Timer timer = new Timer { Interval = 1000 };
        readonly Queue<string> logLines = new Queue<string>();
        Process server;
        StreamWriter input;
        readonly bool joining, localOnly;
        bool listening, stopping, closeAfterStop, gameRunning, suspended, raceArmed;
        int connectedDrivers;
        int slot;

        internal RoomWindow(string gamePath, bool join, bool local)
        {
            joining = join;
            localOnly = local;
            Text = join ? "Mashed Online" : "Mashed Server";
            if (joining)
            {
                state.Text = "Disconnected";
                start.Text = "Join room";
                stop.Text = "Leave room";
                copy.Text = "Ready";
                publicInvite.Text = "Wait";
                network.Checked = !localOnly;
            }
            StartPosition = FormStartPosition.CenterScreen;
            Font = new Font("Segoe UI", 10);
            AutoScaleMode = AutoScaleMode.Dpi;
            MinimumSize = new Size(850, 600);
            ClientSize = new Size(930, 660);
            room.MaxLength = owner.MaxLength = 32;
            bind.MaxLength = gateway.MaxLength = stun.MaxLength = 128;
            game.Text = gamePath ?? Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "MFLng.netplay.exe");

            var frame = new TableLayoutPanel { Dock = DockStyle.Fill, Padding = new Padding(20), ColumnCount = 1, RowCount = 3 };
            frame.RowStyles.Add(new RowStyle(SizeType.Absolute, 56));
            frame.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
            frame.RowStyles.Add(new RowStyle(SizeType.Absolute, 45));
            var header = new FlowLayoutPanel { Dock = DockStyle.Fill, WrapContents = false };
            header.Controls.Add(new Label { Text = Text, AutoSize = true, Font = new Font("Segoe UI Semibold", 21) });
            state.Margin = new Padding(20, 13, 0, 0);
            header.Controls.Add(state);
            frame.Controls.Add(header, 0, 0);

            var body = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 2, RowCount = 1 };
            body.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 51));
            body.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 49));
            var config = new TableLayoutPanel { Dock = DockStyle.Fill, AutoScroll = true, ColumnCount = 2, GrowStyle = TableLayoutPanelGrowStyle.AddRows, Padding = new Padding(0, 0, 20, 0) };
            config.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 142));
            config.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
            if (joining)
            {
                AddField(config, "Player name", owner);
                AddField(config, "Invitation", invite);
                AddField(config, null, paste);
                AddField(config, "Password (optional)", password);
                if (!localOnly)
                    AddField(config, null, network);
                AddField(config, "Vehicle", vehicle);
            }
            else
            {
                AddField(config, "Room name", room);
                AddField(config, "Host name", owner);
                AddField(config, "Password (optional)", password);
                AddField(config, "UDP port", port);
                AddField(config, "Local IP address", bind);
                AddField(config, null, network);
                AddField(config, null, map);
                AddField(config, "IPv4 gateway", gateway);
                AddField(config, "STUN IP and port", stun);
            }
            AddField(config, "Game executable", game);
            AddField(config, null, choose);
            body.Controls.Add(config, 0, 0);

            var report = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 1, RowCount = 6 };
            report.RowStyles.Add(new RowStyle(SizeType.Absolute, 26));
            report.RowStyles.Add(new RowStyle(SizeType.Absolute, 129));
            report.RowStyles.Add(new RowStyle(SizeType.Absolute, 28));
            report.RowStyles.Add(new RowStyle(SizeType.Absolute, 124));
            report.RowStyles.Add(new RowStyle(SizeType.Absolute, 28));
            report.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
            players.Columns.Add("Slot", 49);
            players.Columns.Add("Player", 145);
            players.Columns.Add("Connection", 100);
            players.Columns.Add("Ready", 62);
            AddRow(report, seats, 0);
            AddRow(report, players, 1);
            AddRow(report, new Label { Text = "Connectivity" }, 2);
            AddRow(report, connectivity, 3);
            AddRow(report, new Label { Text = "Server events" }, 4);
            AddRow(report, logs, 5);
            body.Controls.Add(report, 1, 0);
            frame.Controls.Add(body, 0, 1);

            var actions = new FlowLayoutPanel { Dock = DockStyle.Fill, WrapContents = false };
            var buttons = joining ? new[] { start, stop, launch, copy, publicInvite, suspend, reconnect }
                                  : new[] { start, stop, launch, copy, publicInvite };
            foreach (var button in buttons)
            {
                button.AutoSize = true;
                button.MinimumSize = new Size(105, 32);
                actions.Controls.Add(button);
            }
            frame.Controls.Add(actions, 0, 2);
            Controls.Add(frame);

            start.Click += delegate { StartServer(); };
            stop.Click += delegate { StopServer(); };
            launch.Click += delegate { Send(joining ? "play" : raceArmed ? "finish" : "begin"); };
            copy.Click += delegate { Send(joining ? "ready" : "invite"); };
            publicInvite.Click += delegate { Send(joining ? "wait" : "external-invite"); };
            reconnect.Click += delegate { Send("reconnect"); };
            suspend.Click += delegate { Send("disconnect"); };
            vehicle.ValueChanged += delegate { if (listening && !suspended) Send("vehicle " + vehicle.Value); };
            paste.Click += delegate
            {
                try { invite.Text = Clipboard.GetText(); }
                catch (System.Runtime.InteropServices.ExternalException) { AppendLog("Clipboard busy. Paste again."); }
            };
            choose.Click += delegate
            {
                using (var dialog = new OpenFileDialog { Filter = "Mashed netplay|MFLng.netplay.exe" })
                    if (dialog.ShowDialog(this) == DialogResult.OK)
                        game.Text = dialog.FileName;
            };
            network.CheckedChanged += delegate { SetControls(); };
            map.CheckedChanged += delegate { SetControls(); };
            timer.Tick += delegate
            {
                if (listening && !stopping && !suspended)
                {
                    Send(joining ? "players" : "status");
                    if (!joining && network.Checked)
                        Send("diagnostics");
                }
            };
            FormClosing += delegate(object sender, FormClosingEventArgs e)
            {
                if (server == null)
                    return;
                e.Cancel = true;
                closeAfterStop = true;
                StopServer();
            };
            SetControls();
            timer.Start();
        }

        static void AddField(TableLayoutPanel panel, string title, Control control)
        {
            var row = panel.RowCount++;
            panel.RowStyles.Add(new RowStyle(SizeType.Absolute, 33));
            if (title != null)
                panel.Controls.Add(new Label { Text = title, Dock = DockStyle.Fill, TextAlign = ContentAlignment.MiddleLeft }, 0, row);
            control.Dock = control is Button ? DockStyle.Top : DockStyle.Fill;
            if (control is Button)
                control.Height = 27;
            panel.Controls.Add(control, 1, row);
        }

        static void AddRow(TableLayoutPanel panel, Control control, int row)
        {
            control.Dock = DockStyle.Fill;
            panel.Controls.Add(control, 0, row);
        }

        void SetControls()
        {
            var idle = server == null;
            foreach (var control in new Control[] { room, owner, password, bind, port, game, choose, network, invite, paste })
                control.Enabled = idle;
            map.Enabled = idle && network.Checked;
            gateway.Enabled = map.Enabled && map.Checked;
            stun.Enabled = idle && network.Checked;
            start.Enabled = idle;
            stop.Enabled = !idle && !stopping;
            copy.Enabled = listening && !stopping && !suspended;
            publicInvite.Enabled = copy.Enabled && (joining || network.Checked);
            launch.Text = joining ? "Open race" : raceArmed ? "Return to lobby" : "Start race";
            launch.Enabled = copy.Enabled && !gameRunning &&
                (joining ? raceArmed : raceArmed || connectedDrivers >= 2);
            suspend.Enabled = joining && copy.Enabled;
            reconnect.Enabled = joining && listening && !stopping && suspended;
            vehicle.Enabled = joining && copy.Enabled && !gameRunning;
        }

        static string GameArgument(string value)
        {
            return "\"" + Path.GetFullPath(value) + "\"";
        }

        void StartServer()
        {
            var exe = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "MashedServer.exe");
            Process child = null;
            try
            {
                if (owner.Text.Trim().Length == 0 || Encoding.UTF8.GetByteCount(owner.Text) > 32 ||
                    (!joining && (room.Text.Trim().Length == 0 || Encoding.UTF8.GetByteCount(room.Text) > 32)))
                    throw new ArgumentException("Use names of up to 32 UTF-8 bytes.");
                if (joining && String.IsNullOrWhiteSpace(invite.Text))
                    throw new ArgumentException("Paste an invitation from the host.");
                if (!File.Exists(game.Text) || !String.Equals(Path.GetFileName(game.Text), "MFLng.netplay.exe", StringComparison.OrdinalIgnoreCase))
                    throw new ArgumentException("Select MFLng.netplay.exe in a compatible game directory.");
                if (!File.Exists(exe))
                    throw new ArgumentException("Place MashedServer.exe next to this program.");
                var arguments = joining ? "join --pipe --game-wire 25 --game " + GameArgument(game.Text) +
                                          (network.Checked && !localOnly ? " --network" : "")
                                        : HostArguments();
                child = new Process {
                    StartInfo = new ProcessStartInfo(exe, arguments) {
                        UseShellExecute = false, CreateNoWindow = true,
                        RedirectStandardInput = true, RedirectStandardOutput = true, RedirectStandardError = true,
                        StandardOutputEncoding = Encoding.UTF8, StandardErrorEncoding = Encoding.UTF8,
                    }
                };
                child.OutputDataReceived += delegate(object sender, DataReceivedEventArgs e)
                {
                    if (e.Data != null)
                        OnUi(child, delegate { Reply(e.Data); });
                };
                child.ErrorDataReceived += delegate(object sender, DataReceivedEventArgs e)
                {
                    if (e.Data != null)
                        OnUi(child, delegate { EventLine(e.Data); });
                };
                child.Start();
                server = child;
                input = new StreamWriter(child.StandardInput.BaseStream, new UTF8Encoding(false)) { AutoFlush = true };
                var initial = json.Serialize(new { room = room.Text.Trim(), name = owner.Text.Trim(),
                                                   password = password.Text, invite = joining ? invite.Text.Trim() : "" });
                password.Clear();
                invite.Clear();
                input.WriteLine(initial);
                state.Text = joining ? "Joining room" : "Starting server";
                child.BeginOutputReadLine();
                child.BeginErrorReadLine();
                System.Threading.ThreadPool.QueueUserWorkItem(delegate
                {
                    child.WaitForExit();
                    OnUi(child, delegate { Exited(child); });
                });
                SetControls();
            }
            catch (Exception error)
            {
                if (server == child && child != null)
                {
                    child.StandardInput.Close();
                    child.WaitForExit(3000);
                    server = null;
                    input = null;
                }
                if (child != null)
                    child.Dispose();
                SetControls();
                MessageBox.Show(this, error.Message, "Cannot start server", MessageBoxButtons.OK, MessageBoxIcon.Warning);
            }
        }

        string HostArguments()
        {
            IPAddress ip;
            if (!IPAddress.TryParse(bind.Text.Trim(), out ip))
                throw new ArgumentException("Enter a literal local IPv4 or IPv6 address.");
            if (!IPAddress.IsLoopback(ip) && !network.Checked)
                throw new ArgumentException("Enable network connections to use this address.");
            var endpoint = new IPEndPoint(ip, Decimal.ToInt32(port.Value));
            var arguments = "host --pipe --flexible --bind " + endpoint +
                            " --game " + GameArgument(game.Text);
            if (network.Checked)
            {
                arguments += " --network";
                if (!String.IsNullOrWhiteSpace(stun.Text))
                    arguments += " --stun " + ParseEndpoint(stun.Text);
                if (map.Checked)
                {
                    IPAddress adapter;
                    if (!IPAddress.TryParse(gateway.Text.Trim(), out adapter) ||
                        adapter.AddressFamily != System.Net.Sockets.AddressFamily.InterNetwork ||
                        ip.AddressFamily != System.Net.Sockets.AddressFamily.InterNetwork)
                        throw new ArgumentException("Enter the adapter's IPv4 gateway and local IPv4 address.");
                    arguments += " --map auto --gateway " + adapter;
                }
            }
            return arguments;
        }

        static IPEndPoint ParseEndpoint(string value)
        {
            value = value.Trim();
            var split = value.LastIndexOf(':');
            IPAddress ip;
            int port;
            if (split < 0 || !IPAddress.TryParse(value.Substring(0, split).Trim('[', ']'), out ip) ||
                !Int32.TryParse(value.Substring(split + 1), out port) || port < 1 || port > 65535)
                throw new ArgumentException("Enter a literal STUN IP address and port.");
            return new IPEndPoint(ip, port);
        }

        void OnUi(Process child, MethodInvoker action)
        {
            try { BeginInvoke(new MethodInvoker(delegate { if (server == child) action(); })); }
            catch (InvalidOperationException) { }
        }

        void StopServer()
        {
            if (server == null || stopping)
                return;
            stopping = true;
            state.Text = joining ? "Leaving room" : "Stopping server and releasing its port";
            Send(joining ? "leave" : "stop");
            SetControls();
        }

        void Send(string command)
        {
            if (input == null)
                return;
            try { input.WriteLine(command); }
            catch (IOException) { state.Text = "Server connection closed"; }
        }

        void Exited(Process child)
        {
            if (input != null) {
                try { input.Dispose(); }
                catch (IOException) { }
            }
            var success = child.ExitCode == 0;
            child.Dispose();
            server = null;
            input = null;
            listening = stopping = gameRunning = suspended = raceArmed = false;
            connectedDrivers = 0;
            slot = 0;
            players.Items.Clear();
            seats.Text = "0 joined";
            state.Text = joining ? "Disconnected" : success ? "Server stopped" : "Server exited with an error";
            SetControls();
            if (closeAfterStop)
                Close();
        }

        static IDictionary<string, object> Object(object value)
        {
            return value as IDictionary<string, object> ?? new Dictionary<string, object>();
        }

        static object Value(IDictionary<string, object> obj, string key)
        {
            object value;
            return obj.TryGetValue(key, out value) ? value : null;
        }

        static string TextValue(IDictionary<string, object> obj, string key)
        {
            return Convert.ToString(Value(obj, key)) ?? "";
        }

        void Reply(string line)
        {
            var result = Object(json.DeserializeObject(line));
            switch (TextValue(result, "event"))
            {
                case "listening":
                    listening = true;
                    state.Text = "Listening on " + TextValue(result, "address");
                    Send("configure 0 1 0 0 1");
                    Send("status");
                    Send("diagnostics");
                    SetControls();
                    break;
                case "joined":
                    listening = true;
                    slot = Convert.ToInt32(Value(result, "slot"));
                    state.Text = "Connected as player " + slot;
                    connectivity.Text = localOnly ? "Connected to a local room." : "Connected to the private room.";
                    Send("players");
                    SetControls();
                    break;
                case "suspended":
                    suspended = true;
                    state.Text = "Disconnected. Reconnect to keep your seat.";
                    SetControls();
                    break;
                case "resumed":
                    suspended = false;
                    state.Text = "Connected as player " + slot;
                    SetControls();
                    break;
                case "server_closed":
                    connectivity.Text = "The host closed this room.";
                    break;
                case "lobby_error":
                    AppendLog("Lobby: " + TextValue(result, "reason").Replace('_', ' '));
                    break;
                case "status":
                    ShowPlayers(result);
                    break;
                case "armed":
                    raceArmed = true;
                    Send("play");
                    SetControls();
                    break;
                case "lobby_ready":
                    raceArmed = false;
                    SetControls();
                    break;
                case "diagnostics":
                    var mapping = Object(Value(result, "mapping"));
                    connectivity.Text = String.Join(Environment.NewLine, new[] {
                        "UDP listener   " + TextValue(result, "listening"),
                        "STUN   " + TextValue(result, "stun_state") + "   " + TextValue(result, "stun"),
                        "Router lease   " + (mapping.Count == 0 ? "disabled" : TextValue(mapping, "status")),
                        "Public candidate   " + (Value(result, "external_candidate") ?? "none"),
                        "Topology   " + TextValue(result, "topology").Replace('_', ' '),
                        "Internet verification requires an independent player."
                    });
                    break;
                case "invite":
                    try
                    {
                        Clipboard.SetText(TextValue(result, "code"));
                        AppendLog("Invitation copied to the clipboard.");
                    }
                    catch (System.Runtime.InteropServices.ExternalException)
                    {
                        AppendLog("Clipboard busy. Copy the invitation again.");
                    }
                    break;
                case "external_unavailable":
                    AppendLog("No public endpoint is available.");
                    break;
                case "game_started":
                    gameRunning = true;
                    AppendLog("Game started (" + TextValue(result, "pid") + ").");
                    SetControls();
                    break;
                case "game_exited":
                    gameRunning = false;
                    SetControls();
                    break;
                case "launch_failed":
                    AppendLog("Cannot launch this game. Check the game path.");
                    break;
                case "stopped":
                    var cleanup = TextValue(Object(Value(result, "mapping_cleanup")), "status");
                    connectivity.Text = "UDP listener closed." + (cleanup.Length == 0 ? "" : " Router lease: " + cleanup.Replace('_', ' '));
                    break;
                case "error":
                    AppendLog("Connection or configuration error: " + TextValue(result, "reason").Replace('_', ' '));
                    break;
            }
        }

        void ShowPlayers(IDictionary<string, object> result)
        {
            players.BeginUpdate();
            players.Items.Clear();
            players.Items.Add(new ListViewItem(new[] { "1", TextValue(result, "owner"), "Host", "" }));
            connectedDrivers = 1;
            raceArmed = Value(Object(Value(result, "lobby")), "current_match") != null;
            var rows = Value(result, "players") as IEnumerable;
            if (rows != null)
                foreach (var item in rows)
                {
                    var row = Object(item);
                    if (Equals(Value(row, "online"), true))
                        ++connectedDrivers;
                    players.Items.Add(new ListViewItem(new[] {
                        TextValue(row, "slot"), TextValue(row, "name"),
                        Equals(Value(row, "online"), true) ? "Connected" : "Reserved",
                        Equals(Value(row, "ready"), true) ? "Yes" : ""
                    }));
                }
            seats.Text = players.Items.Count + " / " + TextValue(result, "capacity") + " seats occupied";
            players.EndUpdate();
            SetControls();
        }

        void EventLine(string line)
        {
            var entry = Object(json.DeserializeObject(line));
            var name = TextValue(entry, "event");
            if (name.Length > 0)
                AppendLog(name.Replace('_', ' ') + "   [" + TextValue(entry, "slot") + "]");
        }

        void AppendLog(string entry)
        {
            if (logLines.Count == 100)
                logLines.Dequeue();
            logLines.Enqueue(DateTime.Now.ToString("HH:mm:ss") + "   " + entry);
            logs.Lines = logLines.ToArray();
            logs.SelectionStart = logs.TextLength;
            logs.ScrollToCaret();
        }
    }
}
