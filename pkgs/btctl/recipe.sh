# recipe.sh: сборка утилиты управления Bluetooth
# Автор: Елчинян Арен Артурович, 2026
# Архитектура: x86_64, ABI: пакет SynapseOS
# Описание: Упаковка /bin/btctl и службы применения настроек
# Подсистема: Bluetooth
# Первое изменение: 23.11.2026, последнее изменение: 23.11.2026
# Доступ: общедоступный

make -C "$SDK/apps/apps/btctl"
copy "$SDK/apps/apps/apps-bin/btctl" bin/btctl
copy "$port/files/bt-auto" usr/libexec/bt-auto
mkdir -p "$payload/etc/services"
printf '%s\n' 'exec /bin/bash /usr/libexec/bt-auto' > "$payload/etc/services/bluetooth"
chmod 700 "$payload/etc/services/bluetooth"
chmod 755 "$payload/usr/libexec/bt-auto"

# Нужны только пары SFI/DDC контроллеров с Intel Read Version TLV.
# Готовим файлы при сборке пакета, в госте сеть для включения не нужна.
archive="$work/downloads/firmware-iwlwifi_20250410-2_all.deb"
fetch "https://deb.debian.org/debian/pool/non-free-firmware/f/firmware-nonfree/${archive##*/}" \
    ec0e18c0214abb1402b244c41e8f6769ffb3f4d75486536c007c5bef95f08cf5 "$archive"
firmware="$work/firmware-20250410-2"
dpkg-deb -x "$archive" "$firmware"
for sfi in "$firmware"/usr/lib/firmware/intel/ibt-????-????.sfi; do
    for file in "$sfi" "${sfi%.sfi}.ddc"; do
        copy "$file" "lib/firmware/intel/${file##*/}"
    done
done
copy "$firmware/usr/share/doc/firmware-iwlwifi/copyright" usr/share/doc/firmware-iwlwifi/copyright
