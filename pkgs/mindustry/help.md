# Mindustry v160.8

Пакет содержит сервер и клиент из официального релиза v160.8 как запасной вариант
для запуска без сети. При первом запуске команды получают актуальный релиз через
GitHub API, проверяют SHA-256 из ответа и сохраняют JAR в каталоге данных.
В графическом сеансе загрузка JAR показывает отдельное окно с ходом загрузки.
Без графического сеанса прогресс остаётся в терминале.
Файлы игры: `/usr/share/games/mindustry/server-release.jar` и
`/usr/share/games/mindustry/Mindustry.jar`. Общий каталог игр -
`/usr/share/games`.

Установка: `setup install mindustry`. Зависимости - `openjdk-current`, `lua` и `curl`.
Сервер можно запускать напрямую через `java -jar` (команда ниже), клиент - `mindustry`.
В cloud используйте `mindustry-server` или `java -jar server-release.jar`.
`Mindustry.jar` содержит графический клиент. С установленным `mindustry-desktop`
его можно запускать обычной командой `java -jar Mindustry.jar`, включая копию
с другим именем или путём с пробелами. Системная Java автоматически подключает
совместимость для официальных JAR v160.7 и v160.8, сами JAR остаются неизменными.
Обновляйте пакеты `openjdk` и `mindustry-desktop` вместе.
Команда `mindustry` также доступна. В cloud графические пакеты не предустановлены.
Аргументы передаются игре. Для сети launcher выбирает poll selector JDK. Команды сервера: `help`, `host`, `status`, `exit`.

`mindustry --list-versions` показывает стабильные релизы GitHub. Команда
`mindustry --version v160.7` загружает и закрепляет выбранный клиент. Для сервера
доступны `mindustry-server --list-versions` и `mindustry-server --version v160.7`.
`--update` выбирает последний стабильный релиз заново. Модуль Desktop при запуске
проверяет совместимость ключевых классов клиента с установленными библиотеками.
Если они изменились, клиент сообщит об этом; можно выбрать прежний релиз.
Повторный запуск
использует проверенный JAR из `versions/<версия>/` без обращения к GitHub.
Если GitHub недоступен при первом запуске, используется встроенный v160.8.
Параметры игры с такими же именами передавайте после `--`.

Рабочие каталоги сервера и клиента: `/var/lib/mindustry/server` и
`/var/lib/mindustry/client`. Они создаются при запуске и не входят в пакет:
обновление JAR не заменяет карты, настройки, моды и сохранения. Выбор версии
записывается в `selected-version` внутри соответствующего каталога данных.
Свой каталог можно задать переменной `MINDUSTRY_DATA_DIR` с абсолютным путём.
Для графического клиента установите `mindustry-desktop` в desktop или extended:
он добавляет Mesa/OpenGL, SDL и звуковой модуль. Запуск - `mindustry` после
закрытия рабочего стола; подробности в [инструкции OpenGL](opengl.md).

## Команды запуска текущего стенда

В установленной SynapseOS:

```sh
setup install mindustry
mkdir -p /var/lib/mindustry/server
cd /var/lib/mindustry/server
java -Djava.nio.channels.spi.SelectorProvider=sun.nio.ch.PollSelectorProvider \
  -Djava.awt.headless=true -Xms32m -Xmx512m \
  -jar /usr/share/games/mindustry/server-release.jar \
  "config antiSpam true,config strict true,config messageRateLimit 1,config autosave true,config autosaveSpacing 60,host Fork"
```

`status` показывает состояние, `save 1` сохраняет игру, `exit` завершает сервер.

