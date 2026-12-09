# 対応する変則将棋

SFEN と USI の指し手表記で局面を指定し、`go mate` または `go` で探索できます。アヒル将棋と中将棋の局面・指し手の表記と詰みの条件は、それぞれの節を参照してください。

## 性能変化系

| ルール名 | ビルド・USI での値 | どの駒の利きを借りるか |
| --- | --- | --- |
| 安南 | `annan` | 直後の味方 |
| 安北 | `anhoku` | 直前の味方 |
| 安東西 | `antouzai` | 真横の味方。両側にいれば両方 |
| 対面 | `taimen` | 直前の敵 |
| 背面 | `haimen` | 直後の敵 |
| 安騎 | `anki` | チェスのナイトの位置にいる味方すべて |
| 加南 | `tenjiku` | 自身の利きと直後の味方の利き |
| ネコ | `neko` | 同じ筋で連続する味方の列を逆順にした対応位置 |
| ネコネコ | `nekoneko` | 同じ筋で連続する敵味方の列を逆順にした対応位置 |
| 横ネコ | `yokoneko` | 同じ段で連続する味方の列を逆順にした対応位置 |
| 横ネコネコ | `yokonekoneko` | 同じ段で連続する敵味方の列を逆順にした対応位置 |
| 点鏡 | `tenkyo` | 5五を中心とする点対称の升にいる駒 |
| 天竺 | `tenjiku-mate` | 王手を受けた玉だけが、本来の利きに王手をかけている全駒の利きを加える |

借りた利きは動く駒の向きで適用します。成り、駒取り、二歩と持駒には実際の駒種を用います。安北と対面では歩・香・桂の一番奥への駒打ちと不成を禁じます。天竺では本将棋と同じ行き所の制限を適用します。他の10ルールでは行き所の制限を設けません。

