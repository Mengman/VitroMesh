<p align="center">
  <img src="macos/AppIcon.png" alt="VitroMesh Icon" width="144" />
</p>

<h1 align="center">VitroMesh</h1>

<p align="center">
  A minimalist, small, blazing-fast native C++ viewer for translucent multi-mesh, curve &amp; point-cloud inspection — powered by <a href="https://github.com/nmwsharp/polyscope">Polyscope</a>.
</p>

<p align="center">
  <strong>English</strong> &nbsp;|&nbsp; <a href="docs/README.zh-CN.md">简体中文</a>
</p>

<p align="center">
  <img src="docs/screenshot.png" alt="VitroMesh UI Screenshot" width="100%" />
</p>

## Highlights
- **Tiny & Blazing-Fast**: Pure native C++17 Release build with ThinLTO / WPO and zero third-party runtime dependencies (~6.6 MB macOS `.app`, ~3 MB Windows single-file ZIP). Loads 250k+ face meshes and dozens of contour curves in milliseconds.
- **Restrained, Flat Pro UI (Dark / Light / System Theme)**:
  - **Unified Top Toolbar**: Open files/folders, Clear All, Reset Camera (`R`), Perspective/Orthographic toggle (`O`), interactive 3D Slice Plane (`X`), PNG viewport screenshot, global batch opacity presets (`100% | 50% | 25%`), Settings modal (`Cmd/Ctrl + ,`), Theme toggle, and collapsible Sidebar toggle (`Tab`) — with delayed hover tooltips and subtle micro-animations.
  - **Ultra-Compact `LAYERS` Inspector** (collapsible for 100%-width viewport): Solid vs. hollow geometric icons indicate visibility at a glance (click icon to toggle, `Alt + Click` to Solo); inline proportional opacity scrubber pills (`drag` to scrub, `double-click` to toggle `50% / 100%`); hover/selected progressive actions (`Wireframe`, `Solo`, `Remove`); real-time filter search (`Cmd/Ctrl + F`) and Show/Hide All.
  - **Focused `PROPERTIES` Pane**: Per-layer opacity, Smooth/Flat shading, uniform color picker & vertex-color toggle, wireframe overlay with draggable edge width, Back-Face policy (`Same | Diff | Cull`), curve/point radius, plus `Apply to visible`.
- **Remote SSH Folder Explorer (Optional)**:
  - Opt-in via **Settings → General → Enable Remote SSH** (off by default to keep the local UI minimal). Adds a slim right-edge icon rail (`Layers` / `Remote SSH`).
  - Uses the system's native OpenSSH directly (zero extra dependencies) — automatically reads `~/.ssh/config` (including `Include`, `ProxyJump`, keys, and SSH agent) and reuses persistent multiplexed connections (`ControlMaster` on macOS).
  - **Collapsible Host Tree & `Tab` Path Auto-Completion**: Expand/collapse hosts, keep persistent folder bookmarks (with per-entry hover remove), browse single-level subdirectories, or type remote paths with terminal-style **`Tab` completion** (single match, longest common prefix, and candidate cycling).
  - **On-Demand Lazy Loading & Local Cache**: Opening a remote folder lists all supported 3D files directly in `LAYERS` without blocking downloads; click any item to stream-download with an inline progress bar and local `size + mtime` cache (or toggle **Auto-Import Remote Folder** in Settings to download automatically).
- **Multi-Geometry Support in One Viewport**:
  - **Surface Meshes**: `.stl` (binary & ASCII with vertex welding), `.ply` (with optional vertex colors), `.obj`, `.off`
  - **Curves / Contours**: `.ply` (`element edge`), `.obj` (`l` polylines), `.off` (2-vertex edges)
  - **Point Clouds**: face-free `.ply` / `.obj` / `.off`, plus `.xyz` / `.pts`
- **Accurate Multi-Layer Transparency**: Order-Independent Transparency (**Depth Peeling**) enabled by default so overlapping translucent shells render cleanly without sorting artifacts.

## Keyboard Shortcuts
| Shortcut | Action |
| :--- | :--- |
| `Cmd/Ctrl + O` | Open 3D files (multi-select) |
| `Cmd/Ctrl + F` | Filter layers by name |
| `Cmd/Ctrl + ,` | Open Settings modal |
| `Cmd/Ctrl +` / `-` / `0` | Scale UI larger / smaller / reset `100%` |
| `Tab` | Collapse / expand right `LAYERS` sidebar |
| `R` | Reset camera view to fit all layers |
| `O` | Toggle Perspective / Orthographic projection |
| `X` | Toggle interactive 3D Slice Plane |
| `H` | Hide / show selected layer |
| `W` | Toggle wireframe overlay on selected mesh |
| `S` | Solo / restore selected layer |
| `↑` / `↓` | Select previous / next layer |
| `Esc` (`Cmd + W` on macOS) | Close Settings modal |

## Build from Source

Polyscope is included as a git submodule at `deps/polyscope`. Clone with `--recursive`:

```bash
git clone --recursive git@github.com:Mengman/VitroMesh.git
cd VitroMesh
```

If you already cloned without submodules:
```bash
git submodule update --init --recursive
```

### macOS (Apple Silicon)
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_POLICY_VERSION_MINIMUM=3.5
cmake --build build --parallel "$(sysctl -n hw.ncpu)"
```
Build outputs:
- Standalone app bundle: `build/VitroMesh.app` (signed ad-hoc with Klein-bottle glass icon; drag into `/Applications` or launch directly)
- CLI executable: `build/VitroMesh`

### Windows 11 (x86_64 / amd64)
```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5
cmake --build build --parallel
```
Output executable: `build\VitroMesh.exe` (statically linked MSVC runtime, embedded icon, native Win32 file/folder dialogs).

> [!NOTE]
> GitHub Actions CI ([`.github/workflows/build.yml`](.github/workflows/build.yml)) builds and runs automated end-to-end tests on **macOS Apple Silicon** (`.dmg` + `.zip`) and **Windows 11 amd64** (`.zip`). Pushing a version tag (e.g., `git tag v0.1.0 && git push origin v0.1.0`) automatically publishes a GitHub Release.

## Usage

### Desktop App
```bash
open build/VitroMesh.app
```
Drag and drop any `.stl`, `.ply`, `.obj`, `.off`, `.xyz`, `.pts` files or entire folders directly into the window, or use the top toolbar Open buttons.

### Command Line
```bash
# Open multiple meshes, contour curves, and point clouds together
./build/VitroMesh mesh1.stl contour.ply points.obj

# Open an entire folder with Light theme, Simplified Chinese UI, and 50% initial opacity
./build/VitroMesh --light --lang zh --opacity 0.5 /path/to/meshes/
```
