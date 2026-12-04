/* VCPE log file (see vcpe_log.h). */

/* A text log next to the EBOOT, for test builds and bug reports. By default every line is flushed to the memory stick
 * at once, so the log survives a crash; vcpe_log_buffered(1) skips that (much faster when logging a lot, but the last
 * lines may be lost in a crash).
 *
 * 5.6: the file gets a 16 KB stdio buffer, so buffered logging reaches the memory stick in a few large writes instead
 * of one per 1 KB (newlib's default), and vcpe_fatal's lines share the same writer. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "vcpe_sys.h"
#include "vcpe_log.h"
#include "vcpe_plat.h"

/* 5.6: under Vain's Dev Platform (weak: only when vcpe_vdp is linked) each line also goes to VDP, which writes it
 * on its own thread (and to the PC over USB). VDP has every line even if the game crashes, so the game's own file
 * is then buffered: no memory stick write per line on the game's thread. */
int vcpe_vdp_present(void) __attribute__((weak));
int vcpe_vdp_log(const char *text, int len) __attribute__((weak));
static int to_vdp(void) { return vcpe_vdp_present && vcpe_vdp_log && vcpe_vdp_present(); }

#define LOG_BUFFER 16384

static FILE *logf_;
static int buffered;
static char buffer[LOG_BUFFER];
/* One writer at a time. Engine threads (the video decoder, the sound reader) log too, and newlib's FILE is not
 * safe to share between PSP threads without a lock: two lines at once could leave the file handle broken and every
 * later line lost (seen on hardware: a log that stopped while the game kept running). */
static int lock = -1;
static void lock_take(void) { if (lock >= 0) vcpe_sema_wait(lock); }
static void lock_give(void) { if (lock >= 0) vcpe_sema_signal(lock); }

int vcpe_log_open(const char *file)
{
    char p[300];
    vcpe_path(p, sizeof p, file);
    vcpe_log_close();
    if (lock < 0)
        lock = vcpe_sema_new("vcpe_log", 1, 1);
    logf_ = fopen(p, "w");
    if (!logf_)
        return -1;
    setvbuf(logf_, buffer, _IOFBF, sizeof buffer);
    if (to_vdp())
        buffered = 1;
    return 0;
}

/* End a line: unbuffered mode (or force) pushes it to the memory stick now. */
static void end_line(int force)
{
    fputc('\n', logf_);
    if (force || !buffered)
        fflush(logf_);
}

void vcpe_log(const char *fmt, ...)
{
    if (!logf_)
        return;
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    lock_take();
    if (logf_) {
        fputs(line, logf_);
        end_line(0);
    }
    lock_give();
    if (to_vdp()) {
        int n = (int)strlen(line);
        if (n < (int)sizeof line - 1) line[n++] = '\n';
        vcpe_vdp_log(line, n);
    }
}

/* vcpe_fatal writes its message here before it takes the screen (weak link in vcpe_sys): always flushed. */
void vcpe_log_line(const char *s)
{
    if (!logf_)
        return;
    lock_take();
    if (logf_) {
        fputs(s, logf_);
        end_line(1);
    }
    lock_give();
}

void vcpe_log_buffered(int on)
{
    buffered = on;
    if (!on)
        vcpe_log_flush();
}

void vcpe_log_flush(void)
{
    if (logf_)
        fflush(logf_);
}

int vcpe_log_is_open(void) { return logf_ != 0; }

void vcpe_log_close(void)
{
    if (logf_)
        fclose(logf_);
    logf_ = 0;
}