天竺（ID 176）では成駒の利きも借りられ、王手が解けると借りた利きを失います。王手放置は禁止で、王手をかけた結果、相手玉が借りた利きで自玉を攻撃する手も違法です。従来の天竺は加南（ID 56）に改名されました。既存のビルド設定や USI クライアントでは、加南を引き続き `tenjiku` で指定できます。[将棋ったーのルール変更](https://github.com/na2hiro/shogitter/pull/958)

## 駒取り制限

| ルール名 | ビルド・USI での値 | 敵駒を取れる条件 |
| --- | --- | --- |
| Patrol（ID 112） | `patrol` | 移動元に味方の駒の利きがある。[将棋ったーのルール](https://shogitter.com/rule/Patrol%E5%B0%86%E6%A3%8B) |
| Lortap（ID 113） | `lortap` | 移動元に味方の駒の利きがない。[将棋ったーのルール](https://shogitter.com/rule/Lortap%E5%B0%86%E6%A3%8B) |

紐は味方の駒の本来の利きで判定します。王手にも同じ駒取り条件を適用するため、紐が付いたり外れたりするだけで王手や王手解除が起こります。空き升への移動や駒打ちでは、着手する駒の紐を問いません。成り、二歩、行き所のない駒の制限は本将棋と同じです。

## マドラシと駒取りの副作用

| ルール名 | ビルド・USI での値 | 追加ルール |
| --- | --- | --- |
| マドラシ | `madrasi` | 玉を除き、同種の敵駒の本来の利きに入ると、その駒の利きと移動能力を失う。成駒と生駒は別種として扱う。 |
| PWC | `pwc` | 取られた駒は元の所属と成生のまま取った駒の移動元に戻る。復元すると二歩や行き所のない駒になる場合は、取った側の持駒になる。 |
| ライフル | `rifle` | 駒を取ると取った駒は移動元に戻り、取られた駒は持駒になる。移動元か駒取り先が成れる範囲にあれば成・不成を選べる。行き所は戻った位置で判定する。 |
| Andernach | `andernach` | 玉以外で駒を取ると、成・不成を選んだ後に取った駒が相手側に転じる。転じると二歩になる生歩は元の所属のまま取る。行き所は駒取り後の向きで判定する。 |

PWC・ライフル・Andernach の駒取りと成りは WFP 作品展の細則に従います。マドラシは、凍結した駒の利きを除いて王手を判定し、玉を凍結の対象から外す詰将棋用の定義です。[WFP作品展登場ルール一覧](https://tsume-springs.com/web-fairy-paradise/wfprule.pdf#page=26)

4ルールとも、着手の副作用が完了した盤面で王手と王手放置を判定します。USI ではライフルの駒取りも移動元と取る駒の升で表します。

全ルールで、歩打ちによって別の駒が王手をかけて詰む場合も打ち歩詰めとして禁じます。

## クイーン王

クイーン王（ID 147）は、先後の玉が飛車と角を合わせた利きを持つルールです。玉は縦・横・斜めに何升でも進めますが、途中の駒は飛び越せません。玉の長い利きは王手と王手回避の判定にも使います。初期配置、成り、駒打ちの制限は本将棋と同じです。[将棋ったーのルール](https://shogitter.com/rule/%E3%82%AF%E3%82%A4%E3%83%BC%E3%83%B3%E7%8E%8B)

固定版は `RULESET=queen-king` でビルドし、切り替え版では `setoption name RuleSet value queen-king` を送ります。SFEN ではクイーン王を先手は `K`、後手は `k` と表します。

## アヒル詰将棋

将棋ったーのアヒル将棋（ID 171）と同様、駒を動かすか打った後に、アヒルを別の空き升に移すまでを一手と数えます。最初は駒の着手後にアヒルを盤上へ置きます。アヒルは取れず、走り駒は通過できません。 [将棋ったーのルール](https://shogitter.com/rule/%E3%82%A2%E3%83%92%E3%83%AB%E5%B0%86%E6%A3%8B)

アヒル詰将棋では、駒の着手とアヒルの移動が両方終わった盤面で王手を判定します。攻方は指定局面の手番側で、王手を続けます。玉方が王手を受けていて、どの駒の着手とアヒルの移動を組み合わせても王手が解除できなければ詰みです。駒を動かした直後の王手は、その手のアヒル移動で解除できます。打ち歩詰めは禁止で、４回の同一局面は引き分けです。攻方の玉は省略できます。玉方の持駒は SFEN に明記してください。

固定版は `RULESET=duck` でビルドし、切り替え版では `setoption name RuleSet value duck` を送ります。SFEN では盤上のアヒルを `D` と表し、省略した局面では次の着手後に初めて置きます。指し手は、詰みをかける最終手も含めて、`7g7f@5e` や `G*1b@5e` のように駒の着手の後に `@` とアヒルの移動先を付けます。`position ... moves`、`moves`、探索結果でこの表記を使います。

```text
usi
setoption name RuleSet value duck
isready
position sfen 7lk/7n1/9/9/6N2/9/9/9/9 b - 1
go mate 5000
```

この例は `3e2c@1b` までの１手詰です。桂の王手はアヒルで遮れず、１二への逃げ道はアヒルが塞いでいます。`go mate` は、玉方が最も長く持ちこたえる応手を含めた最短の詰手順を `checkmate` で返します。不詰と確定した場合は `checkmate nomate`、探索制限で決着が付かなかった場合は `checkmate timeout` を返します。`go mate infinite`、`stop`、任意の `depth`・`nodes` 制限を使えます。`go` または `go movetime <ミリ秒>` は、証明できた手順の初手を `bestmove` で返します。

## 三次元5五将棋

三次元5五将棋（5五V将棋、ID 170）は、5×5×5の盤に40枚を配置するルールです。飛車が進める長方形と角が進める斜面では、途中の駒が利きを遮ります。成りはどの層でも相手側の最奥1段が対象です。二歩は同じ筋・同じ層で判定します。`go mate` は王手を続け、最後の王手で玉方に合法な応手がなくなる最短手順を返します。片玉の詰将棋では攻方の玉を省略できます。 [将棋ったーのルール](https://shogitter.com/rule/%E4%B8%89%E6%AC%A1%E5%85%835%E4%BA%94%E5%B0%86%E6%A3%8B)・[駒の動き](https://shogitter.com/rule/%E4%B8%89%E6%AC%A1%E5%85%835%E4%BA%94%E5%B0%86%E6%A3%8B/koma)

固定版は `RULESET=mini-3d` でビルドし、切り替え版では `setoption name RuleSet value mini-3d` で選びます。`position startpos` は将棋ったーの標準初期配置です。

局面入力では、SFEN の盤面欄に層 I〜V を順に並べて `:` で区切ります。各層は `/` で区切った5段で、各段の駒は5筋から1筋へ並べます。盤面に続く手番・持駒・手数は通常の SFEN と同じです。指し手は筋 `1`〜`5`、段 `a`〜`e`、層 `1`〜`5` の3文字を1升とし、`2c22c4` は2三IIから2三IVへの移動です。成りは `3c34a4+`、駒打ちは `G*1b1` のように指定します。

```text
usi
setoption name RuleSet value mini-3d
isready
position sfen 4k/5/5/5/5:5/5/3B1/5/5:5/5/5/5/5:5/5/5/5/5:5/5/5/5/5 b G 1
go mate 1000
```

この例は `checkmate G*1b1` を返します。

## 詰中将棋

中将棋固定版は、12×12盤、取り捨て、出自を区別した成駒を含む39種、獅子・角鷹・飛鷲の二段手、居食い、じっと、先獅子を扱います。駒の動きと成りには `minase-core` の Lishogi 用設定を使います。 [Lishogi の中将棋ルール](https://lishogi.org/variant/chushogi)

`setoption name USI_Variant value chushogi` で中将棋を指定できます。`position startpos` は中将棋の初期局面です。拡張 SFEN は `盤面 手番 獅子捕獲升 手数` の4欄で、第3欄には直前に非獅子が獅子を取った升、または `-` を置きます。升名は筋が `1`〜`12`、段が `a`〜`l` です。二段手は `6f5e6d` のように始点・経由升・終点を連結します。居食いは `6i5h6i`、成りは手の末尾に `+` を付けます。 `position ... moves` で棋譜を再生し、`d` で現在の SFEN を確認できます。 [Lishogi の SFEN 実装](https://github.com/WandererXII/shogiops/blob/master/src/sfen.ts)・[指し手表記](https://github.com/WandererXII/shogiops/blob/master/src/util.ts)・[USI_Variant の使用箇所](https://github.com/WandererXII/lishogi/blob/master/ui/ceval/src/protocol.ts)

探索では、手番側が攻方として王手を続け、玉方がどう応じても詰む最短手順を返します。玉と太子が両方残っている場合は、次の一手で両方を取れることが王手の条件です。玉方が玉の移動、駒取り、太子への成りなどで全王駒の捕獲を防げない局面を詰みとし、王駒が盤上に残る最後の王手で詰手順を終えます。`mated` もこの局面で `1` を返します。Lishogi の対局棋譜は最後の王駒を取る手まで再生できます。攻方の王駒は省略できます。探索中に同一局面へ戻る変化は逃れとして扱います。 `go mate` で詰手順、`go` で証明できた詰手順の初手を返します。 [普通詰中将棋のルール](https://www.asahi-net.or.jp/~xr9s-ymgc/tume/tumechurule.html)

Rust 1.88 以降で、中将棋用の実行ファイルをビルドします。

```sh
make -C source normal RULESET=chushogi
source/KomoringHeights-by-gcc-chushogi
```

```text
usi
setoption name USI_Variant value chushogi
isready
position sfen 10lk/10i1/11G/9B2/12/12/12/12/12/12/12/12 b - 1
go mate 5000
```

この例の応答は `checkmate 1c1b` です。 `minase-core` は MIT ライセンスで提供されています。 [依存ライブラリのライセンス](../source/chushogi/LICENSE-minase-core)

## ビルドと利用

```sh
cd source
make normal TARGET_CPU=AVX2 COMPILER=g++ RULESET=annan
make normal TARGET_CPU=AVX2 COMPILER=g++ RULESET=tenjiku-mate
make normal TARGET_CPU=AVX2 COMPILER=g++ RULESET=all
```

既定のビルドは本将棋固定の `KomoringHeights-by-gcc` を作ります。`RULESET=annan` は安南固定の `KomoringHeights-by-gcc-annan` を作ります。他のルールの固定版は表の値でビルドできます。`RULESET=all` は USI の `RuleSet` オプションを持つ切り替え版 `KomoringHeights-by-gcc-all` を作ります。切り替え版の既定値は本将棋です。

```text
usi
setoption name RuleSet value annan
isready
position sfen 8k/9/9/6B2/9/9/9/9/9 b G 1
go mate 1000
```

`usi` の後は `usiok` を、`isready` の後は `readyok` を待ちます。この例は `checkmate G*1b` を返します。ルールを切り替えるときは、`setoption`、`isready`、`position` の順に送ります。`position startpos` は安南の専用初期局面、または選択ルールの平手初期局面を読み込みます。

片玉の詰将棋では攻方の玉を省略できます。玉方の持駒は SFEN に明記してください。双玉で手番側が王手を受けているときは `RootIsAndNodeIfChecked` で探索開始時の役割を選びます。

## 検証

```sh
python3 script/verify_variants.py source/KomoringHeights-by-gcc-all
python3 script/verify_variants.py source/KomoringHeights-by-gcc-chushogi --chushogi
python3 script/verify_variants.py source/KomoringHeights-by-gcc-all --oracle-dir /path/to/oracles --positions 1024
```

`--oracle-dir` で照合する対象は性能変化系の13ルールです。Haitaka Variants で `cargo build -p haitaka --release --example rule_oracle --features <rule>` を実行し、各ルール名で保存したバイナリを置きます。天竺（`tenjiku-mate`）には `a9eaa87`、他の12ルールには `87a106b` を使います。安東西でピンに見える駒が、相手に飛車や角の利きを与えている駒を取って王手筋を消せるケースは、着手後の盤面を Haitaka に再入力して検証します。

`87a106b` は、別の駒の利きが変わって詰む歩打ちを許します。参照版が勝ちと判定した歩打ちを本エンジンが除外した場合は、着手後の局面を読み込み、詰みであることを確認します。

天竺では1,021局面・55,075着手で、全合法手と着手後の SFEN が Haitaka と一致しました。従来の12ルールでは12,245局面を照合し、618,828着手で着手後の SFEN まで一致しました。安東西で追加された着手10件と、加南で除外された打ち歩詰め1件は上記の方法で確認しました。

## 実行時間の比較

天竺追加前の本将棋と変則12ルールを、Linux AVX2、Intel Core i7-6700、GCC 15.2.0、1スレッド、`USI_Hash=64` で計測しました。切り替え版の本将棋は `f1627f48` と、各変則ルールは対応する固定版と比較しました。15,000ノード到達時点の推定時間と固定問題を解く時間をそれぞれ30組交互に計測し、所要時間比の95%信頼区間の上限が全比較で1.02以下なら切り替え版を採用する基準としました。今回の計測では基準を満たせなかったため、固定版を既定にしました。

```sh
python3 script/benchmark_variants.py /path/to/KomoringHeights-by-gcc-all \
  /path/to/baseline/KomoringHeights-by-gcc /path/to/fixed-builds ~/proj/haitaka-variants
```

`fixed-builds` には `annan/KomoringHeights-by-gcc-annan` のように、各ルールのサブディレクトリに固定版を置きます。比較に使う局面は Haitaka Variants の同じコミットの `dfpn_corpus.rs` を読み込みます。

所要時間比は切り替え版を比較対象で割った値で、角括弧内は95%信頼区間です。切り替え版は1,112,416バイト、今回の本将棋固定版は412,000バイトです。

| ルール | 15,000ノード | 解答時間 | 比較対象のバイト数 | 判定 |
| --- | ---: | ---: | ---: | --- |
| `standard` | 1.0752 [0.9814, 1.1779] | 1.0279 [0.9651, 1.0948] | 403,808 | 基準外 |
| `annan` | 1.0273 [0.9998, 1.0556] | 1.0425 [0.9880, 1.1001] | 358,760 | 基準外 |
| `anhoku` | 0.9738 [0.9612, 0.9865] | 1.0288 [0.9504, 1.1135] | 362,856 | 基準外 |
| `antouzai` | 0.9753 [0.9544, 0.9967] | 1.0333 [0.9904, 1.0781] | 358,760 | 基準外 |
| `taimen` | 0.9996 [0.9773, 1.0224] | 1.0106 [0.9947, 1.0266] | 362,856 | 基準外 |
| `haimen` | 1.0135 [0.9818, 1.0462] | 1.0504 [0.9542, 1.1563] | 358,760 | 基準外 |
| `anki` | 0.9943 [0.9789, 1.0100] | 1.0773 [0.9883, 1.1743] | 362,856 | 基準外 |
| `tenjiku` | 0.9926 [0.9664, 1.0195] | 1.0441 [0.9998, 1.0903] | 358,760 | 基準外 |
| `neko` | 0.9850 [0.9605, 1.0101] | 1.0133 [0.9820, 1.0455] | 358,760 | 基準外 |
| `nekoneko` | 0.9998 [0.9717, 1.0286] | 1.0286 [0.9897, 1.0691] | 358,760 | 基準外 |
| `yokoneko` | 0.9877 [0.9704, 1.0053] | 1.0049 [0.9827, 1.0277] | 362,856 | 基準外 |
| `yokonekoneko` | 1.0054 [0.9816, 1.0297] | 0.9969 [0.9758, 1.0185] | 362,856 | 基準外 |
| `tenkyo` | 0.9924 [0.9564, 1.0298] | 1.0955 [1.0277, 1.1678] | 358,760 | 基準外 |
