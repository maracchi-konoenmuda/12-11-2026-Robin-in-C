# Robin Live Body Viewer

**English** | [简体中文](README.zh-CN.md)

A standalone, real-time 3D viewer for Robin built in pure **C11 + Direct3D 11 (HLSL)**.  
No installation, game engine, Python, or external DLLs required.

> **Note:** This repository distributes the prebuilt Windows 64-bit viewer and asset pack via [GitHub Releases](https://github.com/maracchi-konoenmuda/12-11-2026-Robin-in-C/releases/latest).

## Download & Run

1. Download **`robin_live-win64.zip`** from the [Latest Release](https://github.com/maracchi-konoenmuda/12-11-2026-Robin-in-C/releases/latest).
2. Extract the archive. Keep `robin_live.exe` and the `pack/` folder together in the same directory:
   ```text
   robin_live/
   ├── robin_live.exe
   ├── README.txt
   └── pack/
       ├── robin.pack
       ├── look.side
       └── textures/
   ```
3. Double-click `robin_live.exe`.  
   *(A console window opens alongside the 3D window showing status and controls.)*

## Requirements

- **OS:** Windows 10 or 11 (64-bit)
- **CPU:** x86-64 with FMA3 support (most CPUs from 2013 onward)
- **GPU:** Direct3D 11 (Feature Level 11.0+) supporting 8x MSAA on `RGBA16F` (~450 MB VRAM at 1080p)

## Controls

### Mouse

| Action | Control |
| --- | --- |
| Orbit camera | Left drag |
| Zoom (full body ↔ face close-up) | Mouse wheel |
| Pan camera | Right / Middle drag |

### Camera

| Key | Action |
| --- | --- |
| `F1` | Full body view |
| `F2` | Waist-up view |
| `F3` | Face close-up |
| `F4` | View from behind |
| `Home` / `R` / `0` | Reset to start-up view |
| `T` | Toggle camera follow head |

### Gestures & Moods

| Key | Action |
| --- | --- |
| `Left` / `Right` | Select gesture set |
| `Enter` / `G` | Play selected gesture (2 s hold) |
| `Shift + Enter` | Play and hold gesture until `U` is pressed |
| `U` | Release held gesture |
| `I` | Return to idle |
| `Backspace` / `X` | Interrupt current gesture (back to idle) |
| `1` – `7` | Play gesture by mood: `1` calm · `2` warm · `3` cheerful · `4` serious · `5` urgent · `6` concerned · `7` surprised |

### Face, Eyes & Mouth

| Key | Action |
| --- | --- |
| `L` | Look at camera on/off *(on by default)* |
| `F` | Cycle face poses (14 poses, then off) |
| `B` | Blink now |
| `A` | Automatic blinks on/off *(on by default)* |
| `M` | Mouth vowel test on/off (`a e i o u`, no audio) |

### Playback & Switches

| Key | Action |
| --- | --- |
| `Space` / `P` | Pause / resume *(camera and switches still work while paused)* |
| `H` | Skirt hand-collision correction on/off |
| `J` | Skirt forearm-collision correction on/off *(includes hands)* |
| `K` | Eye squash on blinks on/off |
| `O` | Idle eye glance on/off |
| `Esc` | Quit |

## Command-Line Flags

```powershell
robin_live.exe --size 1920x1080   # Start with a custom window size
robin_live.exe --root-motion      # Allow clips to travel instead of staying in place
robin_live.exe --no-blinks        # Start with automatic blinks disabled
robin_live.exe --keys             # Print the control list and exit
```

## License

See [LICENSE](LICENSE) for details.
