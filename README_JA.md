# Ember EQ — 作業途中のソース

Windows 10 / Studio One 5 Professional向けに制作中の64bit VST3です。
このZIPは2026年11月11日時点の開発途中のスナップショットです。
完成版・Studio Oneでの動作保証済み版ではありません。

## 現在の実装

- Drive / Tone / Mix / Outputの4つのメインツマミ
- グラフ上のポイントをドラッグできる4バンドのベル型パラメトリックEQ
- 各バンドの周波数・ゲイン・Q・有効/無効、ホイールによるQ調整
- 滑らかなtanhサチュレーション、4倍FIRオーバーサンプリング
- 歪み後のTone調整、EQのみの音と歪みを加えた音を混ぜるMix
- スペクトラム表示、入力・出力メーター、バイパス
- DAWのパラメーターオートメーション、設定保存・復元
- モノラル/ステレオ対応、60サンプルのレイテンシー通知

信号の流れは、入力 → EQ → サチュレーション/ToneとEQのみの音をMix → Outputです。
Mix=0%はEQのみ。Drive=0 dBでもtanhによる軽いサチュレーションが残ります。
Pro-Q 3のグラフ操作を参考にした独自実装であり、同製品の再現版ではありません。

## 内容

- `Source/PluginProcessor.*`: VST3の音声処理、パラメーター、状態保存
- `Source/PluginEditor.*`: JUCEによるネイティブUI
- `Source/DSP/EmberDSP.h`: フレームワークから独立したEQ/サチュレーション
- `Tests/`: DSP、プロセッサー、VST3読み込みの検証コード
- `CMakeLists.txt`, `cmake/`: Windowsネイティブ/MinGWクロスビルド設定
- JUCE 7.0.12は軽量化のため未同梱です。CMakeが固定コミットから自動取得します。
- `LICENSE`, `THIRD_PARTY_NOTICES.md`: ライセンス情報

この軽量版にはJUCE、コンパイラー、CMake、ビルドキャッシュ、生成済みバイナリーを含めていません。自作コード、テスト、設定は元のスナップショットと同一です。

## WindowsでVST3をビルド

必要なもの: Visual Studio 2022の「C++によるデスクトップ開発」、Windows SDK、CMake 3.22以降、Git、初回ビルド時のインターネット接続。
ZIPを展開し、このREADMEのあるフォルダーでPowerShellを開いて実行します。

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target EmberEQ_VST3
```

成功すると、通常は次の場所にVST3バンドルが生成されます。

```text
build/EmberEQ_artefacts/Release/VST3/Ember EQ.vst3
```

完成・検証後は、その`.vst3`フォルダー全体を次の標準フォルダーに配置します。

```text
C:\Program Files\Common Files\VST3\
```

Studio Oneを再起動し、ブラウザーのエフェクトからEmber EQを探します。
配置時にWindowsの管理者権限が必要になることがあります。

## テストと未完了事項

DSPのネイティブテストは2,825,008項目を通過しています。
EQの応答、倍音、DC、左右独立性、極端なパラメーター変更を検証しています。
Windows向けのプロセッサー検証、VST3ラッパー読み込み検証、画面検証のコードも同梱しました。
このスナップショットには検証途中のコードが含まれます。Studio One 5実機での確認は未実施です。

DSP単体テストの例（C++17対応g++）:

```sh
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic Tests/DSPTests.cpp -o dsp_tests
./dsp_tests
```

Linux→Windowsのクロスビルド設定も残していますが、`cmake/toolchain-mingw.cmake`の
`MINGW_ROOT`既定値は制作環境のパスです。別環境では実際のMinGWの場所を指定してください。

## ソースのライセンス

このスナップショットの独自ソースはGPL-3.0-onlyとして提供します。
JUCEおよびJUCE内のVST3 SDKはGPLv3の選択肢を利用します。軽量版ではこれらの依存ソースを除外し、取得先をビルド設定に固定しています。
依存ライブラリーの詳細は`THIRD_PARTY_NOTICES.md`と各ソースの表示を参照してください。

## 出典表示

Ember EQ のソースコードや改変版を再配布する際は、同梱の文書またはクレジットに、次の出典表示を残してください。

**Ember EQ — https://github.com/reilabot/EmberEQ-Test**

また、Ember EQ を複製・利用・改変したことを記事や制作事例などで紹介する際も、同じ URL の記載をお願いします。
