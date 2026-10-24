# Reader engine

This chapter follows the actual EPUB/Section/reader orchestration. `Epub.cpp` and `Section.cpp` were read in chunks; the much larger HTML/CSS/layout/decoder implementations are only range/interface studies, explicitly recorded in [09](09_GLOSSARY_AND_INDEX.md). Their feature names below describe inspected contracts, not a claim of browser-compatible HTML/CSS conformance.

## Document dispatch and ownership

`ActivityManager::goToReader` chooses image viewer, XTC reader or EPUB reader. `ReaderActivity::onEnter/onExit` owns common font/orientation, remembered-open-book state, session events and cleanup. `EpubReaderActivity` owns a shared `Epub`, current `Section`, deferred positions, page state and overlays; `Section` owns its build context and open temporary file. Pushed child menus do not inherently destroy the parent. Evidence: `src/activities/ActivityManager.cpp`, `src/activities/reader/ReaderActivity.cpp`, `EpubReaderActivity.cpp:loadBook`, `lib/Epub/Epub/Section.h`.

## EPUB open and metadata

1. `Epub` derives `/.crosspoint/epub_<std::hash(path)>`, keyed by path rather than content digest. `load` opens the content-protection adapter first; a protected resource must pass its key/rights checks before normal streaming.
2. `BookMetadataCache` and `CssParser` are allocated. A readable current `book.bin` avoids a complete OPF/TOC rebuild. The CSS cache is inspected separately and may need rehydration/retry even with metadata present.
3. For uncached EPUB, `ContainerParser` resolves `META-INF/container.xml` to the OPF. `ContentOpfParser` supplies metadata, manifest, spine, cover and text-guide reference. Metadata text is NFC-normalized. Manifest/spine/TOC staging files permit streaming rather than keeping the whole document in memory.
4. EPUB navigation document parsing is preferred; NCX is the fallback. `BookMetadataCache::endWrite` assembles `book.bin`, offsets, spine/TOC records and cumulative uncompressed spine sizes, then temporary work is cleaned up. CSS discovery/parsing follows metadata construction.
5. `EpubReaderActivity::loadBook` restores progress, guided first-text position, link-return stack, bookmarks and clipping state. `ReaderActivity::rememberBookOnceRendered` updates the remembered book/recent list only after a painted page.

Evidence: `lib/Epub/Epub.cpp:load/loadMetadata`, `BookMetadataCache.cpp:beginWrite/endWrite/load`, `EpubReaderActivity.cpp:loadBook`, `ReaderActivity.cpp:rememberBookOnceRendered`. OPF/TOC parser bodies and all protected-format internals are not fully audited; their integration points were followed rather than assuming format coverage.

`Epub::readItemContentsToStream` routes TXT conversion, protected decrypt-to-sink, or ordinary ZIP streaming. `extractItemToFile` writes chunks, flushes/closes and removes incomplete output on failure. Decompression is chunked, but inflate/parser state still consumes working RAM; streaming does not mean zero allocation.

## CSS and HTML

`Epub::load` deduplicates stylesheets by ZIP metadata/path identity, limits individual CSS input to 128 KiB and checks a 64 KiB heap threshold. Temporary stylesheet extraction is sequential. Complete CSS cache changes invalidate section layouts; partial caches permit a degraded session but must be retried on a later open. Resident rules are released when no longer needed. Evidence: `Epub.cpp` CSS-loading paths, `CssParser.cpp:inspectCache/saveToCache`, `CssParser.h:CSS_CACHE_VERSION`.

`CssParser.h` declares compound tag/id/class selectors (up to four classes), descendant/child combinators, groups and specificity merging. `resolveStyle` also has explicit first-letter support despite the broader introductory comment saying pseudo-elements are unsupported: **do not treat that comment as an exhaustive feature specification**. Inline style parsing remains necessary even when embedded stylesheets are disabled. Unsupported selector/property behavior must be checked in the implementation before promising rendering compatibility.

`ChapterHtmlSlimParser` combines markup callbacks, style ancestry, block/text state and page emission. Inspected portions include direction/inheritance/decorations, inline scale/vertical alignment, drop caps, borders, table state and OOM latching; the parser allocates `ParsedText` and reports dropped layout content as an error. See `ChapterHtmlSlimParser.cpp:applyDirectionToEntry/applyInlinePresentationToEntry/pushBlockTextStyleEntry` and its `parseStep/finishParse` interface. The full HTML callback/state machine is an explicit audit gap.

## Pagination and cache lifecycle

