# wolf-core Host Integration API

`wolf-core` is a standalone C++20 WOLF RPG compatible runtime library. Hosts (such as the Desktop SDL player `wolf-preview` and the Android TYN module `wolf-runtime-android`) link against the static library `wolf_core` and provide platform image decoding, surface presentation, audio playback, input mapping, and an isolated private save directory.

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
   - Custom interactive titles (opcode `123`/`101`/`130` without `102`, e.g. WOLF 3.50+ language-select or custom key-input titles) return `title.choices.empty()` with a non-null `title.continuation`. Copy `*title.continuation` directly into the active opening `World` and drive it with `advance_title(elapsed, key)`.
4. **Main Loop (60 Hz Logical Clock)**:
   - While in title/opening (`!world.on_map()`): call `world.advance_title(elapsed_frames, key)`.
   - Once `world.on_map()` is true: construct `MapScene` / host scene wrapper, call `world.attach_clock(now_ms)`, and tick via `world.update(now_ms)`.
   - Route directional keys (`2/4/6/8`), confirm (`10`), cancel (`11`), and sub (`12`) through `world.press(key)` when `world.awaiting_key()`, `world.interact()` / `world.cancel_choice()` for messages/choices, `world.step(facing)` when `world.can_walk()`, and `world.feed_key(key)` for parallel `123` polling.
   - Check `world.quit_requested` to exit cleanly and `world.title_requested` to call `std::move(world).restart_title()` while preserving save slots and counters.
5. **Diagnostics**:
   - Unsupported opcodes or parameters pause only the failing event/task and populate `world.unsupported`, `world.issue()`, and `world.parallel_issues`. Hosts must surface diagnostics without silently skipping unknown commands.

## Native Save Envelope API

- `wolf::decode_native_save(std::span<const std::uint8_t>)` decodes official WOLF Format 3 (UTF-8, versions 158/159) `.sav` envelopes (20-byte header swap, MT19937 128-byte XOR keystream, LZ4 payload, identity, and snapshot bytes).
- `wolf::encode_native_save(const NativeSaveEnvelope&)` re-encodes a Format 3 envelope with LZ4 compression, MT19937 XOR keystream, and header swap.

## Tyranor Next (TYN) Android Module Protocol (Protocol 1)

`wolf-runtime-android` (`com.tyranor.runtime.wolf/.LaunchActivity`) receives:

- `com.tyranor.runtime.extra.PROTOCOL_VERSION` (int, `1`)
- `com.tyranor.runtime.extra.FOLDER_PATH` (absolute path to game folder containing `Data/` or `Data.wolf`)
- `com.tyranor.runtime.extra.SETTINGS` (optional JSON `{"version":1,"values":{"sound":true,"quest":false}}`)

The module never modifies game files; extracted archive caches live under `context.cacheDir/wolf-runtime/` and persistent saves live under `context.filesDir/wolf-saves/<fnv1a64(canonical_game_path)>/`.
