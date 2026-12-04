#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/types.h>
#include <sys/wait.h>

#define NUM_THREADS 3
#define MAX_BUF 65536

int total_words = 0;                                   /* variabel global yang dilindungi mutex */
pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

typedef struct {
    const char *start;   /* awal bagian teks milik thread ini */
    size_t len;          /* panjang bagiannya */
} job_t;

/* Hitung kata di satu bagian (dihitung lokal, belum menyentuh variabel global) */
static int count_words(const char *s, size_t len)
{
    int words = 0, in_word = 0;
    for (size_t i = 0; i < len; i++) {
        if (s[i] == ' ' || s[i] == '\n' || s[i] == '\t') {
            in_word = 0;
        } else if (!in_word) {
            in_word = 1;
            words++;
        }
    }
    return words;
}

static void *worker(void *arg)
{
    job_t *job = (job_t *)arg;
    int local = count_words(job->start, job->len);

    /* TODO 1: critical section, hanya satu thread yang boleh menambah total_words */
    pthread_mutex_lock(&lock);
    total_words += local;
    pthread_mutex_unlock(&lock);

    return NULL;
}

int main(int argc, char *argv[])
{
    int fd[2];
    if (pipe(fd) == -1) { perror("pipe"); exit(EXIT_FAILURE); }   /* pipe dibuat SEBELUM fork */

    pid_t pid = fork();
    if (pid < 0) { perror("fork"); exit(EXIT_FAILURE); }

    if (pid == 0) {
        /* ===== CHILD: baca log pakai system call low-level ===== */
        close(fd[0]);                                  /* child tidak membaca pipe */
        printf("[CHILD] PID=%d PPID=%d\n", getpid(), getppid());

        /* TODO 2: open -> read -> write ke pipe -> close */
        int lf = open("log.txt", O_RDONLY);
        if (lf < 0) {
            perror("open log.txt");
            close(fd[1]);
            _exit(1);
        }

        char cbuf[4096];
        ssize_t r;
        while ((r = read(lf, cbuf, sizeof(cbuf))) > 0) {
            ssize_t off = 0;
            while (off < r) {                          /* write() bisa menulis sebagian */
                ssize_t w = write(fd[1], cbuf + off, (size_t)(r - off));
                if (w < 0) {
                    perror("write pipe");
                    close(lf);
                    close(fd[1]);
                    _exit(1);
                }
                off += w;
            }
        }
        if (r < 0) perror("read log.txt");

        close(lf);
        close(fd[1]);                                  /* menutup ujung tulis -> parent mendapat EOF */
        _exit(0);
    }

    /* ===== PARENT ===== */
    close(fd[1]);                                      /* parent tidak menulis ke pipe */
    printf("[PARENT] PID=%d, child=%d\n", getpid(), pid);

    char *buf = malloc(MAX_BUF);
    if (!buf) { perror("malloc"); exit(EXIT_FAILURE); }

    size_t total = 0;
    ssize_t n;
    while ((n = read(fd[0], buf + total, MAX_BUF - total)) > 0)
        total += (size_t)n;
    close(fd[0]);

    /* TODO 3: bagi buffer menjadi 3 bagian tanpa memotong kata */
    job_t jobs[NUM_THREADS];
    pthread_t tid[NUM_THREADS];

    size_t chunk = total / NUM_THREADS;
    size_t pos = 0;
    for (int i = 0; i < NUM_THREADS; i++) {
        size_t end;
        if (i == NUM_THREADS - 1) {
            end = total;                               /* bagian terakhir sampai ujung data */
        } else {
            end = pos + chunk;
            if (end > total) end = total;
            while (end < total && buf[end] != ' ' && buf[end] != '\n' && buf[end] != '\t')
                end++;                                 /* majukan sampai batas kata */
        }
        jobs[i].start = buf + pos;
        jobs[i].len = end - pos;
        pos = end;
    }

    /* TODO 4: buat 3 thread, lalu tunggu semuanya */
    for (int i = 0; i < NUM_THREADS; i++) {
        if (pthread_create(&tid[i], NULL, worker, &jobs[i]) != 0) {
            perror("pthread_create");
            exit(EXIT_FAILURE);
        }
    }
    for (int i = 0; i < NUM_THREADS; i++)
        pthread_join(tid[i], NULL);

    /* Opsi demo zombie: ./uts_solution demo -> child dibiarkan 'defunct' selama 15 detik */
    if (argc > 1 && strcmp(argv[1], "demo") == 0) {
        printf("[PARENT] mode demo: tunda wait() 15 detik\n");
        sleep(15);
    }

    /* TODO 5: ambil status child agar tidak menjadi zombie */
    int status;
    if (wait(&status) == -1) perror("wait");
    else if (WIFEXITED(status))
        printf("[PARENT] child selesai, exit status = %d\n", WEXITSTATUS(status));

    printf("[PARENT] total_words = %d\n", total_words);

    pthread_mutex_destroy(&lock);
    free(buf);
    return 0;
}