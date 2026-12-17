# BeatSling · macOS Apple Silicon

1. Распакуйте ZIP и закройте FL Studio или Ableton Live.
2. Откройте **Install BeatSling.command**. В Терминале выберите, разрешить
   ли скачивание официального yt-dlp 2026.12.12 с GitHub (около 38 МБ).
   Для согласия введите `y`; Enter без ответа отменяет установку.
3. Только после проверки файла скрипт устанавливает VST3 в
   `~/Library/Audio/Plug-Ins/VST3/BeatSling.vst3`. Перезапустите DAW,
   обновите список плагинов и найдите **BeatSling**.

Загрузчик не вложен в поставку. Установщик скачивает фиксированный файл
`yt-dlp_macos` из официального релиза, проверяет размер, SHA-256 и подпись,
а затем переносит тот же файл, не меняя подпись. Так как VST3 собран с
локальной подписью, это не означает, что весь пакет подписан Developer ID
или нотариально заверен. Не отключайте системные проверки, если macOS
не разрешает открыть скачанный пакет.

**Save to…** меняет папку только для новых загрузок. Для переноса проекта
вместе с битом используйте
[File → Collect All and Save](https://help.ableton.com/hc/en-us/articles/209775645-Collect-All-and-Save)
в Ableton Live или
[File → Export → Zipped loop package](https://support.image-line.com/action/knowledgebase?ans=811)
в FL Studio. Сам плагин в проект не копируется.

Удаление: закройте DAW и откройте **Support/Uninstall.command**. Плагин
будет убран из папки VST3. Загруженные аудиофайлы останутся на месте.

## Компоненты

- BeatSling и JUCE: соответствующие исходники в `source.zip`.
- FFmpeg 8.1.4 и LAME 4.1: соответствующие исходники, сборочный рецепт и
  лицензии в соседнем ZIP с окончанием `Mac-Apple-Silicon-source.zip`.
- QuickJS-NG 0.18.0: лицензия в `tools/licenses/quickjs.txt`;
  [исходники](https://github.com/quickjs-ng/quickjs/tree/v0.18.0).
- yt-dlp 2026.12.12: не поставляется в этом ZIP;
  [официальный релиз и лицензии](https://github.com/yt-dlp/yt-dlp/releases/tag/2026.12.12).
