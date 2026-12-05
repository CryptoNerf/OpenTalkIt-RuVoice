Первый выпуск **OpenTalkIt+RuVoice** — ретро-синтезатора речи в духе Microsoft Talk It!, который теперь говорит по-русски. Те же 20 голосов и эффекты, что для английского и испанского.

Основан на [OpenTalkIt](https://github.com/glebasos/OpenTalkIt) от glebasos (версия 1.2.1 и следующие изменения, коммит 17b900c).

## Скачать

| Система | Файл |
|---|---|
| Windows 10/11 x64 | `OpenTalkIt-RuVoice-windows-x64.zip` |
| macOS 12+ на Apple Silicon (M1 и новее) | `OpenTalkIt-RuVoice-macos-arm64.zip` |
| Linux x64 | `OpenTalkIt-RuVoice-linux-x64.zip` |

Устанавливать ничего не нужно: .NET и оригинальные файлы Talk It! уже не требуются.

- **Windows:** распакуйте папку целиком и запустите `OpenTalkIt.exe`. Если SmartScreen предупредит, нажмите «Подробнее», затем «Выполнить в любом случае».
- **macOS:** перенесите `OpenTalkIt+RuVoice.app` в «Программы». Программа не подписана сертификатом Apple: при первом запуске разрешите её в «Системные настройки» → «Конфиденциальность и безопасность» → «Всё равно открыть».
- **Linux:** распакуйте папку и запустите `./OpenTalkIt`. Для воспроизведения нужен `paplay` или `aplay`; экспорт в WAV работает без них.

## Что умеет русская озвучка

- **Ударения** из словаря на 930 000 словоформ (Викисловарь), с буквой ё и 20 000 омографов. Незнакомые слова получают ударение по модели окончаний (80% верно на проверке).
- **Омографы по контексту:** «из руки́» / «на ру́ки», «центр го́рода» / «новые города́».
- **Числа с согласованием:** «2 книги», «в 1996 году», «12 апреля», «10:30», «3,5%», «$500», «-5 градусов».
- **Русская фонетика:** редукция гласных, мягкие согласные, оглушение и озвончение, предлоги и частицы читаются слитно.
- Работают все эффекты: высота, скорость, пение, монотон, шёпот, придыхание; экспорт в WAV.

Ударение можно поставить вручную: `з+амок` или `замо́к`.

## Известные ограничения

- Слышен английский акцент: русские звуки собраны из английского набора фонем движка.
- Глаголы-омографы (сто́ит / стои́т) читаются в самом частом варианте.
- Иностранные имена иногда получают неверное ударение.
- Нет римских цифр, сокращений («т. е.», «г.») и слова «полтора».
- Сборки для Android, веба и macOS на Intel пока нет.

Нашли неправильное ударение? [Сообщите](https://github.com/CryptoNerf/OpenTalkIt-RuVoice/issues/new?template=wrong-stress.yml): исправления попадают в словарь следующей версии.

---

**English.** First release of OpenTalkIt+RuVoice: OpenTalkIt by glebasos with a Russian voice, spoken by the same SoftVoice engine and voices. Download the zip for your system, extract the whole folder and run it; the macOS app is not signed with an Apple certificate, so allow it under System Settings → Privacy & Security.

Stress dictionaries adapted from [Wiktionary](https://en.wiktionary.org/) via [kaikki.org](https://kaikki.org/), CC BY-SA 4.0.
