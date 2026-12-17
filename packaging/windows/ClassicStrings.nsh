; Use Windows UI language when supported; English is the fallback.
LoadLanguageFile "${NSISDIR}\Contrib\Language files\English.nlf"
LoadLanguageFile "${NSISDIR}\Contrib\Language files\Russian.nlf"

!macro Copy key english russian
  LangString ${key} ${LANG_ENGLISH} "${english}"
  LangString ${key} ${LANG_RUSSIAN} "${russian}"
!macroend

!insertmacro Copy directoryText "Keep this folder for FL Studio and Ableton Live, or choose another." "Оставьте эту папку для FL Studio и Ableton Live или выберите другую."
!insertmacro Copy warning "FL Studio won't scan this folder. In Ableton Live, set this as your VST3 Plug-In Custom Folder.$\r$\n$\r$\nInstall here?" "FL Studio не увидит эту папку. В Ableton Live выберите её в VST3 Plug-In Custom Folder.$\r$\n$\r$\nУстановить сюда?"
!insertmacro Copy scan "Installed. Rescan VST3 and find BeatSling." "Готово. Пересканируйте VST3 и найдите BeatSling."
!insertmacro Copy removed "Plug-in removed." "Плагин удалён."
!insertmacro Copy platform "${PRODUCT} requires 64-bit Windows." "Для ${PRODUCT} нужна 64-разрядная Windows."
!insertmacro Copy duplicate "${PRODUCT} is already installed in $0. Uninstall it first to change folders." "${PRODUCT} уже установлен в $0. Чтобы сменить папку, сначала удалите плагин."
!insertmacro Copy writeError "Could not finish installing. Close your DAW and check that you have access to the chosen folder." "Не удалось завершить установку. Закройте DAW и проверьте доступ к выбранной папке."
!insertmacro Copy deleteError "Close the DAW that is using ${PRODUCT} and try uninstalling again." "Закройте DAW, в которой открыт ${PRODUCT}, и повторите удаление."

!ifdef ONLINE_FETCHER
!insertmacro Copy helperConsent "BeatSling needs the official yt-dlp downloader for importing audio links. Setup will download and verify yt-dlp 2026.12.06 (23.6 MB) from GitHub before installing. Internet access required.$\r$\n$\r$\nDownload it and continue?" "Для импорта аудио по ссылке нужен официальный yt-dlp. Перед установкой мастер скачает с GitHub и проверит yt-dlp 2026.12.06 (23,6 МБ). Нужен интернет.$\r$\n$\r$\nСкачать и продолжить?"
!insertmacro Copy helperDownloading "Downloading and verifying official yt-dlp…" "Загрузка и проверка официального yt-dlp…"
!insertmacro Copy helperFailed "Could not download or verify the pinned yt-dlp release from GitHub. No plug-in files were changed. Check your connection and try again." "Не удалось скачать или проверить нужную версию yt-dlp с GitHub. Файлы плагина не изменены. Проверьте подключение и повторите установку."
!endif
