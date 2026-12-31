<p align="center">
  <img src="../macos/AppIcon.png" alt="VitroMesh 图标" width="144" />
</p>

<h1 align="center">VitroMesh</h1>

<p align="center">
  功能节制、小巧、极速的原生 C++ 多网格、轮廓线与点云透明查看器（基于 <a href="https://github.com/nmwsharp/polyscope">Polyscope</a>）。
</p>

<p align="center">
  <a href="../README.md">English</a> &nbsp;|&nbsp; <strong>简体中文</strong>
</p>

<p align="center">
  <img src="screenshot.png" alt="VitroMesh 实机界面截图" width="100%" />
</p>

## 功能特点
- **小巧极速**：原生 C++17 Release 编译（ThinLTO / WPO + 符号剥离），零第三方运行时依赖（macOS `.app` 仅约 `6.6 MB`，Windows 单文件压缩包约 `3 MB`），毫秒级加载 25 万+ 面网格与数十条轮廓曲线。
- **克制扁平的专业交互 UI（深色 / 浅色 / 跟随系统主题）**：
  - **统一顶部操作栏**：打开文件/目录、清空、复位视角（`R`）、透视/正交切换（`O`）、实时 3D 剖切面（`X`）、高清视口截图、全局批量透明度快捷条（`100% | 50% | 25%`）、独立设置弹窗（`Cmd/Ctrl + ,`）、深浅主题切换以及右侧栏一键收起（`Tab`），全部按钮支持悬停提示与点击微动效。
  - **高密度右侧 `图层 (LAYERS)` 列表**（可一键收起实现 100% 全宽视口）：参考 MeshLab 使用几何图标的**实心 / 暗淡空心**直观表示显隐（点击切换显隐，`Alt + 点击` 独显）；行尾内嵌按比例填充的**透明度百分比拖拽条**（左右拖动调节，双击切换 `50% / 100%`）；选中/悬停行渐进浮现线框、独显与移除快捷图标；内置实时搜索过滤（`Cmd/Ctrl + F`）与全显/全隐开关。
  - **下方 `属性 (PROPERTIES)` 面板**：集中调节当前选中图层的不透明度、着色（`平滑 / 平面`）、颜色与顶点色（`纯色 / 顶点`）、线框开关与可拖拽线宽、背面策略（`一致 / 区分 / 剔除`）、曲线/点云粗细，以及「应用到可见图层」。
- **远程 SSH 文件夹浏览（可选）**：
  - 在 **设置 → 通用 → 启用远程 SSH 浏览** 中按需开启（默认关闭，不打扰纯本地使用）；开启后右侧边缘出现极简切换栏（`图层` / `远程 SSH`）。
  - 直接复用本机原生 OpenSSH（零第三方网络依赖），自动解析 `~/.ssh/config`（兼容 `Include`、`ProxyJump` 跳板机、密钥与 SSH Agent），并在 macOS 上通过 `ControlMaster` 复用长连接。
  - **可折叠主机树与 `Tab` 路径补全**：按主机折叠/展开已保存的远程目录历史（支持重启持久化与单条删除），点击主机行 `+` 可直接浏览单层子目录，输入路径时支持类似终端的 **`Tab` 自动补全**（唯一匹配自动补全、多匹配补全公共前缀与循环切换）。
  - **按需懒加载与本地缓存**：打开远程文件夹后直接跳转至 `图层` 面板列出所有支持的模型及大小，默认不自动下载，点击条目再后台压缩拉取（文件名下方显示细进度条并支持取消，二次访问命中本地 `size + mtime` 缓存秒开）；亦可在设置中开启「自动导入远程文件夹模型」。
- **同视窗支持多种三维几何对象**：
  - **表面网格**：`.stl`（二进制 & ASCII，自动焊接重复顶点）、`.ply`（支持顶点色）、`.obj`、`.off`
  - **纯线段 / 轮廓线**：含 `edge` 元素的 `.ply`、含 `l` 折线记录的 `.obj`、含 2 顶点元素的 `.off`
  - **纯点云**：无面无边的 `.ply` / `.obj` / `.off`，以及 `.xyz` / `.pts`
- **默认启用 Depth Peeling 顺序无关透明渲染**：多层半透明薄壳嵌套叠加清晰准确，无深度排序穿帮。

## 常用快捷键
| 快捷键 | 功能 |
| :--- | :--- |
| `Cmd/Ctrl + O` | 打开三维模型文件（支持多选） |
| `Cmd/Ctrl + F` | 按名称筛选图层 |
| `Cmd/Ctrl + ,` | 打开设置窗口 |
| `Cmd/Ctrl +` / `-` / `0` | 放大 / 缩小 / 重置界面缩放（`100%`） |
| `Tab` | 收起 / 展开右侧图层栏（100% 全宽预览） |
| `R` | 重置相机视角以完整显示所有图层 |
| `O` | 切换透视 / 正交投影 |
| `X` | 开启 / 关闭交互式 3D 剖切平面 |
| `H` | 隐藏 / 显示当前选中图层 |
| `W` | 开关当前选中网格的线框叠加 |
| `S` | 独显 / 恢复当前选中图层 |
| `↑` / `↓` | 切换选中上一个 / 下一个图层 |
| `Esc`（macOS 亦支持 `Cmd + W`） | 关闭设置弹窗 |

## 获取代码与编译

Polyscope 以 git submodule 形式引入在 `deps/polyscope` 下，克隆时请携带 `--recursive`：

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
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_POLICY_VERSION_MINIMUM=3.5
cmake --build build --parallel "$(sysctl -n hw.ncpu)"
```
编译产物：
- macOS 桌面应用包：`build/VitroMesh.app`（自带克莱因瓶玻璃图标，可双击运行或拖入 `/Applications`）
- 命令行可执行文件：`build/VitroMesh`

### Windows 11（x86_64 / amd64）编译
```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5
cmake --build build --parallel
```
编译产物：`build\VitroMesh.exe`（已静态链接 MSVC 运行时并嵌入 `.ico` 图标与版本信息，支持原生文件/目录选择弹窗）。

> [!NOTE]
> 本仓库已配置 GitHub Actions CI（[`.github/workflows/build.yml`](../.github/workflows/build.yml)），可自动构建并运行端到端测试，输出 **macOS Apple Silicon**（`.dmg` + `.zip`）与 **Windows 11 amd64**（`.zip`）成品；推送版本标签（如 `git tag v0.1.0 && git push origin v0.1.0`）会自动发布 GitHub Release。

## 使用方式

### 1. 桌面 App（推荐）
```bash
open build/VitroMesh.app
```
打开后可将多个 `.stl` / `.ply` / `.obj` / `.off` / `.xyz` / `.pts` 文件或整个文件夹直接拖入窗口，或点击顶栏打开按钮。

### 2. 命令行
```bash
# 同时加载多个网格 / 轮廓线 / 点云
./build/VitroMesh mesh1.stl contour.ply points.obj

# 加载整个文件夹，以浅色主题、简体中文与 50% 初始不透明度启动
./build/VitroMesh --light --lang zh --opacity 0.5 /path/to/meshes/
```
