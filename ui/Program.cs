// SPDX-License-Identifier: MIT
using System.Net.Http;
using System.Text;
using System.Text.Json;

namespace Mt76Control;

static class Program
{
    [STAThread]
    static void Main()
    {
        ApplicationConfiguration.Initialize();
        Application.Run(new MainForm());
    }
}

sealed class MainForm : Form
{
    private readonly HttpClient _http = new() { BaseAddress = new Uri("http://127.0.0.1:7925") };
    private readonly Label _statusLabel = new() { AutoSize = true, ForeColor = Color.LightGreen };
    private readonly TextBox _countryBox = new() { Text = "US", Width = 60 };
    private readonly ComboBox _bandBox = new() { DropDownStyle = ComboBoxStyle.DropDownList, Width = 100 };
    private readonly NumericUpDown _channelBox = new() { Minimum = 1, Maximum = 233, Value = 36, Width = 80 };
    private readonly ComboBox _widthBox = new() { DropDownStyle = ComboBoxStyle.DropDownList, Width = 100 };
    private readonly NumericUpDown _powerBox = new() { Minimum = 1, Maximum = 30, Value = 20, Width = 80 };
    private readonly ComboBox _nssBox = new() { DropDownStyle = ComboBoxStyle.DropDownList, Width = 80 };
    private readonly CheckBox _aspmCheck = new() { Text = "PCIe ASPM (L0s/L1)", AutoSize = true };
    private readonly CheckBox _psCheck = new() { Text = "FW Power Save", AutoSize = true };
    private readonly CheckBox _monCheck = new() { Text = "Monitor / Promiscuous Mode", AutoSize = true };
    private readonly CheckBox _mloCheck = new() { Text = "Wi-Fi 7 MLO (MT7925)", Checked = true, AutoSize = true };

