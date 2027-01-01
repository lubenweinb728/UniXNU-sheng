// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

constexpr unsigned kLegacyHead = 8200, kLegacyTail = 8208, kRequestPrev = 4048, kRequestMasks = 1144,
                   kRequestSurfaces = 3336, kRequestNext = 4040;
struct OriginalLegacySwapRequest {
    char pad[4040];
    OriginalLegacySwapRequest *next;
    OriginalLegacySwapRequest **prev;
};
using R = OriginalLegacySwapRequest;
struct Layer {
    struct Video {
        bool on = false;
        bool enabled() const { return on; }
    } video;
    bool active = false, updated = false, surface = false;
};
struct ValidatedPlan {
    bool valid = true;
    R *request = nullptr;
    uint64_t seq = 1;
    bool blank = false, bgUpdated = false;
    uint64_t validatedAtUs = 1;
    Layer layers[4];
};
volatile uint32_t sheng_dpu_policy[16] = {2};
struct Board {

    char pad[8192] = {};
    R *current = nullptr, *head = nullptr, **tail = &head;
    struct State {
        bool planLock = true;
        Layer curLayerState[4] = {};
        bool dedicatedCursor = true;
        unsigned maxLayers = 4;
        bool activeRequest = false, needsWakeFrame = false;
        ValidatedPlan plans[32];
    } state, *ml = &state;
    bool directBoot = false, unconfirmedSlotMask = false;
    bool transferred = false, latchRequest = false, gpuRequest = false, stagedRequest = false,
         gopTimedPresent = true, panelPowerOff = false, standbyRequested = false, sleeping = false,
         gate = true, locked = false;
    struct Pin {
        bool a = false;
        bool active() { return a; }
        bool hasDeferredRetire() { return false; }
    } snapshotPin;
    R *fenceFor = nullptr, *deferred = nullptr;
    bool early = false;
    bool presentNotDue(const R *r, bool preview) {
        assert(preview && !locked && r != head);
        return gopTimedPresent && early;
    }
    uint64_t now = 20000;
    uint64_t nowUs() { return now; }
    bool systemSleepingNow() { return sleeping; }
    R *familyCurrentSwap() { return current; }
    Board *getWorkLoop() { return this; }
    bool inGate() { return gate; }
    bool isConfirmedDeferred(const R *r) { return deferred == r; }
    int mlLock() {
        assert(!locked);
        locked = true;
        return 1;
    }
    void mlUnlock(int) {
        assert(locked);
        locked = false;
    }
    R *pendingSwapRequest() { return head; }
    R *queuedAfter(const R *r) { return r->next; }
    R req[10] = {};
    void setup(int n, int base) {
        cursorCredit = true;
        for (int i = 0; i < n; i++) {
            *tail = &req[i];
            req[i].prev = tail;
            tail = &req[i].next;
            uint32_t mask = i == base ? 1 : 8;
            memcpy(req[i].pad + kRequestMasks, &mask, 4);
            const void *surface = &req[i];
            memcpy(req[i].pad + kRequestSurfaces + (i == base ? 0 : 24), &surface, 8);
            // Only the desktop has a validation plan. Cursor adoption happens later.
            auto &p = ml->plans[i];
            p.request = i == base ? &req[i] : nullptr;
            p.seq = 0;
            p.layers[i == base ? 0 : 3] = {{false}, true, true, true};
        }
    }
    void verify(int n, int promoted) {
        R **p = &head;
        for (int i = 0; i < n; i++) {
            int expected = i == 0 ? promoted : (i <= promoted ? i - 1 : i);
            assert(*p == &req[expected] && (*p)->prev == p);
            p = &(*p)->next;
        }
        assert(tail == p && !*tail && !locked);
    }
#include "ShengDpu9Queue.inc"
};
int main() {
    for (int n = 1; n <= 10; ++n)
        for (int base = 0; base < n; ++base) {
            Board d;
            d.setup(n, base);
            d.scheduleDesktop();
            d.verify(n, base < 8 ? base : 0);
        }
    {
        Board d;
        d.setup(2, 1);
        d.early = true;
        d.scheduleDesktop();
        d.verify(2, 0);
        assert(d.cursorCredit && sheng_dpu_policy[15] == 1);
        d.early = false;
        d.scheduleDesktop();
        d.verify(2, 1);
    }
    for (int test = 0; test < 16; ++test) {
        Board d;
        d.setup(4, 2);
        auto &p = d.ml->plans[2];
        switch (test) {
        case 0:
            d.gate = false;
            break;
        case 1:
            d.latchRequest = true;
            break;
        case 2:
            d.fenceFor = d.head;
            break;
        case 3:
            p.valid = false;
            break;
        case 4:
            p.validatedAtUs = d.now - 8332;
            break;
        case 5:
            d.deferred = &d.req[1];
            break;
        case 6:
            d.early = true;
            break;
        case 7:
            d.cursorCredit = false;
            break;
        case 8:
            d.ml->dedicatedCursor = false;
            break;
        case 9:
            p.layers[0].video.on = true;
            break;
        case 10:
            memset(d.req[1].pad + kRequestSurfaces + 24, 0, 8);
            break;
        case 11:
            sheng_dpu_policy[0] = 1;
            break;
        case 12:
            sheng_dpu_policy[0] = 0;
            break;
        case 13:
            d.req[3].prev = nullptr;
            break;
        case 14:
            d.req[1].pad[kRequestMasks] = 2;
            break;
        case 15:
            d.current = &d.req[5];
            break;
        }
        d.scheduleDesktop();
        if (test == 13)
            d.req[3].prev = &d.req[2].next;
        d.verify(4, 0);
        sheng_dpu_policy[0] = 2;
    }
    Board d;
    d.setup(2, 1);
    d.now = 8334;
    d.cursorCredit = false;
    for (int i = 0; i < 12000; ++i) {
        d.scheduleDesktop();
        d.verify(2, 0);
        d.recordSubmission(d.ml->plans[0]);
        d.scheduleDesktop();
        d.verify(2, 1);
        d.recordSubmission(d.ml->plans[1]);
        assert(!d.cursorCredit);
        d.head = nullptr;
        d.tail = &d.head;
        d.req[1].next = nullptr;
        d.setup(2, 1);
        d.cursorCredit = false;
    }
    puts("PASS cursor arbitration, queue links, guards and 12000 contention cycles");
}
