using System.Diagnostics;
using System.Text.Json;
using System.Text.Json.Serialization;

namespace TiSpeech;

/// <summary>
/// Drop-in replacement for <see cref="TiSpeechEngine"/> that communicates with
/// the x86 TiSpeech.Host.exe child process over stdin/stdout.
/// Allows the consuming application to run as AnyCPU / x64.
/// </summary>
public sealed class TiSpeechClient : IDisposable
{
    private static readonly JsonSerializerOptions JsonOpts = new()
        { DefaultIgnoreCondition = JsonIgnoreCondition.WhenWritingNull };

    private Process?     _host;
    private StreamWriter? _stdin;
    private bool         _disposed;
    private bool         _isOpen;

    private bool                      _openSuccess;
    private readonly ManualResetEventSlim _openAck = new(false);

    // ── Public surface mirrors TiSpeechEngine ─────────────────────────────────

    public bool IsOpen     => _isOpen && _host is { HasExited: false };
    public bool IsSpeaking { get; private set; }

    public event EventHandler?         SpeakStarted;
    public event EventHandler?         SpeakCompleted;
    public event EventHandler<string>? Error;

    // ── Lifecycle ─────────────────────────────────────────────────────────────

    /// <summary>
    /// Launches TiSpeech.Host.exe from the <c>x86/</c> subdirectory next to
    /// this assembly, then opens the speech engine inside it.
    /// The native DLLs (TIBASE32.DLL etc.) must also be in that <c>x86/</c> folder.
    /// </summary>
    public bool Open(TiLanguageFlags languages = TiLanguageFlags.English)
    {
        var x86Dir   = Path.Combine(AppContext.BaseDirectory, "x86");
        var hostPath = Path.Combine(x86Dir, "TiSpeech.Host.exe");

        if (!File.Exists(hostPath))
        {
            Error?.Invoke(this, $"TiSpeech.Host.exe not found at: {hostPath}");
            return false;
        }

        _host = Process.Start(new ProcessStartInfo(hostPath)
        {
            UseShellExecute        = false,
            RedirectStandardInput  = true,
            RedirectStandardOutput = true,
            CreateNoWindow         = true,
            WorkingDirectory       = x86Dir,   // so TIBASE32.DLL is on the search path
        })!;

        _stdin = _host.StandardInput;

        new Thread(ReadLoop) { IsBackground = true, Name = "TiSpeech.EventReader" }.Start();

        _openAck.Reset();
        Send(new HostCommand("Open", S: x86Dir, U: (uint)languages));
        if (!_openAck.Wait(TimeSpan.FromSeconds(5)) || !_openSuccess)
        {
            KillHost();
            return false;
        }

        _isOpen = true;
        return true;
    }

    public void Close()
    {
        if (!_isOpen) return;
        _isOpen = false;
        try { Send(new HostCommand("Close")); _stdin?.Close(); } catch { }
        if (_host?.WaitForExit(2000) == false) _host.Kill();
    }

    public void Dispose()
    {
        if (_disposed) return;
        _disposed = true;
        Close();
        _host?.Dispose();
    }

    // ── Speech ────────────────────────────────────────────────────────────────

    public void Speak(string text, bool interrupt = true) => Send(new HostCommand("Speak", S: text, B: interrupt));
    public void Stop()   => Send(new HostCommand("Stop"));
    public void Pause()  => Send(new HostCommand("Pause"));
    public void Resume() => Send(new HostCommand("Resume"));

    // ── Voice parameters ──────────────────────────────────────────────────────

    public void SetPersonality (TiPersonality p)    => Send(new HostCommand("SetPersonality",   I: (int)p));
    public void SetLanguage    (TiLanguage lang)     => Send(new HostCommand("SetLanguage",      I: (int)lang));
    public void SetPitch       (int value)           => Send(new HostCommand("SetPitch",         I: value));
    public void SetRate        (int value)           => Send(new HostCommand("SetRate",          I: value));
    public void SetVoicingMode (TiVoicingMode mode)  => Send(new HostCommand("SetVoicingMode",   I: (int)mode));
    public void SetF0Style     (TiF0Style style)     => Send(new HostCommand("SetF0Style",       I: (int)style));
    public void SetSpeakingMode(TiSpeakingMode mode) => Send(new HostCommand("SetSpeakingMode",  I: (int)mode));
    public void SetF0Range     (int value)           => Send(new HostCommand("SetF0Range",       I: value));
    public void SetF0Perturb   (int value)           => Send(new HostCommand("SetF0Perturb",     I: value));
    public void SetVowelFactor (int value)           => Send(new HostCommand("SetVowelFactor",   I: value));
    public void SetGlottalSource(TiGlottalSource s)  => Send(new HostCommand("SetGlottalSource", I: (int)s));

    // ── Internal ──────────────────────────────────────────────────────────────

    private void Send(HostCommand cmd)
    {
        if (_stdin is null) return;
        try { _stdin.WriteLine(JsonSerializer.Serialize(cmd, JsonOpts)); }
        catch { /* host died */ }
    }

    private void ReadLoop()
    {
        try
        {
            while (_host?.StandardOutput.ReadLine() is { } line)
            {
                var evt = JsonSerializer.Deserialize<HostEvent>(line, JsonOpts);
                if (evt is null) continue;
                switch (evt.Evt)
                {
                    case "OpenResult":
                        _openSuccess = evt.Success;
                        _openAck.Set();
                        break;
                    case "SpeakStarted":
                        IsSpeaking = true;
                        SpeakStarted?.Invoke(this, EventArgs.Empty);
                        break;
                    case "SpeakCompleted":
                        IsSpeaking = false;
                        SpeakCompleted?.Invoke(this, EventArgs.Empty);
                        break;
                    case "Error":
                        Error?.Invoke(this, evt.Message ?? "Unknown error");
                        break;
                }
            }
        }
        catch { /* pipe closed — host exited */ }
    }

    private void KillHost()
    {
        try { _stdin?.Close(); } catch { }
        try { _host?.Kill(); }   catch { }
    }
}

// Protocol types — internal to this assembly, mirrored in TiSpeech.Host
internal record HostCommand(string Cmd, string? S = null, int I = 0, bool B = false, uint U = 0);
internal record HostEvent  (string Evt, bool Success = false, string? Message = null);
