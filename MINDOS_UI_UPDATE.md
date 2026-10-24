# MindOS UI refinement — 2026-10-22

Human requirement: cleaner system information, supplied blog logo, copyright in
an explicit Details popup; logo-only boot/fallback screensaver; move Browse Files
and File Transfer into Settings; distinct Notes icon. Audit optional features,
but delete no feature without separate human agreement.

Comparison base: 34d4ac8. Existing user work: none at start. No SDK, hardware,
audio, transport, vault or persistent-format changes belong to this change.

For WS397 only, About is a small Activity with a single bottom Details action.
It reuses OptionPopup, which owns modal strings and input/publication state;
Confirm opens it, Confirm/Back closes it, and Back on About returns to Settings.
No backdrop framebuffer or background task is added. RenderLock excludes popup
mutations from rendering. Existing non-WS397 About and menus remain intact.
Blog bitmap adds512 bytes of immutable flash; microphone menu icon128 bytes.
The generator retains original SVG sources and produces all four embedded assets.

Home now has Library, optional existing Plugins/OPDS, Notes and Settings.
Browse Files lives in Settings/System, File Transfer in Settings/Connectivity.
Existing file/transfer activities retain ownership and radio/storage gates.
Full shutdown remains separate and confirmed; the PWR behavior is unchanged.

Main checks: WS397 early build passed; host ASAN/UBSAN layout assertions cover
portrait480x800 and landscape800x480 (same geometry for both inverted rotations).
Checked approximate Pillow previews using generated assets and QR payloads;
these previews do not use the actual reader font renderer and are not hardware
screenshots. Final build/review/flash evidence is added after checks finish.

Device checks: inspect both About orientations and scan both QR codes; use OK
and Back repeatedly on Details; hold PWR while popup is open then return; verify
logo-only boot and fallback sleep; verify Notes icon and menu activation with
Plugins/OPDS enabled and disabled; open relocated file actions and go Back.
Do not delete /.crosspoint, notes or screensaver caches for this UI change.

Cleanup proposal: FIRMWARE_CLEANUP.md. Pending human choices; no candidate removed.

Independent correctness, architecture, embedded and i18n/docs reviews completed
against bb3fdda391503972e2dfd65e9eb6648bf5d13ca8fe6169adedc71b853e729413.
Only navigation documentation needed correction; fixed without behavior changes.
The apparent missing touch button was withdrawn: WS397 is NO_TOUCH.

Final ws397 build: SUCCESS (logs/mindos-ui-final-build.log), 98,436 bytes static
RAM and5,491,963 bytes app flash. Host geometry sanitizer test passed. No device
was visible in pio device list, so this UI revision was not flashed or visually
verified on the panel. Cleanup remains strictly pending human agreement.
