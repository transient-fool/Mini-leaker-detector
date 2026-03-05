#include "leak_detector.h"
#include <dlfcn.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// 函数指针类型定义
using malloc_func_t = void* (*)(size_t);
using free_func_t = void (*)(void*);
using calloc_func_t = void* (*)(size_t, size_t);
using realloc_func_t = void* (*)(void*, size_t);
using posix_memalign_func_t = int (*)(void**, size_t, size_t);

namespace {

// 原始函数指针
struct OriginalFunctions {
    malloc_func_t malloc = nullptr;
    free_func_t free = nullptr;
    calloc_func_t calloc = nullptr;
    realloc_func_t realloc = nullptr;
    posix_memalign_func_t posix_memalign = nullptr;
    bool initialized = false;
};

OriginalFunctions& get_originals() {
    static OriginalFunctions funcs;
    return funcs;
}

// Dummy calloc for initialization
// dlsym 内部会调用 calloc，所以需要一个临时实现
struct DummyPool {
    static constexpr size_t POOL_SIZE = 1024 * 16;
    char buffer[POOL_SIZE];
    size_t offset = 0;
    
    void* alloc(size_t size) {
        if (offset + size > POOL_SIZE) {
            fprintf(stderr, "DummyPool exhausted!\n");
            abort();
        }
        void* ptr = buffer + offset;
        offset += size;
        return ptr;
    }
    
    bool is_dummy(void* ptr) {
        return ptr >= buffer && ptr < buffer + POOL_SIZE;
    }
};

DummyPool& get_dummy_pool() {
    static DummyPool pool;
    return pool;
}

void* dummy_calloc(size_t num, size_t size) {
    size_t total = num * size;
    void* ptr = get_dummy_pool().alloc(total);
    memset(ptr, 0, total);
    return ptr;
}

// 初始化原始函数指针
void init_original_functions() {
    auto& funcs = get_originals();
    if (funcs.initialized) {
        return;
    }
    
    // 临时使用 dummy calloc
    funcs.calloc = dummy_calloc;
    
    // 获取真实函数指针
    funcs.malloc = (malloc_func_t)dlsym(RTLD_NEXT, "malloc");
    funcs.free = (free_func_t)dlsym(RTLD_NEXT, "free");
    funcs.calloc = (calloc_func_t)dlsym(RTLD_NEXT, "calloc");
    funcs.realloc = (realloc_func_t)dlsym(RTLD_NEXT, "realloc");
    funcs.posix_memalign = (posix_memalign_func_t)dlsym(RTLD_NEXT, "posix_memalign");
    
    if (!funcs.malloc || !funcs.free || !funcs.calloc || !funcs.realloc) {
        fprintf(stderr, "Failed to find original memory functions!\n");
        abort();
    }
    
    funcs.initialized = true;
    
    // 初始化泄漏检测器
    const char* output_file = getenv("LEAK_DETECTOR_OUTPUT");
    if (!output_file) {
        output_file = "stderr";
    }
    leak_detector_init(output_file);
}

} // anonymous namespace

extern "C" {

// malloc hook
void* malloc(size_t size) {
    if (!get_originals().initialized) {
        init_original_functions();
    }
    
    void* ptr = get_originals().malloc(size);
    leak_detector_track_malloc(ptr, size);
    return ptr;
}

// free hook
void free(void* ptr) {
    if (!ptr) {
        return;
    }
    
    if (!get_originals().initialized) {
        init_original_functions();
    }
    
    // 检查是否是 dummy pool 的内存
    if (get_dummy_pool().is_dummy(ptr)) {
        return;
    }
    
    leak_detector_track_free(ptr);
    get_originals().free(ptr);
}

// calloc hook
void* calloc(size_t num, size_t size) {
    if (!get_originals().initialized) {
        init_original_functions();
    }
    
    void* ptr = get_originals().calloc(num, size);
    leak_detector_track_malloc(ptr, num * size);
    return ptr;
}

// realloc hook
void* realloc(void* ptr, size_t size) {
    if (!get_originals().initialized) {
        init_original_functions();
    }
    
    void* new_ptr = get_originals().realloc(ptr, size);
    leak_detector_track_realloc(ptr, new_ptr, size);
    return new_ptr;
}

// posix_memalign hook
int posix_memalign(void** memptr, size_t alignment, size_t size) {
    if (!get_originals().initialized) {
        init_original_functions();
    }
    
    int ret = get_originals().posix_memalign(memptr, alignment, size);
    if (ret == 0 && memptr) {
        leak_detector_track_malloc(*memptr, size);
    }
    return ret;
}

// 构造函数：程序启动时调用
__attribute__((constructor))
void leak_detector_preload_init() {
    // 初始化会在第一次调用 malloc 时进行
}

// 析构函数：程序结束时调用
__attribute__((destructor))
void leak_detector_preload_fini() {
    leak_detector_shutdown();
}

} // extern "C"
