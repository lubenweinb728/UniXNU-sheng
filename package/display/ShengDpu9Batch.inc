// SPDX-License-Identifier: BSD-2-Clause-Patent
// A batch changes only the destination of the existing cursor mapping. Keep
// both requests in the family queue and complete each through its normal head.
    static bool cursorMove(const ValidatedPlan &p,const LayerCurState &cur,const DirectSlot &slot) {
        const auto &c=p.layers[3];
        auto g=c.geom;
        g.dx=cur.geom.dx;
        g.dy=cur.geom.dy;
        return p.seq && !p.cursorCovered && !p.blank && !p.bgUpdated &&
            !p.layers[0].updated && !p.layers[1].updated && !p.layers[2].updated &&
            c.updated && c.active && c.surface && c.surface==slot.surface &&
            !c.video.enabled() && !c.ubwc.active && c.format==cur.format &&
            c.stride==cur.stride && c.transfer==cur.transfer && g==cur.geom;
    }

    CursorBatch cursorBatch(const ValidatedPlan &p,int cursorSlot) {
        const auto mode=__atomic_load_n(sheng_dpu_policy,__ATOMIC_ACQUIRE);
        if((mode!=4 && mode!=5) || !ml->dedicatedCursor || ml->maxLayers!=4 ||
           cursorSlot<0 || cursorSlot!=ml->shownSlots[3] || directBoot || unconfirmedSlotMask ||
           ml->needsWakeFrame || fenceFor || ml->activeRequest || !p.seq || p.cursorCovered ||
           p.layers[1].updated || p.layers[2].updated || p.layers[1].active || p.layers[2].active)
            return {};
        const auto &cur=ml->curLayerState[3];
        const auto &slot=ml->slots[cursorSlot];
        if(!cur.active || cur.geom.scaled() || cur.video.enabled() || cur.ubwc.active ||
           slot.compMemory || !slot.surface || !slot.memory)return {};
        const bool desktop=p.layers[0].updated;
        if(desktop) {
            if(mode!=5 || p.layers[3].updated || !p.layers[0].active ||
               p.layers[0].video.enabled())return {};
        } else if(!cursorMove(p,cur,slot))return {};

        auto *loop=getWorkLoop();
        if(!loop || !loop->inGate() || pendingSwapRequest()!=p.request)return {};
        const auto *next=queuedAfter(p.request);
        if(!next || next==p.request || isConfirmedDeferred(next))return {};
        queueCount(16);
        if(presentNotDue(next,true)){queueCount(15);return {};}
        CursorBatch batch{};
        const auto st=mlLock();
        for(const auto &q:ml->plans) {
            if(!q.valid || q.request!=next)continue;
            if(cursorMove(q,cur,slot) && q.seq!=p.seq) {
                // Priority insertion can put the newest move first.
                batch={q.seq,desktop || q.seq>p.seq?q.layers[3].geom:p.layers[3].geom,desktop};
            }
            break;
        }
        mlUnlock(st);
        if(!batch.follower || native_legacy_surface_descriptor(slot.surface)!=slot.memory) {
            queueCount(17);
            return {};
        }
        return batch;
    }

    // Called with the plan lock after hardware confirmation only. Sequence
    // numbers identify validation generations, even if a request address recurs.
    void confirmCursorBatchLocked() {
        if(!ml->batch.follower)return;
        for(auto &q:ml->plans) {
            if(!q.valid || q.seq!=ml->batch.follower)continue;
            q.cursorCovered=true;
            q.layers[3].geom=ml->batch.position;
            queueCount(ml->batch.desktop?19:18);
            break;
        }
        ml->batch={};
    }
