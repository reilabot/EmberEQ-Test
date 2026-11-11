# Codexへの引き継ぎ

このZIPを展開し、README_JA.mdとSource/、Tests/、CMakeLists.txtを読んで制作を再開してください。

目的: Windows 10 / Studio One 5 Professional用の64bit VST3。自然なサチュレーションとグラフ操作できるEQ。メインツマミは最低3つ（現在Drive/Tone/Mix/Outputの4つ）。

これは開発途中のソースです。DSP単体テストは通過していますが、Studio One実機検証は未完了です。ProcessorTestsとVST3Smokeも内容を確認して実行してください。

軽量化のためJUCE本体・バイナリー・ビルドキャッシュは含みません。自作コードとテストは完全版ZIPと同一です。CMakeでJUCE 7.0.12の固定コミットを自動取得できます。ネットワークがない場合は、別途取得したJUCEのパスを-DJUCE_SOURCE_DIR=...で指定してください。MinGWクロスビルドの既定パスは旧作業環境用なので、新環境に合わせて指定してください。
