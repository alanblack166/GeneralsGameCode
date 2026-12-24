# FORTIFICATION_SOW — Dozer fortify task & hidden fortification stat

Status: **implemented, both games build, core behaviour tested headless in the engine** (§10); on-screen
visuals and full save/load are not tested yet. The player issues it with **CTRL+click** on a building
with only dozers/workers selected (§9); a dedicated
command button is still outstanding (§8).
Scope: `GeneralsMD\` and `Core\` trees. The vanilla `Generals\` tree is untouched.

---

## 1. Requirement

`DOZER_TASK_FORTIFY` exists in the codebase as fully-plumbed but never-triggered upstream cut
content: the enum value, the `DOZER_PRIMARY_FORTIFY` state, the `isFortifyMostImportant`
transition, an empty `case DOZER_TASK_FORTIFY:` in the dozer action, empty cleanup/resume
branches, and a `"FORTIFY"` debug task name — but **no producer**: nothing ever issues the task.

This change completes the feature as a hidden **fortification stat** instead of the originally
implied "repair to full" behaviour:

1. A dozer/worker can be ordered to **fortify a structure** (new AI command `AICMD_FORTIFY`).
2. While working, the dozer accumulates a hidden `m_fortificationPercent` (0–100) on the target,
   stored on `Object` exactly like `m_constructionPercent`.
3. Threshold bonuses on the fortified building (thresholds are **tunable via GameData.ini**,
   see §4.13; defaults shown):
   - **≥ 25 %** (`FortifyHealthBonusThreshold`) → bonus max health (×1.25, applied once when
     the threshold is crossed)
   - **≥ 50 %** (`FortifyDamageReductionThreshold`) → incoming resistible damage is reduced (×0.75)
   - **≥ 75 %** (`FortifyGarrisonImmuneThreshold`) → the building's garrison cannot be cleared by
     garrison-clearing effects
4. UI: a **yellow bar directly underneath the health bar**, with tick marks at the three
   thresholds. Visibility rules mirror the health bar exactly, **except** the fortification bar
   disappears the moment the object is effectively dead (the health bar itself lingers a little
   longer — this asymmetry is deliberate).

The three thresholds live in `GlobalData` (parsed from `GameData.ini` next to
`UnitDamagedThreshold`/`UnitReallyDamagedThreshold`, on the same 0–100 scale as the stat). Only
the stat's completion value (`FORTIFICATION_COMPLETE = 100`) and the two bonus magnitudes
(`FORTIFICATION_HEALTH_BONUS_MULTIPLIER`, `FORTIFICATION_DAMAGE_REDUCTION_MULTIPLIER`) remain
compile-time constants in `Object.h`. Rationale in §4.13.

---

## 2. Implementation overview

```
AICMD_FORTIFY (AI.h)
   └─ aiFortify() helper (AI.h)
        └─ DozerAIUpdate::aiDoCommand / WorkerAIUpdate::aiDoCommand
             └─ privateFortify()  →  ActionManager::canFortifyObject() validation
                  └─ newTask( DOZER_TASK_FORTIFY, target )
                       └─ DozerPrimaryStateMachine enters DOZER_PRIMARY_FORTIFY
                            (pre-existing: isFortifyMostImportant, idleConditions order)
                            └─ DozerActionStateMachine: PICK → MOVE → DO_ACTION (generic, task-agnostic)
                                 └─ DozerActionDoActionState::update(), case DOZER_TASK_FORTIFY:
                                      accumulates m_fortificationPercent per frame;
                                      applies the 25 % max-health bonus on crossing;
                                      completes at 100 %
Threshold effects (read-time, stateless):
   ActiveBody::attemptDamage      → ≥ 50 % scales resistible damage by ×0.75
   GarrisonContain::isImmuneToClearBuildingAttacks → ≥ 75 % resists garrison clearing
   BunkerBusterBehavior::bustTheBunker → ≥ 75 % skips the garrison-clearing branch
UI:
   Drawable::drawFortifyBar() under Drawable::drawHealthBar(), called after the
   isEffectivelyDead bail in Drawable::drawIconUI()
