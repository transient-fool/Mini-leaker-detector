#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

// 故意制造内存泄漏的函数
void leak_memory_1() {
    void* ptr = malloc(100);
    printf("Allocated 100 bytes at %p (leaked)\n", ptr);
    // 故意不释放
}

void leak_memory_2() {
    void* ptr = malloc(256);
    printf("Allocated 256 bytes at %p (leaked)\n", ptr);
    // 故意不释放
}

void normal_allocation() {
    void* ptr = malloc(512);
    printf("Allocated 512 bytes at %p (will be freed)\n", ptr);
    free(ptr);
}

void test_realloc() {
    void* ptr1 = malloc(64);
    printf("Allocated 64 bytes at %p\n", ptr1);
    
    void* ptr2 = realloc(ptr1, 128);
    printf("Reallocated to 128 bytes at %p\n", ptr2);
    
    free(ptr2);
}

void test_calloc() {
    void* ptr = calloc(10, 20);
    printf("Callocated 10*20=200 bytes at %p\n", ptr);
    free(ptr);
}

void nested_leak() {
    void* ptr1 = malloc(32);
    printf("Nested allocation 1: 32 bytes at %p (leaked)\n", ptr1);
    
    void* ptr2 = malloc(64);
    printf("Nested allocation 2: 64 bytes at %p (leaked)\n", ptr2);
}

int main(int argc, char* argv[]) {
    printf("=== Memory Leak Detector Test ===\n\n");
    
    printf("Test 1: Normal allocation and free\n");
    normal_allocation();
    printf("\n");
    
    printf("Test 2: Memory leak #1\n");
    leak_memory_1();
    printf("\n");
    
    printf("Test 3: Memory leak #2\n");
    leak_memory_2();
    printf("\n");
    
    printf("Test 4: Realloc test\n");
    test_realloc();
    printf("\n");
    
    printf("Test 5: Calloc test\n");
    test_calloc();
    printf("\n");
    
    printf("Test 6: Nested leaks\n");
    nested_leak();
    printf("\n");
    
    printf("=== Test Complete ===\n");
    printf("Leak detector will report on exit...\n\n");
    
    return 0;
}
