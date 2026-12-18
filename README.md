# WAWA PANDA

![WAWA PANDA 插件界面](Docs/Images/preview.png)

JUCE + CMake 哇音插件。单声道或立体声，支持 32 位和 64 位浮点处理。中央红色踏板在摄像头模式下实时显示扫频位置。摄像头经本地识别控制扫频，数据失效时平滑回到手动位置。0.7.1 为无法直接访问摄像头的 macOS 宿主提供独立摄像头助手。

## 原生界面

- 面板默认 720×420。右上角的「−」和「＋」在 75%–200% 之间切换，点击中间的比例恢复 100%。右下角也可拖动等比缩放。当前比例随插件状态保存，重新打开时恢复。窗口大小受宿主的插件窗口支持影响。
- 调大了标题、印章、中文和英文标签、数值及按钮文字。熊猫图层使用羽化轮廓，与宣纸和水墨光圈自然衔接。
- 中央沿用网页原型的原创水墨熊猫。手动模式跟随 DSP 平滑后的哇度，摄像头模式跟随本地识别的嘴形。实际哇度超过阈值且效果混合大于零时，眼睛泛金、眉毛上扬并出现扩散墨圈。频率读数在播放时显示滤波器的实际中心频率，停播时预览当前控制值。
- 摄像头模式下，中央红色推子和中心频率读数同时显示实际扫频。没有音频处理时，推子预览当前嘴形对应的目标位置。手动位置仍独立保存并支持宿主自动化。
- 右侧三个石磨式旋钮控制哇度范围、共鸣、干湿。底部竹杆上的小旋钮控制灵敏度、起音和释放。六个旋钮均为中英对照，双击可恢复默认值。
- 点击左侧圆窗或摄像头按钮可启用采集。识别人脸后，圆窗只显示镜像的嘴部裁剪。竹绿表示正在识别，金色表示等待连接或授权，红色表示未开启或无法识别。失去人脸时清除预览，熊猫合眼。
- APVTS 附件双向同步宿主自动化和控件。音频线程每个块发布一次哇度和频率，界面在 JUCE 消息线程按 60 Hz 刷新。宣纸底板、熊猫、墨圈和旋钮纹理以 2× 图层缓存。
- 底板沿用网页原型的标题字形、山水、圆窗、六个旋钮标签和竹杆。中央红章改成「熊猫／哇音」。原生面板的试音和旁通由 DAW 音频通路负责。
- `Assets/Prototype/` 包含底板和带透明度的动态图层，`Source/PrototypeLayout.h` 记录原型桌面布局坐标。数值沿用原型的 DM Sans，动态中文使用 Noto Sans CJK SC。字体许可在 `Assets/Licenses/`。

## DSP 与控制

- 双积分器的 TPT 状态变量带通从 350 Hz 对数扫到 Sweep Range 设定的频率。默认上限 2200 Hz。用 Q 的倒数归一化带通峰值，使 Resonance 主要控制带宽。
- Sweep Range、Resonance、Mix、Attack、Release 的自动化使用 20 ms 参数平滑。实际扫频位置由 Attack、Release 的一阶时间常数控制。手动模式下 0 ms 可立即跟随，摄像头控制期间平滑时间最短为 8 ms。Mix 为 0% 时直通原始样本。
- Manual Position 可由面板滑杆或宿主自动化控制。收到 MIDI CC 4 时，以该事件的块内采样位置更新实际哇度目标，全 MIDI 通道均可接收。下次 Manual Position 的值变化时恢复由面板或自动化控制。CC 4 不会改写宿主保存的 Manual Position。
- Camera 模式在有效跟踪时使用 `clamp(wahAmount × Sensitivity / 100, 0, 1)` 扫频。手动位置和 CC 4 在后台继续更新，备用踏板值在丢脸、拒绝授权、设备中断、关闭界面或手动切换时接管。
- 摄像头结果从采集回调开始计时，150 ms 后失效。音频线程独立检查时效。控制来源改变时，从当前实际扫频位置做 20 ms 过渡，同时保留 Attack、Release 的响应曲线。短暂丢脸后恢复识别会自动接回，DAW 的 Mode 参数仍保留 Camera 选择。
- 宿主标记为非实时导出时使用手动位置、自动化或 CC 4。需要保留实时摄像头演奏时，用 DAW 的实时录音功能录制效果输出。
- 参数由 AudioProcessorValueTreeState 保存和恢复。音频回调只读取参数原子值和带时间戳的嘴形数值。摄像头采集、识别、加锁和图像分配位于音频回调之外。

