#include <stdio.h>
#include <unistd.h>
#include <dlfcn.h>

#include "library.h"

static sin_integral_func *sin_integral_n;
static convect_func *convect_n;

int main() {
    const char *paths[] = {"./library1.so", "./library2.so"};

    int current = 0;
    void *library = NULL;

    const char msg[] =
        "0       - switch library\n"
        "1 a b e - integral sin(x)\n"
        "2 x     - number convect\n";

    write(STDOUT_FILENO, msg, sizeof(msg) - 1);

    char input[256];
    size_t position = 0;

    while (1) {
        if (library == NULL) {
            library = dlopen(paths[current], RTLD_LOCAL | RTLD_NOW);

            if (library == NULL) {
                const char msg[] = "error: library failed to load\n";
                write(STDERR_FILENO, msg, sizeof(msg) - 1);
                return 1;
            }

            sin_integral_n =
                (sin_integral_func *)dlsym(library, "sin_integral");

            if (sin_integral_n == NULL) {
                const char msg[] = "error: failed to find sin_integral\n";
                write(STDERR_FILENO, msg, sizeof(msg) - 1);
                dlclose(library);
                return 1;
            }

            convect_n = (convect_func *)dlsym(library, "convect");

            if (convect_n == NULL) {
                const char msg[] = "error: failed to find convect\n";
                write(STDERR_FILENO, msg, sizeof(msg) - 1);
                dlclose(library);
                return 1;
            }

            char buf[1024];
            int length = snprintf(buf, sizeof(buf), "Loaded: %s\n", paths[current]);
            if (length > 0 && (size_t)length < sizeof(buf)) {
                write(STDOUT_FILENO, buf, (size_t)length);
            }
        }

        char c;
        ssize_t count = read(STDIN_FILENO, &c, 1);

        if (count < 0) {
            const char msg[] = "error: read failed\n";
            write(STDERR_FILENO, msg, sizeof(msg) - 1);
            dlclose(library);
            return 1;
        }

        if (count == 0 && position == 0) { break; }

        if (count > 0 && c != '\n') {
            if (position + 1 >= sizeof(input)) {
                const char msg[] = "error: command is too long\n";
                write(STDERR_FILENO, msg, sizeof(msg) - 1);
                dlclose(library);
                return 1;
            }

            input[position++] = c;
            continue;
        }

        input[position] = '\0';
        position = 0;

        int command;

        if (sscanf(input, "%d", &command) != 1) { continue; }

        if (command == 0) {
            char extra;

            if (sscanf(input, "%d %c", &command, &extra) != 1) {
                const char msg[] = "Usage: 0\n";
                write(STDERR_FILENO, msg, sizeof(msg) - 1);
                continue;
            }

            dlclose(library);
            library = NULL;

            current = 1 - current;
        } else if (command == 1) {
            float a, b, e;
            char extra;

            if (sscanf(input, "%d %f %f %f %c", &command, &a, &b, &e, &extra) != 4) {
                const char msg[] = "Usage: 1 a b e\n";
                write(STDERR_FILENO, msg, sizeof(msg) - 1);
                continue;
            }

            const float result = sin_integral_n(a, b, e);

            char buf[1024];
            int length = snprintf(buf, sizeof(buf), "Integral: %.8f\n", (double)result);

            if (length > 0 && (size_t)length < sizeof(buf)) {
                write(STDOUT_FILENO, buf, (size_t)length);
            }
        } else if (command == 2) {
            int x;
            char extra;

            if (sscanf(input, "%d %d %c", &command, &x, &extra) != 2) {
                const char msg[] = "Usage: 2 x\n";
                write(STDERR_FILENO, msg, sizeof(msg) - 1);
                continue;
            }

            char *result = convect_n(x);

            char buf[1024];
            int length = snprintf(buf, sizeof(buf), "Result: %s\n", result);

            if (length > 0 && (size_t)length < sizeof(buf)) {
                write(STDOUT_FILENO, buf, (size_t)length);
            }
        } else {
            const char msg[] = "Unknown command\n";
            write(STDERR_FILENO, msg, sizeof(msg) - 1);
        }
    }

    if (library != NULL) { dlclose(library); }
    return 0;
}
