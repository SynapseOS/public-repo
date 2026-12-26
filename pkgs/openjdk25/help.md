# OpenJDK 25

Если ядро предоставляет IPv6 dual-stack для TCP и UDP, Java использует стандартные
настройки сети JVM. На других ядрах запуск добавляет `-Djava.net.preferIPv4Stack=true`
для совместимости. Явное свойство `java.net.preferIPv4Stack` всегда имеет приоритет.

Пакет `openjdk25` содержит JDK Amazon Corretto 25.0.5.1+2 LTS для x86_64 и musl.
После установки командой `setup install openjdk25` доступны `java25`, `javac25`, `jar25` и `jlink25`.
Остальные консольные инструменты и заголовки JNI находятся в `/usr/lib/jvm/java-25-openjdk`.
В этом же каталоге лежат сертификаты Corretto, сведения о сборке и лицензии модулей.

Пример файла `Hello.java`

```java
public class Hello {
    public static void main(String[] args) {
        System.out.println("Hello SynapseOS " + Runtime.version().feature());
    }
}
```

```sh
javac25 --release 25 Hello.java
java25 -cp . Hello
jar25 --create --file hello.jar --main-class Hello Hello.class
java25 -jar hello.jar
```

Создание отдельного runtime с модулем `java.base`

```sh
jlink25 --add-modules java.base --output runtime25
runtime25/bin/java -version
```

Для сборки образов в JDK включены JMOD. В модуле `java.base` поставляется zlib для автономного запуска.
Для уменьшения пакета исключены исходники, страницы руководства и образы CDS.
Для AWT и Swing пакет содержит библиотеки X11, шрифтов и ALSA. Окна работают в сеансе
XWayland. Для игр с LWJGL нужны Mesa/OpenGL и графические библиотеки самой игры.
Профилировщик async-profiler в пакет не включён.
Команда `java` и пакет `openjdk-current` сохраняют выбранную ранее версию Java 21.
Пакеты `openjdk25` и `openjdk27` устанавливаются независимо и не заменяют команды друг друга.
