#ifndef ENGINE_SHUTDOWN_H_
#define ENGINE_SHUTDOWN_H_

#include <core/types.h>
#include <core/array.h>
#include <functional>
#include <utility>

namespace ENGINE {

    struct QuitState {
        bool requested = false;
        Core::i32 exitCode = 0;
    };

    inline void RequestQuit(QuitState& q, Core::i32 code = 0) {
        q.requested = true;
        q.exitCode = code;
    }

    class ShutdownStack {
    public:
        ShutdownStack() = default;

        explicit ShutdownStack(Core::Allocator* alloc) : m_fns(alloc) {}

        void setAllocator(Core::Allocator* alloc) { this->m_fns.setAllocator(alloc); }

        void push(std::function<void()> fn) { this->m_fns.push_back(std::move(fn)); }

        void reserve(Core::u64 n) { this->m_fns.reserve(n); }

        void run() {
            for(Core::u64 i = m_fns.size(); i-- > 0; ) {
                m_fns[i]();
            }
            m_fns.clear();
        }

        Core::u64 size() const { return m_fns.size(); }

    private:
        Core::Array<std::function<void()>> m_fns;
    };

}

#endif