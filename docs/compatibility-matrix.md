# wolf-core Compatibility Matrix

Last updated: 2026-12-21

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
| 1 | Official 3.739 Sample (`WolfSample`) | WOLF 3.739, loose `Data/`, JP | 320×240 | Windows + MuMu x86_64 (TYN 1.78 + TAS) | Cold start → title & quit → NPC dialogue → cancel/nested choices → recruit Eddy & Yuichi → normal battles & 100G → generic shop buy & consume → key opens door → dungeon & boss → **normal ending & auto-return to title** (`frame=32366`, 800 inputs, zero debug shortcuts) + **Windows → Android → Windows save round-trip** (`(14,21)` → `(13,21)`) | Full playthrough PASS; Game.exe pixel/audio diff pending |
| 2 | 《LiEat》 EN 1.06 | WOLF 2.x, DX `Data.wolf`, EN | 320×240 | Windows + MuMu x86_64 (TYN 1.78 + TAS) | Cold start → title → new game → prologue + 72-frame `MOV1` movie → Map 5 → Map 6 → Map 10 Carol's House → `['Lie','Truth']` choice → real turn-based battle victory (`22G`) → in-game Menu Save & Load (`frame=6840`, 214 inputs) + **34.45-min logical soak** (`lieat-soak.tas`, `frame=124012`, 28 map-transition/menu cycles, PSS 93.6 MB flat) + **Windows → Android → Windows save round-trip** (`(8,14)` → `(7,14)`) | Core flow, 34.45-min logical soak & save round-trip PASS; real-time wall-clock audio soak pending |
| 3 | 《狂父》汉化 v2.01 (`MadFather201`) | WOLF 2.10, DX `Data.wolf`, CN | 640×480 | Windows + MuMu x86_64 (TYN 1.78 + TAS) | Cold start → title & 3 choices (`GALLERY` locked) → new game → full prologue → children's room → hallway & crow save → Game Over → Return to Title → Continue Load → 2F West / Dressing / Doll Room → BAD END (map 48) → Maria rescue ending (map 80) → **all 21 gems true ending → extra scene (map 95) → `2000028` unlock → unlocked `GALLERY` (map 101, CE 80 + CHARACTER viewer + return to title)** + **official `Game.exe` 640×480 title pixel diff** (`wolf-preview` `within8=96.2%` MAE 2.09; MuMu `WolfView` `within8=93.5%` MAE 3.73) | Full playthrough, 21-gem true ending & title pixel diff PASS; in-game/audio waveform parity pending |
| 4 | `The Crooked Man` v4 | WOLF 3.50+, DX v8 `Data.wolf`, Multi-lang (JP/EN/...) | 320×240 | Windows probe + MuMu x86_64 | DX v8 archive open (752 files), 315 common events, 30,504 commands, `parallel_issues=[]`, cold start → language select → persistent language reload → full Title Screen (`Load/Start/Exit`) → Start → 4-stanza opening poem → live gameplay map (David's apartment) with CSV dialogue (`ふう、ようやく片付いたな！`) | Title & live gameplay opening PASS; deeper playthrough & nested `\udb` expansion pending |
| 5 | 《LiEat2》 CN | WOLF 2.10, DX `Data.wolf`, CN | 320×240 | Windows (`wolf-preview`) | Blind test: cold start → title & audio → choice 0 → 37 confirmations → Map 5 free movement `(10,29) → (9,29)` | Blind opening & free movement PASS; deeper playthrough pending |
| 6 | 《Alice Mare》 CN | WOLF 2.10, DX `Data.wolf`, CN | 320×240 | Windows (`wolf-preview`) | Blind test: archive open (476 files) → title & audio → choice 0 → 18 confirmations → **Map 1 free movement `(13,10) → (12,10)`** | Blind opening & free movement PASS; deeper playthrough pending |
| 7 | 《LiEat3》 CN | WOLF 2.10, DX `Data.wolf`, CN | 320×240 | Windows (`wolf-preview`) | Blind test: title & audio → choice 0 → 98 confirmations → **Map 6 free movement `(14,28) → (13,28)`** | Blind opening & free movement PASS; deeper playthrough pending |
| 8 | 《樱色物语》 CN | WOLF 2.10, DX `Data.wolf`, CN | 640×480 | Windows (`wolf-preview`) | Blind test: title & audio → choice 0 → 5 confirmations → **Map 0 free movement `(10,6) → (9,6)`** | Blind opening & free movement PASS; deeper playthrough pending |
| 9 | 《Misao（新版）》 CN | WOLF 2.10, DX `Data.wolf`, CN | 640×480 | Windows (`wolf-preview`) | Blind test: archive open (425 files) → title & audio (`--startup-test` PASS); intro did not reach free movement within 30k auto-confirm frames | Title PASS; intro flow / PNG asset gap |
| 10 | 《小红帽之狼》 CN | WOLF 2.10, DX `Data.wolf`, CN | 640×480 | Windows (`wolf-preview`) | Blind test: archive open (350 files) → magic-byte BMP/PNG/JPEG load fix → title & audio (`--startup-test` PASS) | Title PASS; intro flow pending |
| 11 | 《神大人的心脏》 CN | WOLF 2.10, DX `Data.wolf`, CN | 640×480 | Windows (`wolf-preview`) | Blind test: title & audio (`--startup-test` PASS); cleared `121` & `160`, paused at opcode `250` (`4096`) | Title PASS; opcode `250` variant gap |
| 12 | 《孤岛的人鱼》 CN | WOLF 2.10, DX `Data.wolf`, CN | 640×480 | Windows (`wolf-preview`) | Blind test: title & audio (`--startup-test` PASS); intro did not reach free movement within 30k auto-confirm frames | Title PASS; intro flow pending |
| 13 | 《幸福的黑猫》 CN | WOLF 2.10, DX `Data.wolf`, CN | 640×480 | Windows (`wolf-preview`) | Blind test: title & audio (`--startup-test` PASS); cleared `121`, reached map movement (`160ms` fixed probe step too short for hero speed/event) | Title & map entry PASS; step timing check pending |
| 14 | 《丧尸千金与魔法使》 CN | WOLF 2.10, DX `Data.wolf`, CN | 640×480 | Windows (`wolf-preview`) | Blind test: title & audio (`--startup-test` PASS); gameplay paused at Map 18 opcode `201` (`args 1`) | Title PASS; opcode `201` variant gap |
| 15 | 《鬼游》 CN | 130427, Data.wolf | 640×480 | Windows, headless | Easy mode, all four doll parts, warehouse bat, rooftop, shrine epilogue, END5 TRUE END and return to title. 22 scripts, 118952 frames, 7336 inputs. | PASS on fix/onigokko. Android and END6 untested. |

### Mad Father v2.01, MuMu direct debug launch (2026-12-17)

The DATA2 story branch reads the library fairy tale, opens the safe, collects oil, uses the cutter, sends Snowball through the hole and fills the lighter. Both consumables drop from one to zero after the map 14 choice. The player crosses the cleared stairs and saves DATA3 outside the laboratory (25,626 frames, 851 inputs). A separate process loads DATA3, reaches the morgue, picks up a ladder and obtains the chainsaw in the attic (9,114 frames, 273 inputs). Map 9 still reports missing base tiles 573 and 608. The chapel ending and post-ending title remain unverified.

### Mad Father v2.01, MuMu direct debug launch (2026-12-18)

The extended DATA3 run collects the bucket and eye jar first, changing the item selection in the attic. After the chase and two barrel interactions, the player saves DATA4 in the underground hall (14,442 frames, 555 inputs). A fresh process verifies both items and follows the locked door and painting sequence to map 46 (5,400 frames, 270 inputs). The route uses isolated WCS saves and muted playback. The early map 48 visit alone does not establish BAD END.

### Mad Father v2.01, MuMu direct debug launch (2026-12-20)

The story continues from DATA4 through the chapel, mirror and diary to DATA1 on map 39. A new process loads DATA1 and plays through the prison, cave, chandelier, puzzle, incinerator, portal and pursuit. Leaving Maria behind leads to map 35 event 4 (frame 73010, variable 0 = 17) and map 48 event 0 (74870, variable 0 = 500). The replay checks the `BAD END` text picture at 76910, confirms the key wait, then verifies the scripted title return at 77090 and three choices with index 1 at 77570 (2093 inputs). This covers a story ending. Extra content, rendering and audio parity remain open. Map 96 also reports missing tile 381 on the diary route.

### Movement and ending regressions on MuMu (2026-12-20)

Using the game speed table and live autonomous routes, the updated DATA1 replay confirms map 35 event 4 at frame 73400 (variable 0 = 17), the BAD END caption at 77300 and title return at 77480 (77960 frames, 2115 inputs). A separate profile reads Maria's diary before reaching DATA1. Using medicine later changes the branch at the same event (77988, variable 0 = 19). The replay visits map 76, returns to map 35 event 12, reaches map 80 event 1, checks the credits layers and returns to the title at 103410 (103800 frames, 2345 inputs). Both profiles were restarted and tested by selecting GALLERY. The menu remained open and CONTINUE worked. The extra scene on map 95 was not reached.

## Cross-Platform Save Round-Trip Evidence (2026-12-16)

| Game | Windows Save (`map, x, y`) | Windows `.wcs` SHA-256 | Android Updated `.wcs` SHA-256 | Windows Reload Result |
| --- | --- | --- | --- | --- |
| `WolfSample` | `map=1 (14, 21)` | `DA3EF818594733BA4F24AEACF8F3F7AB96A0BCF9CD6760CAC46A3F31C5EE2E73` | `831E7618A299613044E13461709726C2936DC04DAFFEBC6C00E8AA558BE93ECF` | `LOADED map=1 x=13 y=21 gold=0` (`exit=0`) |
| `LiEat106` | `map=5 (8, 14)` | `C0130428F22EDAB9A669AFB0FCD507C4C47691B3F00FC337AC2201FED56D183A` | `2FF36F6217AD0550CA411616F24B061E77C671CB580C23959F9F919E2493D485` | `LOADED map=5 x=7 y=14 gold=0` (`exit=0`) |

## Known Limitations / Open Work

- Official `Game.exe` in-game gameplay-frame and audio-waveform parity reports (640×480 title pixel diff completed for `MadFather201`: `wolf-preview` `within8=96.2%`, MuMu `WolfView` `within8=93.5%`; desktop preview title fog/in-viewport menu and Android menu alignment/font deltas documented).
- Full native `.sav` snapshot serialization (beyond Format 3 envelope cipher) for direct `Game.exe` ↔ `wolf-core` `.sav` interchange.
- Advancing the 12-game v2 matrix from title/opening pass to full blind-test gameplay & ≥3 normal endings by closing classified general gaps: in-game opcode `161` (`PreparationTransition`), opcode `270`/`121` variants, WOLF 2.00/2.01 encrypted `.dat` headers (`人鱼沼`, `Misao（旧版）`), and custom non-102 title menus (`Entity`, `SecreTalk`, loose `女子高中生和若隐若现的幽灵`).
- Real-time wall-clock audio soak for `LiEat` (34.45-min logical-clock soak passed on MuMu) and 2-hour Windows + MuMu x86_64 stability runs; ARM64 real device validation (requires user authorization).

## 2026-12-21 Siquila Collection Startup/Title Batch

Source: `丝绮拉工作室汉化合集` (read-only). 172 top-level zips were screened; 48 WOLF roots from 47 extracted folders (one zip contains two roots; one byte-identical zip was deduplicated). Tested with the native `wolf-probe --startup` and a separate headless title runner that either selects title choice 0 or drives custom/parallel titles with periodic confirm input and submits text for opcode 122 keyboard input.

| Scope | Result | Evidence / limits |
| --- | --- | --- |
| Startup/title metadata (`--startup`) | 48/48 roots return rc=0 | 33 native choice titles, 15 custom/parallel/no-`102` titles; all deferred/parallel diagnostics retained in external `wolf-validation/siquila-wolf/probe-results.json` |
| Enter first map from title | 48/48 roots reach `on_map()` in headless simulation | choice 0 for menu titles; simulated confirm for custom titles; max 2500 frames; external `titleplay-results.json` |
| Newly exercised engine features | Verified by `wolf-vm-test` / real data parsing | title route codes 19/20, title parallel common events, parallel map transfer handoff, user DB string variable addresses, virtual string files (write/read/list), opcode 122 keyboard text input, CP936/CP932 heuristic decoding, SE stop fade and two-argument key control form |
| Not claimed | — | Full playthrough/endings, pixel/audio parity, Android device run for this collection, title-map tile/character visual composition on hosts |
| Extended headless gameplay check | 《操》旧版/新版 + 《人鱼沼》 | Reached multiple maps/dialogues with simulated confirm/move input for 3600 map frames after title: 人鱼沼 2 maps, 9 messages, `unsupported=0`, `parallel_issues=0`; 操旧版 2 maps / 15 messages, 操新版 3 maps / 16 messages, `unsupported=0` (one background common 13 `opcode=124` indirect-destination diagnostic remains) |
