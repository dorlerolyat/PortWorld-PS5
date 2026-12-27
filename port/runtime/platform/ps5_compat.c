// (ps5) Compatibility implementations and stubs for upstream mkw-recomp APIs added after v0.1.13.
// Keeps the PS5 build cleanly separated from desktop-only features (haptics, desktop shell/overlay,
// Linux udmabuf/memfd, power-profiles-daemon, etc.).
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "platform/platform.h"
#include "gfx/nvn/host/gfx_wsys.h"
#include "ui/launcher/libs_fetch.h"
#include "ui/menu/menu.h"
#include "ui/overlay/overlay.h"
#include "ui/shell/registry/registry.h"
#include "ui/shell/registry/registry_tex.h"

// ---- PortWorld-PS5 internal globals/helpers referenced by ps5_log.c / ps5_mem.c / ps5_sys.c
volatile uint64_t rt_hitch[3];
uint64_t nvn_agl_tex_pool_base, nvn_agl_tex_pool_size;
extern void kern_dump_threads(void);
void kern_threads_log(const char *why) {
    rt_log("hang: %s (dumping guest threads)", why ? why : "?");
    kern_dump_threads();
}

// ---- platform.h additions
uint64_t plat_page_size(void) { return 16384; }
uint64_t plat_mem_loose_pages(uint64_t addr, uint64_t n) { (void)addr, (void)n; return 0; }
void *plat_mem_alloc_lazy(size_t n) { return plat_mem_alloc(n); }
int plat_mem_drop(uint64_t addr, uint64_t n) { (void)addr, (void)n; return 0; }
void plat_mem_name(const void *p, size_t n, const char *name) { (void)p, (void)n, (void)name; }
int64_t plat_mem_resident(const void *p, size_t n) { (void)p, (void)n; return -1; }
int plat_shared_open(uint64_t size, PlatShared *s, const char **why) {
    (void)size, (void)s;
    if (why) *why = "unsupported on PS5";
    return 0;
}
void plat_shared_close(PlatShared *s) { (void)s; }
int plat_mem_share(uint64_t addr, uint64_t n, const PlatShared *s, uint64_t off) {
    (void)addr, (void)n, (void)s, (void)off;
    return 0;
}
uint8_t *plat_mem_shared_at(uint64_t addr) { (void)addr; return NULL; }

uint64_t plat_cpu_slow(void) { return 0; }
uint64_t plat_cpu_l3_of(int cpu) { return (cpu >= 0 && cpu < 8) ? (uint64_t)(cpu / 4) : 0; }
int plat_intr_doing(PlatIntr *t, char *out, size_t cap) {
    (void)t;
    if (out && cap) out[0] = 0;
    return 0;
}
void plat_thread_set_priority_tid(uint32_t tid, int prio) { (void)tid, (void)prio; }
int plat_thread_realtime(void) { return 0; }
void plat_thread_realtime_end(void) {}
int plat_threads_cpu(PlatThreadCpu *out, int cap) { (void)out, (void)cap; return 0; }

int plat_start_again(void) { return -1; }
void plat_wait_process(uint32_t pid, uint32_t timeout_ms) { (void)pid, (void)timeout_ms; }
void plat_exec_fresh(void) {}
int plat_guard_run(void (*fn)(void *arg), void *arg, PlatCrash *why) {
    (void)why;
    if (fn) fn(arg);
    return 1;
}
int plat_shadow_stack(unsigned *flags) {
    if (flags) *flags = 0;
    return 0;
}

int plat_append_sync(PlatAppend *f) { (void)f; return 1; }
PlatFile *plat_file_scratch(const char *dir) { (void)dir; return NULL; }
int64_t plat_file_fs_free(PlatFile *f) { (void)f; return -1; }
int plat_fs_real_path(const char *path, char *out, size_t cap) {
    if (!path || !out || !cap) return 0;
    size_t n = strlen(path);
    if (n >= cap) return 0;
    memcpy(out, path, n + 1);
    return 1;
}
int plat_dir_list(const char *dir, int (*cb)(const PlatDirEntry *e, void *ctx), void *ctx) {
    if (!dir || !cb) return PLAT_DIR_ERROR;
    DIR *d = opendir(dir);
    if (!d) return errno == ENOENT ? PLAT_DIR_MISSING : errno == EACCES ? PLAT_DIR_DENIED : PLAT_DIR_ERROR;
    struct dirent *de;
    char full[4096];
    while ((de = readdir(d))) {
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
        PlatDirEntry e;
        memset(&e, 0, sizeof e);
        e.name = de->d_name;
        e.hidden = de->d_name[0] == '.';
        snprintf(full, sizeof full, "%s/%s", dir, de->d_name);
        struct stat st;
        if (stat(full, &st) == 0) {
            e.dir = S_ISDIR(st.st_mode);
            e.size = (uint64_t)st.st_size;
            e.mtime = (int64_t)st.st_mtime;
        }
        if (!cb(&e, ctx)) break;
    }
    closedir(d);
    return PLAT_DIR_OK;
}

