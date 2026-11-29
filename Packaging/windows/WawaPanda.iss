; Inno Setup 7.1.1 x64. BundleDir, OutputPath and PluginVersion come from build.ps1.
[Setup]
AppId={{8CFE9992-A235-4D62-BEE8-E9FBEEB8F9B2}
AppName=WAWA PANDA
AppVersion={#PluginVersion}
AppPublisher=WAWA PANDA
; VST3 使用标准系统目录。卸载工具放在 DAW 扫描目录之外。
DefaultDirName={commoncf64}\VST3\WAWA PANDA.vst3
UninstallFilesDir={commonappdata}\WAWA PANDA\Uninstall
DisableDirPage=yes
DisableProgramGroupPage=yes
UsePreviousAppDir=no
PrivilegesRequired=admin
SetupArchitecture=x64
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
MinVersion=10.0
OutputDir={#OutputPath}
OutputBaseFilename=WAWA-PANDA-{#PluginVersion}-Windows-x64-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Files]
Source: "{#BundleDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
