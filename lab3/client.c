#include <stdint.h>
#include <stdbool.h>

#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include <unistd.h>
#include <sys/fcntl.h>
#include <sys/mman.h>
#include <semaphore.h>

#define SHM_SIZE 4096

int frmt_int(char *buf, int v) {
    char tmp[12];
    int i = 0, j = 0, u;

    if (v < 0) { buf[j++] = '-'; u = -v; } else { u = v; }

    if (u == 0) tmp[i++] = '0';
    while (u > 0) { tmp[i++] = '0' + (u % 10); u /= 10; }
    while (i > 0) buf[j++] = tmp[--i];

    return j;
}

int frmt_msg(char *buf, float sum, int count) {
    int n = 0;
    const char *p;

    p = "sum = ";
    while (*p) buf[n++] = *p++;

    if (sum < 0) { buf[n++] = '-'; sum = -sum; }

    long sc = (long)(sum * 100.0f + 0.5f);
    n += frmt_int(buf + n, (int)(sc / 100));
    buf[n++] = '.';
    buf[n++] = '0' + (int)((sc / 10) % 10);
    buf[n++] = '0' + (int)(sc % 10);

    p = " (numbers: ";
    while (*p) buf[n++] = *p++;
    n += frmt_int(buf + n, count);

    buf[n++] = ')';
    buf[n++] = '\n';
    buf[n] = '\0';
    return n;
}

int process_line(const char *line, char *out, size_t outsize) {
    float sum = 0.0f;
    int count = 0;
    const char *p = line;

    while (*p != '\0') {
        while (*p && (isspace((unsigned char)*p) || *p == ','))
            ++p;
        if (*p == '\0') break;

        char *endptr = NULL;
        float value = strtof(p, &endptr);
        if (endptr == p) { ++p; continue; }

        sum += value;
        ++count;
        p = endptr;
    }

    char msg[128];
    int len = frmt_msg(msg, sum, count);
    if ((size_t)len > outsize) len = (int)outsize;
    memcpy(out, msg, (size_t)len);
    return len;
}

int main(int argc, char *argv[]) {
    const char *shm_name      = argv[1];
	const char *sem_free_name = argv[2];
	const char *sem_full_name = argv[3];

	int shm = shm_open(shm_name, O_RDWR, 0);
	if (shm == -1) {
		const char msg[] = "error: failed to open SHM\n";
		write(STDERR_FILENO, msg, sizeof(msg));
		_exit(EXIT_FAILURE);
	}

	char *shm_buf = mmap(NULL, SHM_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, shm, 0);
	if (shm_buf == MAP_FAILED) {
		const char msg[] = "error: failed to map SHM\n";
		write(STDERR_FILENO, msg, sizeof(msg));
		_exit(EXIT_FAILURE);
	}

	sem_t *sem_free = sem_open(sem_free_name, O_RDWR);
    sem_t *sem_full = sem_open(sem_full_name, O_RDWR);
	if (sem_free == SEM_FAILED || sem_full == SEM_FAILED) {
		const char msg[] = "error: failed to open semaphore\n";
		write(STDERR_FILENO, msg, sizeof(msg));
		_exit(EXIT_FAILURE);
	}

	bool running = true;
	while (running) {
		sem_wait(sem_full);

		uint32_t *length = (uint32_t *)shm_buf;
		char *text = shm_buf + sizeof(uint32_t);

		if (*length == UINT32_MAX) {
			running = false;
		} else if (*length > 0) {
            char line[SHM_SIZE];
            memcpy(line, text, *length);
            line[*length] = '\0';

            char answer[256];
            int n = process_line(line, answer, sizeof(answer));
            memcpy(text, answer, (size_t)n);
            *length = (uint32_t)n;
		}

		sem_post(sem_free);
	}

	sem_close(sem_full);
    sem_close(sem_free);
	munmap(shm_buf, SHM_SIZE);
	close(shm);
    return 0;
}