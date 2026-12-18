# Runeword Tooltip

Hold **Ctrl** while hovering a nonmagical base with **all sockets empty** to
see eligible runewords and the required runes in insertion order. Each recipe
uses one line, with **five runewords per page** by default. Keep Ctrl held and
scroll down for the next page or up for the previous page.

Inferior, normal, superior and ethereal bases are supported. Partially filled,
completed, unsocketed and magical-quality items show no list.

Version **1.0.1** · Author **MadMike** · Windows x64 · MIT License

## Standalone mode and optional Grail On integration

**Grail On is optional.** Standalone mode reads matching loose game tables and
shows normal **gold** runeword names with white rune requirements.

**Green/red collection status requires a bridge-enabled Grail On build**
from the [MadMike616/D2R-Tools fork](https://github.com/MadMike616/D2R-Tools),
or a future upstream build implementing the same service. An ordinary Grail On
installation does not supply this extra interface just by being installed.

Install [Grail On fork 1.0.0](https://github.com/MadMike616/D2R-Tools/releases/tag/grail-on-v1.0.0)
for the live service. Its original creator and plugin author is **Wild Healer**;
**MadMike** maintains the fork with the creator's permission. The two DLLs
remain separate. Standalone TXT mode remains available without Grail On.

| Available data | Tooltip behavior |
|---|---|
| Compatible Grail On service | Live recipe catalog; green names for physically stored completed runewords, red for missing ones. |
| Grail On absent, older, incompatible or temporarily unable to answer | Matching TXT recipes; gold names because storage status is unknown. |
| Grail On returns a successful empty recipe list | No additions; the result remains authoritative. |
| No working Grail service and missing or malformed TXT files | No additions; the loader log explains the file or data error. |

Only actual stored completed runewords count as collected. Empty bases in Grail
tiles, completion checkboxes, historical finds, withdrawn records and Lost items
do not. The provider uses the current player's Hardcore/Softcore storage and
the matching runeword category.

The two plugins are separate DLLs. Runeword Tooltip includes no Grail On
implementation, artwork or storage files.

## Requirements and installation

Requires a Windows x64 D2RLoader build supporting **Plugin ABI 5** and the SDK
0.5.0 tooltip, item-details and inventory services. Development validation used
D2RLoader 1.4.1. Communication and localization services are optional; required
services and fields are checked when the plugin loads.

Download the ZIP from [Releases](https://github.com/MadMike616/d2rl-runeword-tooltip/releases).
Copy `d2rl-runeword-tooltip.dll` to the active mod's `d2rloader/plugins/` folder,
or `<game>/d2rloader/plugins/` for a global installation, then restart through
D2RLoader. Install one copy for the active scope. Remove the DLL to uninstall.

Standalone mode requires these **five matching TXT tables**:

- `runes.txt`
- `itemtypes.txt`
- `weapons.txt`
- `armor.txt`
- `misc.txt`

By default the plugin reads the active mod's loose `data/global/excel` folder.
For vanilla data without loose tables, a packed mod or a BIN-only installation,
extract the matching tables with **Ladiks Casc Viewer** and set `txt_directory`
to their folder. `runes.txt` alone is insufficient to identify valid bases.
Tables must match the game or mod being played. The plugin does not extract
archives or ship a fixed vanilla recipe list.

It matches enabled recipes, exact socket counts, inherited item types and
excluded subtypes. Game localization supplies names when available; TXT labels
are the fallback. Mods using magical-item runewords or crafting restrictions
implemented outside these tables require separate compatibility work.

## Settings

The loader creates `d2rloader/config/runeword-tooltip.toml` from embedded defaults
on first launch. A default TOML is not required in the installation ZIP.

```toml
[settings]
enabled = true
modifier = "Ctrl" # Ctrl, Shift or Alt
page_size = 5 # 1 through 16
# Blank uses the active mod's loose data/global/excel directory.
txt_directory = ''

[iht]
exclude = false
```

Use a single-quoted literal for Windows paths. After editing, run
`runeword-tooltip` in the loader console to reload settings and cached TXT
files, or restart. A failed settings reload retains the preceding settings.
The plugin never rewrites TOML and preserves unrelated sections. `[iht] exclude`
is settings-menu metadata, independent of `enabled`. If using I Hate TOMLs,
keep its corresponding saved configuration synchronized.

## Input and data behavior

Wheel input is consumed only while the modifier is held over a fresh tooltip
with multiple pages. Other wheel input, clicks and Page Up/Down keep their
normal behavior. High-resolution wheel deltas accumulate to one notch; item
changes, modifier release and invalid gameplay state clear partial movement.

The plugin reads TXT files and requests recipe/status snapshots. It does not
create or socket items, change crafting rules, edit game tables, or read/write
character saves or Grail storage. Missing or malformed data fails closed;
unknown collection status always uses gold names.

One process-local UI-thread `WH_MOUSE` hook receives wheel input before window
procedures, forwards other input and is removed on unload. See
[HOOK_INVENTORY.md](HOOK_INVENTORY.md) for guards and lifecycle details.

## Building and verification

Use **SDK 0.5.0 / ABI 5**, pinned revision
`8d6bf3633554800f0f870d9ae84fc1935ce223a3`, MSVC x64 and C++20.
Run `tools/build.ps1` with `-BuildDirectory`, `-SdkDirectory` and `-VsDevCmd`.
Keep output outside the source root. Optional `-TestTxtDirectory` validates
that a supplied set of matching loose tables can be loaded.

The script builds Release with `/O2 /DNDEBUG /MT`, verifies Windows file/product
versions and author metadata, and runs runtime checks. CMake support is also
provided for the exact installed SDK package.

Automated checks cover eligibility, native colors, five-entry pagination,
wheel direction and partial deltas, actual hook installation/removal on a
test-owned window, provider acquisition and fallback, localization, table
validation, type inheritance, exclusions and rune order.

For in-game verification, launch through D2RLoader yourself:

1. Without a bridge-enabled Grail On build, hover an empty socketed nonmagical
   base while holding Ctrl. Check gold names and white ordered runes.
2. Hover a base with more than five matches and browse with the wheel. Release
   Ctrl and check ordinary wheel behavior.
3. With a compatible Grail provider, check green/red status before and after
   storing or withdrawing a completed runeword.
4. Check partially filled and magical items, leaving/rejoining a game, focus
   changes and ordinary exit. Different mods and UI scales need their own checks.

## Integration contract and license

The original MIT-licensed contract in `include/grail_runeword_service.h`
requests `grail-on/runeword-candidates-v1`. It exchanges copied recipe data,
not live game pointers or item handles. Providers snapshot under their lock
and release it before visiting records. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

If you redistribute this plugin or a modified version, credit to **MadMike** in your README or release description is appreciated. This credit is optional under the MIT License and is not an additional license condition. MIT's copyright and license notice requirements still apply.

## Changelog

See [CHANGELOG.md](CHANGELOG.md) for release history.
