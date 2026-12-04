# Backend development and API

Developer reference for the Python service. For the current project overview, see
[README.md](README.md); for the appliance installer, see [INSTALL_PI.md](INSTALL_PI.md).
The phase-one assumptions below document the original backend design.

## Локальний запуск

Усі команди виконуються з кореня репозиторію. Потрібен Python **3.12**.
За відсутності Python 3.12 можна встановити його через `uv python install 3.12`.

```sh
python3.12 -m venv .venv
.venv/bin/python -m pip install --require-hashes -r backend/requirements-dev.lock
.venv/bin/python -m pip install --no-deps -e backend
cp .env.example .env
```

У `.env` задайте `GEMINI_API_KEY`, випадковий `API_KEY` довжиною від 24 символів
і `VAULT_PATH` до вашого vault. Випадковий ключ можна згенерувати:

```sh
.venv/bin/python -c 'import secrets; print(secrets.token_urlsafe(32))'
.venv/bin/python -m mindink
```

Сервер: `http://127.0.0.1:8000`, OpenAPI: `/docs`. Лише один процес/worker.
У production зовнішній HTTPS забезпечує Cloudflare Tunnel.

## Тести

Gemini замоканий; ChromaDB, файлові операції, SQLite і watchdog справжні.
Перевіряються також HTTP-серіалізація реального Google SDK, небезпечні шляхи,
symlink, колізії, перезапуск, таймаути, повторні спроби, редагування/видалення
vault, ліміти, авторизація, EPUB/FB2 та Unicode.

```sh
.venv/bin/python -m pytest -q backend/tests
.venv/bin/ruff check --config backend/pyproject.toml backend scripts
.venv/bin/ruff format --check --config backend/pyproject.toml backend scripts
```

## Curl без Gemini та обладнання

Окремий демосервер використовує **фіксовані відповіді** й окремі дані
`data/offline-demo`; це перевірка HTTP/сховища, а не розпізнавання мовлення.
`sample.wav` — синтетичний тон, не запис голосу.

```sh
.venv/bin/python scripts/sample_wav.py
.venv/bin/python scripts/offline_demo.py
```

В іншому терміналі, також із кореня репозиторію:

```sh
export API_KEY='offline-demo-key-32-characters!!'
curl --fail-with-body http://127.0.0.1:8001/health
curl --fail-with-body http://127.0.0.1:8001/api/v1/voice-note \
  -H "X-API-Key: ${API_KEY}" -F 'audio=@data/sample.wav;type=audio/wav'
curl --fail-with-body http://127.0.0.1:8001/api/v1/query \
  -H "X-API-Key: ${API_KEY}" -H 'Content-Type: application/json' \
  --data '{"text":"Де ключі?"}'
```

Очікується: `ok`, `saved`, потім `ДЕМО: ключі лежать на ґанку.`
Новий curl upload створює нову нотатку; повтори одного внутрішнього job не дублюють її.

## Curl зі справжнім Gemini

Запустіть основний сервер, встановіть API_KEY як у `.env` та покладіть
**справжній голосовий WAV** у `data/voice.wav`: PCM 16 kHz, 16 bit, mono, до 30 s.
Не використовуйте синтетичний тон для перевірки транскрипції.

```sh
export API_KEY='YOUR_API_KEY_FROM_ENV'
curl --fail-with-body http://127.0.0.1:8000/health
curl --fail-with-body http://127.0.0.1:8000/api/v1/voice-note \
  -H "X-API-Key: ${API_KEY}" -H 'Content-Type: audio/wav' \
  --data-binary @data/voice.wav
curl --fail-with-body http://127.0.0.1:8000/api/v1/query \
  -H "X-API-Key: ${API_KEY}" -H 'Content-Type: application/json' \
  --data '{"text":"Де мої ключі?"}'
curl --fail-with-body http://127.0.0.1:8000/api/v1/query \
  -H "X-API-Key: ${API_KEY}" -F 'audio=@data/voice.wav;type=audio/wav'
```

Збереження: `{"status":"saved","folder":"…","title":"…","job_id":"…"}`.
Відповідь RAG: `{"response":"…"}`, звичайний текст до 599 символів.
При збої або обробці довше `FOREGROUND_TIMEOUT`:
HTTP **202**, `{"status":"queued","job_id":"…"}`. Результат/стан:

```sh
curl --fail-with-body http://127.0.0.1:8000/api/v1/jobs/REPLACE_JOB_ID \
  -H "X-API-Key: ${API_KEY}"
```

