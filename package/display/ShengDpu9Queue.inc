// SPDX-License-Identifier: BSD-2-Clause-Patent
// Inside NativeLegacyDisplay. The family owns the TAILQ under its work loop gate.
    bool cursorCredit; // IOKit zero-allocates the instance.
    static void queueCount(unsigned slot) {
        __atomic_fetch_add(sheng_dpu_policy+slot,1u,__ATOMIC_RELAXED);
    }
    void recordSubmission(const ValidatedPlan &plan) {
        const auto &layers=plan.layers;
        cursorCredit=false;
        if(plan.blank || layers[1].updated || layers[2].updated ||
           layers[0].updated==layers[3].updated)return;
        const bool cursor=layers[3].updated;
        cursorCredit=cursor && layers[3].active && !plan.bgUpdated;
        if(!__atomic_load_n(sheng_dpu_policy,__ATOMIC_RELAXED))return;
        queueCount(cursor?5:4);
        const auto now=nowUs();
        if(plan.validatedAtUs && now>plan.validatedAtUs && now-plan.validatedAtUs>100000)
            queueCount(cursor?7:6);
    }

    void scheduleDesktop() {
        const auto mode=__atomic_load_n(sheng_dpu_policy,__ATOMIC_ACQUIRE);
        if(!mode || !ml || !ml->dedicatedCursor || ml->maxLayers!=4)return;
        auto *loop=getWorkLoop();
        if(!loop || !loop->inGate()){queueCount(9);return;}
        const auto *first=pendingSwapRequest();
        if(!first || !queuedAfter(first))return;
        queueCount(1);
        if(directBoot || unconfirmedSlotMask || latchRequest || gpuRequest || stagedRequest ||
           ml->activeRequest || familyCurrentSwap() || snapshotPin.active() ||
           snapshotPin.hasDeferredRetire() || ml->needsWakeFrame ||
           panelPowerOff || standbyRequested || systemSleepingNow()) {
            queueCount(10);
            return;
        }
        if(!cursorCredit){queueCount(8);return;}

        // Cursor requests can be adopted at dispatch, without a stored plan or
        // sequence number. Inspect immutable update masks without adopting them.
        // Stop at the first other request. Never cross a hide, blank or overlay.
        auto link=[](const void *p,unsigned off) {
            return static_cast<const unsigned char *>(p)+off;
        };
        auto read=[&](const void *p,unsigned off) {
            const void *v=nullptr;
            memcpy(&v,link(p,off),sizeof(v));
            return v;
        };
        auto write=[&](const void *p,unsigned off,const void *v) {
            memcpy(const_cast<unsigned char *>(link(p,off)),&v,sizeof(v));
        };
        const OriginalLegacySwapRequest *before=nullptr;
        auto *r=first;
        for(unsigned i=0;r && i<8;++i) {
            const auto *prev=before?link(before,kRequestNext):link(this,kLegacyHead);
            if(read(r,kRequestPrev)!=prev || isConfirmedDeferred(r)){queueCount(11);return;}
            uint32_t mask=0;
            memcpy(&mask,link(r,kRequestMasks),sizeof(mask));
            const auto *after=queuedAfter(r);
            if(mask==8 && read(r,kRequestSurfaces+3*sizeof(void *))) {
                before=r;
                r=after;
                continue;
            }
            if(!before || (mask & 0x7fffffffu)!=1 || (fenceFor && fenceFor!=r)) {
                queueCount(12);
                return;
            }
            // A desktop may carry its own background. Reuse its normal validation
            // and fence path after selection. Do not speculate on unknown frames.
            const auto now=nowUs();
            const auto state=mlLock();
            uint64_t since=0;
            for(const auto &p:ml->plans) {
                if(!p.valid || p.request!=r)continue;
                const auto &base=p.layers[0];
                if(!p.blank && base.updated && base.active && base.surface && !base.video.enabled()
                   && !p.layers[1].updated && !p.layers[2].updated && !p.layers[3].updated)
                    since=p.validatedAtUs;
                break;
            }
            mlUnlock(state);
            if(!since || now<since){queueCount(13);return;}
            if(now-since<8333){queueCount(14);return;}
            // macOS enables timed presentation by default. A future desktop
            // must not block a cursor that can be shown at the next latch.
            if(presentNotDue(r,true)){queueCount(15);return;}
            if(after ? read(after,kRequestPrev)!=link(r,kRequestNext)
                     : read(this,kLegacyTail)!=link(r,kRequestNext)){queueCount(11);return;}
            queueCount(2);
            if(mode!=2 && mode!=4 && mode!=5)return;
            // Move just this node. Preserve cursor order and all family ownership.
            write(before,kRequestNext,after);
            if(after)write(after,kRequestPrev,prev);
            else write(this,kLegacyTail,prev);
            write(r,kRequestNext,first);
            write(r,kRequestPrev,link(this,kLegacyHead));
            write(first,kRequestPrev,link(r,kRequestNext));
            write(this,kLegacyHead,r);
            cursorCredit=false;
            queueCount(3);
            return;
        }
    }
