#include <engine_asset/asset_manager.h>

#include <core/assert.h>
#include <core/log.h>
#include <core/string_view.h>
#include <engine_job_system/jobs.h>

namespace ENGINE {

    // -----------------------------
    // Payloads
    // -----------------------------
    struct AssetLoadPayload {
        AssetManager* manager = nullptr;
        AssetHandle handle{};
        const AssetType* type = nullptr;
        JobCounter* counter = nullptr;

        bool ok = false;
        void* data = nullptr;

        // Error returned by loader on failure
        Core::String error;
    };

    // -----------------------------
    // Hash-chain helpers
    // -----------------------------
    Core::u32 AssetManager::find_existing_by_idhash(AssetId h, Core::StringView id) const {
        const Core::u32* head = m_hashToHead.find(h);
        if(!head) return kInvalidIndex;

        Core::u32 cur = *head;
        while(cur != kInvalidIndex) {
            const Entry& e = m_entries[(Core::u64)cur];
            if(SV_Equals(e.id.view(), id))
                return cur;
            cur = e.nextHashChain;
        }
        return kInvalidIndex;
    }

    void AssetManager::unlink_from_hash_chain(Core::u32 entryIndex) {
        Entry& e = m_entries[(Core::u64)entryIndex];
        CORE_ASSERT(e.idHash != 0);

        Core::u32* pHead = m_hashToHead.find(e.idHash);
        if(!pHead) return;

        Core::u32 cur = *pHead;
        Core::u32 prev = kInvalidIndex;

        while(cur != kInvalidIndex) {
            Entry& ce = m_entries[(Core::u64)cur];
            if(cur == entryIndex) {
                if(prev == kInvalidIndex) {
                    *pHead = ce.nextHashChain;
                    if(*pHead == kInvalidIndex) {
                        m_hashToHead.erase(e.idHash);
                    }
                }
                else {
                    m_entries[(Core::u64)prev].nextHashChain = ce.nextHashChain;
                }

                ce.nextHashChain = kInvalidIndex;
                ce.idHash = 0;
                return;
            }

            prev = cur;
            cur = ce.nextHashChain;
        }
    }

    // -----------------------------
    // Internal lifecycle helpers
    // -----------------------------
    bool AssetManager::is_handle_valid(AssetHandle h) const {
        if(!h.isValid()) return false;
        if((Core::u64)h.index >= m_entries.size()) return false;
        return m_entries[(Core::u64)h.index].generation == h.generation;
    }

    void AssetManager::destroy_entry(Core::u32 index) {
        Entry& e = m_entries[(Core::u64)index];

        if(e.idHash != 0)
            unlink_from_hash_chain(index);

        e.id.release();
        e.lastError.release();

        e.type = nullptr;
        e.state = AssetState::Unloaded;
        e.data = nullptr;
        e.refcount = 0;

        e.generation++;
        m_freeList.push_back(index);
    }

    // -----------------------------
    // Worker thread load job
    // -----------------------------
    void AssetManager::LoadJobThunk(void* user) {
        AssetLoadPayload* p = (AssetLoadPayload*)user;
        AssetManager* am = p->manager;

        // Pull id from entry (safe: entry cannot be destroyed while Loading/Unloading)
        // and we only mutate manager on main thread.
        Core::StringView id{};
        if(am && (Core::u64)p->handle.index < am->m_entries.size()) {
            id = am->m_entries[(Core::u64)p->handle.index].id.view();
        }

        AssetLoadContext ctx{};
        ctx.manager = am;
        ctx.alloc = (am && am->m_alloc) ? am->m_alloc : Core::GetDefaultAllocator();

        void* outData = nullptr;
        Core::String err(ctx.alloc);
        Core::Array<AssetHandle> deps(ctx.alloc); // Phase C later
        (void)deps;

        bool ok = false;
        if(p->type && p->type->Load) {
            ok = p->type->Load(id, ctx, &outData, err, deps);
        }
        else {
            ok = false;
            err.assign(Core::SV("AssetType missing Load()"));
        }

        p->ok = ok;
        p->data = ok ? outData : nullptr;
        if(!ok) {
            p->error = std::move(err);
        }

        // Post to main for finalize
        Jobs_PostToMain(&AssetManager::FinalizeOnMainThunk, p);

        // IMPORTANT: decrement worker counter AFTER posting finalize (prevents shutdown deadlock)
        if(p->counter) {
            Jobs_CounterAdd(p->counter, -1);
        }
    }

