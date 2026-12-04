# Klangbild Dynamik

Dynamischer EQ mit vier Bändern: Jedes Band hört nur auf seinen eigenen Frequenzbereich und senkt ihn
nur dann ab, wenn er zu laut wird – Schärfe, Dröhnen, Zischlaute oder Resonanzen werden gezähmt,
ohne den Klang dauerhaft zu verbiegen. Audio Unit für Logic Pro (außerdem VST3 und Standalone), gebaut mit [JUCE](https://juce.com).

![Klangbild Dynamik](docs/screenshot.png)

## Bedienung

Vier Bänder: **1** Tiefen-Shelf · **2** und **3** Glocke · **4** Höhen-Shelf – je mit

| Regler | Wirkung |
|---|---|
| **Frequenz** | 20 Hz – 20 kHz (auch durch Ziehen der Bandpunkte in der Anzeige) |
| **Güte / Steilheit** | Breite der Glocke (0,3 – 8) bzw. Steilheit des Shelfs |
| **Schwelle** | −60 … 0 dBFS – ab hier greift das Band ein (3:1, weiches Knie) |
| **Tiefe** | höchste Absenkung, 0 bis −18 dB (0 = Band aus) |

Gesamt: **Tempo** (langsam 20/400 ms ↔ schnell 1/25 ms Attack/Release), **Ausgang** ±12 dB,
Schalter **Spektrum** und **Dynamik** (Bypass).

Die Anzeige zeigt das Spektrum, gestrichelt die größtmögliche Absenkung je Band und durchgezogen die
Kurve, die gerade wirkt – die Balken an den Bandpunkten zeigen die aktuelle Absenkung.

### Presets
Standard · Gesang – Schärfe weg · Gesang – De-Esser · Gesang – Nähe ohne Wummern ·
Akustikgitarre – Dröhnen weg · E-Gitarre – Fizz zähmen · Bass – Bauch kontrollieren ·
Drums – Becken bändigen · Summe – sanft glätten · Nur Analyse

Eigene Einstellungen über die Leiste **Meine Presets** oben im Fenster.

### Messwerte (48 kHz, Standard)
- 3 kHz-Ton bei −10 dBFS: −6,0 dB (volle Tiefe); bei −45 dBFS: ±0 dB
- 200 Hz-Ton: nur Band 2 greift, Band 3 bleibt bei 0 dB
- Alle Bänder auf Tiefe 0: bitgenau unverändert
- Keine Latenz

## Installation in Logic Pro

Am einfachsten über den [Klangbild-Installer](https://github.com/Guitoli1/KlangbildInstaller):

```bash
curl -fsSL https://raw.githubusercontent.com/Guitoli1/KlangbildInstaller/main/install.sh | bash
```

## Selbst bauen

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```
