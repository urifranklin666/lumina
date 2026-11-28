# Lumina

![Lumina Shader Studio](docs/screenshot.png)

**Lumina** is a standalone native desktop GLSL shader studio built for people who don't write shader math — with direct `.glsl` export into **SnapKam** (`~/.config/snapkam/effects/`) as well as standalone OpenGL ES 3.0 and Shadertoy shaders.

Every effect you build visually with layers, lens warps, color palettes, and optical polish compiles live on the GPU using the **exact same OpenGL ES 3.0 `EffectStage` pipeline as SnapKam** (`vec3 effect(vec2 uv)`, `pic(uv)`, `prev(uv)` trails, `uAmount` strength, `uSeed` click-to-reseed, and `All / Person / Background` masking).

## Features

- **No-Code Layer Stack**: Combine up to 6 visual layers (*Camera Picture*, *Prism Trails*, *Neon Edge Aura*, *Liquid Chrome*, *Stained Crystal*, *Aurora Clouds*, *Electric Plasma*, *3D Quantum Gyroid*, *3D Neon Portal*, *Synthwave Grid*, *Ocean Caustics*, *Hyperspace Warp*) with 7 blend modes and 12 cosine color palettes.
- **Lens & Space Warp**: Kaleidoscope mirror wheels (`2×`–`12×`), swirl/vortex twist, liquid ripples, fisheye lens, VHS tape tears, and pixel mosaic blocks.
- **One-Click SnapKam Integration**: Press **Save to SnapKam** (`Ctrl+S`) to write `<effect>.glsl` atomically into `~/.config/snapkam/effects/`. SnapKam picks it up live under **Effects → Yours**. Re-opening that `.glsl` in Lumina restores all of your visual layers and sliders.
- **Live Preview Backdrops**: Test effects on the animated **Studio Portrait** (with synthetic person mask for `All / Person / Background` preview), **Color Grid**, **Dark Canvas**, any **Photo**, or a live **Webcam**.
- **Export Anywhere**: Save `.glsl` files in **SnapKam**, **Standalone OpenGL ES 3.0**, or **Shadertoy** format, or export a **1080p PNG** frame snapshot.
- **Live GLSL Inspector (`C`)**: Watch clean, commented GLSL ES 3.0 code update in real time as you move sliders — or edit GLSL directly.

## Keyboard Shortcuts

| Key | Action |
| --- | --- |
| `Space` | Play / Pause animation |
| `Ctrl+S` | Save `.glsl` directly into SnapKam (`~/.config/snapkam/effects/`) |
| `Ctrl+Shift+S` | Open Export dialog (`.glsl` formats & 1080p PNG) |
| `Ctrl+O` | Open an existing `.glsl` file |
| `R` | **Surprise Me** — roll a fresh shader combination |
| `M` | **Mutate** — evolve current sliders by 15% |
| `C` | Toggle live GLSL code drawer |
| `1` / `2` / `3` | Switch right inspector tab (*Layer* / *Lens Warp* / *Polish*) |
| `Ctrl+Z` / `Ctrl+Shift+Z` | Undo / Redo |
| `?` | Show guide & keyboard shortcuts overlay |
| `Q` | Quit (prompts first if there are unsaved changes) |

## Build, Test & Install

```sh
./bin/build     # Compile native binary into build/lumina
./bin/test      # Run offscreen GPU + Qt Quick test suite
./bin/install   # Build and install Arch package + app launcher entry
```

## Headless CLI

Lumina includes display-free commands for scripting and agents (each supports `--json`):

```sh
lumina presets --json
lumina check path/to/effect.glsl --json
lumina export cyber-prism-trails -o my-trails.glsl --format snapkam --json
lumina install-snapkam cosmic-aurora --name "Cosmic Aurora" --json
lumina render synthwave-1984 -o preview.png --size 1280x720 --json
lumina skill install
```

## License

MIT
