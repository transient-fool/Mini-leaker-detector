#include <cstdio>
#include <cstdlib>
#include <unistd.h>
#include <signal.h>

volatile bool keep_running = true;

void signal_handler(int signum) {
    if (signum == SIGINT || signum == SIGTERM) {
        printf("\n[Test] Received signal, shutting down...\n");
        keep_running = false;
    }
}

void* allocate_and_leak(size_t size, const char* label) {
    void* ptr = malloc(size);
    printf("[Test] Allocated %zu bytes at %p (%s)\n", size, ptr, label);
    return ptr;
}

void allocate_and_free(size_t size, const char* label) {
    void* ptr = malloc(size);
    printf("[Test] Allocated %zu bytes at %p (%s)\n", size, ptr, label);
    free(ptr);
    printf("[Test] Freed %p\n", ptr);
}

int main() {
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    printf("=== Interactive Leak Detector Test ===\n");
    printf("PID: %d\n", getpid());
    printf("\nThis program will run continuously.\n");
    printf("Use the control tool to interact:\n");
    printf("  ./leak_detector_ctl stats   - Show statistics\n");
    printf("  ./leak_detector_ctl report  - Generate report\n");
    printf("  ./leak_detector_ctl pause   - Pause tracking\n");
    printf("  ./leak_detector_ctl resume  - Resume tracking\n");
    printf("\nOr use signals:\n");
    printf("  kill -USR1 %d  - Generate report\n", getpid());
    printf("  kill -USR2 %d  - Pause/Resume\n", getpid());
    printf("\nPress Ctrl+C to exit\n");
    printf("======================================\n\n");
    
    int iteration = 0;
    
    while (keep_running) {
        iteration++;
        printf("\n--- Iteration %d ---\n", iteration);
        
        // 正常分配和释放
        allocate_and_free(128, "normal allocation");
        
        // 每3次迭代泄漏一次
        if (iteration % 3 == 0) {
            allocate_and_leak(256, "LEAKED");
        }
        
        // 每5次迭代泄漏一次
        if (iteration % 5 == 0) {
            allocate_and_leak(512, "LEAKED");
        }
        
        printf("[Test] Sleeping for 2 seconds...\n");
        sleep(2);
    }
    
    printf("\n[Test] Exiting... Final report will be generated.\n");
    return 0;
}
