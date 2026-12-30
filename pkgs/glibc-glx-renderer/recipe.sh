# Утилита запускается только через glibc-graphics и не заменяет libGL системы.
[[ $TARGET_ARCH == x86_64 ]]
gcc -std=c11 -O2 -Wall -Wextra -Werror "$port/glx-renderer.c" -o "$work/glx-renderer" -lGL -lX11
readelf -lW "$work/glx-renderer" | grep -F '/lib64/ld-linux-x86-64.so.2'
copy "$work/glx-renderer" usr/libexec/labwc/glx-renderer
