; ============================================================
;  AcoGzzio VST3 — Windows Installer script (Inno Setup)
; ------------------------------------------------------------
;  使い方:
;   1. 先にプラグインをビルドして AcoGzzio.vst3 を生成しておく
;        cmake --build build --config Release
;   2. Inno Setup をインストール (https://jrsoftware.org/isdl.php)
;   3. この Installer.iss を Inno Setup Compiler で開いて
;      ツールバーの「Compile」(または Build > Compile) を押す
;   4. installer_output\AcoGzzio_Setup_v1.0.0.exe が出来上がる
; ============================================================

#define MyAppName "AcoGzzio"
#define MyAppVersion "1.0.0"
#define MyAppPublisher "Gzzio"

[Setup]
; AppId はこのアプリ固有の識別子。変更しないでください（アンインストール紐付けに使用）
AppId={{8F2A6C10-3B4D-4E9A-9C21-1A2B3C4D5E6F}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
; VST3 は共通プラグインフォルダへ入れるので、インストール先選択ページは不要
DefaultDirName={commoncf64}\VST3
DisableDirPage=yes
DisableProgramGroupPage=yes
; Program Files へ書き込むため管理者権限が必要
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=installer_output
OutputBaseFilename=AcoGzzio_Setup_v{#MyAppVersion}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName={#MyAppName} (VST3)

[Languages]
Name: "japanese"; MessagesFile: "compiler:Languages\Japanese.isl"
Name: "english";  MessagesFile: "compiler:Default.isl"

[Files]
; ビルドで出来た .vst3 バンドル（フォルダ）を丸ごとコピー
Source: "build\AcoGujjio_artefacts\Release\VST3\AcoGzzio.vst3\*"; \
    DestDir: "{commoncf64}\VST3\AcoGzzio.vst3"; \
    Flags: recursesubdirs createallsubdirs ignoreversion

[UninstallDelete]
; アンインストール時にバンドルフォルダごと削除
Type: filesandordirs; Name: "{commoncf64}\VST3\AcoGzzio.vst3"

[Messages]
japanese.FinishedLabel=AcoGzzio のインストールが完了しました。%n%nReaper を再起動し、FX 追加で「AcoGzzio」を検索してください（必要なら設定でプラグインの再スキャンを実行）。
english.FinishedLabel=AcoGzzio has been installed.%n%nRestart Reaper and add "AcoGzzio" from the FX browser (re-scan plug-ins if needed).
