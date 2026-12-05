# Voice pack test checklist

## Setup

- [ ] Use GTA San Andreas 1.0 US Hoodlum and record the LanguageSwitcher build, Mod Loader version, and audio mods active for the run.
- [ ] Pick a repeatable scene or sound for each archive under test. Play it once with `EnableVoicePacks=0` and note the original audio.
- [ ] Put a pack with a recognizable replacement in `voicepacks/ru/<pack>/audio/`. Keep its archive and lookup files together if the author supplies both.
- [ ] In `LanguageSwitcher.ini`, set `[General] EnableLogging=1`, `[General] EnableVoicePacks=1`, and `[VoicePacks] ru=<pack>`. Select Russian in GTA and restart.
- [ ] Check `LanguageSwitcher.log` for the selected pack path, replacement count, and file hook counts for the game and any loaded `std.bank` or `std.tracks` modules. Record what actually plays as well as what the log reports.

## Selection and restart

- [ ] With Russian saved and a valid `ru` mapping, launch GTA and confirm that the test line uses the pack's audio.
- [ ] Switch to English or another language without a mapping. Confirm that the text changes during the session, then restart and confirm that the test line uses the existing game audio.
- [ ] Select Russian again, restart, and verify that its pack returns. Repeat with a second pack for `ru` to verify that the configured folder determines which audio plays.
- [ ] Map a pack to a stock language such as Spanish, select that language in the game, and restart. Confirm that its mapping is applied.
- [ ] Test a missing mapping, a missing pack folder, and a pack with no matching files. The game should start with the existing audio. A missing or empty pack should leave a diagnostic entry when logging is enabled.
- [ ] Set `EnableVoicePacks=0` with a valid mapping still present, restart, and compare the audio with the baseline.

## Archives and partial packs

- [ ] **One SFX archive.** Use a pack that supplies only `SFX/SCRIPT` or one `SPC_*` archive. Confirm that a sound from that archive changes and that a sound from an omitted archive still plays as before.
- [ ] **One stream.** Use a pack that supplies only `streams/CUTSCENE`. Play a replaced cutscene and check one omitted stream separately, such as a radio station.
- [ ] **Matching lookup tables.** Test a complete pack with its supplied `CONFIG` files. Play several early and late lines and cutscenes. Check for missing audio, wrong lines, truncation, or playback errors.
- [ ] **Repeated playback.** Replay the same mission or cutscene, load a save, and verify that the audio is still correct. Check normal effects and dialogue outside the test scene.

## Mod Loader priority

- [ ] With the same pack and no competing audio replacement, confirm its baseline behavior in a session with Mod Loader and in a session without it where the ASI is loaded independently.
- [ ] With Mod Loader enabled, add a recognizable WAV replacement for one sound in a pack archive. Verify that the WAV wins for that sound and that another sound from that archive still comes from the pack.
- [ ] Replace the same entire archive through Mod Loader and verify that the Mod Loader archive wins. Use compatible lookup tables for this case so priority can be tested independently of archive layout.
- [ ] Disable the competing replacement, restart, and verify that the pack's audio returns.

## Record failures

- [ ] Record the saved menu language, INI mapping, archive or sound tested, reproduction steps, expected audio, actual audio, and the relevant log lines. Include a crash log if GTA exits.
