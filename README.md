# アコグッジオ (AcoGzzio) — Acoustic Guitar Enhancer VST3

by **G'zzio**

アコースティックギター(マイク直録り)用のリアルタイム・エンハンサーです。
SYNCROOM や配信でそのまま使える **遅延0サンプル設計**。

## 主な機能
- 音色(Natural / D-45)× シーン(弾き語り / Band / Studio)のワンタッチ音作り
- EQ(ローカット・こもり位置/量・Presence・Air)+ エンハンサー
- ノイズゲート / 本格コンプ(Threshold・Ratio・Attack・Release)/ Warmth
- ステレオWidth(モノラル合算しても音が崩れない安全設計)/ リバーブ
- 高精度クロマチックチューナー(基準ピッチ 415〜445Hz、音声は素通し)
- IN / OUT / GR メーター、A/B比較、プリセット保存/読込
- 「文字を大きく」ボタン(画面サイズはそのまま文字だけ拡大)
- ツマミにカーソルを合わせると日本語の説明を表示

## 動作環境
- Windows 10 / 11 (64bit)
- VST3 対応 DAW(REAPER 等)。単体起動できる Standalone 版も同梱
- **Mac は非対応です**

## インストール
**方法A(推奨): インストーラー**
1. Releases から `AcoGzzio_Setup_vX.X.X.exe` をダウンロードして実行
2. 初回起動時に SmartScreen の青い警告が出た場合は
   **「詳細情報」→「実行」** で進めてください(未署名のためで、異常ではありません)
3. DAW を再起動し、FX 追加で「AcoGzzio」を検索

**方法B: 手動コピー**
`AcoGzzio.vst3` フォルダを `C:\Program Files\Common Files\VST3\` にコピー → DAW を再起動。

## ソースからビルドする場合
Visual Studio 2022/2026(C++ デスクトップ開発)+ CMake + Git が必要です。
```
cmake -B build -A x64
cmake --build build --config Release
```
出力: `build\AcoGujjio_artefacts\Release\VST3\AcoGzzio.vst3`

## ライセンス
本ソフトウェアは **GNU AGPLv3** で公開されています(LICENSE 参照)。
[JUCE](https://juce.com) フレームワーク(AGPLv3 デュアルライセンス)を使用しています。
VST は Steinberg Media Technologies GmbH の商標です。

## 商標について
記載のギター名(D-45 等)は各社の商標です。本プラグインは非公式であり、
各メーカーとは一切関係ありません。モード名は音作りの傾向を示す目安です。

## 免責
本ソフトウェアは無保証で提供されます。自己責任でご利用ください。
