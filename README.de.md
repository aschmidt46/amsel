# Antons Multi-System-Emulator (AMSEL)<img src="resources/amsel.png" height="auto" width="80" style="border-radius:50%">

Cross-Plattform Emulator-Produktlinie in C++ (NES, DMG, CGB, GBA, NDS)

## <a href="https://aschmidt46.github.io/amsel/">Web-Demo</a>

<img src="resources/crystal.png" width="48%">   <img src="resources/zelda.png" width="48%">
<img src="resources/super-circuit.png" width="48%">   <img src="resources/emerald.png" width="48%">
<img src="resources/black.png" width="48%">   <img src="resources/mkds.png" width="48%">

## Systeme und Kompatibilität
Jedes System enthält einen Debugger, der mehr oder weniger Funktionalität enthält je nach meinen Anforderungen.
### Nintendo Entertainment System
- Verhalten ist an NTSC abgestimmt, experimenteller PAL-Modus
- Die häufigst verwendeten Mapper sind implementiert (MMC1, UxROM, CNROM, (MMC3), AxROM)
- MMC3 implementierung ist unvollständig mit stark vereinfachtem IRQ Timing, manche Spiele laufen wenn überhaupt nur mit visuellen Glitches
### Nintendo Gameboy Color (unterstützt auch originale Gameboy-Spiele)
- DMG Spiele laufen nur in schwarz-weiß
- Die meisten Mapper sind implementiert (MBC1, MBC2, MBC3, MBC5)
- Die Echtzeituhr von entsprechenden Cartridges ist aktuell noch nicht implementiert
- Einige wenige Spiele funktionieren aufgrund von obskuren DMA Timings nicht korrekt
- Link Cable Emulation via TCP, das Master-Gerät hat aufgrund von Latenz Audio Glitches
### Nintendo Gameboy Advance
- Besteht ARMWrestler, arm.gba und thumb.gba von jsmolka, die meisten SingleStepTests
- Echtzeituhr implementiert
- Die meisten Spiele, welche nicht präzise Timings oder obskures Verhalten benötigen, laufen
- Timings, Waitstates nicht implementiert
- Performance schwach
### Nintendo DS
- Die meiste Peripherie ist implementiert
- Firmware lässt sich booten
- 3D GPU funktioniert größtenteils
- Audio funktioniert größtenteils
- Wifi fehlt

## Features
- Persistente Einstellungen (Lautstärke, Tastenbelegungen, Sprache, etc.)
- Persistente Speicherstände
- Visueller Debugger / Disassembler
- Lokaler Mehrspieler (NES)
- Experimenteller Online-Mehrspielermodus (Gameboy, Nur Desktop)
- Gamepad-Unterstützung
- CRT-Shader
- Lokalisierung über JSON-Dateien (standardmäßig deutsch, englisch)
- React-Weboberfläche, ermöglicht Nutzung auf Smartphones

## Aufbau
Das Projekt ist zum Großteil in C++ geschrieben. Die einzelnen Konsolen sind größtenteils von der Benutzeroberfläche entkoppelt, dadurch lässt sich das Programm einfach um neue Systeme erweitern. Die Steuerung ist auch entkoppelt, allerdings stellt die Bibliothek aktuell nur eine begrenzte Auswahl an Tasten zur Verfügung. Es existiert aktuell keinerlei Unterstützung für analoge Eingabe (bzw. Analoge Eingabe wird immer in an / aus Signale konvertiert). Es werden Touch screen Konsolen unterstützt, wofür das betroffene Bildschirmareal frei gesetzt werden kann. Mit dem NDS kommt zur API die Unterstützung von mehreren Bildschirmen pro Konsole, welche sich jedoch eine Auflösung teilen. Zusätzlich ist das Einstellen von Bildschirm-Layouts möglich, um besagte Bildschirme frei zu platzieren. (Rotation wird aktuell noch nicht unterstützt)
Die Benutzeroberfläche ist aktuell in Dear ImGui implementiert, das ganze Desktop-Frontend läuft in einem OpenGL-Kontext.

Den Gameboy-Emulator hatte ich zuerst in einem eigenständigen Projekt in Rust implementiert, um die Sprache zu lernen. Anschließend habe ich in dem Projekt ein Foreign Function Interface zu C++ mit Rust CXX gebaut, um es in das NES-Projekt zu integrieren. Mit Corrosion lässt sich ein Rust-Paket mit CXX sehr leicht in ein vorhandenes CMake-Skript eingliedern.

Für die Web-App definiert der Emulator eine Javascript-Schnittstelle und wird mit Emscripten kompiliert.
Die Oberfläche selbst ist in React / Typescript geschrieben.

<img src="resources/feature-model.png" width="100%">
Den Emulator habe ich als Software-Produktlinie (SPL) entwickelt. Die einzelnen Features lassen sich beim Konfigurieren als CMake-Optionen setzen und entsprechend des Feature-Modells gültige Produkte erzeugen <a href="https://en.wikipedia.org/wiki/Feature_model">(siehe hier)</a>. Im Lösungsraum habe ich eine Kombination aus Preprozessor und Build-System verwendet, um die Variabilität herzustellen.