| DAW 参数 | 默认值 | 范围 |
| --- | --- | --- |
| Sweep Range · 哇度范围 | 2200 Hz | 1000–4000 Hz |
| Resonance · 共鸣 | 4.5 Q | 0.7–12 Q |
| Mix · 干湿 | 65% | 0–100% |
| Sensitivity · 灵敏度 | 100% | 25–200%，缩放摄像头哇度 |
| Attack · 起音 | 24 ms | 0–200 ms |
| Release · 释放 | 120 ms | 0–500 ms |
| Mode · 控制模式 | Manual | Manual / Camera |
| Manual Position · 手动位置 | 50% | 0–100% |

## 预览图

`Docs/Images/preview.png` 由真实编辑器离屏渲染，不需要 GitHub Actions。Linux 上需要 Xvfb：

```bash
cmake -S . -B build/tools -DCMAKE_BUILD_TYPE=Release -DWAWA_BUILD_TOOLS=ON
cmake --build build/tools --target WawaPandaShots
xvfb-run -a build/tools/WawaPandaShots_artefacts/Release/WawaPandaShots Docs/Images/preview.png 2
```

## 目录

```text
wawa-panda-plugin/
├── .github/workflows/           # 自动构建、手动 macOS 签名及公证
├── .gitignore
├── CMakeLists.txt            # JUCE、插件格式和 ID
├── cmake/WawaCameraRuntime.cmake  # ONNX Runtime 下载与插件包内分发
├── Docs/                        # 安装、签名、测试清单
├── Packaging/                   # Windows Inno Setup 和 macOS PKG
├── Scripts/convert_mediapipe_models.py
├── README.md
├── Assets/
│   ├── Prototype/                # 2× 底板、熊猫、墨圈、旋钮和按钮图层
│   ├── Models/                   # 转换后的 MediaPipe ONNX 模型及出处
│   ├── PanelSans.otf
│   ├── DMSansBold.ttf
│   └── Licenses/                 # 字体和 MediaPipe 模型许可
└── Source/
    ├── CameraBridge.h / .cpp       # 回环通信、摄像头结果接收与时效检查
    ├── CameraFeed*.h / .cpp / .mm # Win 摄像头、macOS AVFoundation 实时采集
    ├── CameraHelper.cpp           # macOS 摄像头助手应用
    ├── CameraControl.h            # 原子发布 0–1 嘴形数值和采集时间
    ├── CameraPermission.*         # 系统权限、Info.plist 和沙盒预检
    ├── CameraTracker.h / .cpp      # 摄像头会话、识别线程、实时预览状态
    ├── FaceLandmarker.h / .cpp     # C++ CPU 推理和嘴部裁剪
    ├── MouthCalibration.h / .cpp   # 两段校准与 0–1 归一化
    ├── PluginProcessor.h / .cpp   # APVTS、控制来源切换、MIDI CC、校准范围
    ├── WahFilter.h / .cpp         # 对数扫频、TPT 带通、干湿混合
    ├── PluginEditor.h / .cpp      # 缩放布局和参数绑定
    ├── PanelLookAndFeel.h / .cpp  # 旋钮、滑杆、按钮和字体
    ├── PandaPortrait.h / .cpp     # 熊猫图层与动画
    └── PrototypeLayout.h          # 原型版式坐标
```

## GitHub Actions 构建

将本工程内的文件放在仓库根目录，确保 `.github/workflows/build-plugins.yml` 与 `CMakeLists.txt` 位于上面的相对位置。推送提交会自动触发 **Build plug-ins**。也可在仓库的 **Actions → Build plug-ins → Run workflow** 手动运行。

