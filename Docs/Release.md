# WAWA PANDA 0.7.1 安装与发布

## 通过 GitHub Actions 构建

将源码目录内的文件上传到仓库根目录，包含隐藏的 `.github` 目录。打开 **Actions → Build plug-ins**。推送会自动触发构建，也可用 **Run workflow** 手动触发。展开成功运行的 **Artifacts**，解压下载的产物：

| Artifact | 内容 |
| --- | --- |
| `WAWA-PANDA-Windows-x64` | x64 安装程序、完整 VST3 ZIP、SHA-256 清单 |
| `WAWA-PANDA-macOS-Universal` | ad hoc 签名的 VST3、AUv2、摄像头助手测试 ZIP、未公证的测试 PKG、SHA-256 清单 |
| `WAWA-PANDA-macOS-Notarized` | Developer ID 签名并经 Apple 公证的 Universal PKG、SHA-256 清单 |

普通构建无需签名证书。正式 macOS 产物由单独的 **Sign and notarize macOS** 工作流生成。应用发布前应确认选择的 JUCE 许可覆盖你的分发方式。安装包包含模型、推理运行库及字体的许可声明。 [JUCE 许可](https://juce.com/legal/juce-licence/)

## Windows x64 安装程序

本地构建依赖 Visual Studio 2022 的 C++ 桌面开发工作负载、Windows SDK、CMake 3.24+、PowerShell 7 和 Inno Setup 7.1.1 x64。Actions 会下载并校验已固定 SHA-256 的 Inno Setup 编译器。 [Inno Setup 7.1.1](https://github.com/jrsoftware/issrc/releases/tag/is-7_1_1)

```powershell
cmake -S . -B build/windows -G "Visual Studio 17 2022" -A x64
cmake --build build/windows --config Release --target WawaPanda_VST3 --parallel 2
./Packaging/windows/build.ps1 -Bundle 'build/windows/WawaPanda_artefacts/Release/VST3/WAWA PANDA.vst3' -OutDir out
Get-FileHash -Algorithm SHA256 'out/WAWA-PANDA-0.7.1-Windows-x64-Setup.exe'
```

如果 Inno Setup 装在自定义目录，追加 `-Iscc 'C:\路径\ISCC.exe'`。在 Windows 10 或 11 x64 上比较哈希与 `out/SHA256SUMS-Windows.txt`，关闭 DAW 后运行安装程序。安装需要管理员权限，VST3 进入 `%CommonProgramFiles%\VST3\WAWA PANDA.vst3`，可从 Windows「已安装的应用」卸载。也可使用 ZIP，把整个 `.vst3` 文件夹复制到该目录。

Windows 的插件和推理库需要 Microsoft Visual C++ x64 运行库。若清洁系统扫描失败或显示「识别未启动」，安装或修复官方 x64 Redistributable，然后重启宿主。 [Microsoft Visual C++ Redistributable](https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist)

普通 CI 产出的安装程序没有发布者证书。需要 Authenticode 时，用 Windows SDK 的 SignTool 在打包前签 VST3 主二进制，打包后再签安装程序。以下示例假定签名证书及私钥已在当前用户证书存储中。更换证书指纹和时间戳服务后执行，并刷新受影响产物的 SHA-256 清单。 [Microsoft SignTool](https://learn.microsoft.com/windows/win32/seccrypto/signtool)

```powershell
signtool sign /fd SHA256 /sha1 '<证书指纹>' /tr http://timestamp.digicert.com /td SHA256 '<待签名文件>'
signtool verify /pa /v '<签名后的文件>'
```

## macOS Universal 安装包

依赖 Xcode 及其命令行工具、CMake 3.24+。两个格式、摄像头助手和各自内嵌的 ONNX Runtime 都包含 `arm64` 与 `x86_64`。PKG 将插件装到 `/Library/Audio/Plug-Ins/`，将 `WAWA PANDA Camera.app` 装到 `/Applications/`。通过 ZIP 测试时，可把整个插件包放到当前用户对应的 `~/Library/Audio/Plug-Ins/` 子目录，并从 Camera ZIP 将助手应用放到 `/Applications/`。卸载时关闭 DAW，再移除相应位置的插件包和助手应用。避免让宿主同时扫描同格式的系统级和用户级副本。

```bash
cmake -S . -B build/macos -G Xcode '-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64'
cmake --build build/macos --config Release --target WawaPanda_VST3 WawaPanda_AU WawaPandaCamera --parallel 2
bash Packaging/macos/package.sh build/macos/WawaPanda_artefacts/Release out
(cd out && shasum -a 256 -c SHA256SUMS-macOS.txt)
```

### 用 GitHub 完成正式签名和公证

在 Apple Developer 团队中准备有效的 **Developer ID Application** 和 **Developer ID Installer** 证书。分别导出含私钥的 `.p12` 并设密码。使用 Apple ID 的 App 专用密码与有权提交公证的团队 ID。将以下字段填写到仓库 **Settings → Environments → macos-release**。CI 在临时钥匙串内签名，作业结束时清理钥匙串。 [Developer ID](https://developer.apple.com/developer-id/) · [Apple 公证](https://developer.apple.com/documentation/security/customizing-the-notarization-workflow)

| 设置类型 | 名称 | 值 |
| --- | --- | --- |
| Secret | `MACOS_APP_CERT_BASE64` | Application `.p12` 的单行 Base64 |
| Secret | `MACOS_APP_CERT_PASSWORD` | Application `.p12` 密码 |
| Secret | `MACOS_INSTALLER_CERT_BASE64` | Installer `.p12` 的单行 Base64 |
| Secret | `MACOS_INSTALLER_CERT_PASSWORD` | Installer `.p12` 密码 |
| Secret | `APPLE_ID` | Apple ID 邮箱 |
| Secret | `APPLE_APP_PASSWORD` | Apple ID 的 App 专用密码 |
| Variable | `APPLE_TEAM_ID` | Apple Developer 团队 ID |
| Variable | `MACOS_APP_SIGN_IDENTITY` | 钥匙串显示的完整 `Developer ID Application: … (TEAMID)` |
| Variable | `MACOS_INSTALLER_SIGN_IDENTITY` | 钥匙串显示的完整 `Developer ID Installer: … (TEAMID)` |

在本机用 `base64 < certificate.p12 | tr -d '\n'` 得到单行 Base64，存入 GitHub Secret。然后运行 **Actions → Sign and notarize macOS → Run workflow**。脚本为嵌入的 ONNX Runtime 和两个插件包签 Developer ID Application，开启 Hardened Runtime 并加受信时间戳，再用 Developer ID Installer 签 PKG。Apple 返回 `Accepted` 后，工作流把公证票据附到 PKG 并验证，再上传产物。拒绝时，工作流会显示 Apple 的公证日志（服务已返回提交 ID 时）。

### 本地签名与验签

将两个证书和私钥导入钥匙串，在终端用 `xcrun notarytool store-credentials WawaPandaRelease` 按提示设置凭据。随后以和 CI 相同的脚本签名。 [Apple 的分发签名参考](https://developer.apple.com/documentation/xcode/creating-distribution-signed-code-for-the-mac)

```bash
export MACOS_APP_SIGN_IDENTITY='Developer ID Application: 你的名称 (TEAMID)'
export MACOS_INSTALLER_SIGN_IDENTITY='Developer ID Installer: 你的名称 (TEAMID)'
export MACOS_NOTARY_PROFILE='WawaPandaRelease'
bash Packaging/macos/package.sh build/macos/WawaPanda_artefacts/Release out/signed --notarize
pkg='out/signed/WAWA-PANDA-0.7.1-macOS-Universal.pkg'
pkgutil --check-signature "$pkg"
xcrun stapler validate "$pkg"
spctl --assess --type install --verbose=2 "$pkg"
```

### `NSCameraUsageDescription` 与 DAW 权限

CMake 通过 JUCE 为 WAWA PANDA 的 AU 和 VST3 提供 `NSCameraUsageDescription`，说明嘴形控制用途及本地处理方式。实际请求摄像头的是运行插件的 DAW 或 AU 托管进程。它的 `Info.plist` 和签名授权决定可否打开摄像头。若该进程启用了 App Sandbox，需要 `com.apple.security.device.camera`。系统「隐私与安全性 → 摄像头」还需允许该进程。可以在真机只读核对宿主元数据和授权。 [Apple 摄像头权限说明](https://developer.apple.com/documentation/avfoundation/requesting-authorization-to-capture-and-save-media)

```bash
host='/Applications/你的 DAW.app'
plutil -extract NSCameraUsageDescription raw -o - "$host/Contents/Info.plist"
codesign -d --entitlements :- "$host"
```

摄像头模式需要 macOS 13.4+。Logic 的 AU 宿主缺少权限时，插件会自动打开装在 `/Applications/` 的 **WAWA PANDA Camera**。在 Logic 中点「摄像头」，再在助手窗口点「启用摄像头」，首次按系统提示允许 **WAWA PANDA Camera**。预览停留在助手窗口，嘴形数值和校准结果经本机回环传回插件。退出助手、切回手动或收起插件窗口时，滤波器平滑回到备用位置。签名和公证通过后，用真机逐项确认。 [DAW 验收清单](DAW-Tests.md)
