/*
    Compatibility.java: Совместимость официального клиента Mindustry с SynapseOS
    Автор: Елчинян Арен Артурович 2026
    Архитектура: x86_64, ABI: Java Instrumentation и JNI musl

    Описание: Настройки клиента и исправления загрузки его библиотек
    Подсистема: пользовательская Java
    Первое изменение: 17.10.2026
    Последнее изменение: 27.11.2026
*/
package synapse;

import java.io.InputStream;
import java.lang.instrument.ClassFileTransformer;
import java.lang.instrument.Instrumentation;
import java.nio.file.Files;
import java.nio.file.Path;
import java.security.MessageDigest;
import java.security.ProtectionDomain;
import java.util.HashMap;
import java.util.HexFormat;
import java.util.Map;
import java.util.jar.JarFile;

public final class Compatibility {
	// Эти классы определяют интерфейс замен Net/SharedLibraryLoader и native SDL.
	// Сравнение их байтов допускает новые релизы с тем же интерфейсом без списка версий.
	private static final Map<String, String> COMPATIBLE_CLASSES = Map.of(
	    "mindustry/net/Net.class", "a8aa421af63896ddf005d340225d1f8703f1b7389c49e070fb1636f908ddf1ca",
	    "arc/util/SharedLibraryLoader.class", "68370af470a5276d404371390393e5cb937e4d9545a13ddaaca9c92a74cf6c00",
	    "mindustry/desktop/DesktopLauncher.class", "55cadaa9b3af96e3eeed918d10879aea1d51eda633424be7b598f1b5e13424a1",
	    "arc/backend/sdl/jni/SDLGL.class", "cde002fcd9d4e7a9d312242e440baa0c5d53ee886c32c28539eed6f5b9e57bb3",
	    "arc/backend/sdl/jni/SDL.class", "d082789db7c70fbb04c4dbde060925b54096614a9efe53de99e93a9e2bd65086");
	private static final String NATIVES = Boolean.getBoolean("synapse.mindustry.nvidia")
	    ? Path.of(System.getProperty("java.home")).resolveSibling("synapse-natives.jar").toString()
	    : "/usr/share/games/mindustry/synapse-natives.jar";

	// Не создавать экземпляры служебного класса
	private Compatibility( ) {}

	// Проверять Main-Class, присутствие классов игры в чужом JAR недостаточно
	private static boolean isClient(String filename) {
		if (filename == null) {
			return false;
		}
		try (JarFile jar = new JarFile(filename)) {
			return jar.getManifest( ) != null &&
			    "mindustry.desktop.DesktopLauncher".equals(
			        jar.getManifest( ).getMainAttributes( ).getValue("Main-Class"));
		} catch (Exception exception) {
			return false;
		}
	}

	// Подключать исправления только к клиенту с совместимыми классами
	public static void premain(String filename, Instrumentation instrumentation) {
		if (!isClient(filename)) {
			return;
		}
		try {
			try (JarFile client = new JarFile(filename)) {
				for (var item : COMPATIBLE_CLASSES.entrySet( )) {
					var entry = client.getJarEntry(item.getKey( ));
					if (entry == null) {
						throw new IllegalArgumentException("Mindustry client ABI has changed: " + item.getKey( ));
					}
					MessageDigest digest = MessageDigest.getInstance("SHA-256");
					try (InputStream input = client.getInputStream(entry)) {
						byte[] buffer = new byte[32768];
						int count;
						while ((count = input.read(buffer)) != -1) {
							digest.update(buffer, 0, count);
						}
					}
					if (!item.getValue( ).equals(HexFormat.of( ).formatHex(digest.digest( )))) {
						throw new IllegalArgumentException("Mindustry client ABI has changed: " + item.getKey( ));
					}
				}
			}
			if (!Files.isReadable(Path.of(NATIVES))) {
				throw new IllegalStateException("mindustry-desktop native libraries are missing");
			}
			Map<String, byte[]> replacements = new HashMap<>( );
			Path self = Path.of(Compatibility.class.getProtectionDomain( )
			                        .getCodeSource( )
			                        .getLocation( )
			                        .toURI( ));
			try (JarFile jar = new JarFile(self.toFile( ))) {
				var entries = jar.entries( );
				while (entries.hasMoreElements( )) {
					var entry = entries.nextElement( );
					String name = entry.getName( );
					if (name.startsWith("compat/") && name.endsWith(".class")) {
						try (InputStream input = jar.getInputStream(entry)) {
							replacements.put(name.substring(7, name.length( ) - 6),
							                 input.readAllBytes( ));
						}
					}
				}
			}
			if (!replacements.containsKey("arc/util/SharedLibraryLoader") ||
			    !replacements.containsKey("mindustry/net/Net")) {
				throw new IllegalStateException("Synapse Java compatibility module is incomplete");
			}
			instrumentation.addTransformer(new ClassFileTransformer( ) {
				// Исходные байты остальных классов остаются без изменений
				@Override
				public byte[] transform(ClassLoader loader, String name, Class<?> type,
				                        ProtectionDomain domain, byte[] bytes) {
					return name == null ? null : replacements.get(name);
				}
			});
			// Свойство выбирает Linux ABI для клиента, имя ОС и остальных JVM не меняется
			System.setProperty("os.name", "Linux");
			System.setProperty("SDL2_STATIC", "true");
			System.setProperty("nodiscord", "true");
			System.setProperty("synapse.mindustry.natives", NATIVES);
			if (System.getProperty("java.nio.channels.spi.SelectorProvider") == null) {
				System.setProperty("java.nio.channels.spi.SelectorProvider",
				                   "sun.nio.ch.PollSelectorProvider");
			}
		} catch (Exception exception) {
			System.err.println("SynapseOS Mindustry: " + exception.getMessage( ));
			System.exit(1);
		}
	}
}