int plat_open_url(const char *url) { (void)url; return 0; }
void plat_lib_read_ahead(const void *code) { (void)code; }
int plat_power_hold(const char *profile, const char *reason, const char *app, char *why, size_t n) {
    (void)profile, (void)reason, (void)app;
    if (why && n) snprintf(why, n, "unsupported on PS5");
    return 0;
}
void plat_power_release(void) {}
PlatLoad *plat_load_open_cpu(void) { return NULL; }
uint64_t plat_gpu_process_vram_mib(void) { return 0; }
void plat_commit_info(uint64_t *used_mib, uint64_t *limit_mib) {
    if (used_mib) *used_mib = 0;
    if (limit_mib) *limit_mib = 0;
}
void plat_heap_stats(uint64_t *in_use, uint64_t *free_bytes, uint64_t *mapped) {
    if (in_use) *in_use = 0;
    if (free_bytes) *free_bytes = 0;
    if (mapped) *mapped = 0;
}
size_t plat_private_census(char *out, size_t cap) {
    if (out && cap) out[0] = 0;
    return 0;
}

// ---- Window / Wsys / Desktop libs stubs
const char *gfx_window_failed(void) { return NULL; }
int gfx_window_fullscreen_modes(char (*vals)[24], int max) { (void)vals, (void)max; return 0; }
void gfx_window_request_restart(void) {}
void gfx_window_request_to_start(void) {}
int wsys_hdr_of(void *window, float *sdr_white, float *headroom) {
    (void)window, (void)sdr_white, (void)headroom;
    return 0;
}
void libs_fetch_start(const char *features) { (void)features; }
LibsState libs_state(void) {
    LibsState s;
    memset(&s, 0, sizeof s);
    return s;
}

// ---- Desktop overlay & plugin UI registry stubs (not compiled on PS5)
int overlay_wanted(void) { return 0; }
int overlay_popup_opens(void) { return 0; }
int overlay_switch(void) { return 0; }
void overlay_fonts(float scale) { (void)scale; }
void overlay_fonts_uploaded(void) {}
int overlay_frame(const MenuTarget *t, int open) { (void)t, (void)open; return 0; }
int overlay_picture_height(int picture_h) { return picture_h; }
int overlay_can_redraw(void) { return 0; }
int overlay_active_for_menu_fps(void) { return 0; }

size_t ui_str_copy(char *dst, size_t cap, const char *src) {
    if (!dst || !cap) return 0;
    if (!src) { dst[0] = 0; return 0; }
    size_t n = strlen(src);
    if (n >= cap) n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = 0;
    return n;
}
size_t ui_str_format(char *dst, size_t cap, const char *text, const char *const *names, const char *const *values, int n) {
    (void)names, (void)values, (void)n;
    return ui_str_copy(dst, cap, text);
}
int ui_reg_owner_open(uint32_t owner, const char *name) { (void)owner, (void)name; return 0; }
void ui_reg_owner_close(uint32_t owner) { (void)owner; }
void ui_reg_owner_on_fault(uint32_t owner, void (*cb)(void *user), void *user) { (void)owner, (void)cb, (void)user; }
uint32_t ui_reg_set(const UiReg *r, const char **why) {
    (void)r;
    if (why) *why = "unsupported on PS5";
    return 0;
}
int ui_reg_remove(uint32_t owner, uint32_t kind, const char *id) { (void)owner, (void)kind, (void)id; return 0; }
void ui_reg_invalidate(void) {}
uint32_t ui_reg_ask(const UiAsk *a, const char **why) {
    (void)a;
    if (why) *why = "unsupported on PS5";
    return 0;
}
int ui_reg_doc_set(uint32_t owner, const char *id, const char *utf8, size_t len, const char **why) {
    (void)owner, (void)id, (void)utf8, (void)len;
    if (why) *why = "unsupported on PS5";
    return 0;
}
int ui_reg_nav_request(uint32_t owner, const char *page_id) { (void)owner, (void)page_id; return 0; }
int ui_reg_popup_request(uint32_t owner, const char *page_id, const char **why) {
    (void)owner, (void)page_id;
    if (why) *why = "unsupported on PS5";
    return 0;
}
void ui_reg_notice(uint32_t owner, uint32_t kind, const char *detail) { (void)owner, (void)kind, (void)detail; }
void ui_reg_set_log(void (*line)(const char *text)) { (void)line; }
const char *ui_reg_i18n(const char *key) { return key ? key : ""; }
void ui_reg_set_mod_text(const char *(*text)(uint32_t owner, const char *key), const char *(*language)(void)) {
    (void)text, (void)language;
}
void ui_reg_set_textures(const UiTextures *t) { (void)t; }
void ui_reg_set_guard(int on) { (void)on; }
uint32_t ui_tex_create(uint32_t owner, int width, int height, const uint8_t *rgba, int row_bytes, int flags) {
    (void)owner, (void)width, (void)height, (void)rgba, (void)row_bytes, (void)flags;
    return 0;
}
int ui_tex_update(uint32_t owner, uint32_t texture, const uint8_t *rgba, int row_bytes) {
    (void)owner, (void)texture, (void)rgba, (void)row_bytes;
    return 0;
}
void ui_tex_destroy(uint32_t owner, uint32_t texture) { (void)owner, (void)texture; }
