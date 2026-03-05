#include "leak_detector.h"
#include <unordered_map>
#include <mutex>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <execinfo.h>
#include <cxxabi.h>
#include <atomic>
#include <signal.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <thread>
#include <fcntl.h>
#include <chrono>

namespace {

// 配置参数
constexpr size_t MAX_BACKTRACE_DEPTH = 16;

// 分配记录结构
struct Allocation {
    size_t size;
    size_t backtrace_size;
    void* backtrace[MAX_BACKTRACE_DEPTH];
    
    Allocation() : size(0), backtrace_size(0) {}
    
    Allocation(size_t s) : size(s), backtrace_size(0) {
        // 捕获调用栈（跳过前2帧：当前函数和 track_malloc）
        void* buffer[MAX_BACKTRACE_DEPTH + 2];
        int nptrs = ::backtrace(buffer, MAX_BACKTRACE_DEPTH + 2);
        if (nptrs > 2) {
            backtrace_size = nptrs - 2;
            memcpy(backtrace, buffer + 2, backtrace_size * sizeof(void*));
        }
    }
};

// 全局状态
struct LeakDetectorState {
    std::unordered_map<void*, Allocation> allocations;
    std::mutex mutex;
    FILE* output_file;
    std::atomic<bool> initialized{false};
    std::atomic<bool> tracking_enabled{true};
    std::atomic<bool> paused{false};
    
    // 统计信息
    size_t total_allocations{0};
    size_t total_frees{0};
    size_t total_bytes_allocated{0};
    size_t total_bytes_freed{0};
    
    // 交互控制
    int control_socket{-1};
    std::thread* control_thread{nullptr};
    std::atomic<bool> should_exit{false};
    
    // 时间戳
    std::chrono::time_point<std::chrono::steady_clock> start_time;
    
