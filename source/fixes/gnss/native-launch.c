/* Start the live GNSS pipeline only after all kernel device nodes exist. */
#include <errno.h>
#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <zlib.h>

extern char **environ;
static volatile sig_atomic_t stopping;
static void stop(int signo) { (void)signo; stopping = 1; }

static int character_device(const char *path)
{
    struct stat info;
    return lstat(path, &info) == 0 && S_ISCHR(info.st_mode);
}

static void terminate(pid_t child)
{
    if (child <= 0) return;
    kill(child, SIGTERM);
    for (unsigned i = 0; i < 50; ++i) {
        if (waitpid(child, NULL, WNOHANG) == child) return;
        usleep(100000);
    }
    kill(child, SIGKILL);
    waitpid(child, NULL, 0);
}

static int vendor(pid_t *pid, char *program, char *config, char *job, int input)
{
    char *args[] = {"/redwood/bin/mi8-gnss-linuxkit", "-r",
                    "/redwood/share/mi8-gnss/android-root", "-d", "/",
                    program, config, job, NULL};
    posix_spawn_file_actions_t actions;
    int error = posix_spawn_file_actions_init(&actions);
    if (error) return error;
    if (input >= 0)
        error = posix_spawn_file_actions_adddup2(&actions, input, STDIN_FILENO);
    if (!error) error = posix_spawn(pid, args[0], &actions, NULL, args, environ);
    posix_spawn_file_actions_destroy(&actions);
    fprintf(stderr, "mi8gnss-launch: %s spawn=%d\n", program, error);
    return error;
}

static int finished(pid_t *pid, const char *name)
{
    int status;
    pid_t got = waitpid(*pid, &status, WNOHANG);
    if (!got || (got < 0 && errno == EINTR)) return 0;
    fprintf(stderr, "mi8gnss-launch: %s exit=%d signal=%d\n", name,
            got > 0 && WIFEXITED(status) ? WEXITSTATUS(status) : -1,
            got > 0 && WIFSIGNALED(status) ? WTERMSIG(status) : 0);
    *pid = -1;
    if (got > 0 && WIFEXITED(status) && WEXITSTATUS(status)==75) return 75;
    return 1;
}

/* Inspect only regular text logs created in this run's private scratch directory. */
static void report_vendor_logs(const char *scratch, const char *component)
{
    char path[256];
    snprintf(path, sizeof(path), "%s/mi8-lhd/log/%s", scratch, component);
    DIR *dir = opendir(path);
    if (!dir) { perror("mi8gnss-launch: lhd log directory"); return; }
    FILE *summary = NULL;
    if (!strcmp(component, "gps")) {
        snprintf(path, sizeof(path), "%s/glgps-exit.txt", scratch);
        int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
        if (fd >= 0) {
            summary = fdopen(fd, "w");
            if (!summary) close(fd);
        }
        if (!summary) perror("mi8gnss-launch: glgps summary");
    }
    struct dirent *entry;
    unsigned files = 0;
    while (files < 8 && (entry = readdir(dir))) {
        if (entry->d_name[0] == '.') continue;
        int fd = openat(dirfd(dir), entry->d_name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
        if (fd < 0) continue;
        struct stat info;
        if (fstat(fd, &info) || !S_ISREG(info.st_mode)) { close(fd); continue; }
        files++;
        gzFile log = gzdopen(fd, "rb");
        if (!log) { close(fd); continue; }
        char line[256];
        fprintf(stderr, "mi8gnss-lhd: log file bytes=%lld\n", (long long)info.st_size);
        unsigned emitted = 0, count = 0;
        char tail[24][256];
        for (unsigned n = 0; n < 65536 && gzgets(log, line, sizeof(line)); n++) {
            if (!strstr(line, "/gpsd ") && !strstr(line, "/lhd ")) continue;
            if (summary && (!strchr(line, '$') || (strchr(line, '$')[1] >= '0' && strchr(line, '$')[1] <= '9' && !strchr(strchr(line, '$')+1, '$'))) && !strcasestr(line, "lat=") && !strcasestr(line, "lon="))
                snprintf(tail[count++ % 24], sizeof(line), "%s", line);
            if (!strcasestr(line, "error") && !strcasestr(line, "fail") &&
                !strcasestr(line, "pipe") && !strcasestr(line, "exit") &&
                !strcasestr(line, "req_pos") && !strcasestr(line, "assert") &&
                !strcasestr(line, "retention") && !strcasestr(line, "patch load") &&
                !strstr(line, " E/")) continue;
            if (++emitted > 40) continue;
            fprintf(stderr, "mi8gnss-%s: %s", component, line);
            if (summary) fputs(line, summary);
        }
        if (summary) {
            fprintf(summary, "--- gpsd tail (%u) ---\n", count);
            for (unsigned i=count>24 ? count-24 : 0; i<count; i++) {
                fputs(tail[i%24], summary);
                fprintf(stderr, "mi8gnss-tail: %s", tail[i%24]);
            }
        }
        gzclose(log);
    }
    fprintf(stderr, "mi8gnss-lhd: regular log files=%u\n", files);
    if (summary) {
        fclose(summary);
        fprintf(stderr, "mi8gnss-launch: glgps summary saved at %s\n", path);
    }
    closedir(dir);
}

/* Only replay diagnostics from the newest private GNSS run. */
static void replay_gnss(void)
{
    DIR *dir = opendir("/private/var/tmp");
    if (!dir) return;
    struct dirent *e;
    time_t newest = 0;
    int latest = -1;
    while ((e = readdir(dir))) {
        if (strncmp(e->d_name, "mi8-gnss.", 9) || strlen(e->d_name) != 17) continue;
        int fd = openat(dirfd(dir), e->d_name, O_DIRECTORY|O_RDONLY|O_NOFOLLOW);
        if (fd < 0) continue;
        struct stat st;
        if (fstat(fd, &st) || st.st_uid || (st.st_mode & 077) || st.st_mtime <= newest) {
            close(fd); continue;
        }
        newest = st.st_mtime;
        if (latest >= 0) close(latest);
        latest = fd;
    }
    closedir(dir);
    if (latest < 0) return;
    int fd = openat(latest, "glgps-exit.txt", O_RDONLY|O_NONBLOCK|O_NOFOLLOW);
    close(latest);
    if (fd < 0) return;
    struct stat st;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_uid || (st.st_mode & 077)) { close(fd); return; }
    FILE *f = fdopen(fd, "r");
    if (!f) { close(fd); return; }
    fprintf(stderr, "mi8gnss-prev: summary bytes=%lld\n", (long long)st.st_size);
    char buf[256];
    for (unsigned i=0; i<600 && fgets(buf,sizeof(buf),f); i++)
        if (strcasestr(buf,"retention") || strcasestr(buf,"patch load") ||
            strcasestr(buf,"exit(") || strcasestr(buf,"reset") || strcasestr(buf,"timeout"))
            fprintf(stderr,"mi8gnss-prev: %s",buf);
    fclose(f);
}

