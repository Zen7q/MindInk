# MindOS firmware cleanup

The owner approved removing items 2–6 on 2026-10-22, then specified keeping
English, Ukrainian, Russian and Polish. Changes apply to the WS397 profile;
other board profiles retain their upstream implementation.

| Item | WS397 change |
|---|---|
| 1. OPDS and plugins | Kept, including ordinary unprotected OPDS downloads |
| 2. KOReader | Sync/auth activities, credentials loading and online clipping sync disabled; local progress and clippings kept |
| 3. Bluetooth remote | NimBLE excluded, BLE capability disabled; compatible no-radio bridge retained |
| 4. LCP/DRM | Unlock/protected-book key handling disabled; protected books rejected; HTTPS, general plugin crypto and font obfuscation support kept |
| 5. XTC/XTCH | Reader activities excluded, discovery and cover/progress paths disabled |
| 6. UI languages | Only EN, UK, RU and PL built in and offered by the language picker |
| 7. Dictionaries and annotations | Kept |
| 8. Other board profiles | Kept as sources; not built into the WS397 application |

Shared ZIP, image, font and TLS libraries are still needed. Disabled sources stay
in the repository for other profiles; exclusion and linker removal determine the
WS397 binary. Old book files, reading progress and credentials on SD are not deleted.

See MINDOS_CONTROLS_UPDATE.md for the associated button/screensaver changes and
verification record. This is a scoped dependency/menu/call-path audit, not a claim
that every line of third-party firmware has been reviewed.
