# .NET Monitor

A tiny C++ utility which kills `.NET Host` processes taking excessive resources.

## Function

Every 5 minutes, processes are enumerated with frequent yielding and `.NET Host` processes running for over 1 hour and taking over 2 GBs of RAM are killed. `dotnetmon` installs itself into the tray, from where it can be killed.
The process is designed to be extremely lightweight, it weighs just 100 KBs and allocates about 2 MBs of memory.

## Usage

```bash
dotnetmon /install # enables autostart via SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run
dotnetmon /uninstall # removes autostart
dotnetmon # starts the application
```

## Building

Run `build.bat`.

## Prebuilt Binaries

See [releases](https://github.com/lofcz/dotnetmon/releases).
