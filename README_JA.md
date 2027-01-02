<div align="center">

# wolf-core

**組み込み可能な C++20 WOLF RPG 互換ランタイムコア**

[![CI](https://github.com/SIRENA-Core/wolf-core/actions/workflows/ci.yml/badge.svg)](https://github.com/SIRENA-Core/wolf-core/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/SIRENA-Core/wolf-core)](https://github.com/SIRENA-Core/wolf-core/releases)
[![License](https://img.shields.io/badge/License-AGPL--3.0-blue.svg)](LICENSE)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C.svg)](CMakeLists.txt)
[![CMake](https://img.shields.io/badge/CMake-3.22%2B-064F8C.svg)](CMakeLists.txt)

[简体中文](README.md) · [English](README_EN.md) · **日本語**

</div>

---

`wolf-core` はプラットフォーム非依存で組み込み可能な **C++20 製 WOLF RPG 互換ランタイムコア** です。デスクトッププレビューアと Android ホストで、同一のイベント仮想マシン・マップ描画ロジック・入力仕様・60 Hz 論理クロックを共有します。コア静的ライブラリ `wolf_core` は Android / JNI / SDL / Tyranor Next に依存せず、単体でビルド・組み込みが可能です。

> Android 向け APK やホスト実装については **[Tyranor-Next-WOLF](https://github.com/SIRENA-Core/Tyranor-Next-WOLF)** をご覧ください（Git サブモジュールで本リポジトリのコミットを固定しています。本リポジトリ単体のビルドに Android プロジェクトの取得は不要です）。

## アーキテクチャ概要

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/architecture-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="docs/assets/architecture-light.svg">
  <img alt="wolf-core アーキテクチャ図" src="docs/assets/architecture-light.svg" width="100%">
</picture>

## ビルドターゲット

| ターゲット | 種別 | 用途 |
| --- | --- | --- |
| `wolf_core` | CMake 静的ライブラリ | プラットフォーム非依存のランタイムコア（詳細は [ホスト接続 API](docs/host-api.md)） |
| `wolf-preview` | 実行ファイル | Windows SDL3 デスクトッププレビューア（対話操作・`--smoke-test` 対応） |
| `wolf-probe` | 実行ファイル | 展開ディレクトリ・`Data.wolf`・起動イベントを読み取り専用で解析し JSON 出力 |
| `wolf-vm-test` | 実行ファイル | イベント・移動・当たり判定・入力・セーブ往復の自動回帰テスト |

## ビルド方法

### 1. コア静的ライブラリのみ（クロスプラットフォーム）

**CMake 3.22+** および **C / C++20** 対応コンパイラ（MSVC / GCC / Clang）が必要です。初回構成時に LZ4 を自動取得・検証します。

```sh
cmake -S . -B build/core -DWOLF_PREVIEW=OFF -DWOLF_PROBE=OFF
cmake --build build/core --config Release
```

### 2. 全ターゲットを一括ビルド（Windows）

Visual Studio（「C++ によるデスクトップ開発」ワークロード）と CMake を導入後、以下で全ターゲットをビルドできます。

```powershell
.\build.ps1

# お手元の WOLF RPG エディター公式サンプル、または所持ゲームディレクトリに置き換えてください
$env:WOLF_SAMPLE = 'D:\Games\WolfSample'
.\build\Release\wolf-preview.exe $env:WOLF_SAMPLE
.\build\Release\wolf-probe.exe $env:WOLF_SAMPLE --startup
```

- デスクトップツールは展開済みディレクトリおよび対応済みの `Data.wolf` を読み込めます。
- 依存ライブラリのバージョンと SHA-256 は [CMakeLists.txt](CMakeLists.txt) に固定されています。
- **オフラインビルド**：`build/downloads/` に `lz4.zip`、`json.zip`、`sdl.zip`、`ttf.zip`、`stb.zip`、`dr_libs.zip` を事前配置してください。
- Windows 以外で `wolf-preview` をビルドする場合は、SDL3 と SDL3_ttf を環境側で用意してください。

## コア SDK リリース

`v<major>.<minor>.<patch>` タグをプッシュすると、[リリースワークフロー](.github/workflows/release.yml) が Windows x64 MSVC Release 静的ライブラリをビルドし、`wolf-core-windows-x64.zip` と `.sha256` を公開します。

- `include/`：公開ヘッダ（`wolf.hpp`、`world.hpp`、`map_scene.hpp`）
- `lib/`：`wolf_core.lib`、`wolf_lz4.lib`（リンク時は両方が必要）
- ルートおよび `licenses/`：ライセンス本文とサードパーティ表記

他プラットフォームでは CMake によるソースビルドを推奨します。Android モジュールはリリースタグではなく Git サブモジュールのコミットで追従します。

## 検証・テスト

自動テストには **Python 3.11+** と **uv** を使用します。標準回帰は **WOLF RPG エディター公式 3.739 サンプル（`WolfSample`）** を対象としています。追加サンプル用の環境変数は未所持なら省略可能で、結果上で `PASS` / `SKIP` が区別されます。

```powershell
$env:WOLF_PROBE = (Resolve-Path .\build\Release\wolf-probe.exe).Path
$env:WOLF_SAMPLE = 'D:\Games\WolfSample'

# 任意：所持している 2.x アーカイブで拡張解析テストを実行する場合
# $env:WOLF_ARCHIVE = 'D:\Games\ArchiveSample\Data.wolf'

uv run --frozen python -m unittest discover -s tests -v
.\build\Release\wolf-vm-test.exe $env:WOLF_SAMPLE
.\build\Release\wolf-preview.exe $env:WOLF_SAMPLE --smoke-test
```

## スクリーンショット

<table>
  <tr>
    <td align="center"><img src="docs/assets/screenshots/wolfsample.png" alt="WOLF RPG Editor Official Sample" width="100%"/><br/><sub>WOLF RPG エディター公式サンプル (3.739)</sub></td>
    <td align="center"><img src="docs/assets/screenshots/madfather.png" alt="Mad Father" width="100%"/><br/><sub>マッドファーザー (Mad Father)</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/assets/screenshots/mermaid.png" alt="Mermaid Swamp" width="100%"/><br/><sub>人魚沼 (Mermaid Swamp)</sub></td>
    <td align="center"><img src="docs/assets/screenshots/lieat.png" alt="LiEat" width="100%"/><br/><sub>LiEat</sub></td>
  </tr>
</table>

## 互換範囲・動作確認済みタイトル

- **検証済み範囲**：**WOLF RPG エディター公式 3.739 サンプル**および **55 作品**の WOLF 2.x / 3.x タイトル（DX v3–v5 / v8 アーカイブ、`Data/*.wolf` 分割パック、展開データ）にて、タイトル遷移・マップ移動・8方向移動と当たり判定・メッセージ描画・コモン/並列イベント・ターン制戦闘・セーブ/ロードを確認しています。バージョンや独自演出により再現度には差があります。
- **セーブ仕様**：デスクトッププレビューアは実験的な `.wcs` 形式を SDL ユーザーデータ配下の `saves/` に分離保存し、原作 Format 3 `.sav` の構造化インポート／エクスポート API を備えています。ヘッドレステストはインメモリスロットを使用します。
- **著作権・素材について**：本リポジトリには**著作権で保護されたゲームデータ・フォント・商用素材は一切含まれていません**。利用者が正当に所持するデータを用い、元データを保護するため隔離ディレクトリで検証してください。

<details>
<summary><b>動作確認済みタイトル一覧を開く（原作タイトル表記）</b></summary>

| カテゴリ | 動作確認済み原作タイトル |
| --- | --- |
| **公式サンプル** | `WOLF RPG Editor Official Sample (3.739)` |
| **うり (Uri) 作品** | `人魚沼 (Mermaid Swamp)` · `Paranoiac` · `The Crooked Man` · `The Sand Man` · `The Boogie Man` · `The Hanged Man` |
| **△○□× (みわしいば)** | `LiEat` · `LiEat II` · `LiEat III` · `Alice Mare` · `1bitHeart` |
| **主要ホラー・探索作品** | `マッドファーザー (Mad Father)` · `MISAO`（旧版 / リメイク）· `明美譚 (Akemi-tan)` · `親鳥の子` · `人体ソザイ` · `真夜中の人形使い` · `赤ずきんの狼` · `かみさまの心臓` · `死ンデル嬢と魔法使い` · `孤島の人魚` · `桜色ものがたり` · `女子高生と時々幽霊ちゃん` · `幻夢の女王` · `止まない雨は` · `少女と魔女` |
| **その他の確認済み作品** | `片道勇者 (One Way Heroics)` · `イキシテル` · `あだしのやしき` · `リフジン` · `追憶病院` · `ドブネズミアクターズ` · `しあわせな黒猫` · `幽霊と青年` · `じゃみじゃみ` · `かんがえるのやめよ` · `覚醒少年` · `罰` · `秘密` · `『』` · `Hash Beat Step` · `AMANI` · `Entity` · `SecreTalk` · `Natural+Complex` · `ChocolatE` |

</details>

## ドキュメント・ライセンス

- [ホスト接続 API](docs/host-api.md) · [互換マトリクス](docs/compatibility-matrix.md) · [動作詳細とプローブ例](docs/runtime-notes.md) · [長期目標と検証記録](docs/compatibility-goal.md)
- [変更履歴](CHANGELOG.md) · [AGPL-3.0 ライセンス](LICENSE) · [サードパーティ表記](NOTICE.md) · [依存関係と参照元](THIRD_PARTY_NOTICES.md)
