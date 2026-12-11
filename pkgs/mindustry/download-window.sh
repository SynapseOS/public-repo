#!/bin/bash
# Показывает загрузку Mindustry в терминальном окне Wayland.
printf 'Mindustry — загрузка %s\n\n' "${MINDUSTRY_DOWNLOAD_NAME:-файла}"
/bin/curl -fSL --progress-bar --proto '=https' --proto-redir '=https' \
    --max-time 180 --max-filesize "$MINDUSTRY_DOWNLOAD_LIMIT" \
    -H 'User-Agent: SynapseOS-Mindustry-Launcher' \
    -o "$MINDUSTRY_DOWNLOAD_TARGET" "$MINDUSTRY_DOWNLOAD_URL"
result=$?
if [ "$result" -eq 0 ]; then
    printf 'ok\n' > "$MINDUSTRY_DOWNLOAD_STATUS"
    printf '\nЗагрузка завершена.\n'
else
    printf 'error\n' > "$MINDUSTRY_DOWNLOAD_STATUS"
    printf '\nНе удалось загрузить файл (curl: %s).\n' "$result"
fi
exit "$result"
