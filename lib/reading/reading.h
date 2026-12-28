#pragma once
// 出生図から日本語の鑑定文を組み立てる

#include <string>
#include <vector>

#include "chart.h"

namespace reading {

struct Section {
  std::string title;  // 画面上部に出す見出し（短め）
  std::string body;   // 本文（"\n" で改行）
};

std::vector<Section> buildReading(const astro::Chart& chart);

// ホーム画面などに出す一行要約: "太陽 牡羊座／月 蟹座／ASC 天秤座"
std::string summaryLine(const astro::Chart& chart);

// 「火 地 風 水」の重み付きスコア（太陽・月=3, ASC・水金火=2, 木土=1）
void elementScores(const astro::Chart& chart, int out[4]);
void modalityScores(const astro::Chart& chart, int out[3]);

}  // namespace reading
