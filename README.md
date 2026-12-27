# Limit Order Book Matching Engine (C11)

価格優先・時間優先 (price-time priority) の指値注文板。シングルスレッド。

## 構成

| ファイル | 役割 |
|---|---|
| `price_level.c` | 同じ価格の注文を並べるFIFOキュー (イントルーシブ連結リスト)。追加・削除ともO(1) |
| `order_map.c` | order_id -> Order* のハッシュマップ (オープンアドレス法、tombstone削除、70%でリサイズ) |
| `order_book.c` | 板本体。買い板は高い順、売り板は安い順の連結リスト。マッチング、取消、数量変更 |
| `main.c` | 対話CLI (`ADD / CANCEL / BEST / QUIT`) |
| `tests/test_order_book.c` | 単体テスト + 単純な全探索の板との比較ランダムテスト |
| `tests/bench.c` | ベンチマーク |

## 設計のポイント

- **取消がO(1)**: `Order` が自分の `PriceLevel*` を持つので、取消時にレベルを探し直さない。
- **ハッシュマップの削除**: 単純に空きに戻すと、後ろに入っている別キーの探索が途中で止まるため tombstone を使う。tombstone が溜まったらリサイズ時に掃除する。
- **約定価格**: 板に先にいた注文 (resting) の価格で約定する。
- **成行注文**: 約定できなかった残りは板に載せず破棄する (IOC)。
- **数量変更**: 減らす場合は時間優先度を維持、増やす場合は列の最後尾に並び直す。
- **既知の限界**: 新しい価格レベルの挿入は、連結リストを辿るので O(価格レベル数)。レベルが数万を超えるなら赤黒木 (`PriceLevel` の `left/right/parent/color` は予約済み) に置き換える。

## ビルドと実行

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/test_order_book
./build/bench 1000000 mixed
./build/bench 1000000 deep
```
