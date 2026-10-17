using System.Diagnostics;
using System.Text.Json;
using System.Text.Json.Serialization;

namespace TiSpeech;

/// <summary>
/// Drop-in replacement for <see cref="TiSpeechEngine"/> that communicates with
/// the x86 TiSpeech.Host.exe child process over stdin/stdout.
/// Allows the consuming application to run as AnyCPU / x64.
///
/// Implements <see cref="ITiSpeechBackend"/> so callers can hold this or the
/// portable <see cref="NativeTiSpeechBackend"/> without knowing which. The
/// member set was already the interface's shape; only the three diagnostic
/// members (<see cref="Name"/>, <see cref="Capabilities"/>,
/// <see cref="UnavailableReason"/>) are new, and they report what this backend
/// has actually achieved rather than guessing from the host OS.
/// </summary>
public sealed class TiSpeechClient : ITiSpeechBackend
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

    // ── ITiSpeechBackend diagnostics ──────────────────────────────────────────

    public string Name => "SoftVoice host (TiSpeech.Host, 32-bit)";

    /// <summary>
    /// Synthesis once — and only once — the out-of-process host is actually up:
    /// that host loads the original TIBASE32.DLL, so a successful
    /// <see cref="Open"/> is real end-to-end speech. Before then, and after a
    /// failure, this backend can do nothing, and says so.
    ///
    /// This deliberately does NOT report
    /// <see cref="TiEngineCapabilities.TextToPhonemes"/>: the host protocol
    /// exposes no phoneme-conversion command, so the client cannot convert text
    /// even on Windows. Phonemes come from <see cref="NativeTiSpeechBackend"/>
    /// instead, on every platform.
    /// </summary>
    public TiEngineCapabilities Capabilities =>
        IsOpen ? TiEngineCapabilities.Synthesis : TiEngineCapabilities.None;

    /// <summary>
    /// The last message this backend raised through <see cref="Error"/>, or null
    /// when it is open and working. Reporting what actually went wrong beats
    /// guessing from the operating system: the causes (unsupported platform,
    /// missing TiSpeech.Host.exe, host failed to launch, engine refused to open)
    /// are all distinct and all already produce their own message below.
    /// </summary>
    public string? UnavailableReason => IsOpen ? null : _lastError;

    private string? _lastError;

    private void Fail(string message)
    {
        _lastError = message;
        Error?.Invoke(this, message);
    }

    // ── Lifecycle ─────────────────────────────────────────────────────────────

    /// <summary>
    /// Launches TiSpeech.Host.exe from the <c>x86/</c> subdirectory next to
    /// this assembly, then opens the speech engine inside it.
    /// The native DLLs (TIBASE32.DLL etc.) must also be in that <c>x86/</c> folder.
    /// </summary>
    public bool Open(TiLanguageFlags languages = TiLanguageFlags.English)
    {
        ObjectDisposedException.ThrowIf(_disposed, this);
        if (IsOpen) return true;

        // The portable frontend must not try to execute a PE binary on Unix.
        // Replace this gate only when the reconstructed native synthesizer is ready.
        if (!OperatingSystem.IsWindows())
        {
            Fail("The original TiSpeech engine has not yet been fully ported to macOS/Linux. " +
                 "The supplied Windows DLLs cannot run natively. Native engine reconstruction is in progress.");
            return false;
        }

        var x86Dir   = Path.Combine(AppContext.BaseDirectory, "x86");
        var hostPath = Path.Combine(x86Dir, "TiSpeech.Host.exe");

        if (!File.Exists(hostPath))
        {
            Fail($"TiSpeech.Host.exe not found at: {hostPath}");
            return false;
        }

        _openAck.Reset();
        _openSuccess = false;
        try
        {
            _host = Process.Start(new ProcessStartInfo(hostPath)
            {
                UseShellExecute        = false,
                RedirectStandardInput  = true,
                RedirectStandardOutput = true,
                CreateNoWindow         = true,
                WorkingDirectory       = x86Dir,
            });
        }
        catch (Exception ex) when (ex is System.ComponentModel.Win32Exception or InvalidOperationException)
        {
            Fail($"Unable to start TiSpeech.Host: {ex.Message}");
            return false;
        }

        if (_host is null)
        {
            Fail("Unable to start TiSpeech.Host.");
            return false;
        }
        _stdin = _host.StandardInput;

        new Thread(ReadLoop) { IsBackground = true, Name = "TiSpeech.EventReader" }.Start();

        Send(new HostCommand("Open", S: x86Dir, U: (uint)languages));
        var acked = _openAck.Wait(TimeSpan.FromSeconds(5));
        if (!acked || !_openSuccess)
        {
            KillHost();
            // The host may already have reported a specific SoftVoice error
            // through the Error event; don't overwrite it with a vaguer one.
            if (_lastError is null)
                Fail(acked
                    ? "TiSpeech.Host started but the SoftVoice engine refused to open. Check that TIBASE32.DLL " +
                      "and a language DLL (TIENG32.DLL / TISPAN32.DLL) are in the x86 folder next to TiSpeech.Host.exe."
                    : "TiSpeech.Host did not respond within 5 seconds. It most likely exited on launch — the 32-bit " +
                      ".NET runtime or the SoftVoice DLLs may be missing next to TiSpeech.Host.exe.");
            return false;
        }

        _lastError = null;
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
                        Fail(evt.Message ?? "Unknown error");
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
