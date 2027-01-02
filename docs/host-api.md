# wolf-core Host Integration API

`wolf-core` is a standalone C++20 WOLF RPG compatible runtime library. Hosts (such as the Desktop SDL player `wolf-preview` and the Android TYN module `Tyranor-Next-WOLF`) link against the static library `wolf_core` and provide platform image decoding, surface presentation, audio playback, input mapping, and an isolated private save directory.

## Public Headers

- `native/wolf.hpp` — Archive reader (`WolfArchive`), data/map/tileset/startup loaders, `Title`, `TitlePicture`, `Sound`, `NativeSaveEnvelope`, and `game_save_dir`.
- `native/world.hpp` — Event VM (`World`), step/interact/press/feed_key, `advance_title`, `update`, `restart_title`, and save/load state.
- `native/map_scene.hpp` — Logical map camera, tile/autotile/character composition, and screen tone/zoom/shake transforms (`MapScene`).
- `native/audio.hpp` — PCM audio decoding (OGG/WAV/MP3) and pure-C++ SMF Format 0/1 MIDI synthesis.

## Lifecycle

1. **Mount Game Data (Read-Only)**:
   - Loose directory: pass `<game>/Data` directly.
   - Packed archive (`Data.wolf`, DX v3/v4/v5 or DX v8 / WOLF 3.50+): open with `wolf::WolfArchive::open(path)` and extract to an isolated host cache directory via `extract_to(cache_dir)`. Never modify original game directories or original save files.
2. **Configure Save Directory**:
   - Call `wolf::game_save_dir(host_private_saves_root, game_root)` to obtain a deterministic, per-game isolated directory for persistent `.wcs` saves. Pass an empty path `{}` for in-memory replay/sandbox sessions.
3. **Load Title**:
   - Call `wolf::read_title(data_dir, save_dir)`.
   - Standard `102`-choice titles populate `title.choices` and `title.initial_pictures`. Call `World::update_menu(...)` while idling on the title, then `World::choose_title(title, selected, elapsed, std::move(menu))` when the user confirms.
   - Custom interactive titles (opcode `123`/`101`/`130` without `102`, e.g. WOLF 3.50+ language-select or custom key-input titles) return `title.choices.empty()` with a non-null `title.continuation`. The same representation covers titles driven by parallel map/common events (`world.live_title()`); copy `*title.continuation` directly into the active opening `World` and drive it with `advance_title(elapsed, key)`. Keep the opening alive while `world.talking() || world.live_title()`.
4. **Main Loop (60 Hz Logical Clock)**:
   - While in title/opening (`!world.on_map()`): call `world.advance_title(elapsed_frames, key)`.
   - Once `world.on_map()` is true: construct `MapScene` / host scene wrapper, call `world.attach_clock(now_ms)`, and tick via `world.update(now_ms)`.
   - Route directional keys (`2/4/6/8`), confirm (`10`), cancel (`11`), and sub (`12`) through `world.press(key)` when `world.awaiting_key()`, `world.interact()` / `world.cancel_choice()` for messages/choices, `world.step(facing)` when `world.can_walk()`, and `world.feed_key(key)` for parallel `123` polling.
   - If `world.awaiting_text()` is true (keyboard string input opcode 122), pause input and call `world.submit_text(text)` when the host input dialog confirms; `world.text_input_max()` returns the script's length limit. `waiting()` includes this state and execution resumes after submission.
   - Check `world.quit_requested` to exit cleanly and `world.title_requested` to call `std::move(world).restart_title()` while preserving save slots and counters.
5. **Diagnostics**:
   - Unsupported opcodes or parameters pause only the failing event/task and populate `world.unsupported`, `world.issue()`, and `world.parallel_issues`. Hosts must surface diagnostics without silently skipping unknown commands.

## Window and text presentation

Read `title.window_art` on startup and again after returning to the title. System database table 10 supplies the pause indicator, choice background and selection cursor in rows 0–2. An empty file means the project omitted that graphic; `configured` is false only when all three are empty, in which case hosts may draw their fallback window and cursor. Resolve nonempty paths with `picture_asset` under the active Data directory and bound decoded dimensions before allocation. Split animated images vertically before stretching the selected frame. Keep the background in one piece and use `WindowAxis` for its nine-slice borders. Hosts that cannot call the C++ helper should split each axis at `min(source / 3, target / 2)` source pixels, keep the corners unscaled, and stretch only the middle segment.

