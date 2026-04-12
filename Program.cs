using System.Collections.Concurrent;
using System.Runtime.InteropServices;
using System.Text.Json;
using System.Text.Json.Serialization;
using TiSpeech;

// ── stdout: auto-flush so the client reads events immediately ─────────────────
var stdout = new StreamWriter(Console.OpenStandardOutput(), System.Text.Encoding.UTF8)
    { AutoFlush = true };
Console.SetOut(stdout);

var jsonOpts = new JsonSerializerOptions
    { DefaultIgnoreCondition = JsonIgnoreCondition.WhenWritingNull };

var sendLock = new object();
void Send(HostEvent evt)
{
    lock (sendLock)
        Console.WriteLine(JsonSerializer.Serialize(evt, jsonOpts));
}

// ── All engine calls must run on the pump thread ──────────────────────────────
// TIBASE32.DLL opens waveOut with CALLBACK_WINDOW on whatever thread calls
// SVOpenSpeech. MM_WOM_DONE buffer-completion messages are posted to that
// thread's queue. If that thread never calls GetMessage, audio stops after the
// two pre-queued buffers drain. Fix: dispatch every engine call to the one
// thread that runs the GetMessage loop.

const uint WM_USER_ACTION = 0x0400;
var actionQueue = new ConcurrentQueue<Action>();
int pumpThreadId = 0;
var pumpThreadIdReady = new ManualResetEventSlim(false);

void Dispatch(Action action)
{
    actionQueue.Enqueue(action);
    Win32.PostThreadMessage(pumpThreadId, WM_USER_ACTION, IntPtr.Zero, IntPtr.Zero);
}

T DispatchSync<T>(Func<T> func)
{
    T result = default!;
    var done = new ManualResetEventSlim(false);
    actionQueue.Enqueue(() =>
    {
        try   { result = func(); }
        finally { done.Set(); }
    });
    Win32.PostThreadMessage(pumpThreadId, WM_USER_ACTION, IntPtr.Zero, IntPtr.Zero);
    done.Wait();
    return result;
}

// ── Pump thread: owns the engine and pumps Win32 messages ────────────────────
TiSpeechEngine? engine = null;

var pumpThread = new Thread(() =>
{
    pumpThreadId = Win32.GetCurrentThreadId();
    pumpThreadIdReady.Set();

    engine = new TiSpeechEngine();
    engine.SpeakStarted   += (_, _) => Send(new HostEvent("SpeakStarted"));
    engine.SpeakCompleted += (_, _) => Send(new HostEvent("SpeakCompleted"));
    engine.Error          += (_, m) => Send(new HostEvent("Error", Message: m));

    while (Win32.GetMessage(out var msg, IntPtr.Zero, 0, 0) > 0)
    {
        if (msg.message == WM_USER_ACTION)
        {
            while (actionQueue.TryDequeue(out var action))
                action();
        }
        else
        {
            Win32.TranslateMessage(ref msg);
            Win32.DispatchMessage(ref msg);
        }
    }
});
pumpThread.SetApartmentState(ApartmentState.STA);
pumpThread.IsBackground = true;
pumpThread.Start();
pumpThreadIdReady.Wait();

// ── Command loop ──────────────────────────────────────────────────────────────
while (Console.In.ReadLine() is { } line)
{
    var cmd = JsonSerializer.Deserialize<HostCommand>(line, jsonOpts);
    if (cmd is null) continue;

    switch (cmd.Cmd)
    {
        case "Open":
            var ok = DispatchSync(() => engine!.Open(cmd.S!, (TiLanguageFlags)cmd.U));
            Send(new HostEvent("OpenResult", Success: ok));
            break;
        case "Close":           Dispatch(() => engine!.Close());                                   break;
        case "Speak":           Dispatch(() => engine!.Speak(cmd.S!, cmd.B));                      break;
        case "Stop":            Dispatch(() => engine!.Stop());                                    break;
        case "Pause":           Dispatch(() => engine!.Pause());                                   break;
        case "Resume":          Dispatch(() => engine!.Resume());                                  break;
        case "SetPersonality":  Dispatch(() => engine!.SetPersonality((TiPersonality)cmd.I));      break;
        case "SetPitch":        Dispatch(() => engine!.SetPitch(cmd.I));                           break;
        case "SetRate":         Dispatch(() => engine!.SetRate(cmd.I));                            break;
        case "SetLanguage":     Dispatch(() => engine!.SetLanguage((TiLanguage)cmd.I));            break;
        case "SetVoicingMode":  Dispatch(() => engine!.SetVoicingMode((TiVoicingMode)cmd.I));      break;
        case "SetF0Style":      Dispatch(() => engine!.SetF0Style((TiF0Style)cmd.I));              break;
        case "SetSpeakingMode": Dispatch(() => engine!.SetSpeakingMode((TiSpeakingMode)cmd.I));    break;
        case "SetF0Range":      Dispatch(() => engine!.SetF0Range(cmd.I));                         break;
        case "SetF0Perturb":    Dispatch(() => engine!.SetF0Perturb(cmd.I));                       break;
        case "SetVowelFactor":  Dispatch(() => engine!.SetVowelFactor(cmd.I));                     break;
        case "SetGlottalSource":Dispatch(() => engine!.SetGlottalSource((TiGlottalSource)cmd.I));  break;
    }
}

Dispatch(() => engine!.Dispose());

// ── Protocol types (internal to Host) ────────────────────────────────────────
record HostCommand(string Cmd, string? S = null, int I = 0, bool B = false, uint U = 0);
record HostEvent  (string Evt, bool Success = false, string? Message = null);

// ── Win32 P/Invokes ───────────────────────────────────────────────────────────
static class Win32
{
    [StructLayout(LayoutKind.Sequential)]
    public struct MSG
    {
        public IntPtr hwnd;
        public uint   message;
        public IntPtr wParam;
        public IntPtr lParam;
        public uint   time;
        public int    ptX, ptY;
    }

    [DllImport("user32.dll")]
    public static extern int    GetMessage      (out MSG lpMsg, IntPtr hWnd, uint min, uint max);
    [DllImport("user32.dll")]
    public static extern bool   TranslateMessage(ref MSG lpMsg);
    [DllImport("user32.dll")]
    public static extern IntPtr DispatchMessage (ref MSG lpMsg);
    [DllImport("user32.dll")]
    public static extern bool   PostThreadMessage(int idThread, uint msg, IntPtr wParam, IntPtr lParam);
    [DllImport("kernel32.dll")]
    public static extern int    GetCurrentThreadId();
}