static int run_pipeline(void);

int main(int argc, char **argv)
{
    if (argc > 2 || (argc == 2 && strcmp(argv[1], "--enable-location"))) return 2;
    if (argc == 2 && setenv("MI8_GNSS_ENABLE_LOCATION", "1", 1)) return 1;
    if (!character_device("/dev/mi8-gnss-raw") ||
        !character_device("/dev/mi8-gnss-control") ||
        !character_device("/dev/mi8-gnss-standby")) {
        fputs("mi8gnss: BCM kernel device interface unavailable\n", stderr);
        return 1;
    }
    if (argc == 2) replay_gnss();
    signal(SIGTERM, stop);
    signal(SIGINT, stop);
    // Let launchd bring up loopback and locationd before the Android daemons.
    if (argc == 2 || getenv("MI8_GNSS_DELAY_START")) {
        for (unsigned i = 0; i < (getenv("MI8_GNSS_DELAY_START") ? 42u : 7u) && !stopping; i++) sleep(1);
        if (stopping) return 0;
    }
    if (argc == 2) {
        char *args[] = {"/redwood/bin/mi8-gnss", "--mobile-enable", NULL};
        pid_t helper;
        int rc = posix_spawn(&helper, args[0], NULL, NULL, args, environ);
        if (rc) fprintf(stderr, "mi8gnss-launch: mobile spawn=%d\n", rc);
        else {
            for (unsigned i=0; i<60 && !stopping && !finished(&helper, "mobile"); i++) usleep(100000);
            if (helper > 0) terminate(helper);
        }
    }
    for (unsigned attempt=1; attempt<=3 && !stopping; ++attempt) {
        if (attempt>1) {
            for (unsigned i=0; i<5 && !stopping; ++i) sleep(1);
            if (stopping) return 0;
        }
        fprintf(stderr, "mi8gnss-launch: lhd attempt=%u\n", attempt);
        if (run_pipeline() != 2) return stopping ? 0 : 1;
    }
    return stopping ? 0 : 1;
}