    LeakDetectorState() : output_file(stderr) {
        start_time = std::chrono::steady_clock::now();
    }
};

LeakDetectorState& get_state() {
    static LeakDetectorState state;
    return state;
}

// 递归保护
thread_local bool in_tracking = false;

struct RecursionGuard {
    RecursionGuard() : was_tracking(in_tracking) {
        in_tracking = true;
    }
    ~RecursionGuard() {
        in_tracking = was_tracking;
    }
    bool was_tracking;
};

// 符号解析辅助函数
std::string demangle(const char* mangled) {
    int status = 0;
    char* demangled = abi::__cxa_demangle(mangled, nullptr, nullptr, &status);
    if (status == 0 && demangled) {
        std::string result(demangled);
        free(demangled);
        return result;
    }
    return mangled;
}

void print_backtrace(FILE* out, const Allocation& alloc) {
    if (alloc.backtrace_size == 0) {
        return;
    }
    
    char** symbols = backtrace_symbols(alloc.backtrace, alloc.backtrace_size);
    if (!symbols) {
        return;
    }
    
    for (size_t i = 0; i < alloc.backtrace_size; ++i) {
        fprintf(out, "    #%zu %p", i, alloc.backtrace[i]);
        
        // 尝试解析符号
        if (symbols[i]) {
            // 格式通常是: path/to/binary(function+offset) [address]
            char* mangled_start = strchr(symbols[i], '(');
            char* offset_start = mangled_start ? strchr(mangled_start, '+') : nullptr;
            
            if (mangled_start && offset_start) {
                *offset_start = '\0';
                std::string demangled = demangle(mangled_start + 1);
                fprintf(out, " %s", demangled.c_str());
                *offset_start = '+';
            } else {
                fprintf(out, " %s", symbols[i]);
            }
        }
        fprintf(out, "\n");
    }
    
    free(symbols);
}

// 信号处理函数
void signal_handler(int signum) {
    if (signum == SIGUSR1) {
        fprintf(stderr, "\n[Leak Detector] Received SIGUSR1, generating report...\n");
        leak_detector_report();
    } else if (signum == SIGUSR2) {
        auto& state = get_state();
        if (state.paused) {
            fprintf(stderr, "\n[Leak Detector] Received SIGUSR2, resuming tracking...\n");
            leak_detector_resume();
        } else {
            fprintf(stderr, "\n[Leak Detector] Received SIGUSR2, pausing tracking...\n");
            leak_detector_pause();
        }
    }
}

// Unix Socket 控制线程
void control_thread_func() {
    auto& state = get_state();
    
    // 创建 Unix socket
    const char* socket_path = "/tmp/leak_detector.sock";
    unlink(socket_path);  // 删除旧的 socket 文件
    
    int server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd < 0) {
        fprintf(stderr, "[Leak Detector] Failed to create control socket\n");
        return;
    }
    
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, socket_path, sizeof(addr.sun_path) - 1);
    
    if (bind(server_fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        fprintf(stderr, "[Leak Detector] Failed to bind control socket\n");
        close(server_fd);
        return;
    }
    
    if (listen(server_fd, 1) < 0) {
        fprintf(stderr, "[Leak Detector] Failed to listen on control socket\n");
        close(server_fd);
        return;
    }
    
    // 设置非阻塞
    fcntl(server_fd, F_SETFL, O_NONBLOCK);
    
    fprintf(stderr, "[Leak Detector] Control socket listening at %s\n", socket_path);
    fprintf(stderr, "[Leak Detector] Use 'leak_detector_ctl' to interact\n");
    
    while (!state.should_exit) {
        int client_fd = accept(server_fd, nullptr, nullptr);
        if (client_fd < 0) {
            usleep(100000);  // 100ms
            continue;
        }
        
        char buffer[256];
        ssize_t n = read(client_fd, buffer, sizeof(buffer) - 1);
        if (n > 0) {
            buffer[n] = '\0';
            
            // 去除换行符
            char* newline = strchr(buffer, '\n');
            if (newline) *newline = '\0';
            
            RecursionGuard guard;
            
            // 处理命令
            if (strcmp(buffer, "report") == 0) {
                leak_detector_report();
                write(client_fd, "Report generated\n", 17);
            } else if (strcmp(buffer, "pause") == 0) {
                leak_detector_pause();
                write(client_fd, "Tracking paused\n", 16);
            } else if (strcmp(buffer, "resume") == 0) {
                leak_detector_resume();
                write(client_fd, "Tracking resumed\n", 17);
            } else if (strcmp(buffer, "reset") == 0) {
                leak_detector_reset();
                write(client_fd, "Statistics reset\n", 17);
            } else if (strcmp(buffer, "stats") == 0) {
                leak_detector_print_stats();
                write(client_fd, "Statistics printed\n", 19);
            } else if (strcmp(buffer, "help") == 0) {
                const char* help_msg = 
                    "Available commands:\n"
                    "  report  - Generate leak report\n"
                    "  pause   - Pause tracking\n"
                    "  resume  - Resume tracking\n"
                    "  reset   - Reset statistics\n"
                    "  stats   - Print statistics\n"
                    "  help    - Show this help\n";
                write(client_fd, help_msg, strlen(help_msg));
            } else {
                write(client_fd, "Unknown command. Type 'help' for usage.\n", 41);
            }
        }
        
        close(client_fd);
    }
    
    close(server_fd);
    unlink(socket_path);
}

} // anonymous namespace

