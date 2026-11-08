<!-- datasheet:banner -->
<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset=".github/assets/banner-dark.svg">
    <img src=".github/assets/banner-light.svg" alt="fetch3d: A 3D spinning Apple-logo system fetch for macOS, in one dependency-free C file using sysctl and Mach APIs." width="100%">
  </picture>
</p>
<!-- /datasheet:banner -->

# fetch3d

A 3D spinning Apple-logo fetch for macOS. Best of both worlds:

- The rotating 3D ASCII relief style of [areofyl/fetch](https://github.com/areofyl/fetch) (which is Linux-only)
- Native macOS system info via `sysctl`/Mach APIs, like iFetch — no dependencies, single C file

The Apple logo's characters become a height map, rendered each frame as a rotating shaded 3D relief (donut.c style) in the classic six retro colors, with your live specs beside it: OS, host, kernel, uptime, brew package count, shell, terminal, CPU, GPU, memory, disk, local IP. Memory and uptime refresh live while it spins.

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
| **Build** | `make && ./fetch3d`; needs only the Xcode Command Line Tools |
| **Rendering** | Logo characters become a height map, drawn each frame as a shaded rotating 3D relief in six retro colours |
| **Terminals** | Truecolour in iTerm2, Ghostty, kitty and WezTerm; Terminal.app falls back to 256 colours |
| **Flags** | `--speed`, `--size`, `--frames`, `--no-info`, `--no-color`, `--rotate-y` |
<!-- /datasheet:figure -->

## Build & run

```sh
make
./fetch3d
```

Press any key or Ctrl-C to stop. Xcode Command Line Tools required (`xcode-select --install` if you don't have them).

## Install system-wide

```sh
sudo make install     # puts fetch3d in /usr/local/bin
```

Or per-user, no sudo: `make && cp fetch3d ~/bin/` (any dir on your PATH).

## Run on every new terminal

Add to `~/.zshrc`:

```sh
fetch3d --frames 90   # ~6 seconds of spin, then your prompt
```

## Options

| Flag | Effect |
|---|---|
| `-s, --speed <f>` | rotation speed (default 1.0) |
| `--size <f>` | logo scale |
| `--frames <n>` | stop after n frames |
| `--no-info` | logo only |
| `--no-color` | monochrome |
| `--rotate-y` | pure Y-axis spin, no wobble |

## Notes

- Truecolor terminals (iTerm2, Ghostty, kitty, WezTerm) get exact colors; Terminal.app falls back to 256-color automatically.
- Tested: renderer + Linux info path compiled and run; macOS info path syntax-checked against stub headers. If anything misbehaves on your Mac, run `cc -O2 -Wall -o fetch3d fetch3d.c -lm` and send me the errors.

## License

MIT. See [LICENSE](LICENSE).
