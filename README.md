<p align="center">
  <img src="macos/AppIcon.png" alt="VitroMesh Icon" width="160" />
</p>

<h1 align="center">VitroMesh</h1>

<p align="center">
  功能节制、小巧、极速的原生 C++ 多网格透明查看器（基于 <a href="https://github.com/nmwsharp/polyscope">Polyscope</a>）。
</p>

## 功能特点
- **小巧极速**：原生 C++ 静态编译，无额外第三方运行时依赖，秒开多模型
- **现代极简交互 UI（支持 Dark / Light 一键切换）**：
  - **顶部单行操作栏**：打开文件/目录、清空、复位视角（`R`）、透视/正交切换（`O`）、实时剖切面（`X`）、高清视窗截图、批量透明度快捷条（`100% / 50% / 25%`）、透明与渲染设置弹窗（Depth Peel 层数/模式、地面网格）、深浅主题切换、以及右侧栏一键收起（`Tab`），全按钮自带 Hover 提示与点击微动效
  - **右侧高密度 `LAYERS` 列表**（可一键收起使 3D 视窗占满 100% 宽度）：参考 MeshLab 直接用几何图标的**实心 / 暗淡空心**表示显隐（点击图标即切显隐，`Alt+点击` 独显）；行尾内嵌按比例填充的**透明度百分比拖拽条**（左右拖直接调节，双击切换 `50% / 100%`）；选中/悬停行渐进浮现线框、独显与移除快捷图标；内置搜索过滤与全显/全隐开关
  - **下方 `PROPERTIES` 属性区**：集中调节当前选中对象的透明度、着色（`Smooth / Flat`）、颜色与顶点色（`Uniform / Vertex`）、线框开关与线宽、背面策略（`Same / Diff / Cull`）、曲线/点云半径，以及 `Apply to visible` 批量应用
- **同视窗支持多种几何对象**：
  - **表面网格**：`.stl`（二进制 & ASCII，自动焊接重复顶点）、`.ply`（含顶点色）、`.obj`、`.off`
  - **纯线段 / 轮廓线**：带 `edge` 元素的 `.ply`、带 `l` 线段/折线记录的 `.obj`、带 2 顶点元素的 `.off`
  - **纯点云**：无面无边的 `.ply` / `.obj` / `.off`，以及 `.xyz` / `.pts`
- **默认启用 Depth Peeling 顺序无关透明渲染**，多层半透明网格嵌套叠加无遮挡穿帮
- 支持直接拖拽多个文件或文件夹到窗口、macOS / Windows 原生多选文件与目录对话框，以及命令行加载

## 常用快捷键
| 快捷键 | 功能 |
| :--- | :--- |
| `Tab` | 收起 / 展开右侧 `LAYERS` 面板（100% 全宽预览） |
| `R` | 复位相机视角 |
| `O` | 切换透视 / 正交投影 |
| `X` | 开启 / 关闭 3D 剖切面 |
| `H` | 隐藏 / 显示当前选中对象 |
| `W` | 开关当前选中网格的线框叠加 |
| `S` | 独显 / 恢复当前选中对象 |
| `Cmd/Ctrl + O` | 打开文件对话框 |
| `Cmd/Ctrl + F` | 打开并聚焦图层搜索过滤 |
| `↑` / `↓` | 切换上一个 / 下一个图层 |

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
> 本仓库已配置 GitHub Actions CI（[`.github/workflows/build.yml`](.github/workflows/build.yml)），每次推送到 `main` 会自动构建并运行端到端测试，输出 **macOS Apple Silicon**（`.dmg` + `.zip`）与 **Windows 11 amd64**（`.zip`）产物；推送 `v*` 标签（如 `git tag v1.0.0 && git push origin v1.0.0`）会自动发布 GitHub Release。

## 使用方式

### 1. 桌面 App（推荐）
```bash
open build/VitroMesh.app
```
打开后可将多个 `.stl` / `.ply` / `.obj` / `.off` / `.xyz` / `.pts` 文件或整个目录直接拖入视窗，或点击顶部打开文件/目录按钮。

### 2. 命令行
```bash
# 加载多个网格 / 轮廓线 / 点云
./build/VitroMesh mesh1.stl contour.ply points.obj

# 加载整个文件夹，以浅色主题启动并指定初始透明度
./build/VitroMesh --light --opacity 0.5 /path/to/meshes/
```