`CrossPointSettings::readerRenderSpec(width,height)` resolves font, line compression, paragraph/character/word spacing, alignment, viewport, hyphenation, embedded styles, images and Focus Reading. `Section::loadSectionFile` compares these fields and the cache version; mismatches delete/rebuild that section. Rotated insets, screen margin and status bar reduce the viewport in `EpubReaderActivity::renderBook/applyOrientation`.

`Section::startBuild`:

1. Releases rebuildable font caches, prepares section directory and removes a stale `.part` file.
2. Reuses `html/<spine>.html`, or extracts a temporary chapter HTML stream with bounded retry. Fully extracted HTML can be retained independently of layout settings.
3. Owns the live parser and all referenced paths/CSS in `BuildContext`. The parser's page callback serializes each `Page` and records file offset, paragraph index, list-item index and visible-text offset.
4. `buildSomeMore(N)` advances by new pages; `N <= 0` completes the chapter. Already serialized pages can be read from the active O_RDWR file while restoring its write position.

`commitBuildFile` appends page/anchor/paragraph/list-item/visible-offset tables, patches the header and writes the real version byte last. It closes before remove/rename. Full completion flushes the trailing page; suspend persists only complete pages and includes consumed/total HTML byte watermarks. A previous larger partial is preserved rather than replaced by less work. A new build resumes by reparsing while its older partial remains readable; it is not a serialized parser continuation. Evidence: `Section::finalizeBuild/suspendBuild/loadPageDuringBuild/loadPageAt`.

The final version is 64; partial marker is derived as `0xFE-(64-28) = 0xDA`; zero denotes an uncommitted file. The temporary path is `<spine>.bin.part` (`Section.h:binTmpPath`). Remove then rename is not an atomic filesystem transaction: a power cut can lose the previous cache, which is rebuildable. `abandonBuild` drops the failed active/partial state rather than committing missing words.

`estimatedTotalPages` extrapolates from HTML byte consumption and smooths active estimates with alpha 0.25, capped at 60,000. A partial's pageCount is a watermark, not a final chapter total. `getCachedPageCount` deliberately accepts only finalized sections. Progress UI can change its estimated denominator while a chapter builds; this is not necessarily corrupted progress.

## Text, language and fonts

`ParsedText.h` owns words in `WordStore` arena chunks with deque handles, parallel style/boundary/size/link metadata, Unicode visible-offset bookkeeping and optional ruby. It declares measured-width line breaking, hyphenated alternatives, line extraction, BiDi reorder scratch and Focus Reading boundaries. `TextBlock`/`PageLine` are the serialized rendering representation; do not make disk pages depend on pointers into parser temporaries. Exact breaking algorithms and all script edge cases remain TODO(verify) because `ParsedText.cpp` was not fully read.

`LanguageRegistry.cpp` registers English, French, German, Russian, Spanish, Italian, Polish, Swedish, Ukrainian, Finnish and Portuguese hyphenators. English uses 3/3 prefix/suffix minimum; language tags select the registered implementation. Generated trie byte arrays remain in flash; `scripts/generate_hyphenation_trie.py` and `docs/hyphenation-trie-format.md` describe generation. Font glyph coverage and hyphenation language coverage are independent. Cyrillic needs an appropriate font even when Ukrainian hyphenation exists.

## Painting, images and e-paper

`renderBook` loads/extends the needed layout under render ownership; loop-side prewarm/build work uses `TryRenderLock` and heap/radio gates. There is no dedicated pagination task. Framebuffer loans allow phase-local reuse during layout; the reader detects when the loan invalidated pixels before drawing again. BLE may be temporarily settled/released to make room for chapter building (`makeRoomForChapterBuild`, build-gate paths in `EpubReaderActivity.cpp`).

`renderContents` prewarms page/status fonts, paints BW and submits the panel update. Images are extracted/decoded lazily, with placeholder and cache paths. JPEG, PNG and GIF conversions and `ImageBlock` participate; GIF cover generation is serialized by a static mutex in `Epub.cpp`. Cover generation is separate from reading and may have happened earlier on Home/Library. Cached covers include `cover_original[_crop].bmp`, `cover_legacy_v2[_crop].bmp` and `thumb_<height>.bmp` (`Epub::generateCoverBmp/generateThumbBmpFromSource`).

`PixelCache.h:begin` writes width/height as two uint16 fields and packs four 2-bit pixels per byte, MSB first, in bounded bands instead of a full decoded-image allocation. Its intended band working-set ceiling is 24 KiB, with an additional spare row; a pathological decoder block that cannot fit fails caching. Exact image resampling/dither behavior and cache key validation in all decoder paths remain unread.

