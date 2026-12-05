/* pg_remote.c - local control channel for the web remote (tools/pgweb.c).
 *
 * Off unless $PG_REMOTE=1 (tools/pg sets it for the menu and the games it starts). No network here: the runtime
 * only reads text lines from a named pipe in a private tmpfs directory and, on request, writes a small picture of
 * the canvas next to it. The web server is a separate program that the parent chooses to run.
 *
 *   <dir>/in         named pipe, one command per line (see remote_tick() in pg.c)
 *   <dir>/info       the id of the program that is running (exists only while it runs)
 *   <dir>/frame.bmp  the last requested picture (written to a temp name, then renamed)
 * <dir> is /dev/shm/pg-remote-<uid>, mode 0700.
 */
#include "pg_internal.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

static int  fd = -1;
static char dir[96], buf[1024];
static int  buf_n;

bool pg_remote_start(const char *id)
{
    char path[160];
    snprintf(dir, sizeof dir, "/dev/shm/pg-remote-%u", (unsigned)getuid());
    if (mkdir(dir, 0700) != 0 && errno != EEXIST) { snprintf(dir, sizeof dir, "/tmp/pg-remote-%u", (unsigned)getuid()); if (mkdir(dir, 0700) != 0 && errno != EEXIST) return false; }
    struct stat st;
    if (stat(dir, &st) != 0 || st.st_uid != getuid() || !S_ISDIR(st.st_mode)) return false;      /* somebody else's: leave it */
    snprintf(path, sizeof path, "%s/in", dir);
    if (mkfifo(path, 0600) != 0 && errno != EEXIST) return false;
    fd = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);        /* O_RDWR: no end-of-file when a writer goes away */
    if (fd < 0) return false;
    if (fstat(fd, &st) != 0 || !S_ISFIFO(st.st_mode)) { close(fd); fd = -1; return false; }
    char junk[256];
    while (read(fd, junk, sizeof junk) > 0) { }              /* commands meant for the previous program */
    snprintf(path, sizeof path, "%s/info", dir);
    FILE *f = fopen(path, "w");
    if (f) { fprintf(f, "%s\n", id ? id : ""); fclose(f); }
    buf_n = 0;
    return true;
}

/* Next complete command line (without the newline), or false when there is none this tick. */
bool pg_remote_line(char *out, size_t cap)
{
    if (fd < 0) return false;
    for (;;) {
        char *nl = memchr(buf, '\n', (size_t)buf_n);
        if (nl) {
            size_t n = (size_t)(nl - buf);
            size_t c = n < cap - 1 ? n : cap - 1;
            memcpy(out, buf, c); out[c] = 0;
            buf_n -= (int)n + 1;
            memmove(buf, nl + 1, (size_t)buf_n);
            return true;
        }
        if (buf_n == (int)sizeof buf) buf_n = 0;             /* an over-long line: drop it */
        ssize_t r = read(fd, buf + buf_n, sizeof buf - (size_t)buf_n);
        if (r <= 0) return false;
        buf_n += (int)r;
    }
}

/* Write a w x h ARGB8888 picture as a 24-bit BMP, atomically. */
void pg_remote_frame(const uint32_t *px, int w, int h)
{
    if (fd < 0) return;
    char tmp[160], path[160];
    snprintf(tmp, sizeof tmp, "%s/frame.tmp", dir);
    snprintf(path, sizeof path, "%s/frame.bmp", dir);
    FILE *f = fopen(tmp, "wb");
    if (!f) return;
    int row = (w * 3 + 3) & ~3;
    uint32_t size = 54u + (uint32_t)row * (uint32_t)h;
    uint8_t hd[54] = { 'B', 'M' };
    hd[2] = (uint8_t)size; hd[3] = (uint8_t)(size >> 8); hd[4] = (uint8_t)(size >> 16); hd[5] = (uint8_t)(size >> 24);
    hd[10] = 54; hd[14] = 40;
    hd[18] = (uint8_t)w; hd[19] = (uint8_t)(w >> 8); hd[22] = (uint8_t)h; hd[23] = (uint8_t)(h >> 8);
    hd[26] = 1; hd[28] = 24;
    fwrite(hd, 1, 54, f);
    uint8_t line[1024 * 3 + 4];
    if (w > 1024) { fclose(f); return; }
    memset(line, 0, sizeof line);
    for (int y = h - 1; y >= 0; y--) {
        const uint32_t *s = px + (size_t)y * (size_t)w;
        for (int x = 0; x < w; x++) { line[x * 3] = (uint8_t)s[x]; line[x * 3 + 1] = (uint8_t)(s[x] >> 8); line[x * 3 + 2] = (uint8_t)(s[x] >> 16); }
        fwrite(line, 1, (size_t)row, f);
    }
    if (fclose(f) == 0) rename(tmp, path);
}

void pg_remote_stop(void)
{
    if (fd < 0) return;
    char path[160];
    snprintf(path, sizeof path, "%s/info", dir); unlink(path);
    snprintf(path, sizeof path, "%s/frame.bmp", dir); unlink(path);
    close(fd); fd = -1;
}
