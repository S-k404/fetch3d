<!-- datasheet:banner -->
<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset=".github/assets/banner-dark.svg">
    <img src=".github/assets/banner-light.svg" alt="fetch3d: A 3D spinning Apple-logo system fetch for macOS, Linux and Windows 11, in one dependency-free C file using native OS APIs." width="100%">
  </picture>
</p>
<!-- /datasheet:banner -->

# fetch3d

**Your computer's specs, spinning in 3D, in one C file with no dependencies.** It is neofetch's job, done the donut.c way.

A 3D spinning Apple-logo fetch for macOS, Linux and Windows 11. Best of both worlds:

- The rotating 3D ASCII relief style of [areofyl/fetch](https://github.com/areofyl/fetch) (which is Linux-only)
- Native system info, like iFetch (`sysctl`/Mach on macOS, `sysinfo` and `/proc` on Linux, the Win32 API on Windows), with no third-party dependencies and a single C file

The Apple logo's characters become a height map, rendered each frame as a rotating shaded 3D relief (donut.c style) in the classic six retro colours, with your live specs beside it.

<!-- datasheet:figure -->
## At a glance

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset=".github/assets/diagram-dark.svg">
    <img src=".github/assets/diagram-light.svg" alt="Block diagram: logo to height map to terminal" width="100%">
  </picture>
</p>

| Characteristic | Detail |
| --- | --- |
| **Build** | `make && ./fetch3d` (macOS/Linux) or `.\build.ps1 && .\fetch3d.exe` (Windows 11); single C file, no third-party deps |
| **Rendering** | Logo characters become a height map, drawn each frame as a shaded rotating 3D relief in six retro colours |
| **Terminals** | Truecolour in Windows Terminal, iTerm2, Ghostty, kitty and WezTerm; Terminal.app falls back to 256 colours |
| **Shows** | OS, host, kernel, uptime, packages (macOS), shell, display, terminal, CPU, GPU, memory, swap (macOS), disk, local IP, battery and locale |
| **Flags** | `--speed`, `--size`, `--frames`, `--no-info`, `--no-color`, `--rotate-y`, `-h` |
<!-- /datasheet:figure -->

## Quick start

**macOS / Linux:**

```sh
make && ./fetch3d      # needs the Xcode Command Line Tools on macOS: xcode-select --install
```

**Windows 11 (PowerShell — MSVC `cl`, MinGW `gcc`, or `clang`):**

```powershell
.\build.ps1
.\fetch3d.exe
```

Press any key or Ctrl-C to stop.

## What it shows

OS (macOS version or Windows 11 build/edition), host, kernel, uptime, package counts, shell, display, terminal, window manager, theme, CPU (performance and efficiency cores), GPU, memory, swap, disk, local IP, battery and locale, plus two rows of colour swatches. Memory and uptime refresh live every 2 seconds while the logo spins.

## Install system-wide

**macOS / Linux:**

```sh
sudo make install     # puts fetch3d in /usr/local/bin
./update.sh           # later: rebuild from source and reinstall (asks for sudo)
sudo make uninstall   # removes it again
```

Or per-user, no sudo: `make && cp fetch3d ~/bin/` (any directory on your PATH).

**Windows 11 (PowerShell):**

```powershell
.\build.ps1
# Copy fetch3d.exe to ~/.local/bin or any folder on your PATH:
Copy-Item fetch3d.exe "$HOME\.local\bin\"
```

## Typical application

Run it on every new terminal, for about six seconds, then get your prompt.

**macOS / Linux (`~/.zshrc`):**

```sh
fetch3d --frames 90
```

**Windows 11 (PowerShell `$PROFILE`):**

Add to your `$PROFILE` (e.g. `notepad $PROFILE`):

```powershell
fetch3d --frames 90
```

A few other ways to use it:

```sh
fetch3d --no-info                 # just the spinning logo
fetch3d --rotate-y --speed 0.5    # a slow, pure turntable spin
fetch3d --no-color --frames 1     # one monochrome frame, then stop
```

## Options

| Flag | Effect |
|---|---|
| `-s, --speed <f>` | rotation speed (default 1.0; zero or less falls back to 1.0) |
| `--size <f>` | logo scale (default 1.0; allowed above 0.1 up to 3.0, otherwise 1.0) |
| `--frames <n>` | stop after n frames |
| `--no-info` | logo only |
| `--no-color` | monochrome |
| `--rotate-y` | pure Y-axis spin, no wobble |
| `-h, --help` | print the flag list |

## Absolute maximum ratings

| Parameter | Limit |
|---|---|
| Dependencies | 0 (just libm and CoreGraphics on macOS; standard system libraries on Windows: ws2_32, iphlpapi, user32, advapi32) |
| Source files | 1 |
| `--size` | 3.0 |
| `--speed` | no maximum (you will get dizzy) |
| Colours | truecolour where the terminal has it, otherwise 256 |

## Errata

* Truecolour terminals (Windows Terminal, iTerm2, Ghostty, kitty, WezTerm) get exact colours; Terminal.app falls back to 256 colours automatically.
* On macOS the build links the CoreGraphics framework (the `Makefile` does this for you). A hand-typed `cc -O2 -o fetch3d fetch3d.c -lm` will fail to link there; add `-framework CoreGraphics`.
* Built for macOS (Apple Silicon and Intel) and Windows 11 (MSVC `cl`, MinGW `gcc`, or `clang`). On Linux the program builds as a test aid and shows a subset of fields.

## License

MIT. See [LICENSE](LICENSE).

<!-- datasheet:footer -->
---

<p align="center">
  <a href="https://github.com/S-k404/study-copilot">&larr; U12 study-copilot</a> &middot;
  <a href="https://github.com/S-k404/S-k404">SK-404 index</a> &middot;
  <a href="https://github.com/S-k404/ascii-dino">U14 ascii-dino &rarr;</a>
</p>
<!-- /datasheet:footer -->
