# recipe.sh: Установить корневые сертификаты Mozilla
# Copyright (c) 2021-2026 Елчинян Арен Артурович
# архитектура x86_64, ABI synapse-x86_64-v1
# Подсистема: сборка пакетов
# статус доступа: общедоступный

checksum=$(jq -er '.sha256' "$port/port.json")
printf '%s  %s\n' "$checksum" "$port/cacert-2026-12-03.pem" | sha256sum --check --status

copy "$port/cacert-2026-12-03.pem" "etc/ssl/certs/ca-certificates.crt"
copy "$port/MPL-2.0.txt" "usr/share/licenses/ca-certificates/MPL-2.0.txt"
