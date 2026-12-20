# Screen Interlude · 屏间片刻

**English** · [简体中文](README.cn.md)

Screen Interlude is a lightweight break reminder for Windows. A translucent overlay gradually dims the screen to ease the transition into a break. When you are ready to resume work, move the mouse or press a key to fade out the overlay.

## Features

- **Advance notice and gradual dimming.** A notice in the lower-right corner gives you time to finish the current task. When the break is due, a translucent overlay gradually dims the screen as a cue to look away.
- **Mouse and keyboard dismissal.** Once the overlay has fully faded in, you can end the break at any time. Move the mouse beyond the configured distance or press a key to fade out the overlay.
- **Full-screen delay and inactivity.** Breaks can be deferred while an app is in full screen. Leaving full screen within the delay limit starts the break. The timer can stop after a period of inactivity and start a new interval when you resume using the computer. It can also continue running during full-screen use.
- **Break and display settings.** Set the break interval, target duration, and advance notice time. Advanced settings include opacity, fade durations, and notice display time.
- **Break history.** Open the health summary from the tray menu to review up to 20 recent break records and see which breaks you completed.
- **Built-in tests.** Open **Tests…** in Settings to preview notices and the overlay or run the full break sequence. Tests use the current form values without saving them or adding entries to the break history.

## Download and run

1. Download `ScreenInterlude-<version>-Windows-x64.zip` from [Releases](https://github.com/slslllll/ScreenInterlude/releases/latest). The app supports 64-bit Windows 10 and Windows 11.
2. Extract the ZIP to a writable folder and run `ScreenInterlude.exe`. The Settings window opens on first launch. Right-click the system tray icon to open Settings, start a break, or pause reminders.

## Build from source

Add the `g++` and `windres` tools from a 64-bit MinGW-w64 toolchain with C++17 support to your `PATH`. Run this command in PowerShell from the repository root.

```powershell
.\source\build-gcc.ps1
```

The build places `ScreenInterlude.exe` in the repository root.