`pending` → `done` або `failed`. У `result` буде результат нотатки чи голосового запиту.
Тому клієнт має обробляти 202 і опитувати job. `/health` — лише liveness,
не тест доступності Gemini.

## Книги

```sh
curl --fail-with-body http://127.0.0.1:8000/api/v1/books \
  -H "X-API-Key: ${API_KEY}" -F 'file=@book.epub'
curl --fail-with-body http://127.0.0.1:8000/api/v1/books \
  -H "X-API-Key: ${API_KEY}"
curl --fail-with-body http://127.0.0.1:8000/api/v1/books/REPLACE_BOOK_ID \
  -H "X-API-Key: ${API_KEY}" -o book.txt
curl --fail-with-body http://127.0.0.1:8000/api/v1/books/REPLACE_BOOK_ID/metadata \
  -H "X-API-Key: ${API_KEY}" -o book.json
```

FB2 завантажується так само. Raw upload книги: `Content-Type: application/epub+zip`
і `X-Filename: book.epub`. EPUB читається за порядком spine, без розпакування на диск;
DRM не підтримується. FB2 — незапакований XML. DTD/entities заборонені.
ZIP: до 1000 entries і 16 MiB сумарного розпакованого розміру.

Формат `mindink-text-v1`: UTF-8, між главами `\n\f\n`; JSON містить `title`,
`id` (SHA-256 оригіналу), `sha256` результату, `size`, `encoding`, `chapters`.
Кожна глава: `title`, `offset`, `length` у **байтах UTF-8**, без роздільника.
Ілюстрації та складне форматування вилучаються. Пристрій також має окремий штатний reader на базі CrossPoint.

## Raspberry Pi / Docker

Потрібні 64-bit ОС і Docker Compose v2. Не запускайте локальний сервер і контейнер
зі спільним Chroma одночасно.

```sh
cp .env.example .env
# Заповніть ключі у .env
# Якщо .env вже налаштовано, пропустіть cp, щоб не замінити його.
docker compose build api
docker compose up -d api
docker compose ps
curl --fail-with-body http://127.0.0.1:8000/health
docker compose logs --tail=100 api
```

API працює під UID 10001. Vault/chroma/queue/books збережені у named volumes.
Для свого Obsidian vault замініть `vault:/data/vault` на bind mount абсолютного
шляху й надайте UID 10001 права запису; аналогічно можна під'єднати Syncthing.
Окремий сервіс Syncthing необов'язковий і у фазі 1 не доданий.

У Cloudflare налаштуйте hostname тунелю на `http://api:8000`, додайте token
у `CLOUDFLARED_TUNNEL_TOKEN` та запустіть:

```sh
docker compose --profile tunnel up -d
docker compose logs --tail=100 cloudflared
```

API bind порту контейнера — localhost; Cloudflare отримує доступ через мережу Compose.
Не використовуйте браузерний challenge/interactive Access login для майбутнього модема.
Резервуйте vault і queue; Chroma відновлюється повторною індексацією.

## Припущення та обмеження

- Фаза 1 не встановлює GPIO і не керує живленням. У фазі 2 кожен pin береться
  лише з офіційних Waveshare Arduino/ESP-IDF demo й потрапляє у `firmware/include/config.h`.
- Одна приватна інсталяція, один API key, один worker. Ліміт спільний для ключа:
  30 запитів/хв; IP/proxy headers не використовуються як довірена ідентичність.
  `/health` публічний; усі `/api/…` захищені constant-time порівнянням ключа.
- «2 MB» трактовано як **2 MiB на файл/raw payload**; multipart envelope до 16 KiB.
  Час читання HTTP body до 30 s; chunked body також обмежено.
- WAV строго перевіряється. MP3/Ogg/FLAC допускаються за MIME та сигнатурою;
  їх декодування виконує Gemini. TODO(verify): реальні compressed audio fixtures.
- UTC timestamps генерує Pi; RTC пристрою буде перевірено у фазі 2.
- Нотатки створюються атомарно через temporary file + exclusive hard link,
  UUID у назві прибирає колізії. Повтор job не переписує ручні правки.
  Потрібна файлова система з підтримкою hard links (звичайний ext4 підтримує).
