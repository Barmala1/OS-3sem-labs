#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <signal.h>
#include <pthread.h>
#include <semaphore.h>
#include <sys/types.h>
#include <sys/wait.h>

typedef struct {
    char name[256];
    char cmd[256];
    char mx[256];
    int mxi;
    char depname[16][256];
    int deps[16];
    int nd;
    int state;
    pid_t pid;
    pthread_t th;
    int started;
} Job;

Job J[128];
int n = 0;
int maxpar = 0;

char mnames[16][256];
int nm = 0;

pthread_mutex_t mtx[16];
sem_t slots;

pthread_mutex_t lk = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
int done = 0;
int running = 0;
int aborted = 0;

time_t t0;

void print_err(const char *s) {
    const char pre[] = "error: ";
    write(STDERR_FILENO, pre, sizeof(pre) - 1);
    write(STDERR_FILENO, s, strlen(s));
    write(STDERR_FILENO, "\n", 1);
    _exit(EXIT_FAILURE);
}

void log_job(const char *tag, const char *name) {
    char line[600];
    int len = snprintf(line, sizeof(line), "t=%d %s %s\n", (int)(time(NULL) - t0), tag, name);
    write(STDOUT_FILENO, line, len);
}

void add(const char *field, const char *val) {
    if (strcmp(field, "mutexes") == 0) {
        strcpy(mnames[nm], val);
        nm++;
    } else if (strcmp(field, "name") == 0) {
        strcpy(J[n].name, val);
        n++;
    } else if (n > 0 && strcmp(field, "cmd") == 0) {
        strcpy(J[n - 1].cmd, val);
    } else if (n > 0 && strcmp(field, "deps") == 0) {
        strcpy(J[n - 1].depname[J[n - 1].nd], val);
        J[n - 1].nd++;
    } else if (n > 0 && strcmp(field, "mutex") == 0) {
        strcpy(J[n - 1].mx, val);
    }
}

void parse(const char *path) {
    int fd = open(path, O_RDONLY);
    if (fd == -1) {
        const char msg[] = "error: failed to open file\n";
        write(STDERR_FILENO, msg, sizeof(msg) - 1);
        _exit(EXIT_FAILURE);
    }

    char buf[4096];
    ssize_t bytes;
    int in_str = 0, have_str = 0, len = 0;
    int braces = 0, brackets = 0;
    char cur[256] = "", last[256] = "", field[256] = "";

    while ((bytes = read(fd, buf, sizeof(buf))) > 0) {
        for (ssize_t i = 0; i < bytes; i++) {
            char c = buf[i];
            if (in_str) {
                if (c == '"') {
                    cur[len] = '\0';
                    strcpy(last, cur);
                    have_str = 1;
                    in_str = 0;
                } else if (len < 255) {
                    cur[len++] = c;
                }
            } else if (c == '"') {
                in_str = 1;
                len = 0;
            } else if (c == '{') {
                braces++;
            } else if (c == '[') {
                brackets++;
            } else if (c == ':') {
                strcpy(field, last);
                have_str = 0;
            } else if (c >= '0' && c <= '9' && strcmp(field, "max_parallel") == 0) {
                maxpar = maxpar * 10 + (c - '0');
            } else if (c == ',' || c == ']' || c == '}') {
                if (have_str) {
                    if (strcmp(field, "name") == 0 && n >= 128) print_err("too many jobs");
                    if (strcmp(field, "mutexes") == 0 && nm >= 16) print_err("too many mutexes");
                    add(field, last);
                    have_str = 0;
                }
                if (c == '}') braces--;
                if (c == ']') brackets--;
                if (braces < 0 || brackets < 0) print_err("extra closing bracket");
            }
        }
    }
    close(fd);

    if (in_str) print_err("unterminated string");
    if (braces != 0) print_err("missing } in json");
    if (brackets != 0) print_err("missing ] in json");
    if (maxpar < 1) print_err("max_parallel not found");
    if (n == 0) print_err("no jobs found");

    for (int i = 0; i < n; i++) {
        if (J[i].cmd[0] == '\0') print_err("job without cmd");

        for (int k = 0; k < J[i].nd; k++) {
            int found = -1;
            for (int v = 0; v < n; v++) {
                if (strcmp(J[v].name, J[i].depname[k]) == 0) found = v;
            }
            if (found == -1) print_err("unknown dependency");
            J[i].deps[k] = found;
        }

        J[i].mxi = -1;
        if (J[i].mx[0] != '\0') {
            for (int m = 0; m < nm; m++) {
                if (strcmp(mnames[m], J[i].mx) == 0) J[i].mxi = m;
            }
            if (J[i].mxi == -1) print_err("unknown mutex");
        }
    }
}

