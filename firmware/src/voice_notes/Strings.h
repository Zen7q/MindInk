#pragma once
namespace mindos::text {
inline constexpr char DETAILS[] = "Докладніше";
inline constexpr char CLOSE[] = "Закрити";
inline constexpr char FIRMWARE_BASE[] = "Основа прошивки";
inline constexpr char BOARD_NAME[] = "Waveshare ESP32-S3 · 3.97″ · 800 × 480";
inline constexpr char MEMORY_FORMAT[] = "RAM %u КБ · PSRAM %u КБ · %s";
inline constexpr char GITHUB_TITLE[] = "GitHub";
inline constexpr char BLOG_TITLE[] = "Блог";
inline constexpr char ABOUT_HINT[] = "OK — докладніше · Back — назад";
inline constexpr char ABOUT[] = "Про пристрій";
inline constexpr char FOLLOW_GITHUB[] = "Follow me on GitHub";
inline constexpr char FOLLOW_BLOG[] = "Follow me on my blog";
inline constexpr char GITHUB_CAPTION[] = "Zen7q/Mindink";
inline constexpr char BLOG_CAPTION[] = "blog.a-binio.dev";
inline constexpr char UPSTREAM_CREDIT[] =
    "Based on CrossPoint Reader a585ccbb9cbb6d2c54e8275fc004e70c19210da5 by the CrossPoint Reader contributors, MIT "
    "licence. Thank you!";
inline constexpr char HOME_NOTES[] = "Notes";
inline constexpr char HOME_ABOUT[] = "About";
inline constexpr char ABOUT_AUTHOR[] = "Андрій · by BinioDev";
inline constexpr char NOTES[] = "Нотатки";
inline constexpr char RECORDING[] = "Слухаю";
inline constexpr char PROCESSING[] = "Обробляю…";
inline constexpr char WAITING_TIMEOUT[] = "Немає відповіді. Запис збережено. Можна повторити пізніше.";
inline constexpr char STICK_HINT[] = "Стик: вгору/вниз · натиск — дії · утримання — назад";
inline constexpr char CONNECTING[] = "З'єднуюся із сервером…";
inline constexpr char RETRYING[] = "Немає відповіді. Повторюю з'єднання…";
inline constexpr char PAGE_LABEL[] = "Сторінка ";
inline constexpr char BODY_MEMORY_ERROR[] = "Недостатньо пам’яті для повного тексту";
inline constexpr char BOOK_LABEL[] = "Книга";
inline constexpr char OPEN_BOOK[] = "Відкрити сторінку книги";
inline constexpr char BOOK_MISSING[] = "Файл книги недоступний";
inline constexpr char EMPTY_NOTES[] = "Утримуй PWR, щоб записати першу нотатку";
inline constexpr char OFFLINE[] = "Збережено, відправлю пізніше";
inline constexpr char ACCEPTED[] = "Прийнято, обробляється";
inline constexpr char LOW_BATTERY[] = "Низький заряд батареї";
inline constexpr char AUDIO_ERROR[] = "Не вдалося записати. Перевірте SD та мікрофон.";
inline constexpr char POWER_ERROR[] = "PWR недоступний: перевірте PMIC";
inline constexpr char VOICE_SETTINGS[] = "Голосові нотатки";
inline constexpr char POWER_OFF[] = "Повністю вимкнути";
inline constexpr char CONFIRM_OFF[] = "Вимкнути живлення? OK — так, Back — скасувати";
inline constexpr char SENT[] = "Надіслано";
inline constexpr char ANSWERED[] = "Відповідь";
inline constexpr char FAILED[] = "Помилка";
inline constexpr char FAILED_ACTIONS[] = "Помилка. OK — дії: повторити або видалити.";
inline constexpr char DISCARDED[] = "Випадкове натискання — запис не збережено";
inline constexpr char DELETE_CONFIRM[] = "Видалити цей локальний запис? OK — так";
inline constexpr char RESULT_HINT[] = "UP/DOWN — текст · OK — дії · Back — назад";
inline constexpr const char* ACTIONS[] = {"Перегляд", "Повторити", "Видалити локально"};
inline constexpr const char* SETTINGS_LABELS[] = {
    "Зв'язок",      "Час результату (с)",   "Запис до (с)", "Підсилення мікрофона",
    "Гучність ADC", "Мінімум батареї (мВ)", "Мова",         ""};
inline constexpr const char* TRANSPORT_NAMES[] = {"Wi-Fi", "Модем", "Авто"};
}  // namespace mindos::text
