# WAWA PANDA 0.7.1 宿主验收清单

每次验收记录插件版本、操作系统版本、CPU 架构、DAW 版本、插件格式、采样率和缓冲大小。分开记录手动模式与摄像头的结果。宿主无法授权摄像头时，保留界面状态和回退结果。

## 安装与扫描

- [ ] Windows x64 洁净环境安装 Setup，核对标准 VST3 目录里的主二进制、`onnxruntime.dll`、provider DLL 和许可证。用下一版测试包测一次覆盖安装，通过 Windows「已安装的应用」卸载并确认宿主重新扫描后移除插件。
- [ ] 在 Apple Silicon 原生模式和 Intel Mac 各测一次同一份 Universal PKG。确认 VST3、AUv2 和内嵌运行库包含两个架构，安装后用 `codesign --verify --deep --strict` 验证各插件包。Apple Silicon 的 Rosetta 测试可另外记录。
- [ ] 通过下载渠道在干净的 Mac 验证正式 PKG 的 `pkgutil --check-signature`、`xcrun stapler validate` 和 `spctl --assess --type install`。检查安装后 AU 和 VST3 均能扫描，系统级和用户级安装目录各只有预期副本。
- [ ] 在 Mac 终端执行 `auval -v aufx Wapd Wawa`，保留输出。在 Windows、Mac 上用 pluginval 的严格度 5 扫描 VST3，保留报告。

## 逐个宿主验证

| 宿主 | 验收格式 | 加载和控制步骤 |
| --- | --- | --- |
| Logic Pro | macOS AUv2 | 在「设置 → 插件管理器」验证 `WAWA PANDA`，于音频轨的 Audio FX 插槽加载。用轨道自动化写入 `Manual Position`。普通 Audio FX 插槽的 MIDI 路由有宿主限制，CC 4 通过宿主控制器分配映射到 `Manual Position` 时单独记录。 |
| Ableton Live | Windows / macOS VST3 | 在首选项启用 VST3 系统目录，浏览器中将插件拖到音频轨。用设备参数与自动化验证 `Manual Position`。若路由菜单列出设备，用独立 MIDI 轨的 `MIDI To` 选音频轨和 WAWA PANDA，播放发送 CC 4 的 MIDI 片段。 |
| REAPER | Windows / macOS VST3 | 在 VST 首选项按需重扫系统路径，给音频轨 `Add FX` 选择 VST3。写入 `Manual Position` 包络。把 MIDI 轨发送到同一轨，验证插件能接到 CC 4，同时保留正常音频输入。 |
| FL Studio | Windows / macOS VST3 | 在 `Manage plugins` 启用 VST3 搜索并扫描，在 Mixer 效果插槽加载。用参数浏览或自动化控制 `Manual Position`。测试直接 CC 时，将 MIDI Out 的端口与插件 Wrapper 的 MIDI 输入端口对应，记录该宿主版本是否把控制器事件送到效果器。 |

## 各宿主通用用例

- [ ] 从原始、宽频的吉他录音或测试音轨开始，检查单声道和立体声输入。将 Mix 调为 0%，待平滑结束后与原始音频对照。检查旁通和重新启用。
- [ ] Mix 设为 100%，默认 Sweep Range 下，用手动位置从 0% 扫到 100%，中心频率应从约 350 Hz 到 2.2 kHz。提高 Resonance 后频带应变窄。以 44.1 和 48 kHz、64 和 512 采样缓冲重复测试。
- [ ] 检查八个自动化参数。单独发送 MIDI CC 4 时，音频应随 MIDI 扫频，Manual Position 参数保存值不变。改动滑杆或其自动化后，控制应回到 Manual Position。
- [ ] 界面在 75%、100%、200% 下均可操作，比例、参数和校准数字随工程保存。重新打开工程时，Camera 模式保持已选，摄像头需要重新点击启用。旧工程状态可读。
- [ ] 授权后用摄像头识别和执行「开口校准」。预览只显示嘴部裁剪。张嘴时中央红色推子和频率读数随音色移动。停播后确认推子仍预览嘴形，切回手动后确认保存的踏板位置未受嘴形输入影响。Sensitivity 可调节幅度。用系统摄像头指示确认关闭窗口后停止采集。
- [ ] Logic AU 回退路径使用包含助手的 PKG。点击插件「摄像头」后确认助手打开，在助手中点「启用摄像头」并授权。确认嘴部预览只出现在助手中、扫频在 AU 中响应、AU 校准按钮驱动助手。打开第二个插件实例测试共享，退出助手或关闭最后一个已连接的插件窗口后检查摄像头指示和手动回退。
- [ ] 拒绝授权、遮脸、关闭窗体或断开摄像头。检查对应提示、熊猫表情以及音频平滑回到手动或最后一次 CC 4 值。将 Attack 和 Release 都设为 0 ms，重复检查音频波形和可闻爆音。短暂遮挡后重新入镜应自动接回，物理断开后重新启用摄像头。
- [ ] 试一次离线导出和实时录音。标记为非实时的导出应跟随手动位置、自动化或 CC 4，实时录音应保留实际的嘴形哇音。
- [ ] 记录真机端到端延迟。把嘴形动作与处理后音频录到同步的高帧率视频和音轨。用宽频信号测从嘴形开始变化到扫频达到该次动作幅度的 63% 的时间，记录缓冲大小、起音、帧率、中位数和慢帧。以低于 60 ms 为目标。

## 测试记录模板

| DAW / 版本 | 系统 / 架构 / 格式 | 安装与扫描 | 手动 / 自动化 / MIDI | 摄像头与回退 | 实时延迟 | 备注 |
| --- | --- | --- | --- | --- | --- | --- |
| Logic Pro |  |  |  |  |  |  |
| Ableton Live |  |  |  |  |  |  |
| REAPER |  |  |  |  |  |  |
| FL Studio |  |  |  |  |  |  |
