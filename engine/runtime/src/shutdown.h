#ifndef ENGINE_SHUTDOWN_H_
#define ENGINE_SHUTDOWN_H_

#include <core/types.h>
#include <core/array.h>
#include <functional>
#include <utility>

namespace ENGINE {

    struct QuitState {
        bool requested = false;
        i32 exitCode = 0;
    };

    inline void RequestQuit(QuitState& q, i32 code = 0) {
        q.requested = true;
        q.exitCode = code;
    }

    class ShutdownStack {
    public:
        ShutdownStack() = default;

        explicit ShutdownStack(Memory::Allocator* alloc) : m_fns(alloc) {}

        void setAllocator(Memory::Allocator* alloc) { this->m_fns.setAllocator(alloc); }

        void push(std::function<void()> fn) { this->m_fns.push_back(std::move(fn)); }

        void reserve(u64 n) { this->m_fns.reserve(n); }

        void run() {
            for(u64 i = m_fns.size(); i-- > 0; ) {
                m_fns[i]();
            }
            m_fns.clear();
        }

        u64 size() const { return m_fns.size(); }

    private:
        Container::Array<std::function<void()>> m_fns;
    };

}

#endif