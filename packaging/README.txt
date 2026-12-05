OpenTalkIt+RuVoice @VERSION@

Ретро-синтезатор речи в духе Microsoft Talk It! с русской озвучкой.
Английский, испанский и русский языки включены. Ничего устанавливать
не нужно: ни .NET, ни оригинальные DLL Talk It! не требуются.

Windows: распакуйте папку целиком и запустите OpenTalkIt.exe.
  Если появится окно SmartScreen, нажмите «Подробнее», затем
  «Выполнить в любом случае».

macOS: перенесите OpenTalkIt+RuVoice.app в папку «Программы».
  Программа не подписана сертификатом Apple, поэтому при первом
  запуске macOS её заблокирует. Откройте «Системные настройки» →
  «Конфиденциальность и безопасность» и нажмите «Всё равно открыть».
  Или выполните в Терминале:
    xattr -dr com.apple.quarantine "/Applications/OpenTalkIt+RuVoice.app"

Linux: распакуйте папку целиком и запустите ./OpenTalkIt.
  Для воспроизведения нужен paplay (pulseaudio-utils) или aplay
  (alsa-utils); экспорт в WAV работает и без них.

На Windows и Linux папка native должна лежать рядом с программой:
в ней движок речи.

Ударение можно поставить вручную: «+» перед ударной гласной (з+амок)
или знак ударения после неё (замо́к).

Проект и сообщения об ошибках: https://github.com/CryptoNerf/OpenTalkIt-RuVoice
Основан на OpenTalkIt от glebasos: https://github.com/glebasos/OpenTalkIt
Словари ударений переработаны из Викисловаря (CC BY-SA 4.0);
подробности на странице проекта.

----------------------------------------------------------------------

OpenTalkIt+RuVoice: the retro Microsoft Talk It!-style speech
synthesizer, with a Russian voice. English, Spanish and Russian are
included. No original Talk It! DLLs or .NET installation is required.

Windows: extract the entire folder and run OpenTalkIt.exe.
macOS: move OpenTalkIt+RuVoice.app to Applications. It is not signed
  with an Apple certificate: allow it in System Settings → Privacy &
  Security → Open Anyway, or run
    xattr -dr com.apple.quarantine "/Applications/OpenTalkIt+RuVoice.app"
Linux: extract the entire folder and run ./OpenTalkIt. Playback
  requires paplay (pulseaudio-utils) or aplay (alsa-utils); WAV export
  needs neither.

On Windows and Linux, keep the native folder next to the application:
it holds the libtispeech speech library.

Based on OpenTalkIt by glebasos: https://github.com/glebasos/OpenTalkIt
Stress dictionaries adapted from Wiktionary, CC BY-SA 4.0.
