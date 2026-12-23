/* Linux ARM64 executable inside the shared LinuxKit guest. */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

static volatile sig_atomic_t stopping;
static void stop(int signo) { (void)signo; stopping = 1; }

static pid_t start(const char *program, char *const args[])
{
    pid_t child = fork();
    if (child == 0) {
        execv(program, args);
        perror(program);
        _exit(127);
    }
    return child;
}

int main(void)
{
    signal(SIGTERM, stop);
    signal(SIGINT, stop);
    char *lhd_args[] = {"/vendor/bin/lhd", "/vendor/lhd.conf", NULL};
    char *gps_args[] = {"/vendor/bin/glgps", "/vendor/gps.xml", "Periodic", NULL};
    pid_t lhd = start(lhd_args[0], lhd_args), gps = -1;
    if (lhd < 0) return 1;
    unsigned seconds = 0;
    int status;
    while (seconds < 3 && !stopping) {
        sleep(1);
        ++seconds;
        if (waitpid(lhd, &status, WNOHANG) == lhd) {
            fprintf(stderr, "mi8gnss-guest: lhd exited during startup (%d)\n", status);
            return 1;
        }
    }
    if (!stopping) gps = start(gps_args[0], gps_args);
    int result = gps < 0 ? 1 : 0;
    while (gps > 0 && !stopping) {
        pid_t child = waitpid(-1, &status, WNOHANG);
        if (child == lhd || child == gps) {
            fprintf(stderr, "mi8gnss-guest: %s exited (%d)\n", child == lhd ? "lhd" : "glgps", status);
            if (child == lhd) lhd = -1;
            else gps = -1;
            result = 1;
            break;
        }
        if (child < 0 && errno != EINTR) { result = 1; break; }
        sleep(1);
    }
    if (lhd > 0) kill(lhd, SIGTERM);
    if (gps > 0) kill(gps, SIGTERM);
    for (unsigned i = 0; i < 5 && (lhd > 0 || gps > 0); ++i) {
        if (lhd > 0 && waitpid(lhd, &status, WNOHANG) == lhd) lhd = -1;
        if (gps > 0 && waitpid(gps, &status, WNOHANG) == gps) gps = -1;
        sleep(1);
    }
    if (lhd > 0) { kill(lhd, SIGKILL); waitpid(lhd, NULL, 0); }
    if (gps > 0) { kill(gps, SIGKILL); waitpid(gps, NULL, 0); }
    return result;
}