    // -----------------------------
    // Main-thread finalize
    // -----------------------------
    void AssetManager::FinalizeOnMainThunk(void* user) {
        AssetLoadPayload* p = (AssetLoadPayload*)user;
        AssetManager* am = p->manager;

        if(am && (Core::u64)p->handle.index < am->m_entries.size()) {
            Entry& e = am->m_entries[(Core::u64)p->handle.index];

            if(e.generation == p->handle.generation) {
                // Accept finalize only if Loading or Unloading
                if(e.state == AssetState::Unloading) {
                    // Asset was released mid-load: discard result.
                    if(p->ok && p->data && p->type && p->type->Unload) {
                        p->type->Unload(p->data, am->m_alloc);
                    }
                    am->destroy_entry(p->handle.index);
                }
                else if(e.state == AssetState::Loading) {
                    if(p->ok) {
                        e.data = p->data;
                        e.lastError.clear();
                        e.state = AssetState::Ready;
                    }
                    else {
                        e.data = nullptr;
                        e.lastError = std::move(p->error);
                        e.state = AssetState::Failed;
                    }
                }
                else {
                    // Unexpected state; avoid leaks
                    if(p->ok && p->data && p->type && p->type->Unload) {
                        p->type->Unload(p->data, am->m_alloc);
                    }
                }
            }
            else {
                // Stale slot reused; avoid leaks
                if(p->ok && p->data && p->type && p->type->Unload) {
                    p->type->Unload(p->data, am->m_alloc);
                }
            }
        }
        else {
            // Manager gone or index invalid: avoid leaks
            if(p->ok && p->data && p->type && p->type->Unload) {
                p->type->Unload(p->data, am ? am->m_alloc : Core::GetDefaultAllocator());
            }
        }

        // Free payload
        p->error.release();
        p->~AssetLoadPayload();
        Jobs_PayloadFree(p, sizeof(AssetLoadPayload), alignof(AssetLoadPayload));
    }

    // -----------------------------
    // AssetManager public API
    // -----------------------------
    bool AssetManager::init(Core::Allocator* alloc, Core::u32 initialReserve) {
        m_alloc = alloc ? alloc : Core::GetDefaultAllocator();
        CORE_ASSERT(m_alloc);

        m_entries.setAllocator(m_alloc);
        m_freeList.setAllocator(m_alloc);

        m_entries.reserve(initialReserve);
        m_freeList.reserve(initialReserve);

        if(!m_hashToHead.init(m_alloc, 128))
            return false;

        m_loadCounter = Jobs_CounterCreate(0);
        CORE_ASSERT(m_loadCounter);

        m_shuttingDown = false;
        return true;
    }

    void AssetManager::shutdown() {
        if(!m_alloc) return;

        m_shuttingDown = true;

        // Wait for worker load jobs to finish (finalizers may still be queued on main)
        if(m_loadCounter) {
            Jobs_Wait(m_loadCounter);
        }

        // Drain finalizers posted to main
        for(;;) {
            if(Jobs_PumpMain(0) == 0)
                break;
        }

        // Unload remaining ready assets
        for(Core::u64 i = 0; i < m_entries.size(); ++i) {
            Entry& e = m_entries[i];
            if(e.state == AssetState::Ready && e.data && e.type && e.type->Unload) {
                e.type->Unload(e.data, m_alloc);
            }
            e.id.release();
            e.lastError.release();
        }

        m_entries.release();
        m_freeList.release();
        m_hashToHead.release();

        if(m_loadCounter) {
            Jobs_CounterRelease(m_loadCounter);
            m_loadCounter = nullptr;
        }

        m_alloc = nullptr;
    }

    AssetHandle AssetManager::acquire(const char* id, const AssetType* type) {
        return acquire(Core::SV(id), type);
    }

