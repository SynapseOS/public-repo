# Firefox в сеансе Wayland

Ручной тест Linux ABI x86_64 в одноразовой ВМ SynapseOS Desktop. Сценарий
не устанавливает пакеты, не меняет системные библиотеки и не принимает
условия Mozilla. Для теста используйте отдельную учётную запись в госте.

## Подготовка на Linux x86_64

Нужны Bash, GCC, GNU Make, binutils, NASM, tar, xz и coreutils. Скачайте
[Firefox 162.0.2 ru](https://archive.mozilla.org/pub/firefox/releases/162.0.2/linux-x86_64/ru/firefox-162.0.2.tar.xz)
и [FFmpeg 7.1.2](https://ffmpeg.org/releases/ffmpeg-7.1.2.tar.xz).
Версии закреплены для воспроизведения теста. Проверка SHA-256 выполняется
до распаковки. Укажите новый каталог.

    bash ci/firefox/build.sh firefox-162.0.2.tar.xz ffmpeg-7.1.2.tar.xz ff-test

Передайте в ВМ каталоги ff-test/firefox и ff-test/codecs и файл guest.sh.
Для теста можно подключить их только для чтения. Не добавляйте их в Git.
Условия поставщиков приведены в [политике Mozilla](https://www.mozilla.org/en-US/foundation/trademarks/distribution-policy/)
и [документации FFmpeg](https://ffmpeg.org/legal.html). Сборка использует
динамические библиотеки без включения GPL и nonfree. Скрипт сохраняет
лицензию LGPL 2.1 рядом с библиотеками и исходники в каталоге сборки.

## Проверка на Desktop

Требуется ядро с поддержкой пространств имён, фильтров вызовов и memfd
после chroot. В госте должен работать загрузчик glibc по пути
/lib64/ld-linux-x86-64.so.2 из той же сборки, что и lib/libc.so.6.
При несовпадении возможна ошибка GLIBC_PRIVATE. Подготовьте каталог совместимых
с glibc библиотек. В примере это /mnt/runtime со следующими подкаталогами.

* lib и graphics содержат glibc и графические библиотеки glibc-graphics.
* compat содержит GTK 3 и его зависимости для glibc.
* extra содержит libX11-xcb.so.1, libpcre2-8.so.0 и libselinux.so.1.
* etc/fonts и share содержат настройки Fontconfig, схемы GLib и MIME.

Эти файлы в сборку кодеков не входят. Не подмешивайте библиотеки musl.
Откройте терминал рабочего стола от обычного пользователя и выполните

    bash guest.sh /mnt/firefox /mnt/runtime /mnt/codecs \
      https://synapseos.ru/ 'https://synapseos.ru/benchmarks?date=2026-10-21'

Проверьте заголовок и изображения на главной. На второй вкладке найдите
«Видео бенчмарков», раскройте TCP и запустите первое видео. На отметках
2 и 5 секунд сравните число строк в таблице внутри кадра. На 8 секунде
воспроизведение должно завершиться. Видео не содержит звуковой дорожки.
Закройте обе вкладки и проверьте код возврата командой echo $?. Ожидается 0.
Профиль остаётся в домашнем каталоге тестового пользователя до удаления ВМ.
