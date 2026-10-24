# Activities, input and UI composition

## Activity lifetime and rendering

`src/activities/Activity.h/.cpp` defines `onEnter`, `onExit`, `loop`, `render(RenderLock&&)`, sleep preparation and policy hooks. `ActivityManager.h/.cpp` owns the current Activity, a pending transition and a vector of parent Activities (reserved capacity ten). This reserve is not a maximum stack depth.

`pushActivity` retains the parent; pop exits the child, restores the parent, unlocks rendering, then invokes its result callback. Replace exits the current Activity and clears the parent stack. There is no automatic `onPause/onResume` resource contract: a retained parent can still own book/font/file buffers. `onEnter` runs outside the render lock; transition teardown/onExit runs while rendering is excluded. Evidence: `ActivityManager::loop`, `Activity::startActivityForResult` and the actual transition switch in `ActivityManager.cpp`.

`requestUpdate` coalesces/defer-flags notifications. `ActivityManager::renderTaskLoop` takes the nonrecursive render mutex, sets display policy and calls the current Activity. `requestUpdateAndWait` registers one waiter and blocks until paint completes; assertions reject calling it from the render task or while holding RenderLock. `RenderLock`'s implementation is in `ActivityManager.cpp` (there is no `RenderLock.cpp`). `TryRenderLock` is suitable for optional loop work; a peek is not acquired ownership. A new screen must protect shared render/loop state and release resources before sleep.

## Input pipeline

1. SDK `InputManager::update` owns electrical contacts/debounce; `HalGPIO::update` exposes HAL events and applies WS gestures.
2. `MappedInputManager::update/mapButton` applies front-key settings, side-key layouts, orientation policy, remote clicks and touch/home shortcuts. Call update once per application frame. A remote injection is refused when conflicting physical input is active (`injectRemoteClick`).
3. Activities interpret logical events. `ButtonNavigator` combines initial press with delayed repeats; a release must never repeat (`onContinuous/onRelease`). Reader page turning additionally uses `ReaderUtils.h:detectPageTurn` and reader render throttling.
4. Actions request navigation/rendering. They do not draw directly in an input ISR.

WS default mapping: GPIO4 → Left/previous, GPIO6 → Right/next, GPIO5 released before 700 ms → Confirm; at/after 700 ms → Back, once. Both synthetic edges appear in the same update and center has no held logical state. Initial wake contact is consumed. PWR follows its own PMIC hook and is absent from `BTN_POWER`. BOOT is absent from application input. Evidence: `Ws397Board::configure/pollPowerKey`, `Ws397ButtonState::update/heldTime`.

Saved front-key remapping remains active, so a diagram of default controls is not a guarantee after changing settings. Long-Confirm shortcuts and the upstream distinction between a short Back and a 1000 ms held Back are not directly available through the synthetic center gesture; physical long center becomes a logical **short Back click**. Direction holds still retain held duration. `KeyboardEntryActivity::moveSelectionCol` wraps across rows only on WS397 so its two navigation directions reach every key and OK.

## Lists, themes and status

`UiListActivity` bridges Activity lifetime to SDK FreeInkUI. Implement `listCount`, `buildScreen` and `activateIndex`; customize input only when the shared list behavior is insufficient. `onEnter` resets navigation/UI state and installs row-action/screen trampolines; `handleButtons` handles Back/Confirm, and touch routes through published hit regions (`UiListActivity.cpp`). `UiAppHost::renderUi/routeTouch` gates routing until a rendered screen is published, avoiding actions on stale hit targets.

`src/components/UITheme.cpp:setTheme` selects Classic/BaseTheme, Lyra, RoundedRaff, Lyra3Covers, or a PSRAM-gated CoverGrid home with Lyra styling elsewhere. `getContentArea/getScreenSafeArea` accounts for rotated viewable insets and hints. `getStatusBarHeight` reserves text/progress lanes using the saved status specification, independent of RTC presence. Reader `renderStatusBar` supplies book/chapter/progress and BLE status; theme/status components supply shared drawing policy. Theme subclasses and every status-widget implementation are not all line-audited; see [09](09_GLOSSARY_AND_INDEX.md).

Settings are not a single enum: `CrossPointSettings.h/.cpp` owns persisted values, `SettingsList.h/.cpp` describes keys/getters/setters/categories, settings Activities present them, and web settings handlers expose the same model. Dynamic font family/size and dictionary choices capture names by value; persisted name-based fields need explicit migration/JSON handling. Evidence: `SettingsList.h:buildFontFamilySetting/buildFontSizeSetting/buildDictionarySetting`, `PersistableStore.h`, `CrossPointSettings.cpp`.

Visible text uses `tr(STR_...)`, with English YAML as source and generated i18n headers. Add source strings to `lib/I18n/translations/english.yaml`; regenerate through `scripts/gen_i18n.py` when code changes are authorized. The generated files are not the edit point. Diagnostic port strings currently fall back to English in untranslated languages (`11_OUR_CHANGES.md`).

## Recipe: add a screen later

1. Add a feature-owned Activity header/source under `src/activities/` (or the existing port area for board-only behavior). Use a stable Activity name; accept renderer/input through the constructor. Follow `Activity.h` or `UiListActivity.h`, not raw global drawing.
2. Allocate owned state with the project's checked-allocation conventions. In `onEnter`, prepare model data and request an update; keep slow I/O out of `render` unless existing rendering contracts explicitly require it. Model worker results with owned snapshots, not callbacks into destroyed Activities.
3. Implement `loop` using logical mapped input; preserve Back/Home routes and the WS synthetic event semantics. Implement `render(RenderLock&&)` using theme metrics/safe area and standard font preparation.
4. Use `activityManager.pushActivity` for a result-producing child, or replacement for a root destination. Result callbacks execute after the transition lock is released. Handle service shutdown and cancellation in `onExit`/`prepareForSleep`; a pushed parent has not automatically released resources.
5. Set `preventAutoSleep`, `skipLoopDelay` or exclusive-storage policy only for the exact phase that needs it. A recording service needs a shutdown handshake; `preventAutoSleep` alone does not block explicit sleep or PMIC cutoff.
6. Add i18n strings, tests for observable lifecycle/input behavior, and physical WS checks when implementation is requested. None of these source edits were performed in this research.

## Recipe: add a main-menu entry later

Home navigation is coordinated hardcoded structure, not a generic plugin registration API:

1. Extend `HomeMenuItem` in `ActivityManager.h` if a persistent/home-return selection is needed.
2. Update `HomeActivity.h:menuItemToIndex/indexToMenuItem`; both depend on the optional Plugins/OPDS slot and continue-reading state.
3. Update `HomeActivity.cpp:getMenuItemCount`, `loop` activation switch, and `render` label construction. Add its destination action alongside `onFileTransferOpen/onSettingsOpen`.
4. Update `ActivityManager::goHome` activity-name selection if returning from the new screen should reselect its menu item.
5. Audit `CoverGridHomeUi` separately: it has its own home presentation/navigation. Hiding a label in the classic list does not remove all entry paths.
6. Add translated labels and verify all theme variants, optional slot combinations, empty recents, stick-only operation, Back/Home, sleep and wake. A new file-only extension cannot make this hardcoded home list discover an arbitrary native Activity; minimum integration edits are required. Evidence: `HomeActivity.h/.cpp`, `ActivityManager.h/.cpp`, `src/components/CoverGridHomeUi.*` (last pair not fully read).
