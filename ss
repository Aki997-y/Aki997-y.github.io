コード化率情報の取得 結合テスト仕様書（案）
項目
内容
対象
【詳細設計】コード化率情報の取得 共通設計
対象リポジトリ
st-mid-file-create-process（定型）、external-service（非定型手術名）、create-bill-service（非定型医療施設）、ust-mid-file-create-service（非定型帳票数）
確認方法
テストデータ投入後、CloudWatch ログ分析で CODING_ATTEMPT／LEDGER_PROCESSING_STARTED を確認する
作成
楊（2026/11/30）
※設計レビュー前の内容をもとに作成。設計確定後に見直す。

 
1. 確認の観点
対象のルート・コード化区分でログが出ること、対象外では出ないこと
ケースごとのログ件数が設計どおりであること（8章）
ログの形式・項目の値が設計どおりであること（5〜7章）
ログ出力が業務処理に影響しないこと
ログからコード化率・帳票数を集計できること
2. 確認用クエリ（CloudWatch ログ分析）
イベントの一覧

fields @timestamp, kubernetes.container_name, log.details.event, log.details.coding_type, log.details.image_id, log.details.primary_result_value
| filter log.details.event in ["CODING_ATTEMPT", "LEDGER_PROCESSING_STARTED"]
| sort @timestamp asc
| limit 1000

件数の集計

filter log.details.event in ["CODING_ATTEMPT", "LEDGER_PROCESSING_STARTED"]
| stats count(*) as cnt by kubernetes.container_name, log.details.event, log.details.coding_type

特定画像の確認（〇〇に画像IDを入れる）

fields @timestamp, @message
| filter log.details.image_id = "〇〇"
| sort @timestamp asc

 
3. テストケース
3-1. 対象範囲
No
ルート
区分
確認内容
期待結果
1
定型
傷病名
傷病名ありの帳票を投入
st-mid-file-create-process から coding_type=DISEASE が出る
2
定型
手術名
手術名ありの帳票を投入
coding_type=SURGERY が出る
3
定型
医療施設
医療施設ありの帳票を投入
coding_type=MEDICAL_INSTITUTION が出る
4
定型
全体帳票数
帳票を投入
LEDGER_PROCESSING_STARTED が帳票ごとに1件出る
5
非定型
手術名
手術名ありの明細書等を投入
external-service から coding_type=SURGERY が出る
6
非定型
医療施設
医療施設ありの帳票を投入
create-bill-service から coding_type=MEDICAL_INSTITUTION が出る
7
非定型
全体帳票数
帳票を投入
ust-mid-file-create-service から LEDGER_PROCESSING_STARTED が出る
8
非定型
傷病名
傷病名ありの帳票を投入
CODING_ATTEMPT（DISEASE）は出ない（対象外）
3-2. 傷病名・手術名のログ件数（設計 8-1）
No
ケース
期待されるログ件数
9
入力値あり、コード化処理開始
1件
10
入力値なし、コード化処理未実行
0件
11
正常にコード取得
1件。primary_result_value に最終採用コード
12
情報なし
1件
13
コード空
1件
14
APIエラー
1件
15
後続処理エラー
1件
16
再処理
実行ごとに1件（2回処理されたら2件）
17
空入力でも既存処理がAPIを呼んでいる場合
CODING_ATTEMPT は出ない（既存のAPI呼び出しは変わらない）
3-3. 医療施設のログ件数（設計 8-2）
No
ケース
期待されるログ件数
18
名称・住所・TELがすべて空
0件
19
入力値がすべて信頼度不足で検索なし
0件
20
TEL検索を開始
1件
21
住所検索を開始
1件
22
名称検索を開始
1件
23
TEL・住所・名称を複数回検索
合計1件
24
候補なし
1件
25
複数候補で特定不可
1件
26
最終CDが 999990000
1件。primary_result_value=999990000
27
検索開始後の例外
1件
28
再処理
実行ごとに1件
3-4. ログの形式・項目（設計 5〜7章）
No
確認内容
期待結果
29
形式
JSON で、項目は details 直下にある。input／result などの入れ子がない
30
項目の省略
該当しない項目も省略されず null で出る
31
項目名・型
全リポジトリで設計 6-3 の項目名・型と同じ
32
ログレベル
INFO
33
出力回数
デバッグログの設定に関係なく1イベント1回。複数のロガーから重複して出ない
34
含めないもの
API の Request／Response 全文、認証情報・シークレット、未加工の例外本文が出ていない
35
coding_input_value
定型は OCR結果→項目マッピング→文字変換→前補正→LLM補正 後の、コード化APIに渡した値。非定型手術名は AFコード化API の name に設定した値
36
facility_*_input
実際に検索に使った値のみ。検索しなかった項目は null
37
facility_tel_input
文字列配列。定型で1件でも1要素の配列。非定型は実際に検索したTELのみ。1件目で特定した場合は1件目のみ
38
primary_result_value
定型傷病名：最終AF傷病コード／定型手術名：最終AF手術コード／定型医療施設：最終医療施設CD／非定型手術名：マスタ導出後の surgery_no／非定型医療施設：マスタ採用CDまたは 999990000
39
代替値
既存処理が「?」を採用した場合、primary_result_value が「?」（設計 6-7）
40
document_category
設計 6-5 の値。推測した値が入っていない
41
LEDGER_PROCESSING_STARTED
帳票の識別情報だけを持ち、コード化の入力・結果は含まない
42
領収書の分割
複数ファイルに分割されても、分割前の帳票単位で1件
3-5. 業務処理への影響
No
確認内容
期待結果
43
中間ファイル
改修前と同じテストデータで、中間ファイル（.res 等）の内容が変わらない
44
ログ出力の失敗
ログ出力で例外が起きても、業務処理は止まらずに続く
45
既存ログ
既存の API 監査ログ・処理ログが従来どおり出る
3-6. 集計
No
確認内容
期待結果
46
コード化率
ログから「コード取得件数 ÷ CODING_ATTEMPT件数」が集計でき、テストデータから想定した値と一致する
47
医療施設CD 9999
9999 で始まる件数が集計できる
48
全体帳票数
LEDGER_PROCESSING_STARTED の件数が FORM_ID 別・帳票種別ごとに集計でき、投入した帳票数と一致する
49
追跡
image_id／ledger_id で帳票・画像ごとにログを追える
 
4. テストデータ
定型：IT2 で使った Mock ケース（DXSuite Mock）を流用し、傷病名・手術名・医療施設の有無、空、読めない値を組み合わせる
非定型：明細書・領収書のテストデータ（作成方法は要相談）
コード空・情報なし・APIエラー・候補なし・複数候補・999990000 は、Mock の応答または入力値で再現する
再処理：同じデータを再投入する、またはエラー後のリトライで確認する
5. 確認したいこと
非定型のテストデータの作り方と、投入する環境
APIエラー・検索開始後の例外の再現方法（Mock で再現できるか）
ログ出力の例外（No.44）の確認方法（UT での確認でよいか）
「コード取得件数」をどの条件で数えるか（集計クエリの条件）
