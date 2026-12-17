# recipe.sh: транспорт резервных копий, SynapseOS, Linux ABI amd64
# Автор: Елчинян Арен Артурович, 17.12.2026, общедоступный
test "$TARGET_ARCH" = x86_64
prepare
copy "$source/rclone" bin/rclone
chmod 755 "$payload/bin/rclone"
copy "$source/README.txt" usr/share/doc/rclone/README.txt
