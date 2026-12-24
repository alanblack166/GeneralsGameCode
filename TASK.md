# TASK.md — AliasDefinition: INI-defined aliases for engine enum names

Status: implemented (Zero Hour / GeneralsMD + shared Core). Build verification: see "Verification" below.
TheSuperHackers comment author tag used: `han` (from git config) — adjust before committing if wrong.

## SOW (Statement of Work)

**Goal.** Let modders define *aliases* for existing engine enum names in INI files, e.g.

```
AliasDefinition
    DeathType EXTRA_2 = ZAPPED
    DamageType EXPLOSION = SPLAT
End
```

so that `DeathType = ZAPPED` behaves exactly like `DeathType = EXTRA_2`, including in
`+/-` bit-list fields (`DieModule`'s `DeathTypes = +ZAPPED -NORMAL`).

**Agreed design constraints (from the design discussion preceding this task):**

- Aliasing only — creating brand-new enum members from INI is not possible at runtime;
  the reserved modder slots (`DEATH_EXTRA_2..8`, `KINDOF_NO_ATTACK_WARNING`, …) are the
  extension points aliases make ergonomic.
- The file is `AliasDefinition.ini`, the block is `AliasDefinition`, and it sits in the
  `Data` folder like `GameData.ini` (runtime path `Data\INI\AliasDefinition.ini`).
- Multiple aliases per value via multiple lines; an alias may be defined only once per
  family (first definition wins, duplicates are an error even if the target is identical).
- An alias target must be a *predefined* name — no alias chains.
- An alias may not collide with a predefined name of the same family.
- Lookup is case-insensitive, matching `INI::scanIndexList` (`stricmp`).
- Scope: edit only `Core\` and `GeneralsMD\`; never the `Generals\` tree.

**Families in scope:** `DamageType`, `DeathType`, `KindOf`, plus the "condition state"
families `ModelCondition` (ModelConditionFlags) and `ObjectStatus` (ObjectStatusMaskType).

## What was done

### Mechanism

1. **Registry** — new `AliasDefinition` class (static API, process-static storage).
   A *family* is identified by the pointer of its built-in name list (`ConstCharPtrArray`).
   `registerBuiltinFamilies()` registers the five families above; `findAlias(nameList, token)`
   returns the aliased index or `-1`.
2. **Choke-point hook** — `INI::scanIndexList` (Core/…/INI/INI.cpp) consults the registry
   *only after* the built-in list scan has failed, right before the existing
   `DEBUG_CRASH`/`throw INI_INVALID_DATA`. Valid data pays zero cost; every consumer of
   `scanIndexList` picks aliases up automatically: `INI::parseIndexList`,
   `parseByteSizedIndexList`, `BitFlags::parse` (incl. `+NAME`/`-NAME` forms),
   `parseSingleBitFromINI`, `INI::parseDamageTypeFlags`, `INI::parseDeathTypeFlags`,
   `DamageFX.cpp`, `Armor.cpp`, etc.
3. **Block parser** — `INI::parseAliasDefinition` (new file `INIAliasDefinition.cpp`),
   registered in `theTypeTable[]` as `{ "AliasDefinition", … }` (block token is
   case-sensitive, like every other block token). Entries are
   `<Family> <PredefinedName> = <AliasName>`; `=` is decorative because it is part of the
   INI delimiter set (`INI::getSeps() == " \n\r\t="`). Malformed entries (bad token count,
   unknown family, non-predefined target, colliding or duplicate alias) are logged via
   `DEBUG_CRASH` and *skipped* — consistent with how `initFromINIMulti` treats unknown
   fields — while a missing `End` token is a hard error like in every other block.
   Target resolution uses a raw (non-aliased) name-list scan, which is what makes
   alias chains and predefined-name collisions detectable.
4. **Startup load** — `GameEngine::init` (GeneralsMD) calls
   `AliasDefinition::registerBuiltinFamilies()` and then
   `ini.loadFileDirectory("Data\\INI\\AliasDefinition", INI_LOAD_OVERWRITE, &xferCRC,
   INI::LoadFlags_SearchSubDirs)` — placed after the file-system subsystems and *before*
   `GameData.ini` is parsed, so aliases also work inside `GameData.ini` itself.
   `LoadFlags_ExpectFileFound` is deliberately *not* set: the file set is optional
   (missing file = empty registry = no behavior change). Drop-in files may live in
   `Data\INI\AliasDefinition\` (+ subdirectories); they load after the main file, sorted.
5. **Linkage fix (required)** — `TheDeathNames[]` used to be defined *per translation
   unit* via `#define DEFINE_DEATH_NAMES` (Damage.h), giving each .cpp a private copy.
   Pointer-identity family matching requires one shared array, so the array is now
   declared `extern` in Damage.h and defined once in Damage.cpp (with the existing
   `static_assert` moved there). The `DEFINE_DEATH_NAMES` macro is now inert but kept for
   source compatibility — no consumer files needed edits. `DamageTypeFlags::s_bitNameList`,
   `KindOfMaskType::s_bitNameList`, `ModelConditionFlags::s_bitNameList` and
   `ObjectStatusMaskType::s_bitNameList` already had single definitions, so they match by
   pointer as-is.

### Files

New:

| File | Purpose |
|---|---|
| `Core\GameEngine\Include\Common\AliasDefinition.h` | Registry class declaration |
| `Core\GameEngine\Source\Common\AliasDefinition.cpp` | Registry implementation + builtin family registration |
| `Core\GameEngine\Source\Common\INI\INIAliasDefinition.cpp` | `AliasDefinition` INI block parser |
| `Data\INI\AliasDefinition.ini` | Default data file (see deployment note below) |
| `TASK.md` | This document |

Modified:

| File | Change |
|---|---|
| `Core\GameEngine\Include\Common\INI.h` | Declare `INI::parseAliasDefinition` |
| `Core\GameEngine\Source\Common\INI\INI.cpp` | Include; `theTypeTable` entry; alias fallback in `scanIndexList` |
| `Core\GameEngine\Include\GameLogic\Damage.h` | `TheDeathNames` → `extern` (single shared array) |
| `Core\GameEngine\Source\GameLogic\System\Damage.cpp` | Single `TheDeathNames` definition + static_assert |
| `GeneralsMD\Code\GameEngine\Source\GameClient\ObjectDebugDisplay.cpp` | Two `INDEX_NAME(TheDeathNames, …)` call sites → `getIndexName(…, DEATH_NUM_TYPES, …)` (see review point 1) |
| `GeneralsMD\Code\GameEngine\Source\Common\GameEngine.cpp` | Register families + load `AliasDefinition.ini` at startup |
| `Core\GameEngine\CMakeLists.txt` | Added header + 2 sources to `GAMEENGINE_SRC` |

### What aliases do *not* affect (by design)

- **Save/load (Xfer)** — `BitFlags::xfer` writes canonical names (`getBitNameIfSet`) and
  reads them back through `getSingleBitFromName`, which does not consult the registry.
  Saves therefore always use built-in names; aliases are purely an INI-authoring feature.
- **Script engine / runtime name lookups** — nothing outside INI parsing resolves these
  enum names from strings for gameplay, so nothing else needed a hook.
- **Vanilla Generals target** — Core code (hook + registry) is shared and compiles there
  too, but the load call lives only in the MD `GameEngine::init`, so the registry stays
  empty in vanilla and behavior is unchanged. (Per scope rules, the `Generals\` tree was
  not touched; if the feature is ever wanted there, add the same two lines to its
  `GameEngine::init` — the family registrations already compile for it.)

## Intent for future code review

Please focus on, in order of risk:

1. **`TheDeathNames` linkage change** (Damage.h/Damage.cpp) — the riskiest edit.
   Verify that no translation unit still defines its own copy (the `#define
   DEFINE_DEATH_NAMES` lines in Weapon.cpp, ParticleUplinkCannonUpdate.cpp,
   SpectreGunship*Update.cpp, ObjectDebugDisplay.cpp, INI.cpp are now inert and were left
   in place deliberately), that nothing relied on the array being mutable or per-TU, and
   that the `ARRAY_SIZE(TheDeathNames) == DEATH_NUM_TYPES + 1` assert survived the move.
   This also *fixes a latent inconsistency*: previously `Weapon.cpp`'s `DeathType` field
   and `DieModule`'s `DeathTypes` field resolved against different array instances.
   **Known gotcha:** the extern array has incomplete size at use sites, so
   `ARRAY_SIZE(TheDeathNames)` (template size deduction) no longer compiles outside
   Damage.cpp — that is why ObjectDebugDisplay.cpp's two `INDEX_NAME(TheDeathNames, …)`
   calls now pass `DEATH_NUM_TYPES` explicitly via `getIndexName`. If a future call site
   needs `ARRAY_SIZE(TheDeathNames)`, either pass the count explicitly or give the extern
   declaration an explicit size (and then re-check what validates the initializer count).
2. **The `scanIndexList` hook** — confirm the fallback runs only on a miss and cannot
   change results for built-in names (it is unreachable when the built-in scan hits), and
   that the unknown-name error path is unchanged.
3. **Family registration coverage & extension** — five families registered in
   `registerBuiltinFamilies()`. Other `scanIndexList`-backed families exist and are
   one-line additions if ever wanted: `WeaponSetFlags`, `ArmorSetFlags`,
   `UpgradeMaskType`, `SpecialPowerMaskType`, `DisabledMaskType` (all BitFlags), plus
   non-BitFlags lists `TheVeterancyNames`, `TheBodyDamageTypeNames`,
   `GameClientRandomVariable::DistributionTypeNames`. They were intentionally left out of
   v1 to keep the surface small.
4. **Layering** — `AliasDefinition.cpp` (Core) includes game-tree headers
   (`Common/KindOf.h`, `Common/ModelState.h`). This follows the established pattern
   (Core's `INIGameData.cpp` includes the game's `GlobalData.h`; Core's `ThingTemplate.cpp`
   uses `KindOfMaskType`): game includes shadow Core includes, each game tree provides its
   own name lists, and both game targets compile Core's sources. Both `s_bitNameList`
   specializations exist in *both* trees (verified), so vanilla keeps linking.
5. **Load timing & ordering** — families must be registered before the INI file is parsed
   (done, adjacent lines); the load must stay before `GameData.ini` (it is). `WorldBuilder`
   (z_worldbuilder) has its own init sequence and is *not* wired up yet — aliases do not
   work in the map editor; that is a deliberate follow-up, not an oversight.
6. **Strictness policy** — invalid entries are skipped + `DEBUG_CRASH`-logged (invisible in
   release builds, exactly like `initFromINIMulti`'s "Unknown field" handling); a missing
   `End` throws `INI_MISSING_END_TOKEN`. If modder ergonomics demand louder feedback
   (release log / dialog), that is a conscious extension point.
7. **Network/CRC** — the alias files are part of `lightCRC` (`m_iniCRC`), so clients with
   different alias files are detected in the lobby and in the replay version check. This is
   required because the INI CRC hashes raw line text, not parsed values. Without alias files
   the CRC is unchanged. `AliasDefinition` blocks in `map.ini`/`solo.ini` are skipped (and
   `DEBUG_CRASH`-logged): the registry is process-static, so map aliases would leak into later
   matches and could differ between clients.
8. **Data deployment** — the repo does not track a `Data\` folder (runtime data comes from
   the game install; CI downloads it). `Data\INI\AliasDefinition.ini` was added at the repo
   root mirroring the runtime layout; it must be synced next to `GameData.ini` in the game's
   data folder to actually take effect. Until then the feature is a silent no-op.
9. **VC6/retail-compat preset** — the code is C++98-style (no auto/range-for, explicit
   iterators, `stricmp`), and `static_assert`/`nullptr` are already used in the files it
   touches, but only the win32 (VS2022) preset was built here; the `vc6` preset should get
   a CI pass.

## Verification

- Build: `cmake --build build/win32 --config Release --target z_gameengine z_generals`
  (VS2022 14.44 / Ninja Multi-Config, x86). **Result (23/12/2026): success** —
  `z_gameengine.lib`, `z_gameenginedevice.lib` and `GeneralsMD\Release\generalszh.exe`
  all built and linked with no errors; the new `AliasDefinition.cpp.obj` /
  `INIAliasDefinition.cpp.obj` are in the library and the exe link proves all new symbols
  resolve. No new warnings from the added files. Only the win32 preset was built here;
  vc6/Generals-preset passes are left to CI (see review points 4 and 9).
- Not yet done (needs a game install / manual run): the end-to-end alias test below.
- Suggested manual test: drop an `AliasDefinition.ini` containing
  `DeathType EXTRA_2 = ZAPPED` next to `GameData.ini`, set some weapon's
  `DeathType = ZAPPED`, kill a unit with it, and confirm the `DieModule` mux entry keyed on
  `EXTRA_2` fires. Debug-build log should be silent; a typo'd family or duplicate alias
  should produce a `DEBUG_CRASH` line and the game should still load.