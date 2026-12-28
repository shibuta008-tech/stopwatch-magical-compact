#pragma once
// 相性（シナストリー）から日本語の鑑定文を組み立てる

#include <string>
#include <vector>

#include "reading.h"
#include "synastry.h"

namespace reading {

// ページ: ふたりの相性 / 心の通い方 / 惹かれ合う力 / 会話と価値観 / 試練と成長 / アドバイス
//   nameA・nameB は画面に出す呼び名。romantic なら恋人・夫婦向けのひと言を添える
std::vector<Section> buildSynastryReading(const astro::Chart& A, const std::string& nameA,
                                          const astro::Chart& B, const std::string& nameB,
                                          const astro::SynastryChart& syn, bool romantic);

// "★★★★☆"
std::string starsLabel(int stars);

}  // namespace reading
