# TiSpeech.Host

An x86 console application that hosts the `TiSpeechEngine` in a dedicated 32-bit process. It is the bridge between the 64-bit world and `TIBASE32.DLL`.

**This process is not intended to be launched directly.** It is spawned automatically by `TiSpeechClient` (from the TiSpeech.Client library). Consumer applications should use `TiSpeechClient` rather than dealing with this host process themselves.

## Why this exists

`TIBASE32.DLL` is a 32-bit native DLL. It can only be loaded by an x86 process. Rather than forcing consuming applications to compile as x86, the native code runs here in isolation. The parent process (AnyCPU or x64) communicates with this host over stdin/stdout using a line-delimited JSON protocol.

## Requirements

| Requirement | Detail |
|---|---|
| Platform | Windows only |
| Architecture | **x86** — this is the point of the project |
| Framework | .NET 10, `net10.0-windows` |
| Native DLLs | `TIBASE32.DLL`, `TIENG32.DLL`, etc. must be in the same folder as this executable |

## How it works

### 1. Startup

The host reads JSON commands from stdin and writes JSON events to stdout. Both streams are line-delimited, UTF-8, auto-flushed. The first command must be `Open`; until it arrives the engine is not initialised.

### 2. STA pump thread

`TIBASE32.DLL` is asynchronous — it buffers audio and sends completion messages back to the thread that called `SVOpenSpeech`. If that thread never pumps its message queue, audio drains after a couple of buffers and speech stops.

To handle this, the host creates a dedicated **STA thread** that:
1. Instantiates `TiSpeechEngine` (creating the hidden Win32 message window on this thread)
2. Runs a `GetMessage` loop to pump Win32 messages
3. Processes engine commands dispatched to it via an action queue

All engine calls — including `Open`, `Speak`, `Stop`, and every setter — are executed on this thread. A custom thread message (`WM_USER`, `0x0400`) wakes the loop whenever a new action is queued.

### 3. Command loop (main thread)

The main thread reads lines from stdin, deserialises each line as a `HostCommand`, and dispatches it:

- **`Open`** is dispatched synchronously (`DispatchSync`) — the main thread blocks until the engine responds, then writes `OpenResult` to stdout.
- All other commands are dispatched asynchronously (`Dispatch`) — the action is queued and the main thread continues reading stdin immediately. Events arrive later via the engine's event handlers.

The loop ends when stdin is closed (parent process exits or calls `Close`).

### 4. Event flow

Engine events (`SpeakStarted`, `SpeakCompleted`, `Error`) are wired on the pump thread. Their handlers write JSON event lines to stdout, which the parent's reader thread (inside `TiSpeechClient`) picks up and dispatches as managed .NET events.

## Protocol

See [TiSpeech.Client README](../TiSpeech.Client/README.md#ipc-protocol) for the full command/event reference.

## Build and deployment

TiSpeech.Host has `IsPublishable=false` in its project file — it is never published standalone. Instead, the consuming application's MSBuild targets build and deploy it automatically:

- **Debug / local runs:** `CopyTiSpeechHost` builds TiSpeech.Host (framework-dependent) and copies the output to `$(OutDir)x86\`.
- **Release publish:** `PublishTiSpeechHostSelfContained` publishes TiSpeech.Host as a self-contained `win-x86` executable and copies it to `$(PublishDir)x86\`. This ensures the host works on end-user machines that do not have the 32-bit .NET runtime installed.

The native DLLs (`TIBASE32.DLL` etc.) are copied into the same `x86\` folder by `CopyNativeTiDllsToOutput` / `CopyNativeTiDllsToPublish`. The host's working directory is set to that folder by `TiSpeechClient` when it spawns the process, so `TIBASE32.DLL` is on the DLL search path without any additional configuration.
