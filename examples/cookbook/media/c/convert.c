/* convert IN OUT [LIMIT]: H.264 + AAC with progress. Ctrl-C, or LIMIT seconds, cancels.
 * Exit status: 0 done, 1 failed, 130 canceled. OUT exists only after a success. */
#define _GNU_SOURCE
#include <libgen.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;
static volatile sig_atomic_t child, canceled;

static void cancel(int s)
{
    (void)s;
    canceled = 1;
    if (child)
        kill(child, SIGINT);                       /* ffmpeg closes the file, then exits */
}

static double duration(const char *in)
{
    char *q = NULL, line[64] = "";
    /* The name goes through the environment: never build a shell command with it. */
    setenv("IN", in, 1);
    asprintf(&q, "ffprobe -v error -show_entries format=duration -of csv=p=0 \"$IN\" 2>&-");
    FILE *p = popen(q, "r");
    if (p && !fgets(line, sizeof line, p))
        line[0] = 0;
    if (p)
        pclose(p);
    free(q);
    return atof(line);
}

/* BOOK:run */
static int run(char *const argv[], double total, FILE *errors)
{
    int fd[2], status;
    pid_t pid;
    posix_spawn_file_actions_t a;
    if (pipe(fd))
        return -1;
    posix_spawn_file_actions_init(&a);
    posix_spawn_file_actions_adddup2(&a, fd[1], 1);           /* -progress pipe:1 */
    posix_spawn_file_actions_adddup2(&a, fileno(errors), 2);  /* a file never blocks ffmpeg */
    posix_spawn_file_actions_addclose(&a, fd[0]);
    int r = posix_spawnp(&pid, argv[0], &a, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&a);
    close(fd[1]);
    if (r)
        return close(fd[0]), fprintf(errors, "%s: %s\n", argv[0], strerror(r)), -1;
    child = pid;
    if (canceled)                                             /* a signal before "child" */
        kill(pid, SIGINT);
    FILE *in = fdopen(fd[0], "r");
    char line[256];
    long long us;
    while (fgets(line, sizeof line, in))
        if (sscanf(line, "out_time_us=%lld", &us) == 1 && total > 0)
            fprintf(stderr, "\r%3.0f %%", us / 1e4 / total);
    fclose(in);
    while (waitpid(pid, &status, 0) < 0) { }                  /* EINTR */
    child = 0;
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}
/* BOOK:end */

int main(int argc, char **argv)
{
    if (argc < 3)
        return fprintf(stderr, "usage: convert IN OUT [LIMIT]\n"), 2;
    struct sigaction sa = { .sa_handler = cancel, .sa_flags = SA_RESTART };
    sigaction(SIGINT, &sa, NULL), sigaction(SIGTERM, &sa, NULL), sigaction(SIGALRM, &sa, NULL);
    if (argc > 3)
        alarm((unsigned)atoi(argv[3]));
    char *a = strdup(argv[2]), *b = strdup(argv[2]), *tmp, line[512], last[512] = "";
    asprintf(&tmp, "%s/.part-%s", dirname(a), basename(b));
    FILE *errors = tmpfile();
    int r = run((char *[]){ "ffmpeg", "-nostdin", "-y", "-v", "error", "-progress", "pipe:1",
                            "-i", argv[1], "-c:v", "libx264", "-c:a", "aac", tmp, NULL },
                duration(argv[1]), errors);
    if (r == 0 && !canceled)
        return rename(tmp, argv[2]) ? perror("rename"), 1 : (fprintf(stderr, "\rdone \n"), 0);
    unlink(tmp);
    if (canceled)
        return fprintf(stderr, "\rcanceled\n"), 130;
    for (rewind(errors); fgets(line, sizeof line, errors);)
        strcpy(last, line);
    return fprintf(stderr, "\rffmpeg failed (%d): %s", r, last), 1;
}
