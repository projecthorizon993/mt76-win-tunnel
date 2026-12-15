// SPDX-License-Identifier: MIT
using System.Net.Http;
using System.Text;
using System.Text.Json;
using System.Windows;
using System.Windows.Input;
using System.Windows.Media;

namespace Mt76Control;

public partial class MainWindow : Window
{
    private readonly HttpClient _http = new() { BaseAddress = new Uri("http://127.0.0.1:7925") };

    public MainWindow()
    {
        InitializeComponent();
        Loaded += async (_, _) => await RefreshStatusAsync();
    }

    private void Close_Click(object sender, MouseButtonEventArgs e) => Close();
    private void Minimize_Click(object sender, MouseButtonEventArgs e) => WindowState = WindowState.Minimized;

    private void SyncUiFromJson(string json)
    {
        using var doc = JsonDocument.Parse(json);
        var root = doc.RootElement;
        var up = root.GetProperty("tunnel_up").GetBoolean();
        var chip = root.GetProperty("chip").GetString() ?? "MT7925";
        var cc = root.GetProperty("country_code").GetString() ?? "US";
        var applied = root.GetProperty("applied_tx_power_dbm").GetInt32();
        var maxReg = root.GetProperty("max_reg_power_dbm").GetInt32();

        StatusText.Text = $"{chip} · {applied}/{maxReg} dBm ({cc})";
        StatusBadgeText.Text = up ? "TUNNEL UP" : "STANDBY";
        StatusBadgeText.Foreground = new SolidColorBrush(up ? Color.FromRgb(0x30, 0xD1, 0x58) : Color.FromRgb(0xFF, 0x9F, 0x0A));
        StatusBadge.Background = new SolidColorBrush(up ? Color.FromArgb(0x28, 0x30, 0xD1, 0x58) : Color.FromArgb(0x28, 0xFF, 0x9F, 0x0A));

        CountryBox.Text = cc;
        ChannelBox.Text = root.GetProperty("channel").GetInt32().ToString();
        PowerBox.Text = root.GetProperty("tx_power_dbm").GetInt32().ToString();
        BandBox.SelectedIndex = root.GetProperty("band_ghz").GetInt32() switch { 2 => 0, 6 => 2, _ => 1 };
        WidthBox.SelectedIndex = root.GetProperty("channel_width").GetInt32() switch { 20 => 0, 40 => 1, 160 => 3, _ => 2 };
        NssBox.SelectedIndex = root.GetProperty("nss").GetInt32() == 1 ? 0 : 1;
        AspmToggle.IsChecked = root.GetProperty("aspm_enabled").GetBoolean();
        PsToggle.IsChecked = root.GetProperty("power_save").GetBoolean();
        MonToggle.IsChecked = root.GetProperty("monitor_mode").GetBoolean();
        MloToggle.IsChecked = root.GetProperty("eht_mlo_enabled").GetBoolean();
    }

    private async Task RefreshStatusAsync()
    {
        try
        {
            SyncUiFromJson(await _http.GetStringAsync("/status"));
        }
        catch
        {
            StatusText.Text = "mt76-tunnel.exe offline (127.0.0.1:7925)";
            StatusBadgeText.Text = "OFFLINE";
            StatusBadgeText.Foreground = new SolidColorBrush(Color.FromRgb(0xFF, 0x45, 0x3A));
            StatusBadge.Background = new SolidColorBrush(Color.FromArgb(0x28, 0xFF, 0x45, 0x3A));
        }
    }

    private async void AutoDetect_Click(object sender, RoutedEventArgs e) => await PostEmptyAsync("/autodetect");
    private async void StartTunnel_Click(object sender, RoutedEventArgs e) => await PostEmptyAsync("/tunnel/start");
    private async void StopTunnel_Click(object sender, RoutedEventArgs e) => await PostEmptyAsync("/tunnel/stop");

    private async void Apply_Click(object sender, RoutedEventArgs e)
    {
        int band = BandBox.SelectedIndex switch { 0 => 2, 2 => 6, _ => 5 };
        int width = WidthBox.SelectedIndex switch { 0 => 20, 1 => 40, 3 => 160, _ => 80 };
        int nss = NssBox.SelectedIndex == 0 ? 1 : 2;
        int.TryParse(ChannelBox.Text, out int ch);
        int.TryParse(PowerBox.Text, out int pwr);

        var payload = JsonSerializer.Serialize(new
        {
            country_code = CountryBox.Text.Trim(),
            band_ghz = band,
            channel = Math.Clamp(ch, 1, 233),
            channel_width = width,
            tx_power_dbm = Math.Clamp(pwr, 1, 30),
            nss,
            aspm_enabled = AspmToggle.IsChecked == true,
            power_save = PsToggle.IsChecked == true,
            monitor_mode = MonToggle.IsChecked == true,
            eht_mlo_enabled = MloToggle.IsChecked == true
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
