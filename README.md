# 琉璃跳棋 · GlassHop

> 一款用 **100% 纯 C17** 手工打造的 Windows 单机 1v1 玻璃弹珠跳棋（Chinese Checkers）桌面游戏。  
> 零外部框架、零第三方 DLL、零运行库安装——最终产物仅一个 **~293 KB** 的独立 `glass_hop.exe`。

![琉璃跳棋 · 选子连跳预览](docs/screenshots/selected.png)

## 特色与质感

### 1. 光追解析 3D 猫眼玻璃弹珠（Direct3D 11 + HLSL）
- **无棱角解析球体**：每颗弹珠在 Pixel Shader 中进行精确射线-球面求交与像素级边缘抗锯齿。
- **真实 3D 内部“猫眼叶片”**：沿 Snell 折射光线步进渲染内置扭曲双瓣叶片与丝绸叶脉；开局朝向整齐一致，随着每一步滚动与跳跃按真实位移轴实时更新 **3D 四元数姿态**，让 20 颗弹珠在棋局中自然呈现出各不相同的立体光影。
- **固定世界光源与彩色焦散**：球面窗格镜面高光、菲涅尔边缘反光与背光月牙亮弧均基于固定世界光源计算，并在实木棋盘凹孔上投射出**随跳跃高度动态扩散的彩色玻璃焦散光斑**。

### 2. 实木六角星棋盘与丝滑交互
- 带倒角厚度与黄铜镶线的 3D 实木六角星棋盘，内嵌 121 个球冠凹陷棋孔与柔和环境光遮蔽。
- **双视角平滑切换**：默认微倾 ~21.5° 立体桌面视角，一键平滑动画切换 0° 纯垂直俯视角。
- **直观连跳预览**：点击或拖拽选子后，所有合法落点泛起呼吸微光；悬停多步连跳目标时，实时绘制 **3D 发光抛物线连跳轨迹弧 + 中途落点序号（`1..N`）+ 连跳徽章**。
- **贴心辅助与个性化**：支持 **提示一步**、**完整悔棋**（连同 3D 滚转朝向一并还原）、**标准隔邻跳 / 对称远跳** 规则切换、**三档电脑难度**（轻松陪伴 / 标准对弈 / 高手挑战）、**3 种实木材质**（暖核桃木 / 浅枫木 / 原木竹）与 **5 种猫眼珠色**（琥珀红 / 琉璃蓝 / 翡翠绿 / 蜜糖金 / 紫水晶）。

### 3. 物理模态合成音效 + WASAPI 低延时音频
- 不打包任何 `.wav` / `.mp3` 资源，全部音效与背景音均由程序实时物理合成：
  - **玻璃弹珠模态合成**：多组非谐高频玻璃球共振模态 + 实木凹孔腔体低频共鸣 + 棋盘横向立体声声像定位。
  - **五声音阶连跳升调**：连续跳跃第 `1, 2, 3...` 步时清脆“叮咔”音高逐段攀升，反馈极度解压。
  - **轻柔琉璃风铃背景音**：程序合成的温暖五声音阶风铃与和声垫，随时可独立开关与调节音量。
- 纯 C **WASAPI** 共享模式事件驱动混音器（`"Pro Audio"` 高优先级线程 + 软限幅防削波 + 无音频设备自动静默降级）。

## 实机截图

| 暖核桃木 3D 开局视角 | 浅枫木 · 翡翠绿 · 纯俯视角连跳 |
| :---: | :---: |
| ![开局视角](docs/screenshots/opening.png) | ![纯俯视角](docs/screenshots/topdown.png) |

| 滑出式设置与战绩面板 |
| :---: |
| ![设置面板](docs/screenshots/settings.png) |

## 操作与快捷键

- **鼠标操作**：点击己方弹珠选子，再点击发光落点即可跳跃；亦支持直接**按住拖拽**至合法落点松手落子。
- **快捷键**：
  - `H`：提示一步
  - `Ctrl+Z` / `U`：悔棋
  - `V`：切换 3D 视角 / 纯俯视角
  - `M`：静音 / 恢复音效
  - `B`：开关背景音乐
  - `S` / `Esc`：打开或关闭设置面板（已选子时 `Esc` 优先取消选子）
  - `N`：开始新局

## 纯 C17 技术架构

```text
src/
├── core/    gh_types.h, gh_math.c, gh_storage.c         # 基础数学/四元数、零依赖 JSON 设置与战绩持久化
├── game/    gh_board.c, gh_rules.c, gh_ai.c, gh_session.c # 121孔六角星棋盘、标准/远跳规则、Alpha-Beta AI、状态机
├── audio/   gh_synth.c, gh_audio.c                      # 物理模态玻璃音效 + 五声音阶 BGM + 纯 C WASAPI 混音
├── render/  gh_d3d11.c, gh_shaders.h, gh_scene.c, gh_hud.c, gh_d2d_shim.h # D3D11 4xMSAA + HLSL + 纯C D2D/DWrite HUD
└── app/     gh_app.c, main.c, app.rc, app.manifest, app.ico # Per-Monitor V2 高DPI Win32 窗口与离屏渲染导出
tests/
└── test_main.c                                          # 纯 C 单元测试（棋盘、规则、AI、悔棋、存储、音频合成）
```

### 零第三方运行时依赖

主发布版本使用 MinGW-w64 静态链接 `-static-libgcc`，仅依赖 Windows 10/11 原生系统 DLL（无需安装 Visual C++ Redistributable）：

```text
AVRT.dll  d2d1.dll  d3d11.dll  D3DCOMPILER_47.dll  DWrite.dll
KERNEL32.dll  msvcrt.dll  ole32.dll  SHELL32.dll  USER32.dll
```

在无独立显卡或远程桌面环境下，渲染后端会自动回退至 Direct3D 11 WARP 软件光栅化运行。

## 构建说明

### MinGW-w64（主推荐，单 EXE ~293 KB）

需要 `gcc`（MinGW-w64）、`cmake` 与 `ninja`：

```powershell
cmake --preset mingw-x64-release
cmake --build --preset mingw-x64-release
ctest --preset mingw-x64-release --output-on-failure
# 产物位置: build-mingw-release\glass_hop.exe
```

### MSVC（Visual Studio Build Tools，`/MT` 静态运行时）

在 Visual Studio Developer Command Prompt（`vcvars64.bat`）中执行：

```cmd
cmake --preset msvc-x64-release
cmake --build --preset msvc-x64-release
ctest --preset msvc-x64-release --output-on-failure
```

### 离屏高质量截图模式（用于视觉回归验收）

```powershell
.\build-mingw-release\glass_hop.exe --screenshot selected out.png 1440 920
# 支持模式: opening | selected | topdown | settings | victory
```

## License

[MIT](LICENSE)
