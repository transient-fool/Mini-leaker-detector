#include "leak_detector.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <link.h>
#include <sys/mman.h>
#include <unistd.h>

// ELF 相关定义
#if __SIZEOF_POINTER__ == 8
#define ElfW(type) Elf64_##type
#define ELF_R_SYM(i) ELF64_R_SYM(i)
#else
#define ElfW(type) Elf32_##type
#define ELF_R_SYM(i) ELF32_R_SYM(i)
#endif

namespace {

// Hook 模板
template<typename FuncPtr>
struct Hook {
    const char* name;
    FuncPtr original;
    FuncPtr hook_func;
    
    Hook(const char* n, FuncPtr orig, FuncPtr hook) 
        : name(n), original(orig), hook_func(hook) {}
};

// 原始函数指针（指向真实的 libc 函数）
void* (*real_malloc)(size_t) = ::malloc;
void (*real_free)(void*) = ::free;
void* (*real_calloc)(size_t, size_t) = ::calloc;
void* (*real_realloc)(void*, size_t) = ::realloc;
int (*real_posix_memalign)(void**, size_t, size_t) = ::posix_memalign;

// Hook 函数实现
void* hooked_malloc(size_t size) {
    void* ptr = real_malloc(size);
    leak_detector_track_malloc(ptr, size);
    return ptr;
}

void hooked_free(void* ptr) {
    leak_detector_track_free(ptr);
    real_free(ptr);
}

void* hooked_calloc(size_t num, size_t size) {
    void* ptr = real_calloc(num, size);
    leak_detector_track_malloc(ptr, num * size);
    return ptr;
}

void* hooked_realloc(void* ptr, size_t size) {
    void* new_ptr = real_realloc(ptr, size);
    leak_detector_track_realloc(ptr, new_ptr, size);
    return new_ptr;
}

int hooked_posix_memalign(void** memptr, size_t alignment, size_t size) {
    int ret = real_posix_memalign(memptr, alignment, size);
    if (ret == 0 && memptr) {
        leak_detector_track_malloc(*memptr, size);
    }
    return ret;
}

// Hook 列表
Hook<void*(*)(size_t)> malloc_hook("malloc", real_malloc, hooked_malloc);
Hook<void(*)(void*)> free_hook("free", real_free, hooked_free);
Hook<void*(*)(size_t, size_t)> calloc_hook("calloc", real_calloc, hooked_calloc);
Hook<void*(*)(void*, size_t)> realloc_hook("realloc", real_realloc, hooked_realloc);
Hook<int(*)(void**, size_t, size_t)> posix_memalign_hook("posix_memalign", real_posix_memalign, hooked_posix_memalign);

// 尝试 hook 单个符号
template<typename FuncPtr>
bool try_hook_symbol(const char* symname, ElfW(Addr) addr, Hook<FuncPtr>& hook, bool restore) {
    if (strcmp(symname, hook.name) != 0) {
        return false;
    }
    
    // 修改内存页权限
    void* page = reinterpret_cast<void*>(addr & ~(getpagesize() - 1));
    if (mprotect(page, getpagesize(), PROT_READ | PROT_WRITE) != 0) {
        return false;
    }
    
    // 修改 GOT 表项
    FuncPtr* func_ptr = reinterpret_cast<FuncPtr*>(addr);
    if (restore) {
        *func_ptr = hook.original;
    } else {
        *func_ptr = hook.hook_func;
    }
    
    // 恢复内存页权限
    mprotect(page, getpagesize(), PROT_READ);
    return true;
}

// 应用所有 hooks
void apply_hooks(const char* symname, ElfW(Addr) addr, bool restore) {
    try_hook_symbol(symname, addr, malloc_hook, restore) ||
    try_hook_symbol(symname, addr, free_hook, restore) ||
    try_hook_symbol(symname, addr, calloc_hook, restore) ||
    try_hook_symbol(symname, addr, realloc_hook, restore) ||
    try_hook_symbol(symname, addr, posix_memalign_hook, restore);
}

// 处理重定位表
template<typename RelaType>
void process_rela_table(const RelaType* rela_start, const RelaType* rela_end,
                       const ElfW(Sym)* sym_start, size_t num_syms,
                       const char* str_start, size_t num_strs,
                       ElfW(Addr) base, bool restore) {
    for (const RelaType* rela = rela_start; rela < rela_end; ++rela) {
        auto sym_index = ELF_R_SYM(rela->r_info);
        if (sym_index >= num_syms) {
            continue;
        }
        
        auto str_index = sym_start[sym_index].st_name;
        if (str_index >= num_strs) {
            continue;
        }
        
        const char* symname = str_start + str_index;
        ElfW(Addr) addr = rela->r_offset + base;
        
        apply_hooks(symname, addr, restore);
    }
}

// 遍历动态段，查找并修改符号
void process_dynamic_section(const ElfW(Dyn)* dyn, ElfW(Addr) base, bool restore) {
    const ElfW(Sym)* symtab = nullptr;
    const char* strtab = nullptr;
    const ElfW(Rela)* rela = nullptr;
    const ElfW(Rela)* jmprel = nullptr;
    size_t rela_size = 0;
    size_t jmprel_size = 0;
    size_t strtab_size = 0;
    size_t syment = 0;
    
    // 解析动态段
    for (; dyn->d_tag != DT_NULL; ++dyn) {
        switch (dyn->d_tag) {
            case DT_SYMTAB:
                symtab = reinterpret_cast<const ElfW(Sym)*>(dyn->d_un.d_ptr);
                break;
            case DT_STRTAB:
                strtab = reinterpret_cast<const char*>(dyn->d_un.d_ptr);
                break;
            case DT_STRSZ:
                strtab_size = dyn->d_un.d_val;
                break;
            case DT_RELA:
                rela = reinterpret_cast<const ElfW(Rela)*>(dyn->d_un.d_ptr);
                break;
            case DT_RELASZ:
                rela_size = dyn->d_un.d_val;
                break;
            case DT_JMPREL:
                jmprel = reinterpret_cast<const ElfW(Rela)*>(dyn->d_un.d_ptr);
                break;
            case DT_PLTRELSZ:
                jmprel_size = dyn->d_un.d_val;
                break;
            case DT_SYMENT:
                syment = dyn->d_un.d_val;
                break;
        }
    }
    
    if (!symtab || !strtab || !strtab_size) {
        return;
    }
    
    // 计算符号表大小（近似）
    size_t num_syms = 10000; // 保守估计
    
    // 处理 RELA 表
    if (rela && rela_size > 0) {
        const ElfW(Rela)* rela_end = reinterpret_cast<const ElfW(Rela)*>(
            reinterpret_cast<const char*>(rela) + rela_size);
        process_rela_table(rela, rela_end, symtab, num_syms, 
                          strtab, strtab_size, base, restore);
    }
    
    // 处理 JMPREL 表（PLT）
    if (jmprel && jmprel_size > 0) {
        const ElfW(Rela)* jmprel_end = reinterpret_cast<const ElfW(Rela)*>(
            reinterpret_cast<const char*>(jmprel) + jmprel_size);
        process_rela_table(jmprel, jmprel_end, symtab, num_syms,
                          strtab, strtab_size, base, restore);
    }
}

// dl_iterate_phdr 回调函数
int iterate_callback(struct dl_phdr_info* info, size_t size, void* data) {
    bool restore = (data != nullptr);
    
    // 跳过自己
    if (strstr(info->dlpi_name, "leak_detector_inject.so")) {
        return 0;
    }
    
    // 跳过 ld-linux
    if (strstr(info->dlpi_name, "/ld-linux") || strstr(info->dlpi_name, "linux-vdso")) {
        return 0;
    }
    
    // 遍历程序头
    for (size_t i = 0; i < info->dlpi_phnum; ++i) {
        if (info->dlpi_phdr[i].p_type == PT_DYNAMIC) {
            const ElfW(Dyn)* dyn = reinterpret_cast<const ElfW(Dyn)*>(
                info->dlpi_phdr[i].p_vaddr + info->dlpi_addr);
            process_dynamic_section(dyn, info->dlpi_addr, restore);
        }
    }
    
    return 0;
}

void install_hooks() {
    dl_iterate_phdr(iterate_callback, nullptr);
}

void restore_hooks() {
    void* restore_flag = reinterpret_cast<void*>(1);
    dl_iterate_phdr(iterate_callback, restore_flag);
}

} // anonymous namespace

extern "C" {

// 用于 GDB 注入的入口函数
void leak_detector_inject(const char* output_file) {
    fprintf(stderr, "Leak detector injecting...\n");
    
    leak_detector_init(output_file ? output_file : "stderr");
    install_hooks();
    
    fprintf(stderr, "Leak detector injection complete!\n");
}

// 用于 LD_PRELOAD 的自动初始化
struct InjectInitializer {
    InjectInitializer() {
        const char* output_file = getenv("LEAK_DETECTOR_OUTPUT");
        if (output_file) {
            // 通过 LD_PRELOAD 加载
            leak_detector_inject(output_file);
        }
    }
    
    ~InjectInitializer() {
        restore_hooks();
        leak_detector_shutdown();
    }
};

static InjectInitializer g_initializer;

} // extern "C"