extern "C" {

void leak_detector_init(const char* output_file) {
    auto& state = get_state();
    
    if (state.initialized.exchange(true)) {
        return; // 已经初始化
    }
    
    RecursionGuard guard;
    
    if (output_file && strcmp(output_file, "stderr") != 0) {
        state.output_file = fopen(output_file, "w");
        if (!state.output_file) {
            fprintf(stderr, "Failed to open output file: %s, using stderr\n", output_file);
            state.output_file = stderr;
        }
    }
    
    fprintf(state.output_file, "=== Leak Detector Initialized ===\n");
    fprintf(state.output_file, "PID: %d\n", getpid());
    fprintf(state.output_file, "Backtrace depth: %zu\n", MAX_BACKTRACE_DEPTH);
    fprintf(state.output_file, "\nInteractive controls:\n");
    fprintf(state.output_file, "  Signal SIGUSR1 (kill -USR1 %d) - Generate report\n", getpid());
    fprintf(state.output_file, "  Signal SIGUSR2 (kill -USR2 %d) - Pause/Resume tracking\n", getpid());
    fprintf(state.output_file, "  Unix socket: /tmp/leak_detector.sock\n");
    fprintf(state.output_file, "\n");
    fflush(state.output_file);
    
    // 注册信号处理
    signal(SIGUSR1, signal_handler);
    signal(SIGUSR2, signal_handler);
    
    // 启动控制线程
    state.control_thread = new std::thread(control_thread_func);
}

void leak_detector_shutdown() {
    auto& state = get_state();
    
    if (!state.initialized) {
        return;
    }
    
    RecursionGuard guard;
    state.tracking_enabled = false;
    state.should_exit = true;
    
    // 等待控制线程结束
    if (state.control_thread) {
        state.control_thread->join();
        delete state.control_thread;
        state.control_thread = nullptr;
    }
    
    leak_detector_report();
    
    if (state.output_file != stderr && state.output_file != stdout) {
        fclose(state.output_file);
    }
}

void leak_detector_track_malloc(void* ptr, size_t size) {
    if (!ptr || in_tracking) {
        return;
    }
    
    auto& state = get_state();
    if (!state.tracking_enabled || state.paused) {
        return;
    }
    
    RecursionGuard guard;
    std::lock_guard<std::mutex> lock(state.mutex);
    
    state.allocations[ptr] = Allocation(size);
    state.total_allocations++;
    state.total_bytes_allocated += size;
}

void leak_detector_track_free(void* ptr) {
    if (!ptr || in_tracking) {
        return;
    }
    
    auto& state = get_state();
    if (!state.tracking_enabled || state.paused) {
        return;
    }
    
    RecursionGuard guard;
    std::lock_guard<std::mutex> lock(state.mutex);
    
    auto it = state.allocations.find(ptr);
    if (it != state.allocations.end()) {
        state.total_bytes_freed += it->second.size;
        state.allocations.erase(it);
        state.total_frees++;
    }
}

void leak_detector_track_realloc(void* old_ptr, void* new_ptr, size_t size) {
    if (in_tracking) {
        return;
    }
    
    auto& state = get_state();
    if (!state.tracking_enabled || state.paused) {
        return;
    }
    
    RecursionGuard guard;
    std::lock_guard<std::mutex> lock(state.mutex);
    
    // 移除旧指针
    if (old_ptr) {
        auto it = state.allocations.find(old_ptr);
        if (it != state.allocations.end()) {
            state.total_bytes_freed += it->second.size;
            state.allocations.erase(it);
            state.total_frees++;
        }
    }
    
    // 添加新指针
    if (new_ptr && size > 0) {
        state.allocations[new_ptr] = Allocation(size);
        state.total_allocations++;
        state.total_bytes_allocated += size;
    }
}

void leak_detector_report() {
    auto& state = get_state();
    RecursionGuard guard;
    std::lock_guard<std::mutex> lock(state.mutex);
    
    FILE* out = state.output_file;
    
    // 计算运行时间
    auto now = std::chrono::steady_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::seconds>(now - state.start_time);
    
    fprintf(out, "\n");
    fprintf(out, "========================================\n");
    fprintf(out, "===   Memory Leak Detection Report  ===\n");
    fprintf(out, "========================================\n\n");
    
    fprintf(out, "Runtime: %ld seconds\n", duration.count());
    fprintf(out, "Status: %s\n\n", state.paused ? "PAUSED" : "ACTIVE");
    
    fprintf(out, "Statistics:\n");
    fprintf(out, "  Total allocations: %zu\n", state.total_allocations);
    fprintf(out, "  Total frees:       %zu\n", state.total_frees);
    fprintf(out, "  Total allocated:   %zu bytes\n", state.total_bytes_allocated);
    fprintf(out, "  Total freed:       %zu bytes\n\n", state.total_bytes_freed);
    
    if (state.allocations.empty()) {
        fprintf(out, "✓ No memory leaks detected!\n");
    } else {
        size_t leaked_bytes = 0;
        for (const auto& pair : state.allocations) {
            leaked_bytes += pair.second.size;
        }
        
        fprintf(out, "✗ Memory leaks detected!\n");
        fprintf(out, "  Leaked blocks: %zu\n", state.allocations.size());
        fprintf(out, "  Leaked bytes:  %zu\n\n", leaked_bytes);
        
        fprintf(out, "Leak details:\n");
        fprintf(out, "----------------------------------------\n");
        
        size_t leak_num = 1;
        for (const auto& pair : state.allocations) {
            fprintf(out, "\nLeak #%zu:\n", leak_num++);
            fprintf(out, "  Address: %p\n", pair.first);
            fprintf(out, "  Size:    %zu bytes\n", pair.second.size);
            fprintf(out, "  Backtrace:\n");
            print_backtrace(out, pair.second);
        }
    }
    
    fprintf(out, "\n========================================\n");
    fflush(out);
}

void leak_detector_pause() {
    auto& state = get_state();
    state.paused = true;
    fprintf(stderr, "[Leak Detector] Tracking paused\n");
}

void leak_detector_resume() {
    auto& state = get_state();
    state.paused = false;
    fprintf(stderr, "[Leak Detector] Tracking resumed\n");
}

void leak_detector_reset() {
    auto& state = get_state();
    RecursionGuard guard;
    std::lock_guard<std::mutex> lock(state.mutex);
    
    state.allocations.clear();
    state.total_allocations = 0;
    state.total_frees = 0;
    state.total_bytes_allocated = 0;
    state.total_bytes_freed = 0;
    state.start_time = std::chrono::steady_clock::now();
    
    fprintf(stderr, "[Leak Detector] Statistics reset\n");
}

void leak_detector_print_stats() {
    auto& state = get_state();
    RecursionGuard guard;
    std::lock_guard<std::mutex> lock(state.mutex);
    
    auto now = std::chrono::steady_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::seconds>(now - state.start_time);
    
    size_t current_leaked = 0;
    for (const auto& pair : state.allocations) {
        current_leaked += pair.second.size;
    }
    
    fprintf(stderr, "\n=== Leak Detector Statistics ===\n");
    fprintf(stderr, "Runtime:           %ld seconds\n", duration.count());
    fprintf(stderr, "Status:            %s\n", state.paused ? "PAUSED" : "ACTIVE");
    fprintf(stderr, "Total allocations: %zu\n", state.total_allocations);
    fprintf(stderr, "Total frees:       %zu\n", state.total_frees);
    fprintf(stderr, "Total allocated:   %zu bytes\n", state.total_bytes_allocated);
    fprintf(stderr, "Total freed:       %zu bytes\n", state.total_bytes_freed);
    fprintf(stderr, "Current leaked:    %zu blocks, %zu bytes\n", 
            state.allocations.size(), current_leaked);
    fprintf(stderr, "================================\n\n");
}

void leak_detector_set_output(const char* filename) {
    auto& state = get_state();
    RecursionGuard guard;
    std::lock_guard<std::mutex> lock(state.mutex);
    
    if (state.output_file != stderr && state.output_file != stdout) {
        fclose(state.output_file);
    }
    
    if (filename && strcmp(filename, "stderr") != 0) {
        state.output_file = fopen(filename, "w");
        if (!state.output_file) {
            fprintf(stderr, "[Leak Detector] Failed to open %s, using stderr\n", filename);
            state.output_file = stderr;
        } else {
            fprintf(stderr, "[Leak Detector] Output redirected to %s\n", filename);
        }
    } else {
        state.output_file = stderr;
        fprintf(stderr, "[Leak Detector] Output redirected to stderr\n");
    }
}

} // extern "C"