/* Retry producer exit or an explicit FIFO idle timeout, at most twice. */
static int run_pipeline(void)
{
    char directory[] = "/private/var/tmp/mi8-gnss.XXXXXXXX";
    if (!mkdtemp(directory)) return 1;
    char data[256], bind[256], fifo_path[256];
    snprintf(data, sizeof(data), "%s/.fifo-probe", directory);
    if (mkfifo(data, 0600)) {
        perror("mi8gnss-launch: APFS mkfifo");
        rmdir(directory);
        return 1;
    }
    int reader = open(data, O_RDONLY | O_NONBLOCK);
    int writer = reader < 0 ? -1 : open(data, O_WRONLY | O_NONBLOCK);
    char byte = 0;
    int passed = writer >= 0 && write(writer, "G", 1) == 1 &&
        read(reader, &byte, 1) == 1 && byte == 'G';
    if (writer >= 0) close(writer);
    if (reader >= 0) close(reader);
    int removed = unlink(data) == 0;
    fprintf(stderr, "mi8gnss-launch: APFS FIFO roundtrip=%d cleanup=%d\n", passed, removed);
    if (!passed || !removed) { rmdir(directory); return 1; }
    snprintf(data, sizeof(data), "%s/mi8-lhd", directory);
    snprintf(bind, sizeof(bind), "/tmp=%s:rw", directory);
    snprintf(fifo_path, sizeof(fifo_path), "%s/mi8-lhd/gpspipe", directory);
    if (mkdir(data, 0700) != 0) return 1;
    snprintf(data, sizeof(data), "%s/mi8-lhd/log", directory);
    if (mkdir(data, 0700)) return 1;
    snprintf(data, sizeof(data), "%s/mi8-lhd/log/lhd", directory);
    if (mkdir(data, 0700)) return 1;
    snprintf(data, sizeof(data), "%s/mi8-lhd/log/gps", directory);
    if (mkdir(data, 0700)) return 1;
    char ready_path[256];
    snprintf(ready_path, sizeof(ready_path), "%s/.bbd-ready", directory);
    if (setenv("MI8_GNSS_READY_PATH", ready_path, 1)) return 1;
    setenv("MI8_GNSS_ANDROID", "1", 1);
    setenv("ISH_BIND_MOUNTS", bind, 1);
    // Use separate LinuxKit instances. The realfs bind shares the vendor FIFOs.
    char *feed[] = {"/redwood/bin/mi8-gnss", "--fifo", fifo_path, NULL};
    pid_t lhd = -1, gps = -1, bridge = -1;
    int console[2];
    if (pipe(console)) return 1;
    if (fcntl(console[0], F_SETFD, FD_CLOEXEC) ||
        fcntl(console[1], F_SETFD, FD_CLOEXEC)) {
        close(console[0]);
        close(console[1]);
        return 1;
    }
    int launch = vendor(&lhd, "/vendor/bin/lhd", "/vendor/lhd.conf", NULL, console[0]);
    close(console[0]);
    if (launch) { close(console[1]); return 1; }
    fprintf(stderr, "mi8gnss-launch: waiting for ESW:READY\n");
    int ready = 0, stalled = 0;
    for (unsigned i = 0; i < 450 && !stopping; i++) {
        if (finished(&lhd, "lhd")) goto cleanup;
        struct stat marker;
        if (lstat(ready_path, &marker) == 0 && S_ISREG(marker.st_mode)) {
            ready = 1;
            break;
        }
        usleep(100000);
    }
    if (!ready) {
        if (!stopping) fprintf(stderr, "mi8gnss-launch: ESW:READY timed out\n");
        goto cleanup;
    }
    fprintf(stderr, "mi8gnss-launch: ESW:READY received\n");
    if (mkfifo(fifo_path, 0600)) {
        perror("mi8gnss-launch: create gpspipe");
        goto cleanup;
    }
    int feed_error = posix_spawn(&bridge, feed[0], NULL, NULL, feed, environ);
    fprintf(stderr, "mi8gnss-launch: preopen gpspipe feed spawn=%d\n", feed_error);
    if (feed_error) { bridge = -1; goto cleanup; }
    if (stopping || vendor(&gps, "/vendor/bin/glgps", "/vendor/gps.xml", "Periodic", -1)) {
        gps = -1;
        goto cleanup;
    }
    for (unsigned i = 0; !stopping; i++) {
        /* Both daemons must stay alive for Periodic mode, even if the
         * vendor process returns success after a firmware reload. */
        if (finished(&lhd, "lhd") || finished(&gps, "glgps")) {
            stalled = 1;
            if (!stopping)
                fprintf(stderr, "mi8gnss-launch: periodic producer ended, restarting subject to attempt limit\n");
            break;
        }
        if (i % 150 == 0 && bridge <= 0) fprintf(stderr, "mi8gnss-launch: waiting for gpspipe\n");
        if (bridge > 0) {
            int ended = finished(&bridge, "feed");
            if (ended) { stalled = ended == 75; break; }
        } else {
            struct stat info;
            if (lstat(fifo_path, &info) == 0) {
                if (!S_ISFIFO(info.st_mode)) break;
                int error = posix_spawn(&bridge, feed[0], NULL, NULL, feed, environ);
                fprintf(stderr, "mi8gnss-launch: feed spawn=%d\n", error);
                if (error) { bridge = -1; break; }
            } else if (errno != ENOENT || i >= 1200) {
                fprintf(stderr, "mi8gnss-launch: gpspipe unavailable errno=%d\n", errno);
                break;
            }
        }
        usleep(bridge > 0 ? 500000 : 100000);
    }
cleanup:
    terminate(bridge);
    terminate(gps);
    close(console[1]);
    terminate(lhd);
    unlink(ready_path);
    if (ready) report_vendor_logs(directory, "gps");
    report_vendor_logs(directory, "lhd");
    if ((!ready || stalled) && !stopping) return 2;
    return stopping ? 0 : 1;
}