```

The action machine (pick position → move → do action) is task-generic and needed **no changes**;
FORTIFY tasks simply do not precompute dock points (they skip the BUILD/REPAIR special case in
`newTask`), so `DozerActionPickActionPosState` falls back to `findPositionAround` — verified by
code reading, the MOVE state's task-specific checks are all gated on BUILD/REPAIR.

---

## 3. Changes per file

### Storage
| File | Change |
|---|---|
| `Include/GameLogic/Object.h` | `FortificationThresholds` enum — now only `FORTIFICATION_COMPLETE` (the three tunable thresholds moved to `GlobalData`/GameData.ini, §4.13) + two multiplier defines; `set/getFortificationPercent()` accessors next to the construction ones; `m_fortificationPercent` field next to `m_constructionPercent` |
| `Include/Common/GlobalData.h` + `Source/Common/GlobalData.cpp` | Three `Real` fields (`m_fortifyHealthBonusThreshold`, `m_fortifyDamageReductionThreshold`, `m_fortifyGarrisonImmuneThreshold`) placed next to `m_unitDamagedThresh`/`m_unitReallyDamagedThresh`; INI parse entries `FortifyHealthBonusThreshold` / `FortifyDamageReductionThreshold` / `FortifyGarrisonImmuneThreshold` (`INI::parseReal`, same table and style as `UnitDamagedThreshold`); constructor defaults 25 / 50 / 75 |
| `Source/GameLogic/Object/Object.cpp` | Constructor init to `0.0f`; `Object::xfer` version **9 → 10** (non-retail path) with the new field gated on `version >= 10`, placed right after the construction-percent xfer; version-info comment updated |

### Command path
| File | Change |
|---|---|
| `Include/GameLogic/AI.h` | `AICMD_FORTIFY` **appended at the end** of `AICommandType` (the enum is stored in save files — do not renumber); `aiFortify()` sender helper after `aiRepair` |
| `Include/GameLogic/Module/AIUpdate.h` | `virtual void privateFortify()` declaration next to `privateRepair` |
| `Source/GameLogic/Object/Update/AIUpdate.cpp` | Empty base `AIUpdateInterface::privateFortify` (mirrors the empty base `privateRepair`); `case AICMD_FORTIFY:` in the base command switch |
| `Include/Common/ActionManager.h` + `Source/Common/RTS/ActionManager.cpp` | New public `ActionManager::canFortifyObject()` mirroring `canRepairObject` (see §4 for the rule set) |

### Dozer / Worker tasks
| File | Change |
|---|---|
| `Include/GameLogic/Module/DozerAIUpdate.h` | `DozerAIInterface::getFortifyPercentPerSecond()` (pure virtual — only two implementers exist, verified); `m_fortifyPercentPerSecond` module-data field; `DozerAIUpdate::getFortifyPercentPerSecond`/`privateFortify` overrides |
| `Source/.../DozerAIUpdate.cpp` | Filled the `/// @todo write me` stub in `DozerActionDoActionState::update()` (accumulate + 25 % crossing bonus + complete at 100); `privateFortify()`; `case AICMD_FORTIFY:` in `aiDoCommand`; FORTIFY cleanup in `internalTaskCompleteOrCancelled` (clears `MODELCONDITION_ACTIVELY_CONSTRUCTING`, mirroring REPAIR); module-data default + `FortifyPercentPerSecond` INI parse; `getFortifyPercentPerSecond` |
| `Include/GameLogic/Module/WorkerAIUpdate.h` | Same module-data field/parse/constructor default + overrides as the dozer (the header's "edit in both" note is honoured) |
| `Source/.../WorkerAIUpdate.cpp` | Mirror of the dozer changes: `privateFortify`, `case AICMD_FORTIFY:`, FORTIFY cleanup, `getFortifyPercentPerSecond` |

Pre-existing machinery reused **without modification**: `DOZER_PRIMARY_FORTIFY` state and
`isFortifyMostImportant` (priority build → repair → fortify already encoded), the FORTIFY branch
of `resumePreviousTask` in both files, the task array xfer (a dozer saved mid-fortify reloads
correctly), and the `"FORTIFY"` entry in `ObjectDebugDisplay.cpp`'s task-name table.

### Threshold effects
| File | Change |
|---|---|
| `Source/GameLogic/Object/Body/ActiveBody.cpp` | In `attemptDamage`'s existing `allowModifier` block (where the damage scalar is applied): fortification at/above `TheGlobalData->m_fortifyDamageReductionThreshold` multiplies `amount` by `FORTIFICATION_DAMAGE_REDUCTION_MULTIPLIER` |
| `Include/GameLogic/Module/GarrisonContain.h` | `isImmuneToClearBuildingAttacks` turned into an out-of-line declaration (Object is only forward-declared in the header chain) |
| `Source/GameLogic/Object/Contain/GarrisonContain.cpp` | Implementation: INI flag **OR** fortification ≥ `TheGlobalData->m_fortifyGarrisonImmuneThreshold`. This single predicate is consulted by every garrison-clearing path: `DAMAGE_KILL_GARRISONED` (ActiveBody, two sites), the `GarrisonHitKill` effects (DumbProjectileBehavior, MissileAIUpdate) and Weapon.cpp |
| `Source/GameLogic/Object/Behavior/BunkerBusterBehavior.cpp` | `bustTheBunker`: fortification-only guard (`< TheGlobalData->m_fortifyGarrisonImmuneThreshold`) skips the occupant-clearing branch (the detonation FX/seismic/shockwave still play). Deliberately does **not** consult `isImmuneToClearBuildingAttacks` here, to avoid changing vanilla behaviour of the existing INI flag. Needs `#include "Common/GlobalData.h"` (added) |

### UI
| File | Change |
|---|---|
| `Include/GameClient/Drawable.h` | `drawFortifyBar()` declaration next to `drawHealthBar` |
| `Source/GameClient/Drawable.cpp` | `drawFortifyBar()` implementation after `drawHealthBar`; call inserted in `drawIconUI()` **after** the `isEffectivelyDead` bail, before `drawHealing` |

---

## 4. Design decisions

1. **`AICMD_FORTIFY` appended at the end of the enum**, not inserted next to `AICMD_REPAIR`.
   The enum carries the comment "Stored in save file, do not reorder/renumber" — appending is the
   only safe position.
2. **Save format**: `Object::xfer` bumped 9 → 10 with the field gated on `version >= 10`.
   Old saves load with fortification 0. The retail-compatible Generals path stays at version 7,
   so retail-compatible saves never carry the field (same gating pattern as the previous-task
   xfer in `DozerAIUpdate`). **Zero Hour also stays at version 9 when `RETAIL_COMPATIBLE_XFER_SAVE` is on (the default)**, so
   retail can still read the saves. **Consequence:** in such builds fortification is lost on save/load.
   The body is saved without the ×1.25 bonus max health, so that fortifying again after loading
   does not stack it. Only builds with `RETAIL_COMPATIBLE_XFER_SAVE=0` persist the stat.
3. **Not added to `Object::crc`** — follows the `m_constructionPercent` precedent (that field is
   also absent from crc). A fortification desync in multiplayer would surface indirectly through
   the crc'd health / damage-scalar values. Flagged here in case reviewers want stricter crc
   coverage (see §8).
4. **Max-health bonus: apply-once-on-crossing, `PRESERVE_RATIO`, never reversed.**
   `setMaxHealth(getMaxHealth() * 1.25, PRESERVE_RATIO)` fires exactly once when accumulation
   crosses 25 %; the boosted `m_maxHealth` is serialized in the body, so saves stay consistent and
   the bonus is never re-applied on load. `PRESERVE_RATIO` keeps the current-health percentage
   intact (fortifying does not dilute health, and it does not free-heal either). The bonus is
   **never removed**: fortification is a property of the object, and only a brand-new object (a
   rebuild) starts over at 0. Reversal was rejected because max health can change in between via
   upgrades, making a correct reversal impossible without extra bookkeeping.
5. **Damage reduction is read-time** (a predicate in `attemptDamage`), not a stored scalar — no
   apply/reverse bookkeeping, automatically consistent across save/load, and it inherits the
   engine's existing exclusions for free: it lives inside the same `allowModifier` block as the
   damage scalar, so `DAMAGE_UNRESISTABLE` and subdual damage bypass it, and it stacks
   multiplicatively with armor and the damage scalar.
6. **Garrison immunity is one predicate** (`GarrisonContain::isImmuneToClearBuildingAttacks`)
   consulted by all five clearing call sites, so a single threshold governs the whole mechanic.
   Bunker Buster gets a separate fortification-only guard because routing it through the same
   predicate would silently change vanilla behaviour for buildings that already set the INI flag.
7. **No exclusivity rule** (unlike repair's sole-healing-benefactor). Several dozers may fortify
   the same building; accumulation simply races to the 100 % cap. The beneficiary mechanism
   exists for healing's sake and has no fortification analogue; adding one was judged not worth
   the extra saved state.
8. **Ownership rule mirrors repair**: allies *and* neutrals (`canFortifyObject` rejects only
   `ENEMIES`), which is what makes civilian buildings fortifiable — the original EA concept.
9. **No auto-fortify**: the bored-dozer path (`findObjectToRepair`) is untouched; fortification
   is command-driven only.
10. **Module-data default `FortifyPercentPerSecond = 10 %/s`** (full fortification in 10 s), so
    the feature functions even where no INI sets the key yet (this repo has no data tree). The INI
    key `FortifyPercentPerSecond` (parsed with `parsePercentToReal`, same convention as
    `RepairHealthPercentPerSecond`) is available for tuning in both dozer and worker module data.
11. **No completion message**: repair announces `"DOZER:RepairComplete"`; fortify deliberately
    does not, because there is no game-text key for it and an unknown key would render as missing
    text. See §8.
12. **UI consistency rule**: `drawFortifyBar` reuses the health bar's exact gating
    (`m_showObjectHealth` + selected/moused-over, `KINDOF_FORCEATTACKABLE` exclusion, no ownership
    check — the health bar has none either) and the same anchor region, so the two bars always
    appear and disappear together. The single deliberate difference is the death rule (user
    requirement): the call sits after the `isEffectivelyDead` bail, so the yellow bar is gone the
    instant the object is effectively dead, while the health bar (drawn before the bail) lingers.
    The bar also inherits the `KINDOF_IGNORED_IN_GUI` exclusion from that same bail.
13. **Thresholds exposed through GameData.ini** (follow-up request): the three thresholds moved
    from `Object.h` enum constants to `GlobalData` fields
    (`m_fortifyHealthBonusThreshold` / `m_fortifyDamageReductionThreshold` /
    `m_fortifyGarrisonImmuneThreshold`), parsed with `INI::parseReal` from the same
    `s_GlobalDataFieldParseTable` as `UnitDamagedThreshold`/`UnitReallyDamagedThreshold`, with
    constructor defaults 25/50/75 — so a missing INI key keeps the original behaviour. All hook
    sites (dozer crossing test, ActiveBody, GarrisonContain, BunkerBuster, the UI tick marks) read
    `TheGlobalData->` at use time. **Scale choice:** the values are on the same 0–100 scale as
    `m_fortificationPercent` itself (INI author writes `FortifyHealthBonusThreshold = 25`), rather
    than the 0–1 ratio scale `UnitDamagedThreshold` happens to use — the comparison sites compare
    directly against the stat, with no conversion anywhere. The two bonus *magnitudes* (×1.25,
    ×0.75) stay compile-time defines in `Object.h`; only thresholds were requested, and exposing
    magnitudes was judged unnecessary for now (§8).

---

## 5. Edge cases & interactions

- **Save/load mid-fortify**: the dozer's task array (including the FORTIFY slot) and the goal
  machine are xfer'd by pre-existing code; the building's percent and boosted
  max health are xfer'd only at Object version 10 (non-retail-compatible saves). Retail-compatible saves
  load with fortification 0 and no bonus max health (§4.2).
- **Old saves / retail-compatible saves**: fortification loads as 0; no bonuses.
- **Capture**: fortification (and any applied bonuses) persist on the captured object — policy
  decision, documented rather than reset, because resetting would require reversing the
  max-health bonus (decision §4.4).
- **Rebuild**: a rebuilt building is a new object → starts at 0.
- **Dozer disabled mid-fortify** (EMP/hack/subdue/underpowered): `onDisabledEdge` remembers the
  task; `resumePreviousTask`'s pre-existing FORTIFY branch resumes it on re-enable.
- **Target destroyed mid-fortify**: `goalObject == nullptr` → action state fails → task cancelled
  via pre-existing machinery.
- **Target at 100 % already**: `canFortifyObject` refuses the order (no pointless task).
- **Shrouded target**: refused (`isObjectShroudedForAction` inside `canFortifyObject`).
- **Refused targets**: enemies, dead objects, bridges/bridge towers (indestructible), objects
  under construction, objects being sold, rebuild holes, non-structures, contained dozers.
- **Subdual/unresistable damage** bypasses the fortification damage reduction by design.
- **Garrison immunity scope**: `DAMAGE_KILL_GARRISONED`, both `GarrisonHitKill` projectile
  effects, and the Weapon.cpp clearing path are all gated by the predicate; Bunker Buster still
  detonates on a fortified building but does not clear its garrison.
- **Multiple fortifiers**: allowed; first to 100 % completes, others idle (task-complete path).
- **UI on dead/ignored objects**: no bar (call site is after the bail).
- **Zoom**: the bar reuses the zoom-scaled health-bar region; no extra projection math.
- **Threshold tuning**: thresholds are read from `GameData.ini` once at load (GlobalData is not
  xfer'd per save); changing them mid-game is not supported. The max-health crossing bonus uses
  whatever threshold is configured at the moment of crossing; lowering a threshold below an
  already-applied bonus does not stack or re-apply it (the crossing test is strict).

---

## 6. Verification performed

- Every modified translation unit was recompiled with the **exact commands from
  `build/win32/compile_commands.json`** (MSVC 14.44.35207 Hostx64/x86, C++20, project defines):
  across the three increments — `Object.cpp`, `AIUpdate.cpp`, `DozerAIUpdate.cpp`,
  `WorkerAIUpdate.cpp`, `ActionManager.cpp`, `ActiveBody.cpp`, `GarrisonContain.cpp`,
  `BunkerBusterBehavior.cpp`, `Drawable.cpp`, `GlobalData.cpp`, `MessageStream.cpp`, `Mouse.cpp`,
  `CommandXlat.cpp`, `HintSpy.cpp`, `GameLogicDispatch.cpp`, `AIGroup.cpp`, `InGameUI.cpp` —
  **all pass**.
- **PCH caveat discovered while verifying the GameData.ini change**: `Common/GlobalData.h` sits
  inside the PCH's forced-include chain (`/FIPrecompiled/BasePrecomp.h` pulls it in transitively),
  so ad-hoc single-file compiles with `/Yu` see the *PCH's snapshot* of the header, not the edited
  file — new members appear "not a member of GlobalData" until the PCH is rebuilt. The real build
  handles this automatically (the ninja rules use `deps = msvc`, so any transitive header change
  rebuilds `cmake_pch`); for manual single-TU compiles, rebuild the PCH first (recompile
  `cmake_pch.cxx` with the `/Yc` command from `build\win32\CMakeFiles\impl-Debug.ninja`). The PCH
  used for the final verification pass above was rebuilt this way.
- `DozerAIInterface` implementers audited by grep: only `DozerAIUpdate` and `WorkerAIUpdate`
  (both override the new pure virtual), so the interface addition cannot break other TUs.
- Full builds and in-engine test results: see §10.

---

## 7. Code review handoff

Suggested review order (dependency order):

1. `Object.h` / `Object.cpp` — storage, constants, xfer versioning (check the version gate and
   the retail path); `GlobalData.h/.cpp` — the three threshold fields, INI keys and defaults
   (§4.13).
2. `AI.h`, `AIUpdate.h/.cpp`, `ActionManager.h/.cpp` — command + validation
   (`canFortifyObject` vs `canRepairObject` diff them side by side).
3. `DozerAIUpdate.h/.cpp`, `WorkerAIUpdate.h/.cpp` — the action stub, `privateFortify`, dispatch
   cases, module data (check the "edit in both dozer and worker" note is honoured).
4. `ActiveBody.cpp`, `GarrisonContain.h/.cpp`, `BunkerBusterBehavior.cpp` — the three effect
   hooks.
5. `Drawable.h/.cpp` — the UI bar and its call-site placement.
6. Cursor/context-command files — see §9 (`MessageStream.h/.cpp`, `Mouse.h/.cpp`,
   `CommandXlat.h/.cpp`, `HintSpy.cpp`, `GameLogicDispatch.cpp`, `GameLogic.h`, `AI.h`,
   `AIGroup.cpp`, `InGameUI.h/.cpp`).

Invariants worth checking:

- `AICMD_FORTIFY` is the **last** enum value; nothing renumbers `AICommandType`.
- `MSG_DO_FORTIFY` is the **last** non-debug network message (§9); `DO_FORTIFY` is the last
  `MouseCursor` value and `ACTIONTYPE_FORTIFY_OBJECT` the last ActionType — all appended so no
  existing values shift.
- The xfer field is gated on `version >= 10` in **both** save and load directions (single gated
  block guarantees this).
- The 25 % bonus can fire **at most once per object** (strict `old < 25 <= new` crossing test).
- `drawFortifyBar` gating is textually identical to `drawHealthBar` gating, minus nothing and
  plus nothing (no ownership check on either).
- No changes under `Generals\`.

---

## 8. Remaining work (not in this change)

1. **Player-reachability — command button**: the CTRL+click path (with a
   dozer selected) works end-to-end (§9), but there is still no dedicated `CommandButton` INI
   entry + command-set assignment for dozer/worker. Wiring that up means, following the
   repair-button pattern: the INI entry, the command-set assignment, and button/icon art; the UI
   handler ultimately reaches `AICMD_FORTIFY` the same way `AICMD_REPAIR` does.
2. **Full build + link** with the project's normal toolchain (ninja missing from this
   environment), then an in-game smoke test: fortify a civilian building, watch the yellow bar,
   verify the 25 % max-health bump, the 50 % damage reduction, garrison immunity at 75 %, bunker
   buster behaviour, save/reload mid-fortify, and bar disappearance on death.
3. **Game text** for a fortify-complete message if desired (key + `TheInGameUI->message` call,
   mirroring `"DOZER:RepairComplete"`).
4. **INI tuning values**: the three thresholds are done (`GameData.ini` keys
   `FortifyHealthBonusThreshold` / `FortifyDamageReductionThreshold` / `FortifyGarrisonImmuneThreshold`,
   §4.13 — the keys are optional; constructor defaults 25/50/75 apply when absent). Still open:
   `FortifyPercentPerSecond` on dozer/worker behaviour entries (module-data default 10 %/s works
   without it), optionally exposing the two bonus magnitudes (×1.25 / ×0.75) the same way, and
   adding the actual key/value lines to the game's GameData.ini (data tree is outside this repo).
5. **Optional hardening**: add `m_fortificationPercent` to `Object::crc` for stricter
   multiplayer determinism checking (deliberately omitted here, following the
   `m_constructionPercent` precedent).
6. **Tests**: no unit tests exist for dozer AI in this repo; a regression test would need the
   object/game-logic test harness.

---

## 9. Follow-up: fortify hover cursor & context command

Requested as a follow-up: a custom mouse cursor when hovering an eligible building with a
dozer/worker selected. Implementing it properly meant wiring the whole **context command**
pipeline, because in this engine the hover cursor is a preview of the command a click would
issue — `CommandTranslator::evaluateContextCommand` decides "what would happen here", emits a
hint message, `HintSpy` forwards it to `InGameUI::createCommandHint`, and that maps it to a
`Mouse::` cursor. (Fortify itself sits in its CTRL
counterpart, `evaluateForceAttack`.) The same function also handles the actual click, so the hint and the command
stay consistent by construction.

### What was added (per file)

| File | Change |
|---|---|
| `Core/Include/Common/MessageStream.h` | `MSG_DO_FORTIFY_HINT` in the local hint section (next to `MSG_DO_REPAIR_HINT`; local hints are not replay-recorded) and `MSG_DO_FORTIFY` **appended last** in the non-debug network section (after `MSG_ENABLE_RETALIATION_MODE`, before the `= 1900`/`= 1999` markers — network values are fixed for replay compatibility, so nothing may be inserted there) |
| `Core/Source/Common/MessageStream.cpp` | `CASE_LABEL` entries for both new types |
| `Core/Include/GameClient/Mouse.h` | `DO_FORTIFY` cursor enum value, **appended** before `NUM_MOUSE_CURSORS` |
| `Core/Source/GameClient/Input/Mouse.cpp` | `"Fortify"` entry in `CursorININames[]` (the `static_assert(ARRAY_SIZE(...) == NUM_MOUSE_CURSORS)` guards the pairing) |
| `Core/Include/GameClient/CommandXlat.h` + `CommandXlat.cpp` | `handleFortifyObjectCommand()` mirroring `handleRepairObjectCommand` (DO_COMMAND → `MSG_DO_FORTIFY` with target objectID + voice; DO_HINT → `MSG_DO_FORTIFY_HINT`); `case MSG_DO_FORTIFY` → `"VoiceFortify"` in the voice picker; new branch in `evaluateForceAttack` (CTRL+click), all inside `#if RTS_ZEROHOUR` |
| `Core/Source/GameClient/MessageStream/HintSpy.cpp` | `MSG_DO_FORTIFY_HINT` added to the `createCommandHint` case list |
| `Core/Source/GameLogic/System/GameLogicDispatch.cpp` | `case MSG_DO_FORTIFY:` → `GameLogic::onDoFortify()` (mirrors `onDoRepair`: find target by ID, `currentlySelectedGroup->groupFortify(target, CMD_FROM_PLAYER)`) |
| `GeneralsMD/Include/GameLogic/GameLogic.h` | `onDoFortify` declaration |
| `GeneralsMD/Include/GameLogic/AI.h` + `Source/GameLogic/AI/AIGroup.cpp` | `AIGroup::groupFortify()` — iterates the group calling `aiFortify` (mirrors `groupRepair`) |
| `GeneralsMD/Include/GameClient/InGameUI.h` | `ACTIONTYPE_FORTIFY_OBJECT` appended to `ActionType` (before `NUM_ACTIONTYPES`) |
| `GeneralsMD/Source/GameClient/InGameUI.cpp` | `canSelectedObjectsDoAction` case → `TheActionManager->canFortifyObject(...)` (no sole-benefactor check — fortification has no exclusivity, §4.7); `createCommandHint` case → `Mouse::DO_FORTIFY`; the new action type added to the non-attack fall-through list in `getCanSelectedObjectsAttack` |

### Behaviour

- **Priority**: fortify is issued from `evaluateForceAttack`, i.e. only while the force attack modifier
  (**CTRL**) is held. Plain clicks never fortify, so select, enter, repair and heal are unchanged. If any
  selected unit can force attack the building, the force attack wins: select only dozers/workers.
- **Eligibility** is exactly `canFortifyObject` (§3): allies/neutrals only, structures only,
  not dead/under-construction/bridge/rebuild-hole, below 100 %, not shrouded, dozer not
  contained. Hovering an enemy building, a bridge, or a fully-fortified building gives the
  normal cursor.
- The new action type is automatically included in
  `canSelectedObjectsNonAttackInteractWithObject` (it loops over all ActionTypes), so the
  selection translator treats an eligible hovered building as an interaction target rather
  than plain selection — same as repair.
- **Voice**: `MSG_DO_FORTIFY` looks up a `"VoiceFortify"` per-unit sound; units without it stay
  silent (no data required).

### Data requirement (outside this repo)

The cursor **art** comes from the game data: a `MouseCursor` INI entry named **`Fortify`**
(matching `CursorININames[]`) with the usual fields (image/texture or W3D model, hotspot,
frames/fps). The data tree is not part of this repository, so until that entry exists
`createCommandHint` falls back to the repair cursor (a missing entry would otherwise make the cursor
invisible). The custom cursor is used as soon as the data entry is added.

### Verification & notes

- All seven affected translation units recompiled with the exact recorded commands
  (MSVC 14.44, GeneralsMD target): `MessageStream.cpp`, `Mouse.cpp`, `CommandXlat.cpp`,
  `HintSpy.cpp`, `GameLogicDispatch.cpp`, `AIGroup.cpp`, `InGameUI.cpp` — **all pass**. The
  `ARRAY_SIZE(CursorININames) == NUM_MOUSE_CURSORS` static assert confirms the enum/table
  pairing.
- **Vanilla build note**: `Core/GameEngine/CMakeLists.txt` compiles the shared files for both games, so the
  Core code that uses Zero Hour only symbols is inside `#if RTS_ZEROHOUR`. `Generals\` stays untouched.
- Still to check on screen: select a dozer, hold CTRL and hover a friendly/civilian building → fortify (or
  repair) cursor; CTRL+click → dozer walks over and fortifies (yellow bar fills); hover an enemy building
  or bridge → no fortify cursor.

---

## 10. Test results

- Release builds of `z_generals` and `g_generals` link; `z_googletest` and `g_googletest` pass (274 each).
- Headless in the engine with the Zero Hour data on two maps, using a temporary driver (not in this repo):
  CTRL+click issues `MSG_DO_FORTIFY` in both mouse modes and plain clicks keep their commands; 100 % after
  300 frames of work; max health 2000 → 2500 once at 25 %; damage ×0.75 from 50 %; garrison immune from
  75 %; sold buildings refused; retail-compatible object save is version 9 and without the bonus health.
- Not tested: bunker buster, full save game load, multiplayer, bar and cursor on screen, VC6 build and
  retail replay CRC.