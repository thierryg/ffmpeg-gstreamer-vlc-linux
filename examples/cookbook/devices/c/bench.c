/* bench.c: measure a command. bench [-w WARM-UPS] [-n RUNS] COMMAND [ARGUMENT...]
 * gcc -std=gnu17 -O2 -Wall -o bench bench.c */
#include <fcntl.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

// BOOK:bench
struct sample { double wall, cpu, rss; };       /* milliseconds, milliseconds, MiB */

static double ms(struct timeval t) { return t.tv_sec * 1e3 + t.tv_usec / 1e3; }

static struct sample run(char **argv)
{
    struct timespec a, b;
    struct rusage u;
    int status;
    pid_t pid;
    posix_spawn_file_actions_t quiet;
    posix_spawn_file_actions_init(&quiet);
    posix_spawn_file_actions_addopen(&quiet, 1, "/dev/null", O_WRONLY, 0);
    clock_gettime(CLOCK_MONOTONIC, &a);         /* never the wall clock: NTP moves it */
    if (posix_spawnp(&pid, argv[0], &quiet, NULL, argv, environ))
        exit(127);
    wait4(pid, &status, 0, &u);                 /* the usage of THIS child, threads included */
    clock_gettime(CLOCK_MONOTONIC, &b);
    posix_spawn_file_actions_destroy(&quiet);
    if (status) {                               /* a failed run is fast: never count it */
        fprintf(stderr, "%s: status %d\n", argv[0], status);
        exit(1);
    }
    return (struct sample){ (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6,
                            ms(u.ru_utime) + ms(u.ru_stime), u.ru_maxrss / 1024.0 };
}
// BOOK:end

static int by_double(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

int main(int argc, char **argv)
{
    int warm = 1, runs = 10, o;
    while ((o = getopt(argc, argv, "+w:n:")) != -1)     /* "+": stop at the command */
        *(o == 'w' ? &warm : &runs) = atoi(optarg);
    if (optind >= argc || runs < 1)
        return 2;
    double wall[runs], cpu[runs], rss = 0;
    for (int i = -warm; i < runs; i++) {
        struct sample s = run(argv + optind);
        if (i < 0)
            continue;                                   /* fills the page cache, not the table */
        wall[i] = s.wall, cpu[i] = s.cpu;
        rss = s.rss > rss ? s.rss : rss;
    }
    qsort(wall, runs, sizeof *wall, by_double);
    qsort(cpu, runs, sizeof *cpu, by_double);
    printf("{\"runs\":%d,\"wall_ms\":[%.1f,%.1f,%.1f],\"cpu_ms\":%.1f,\"rss_mib\":%.1f}\n",
           runs, wall[0], wall[runs / 2], wall[runs - 1], cpu[runs / 2], rss);
    return 0;
}