两个构建任务使用 GitHub 托管的 Windows 和 macOS 运行器。Windows Artifact 提供 Setup.exe 和 VST3 ZIP，macOS Artifact 提供测试 PKG 和两个格式的 ZIP。两个任务同时生成 SHA-256 清单。macOS 正式发布包用单独的 **Sign and notarize macOS** 工作流生成。 [安装、发布与证书配置](Docs/Release.md)

## Windows · VST3 x64

依赖为 **Visual Studio 2022** 的「使用 C++ 的桌面开发」工作负载、Windows SDK、**CMake 3.24+**。在 PowerShell 进入工程根目录后运行：

```powershell
cmake -S . -B build/windows -G "Visual Studio 17 2022" -A x64
cmake --build build/windows --config Release --target WawaPanda_VST3 --parallel 2
```

产物为 `build/windows/WawaPanda_artefacts/Release/VST3/WAWA PANDA.vst3`。将整个 VST3 包复制到 `C:\Program Files\Common Files\VST3\`。写入该目录可能需要管理员权限。也可以使用宿主支持的自定义 VST3 路径。

## macOS · VST3 + AUv2 Universal

依赖为 **Xcode**（含 macOS SDK）和 **CMake 3.24+**。在终端进入工程根目录后运行：

```bash
xcode-select -p
cmake -S . -B build/macos -G Xcode '-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64'
cmake --build build/macos --config Release --target WawaPanda_VST3 WawaPanda_AU WawaPandaCamera --parallel 2
```

默认插件部署目标为 macOS 11.0。随包的 ONNX Runtime 要求 macOS 13.4 或更新版本才能启用摄像头。验证两个包都包含 `arm64`、`x86_64`：

```bash
lipo -archs 'build/macos/WawaPanda_artefacts/Release/VST3/WAWA PANDA.vst3/Contents/MacOS/WAWA PANDA'
lipo -archs 'build/macos/WawaPanda_artefacts/Release/AU/WAWA PANDA.component/Contents/MacOS/WAWA PANDA'
```

安装到当前用户的插件目录，然后验证 AU：

```bash
mkdir -p "$HOME/Library/Audio/Plug-Ins/VST3" "$HOME/Library/Audio/Plug-Ins/Components"
ditto 'build/macos/WawaPanda_artefacts/Release/VST3/WAWA PANDA.vst3' "$HOME/Library/Audio/Plug-Ins/VST3/WAWA PANDA.vst3"
ditto 'build/macos/WawaPanda_artefacts/Release/AU/WAWA PANDA.component' "$HOME/Library/Audio/Plug-Ins/Components/WAWA PANDA.component"
auval -v aufx Wapd Wawa
```

## 宿主验证

1. 在 Ableton Live 或 REAPER 扫描 VST3，在 Logic Pro 扫描 AU。打开 WAWA PANDA，用右上角的「−／比例／＋」和右下角拖动检查等比缩放，然后载入含吉他、贝斯或宽频信号的音轨。
2. 将 **Mix** 设为 100%，在播放时拖动 **Manual Position** 从 0% 到 100%。使用频谱仪时，默认扫频中心应从约 350 Hz 移到约 2200 Hz。核对熊猫嘴形和右上频率读数。升高 **Resonance** 会收窄带宽。
3. 给 **Manual Position** 绘制并播放宿主自动化。若宿主支持向音频轨上的 VST3 发送 MIDI，用踏板或 MIDI 片段发送 **CC 4**，再改动 Manual Position，确认控制权切回滑杆或自动化。
4. 改大 **Attack**、**Release**，验证向上与向下的扫频逐渐变慢。**Mix** 调到 0% 后待平滑结束，对照原始音轨应完全直通。
5. 更改参数后保存并重开工程，确认参数和缩放比例恢复。在单声道和立体声轨分别试听。也可运行 `pluginval --strictness-level 5 --validate "<路径>/WAWA PANDA.vst3"`。 [四个宿主的验收清单](Docs/DAW-Tests.md) · [pluginval](https://github.com/Tracktion/pluginval/releases)

## 摄像头与校准

1. 在 Windows 的 DAW 里打开 VST3，或在 macOS 13.4+ 打开支持摄像头权限的宿主。点击圆窗或「摄像头」，按系统提示授权。工程保存后的 Camera 模式需要再次点击才能启动摄像头。
2. 正对摄像头，等状态变为「正在识别」。按「开口校准」，依据提示先自然闭嘴，再尽量张嘴，各保持约一秒。开口幅度太小或人脸丢失时保留上一次校准。重新保存并打开工程，校准的两个数值可恢复。
3. 播放吉他或宽频信号，设较高的 **Mix**，缓慢闭嘴和张嘴，确认中央红色推子、中心频率读数与音色同步变化。升高 **Sensitivity**，确认扫频更容易达到上限。自然张口后再做圆唇「哇」口型，确认圆唇度能参与控制。
4. 把 **Manual Position** 预设为中间位置，再张嘴将摄像头扫频移开。将 **Attack** 与 **Release** 设为 0 ms，遮住摄像头或离开画面，确认熊猫合眼、界面提示手动模式、音色平滑返回手动位置。再次入镜应自动接回。也可在识别时发送 CC 4，再遮挡摄像头，确认它成为备用值。
5. 断开摄像头、切到「手动」或关闭编辑器，确认音频继续并回到备用值。设备断开后重新接好，再点圆窗或「摄像头」启动。运行时只保留最新帧及嘴部预览，摄像头画面在本地处理，不保存、不上传。工程只保存校准数字，运行时无需联网。

Windows 使用 JUCE 的原生摄像头接口。无法开启时检查 Windows 隐私设置中的摄像头和桌面应用权限，并确认设备未被其他应用占用。macOS 使用 AVFoundation。Logic 等 AU 宿主缺少摄像头权限时，插件会自动打开已安装的 **WAWA PANDA Camera**。在助手中点「启用摄像头」并授权。嘴部预览在助手中显示，红色推子和频率在插件中继续联动。关闭助手、切回手动或关掉最后一个绑定的插件窗口后，插件用备用位置，助手停止采集。 [Logic 安装和授权步骤](Docs/Release.md#nscamerausagedescription-与-daw-权限)

识别使用 MediaPipe 人脸检测和 468 关键点 ONNX 模型，按唇间距／嘴宽计算张口度。用嘴宽相对眼间距估算圆唇度。两项经短低通后，合成为 `wahAmount = openness × (0.75 + 0.25 × roundness)`，范围为 0–1。采集线程只交出最新的一帧，CPU 推理、预览与校准不在音频回调上运行。模型出处和重建方法在 [Assets/Models/README.md](Assets/Models/README.md)。

## 阶段 2 验证记录

- Linux x86_64 的 Release VST3 通过 pluginval 1.0.4 严格度 5。VST3 测试宿主识别到 8 个自动化参数和 16 个 MIDI 通道的 CC 4 映射。
- 测得默认扫频中心为 350 Hz、约 877.5 Hz、2200 Hz，对应 Manual Position 的 0%、50%、100%。带宽随 Q 收窄。也验证了独立立体声状态、32 位和 64 位的 0% Mix 直通、Attack/Release 时间常数、CC 4 事件位置及状态恢复。
- GitHub Actions 工作流通过 actionlint 检查。Windows 和 macOS 的原生构建与 DAW 验证可在推送后的 Actions 运行结果和实际宿主中完成。

## 阶段 3 验证记录

- Linux x86_64 的 Release VST3 构建通过。pluginval 严格度 5 通过，包括原生编辑器、自动化和音频处理。
- 使用 JUCE 测试宿主检查了 540×315、720×420、1440×840 三档尺寸。六个旋钮、手动滑杆、模式切换与 APVTS 双向绑定。实测宿主停播时可预览嘴形，播放时频率读数随实际手动位置及 MIDI CC 4 更新。
- 0.3.1 使用相同参数值对照网页原型和原生面板，再次通过 pluginval 严格度 5 和 DSP 回归。左侧圆窗点击可切换模式，缩放及自动化测例通过。
- 0.3.2 在 Linux VST3 验证了缩放按钮、重置、宿主调节尺寸及工程恢复。旧工程以 100% 打开。pluginval 严格度 5 和 DSP 回归通过。

## 阶段 4 验证记录

- Linux x86_64 Release VST3 通过 pluginval 严格度 5 和 DSP 回归。编辑器验证了设备不可用提示、手动回退、旧工程加载、校准恢复和界面缩放。
- 使用公开样图回放验证了 C++ 推理、嘴部裁剪、两段校准、权限拒绝、丢脸和采集停滞。640×480 测试帧从预处理到裁剪的 CPU 耗时中位数为 8.8 ms，P95 为 11.6 ms。
- GitHub Actions 工作流通过 actionlint。Windows 和 macOS 的原生构建、实体摄像头及 DAW 访问权限仍需在对应系统验证。

## 阶段 5 验证记录

- Linux x86_64 Release VST3 通过 pluginval 严格度 5，以及手动扫频、MIDI、参数恢复、界面缩放回归测试。
- 32 位和 64 位音频测试验证了摄像头驱动实际滤波器、灵敏度缩放、手动与 CC 4 接管、识别恢复和非实时导出。起音和释放均为 0 ms 时，模拟断线的第一个输出样本与未断线基准相同，随后 20 ms 内回到手动位置。
- 本地样图回放通过了实际推理到音频处理的联调，覆盖校准、丢脸、采集停滞、重连和关闭摄像头会话。持续跟踪时，以 48 kHz、480 采样的模拟宿主和 24 ms 起音测了 9 次。从送入回放帧到扫频位置达到张口幅度的 63%，中位数约 39 ms，范围约 32–72 ms。Windows、macOS 的原生构建和实体摄像头仍需验证，硬件端到端延迟低于 60 ms 的目标尚未确认。

## 阶段 6 验证记录

- Linux Release VST3 0.6.0 通过 pluginval 严格度 5，插件包包含 ONNX Runtime、MediaPipe 和字体许可。两个 GitHub Actions 工作流通过 actionlint，macOS 脚本通过 ShellCheck。
- 带空格的 Windows VST3 测试目录通过 PowerShell 的文件检查、ZIP 打包和 SHA-256 验证。macOS 脚本通过本地模拟，测试覆盖两种格式的安装路径、优先签内嵌库、公证接受与拒绝的分支。
- Windows 安装和卸载校验将在 GitHub Windows 运行器上执行。macOS 原生构建、正式签名、公证及四个 DAW 的真机测试需要相应运行环境和凭据。 [原生验收清单](Docs/DAW-Tests.md)

## 常见构建坑

- CMake 第一次配置需要联网，从 GitHub 下载 JUCE 并从 NuGet 下载 ONNX Runtime，同时会用本机编译器构建 `juceaide`。两份下载都校验 SHA-256。如使用已验证的同一份 JUCE 源码，可通过 `-DFETCHCONTENT_SOURCE_DIR_JUCE=/绝对路径/JUCE` 指向其目录。
- 改生成器、CPU 架构、SDK 或部署目标时，新建构建目录。Windows 的 `-A x64` 对应 x64 宿主。macOS 通用包用 `lipo` 检查两种架构。
- 扫描时复制整个包并确认宿主扫描的是新版本 0.7.1。Logic 里用插件管理器复查 AU，Ableton 里确认 VST3 扫描已启用。
- AUv2 当前用常规 Audio FX 类型 `aufx`。Logic 对直接 MIDI CC 路由有限制，使用宿主自动化映射 Manual Position 可在常规插槽控制它。接收 CC 4 的前提是宿主把 MIDI 发送到该插件；Logic 直连方式需要原生测试。
- `Wawa`、`Wapd`、`com.wawapanda.audio.wah` 是本工程使用的插件标识。开始分发后应保持稳定，以便宿主工程能定位原插件。
- macOS 测试构建用 ad hoc 签名，正式安装包需要 Apple Developer ID 签名与公证。启用了库验证的宿主可能限制插件加载运行库。 [macOS 签名与摄像头权限](Docs/Release.md#macos-universal-安装包)
- 对外分发前核对 JUCE 许可证。
