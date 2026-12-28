#pragma once
// トランジット（指定日の星の動き）から日本語の鑑定文を組み立てる

#include <string>
#include <vector>

#include "reading.h"
#include "transit.h"

namespace reading {

// ページ: 今日の星 / 短期の流れ / 長期のテーマ / 1年のテーマ / アドバイス
std::vector<Section> buildTransitReading(const astro::Chart& natal, const astro::TransitChart& tc);

// "2026年11月8日"
std::string transitDateLabel(const astro::TransitChart& tc);

}  // namespace reading
