#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <string>

static inline bool valid_addr(std::uint64_t a)
{
    return a >= 0x10000 && a < 0x7FFFFFFFFFFFull;
}

class process_memory final
{
public:
    bool attach(const wchar_t* process_name);
    void detach();
    bool attached() const { return handle_ != nullptr; }

    std::uint32_t pid() const { return pid_; }
    std::uint64_t base() const { return base_; }
    HANDLE handle() const { return handle_; }

    bool read_raw(std::uint64_t address, void* dst, std::size_t size) const;
    bool write_raw(std::uint64_t address, const void* src, std::size_t size) const;
    std::string read_string(std::uint64_t address) const;

    template <typename T>
    T read(std::uint64_t address) const
    {
        T out{};
        read_raw(address, &out, sizeof(T));
        return out;
    }

    template <typename T>
    bool write(std::uint64_t address, const T& value) const
    {
        return write_raw(address, &value, sizeof(T));
    }

    std::uintptr_t alloc_remote(std::size_t size, DWORD prot) const
    {
        if (!handle_) return 0;
        return (std::uintptr_t)VirtualAllocEx(handle_, nullptr, size, MEM_COMMIT | MEM_RESERVE, prot);
    }

    void free_remote(std::uintptr_t addr) const
    {
        if (handle_ && addr)
            VirtualFreeEx(handle_, (void*)addr, 0, MEM_RELEASE);
    }

    bool protect_remote(std::uintptr_t addr, std::size_t size, DWORD prot, DWORD* old) const
    {
        if (!handle_) return false;
        DWORD tmp = 0;
        BOOL ok = VirtualProtectEx(handle_, (void*)addr, size, prot, old ? old : &tmp);
        return ok != 0;
    }

    bool is_valid(std::uint64_t addr) const
    {
        if (!handle_ || !addr) return false;
        MEMORY_BASIC_INFORMATION mbi{};
        return VirtualQueryEx(handle_, (void*)(std::uintptr_t)addr, &mbi, sizeof(mbi))
            && mbi.State == MEM_COMMIT;
    }

private:
    HANDLE handle_{ nullptr };
    std::uint32_t pid_{ 0 };
    std::uint64_t base_{ 0 };
};

extern process_memory mem;
