# wolf-core Compatibility Matrix

Last updated: 2026-12-16

## Supported Formats & Capabilities

| Feature | Status | Evidence |
| --- | --- | --- |
| Loose `Data/` (WOLF 2.x & 3.x) | Verified | Official 3.739 Sample (`WolfSample`) |
| DXA v3/v4/v5 (`Data.wolf`, WOLF 2.00–2.10) | Verified | 《狂父》汉化 v2.01, 《LiEat》EN 1.06 |
| DXA v8 (`Data.wolf`, WOLF 3.50+, AES+XOR+Huffman+LZ) | Verified | `The Crooked Man v4` (37.8 MB, 752 files) |
| `CommonEvent.dat` (`0x8f`, `0x93`, `0xcc`) & 62-byte notice strip | Verified | All 4 tested games |
| `DataBase` / `CDataBase` / `SysDatabase` (`0xc1`/`0xc2`/`0xc4`, `tag==120000`, linked tables) | Verified | All 4 tested games + `wolf-vm-test` |
| Opcode `251` CSV DB Import (UTF-8 BOM, RFC 4180 multi-line) | Verified | `The Crooked Man v4` + `wolf-vm-test` |
| Audio (OGG/WAV/MP3 + pure-C++ SMF Format 0/1 MIDI synth) | Verified | `WolfSample` `.mid`, `MadFather201` `.ogg`, `LiEat106` `.ogg` |
| Cross-platform WCS Save Round-Trip (Windows ↔ Android ↔ Windows) | Verified | 2 games (`WolfSample`, `LiEat106`) on Windows + MuMu Android 15 x86_64 |
| Official WOLF Format 3 `.sav` Cipher (`decode_native_save`/`encode_native_save`) | Verified (unit) | Round-trip & truncation tests in `wolf-vm-test`; full Game.exe snapshot interop pending |

## Tested Games Matrix

| # | Game | Version / Format | Resolution | Platform Tested | Verified Flow | Status |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Official 3.739 Sample (`WolfSample`) | WOLF 3.739, loose `Data/`, JP | 320×240 | Windows + MuMu x86_64 (TYN 1.78 + TAS) | Cold start → title & quit → NPC dialogue → cancel/nested choices → recruit Eddy & Yuichi → normal battles & 100G → generic shop buy & consume → key opens door → dungeon & boss → **normal ending & auto-return to title** (`frame=32366`, 799 inputs, zero debug shortcuts) + **Windows → Android → Windows save round-trip** (`(14,21)` → `(13,21)`) | Full playthrough PASS; Game.exe pixel/audio diff pending |
| 2 | 《LiEat》 EN 1.06 | WOLF 2.x, DX `Data.wolf`, EN | 320×240 | Windows + MuMu x86_64 (TYN 1.78 + TAS) | Cold start → title → new game → prologue + 72-frame `MOV1` movie → Map 5 → Map 6 → Map 10 Carol's House → `['Lie','Truth']` choice → real turn-based battle victory (`22G`) → in-game Menu Save & Load (`frame=6840`, 214 inputs) + **Windows → Android → Windows save round-trip** (`(8,14)` → `(7,14)`) | Core flow & save round-trip PASS; 30-min soak pending |
| 3 | 《狂父》汉化 v2.01 (`MadFather201`) | WOLF 2.10, DX `Data.wolf`, CN | 640×480 | Windows + MuMu x86_64 (TYN 1.78 + TAS) | Cold start → title & 3 choices (`GALLERY` locked) → new game → full prologue → children's room investigation & items → hallway & crow save point → Game Over → Return to Title → Continue Load Slot 2 (`frame=22556`) → 2F West Hallway → Dressing Room (`frame=20120`) | Mid-game & return-to-title PASS; normal ending + unlocked `GALLERY` + Game.exe diff pending |
| 4 | `The Crooked Man` v4 | WOLF 3.50+, DX v8 `Data.wolf`, Multi-lang (JP/EN/...) | 320×240 | Windows probe + MuMu x86_64 | DX v8 archive open (752 files), 315 common events, 30,504 commands, `parallel_issues=[]`, cold start → language select → persistent language reload → full Title Screen (`Load/Start/Exit`) → Start → 4-stanza opening poem → live gameplay map (David's apartment) with CSV dialogue (`ふう、ようやく片付いたな！`) | Title & live gameplay opening PASS; deeper playthrough & nested `\udb` expansion pending |

## Cross-Platform Save Round-Trip Evidence (2026-12-16)

| Game | Windows Save (`map, x, y`) | Windows `.wcs` SHA-256 | Android Updated `.wcs` SHA-256 | Windows Reload Result |
| --- | --- | --- | --- | --- |
| `WolfSample` | `map=1 (14, 21)` | `DA3EF818594733BA4F24AEACF8F3F7AB96A0BCF9CD6760CAC46A3F31C5EE2E73` | `831E7618A299613044E13461709726C2936DC04DAFFEBC6C00E8AA558BE93ECF` | `LOADED map=1 x=13 y=21 gold=0` (`exit=0`) |
| `LiEat106` | `map=5 (8, 14)` | `C0130428F22EDAB9A669AFB0FCD507C4C47691B3F00FC337AC2201FED56D183A` | `2FF36F6217AD0550CA411616F24B061E77C671CB580C23959F9F919E2493D485` | `LOADED map=5 x=7 y=14 gold=0` (`exit=0`) |

## Known Limitations / Open Work

- Official `Game.exe` pixel-by-pixel and audio-waveform parity reports for `WolfSample` (3.739) and `MadFather201` (2.10).
- 《狂父》 v2.01 normal ending & unlocked `GALLERY` title check.
- Full native `.sav` snapshot serialization (beyond Format 3 envelope cipher) for direct `Game.exe` ↔ `wolf-core` `.sav` interchange.
- Expanding the v2 matrix from 4 to ≥10 independent 2.x/3.x games (≥3 normal endings).
- 30-minute `LiEat` soak and 2-hour Windows + MuMu x86_64 stability runs; ARM64 real device validation (requires user authorization).
