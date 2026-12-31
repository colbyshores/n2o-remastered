/* The program's own updates, by the library that the sibling ports share (third_party/3ds-updater), behind the plain calls of
 * n2o/platform.h. The library speaks its own language, so this one file does too.
 *
 * Only the installed title has it: a .3dsx cannot replace itself. One check a start, on the library's thread. While it is up it
 * holds 1.1 MB of the main heap (up to 1.5 MB more in a download) and the socket service, which a network game needs as well, so it goes as soon as there is
 * nothing to offer, and before a level is loaded for play or a network game begins. */
#include "3ds_updater/updater.h"

extern "C" {
#include "n2o/platform.h"
#include "port_3ds.h"
}
#include "n2o_version.h"

#include <3ds.h>
#include <stdio.h>
#include <string.h>

#define DIR "sdmc:/3ds/n2o"
#define ITEM "n2o-3ds"
#define META "https://archive.org/metadata/" ITEM
#define FILE_URL "https://archive.org/download/" ITEM "/n2o.cia"
#define GITHUB "https://api.github.com/repos/colbyshores/n2o-remastered/releases/latest"

static const UpdaterHostInfo k_host = {
    DIR, DIR "/updater.cfg", DIR "/updater_ca.pem", DIR "/update_tmp.cia", META, FILE_URL, "n2o.cia", GITHUB,
    "User-Agent: N2O-3DS-Updater/1.0 (Nintendo 3DS)",
};

static bool up, asked;                  /* asked: the player said yes, so from now on a failure is told */
static bool failed;

/* ---- what the library asks of its host ---- */

/* As every thread that uses floats: flush to zero, default NaN. */
void updater_host_thread_init(void)
{
    unsigned fpscr;
    __asm__ volatile("vmrs %0, fpscr" : "=r"(fpscr));
    __asm__ volatile("vmsr fpscr, %0" : : "r"(fpscr | 3u << 24));
}

/* A file of its own, because the check runs on another thread than plat_log's callers. */
void updater_host_log(const char *message)
{
    FILE *f = message ? fopen(DIR "/updater.log", "a") : nullptr;
    if (!f)
        return;
    const size_t n = strlen(message);
    fprintf(f, "%s%s", message, n && message[n - 1] == '\n' ? "" : "\n");
    fclose(f);
}

void updater_host_local_version(int out[3])
{
    out[0] = N2O_VERSION_MAJOR;
    out[1] = N2O_VERSION_COUNTER;
    out[2] = 0;
}

/* The library asks before it checks, and is told yes here once; the file is the player's to change. */
static void first_settings(void)
{
    FILE *f = fopen(k_host.cfg_path, "rb");
    if (!f && (f = fopen(k_host.cfg_path, "wb")))
        fputs("# Updates of N2O. checked=0: never look for one.\n"
              "checked=1\n"
              "timeout_sec=30\n"
              "# archive.org is asked first, GitHub only when it does not answer.\n"
              "archive_url=" META "\n"
              "archive_download_url=" FILE_URL "\n"
              "github_url=" GITHUB "\n"
              "ca_path=" DIR "/updater_ca.pem\n"
              "# what is installed (written after an update)\n"
              "installed_size=0\n"
              "installed_mtime=0\n", f);
    if (f)
        fclose(f);
}

/* ---- n2o/platform.h ---- */

extern "C" void update_begin(void)
{
    if (up || envIsHomebrew())
        return;
    remove(DIR "/updater.log");
    first_settings();
    up = updater_init(&k_host);
    if (up)
        updater_start_check();
    plat_log("update: version %s, %s", N2O_VERSION, up ? "asking for a newer one" : "no check");
}

extern "C" void plat_update_do(n2o_update_wish wish)
{
    if (!up)
        return;
    switch (wish) {
    case N2O_UPDATE_INSTALL:
        asked = true;
        updater_start_install();
        break;
    case N2O_UPDATE_CANCEL:
        updater_cancel();
        break;
    case N2O_UPDATE_RESTART:
        updater_relaunch();             /* the new version starts when this one has ended as always */
        break;
    case N2O_UPDATE_DROP:
        updater_shutdown();
        up = false;
        plat_log("update: done with it");
        break;
    }
}

extern "C" n2o_update plat_update(void)
{
    n2o_update u = { N2O_UPDATE_NONE, 0 };
    if (failed)
        u.state = N2O_UPDATE_FAILED;
    if (!up)
        return u;
    switch (updater_status()) {
    case UpdaterStatus::UpdateAvailable:
        u.state = asked ? N2O_UPDATE_LOADING : N2O_UPDATE_OFFERED;      /* the thread takes a moment to begin */
        break;
    case UpdaterStatus::Downloading: {
        uint64_t done = 0, all = 0;
        updater_get_progress(&done, &all);
        const float part = all ? (float)(uint32_t)(done >> 8) / (float)(uint32_t)(all >> 8) : 0.0f;
        u.state = N2O_UPDATE_LOADING;
        u.percent = part < 0.99f ? (int)(100.0f * part) : 99;
        break;
    }
    case UpdaterStatus::Installing:
        u.state = N2O_UPDATE_INSTALLING;
        u.percent = 100;
        break;
    case UpdaterStatus::ReadyToRelaunch:
        u.state = N2O_UPDATE_READY;
        u.percent = 100;
        break;
    case UpdaterStatus::Failed: case UpdaterStatus::UpToDate: case UpdaterStatus::Cancelled:
        failed = asked && updater_status() == UpdaterStatus::Failed;
        plat_update_do(N2O_UPDATE_DROP);
        break;
    default:
        break;
    }
    return u;
}