void validate(void) {
    int removed[128] = {0};
    int cnt = 0, progress = 1;
    while (progress) {
        progress = 0;
        for (int i = 0; i < n; i++) {
            if (removed[i]) continue;
            int ok = 1;
            for (int k = 0; k < J[i].nd; k++) {
                if (!removed[J[i].deps[k]]) ok = 0;
            }
            if (ok) {
                removed[i] = 1;
                cnt++;
                progress = 1;
            }
        }
    }
    if (cnt != n) print_err("graph has a cycle");

    int c[128];
    for (int i = 0; i < n; i++) c[i] = i;
    for (int r = 0; r < n; r++) {
        for (int i = 0; i < n; i++) {
            for (int k = 0; k < J[i].nd; k++) {
                int d = J[i].deps[k];
                int m = c[i];
                if (c[d] < m) m = c[d];
                c[i] = m;
                c[d] = m;
            }
        }
    }
    for (int i = 0; i < n; i++) {
        if (c[i] != c[0]) print_err("graph is not connected");
    }

    int starts = 0, ends = 0;
    for (int i = 0; i < n; i++) {
        if (J[i].nd == 0) starts++;
        int used = 0;
        for (int v = 0; v < n; v++) {
            for (int k = 0; k < J[v].nd; k++) {
                if (J[v].deps[k] == i) used = 1;
            }
        }
        if (!used) ends++;
    }
    if (starts == 0 || ends == 0) print_err("no start or end jobs");
}

void *job_thread(void *arg) {
    int i = (int)(long)arg;

    if (J[i].mxi >= 0) pthread_mutex_lock(&mtx[J[i].mxi]);
    sem_wait(&slots);

    pthread_mutex_lock(&lk);
    int stop = aborted;
    pthread_mutex_unlock(&lk);

    int ok = 0;
    if (!stop) {
        log_job("[START]", J[i].name);

        pid_t pid = fork();
        if (pid == 0) {
            setpgid(0, 0);
            execl("/bin/sh", "sh", "-c", J[i].cmd, (char *)NULL);
            _exit(127);
        } else if (pid == -1) {
            const char msg[] = "error: failed to fork\n";
            write(STDERR_FILENO, msg, sizeof(msg) - 1);
        } else {
            setpgid(pid, pid);
            pthread_mutex_lock(&lk);
            J[i].pid = pid;
            if (aborted) kill(-pid, SIGKILL);
            pthread_mutex_unlock(&lk);

            int status = 0;
            waitpid(pid, &status, 0);
            if (status == 0) ok = 1;
        }
    }

    sem_post(&slots);
    if (J[i].mxi >= 0) pthread_mutex_unlock(&mtx[J[i].mxi]);

    pthread_mutex_lock(&lk);
    running--;
    if (ok) {
        J[i].state = 2;
        done++;
        log_job("[DONE] ", J[i].name);
    } else {
        J[i].state = 3;
        if (!aborted) {
            aborted = 1;
            log_job("[FAIL] ", J[i].name);
            for (int v = 0; v < n; v++) {
                if (J[v].state == 1 && J[v].pid > 0) kill(-J[v].pid, SIGKILL);
            }
        }
    }
    pthread_cond_signal(&cv);
    pthread_mutex_unlock(&lk);
    return NULL;
}

int ready(int i) {
    if (J[i].state != 0) return 0;
    for (int k = 0; k < J[i].nd; k++) {
        if (J[J[i].deps[k]].state != 2) return 0;
    }
    return 1;
}

int main() {
    char filename[1024];
    const char prompt[] = "enter filename: ";
    write(STDOUT_FILENO, prompt, sizeof(prompt) - 1);

    ssize_t r = read(STDIN_FILENO, filename, sizeof(filename) - 1);
    if (r <= 0) {
        const char msg[] = "error: failed to read filename\n";
        write(STDERR_FILENO, msg, sizeof(msg) - 1);
        _exit(EXIT_FAILURE);
    }
    filename[r] = '\0';
    char *nl = strchr(filename, '\n');
    if (nl) *nl = '\0';

    parse(filename);
    validate();

    sem_init(&slots, 0, maxpar);
    for (int m = 0; m < nm; m++) pthread_mutex_init(&mtx[m], NULL);

    const char ok[] = "DAG is valid\n";
    write(STDOUT_FILENO, ok, sizeof(ok) - 1);

    t0 = time(NULL);

    pthread_mutex_lock(&lk);
    while (!aborted && done < n) {
        for (int i = 0; i < n; i++) {
            if (ready(i)) {
                J[i].state = 1;
                running++;
                J[i].started = 1;
                if (pthread_create(&J[i].th, NULL, job_thread, (void *)(long)i) != 0) {
                    pthread_mutex_unlock(&lk);
                    print_err("failed to create thread");
                }
            }
        }
        if (running == 0 && done < n) {
            pthread_mutex_unlock(&lk);
            print_err("no job can be started");
        }
        pthread_cond_wait(&cv, &lk);
    }
    pthread_mutex_unlock(&lk);

    for (int i = 0; i < n; i++) {
        if (J[i].started) pthread_join(J[i].th, NULL);
    }

    if (aborted) {
        const char msg[] = "DAG aborted\n";
        write(STDOUT_FILENO, msg, sizeof(msg) - 1);
        return EXIT_FAILURE;
    }

    char line[100];
    int len = snprintf(line, sizeof(line), "DAG finished, total time = %d s\n", (int)(time(NULL) - t0));
    write(STDOUT_FILENO, line, len);
    return EXIT_SUCCESS;
}