# Build

Erfordert CMake.
Erfordert Python 3 für das Bauen von glad.
Erfordert Rust bzw. Cargo für den Gameboy-Teil.

Achtung: Kann mit MSVC nur im Release Modus gebaut werden, wegen eines Problems mit dem Debug Level in Rust.
Achtung: Statisches Binden von libstdc++23 (standard bei mingw) benötigt eine neue Version von g++ / clang.

Bauen:
```
cd build
python -m venv .venv
.venv/Scripts/activate.<ps1/bat/sh...>
python -m pip install jinja2
cmake ..
make
```
## Bauen der Web-App

Erfordert Emscripten und npm.
Falls der cgbcore reinkompiliert wird, muss die rust nightly toolchain installiert sein, sowie rust-src, da die rust-std neu gebaut werden muss, um -pthread von emscripten zu unterstützen.
Für den Build-Ablauf siehe build.yaml.

```
emcmake cmake .. -DFEATURE_WEB=ON -DFEATURE_DESKTOP=OFF
make
```
Dann in src/web:
```
npm install
npm run dev         (startet Entwicklungsserver)
npm run build       (Baut Webseite für Auslieferung)
```

## Bauen des Libretro-Core

Muss auf Windows mit MSVC gebaut werden, falls der Core mit den Standard-Releases von Retroarch funktionieren soll.

```
cmake .. -DFEATURE_LIBRETRO_CORE=ON -DFEATURE_DESKTOP=OFF
```

Dann entsprechendes Build-Werkzeug verwenden.

## Ausführen der Tests

```
cmake .. -DFEATURE_TEST_SUITE=ON
make test
```

# Ressourcen
System Referenzen / Test-Roms die mir bei der Entwicklung sehr geholfen haben.

## NES
[NesDev Wiki](https://www.nesdev.org/wiki/NES_reference_guide)  
[6502 instruction reference](https://www.masswerk.at/6502/6502_instruction_set.html)  
[Blargg's APU reference](https://www.nesdev.org/apu_ref.txt)  
[NesDev Forums](https://forums.nesdev.org/) (Spiel-spezifische Probleme)  
[test roms](https://github.com/christopherpow/nes-test-roms)

## Gameboy
[gbdev pandocs](https://gbdev.io/pandocs/)  
[src/cgb/resources/Opcodes.json](https://gbdev.io/gb-opcodes/optables/)  
[SM83 instruction set reference](https://rgbds.gbdev.io/docs/v1.0.4/gbz80.7)  
[Blargg's test roms](https://github.com/retrio/gb-test-roms)  
[cgb-acid2 test rom](https://github.com/mattcurrie/cgb-acid2)

## GBA
[GBATEK](https://problemkaputt.de/gbatek.htm)  
[ARM7TDMI Datasheet](https://www.dwedit.org/files/ARM7TDMI.pdf)  
[TONC](https://www.coranac.com/tonc/text/) (PPU Erklärung + Test-Roms)  
[Explaining GBA Real-Time Clock](https://bmchtech.github.io/post/rtc/)  
[Notes on GBA PPU: Windows and Blending](https://raddad772.github.io/2025/01/02/notes-on-GBA-PPU-windows-and-blending.html)  
[Cartridge Backup Storage](https://dillonbeliveau.com/2020/06/05/GBA-FLASH.html)  
[GBA Audio](https://jsgroth.dev/blog/posts/gba-audio/)  
[ARM7TDMI single-step tests](https://github.com/SingleStepTests/ARM7TDMI)  
[armwrestler test rom](https://github.com/destoer/armwrestler-gba-fixed)  
[jsmolka test suite](https://github.com/jsmolka/gba-tests)  
[mGBA test suite](https://github.com/mgba-emu/suite)

## NDS
\+ Alles zum GBA  
[GBATEK](https://problemkaputt.de/gbatek.htm)  
[GBATEK addendum](https://melonds.kuribo64.net/board/thread.php?pid=6560)  
[Living on the Edge](https://hydr8gon.github.io/noods/2021/01/15/living-on-edge.html)  
[Nintendo DS Geometry and Rendering Engine notes](https://raddad772.github.io/2025/03/14/nds_ge_re_basics.html)  
[MelonDS Blog + Forums](https://melonds.kuribo64.net)  
[MelonDS Quelltext](https://github.com/melonDS-emu/melonDS)  
[Shonumi Blog](https://shonumi.github.io/blog/nds_rolling.html)  
[libnds examples](https://github.com/devkitPro/nds-examples) (+ calico Quelltext)  
[blocksds examples](https://codeberg.org/blocksds/sdk)  
[rockwrestler test rom](https://github.com/RockPolish/rockwrestler)  
[armwrestler test rom](https://github.com/Atem2069/armwrestler-fixed)

# Lizenz
AMSEL ist lizensiert unter BSD-3.
Teile des NES-PPU Codes sind abgeändert aus olcNES übernommen (<a href="https://github.com/OneLoneCoder/olcNES#license-olc-3">Siehe Lizenz</a>).
