# StructureSizeUnlock

構造ブロックの縦・横・高さの上限(64)を引き上げる mod です(既定 999)。
対応: 1.26.60.4 / 1.26.62.01 / 1.26.70.03 / 1.26.71.01(arm64)。別のビルドでは何も書き換えず、ロードが失敗します。

上限は `src/main.cpp` の `kMaxSize`(65〜4095)で変えられます。
StructureLimitRemover(fangkuaichaoge 作, MIT)と同じ目的・同じ二変種構造で、署名とコードは、バイナリから作り直しています。
