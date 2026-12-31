<p align="center">
  <img src="macos/AppIcon.png" alt="VitroMesh Icon" width="160" />
</p>

<h1 align="center">VitroMesh</h1>

<p align="center">
  功能节制、小巧、极速的原生 C++ 多网格透明查看器（基于 <a href="https://github.com/nmwsharp/polyscope">Polyscope</a>）。
</p>

## 功能特点
- **小巧极速**：原生 C++ 静态编译，无额外第三方运行时依赖，秒开多模型
- **同视窗加载多种几何对象**：
  - **表面网格 `[M]`**：`.stl`（二进制 & ASCII，自动焊接重复顶点以支持平滑着色）、`.ply`（含顶点色）、`.obj`、`.off`
  - **纯线段 / 轮廓线 `[L]`**：带 `edge` 元素的 `.ply`、带 `l` 线段/折线记录的 `.obj`、带 2 顶点元素的 `.off`（支持实时调节线半径）
  - **纯点云 `[P]`**：无面无边的 `.ply` / `.obj` / `.off`，以及 `.xyz` / `.pts`（支持顶点色与点半径调节）
- **逐对象独立透明度滑块**（`0.00` ~ `1.00`），默认启用 **Depth Peeling（Pretty 模式）**，多层半透明叠加无遮挡穿帮
- 每个对象支持独立显隐、取色器改色、**Solo** 独显、**Wire** 线框、**Smooth/Flat** 着色、**VColor** 顶点色开关、半径微调与移除
- 顶部提供批量透明度预设（含 **Meshes Only** 仅半透明表面网格而保留轮廓线/点云高亮）、全显/全隐、剖切面（Slice Plane）与视角复位
- 支持**直接拖拽多个文件或文件夹到窗口**、macOS 原生多选文件/目录对话框，以及命令行参数加载

## 获取代码与编译

Polyscope 以 git submodule 形式引入在 `deps/polyscope` 下，克隆时请带 `--recursive`：

```bash
git clone --recursive git@github.com:Mengman/VitroMesh.git
cd VitroMesh
```

如果已普通克隆，可补拉子模块：
```bash
git submodule update --init --recursive
```

### macOS（Apple Silicon）编译
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build build -j$(sysctl -n hw.ncpu)
```
编译完成后会同时生成：
- 命令行可执行文件：`build/VitroMesh`
- macOS 桌面应用包：`build/VitroMesh.app`（自带克莱因瓶玻璃图标，可双击打开或拖到 `/Applications`）

### Windows 11（x86_64 / amd64）编译
```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
```
编译产物位于 `build\Release\VitroMesh.exe`（已静态链接 MSVC 运行时并嵌入 `.ico` 图标，支持 Windows 原生文件/目录选择弹窗）。

> [!NOTE]
> 本仓库已配置 GitHub Actions CI（[`.github/workflows/build.yml`](.github/workflows/build.yml)），每次推送到 `main` 会自动构建 **macOS Apple Silicon**（`.dmg` + `.zip`）与 **Windows 11 amd64**（`.zip`）产物；推送 `v*` 标签（如 `git tag v1.0.0 && git push origin v1.0.0`）会自动发布 GitHub Release。

## 使用方式

### 1. 桌面 App（推荐）
```bash
open build/VitroMesh.app
```
打开后可将多个 `.stl` / `.ply` / `.obj` / `.off` / `.xyz` / `.pts` 文件或整个目录直接拖入视窗，或点击右侧 **Open Files...** / **Open Folder...**。

### 2. 命令行
```bash
# 加载多个网格 / 轮廓线 / 点云
./build/VitroMesh mesh1.stl contour.ply points.obj

# 加载整个文件夹，并指定初始透明度
./build/VitroMesh --opacity 0.5 /path/to/meshes/
```
