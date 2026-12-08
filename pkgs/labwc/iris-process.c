// The musl loader has read LD_LIBRARY_PATH and LD_PRELOAD before constructors run.
// Keep the compositor's private driver search path out of DBus and client processes.
#include <stdlib.h>
#include <unistd.h>

__attribute__((constructor)) static void restore_client_environment(void) {
    if (setenv("LD_LIBRARY_PATH", "/usr/lib/labwc/runtime:/usr/lib/weston/runtime:/usr/lib", 1) ||
        unsetenv("LD_PRELOAD")) _exit(126);
}
