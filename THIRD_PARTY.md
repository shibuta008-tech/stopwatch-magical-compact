# 使用しているもの / Third-party components

本体のコードと 3D モデルは [MIT](LICENSE) です。書き込みデータ（インストール用ページの `firmware.bin`）には次のものが含まれます。
The code and the 3D model are [MIT](LICENSE). The built firmware also contains:

| Component | License |
|---|---|
| [M5GFX](https://github.com/m5stack/M5GFX) 0.2.36, [M5Unified](https://github.com/m5stack/M5Unified) 0.2.29 | MIT ([text](licenses/M5GFX-M5Unified.txt)) |
| 日本語フォント `lgfxJapanGothic`, `lgfxJapanGothicP`（M5GFX に入っている、IPA フォントから作られたもの / derived from the IPA fonts, in M5GFX） | IPA Font License v1.0 ([text](licenses/IPA-font.txt)) |
| DejaVu 56, 72 (in M5GFX) | [text](licenses/DejaVu.txt) |
| FreeSansBold 12pt, 18pt（GFX フォント / GFX fonts, in M5GFX） | 2-clause BSD, Adafruit Industries ([text](licenses/Adafruit-GFX.txt)) |
| ★☆蠍 の 3 字 / three letters of efont (in M5GFX) | [text](licenses/efont.txt) |
| [ESP-IDF](https://github.com/espressif/esp-idf) 5.5 | Apache-2.0 ([text](licenses/Apache-2.0.txt)) |
| [arduino-esp32](https://github.com/espressif/arduino-esp32) 3.3.12 | LGPL-2.1 |
| タロットの絵 / tarot art: Pamela Colman Smith, *Rider–Waite–Smith tarot* (1909), scans from Wikimedia Commons | Public domain |
| ペン工場の音 / pen factory sounds | ChatGPT で生成 / generated with ChatGPT |

元の IPA フォントは [IPA フォントのページ](https://moji.or.jp/ipafont/)から手に入ります。M5GFX の変換済みのデータは [M5GFX](https://github.com/m5stack/M5GFX/tree/master/src/lgfx/Fonts/IPA) にあります。
ライブラリを差し替えて作り直す手順は [README](README.md#作る書き込む) にあります（すべてのソースと版の指定がこのリポジトリにあります）。

The installer page loads [ESP Web Tools](https://github.com/esphome/esp-web-tools) (Apache-2.0).