For event choices use `world.choice_origin()` (top center), `choice_size()` and `choice_window()`. Position, size and window flag are captured when command 102 opens (or when the internal shop menu opens); a zero size leaves the font to the host. For text use `message_origin` (top left) and `message_size`. A coordinate of -1 selects the default for that axis. Preserve other negative coordinates, including fully hidden menus. Re-read `pause_offset()` for a visible message as parallel events may update it. See [WOLF system variables](https://silversecond.com/WolfRPGEditor/Help/06systemvalue.html) for Sys1–8 and Sys14.

Text pictures expose ordered `CaptionRow::runs`. For dialogue and choices, call `inline_text` on the expanded display string. A nonnegative `TextRun::icon` selects a resource through `icon_asset`; `TextRun::font` selects the run's font slot because `\font[n]` survives `plain_text` for host layout. Measure the complete row before aligning its glyphs and icons. See the [text control reference](https://silversecond.com/WolfRPGEditor/Help/06specialword.html).

`title.startup.fonts` contains the four Game.dat font names (main font followed by subfonts 1–3). WOLF loads bundled `ttf`/`ttc` files from the game root or `Data/` and matches them by their name table. `resolve_font_faces(roots, names)` returns the matched paths; hosts should load those files as the base typeface and per-run `\font[n]` typeface, falling back to the system typeface or the host default when a slot is empty or unknown. Android reports the loaded state in debug logs and shares one font table between dialogue, choices and text pictures.

Runtime system variables update from the logical clock: `Sys28` is elapsed frames modulo 10,000,000, `Sys29` is playtime seconds, `Sys30` is the millisecond remainder, and `Sys77`–`Sys82` return local year, month, day, hour, minute and second. Values start when the title branch begins, continue from the saved `Sys29`/`Sys30` after loading a save, and saved slots capture the current values. Assigning `Sys29` rebases the ongoing playtime counter.

## Native Save Envelope & Snapshot API

- `wolf::decode_native_save(std::span<const std::uint8_t>)` decodes official WOLF Format 3 (UTF-8, versions 158/159) `.sav` envelopes (20-byte header swap, MT19937 128-byte XOR keystream, LZ4 payload, identity, and snapshot bytes).
- `wolf::encode_native_save(const NativeSaveEnvelope&)` re-encodes a Format 3 envelope with LZ4 compression, MT19937 XOR keystream, and header swap.
- `wolf::decode_native_save_snapshot(std::span<const std::uint8_t>)` and `wolf::encode_native_save_snapshot(const NativeSaveSnapshot&)` parse and serialize structured `WNS1` snapshot payloads (map ID, hero half-tile coordinates/facing, playtime `Sys29`/`Sys30`, hero/followers/party visibility, screen tone, motion flags/opacity/speed, global normal/string variables, and system variables/strings) with FNV-1a checksum and strict bounds validation; unrecognized or truncated snapshots fail safely with `std::runtime_error`.
- `World::export_native_save_snapshot()`, `World::import_native_save_snapshot(...)`, `World::export_native_save(...)`, and `World::import_native_save(...)` provide transactional bidirectional state serialization wrapped in Format 3 `.sav` envelopes.

## Tyranor Next (TYN) Android Module Protocol (Protocol 1)

`Tyranor-Next-WOLF` (`com.tyranor.runtime.wolf/.LaunchActivity`) receives:

- `com.tyranor.runtime.extra.PROTOCOL_VERSION` (int, `1`)
- `com.tyranor.runtime.extra.FOLDER_PATH` (absolute path to game folder containing `Data/` or `Data.wolf`)
- `com.tyranor.runtime.extra.SETTINGS` (optional JSON `{"version":1,"values":{"sound":true,"quest":false}}`)

The module never modifies game files; extracted archive caches live under `context.cacheDir/wolf-runtime/` and persistent saves live under `context.filesDir/wolf-saves/<fnv1a64(canonical_game_path)>/`.

## Physical keyboard input

Specific-key opcode 123 accepts WOLF keyboard codes 100–299, distinct from basic controls. Call world.set_keyboard_key(code, true) on key-down and world.set_keyboard_key(code, false) on key-up. The host maps platform keycodes to WOLF codes and releases keys when focus is lost. world.press(code) can satisfy a foreground wait and world.feed_key(code) can pulse a raw key for parallel polling. When the host supplies only the basic virtual button state, the default logical Confirm/Cancel/Sub buttons correspond to WOLF Z (144), X (145), and C (146) for specific-key queries. Explicit physical keyboard state takes priority while a physical key is down. Other arbitrary keyboard codes still require the raw keyboard API and Android replay does not yet expose them.
