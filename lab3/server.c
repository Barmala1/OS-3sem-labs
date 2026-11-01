#include <fcntl.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>

#include <stdlib.h>
#include <string.h>
#include <errno.h>

#include <unistd.h>
#include <sys/fcntl.h>
#include <wait.h>
#include <semaphore.h>
#include <sys/mman.h>

#define SHM_SIZE 4096

int main() {
	char filename[1024];
	const char prompt[] = "enter filename: ";
	write(STDOUT_FILENO, prompt, sizeof(prompt) - 1);

	ssize_t n = read(STDIN_FILENO, filename, sizeof(filename) - 1);
	if (n <= 0) {
		const char msg[] = "error: failed to read filename\n";
		write(STDERR_FILENO, msg, sizeof(msg) - 1);
		_exit(EXIT_FAILURE);
	}
	filename[n] = '\0';
	char *nl = strchr(filename, '\n');
	if (nl) *nl = '\0';

	int fd = open(filename, O_RDONLY);
    if (fd == -1) {
        const char msg[] = "error: failed to open file\n";
        write(STDERR_FILENO, msg, sizeof(msg) - 1);
        _exit(EXIT_FAILURE);
    }

	char shm_name[64], sem_free_name[64], sem_full_name[64];
	snprintf(shm_name, sizeof(shm_name), "/shm_%d", getpid());
	snprintf(sem_free_name, sizeof(sem_free_name), "/sem_free_%d", getpid());
	snprintf(sem_full_name, sizeof(sem_full_name), "/sem_full_%d", getpid());

	int shm = shm_open(shm_name, O_RDWR | O_CREAT | O_TRUNC, 0600);
	if (shm == -1) {
		const char msg[] = "error: failed to create SHM\n";
		write(STDERR_FILENO, msg, sizeof(msg));
		_exit(EXIT_FAILURE);
	}

	if (ftruncate(shm, SHM_SIZE) == -1) {
		const char msg[] = "error: failed to resize SHM\n";
		write(STDERR_FILENO, msg, sizeof(msg));
		_exit(EXIT_FAILURE);
	}

	char *shm_buf = mmap(NULL, SHM_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, shm, 0);
	if (shm_buf == MAP_FAILED) {
		const char msg[] = "error: failed to map SHM\n";
		write(STDERR_FILENO, msg, sizeof(msg));
		_exit(EXIT_FAILURE);
	}

	sem_t *sem_free = sem_open(sem_free_name, O_RDWR | O_CREAT | O_TRUNC, 0600, 1);
	sem_t *sem_full = sem_open(sem_full_name, O_RDWR | O_CREAT | O_TRUNC, 0600, 0);
	if (sem_free == SEM_FAILED || sem_full == SEM_FAILED) {
		const char msg[] = "error: failed to create semaphore\n";
		write(STDERR_FILENO, msg, sizeof(msg));
		_exit(EXIT_FAILURE);
	}

	pid_t client = fork();

	if (client == 0) {
		char *args[] = {"client", shm_name, sem_free_name, sem_full_name, NULL};
		execv("./client", args);

		const char msg[] = "error: failed to exec\n";
		write(STDERR_FILENO, msg, sizeof(msg));
		_exit(EXIT_FAILURE);
	} else if (client == -1) {
		const char msg[] = "error: failed to fork\n";
		write(STDERR_FILENO, msg, sizeof(msg));
		_exit(EXIT_FAILURE);
	}

	char line[SHM_SIZE - sizeof(uint32_t)];
	size_t linelen = 0;
	bool running = true;
	while (running) {
		char buf[SHM_SIZE - sizeof(uint32_t)];
		ssize_t bytes = read(fd, buf, sizeof(buf));

		if (bytes == -1) {
			const char msg[] = "error: failed to read from standard input\n";
			write(STDERR_FILENO, msg, sizeof(msg));
			_exit(EXIT_FAILURE);
		}

		for (ssize_t i = 0; i < bytes; i++) {
			char c = buf[i];

			if (c == '\n') {
				sem_wait(sem_free);
				uint32_t *length = (uint32_t *)shm_buf;
				char *text = shm_buf + sizeof(uint32_t);
				*length = (uint32_t)linelen;
				memcpy(text, line, linelen);
				sem_post(sem_full);
				
				sem_wait(sem_free);
				if (*length > 0) {
					write(STDOUT_FILENO, text, *length);
					if (text[*length - 1] != '\n') write(STDOUT_FILENO, "\n", 1);
					*length = 0;
				}
				sem_post(sem_free);

				linelen = 0;
			} else {
				if (linelen < sizeof(line) - 1) line[linelen++] = c;
			}
		}

		if (bytes == 0) {
			if (linelen > 0) {
				sem_wait(sem_free);
				uint32_t *length = (uint32_t *)shm_buf;
				char *text = shm_buf + sizeof(uint32_t);
				*length = (uint32_t)linelen;
				memcpy(text, line, linelen);
				sem_post(sem_full);
				
				sem_wait(sem_free);
				if (*length > 0) {
					write(STDOUT_FILENO, text, *length);
					if (text[*length - 1] != '\n') write(STDOUT_FILENO, "\n", 1);
					*length = 0;
				}
				sem_post(sem_free);

				linelen = 0;
			}
			sem_wait(sem_free);
			*(uint32_t *)shm_buf = UINT32_MAX;
			sem_post(sem_full);
			running = false;
		}
	}

	waitpid(client, NULL, 0);

	sem_unlink(sem_free_name);
	sem_close(sem_free);
	sem_unlink(sem_full_name);
	sem_close(sem_full);
	munmap(shm_buf, SHM_SIZE);
	shm_unlink(shm_name);
	close(shm);
}