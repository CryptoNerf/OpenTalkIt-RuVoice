# OpenTalkIt+RuVoice

**OpenTalkIt с русской озвучкой.** Ретро-синтезатор речи в духе Microsoft Talk It! 1990-х годов: те же 20 голосов, те же эффекты (пение, шёпот, придыхание), и теперь он читает русский текст.

Проект основан на [OpenTalkIt](https://github.com/glebasos/OpenTalkIt) от [glebasos](https://github.com/glebasos), открытой реконструкции Talk It! на портативном движке [TalkIt_OSS](https://github.com/glebasos/TalkIt_OSS). Русская часть, TiSpeech.Russian, превращает русский текст в фонемы, а произносит их тот же движок теми же голосами.

*English: OpenTalkIt with a Russian voice. Russian text goes through a managed front end (stress, pronunciation, numbers) and is spoken by the same SoftVoice engine and voices as English and Spanish.*

## Что умеет русская озвучка

- **Ударения** берутся из словаря примерно на 930 000 словоформ (из Викисловаря). В нём есть буква ё и около 20 000 омографов. Ударение в незнакомых словах угадывает модель по окончаниям; на проверке она права в 80% случаев.
- **Омографы по контексту.** Например, «из руки́» и «на ру́ки», «центр го́рода» и «новые города́».
- **Числа читаются с согласованием.** «2 книги» → «две книги», «в 1996 году» → «в тысяча девятьсот девяносто шестом году», «5 мая», «10:30», «3,5%», «$500», «-5 градусов».
- **Русская фонетика:** редукция гласных, мягкие согласные, оглушение и озвончение, предлоги и частицы читаются слитно со словом.
- Работают все эффекты оригинала: высота, скорость, пение, монотон, шёпот, придыхание.

### Как поправить ударение

Поставьте `+` перед ударной гласной или знак ударения после неё: `з+амок` / `замо́к`. Буква `ё` всегда ударная.

### Известные ограничения

- Слышен английский акцент: русские звуки собраны из английского набора фонем движка.
- Глаголы-омографы (сто́ит / стои́т) читаются в самом частом варианте.
- Иностранные имена и редкие заимствования иногда получают неверное ударение.
- Нет римских цифр, сокращений («т. е.», «г.») и слова «полтора».

Нашли неправильное ударение? Откройте issue и укажите слово, фразу и правильный вариант.

## Сборка из исходников

Нужны .NET 10 SDK, CMake и компилятор C. Оригинальные DLL Talk It! и Python не нужны.

```sh
git clone https://github.com/<ваш-аккаунт>/OpenTalkIt-RuVoice.git
cd OpenTalkIt-RuVoice
dotnet run --project OpenTalkIt/OpenTalkIt.csproj
```

Тесты:

```sh
dotnet test TiSpeech.Russian/tests/TiSpeech.Russian.Tests
dotnet test OpenTalkIt/tests/OpenTalkIt.Tests
```

Консольная утилита для экспериментов: `dotnet run --project TiSpeech.Russian/tools/RuSay -- "Привет, мир!" out.wav`.

## Устройство репозитория

| Папка | Что это | Откуда |
|---|---|---|
| `OpenTalkIt/` | Приложение (Avalonia) | [glebasos/OpenTalkIt](https://github.com/glebasos/OpenTalkIt) + подключение русского языка |
| `TiSpeech/` | Привязки к движку и интерфейсы | [glebasos/TiSpeech](https://github.com/glebasos/TiSpeech) + точка расширения для текстовых фронтендов |
| `TiSpeech.Russian/` | Русская озвучка: ударения, фонетика, числа | этот проект |
| `TalkIt_OSS/` | Движок SoftVoice на C и данные голосов | [glebasos/TalkIt_OSS](https://github.com/glebasos/TalkIt_OSS), без изменений |
| `TiSpeech.Client/`, `TiSpeech.Host/` | Запасной путь через оригинальную DLL под Windows | репозитории glebasos, без изменений |

Устройство русской части описано в [OpenTalkIt/docs/RUSSIAN_TTS_ARCHITECTURE.md](OpenTalkIt/docs/RUSSIAN_TTS_ARCHITECTURE.md).

### Обновления от автора оригинала

Компоненты glebasos вошли в репозиторий вместе с историей через `git subtree`. Чтобы забрать их свежие изменения, запустите:

```sh
scripts/sync-upstream.sh            # все компоненты
scripts/sync-upstream.sh TiSpeech   # один компонент
```

Конфликты могут возникнуть только в тех немногих файлах OpenTalkIt и TiSpeech, которые меняет этот проект.

## Авторы и лицензии

- **OpenTalkIt, TiSpeech, TalkIt_OSS, TiSpeech.Client, TiSpeech.Host**: [glebasos](https://github.com/glebasos), включены в том виде, в каком опубликованы автором. Данные голосов в TalkIt_OSS извлечены из оригинального движка SoftVoice; подробности в [TalkIt_OSS/data/README.md](TalkIt_OSS/data/README.md).
- **Код TiSpeech.Russian** распространяется под лицензией [MIT](TiSpeech.Russian/LICENSE).
- **Словари ударений** (`TiSpeech.Russian/Resources/*.dict`) переработаны из русских статей [английского Викисловаря](https://en.wiktionary.org/) и распространяются под [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). Данные извлечены инструментом [wiktextract](https://github.com/tatuylonen/wiktextract) из дампа [kaikki.org](https://kaikki.org/dictionary/Russian/). Подробности в [TiSpeech.Russian/Resources/README.md](TiSpeech.Russian/Resources/README.md).
