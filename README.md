# TiSpeech.Client

A .NET 10 proxy library that lets **AnyCPU and x64 applications** use `TIBASE32.DLL` speech synthesis without targeting x86.

It is a drop-in replacement for `TiSpeechEngine` (from the TiSpeech library). Internally it spawns **TiSpeech.Host** — a self-contained x86 subprocess — and forwards all calls to it over a stdin/stdout JSON protocol.

## Why this exists

`TIBASE32.DLL` is a 32-bit native DLL. Any process that P/Invokes it must run as x86. Rather than force the entire application to compile as x86, `TiSpeechClient` isolates the native code in a separate x86 child process. The parent application can be AnyCPU, x64, or anything else.

## Requirements

| Requirement | Detail |
|---|---|
| Speech runtime | Windows only; native macOS/Linux engine reconstruction is unfinished |
| Framework | .NET 10, `net10.0` (library builds cross-platform) |
| Host binary | `TiSpeech.Host.exe` must be in an `x86\` subfolder next to your executable |
| Native DLLs | `TIBASE32.DLL`, `TIENG32.DLL`, etc. must also be in that `x86\` subfolder |

The host binary and native DLLs are copied automatically when building the OpenTalkIt app for Windows. For standalone use, build TiSpeech.Host separately (see its README).

On macOS/Linux, `Open()` currently returns `false` and raises `Error` with an explanation. It does not launch Windows executables, emulate the DLLs, or substitute system voices. The native reconstruction work is in [TiSpeech/native](../TiSpeech/native/).

## Project Setup

```xml
<ItemGroup>
  <ProjectReference Include="..\TiSpeech.Client\TiSpeech.Client.csproj" />
</ItemGroup>
```

No `PlatformTarget` change is required. TiSpeech.Client is AnyCPU.

## Quick Start

```csharp
using TiSpeech;

using var client = new TiSpeechClient();

client.Error += (_, msg) => Console.WriteLine($"Error: {msg}");
client.SpeakCompleted += (_, _) => Console.WriteLine("Done.");

// Open() launches TiSpeech.Host and waits up to 5 s for it to be ready.
if (client.Open())
{
    client.SetPersonality(TiPersonality.Female);
    client.SetVoicingMode(TiVoicingMode.Normal);
    client.SetF0Style(TiF0Style.Natural);
    client.SetRate(150);
    client.Speak("Hello, world!");
}
```

The call signature for `Open()` differs slightly from `TiSpeechEngine.Open()` — there is no `dllDirectory` parameter because the client always launches the host from the `x86\` subfolder next to the application, and the host sets its own DLL search path from its working directory.

## API Reference

`TiSpeechClient` mirrors the `TiSpeechEngine` interface exactly.

### Properties

| Property | Type | Description |
|---|---|---|
| `IsOpen` | `bool` | Host process alive and engine open |
| `IsSpeaking` | `bool` | Speech currently in progress |

### Events

| Event | Signature | Raised when |
|---|---|---|
| `SpeakStarted` | `EventHandler` | `Speak()` was accepted by the engine |
| `SpeakCompleted` | `EventHandler` | The engine finished speaking |
| `Error` | `EventHandler<string>` | Any engine call failed |

### Lifecycle

```csharp
bool Open(TiLanguageFlags languages = TiLanguageFlags.English)
```
Launches `TiSpeech.Host.exe` from `AppContext.BaseDirectory/x86/` and waits up to 5 seconds for it to initialise. Returns `true` on success. The `languages` bitmask controls which language DLLs are loaded in the host; only loaded languages can be switched to at runtime.

```csharp
void Close()
```
Sends a close command to the host and waits for it to exit gracefully (up to 2 seconds, then kills).

```csharp
void Dispose()
```
Calls `Close()`.

### Speech Control

```csharp
void Speak(string text, bool interrupt = true)
void Stop()
void Pause()
void Resume()
```

### Voice Parameters

All setters are fire-and-forget. See [TiSpeech.md](../TiSpeech/TiSpeech.md) for parameter details and valid ranges.

| Method | Description |
|---|---|
| `SetPersonality(TiPersonality)` | Voice character (0–19) |
| `SetLanguage(TiLanguage)` | Switch active language |
| `SetPitch(int)` | Pitch percentage (default 100, range 50–200) |
| `SetRate(int)` | Speaking rate percentage (default 150, range 50–300) |
| `SetVoicingMode(TiVoicingMode)` | Vocal effort: Normal / Breathy / Whispered |
| `SetF0Style(TiF0Style)` | Pitch contour: Natural / Monotone / Sung |
| `SetSpeakingMode(TiSpeakingMode)` | Text interpretation: Natural / Word / Spell / Number |
| `SetF0Range(int)` | Pitch variation range |
| `SetF0Perturb(int)` | Random pitch perturbation |
| `SetVowelFactor(int)` | Vowel quality scaling |
| `SetGlottalSource(TiGlottalSource)` | Low-level glottal model (advanced) |

## IPC Protocol

Commands and events are newline-delimited JSON on stdin/stdout. The protocol is internal and subject to change — consumers should use `TiSpeechClient`, not talk to the host directly.

**Commands (client → host stdin):**

| Command | Fields | Notes |
|---|---|---|
| `Open` | `S`: dllDirectory, `U`: language flags | Synchronous — client waits for `OpenResult` |
| `Close` | — | |
| `Speak` | `S`: text, `B`: interrupt | |
| `Stop` | — | |
| `Pause` | — | |
| `Resume` | — | |
| `SetPersonality` | `I`: personality index | |
| `SetPitch` | `I`: value | |
| `SetRate` | `I`: value | |
| `SetLanguage` | `I`: language value | |
| `SetVoicingMode` | `I`: mode value | |
| `SetF0Style` | `I`: style value | |
| `SetSpeakingMode` | `I`: mode value | |
| `SetF0Range` | `I`: value | |
| `SetF0Perturb` | `I`: value | |
| `SetVowelFactor` | `I`: value | |
| `SetGlottalSource` | `I`: source value | |

**Events (host stdout → client):**

| Event | Fields | Meaning |
|---|---|---|
| `OpenResult` | `Success`: bool | Engine open succeeded or failed |
| `SpeakStarted` | — | Speech accepted by engine |
| `SpeakCompleted` | — | Speech finished |
| `Error` | `Message`: string | Engine call failed |

## Deployment

At publish time the consuming project (e.g. OpenTalkIt) runs an MSBuild target that:
1. Publishes TiSpeech.Host as a **self-contained win-x86** executable
2. Copies the output to `publish/x86/`
3. Copies the native DLLs (`TIBASE32.DLL` etc.) into the same `x86/` folder

End-user machines do not need the 32-bit .NET runtime installed because the host is self-contained.