For AA/gray pages, `renderContents` can use 80-row strips (800×80/8 = 8000 bytes per 1-bit strip) or checked full-plane buffers when overlap/headroom permits. A full 800×480 1-bit plane is 48,000 bytes. It waits for appropriate BUSY stages and restores the BW differential baseline after gray work. Memory failure can degrade AA rather than assume every allocation fits.

Periodic logic requests FAST versus HALF; WS397 HALF uses the vendor FULL sequence `0xF7`, FAST `0xFF` (`Ssd1677Driver.cpp:ssd1677StickyConfig/refresh`). Cold or gray state can promote a request. Ghosting is thus controlled by interval, content, grayscale and driver baseline state, not just a modulo page counter. Physical LUT suitability across temperature and repeated turns remains unverified on this unit.

## Chapters, links, bookmarks and clipping

`pageTurn` increments within available/building pages, changes spine at boundaries and exposes end-of-book actions. Chapter/percent/anchor requests can require more layout before a position resolves. Visible Unicode offsets survive many pagination changes better than raw page numbers; paragraph/list-item LUTs support XPath/progress mapping (`Section::getPageForVisibleTextOffset/getPageForParagraphIndex/getPageForListItemIndex`). Book percentage uses cumulative spine **uncompressed byte size**, not a precomputed whole-book page total (`Epub::calculateProgress`).

Internal links carry their targets through layout. Reader navigation saves a bounded stack of `(spine,page)` return positions; when full it discards the oldest. `saveLinkStack` writes `links.bin`, and `loadLinkStack` validates depth/length/spine bounds then removes the consumed file. Back restores these positions before ordinary Home/file-browser navigation. Evidence: `EpubReaderActivity.cpp:navigateToHref/saveLinkStack/loadLinkStack/restoreSavedPosition`.

`addBookmark` toggles a bookmark matching the current page/progress range. Stored fields include XPath, percentage, summary/name, cached spine/page/count and optional visible offset; `BookmarkFile::save/load` handles JSON separately from rebuildable book cache. `BookmarkUtil::getBookmarkPath` flattens path separators and removes the extension: colliding flattened names are a concrete design risk to test, not a guaranteed globally unique identity.

Clippings are independent annotation data with sync IDs/deletion journals and optional text export; deleting caches must not be treated as permission to delete annotations. `ClippingStore.cpp` version constants/load/save and `docs/file-formats.md:Clipping store` describe versions 1–4; full migration/sync code has not been audited.

## Dictionary

`DictionaryRegistry` discovers `/dictionaries` and `/.dictionaries` subfolders. `Dictionary::open` requires uncompressed `.idx` plus `.dict` or `.dict.dz`, rejects 64-bit offsets and overly long paths, and reads `.ifo` for HTML/XDXF definition mode. Optional `.syn` supports synonyms. Sampled `.qidx/.sidx` sidecars use version 2 and a 256-entry sample interval, validated against source size. Definitions are capped at 64 KiB; compressed reads use a temporary `/.crosspoint/dict.tmp` path. Evidence: `src/util/Dictionary.h`, `Dictionary.cpp:open/sidecarIsStale/buildIndex`.

The header contract specifies exact lookup followed by synonyms and small English suffix variants; read/decompress/low-memory failures are distinguished from a genuine miss. Dictionary selection/definition Activities present those results, including EPUB-backed styled definitions. Full synonym/dictzip/viewer internals and recursive selection were not line-read; do not promise unrestricted StarDict compatibility.

## TXT, Markdown, images and XTC

`Txt::isTxtOrMd` routes both text extensions through the EPUB-like single-spine metadata/layout pipeline. `streamTxtToHtml` calls `TxtToHtml::stream`; `buildTxtCache` creates synthetic `content.html` spine/TOC data. Cache validation checks converter version embedded in `html/0.html` and source size. Same-size external edits can therefore need manual cache clearing. Markdown is converted by this implementation, not a complete browser Markdown engine. Companion cover lookup tries same basename and cover-name variants in BMP/JPEG/PNG (`Txt.cpp`).

`Xtc.h` exposes pre-rendered pages, metadata/chapters, thumbnails and path-hashed `xtc_` cache. `XtcTypes.h` identifies `XTC\0`/`XTCH`, page tables, 1-bit row-major XTG and two-plane column-major XTH pages. It does not reflow via EPUB CSS/fonts. XTC parser/read/render code was not fully read; compression/error behavior remains TODO(verify). `BmpViewerActivity` is the image route despite its historical name; PDF MIME serving in WebDAV does **not** establish a PDF reader (`ActivityManager::goToReader`, `WebDAVHandler::getMimeType`).