    void AssetManager::kick_load_if_needed(Core::u32 index) {
        Entry& e = m_entries[(Core::u64)index];

        if(m_shuttingDown) return;
        if(!e.type || !e.type->Load) return;

        if(e.state == AssetState::Loading || e.state == AssetState::Ready || e.state == AssetState::Unloading)
            return;

        e.state = AssetState::Loading;
        e.lastError.clear();
        e.data = nullptr;

        CORE_ASSERT(m_loadCounter);
        Jobs_CounterAdd(m_loadCounter, +1);

        void* mem = Jobs_PayloadAlloc(sizeof(AssetLoadPayload), alignof(AssetLoadPayload));
        CORE_ASSERT(mem && "payload pool exhausted (increase payloadPoolBlockCount or block size)");

        AssetLoadPayload* p = new (mem) AssetLoadPayload{};
        p->manager = this;
        p->handle = AssetHandle{ index, e.generation };
        p->type = e.type;
        p->counter = m_loadCounter;
        p->error = Core::String(m_alloc);

        Jobs_Submit(&AssetManager::LoadJobThunk, p);
    }

    AssetHandle AssetManager::acquire(const Core::StringView& id, const AssetType* type) {
        CORE_ASSERT(type);
        CORE_ASSERT(id.data && id.size);

        const AssetId h = AssetId_FromString(id, 0);

        const Core::u32 existing = find_existing_by_idhash(h, id);
        if(existing != kInvalidIndex) {
            Entry& e = m_entries[(Core::u64)existing];
            CORE_ASSERT(e.type == type);

            if(e.state == AssetState::Unloading) {
                e.state = AssetState::Loading; // revive; load already in flight
            }

            e.refcount++;
            kick_load_if_needed(existing);
            return AssetHandle{ existing, e.generation };
        }

        Core::u32 index = 0;
        if(!m_freeList.empty()) {
            const Core::u64 last = m_freeList.size() - 1;
            index = m_freeList[last];
            m_freeList.pop_back();
        }
        else {
            index = (Core::u32)m_entries.size();
            m_entries.emplace_back();
        }

        Entry& e = m_entries[(Core::u64)index];

        Core::u32 head = kInvalidIndex;
        if(Core::u32* pHead = m_hashToHead.find(h)) head = *pHead;

        e.idHash = h;
        e.nextHashChain = head;

        e.id = Core::String(m_alloc, id);
        e.lastError.clear();
        e.type = type;
        e.refcount = 1;
        e.state = AssetState::Unloaded;
        e.data = nullptr;

        (void)m_hashToHead.insert_or_assign(h, index);

        kick_load_if_needed(index);

        return AssetHandle{ index, e.generation };
    }

    void AssetManager::release(AssetHandle handle) {
        if(!is_handle_valid(handle))
            return;

        Entry& e = m_entries[(Core::u64)handle.index];
        CORE_ASSERT(e.refcount > 0);
        e.refcount--;

        if(e.refcount > 0)
            return;

        if(e.state == AssetState::Loading) {
            e.state = AssetState::Unloading;
            return;
        }

        if(e.state == AssetState::Unloading)
            return;

        if(e.state == AssetState::Ready && e.data && e.type && e.type->Unload) {
            e.type->Unload(e.data, m_alloc);
        }

        destroy_entry(handle.index);
    }

    AssetState AssetManager::getState(AssetHandle handle) const {
        if(!is_handle_valid(handle)) return AssetState::Failed;
        return m_entries[(Core::u64)handle.index].state;
    }

    void* AssetManager::getData(AssetHandle handle) const {
        if(!is_handle_valid(handle)) return nullptr;
        const Entry& e = m_entries[(Core::u64)handle.index];
        return (e.state == AssetState::Ready) ? e.data : nullptr;
    }

    Core::u32 AssetManager::getRefCount(AssetHandle handle) const {
        if(!is_handle_valid(handle)) return 0;
        return m_entries[(Core::u64)handle.index].refcount;
    }

    Core::StringView AssetManager::getDebugName(AssetHandle handle) const {
        if(!is_handle_valid(handle)) AssetState::Invalid;
        return m_entries[(Core::u64)handle.index].id.view();
    }

    bool AssetManager::isValid(AssetHandle handle) const {
        return is_handle_valid(handle);
    }

    Core::StringView AssetManager::getError(AssetHandle handle) const {
        if(!is_handle_valid(handle))
            return {};
        const Entry& e = m_entries[(Core::u64)handle.index];
        return (e.state == AssetState::Failed) ? e.lastError.view() : Core::StringView{};
    }

}