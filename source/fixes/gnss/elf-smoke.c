/* A bounded native runner for the initial vendor ELF execution test. */
#include <errno.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static void run_vendor(const char *name, const char *config, const char *job)
{
    const char *runtime = "/redwood/bin/mi8-gnss-linuxkit";
    char *args[] = {(char *)runtime, "-r", "/redwood/share/mi8-gnss/android-root",
                    "-d", "/", (char *)name, (char *)config, (char *)job, NULL};
    pid_t pid;
    int error = posix_spawn(&pid, runtime, NULL, NULL, args, environ);
    fprintf(stderr, "mi8gnss-elf: %s spawn=%d\n", name, error);
    if (error) return;
    int status;
    unsigned limit = job ? 400 : 150;
    for (unsigned i = 0; i < limit; ++i) {
        pid_t got = waitpid(pid, &status, WNOHANG);
        if (got == pid) {
            fprintf(stderr, "mi8gnss-elf: %s exit=%d signal=%d\n", name,
                    WIFEXITED(status) ? WEXITSTATUS(status) : -1,
                    WIFSIGNALED(status) ? WTERMSIG(status) : 0);
            return;
        }
        if (got < 0 && errno != EINTR) return;
        usleep(100000);
    }
    kill(pid, SIGKILL);
    waitpid(pid, &status, 0);
    fprintf(stderr, "mi8gnss-elf: %s bounded timeout\n", name);
}

int main(void)
{
    setenv("MI8_GNSS_ANDROID", "1", 1);
    if (mkdir("/private/var/tmp/mi8-gnss-smoke", 0700) != 0 && errno != EEXIST) {
        perror("mi8gnss-elf: mkdir");
        return 1;
    }
    if (mkdir("/private/var/tmp/mi8-gnss-smoke/mi8-lhd", 0700) != 0 && errno != EEXIST) {
        perror("mi8gnss-elf: mkdir lhd");
        return 1;
    }
    setenv("ISH_BIND_MOUNTS", "/tmp=/private/var/tmp/mi8-gnss-smoke:rw", 1);
    run_vendor("/vendor/bin/lhd", "/vendor/lhd.conf", NULL);
    run_vendor("/vendor/bin/glgps", "/vendor/gps.xml", "Periodic");
    fprintf(stderr, "mi8gnss-elf: smoke finished\n");
    return 0;
}