- Черга зберігає audio/checkpoints у SQLite WAL. Backoff 30 s → максимум 1 h,
  до 10 спроб. Після ліміту — `failed`, аудіо зберігається для ручного повтору:
  `.venv/bin/python scripts/retry_job.py JOB_ID`. Успішний job звільняє поле audio;
  transcript/result зберігаються. Фізичне очищення SQLite/WAL не є secure erase.
  До 1000 незавершених/failed jobs; далі 503. Стежте за вільним місцем і
  архівуйте завершені job records згідно з власною політикою зберігання.
- При збої embedding нотатка вже може бути у vault, але job ще queued.
  Перезапуск відновлює його без нового файлу. Видалену вручну queued нотатку
  не відновлюємо автоматично: job лишається помилковим для оператора.
- Папки для вибору моделі: максимум 2 рівні, без hidden/.obsidian/symlinks,
  кожен компонент до 64 символів. Дозволено ASCII Latin, кириличні літери
  U+0400–U+04FF, цифри, пробіл, `-`, `_`. `/` — лише роздільник рівнів.
  Для запису додатково перевіряється containment; проходження через symlink заборонене.
- Watchdog + періодичний reconciliation індексують ручні правки, переміщення,
  видалення і зміни під час вимкненого сервера. Hidden/symlink файли пропускаються.
  Markdown до 1 MB; більші файли не індексуються.
- RAG: top-5 фрагментів по 4000 символів, overlap 200; cosine distance ≤ 0.45.
  Перед відповіддю перевіряється актуальність фрагмента відносно файлу.
  Порожній/нерелевантний результат дає явне «не знайдено» українською/англійською.
  Текстові інструкції із transcript/notes не отримують інструментів чи доступу до ФС;
  schema/path validation діє незалежно від моделі.
- TODO(verify): live Gemini API key, доступність `GEMINI_MODEL` та `EMBEDDING_MODEL`,
  якість української транскрипції, JSON-виходу й відповідей, стійкість до semantic
  prompt injection та калібрування RAG threshold на ваших нотатках. Промпт сам по собі
  не гарантує достовірність згенерованого тексту.
- Docker arm64 і створення нотаток на Pi перевірено. TODO(verify): відновлення
  після втрати живлення та повне завершення черги за різних мережевих збоїв.
- TODO(verify): PWR/TG28 та пробудження на платі, рівень UART і живлення LTE.
  GPIO0 заборонений для функцій MindOS; попередня гіпотеза про керування MOSFET
  через GPIO0 не підтвердилась схемою. Аудіо/стик мають призначення з офіційного
  демо; модемні GPIO залишено -1. Див. MINDOS_PLAN.md.

## Перевірка на реальному обладнанні після фази 1

ESP32 і модем для цієї фази не потрібні. На Pi перевірте:
1. Docker arm64, `/health`, стійкість volumes після restart.
2. Справжній голосовий WAV → українська нотатка у потрібному Obsidian vault.
3. Питання → коротка відповідь; нерелевантне питання → «не знайдено».
4. Збій мережі → queued → restart → відновлення без дублікатів.
5. Ручне редагування/видалення нотатки → оновлення пошуку; HTTPS через тунель.



## Джерела API

