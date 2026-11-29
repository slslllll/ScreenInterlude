# Screen Interlude · 屏间片刻

**English** · [简体中文](README.cn.md)

Screen Interlude is a lightweight break reminder for Windows. It gives you a heads-up before each break, then fades in a screen overlay to remind you to look away.

## Features

- **Custom break reminders.** Set the break interval, break goal, and how early you get a notice. Advanced settings let you adjust opacity, fade durations, and how long notices stay visible.
- **Full-screen and idle options.** Delay breaks in full-screen apps and start the break when you leave full screen. The timer can stop after inactivity and start a new interval when you return. You can also keep the timer running in full screen without input.
- **Break history.** Select the health summary in the tray menu to see up to 20 recent breaks that count toward your completion rate.
- **Built-in tests.** Open **Tests…** in Settings to preview the overlay and notices or try the full break flow. Tests use the values currently entered in Settings without saving them or adding to your break history.

## Download and run

1. Download `ScreenInterlude-<version>-Windows-x64.zip` from [Releases](https://github.com/slslllll/ScreenInterlude/releases/latest). The app supports 64-bit Windows 10 and Windows 11.
2. Extract the ZIP to a folder you can write to, then run `ScreenInterlude.exe`. Settings opens on the first launch. Right-click the system tray icon to reopen Settings, take a break, or pause reminders.
3. Once the overlay has fully faded in, move the mouse far enough or press a key to dismiss it.

## Build from source

Use a 64-bit MinGW-w64 toolchain with C++17 support and add `g++` and `windres` to your `PATH`. Open PowerShell in the repository root and run the following command.

```powershell
.\source\build-gcc.ps1
```

The build places `ScreenInterlude.exe` in the repository root.