    public MainForm()
    {
        Text = "mt76 Windows Control & Tunnel (MT7920 / MT7925)";
        Width = 500;
        Height = 490;
        BackColor = Color.FromArgb(24, 24, 28);
        ForeColor = Color.WhiteSmoke;
        FormBorderStyle = FormBorderStyle.FixedSingle;
        MaximizeBox = false;

        _bandBox.Items.AddRange(new object[] { "2.4 GHz", "5 GHz", "6 GHz (MT7925)" });
        _bandBox.SelectedIndex = 1;
        _widthBox.Items.AddRange(new object[] { "20 MHz", "40 MHz", "80 MHz", "160 MHz" });
        _widthBox.SelectedIndex = 2;
        _nssBox.Items.AddRange(new object[] { "1x1", "2x2" });
        _nssBox.SelectedIndex = 1;

        var layout = new TableLayoutPanel
        {
            Dock = DockStyle.Fill,
            ColumnCount = 2,
            Padding = new Padding(16),
            AutoSize = true
        };
        layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 46));
        layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 54));

        AddRow(layout, "Status:", _statusLabel);
        AddRow(layout, "Country / Regdomain:", _countryBox);
        AddRow(layout, "Band:", _bandBox);
        AddRow(layout, "Channel:", _channelBox);
        AddRow(layout, "Channel Width:", _widthBox);
        AddRow(layout, "TX Power Limit (dBm):", _powerBox);
        AddRow(layout, "Spatial Streams (NSS):", _nssBox);

        layout.Controls.Add(_aspmCheck);
        layout.SetColumnSpan(_aspmCheck, 2);
        layout.Controls.Add(_psCheck);
        layout.SetColumnSpan(_psCheck, 2);
        layout.Controls.Add(_monCheck);
        layout.SetColumnSpan(_monCheck, 2);
        layout.Controls.Add(_mloCheck);
        layout.SetColumnSpan(_mloCheck, 2);

        var btnPanel = new FlowLayoutPanel { Dock = DockStyle.Fill, AutoSize = true, Padding = new Padding(0, 12, 0, 0) };
        var autoBtn = new Button { Text = "Auto-Detect", Width = 105, Height = 32, BackColor = Color.FromArgb(88, 86, 214), FlatStyle = FlatStyle.Flat };
        var applyBtn = new Button { Text = "Apply", Width = 95, Height = 32, BackColor = Color.FromArgb(0, 120, 215), FlatStyle = FlatStyle.Flat };
        var startBtn = new Button { Text = "Start Tunnel", Width = 105, Height = 32, BackColor = Color.FromArgb(16, 137, 62), FlatStyle = FlatStyle.Flat };
        var stopBtn = new Button { Text = "Stop Tunnel", Width = 105, Height = 32, BackColor = Color.FromArgb(196, 43, 28), FlatStyle = FlatStyle.Flat };

        autoBtn.Click += async (_, _) => await PostEmptyAsync("/autodetect");
        applyBtn.Click += async (_, _) => await ApplySettingsAsync();
        startBtn.Click += async (_, _) => await PostEmptyAsync("/tunnel/start");
        stopBtn.Click += async (_, _) => await PostEmptyAsync("/tunnel/stop");

        btnPanel.Controls.AddRange(new Control[] { autoBtn, applyBtn, startBtn, stopBtn });
        layout.Controls.Add(btnPanel);
        layout.SetColumnSpan(btnPanel, 2);

        Controls.Add(layout);
        Shown += async (_, _) => await RefreshStatusAsync();
    }

    private static void AddRow(TableLayoutPanel panel, string label, Control ctrl)
    {
        panel.Controls.Add(new Label { Text = label, AutoSize = true, Anchor = AnchorStyles.Left, Margin = new Padding(0, 6, 0, 6) });
        panel.Controls.Add(ctrl);
    }

    private void SyncUiFromJson(string json)
    {
        using var doc = JsonDocument.Parse(json);
        var root = doc.RootElement;
        var up = root.GetProperty("tunnel_up").GetBoolean();
        var chip = root.GetProperty("chip").GetString();
        var cc = root.GetProperty("country_code").GetString() ?? "US";
        var applied = root.GetProperty("applied_tx_power_dbm").GetInt32();
        var maxReg = root.GetProperty("max_reg_power_dbm").GetInt32();
        _statusLabel.Text = $"{chip} | {(up ? "UP" : "STANDBY")} | {applied}/{maxReg} dBm ({cc})";
        _statusLabel.ForeColor = up ? Color.LightGreen : Color.Gold;

        _countryBox.Text = cc;
        _channelBox.Value = Math.Clamp(root.GetProperty("channel").GetInt32(), 1, 233);
        _powerBox.Value = Math.Clamp(root.GetProperty("tx_power_dbm").GetInt32(), 1, 30);
        _bandBox.SelectedIndex = root.GetProperty("band_ghz").GetInt32() switch { 2 => 0, 6 => 2, _ => 1 };
        _widthBox.SelectedIndex = root.GetProperty("channel_width").GetInt32() switch { 20 => 0, 40 => 1, 160 => 3, _ => 2 };
        _nssBox.SelectedIndex = root.GetProperty("nss").GetInt32() == 1 ? 0 : 1;
        _aspmCheck.Checked = root.GetProperty("aspm_enabled").GetBoolean();
        _psCheck.Checked = root.GetProperty("power_save").GetBoolean();
        _monCheck.Checked = root.GetProperty("monitor_mode").GetBoolean();
        _mloCheck.Checked = root.GetProperty("eht_mlo_enabled").GetBoolean();
    }

    private async Task RefreshStatusAsync()
    {
        try
        {
            var json = await _http.GetStringAsync("/status");
            SyncUiFromJson(json);
        }
        catch
        {
            _statusLabel.Text = "mt76-tunnel.exe not running (127.0.0.1:7925)";
            _statusLabel.ForeColor = Color.Salmon;
        }
    }

    private async Task ApplySettingsAsync()
    {
        int band = _bandBox.SelectedIndex switch { 0 => 2, 2 => 6, _ => 5 };
        int width = _widthBox.SelectedIndex switch { 0 => 20, 1 => 40, 3 => 160, _ => 80 };
        int nss = _nssBox.SelectedIndex == 0 ? 1 : 2;
        var payload = JsonSerializer.Serialize(new
        {
            country_code = _countryBox.Text.Trim(),
            band_ghz = band,
            channel = (int)_channelBox.Value,
            channel_width = width,
            tx_power_dbm = (int)_powerBox.Value,
            nss,
            aspm_enabled = _aspmCheck.Checked,
            power_save = _psCheck.Checked,
            monitor_mode = _monCheck.Checked,
            eht_mlo_enabled = _mloCheck.Checked
        });
        try
        {
            var resp = await _http.PostAsync("/settings", new StringContent(payload, Encoding.UTF8, "application/json"));
            SyncUiFromJson(await resp.Content.ReadAsStringAsync());
        }
        catch { await RefreshStatusAsync(); }
    }

    private async Task PostEmptyAsync(string path)
    {
        try
        {
            var resp = await _http.PostAsync(path, null);
            SyncUiFromJson(await resp.Content.ReadAsStringAsync());
        }
        catch { await RefreshStatusAsync(); }
    }
}