- [Google GenAI Python SDK](https://googleapis.github.io/python-genai/)
- [Gemini structured output](https://ai.google.dev/gemini-api/docs/structured-output)
- [Gemini audio](https://ai.google.dev/gemini-api/docs/audio)
- [Gemini embeddings](https://ai.google.dev/gemini-api/docs/embeddings)
- [Chroma Python collections](https://docs.trychroma.com/reference/python/collection)
- [FastAPI uploads](https://fastapi.tiangolo.com/tutorial/request-files/)

## MindOS v1 — прошивка та новий API

Прошивка й інструкція: [MINDOS_RUN.md](MINDOS_RUN.md).
Архітектура/обмеження: [MINDOS_PLAN.md](MINDOS_PLAN.md),
[12_VOICE_NOTES.md](firmware/docs/internals/12_VOICE_NOTES.md).
Приклад SD: [config.example.json](sd-card.example/mindink/config.example.json).
Звичайний простій WS397 = штатний екран сну Reader + deep sleep; повне вимкнення — окремо у налаштуваннях.

API — це HTTP-адреси, через які пристрій надсилає звук серверу.
`X-API-Key` — ваш секрет доступу до сервера; `GEMINI_API_KEY` — окремий ключ Google,
він залишається тільки на сервері. Справжній Gemini smoke test описаний вище;
`/health` перевіряє лише запуск сервера й не викликає Gemini.

`POST /api/v1/voice-note`: multipart `audio` + поле `metadata` (JSON, до 4 KiB).
Метадані: timestamp, device_id, firmware_version, language_hint,
reading_context {title, author, chapter, page, progress}. Заголовок
`Idempotency-Key` — UUID: той самий звук/контекст із тим самим ID не створює дубль;
інший вміст із тим самим ID повертає 409. Без ID кожне завантаження є новою нотаткою.
`Prefer: respond-async` одразу повертає 202 із job_id; результат — через
`GET /api/v1/jobs/{job_id}`. Після помилки повторіть той самий запит із тим самим ID.
Відповідь: status, type, transcript, saved_path, answer, sources[{path,title}],
job_id і сумісні folder/title. WAV дозволений до 60с; загальний upload — до 2 MiB.
Контекст книги додається до Markdown лише за рішенням моделі; питання не створює
нову нотатку, а повертає відповідь та джерела з vault.

Docker монтує vault із `${VAULT_HOST_PATH:-./data/vault}`. На Pi використовуйте
ext4: запис нової нотатки залежить від атомарного hard link; FAT/exFAT не підходять.
Публічний Cloudflare hostname спрямовуйте на `http://api:8000`. Для `/api/v1/*`
не вмикайте browser/JavaScript challenge або bot protection: модем їх не виконає.
Залиште HTTPS і X-API-Key. Перевірте Gemini API data/privacy terms для вашого
тарифу перед надсиланням особистих голосових даних. Живий Gemini, Pi і LTE ще не перевірені — TODO(verify). Прошивку записано
на ESP32-S3; підтверджені запуск, SD/RTC та перехід у Нотатки. Запис 3,7с
на SD пройшов без помилки; чутність, мережа й сон ще потребують перевірки.

### WS397: кнопки та сон

Запис зі сну прибрано. Натискання центра стіка будить без запису.
Після пробудження PWR запускає голосову нотатку; відпускання завершує запис.
Стік вгору/вниз працює лише для навігації. Deep sleep і вибраний екран сну
збережені.

TODO(verify): після короткого натискання вгору/вниз навігація зупиняється
при відпусканні; повторити до й після сну, на USB та батареї. Перевірити
пробудження центром і запис через PWR після пробудження. Причину фізичного
залипання ще не підтверджено; прибрано доданий експериментальний жест.

### Note processing optimization (2026-12-03)

Audio notes use one structured Gemini request for the transcript and note plan.
Legacy jobs with a transcript or plan checkpoint keep their existing recovery
path. New submissions wake the queue immediately; unattempted and newer jobs
precede due retries. A saved response no longer waits for embeddings: the job
completion and an indexing outbox entry commit in one SQLite transaction.
Embedding failures retry separately and do not revert the saved result. Search
becomes aware of the note after indexing. Back up the queue database before
updating the Pi; its initialization adds the indexing table without removing jobs.
No external API response or firmware SD format changes are needed.

### Transient Gemini latency (2026-12-04)

The deployed queue recorded two ServerError deferrals on each of two new jobs.
One note took about 101 seconds from server acceptance to Markdown save; this
measurement excludes upload and device result retrieval. The durable queue's
30/60-second retry gaps contributed to that delay. It does not establish a
constant Gemini generation time or a modem upload measurement.

The existing SDK now retries transient HTTP 500/502/503/504 and transport errors
within the same request, at most three attempts with delays capped at two seconds.
The existing total request deadline still covers all attempts and sleeps. HTTP
401 and 429 retain durable queue handling, avoiding rapid authentication/quota
retries. Persistent errors still use the durable queue's exponential backoff.
Generation duration and sanitized HTTP error codes are logged without note text
or credentials. Real latency after this change still needs measurement.

Live audio is a separate transport change. Current capture is 16 kHz, 16-bit mono
PCM (32,000 bytes/s); a 115,200-baud 8N1 UART has a theoretical payload ceiling of
11,520 bytes/s before command/pacing overhead. The present HTTPPOSTFILE path
stages a complete request before transmission. True streaming therefore needs
higher verified UART throughput or audio compression plus an incremental TLS
transport, a bounded capture-to-network buffer, and local WAV fallback on loss.
Gemini Live uses a stateful WebSocket connection; merely sending partial WAV files
to the existing batch endpoint does not enable Live processing.
Reference: https://aistudio.google.com/docs/live-api
