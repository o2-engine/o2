## Application, the application wrapper
This class is the entry point of the engine. It is responsible for initializing all subsystems, for the game loop and for the application frame (a window on PC or a fullscreen application on other platforms).

A developer can subclass this class and override the functions responsible for the application's operation: `OnStarted`, `OnUpdate`, `OnFixedUpdate`, `OnDraw`, `OnActivated`/`OnDeactivated`, etc.

Frame parameters can also be changed: caption, size, etc., if supported on the current OS.

## Background and foreground
`SetActive(bool)` is how a platform says the application went out of sight or came back; once per change it calls `OnActivated`/`OnDeactivated`, the `onActivated`/`onDeactivated` callbacks and the `ApplicationEventsListener`s. `IsActive()` is false while the application is out of sight. Who calls it: Windows - the window's activation; iOS - the scene (or the application) entering the background and the foreground; Android - the activity's `onPause`/`onResume`, on the GL thread (the pause is queued before the GL thread stops); web games - a hidden or shown tab (not the web editor). macOS and Linux do not report it.

## Initialization
To start the application, an instance of the class is created and one or several methods are called depending on the platform: `Initialize`, `Launch`.

Internally, `BasicInitialize` is called one way or another, which initializes the subsystems.

The engine core is factored out into the base class `o2::Integration` (singleton `o2Integration`): it owns the subsystems, initializes them and processes the frame. `o2::Application` inherits from it, adding the platform window and input. When embedding o2 into another application, `Integration` can be used without the platform window and render part.

For unit tests there is a headless mode: `Integration::SetHeadless(true)` before initialization skips creating the window, render and UI styles.

## Update loop
It happens in the `ProcessFrame` method, which is called cyclically from the platform-specific part.

The lifecycle itself is a [coroutine](/Docs/en/Architecture/Utils/coroutines.md). `ProcessFrame` advances it one frame per call: on the first call `EnsureLifecycleStarted()` starts a lifecycle coroutine that runs `OnLifecycleLoad()` once (override it to load content), then loops `ProcessFrameBody()` — the frame update and draw — yielding via `co_await WaitNextFrame()` each frame. An exception escaping the frame body is logged and the rest of that frame is skipped (an open render is closed); three abandoned frames in a row terminate the process. Any other coroutine logs an escaped exception and terminates. Every frame it also pumps queued main-thread [jobs](/Docs/en/Architecture/Utils/jobs.md) under a time budget set by `SetMainThreadJobsQuota(seconds)` (negative = unlimited).

It measures the frame time for updating the internal subsystems. After that, FPS limiting happens if necessary. The measured time is clamped to `[minFrameDeltaTime, maxFrameDeltaTime]`; a positive `Integration::forcedFrameDeltaTime` replaces it with a fixed step — frame-by-frame recordings in tests play at game speed however long a frame takes to capture.

Then the engine subsystems are updated and rendering starts. After that, input processing runs.

Physics and the fixed scene update are processed with a fixed step (`fixedFPS`): the accumulated frame time is split into iterations with a constant dt. The fixed scene update skips actors switched off in the hierarchy together with their children, as the widgets' update does.

To inject code into the update or drawing loop, the `OnUpdate()`, `OnFixedUpdate()` and `OnDraw()` functions can be overridden

## Safe area
`GetSafeAreaInsets()` returns how far the rounded corners, the notch or the island, the status bar and the home
indicator reach into the content from each side, in the units of the content size; the platform reports them every
frame (`SetPlatformSafeAreaInsets`). The `SafeArea` widget lays the interface out by them, see
[UI](/Docs/en/Architecture/HighLevel/ui.md). The iOS view controller hides the status bar and the home indicator: the
game takes the whole screen. A camera actor whose frame changes (a new window size, a turned device) lays its children
out again.

## Background window
`Integration::SetBackgroundWindow(true)`, called before `Initialize()`, brings the window up without
making it key and keeps the application out of the Dock / task switcher (accessory activation policy
on macOS, `SW_SHOWNOACTIVATE` on Windows). The window keeps rendering, so screenshots and cursor
injection still work; the keyboard focus stays where the user left it. The rendered test runners use
it — a suite that grabs the focus on every launch makes the machine unusable while it runs.

On macOS the environment variable `O2_INVISIBLE_WINDOW` makes such a background window fully transparent and lets
the mouse through it, and the window is not kept inside the screen: a recording can ask for a frame bigger than
the display (a phone's 1080×2337) and gets it whole.

## Haptics
`o2::Haptics` (`o2.Haptics` in scripts) plays the haptic engine of the device: `Play(HapticFeedback)` - the standard
taps (`Selection`, `Light`, `Medium`, `Heavy`, `Success`, `Warning`, `Error`), `PlayNamed("tap")` - the same by name,
`Pulse(intensity, sharpness, duration)` - a knock of a given strength 0..1 that rumbles on and dies away over the
duration in seconds, `IsSupported()`. iOS plays the UIKit feedback generators and Core Haptics; Android the `Vibrator`:
the light taps are the system's own effects (Android 10+), the rest are waveforms of `MakeHapticPulseWave` /
`MakeHapticFeedbackWave` - strengths by the motor's amplitude control, without it a shorter knock for a weaker one; the
web `navigator.vibrate`; the desktops have none and the calls do nothing. Android needs
`android.permission.VIBRATE` in the manifest and the activity given to `AndroidPlatform::SetActivity` (a global
reference) before the first call. Call it from the main thread.

<details><summary>Example</summary>

```cpp
Haptics::Play(HapticFeedback::Success);
Haptics::Pulse(1.0f, 0.3f, 0.45f); // an explosion: a heavy knock and a rumble dying away
```
</details>

## Android: background
The activity calls `AndroidPlatform::SetPaused(true)` from its `onPause()` and `SetPaused(false)` from `onResume()`, on
the UI thread: the GL thread stops by itself, the audio device does not - `SetPaused` stops it
(`SoundSystem::SetSuspended`), so a hidden game neither plays its sounds nor spends the CPU on mixing them.
