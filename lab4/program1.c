#include <stdio.h>
#include <unistd.h>

#include "library.h"

int main() {
    const char msg[] =
        "1 a b e - integral sin(x)\n"
        "2 x     - number convect\n";
    write(STDOUT_FILENO, msg, sizeof(msg) - 1);

    char input[256];
    size_t position = 0;

    while (1) {
        char c;
        ssize_t count = read(STDIN_FILENO, &c, 1);

        if (count < 0) {
            const char msg[] = "error: read failed\n";
            write(STDERR_FILENO, msg, sizeof(msg) - 1);
            return 0;
        }

        if (count == 0 && position == 0) { break; }

        if (count > 0 && c != '\n') {
            if (position + 1 >= sizeof(input)) {
                const char msg[] = "error: command is too long\n";
                write(STDERR_FILENO, msg, sizeof(msg) - 1);
                return 1;
            }

            input[position++] = c;
            continue;
        }

        input[position] = '\0';
        position = 0;

        int command;

        if (sscanf(input, "%d", &command) != 1) { continue; }

        if (command == 1) {
            float a, b, e;
            char extra;

            if (sscanf(input, "%d %f %f %f %c", &command, &a, &b, &e, &extra) != 4) {
                const char msg[] = "Usage: 1 a b e\n";
                write(STDERR_FILENO, msg, sizeof(msg) - 1);
                continue;
            }

            float result = sin_integral(a, b, e);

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

            char *result = convect(x);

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
    return 0;
}
