#include <core/string.h>

namespace Container {

    static void MemCopy(char* dst, const char* src, u64 n) {
        for(u64 i = 0; i < n; ++i)
            dst[i] = src[i];
    }

    void String::ensure_alloc() {
        if(!this->m_alloc)
            this->m_alloc = Memory::GetDefaultAllocator();
    }

    void String::ensure_capacity(u64 needSize) {
        // Need space for needSize chars + null terminator
        if(needSize <= this->m_capacity)
            return;

        this->ensure_alloc();

        u64 newCap = (this->m_capacity == 0) ? 32 : this->m_capacity;
        while(newCap < needSize) newCap *= 2;

        const u64 oldBytes = (this->m_capacity + 1) * sizeof(char);
        const u64 newBytes = (newCap + 1) * sizeof(char);

        if(this->m_data && this->m_alloc->realloc) {
            void* p = Memory::Realloc(this->m_alloc, this->m_data, oldBytes, newBytes, alignof(char));
            CORE_ASSERT(p && "String realloc failed");
            this->m_data = static_cast<char*>(p);
        }
        else {
            char* nbuf = static_cast<char*>(Memory::Alloc(this->m_alloc, newBytes, alignof(char)));
            CORE_ASSERT(nbuf && "String alloc failed");

            if(this->m_data && this->m_size)
                MemCopy(nbuf, this->m_data, this->m_size);
            nbuf[this->m_size] = '\0';

            if(this->m_data)
                Memory::Free(this->m_alloc, this->m_data, oldBytes, alignof(char));
            this->m_data = nbuf;
        }

        this->m_capacity = newCap;
        if(this->m_data)
            this->m_data[this->m_size] = '\0';
    }

    void String::reserve(u64 newCap) {
        this->ensure_capacity(newCap);
    }

    void String::assign(StringView sv) {
        if(!sv.data || sv.size == 0) {
            clear();
            return;
        }

        this->ensure_capacity(sv.size);

        MemCopy(this->m_data, sv.data, sv.size);
        this->m_size = sv.size;
        this->m_data[this->m_size] = '\0';
    }

    void String::append(StringView sv) {
        if(!sv.data || sv.size == 0) return;

        const u64 newSize = this->m_size + sv.size;
        this->ensure_capacity(newSize);

        MemCopy(this->m_data + this->m_size, sv.data, sv.size);
        this->m_size = newSize;
        this->m_data[this->m_size] = '\0';
    }

    void String::push_back(char c) {
        this->ensure_capacity(this->m_size + 1);
        this->m_data[this->m_size++] = c;
        this->m_data[this->m_size] = '\0';
    }

    void String::release() {
        if(this->m_data) {
            this->ensure_alloc();
            const u64 bytes = (this->m_capacity + 1) * sizeof(char);
            Memory::Free(this->m_alloc, this->m_data, bytes, alignof(char));
        }
        this->m_data = nullptr;
        this->m_size = 0;
        this->m_capacity = 0;
    }

    void String::move_from(String& o) {
        this->m_alloc = o.m_alloc;
        this->m_data = o.m_data;
        this->m_size = o.m_size;
        this->m_capacity = o.m_capacity;

        o.m_data = nullptr;
        o.m_size = 0;
        o.m_capacity = 0;
    }

}