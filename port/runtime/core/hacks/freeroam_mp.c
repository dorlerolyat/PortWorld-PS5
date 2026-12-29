// Local 2P/3P/4P split-screen Free Roam (MKW_FREEROAM_MP=1, MKW_FREEROAM_PLAYERS=0|2|3|4).
//
// In MKW 1.9.0, ReadyFreeRun (main+0x1d0af50) already supports 1/2/4-way split-screen viewports
// (main+0x992aa0) and LobbyMain / PartsSelectEx / CreateSessionSelectSeq handle up to 4 local
// players, but the Title Menu's LAN Play row only exposes 1P and 2P sub-buttons.
//
// Hooking TitleMenuMain's message handler (vtable slot 17, main+0xdb65c0) lets us:
//   1. Selecting LAN Play -> 2P automatically upgrades the local player count (+0x2c) to match
//      the number of connected controllers (2P, 3P, or 4P), or MKW_FREEROAM_PLAYERS if set.
//   2. Holding L1 while selecting Multiplayer -> 2P / 3P / 4P redirects the mode (+0x30) to
//      LAN Play (3) with that exact player count (2, 3, or 4), so players can pick 2P/3P/4P
//      explicitly even when more controllers are connected.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cfg.h"
#include "hacks.h"
#include "host.h"
#include "input.h"
#include "ui/menu/menu.h"
#include "version.h"

#define TITLE_MSG_SLOT 17
#define TITLE_MSG_FN_190 0xdb65c0ull
#define BTN_L1 (1ull << 6)

static uint64_t orig_title_msg;

static int env_on(const char *name) {
    const char *v = cfg_get(name);
    if (!v || !*v) return 0;
    return strcmp(v, "0") && strcasecmp(v, "off") && strcasecmp(v, "false") && strcasecmp(v, "no");
}

static int connected_players(void) {
    uint32_t mask = input_player_mask();
    int n = 0;
    for (int i = 0; i < 4; i++)
        if (mask & (1u << i)) n++;
    return n < 1 ? 1 : n;
}

static void host_title_msg(Cpu *c) {
    uint64_t node = c->x[0];
    uint8_t was_confirmed = *(const uint8_t *)(uintptr_t)(node + 0x34);
    uint8_t was_freerun = *(const uint8_t *)(uintptr_t)(node + 0x29);
    rt_call(c, orig_title_msg, 8, c->x[0], c->x[1], c->x[2], c->x[3], c->x[4], c->x[5], c->x[6], c->x[7]);
    uint8_t now_confirmed = *(const uint8_t *)(uintptr_t)(node + 0x34);
    uint8_t now_freerun = *(const uint8_t *)(uintptr_t)(node + 0x29);

    int pads = connected_players();
    const char *fp = cfg_get("MKW_FREEROAM_PLAYERS");
    int forced = fp && *fp ? atoi(fp) : 0;

    // Regular "Free Roam" button on Title Menu (SimpleFreerun, node+0x29):
    // When 2-4 controllers are connected (or MKW_FREEROAM_PLAYERS is set), route straight
    // into LAN Play with that player count so players can create a split-screen Free Roam room.
    if (!was_freerun && now_freerun == 1) {
        uint32_t want = (forced >= 2 && forced <= 4) ? (uint32_t)forced : (uint32_t)pads;
        if (want >= 2) {
            *(uint8_t *)(uintptr_t)(node + 0x29) = 0;
            *(uint32_t *)(uintptr_t)(node + 0x2c) = want;
            *(uint32_t *)(uintptr_t)(node + 0x30) = 3;
            *(uint8_t *)(uintptr_t)(node + 0x34) = 1;
            rt_log("freeroam_mp: Title Free Roam -> %uP LAN Free Roam (pads=%d, forced=%d)", want, pads, forced);
            char msg[96];
            snprintf(msg, sizeof msg, "Free Roam: %uP Split-Screen (Create Room)", want);
            menu_notice(msg, 6);
        }
        return;
    }

    if (was_confirmed || now_confirmed != 1) return;

    uint32_t *players = (uint32_t *)(uintptr_t)(node + 0x2c);
    uint32_t *mode = (uint32_t *)(uintptr_t)(node + 0x30);
    uint64_t btns = 0;
    int32_t lx = 0, ly = 0, rx = 0, ry = 0;
    input_poll_player(0, &btns, &lx, &ly, &rx, &ry);
    int hold_l1 = (btns & BTN_L1) != 0;

    if (*mode == 3 && *players == 2) {
        uint32_t want = (forced >= 2 && forced <= 4) ? (uint32_t)forced : (uint32_t)(pads >= 2 ? pads : 2);
        if (want != *players) {
            *players = want;
            rt_log("freeroam_mp: LAN Play 2P -> %uP (pads=%d, forced=%d)", want, pads, forced);
            char msg[96];
            snprintf(msg, sizeof msg, "Free Roam: %uP LAN Room", want);
            menu_notice(msg, 5);
        } else {
            rt_log("freeroam_mp: LAN Play 2P kept at 2P (pads=%d, forced=%d)", pads, forced);
        }
    } else if (*mode == 0 && *players >= 2 && *players <= 4 && hold_l1) {
        *mode = 3;
        rt_log("freeroam_mp: Multiplayer %uP + L1 -> %uP LAN Free Roam (pads=%d)", *players, *players, pads);
        char msg[96];
        snprintf(msg, sizeof msg, "Free Roam: %uP LAN Room (L1)", *players);
        menu_notice(msg, 5);
    }
}

void freeroam_mp_init(void) {
    if (!env_on("MKW_FREEROAM_MP")) return;
    const RtVersion *v = rt_version();
    if (v->number != 190) return;

    uint64_t title_vt = 0;
    for (int k = 0; k < RT_RACE_EVENTS && v->race_events[k].name_slot; k++)
        if (!strcmp(v->race_events[k].name, "TitleMenuMain")) title_vt = v->race_events[k].name_slot;
    if (!title_vt) return;

    uint64_t *slot = (uint64_t *)(uintptr_t)rt_main_addr(title_vt + 8u * TITLE_MSG_SLOT);
    if (*slot != rt_main_addr(TITLE_MSG_FN_190)) {
        rt_log("freeroam_mp: TitleMenuMain slot %d is %#llx (expected %#llx): hook skipped", TITLE_MSG_SLOT,
               (unsigned long long)*slot, (unsigned long long)rt_main_addr(TITLE_MSG_FN_190));
        return;
    }
    orig_title_msg = *slot;
    *slot = hostfn_register("<freeroam_mp: title menu msg>", host_title_msg);
    rt_log("freeroam_mp: 2P/3P/4P Free Roam enabled (LAN Play -> 2P auto-scales to connected pads; L1 + Multiplayer 2P/3P/4P picks exact count)");
}
