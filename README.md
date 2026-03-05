# Mini Leak Detector

一个完整的内存泄漏检测系统，支持两种注入方式：**preload** 和 **inject**。

## 特性

✅ 支持 `malloc`、`free`、`calloc`、`realloc`、`posix_memalign`  
✅ 完整的调用栈追踪（最多 16 层）  
✅ 符号解析和 C++ 名称还原  
✅ 两种注入方式：preload 和 inject  
✅ 详细的泄漏报告  
✅ 线程安全  
✅ 递归调用保护  
✅ **实时交互控制**（信号和 Unix Socket）  
✅ **暂停/恢复追踪**  
✅ **运行时报告生成**  
✅ **统计信息查看**  

## 项目结构

```
mini_leak_detector/
├── leak_detector.h          # 核心接口
├── leak_detector.cpp        # 核心实现（追踪和报告）
├── preload_hook.cpp         # Preload 方式的 hook
├── inject_hook.cpp          # Inject 方式的 hook（GOT/PLT 改写）
├── test_example.cpp         # 测试程序
├── Makefile                 # 构建系统
└── README.md                # 本文档
```

## 快速开始

### 1. 编译

```bash
make
```

这会生成：
- `libleak_detector_preload.so` - Preload 方式的库
- `libleak_detector_inject.so` - Inject 方式的库
- `test_example` - 基础测试程序
- `test_interactive` - 交互式测试程序
- `leak_detector_ctl` - 命令行控制工具

### 2. 运行测试

```bash
# 基础测试
make test-preload

# 交互式测试（推荐）
make test-interactive
```

## 交互式控制

### 方式 1: 命令行工具（推荐）

在程序运行时，使用 `leak_detector_ctl` 工具：

```bash
# 在一个终端运行程序
LD_PRELOAD=./libleak_detector_preload.so ./your_program

# 在另一个终端使用控制工具
./leak_detector_ctl stats    # 查看统计信息
./leak_detector_ctl report   # 生成泄漏报告
./leak_detector_ctl pause    # 暂停追踪
./leak_detector_ctl resume   # 恢复追踪
./leak_detector_ctl reset    # 重置统计
./leak_detector_ctl help     # 显示帮助
```

### 方式 2: 信号控制

```bash
# 获取程序 PID
PID=$(pgrep your_program)

# 生成报告
kill -USR1 $PID

# 暂停/恢复追踪（切换）
kill -USR2 $PID
```

### 交互式测试示例

```bash
# 启动交互式测试
make test-interactive

# 程序会持续运行并定期泄漏内存
# 在另一个终端尝试：
./leak_detector_ctl stats    # 查看当前统计
./leak_detector_ctl report   # 生成报告
./leak_detector_ctl pause    # 暂停追踪
./leak_detector_ctl resume   # 恢复追踪
```

## 使用方法

### 方式 1: Preload（推荐）

```bash
LD_PRELOAD=./libleak_detector_preload.so ./your_program
```

**优点：**
- 实现简单，性能好
- 适用于大多数场景

**缺点：**
- 必须在程序启动时加载
- 对某些特殊情况可能失效（如 RTLD_DEEPBIND）

### 方式 2: Inject

```bash
LD_PRELOAD=./libleak_detector_inject.so ./your_program
```

或者运行时注入（通过 GDB）：

```bash
# 启动程序
./your_program &
PID=$!

# 使用 GDB 注入
gdb -p $PID
(gdb) call dlopen("./libleak_detector_inject.so", 2)
(gdb) call leak_detector_inject("leak_report.txt")
(gdb) detach
(gdb) quit
```

**优点：**
- 支持运行时注入
- 可以绕过某些符号拦截限制

**缺点：**
- 实现复杂
- 需要修改内存页权限

### 环境变量

```bash
# 指定输出文件（默认为 stderr）
export LEAK_DETECTOR_OUTPUT=leak_report.txt
LD_PRELOAD=./libleak_detector_preload.so ./your_program
```

## 输出示例

```
=== Leak Detector Initialized ===
PID: 12345
Backtrace depth: 16

Interactive controls:
  Signal SIGUSR1 (kill -USR1 12345) - Generate report
  Signal SIGUSR2 (kill -USR2 12345) - Pause/Resume tracking
  Unix socket: /tmp/leak_detector.sock

=== Interactive Leak Detector Test ===
PID: 12345

This program will run continuously.
Use the control tool to interact:
  ./leak_detector_ctl stats   - Show statistics
  ./leak_detector_ctl report  - Generate report
  ./leak_detector_ctl pause   - Pause tracking
  ./leak_detector_ctl resume  - Resume tracking

--- Iteration 1 ---
[Test] Allocated 128 bytes at 0x55a8b2c01260 (normal allocation)
[Test] Freed 0x55a8b2c01260

# 使用控制工具查看统计
$ ./leak_detector_ctl stats

=== Leak Detector Statistics ===
Runtime:           15 seconds
Status:            ACTIVE
Total allocations: 8
Total frees:       5
Total allocated:   1280 bytes
Total freed:       640 bytes
Current leaked:    3 blocks, 640 bytes
================================

# 生成报告
$ ./leak_detector_ctl report

========================================
===   Memory Leak Detection Report  ===
========================================

Runtime: 15 seconds
Status: ACTIVE

Statistics:
  Total allocations: 8
  Total frees:       5
  Total allocated:   1280 bytes
  Total freed:       640 bytes

✗ Memory leaks detected!
  Leaked blocks: 3
  Leaked bytes:  640

Leak details:
----------------------------------------

Leak #1:
  Address: 0x55a8b2c012a0
  Size:    256 bytes
  Backtrace:
    #0 0x55a8b1e012a3 allocate_and_leak(unsigned long, char const*)
    #1 0x55a8b1e01456 main
    #2 0x7f9c8e429d90 __libc_start_call_main
    ...

========================================
```

## 工作原理

### Preload 方式

1. 通过 `LD_PRELOAD` 加载共享库
2. 重新定义 `malloc`、`free` 等函数
3. 使用 `dlsym(RTLD_NEXT)` 获取真实的 libc 函数
4. 在调用真实函数前后插入追踪代码

```cpp
void* malloc(size_t size) {
    void* ptr = real_malloc(size);  // 调用真实 malloc
    track_allocation(ptr, size);     // 记录分配
    return ptr;
}
```

### Inject 方式

1. 遍历所有已加载的共享库（`dl_iterate_phdr`）
2. 解析 ELF 文件的动态段（PT_DYNAMIC）
3. 找到 GOT/PLT 表（DT_JMPREL、DT_RELA）
4. 直接修改函数指针，指向 hook 函数

```cpp
// 修改 GOT 表
mprotect(page, size, PROT_READ | PROT_WRITE);
*got_entry = &hooked_malloc;  // 替换函数指针
mprotect(page, size, PROT_READ);
```

## 核心技术

### 1. 调用栈捕获

使用 `backtrace()` 函数（glibc 提供）：

```cpp
void* buffer[16];
int nptrs = backtrace(buffer, 16);
```

### 2. 符号解析

使用 `backtrace_symbols()` 和 C++ 名称还原：

```cpp
char** symbols = backtrace_symbols(buffer, nptrs);
char* demangled = abi::__cxa_demangle(mangled_name, ...);
```

### 3. 递归保护

防止追踪代码本身触发内存分配：

```cpp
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
```

### 4. Dummy Pool

解决 `dlsym` 内部调用 `calloc` 的问题：

```cpp
char dummy_buffer[16384];
void* dummy_calloc(size_t num, size_t size) {
    return allocate_from_dummy_buffer(num * size);
}
```

### 5. 信号处理

使用 POSIX 信号实现实时控制：

```cpp
void signal_handler(int signum) {
    if (signum == SIGUSR1) {
        leak_detector_report();  // 生成报告
    } else if (signum == SIGUSR2) {
        toggle_pause();  // 暂停/恢复
    }
}

signal(SIGUSR1, signal_handler);
signal(SIGUSR2, signal_handler);
```

### 6. Unix Socket 通信

使用 Unix Domain Socket 实现命令控制：

```cpp
// 服务端（在被追踪程序中）
int server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
bind(server_fd, "/tmp/leak_detector.sock", ...);
listen(server_fd, 1);

// 接收命令并执行
int client_fd = accept(server_fd, ...);
read(client_fd, command, ...);
execute_command(command);

// 客户端（leak_detector_ctl）
int sock_fd = socket(AF_UNIX, SOCK_STREAM, 0);
connect(sock_fd, "/tmp/leak_detector.sock", ...);
write(sock_fd, "report\n", ...);
```

### 7. 多线程控制

使用独立线程处理控制请求：

```cpp
std::thread control_thread([]() {
    while (!should_exit) {
        // 监听 socket 连接
        // 处理控制命令
    }
});
```

## 限制和注意事项

1. **性能开销**：每次内存分配都会捕获调用栈，有一定性能开销
2. **静态链接**：无法追踪静态链接的程序
3. **内存开销**：需要存储所有未释放的分配记录
4. **线程安全**：使用全局锁，高并发场景可能有性能瓶颈

## 与 Heaptrack 的对比

| 特性 | Mini Leak Detector | Heaptrack |
|------|-------------------|-----------|
| 代码量 | ~800 行 | ~10000+ 行 |
| 调用栈 | 16 层 | 完整 |
| 输出格式 | 文本 | 压缩二进制 |
| 可视化 | 无 | GUI 分析工具 |
| 性能 | 中等 | 优化更好 |
| 易用性 | 简单 | 功能丰富 |

## 扩展建议

如果需要更强大的功能，可以添加：

1. **压缩输出**：使用 zlib 压缩报告
2. **实时监控**：定期输出内存使用情况
3. **过滤规则**：忽略特定的分配
4. **统计图表**：生成内存使用趋势图
5. **与 Valgrind 集成**：结合使用

## 编译选项说明

```makefile
CXXFLAGS = -std=c++11 -Wall -Wextra -fPIC -g -O0 -rdynamic
```

- `-fPIC`: 生成位置无关代码（共享库必需）
- `-g`: 包含调试信息
- `-O0`: 不优化（便于调试）
- `-rdynamic`: 导出符号到动态符号表（backtrace 需要）

## 故障排除

### 问题 1: 找不到符号

```
Failed to find original memory functions!
```

**解决方案**：确保系统有 glibc 的动态库。

### 问题 2: 段错误

```
Segmentation fault
```

**解决方案**：
1. 检查是否有递归调用
2. 增加 dummy pool 大小
3. 使用 `gdb` 调试

### 问题 3: 没有调用栈信息

```
Backtrace: (empty)
```

**解决方案**：
1. 编译时添加 `-rdynamic` 标志
2. 确保程序有调试符号（`-g`）

## 许可证

本项目基于 heaptrack 的设计思想，采用 LGPL-2.1 许可证。

## 参考资料

- [Heaptrack 项目](https://github.com/KDE/heaptrack)
- [ELF 格式规范](https://refspecs.linuxfoundation.org/elf/elf.pdf)
- [动态链接器文档](https://man7.org/linux/man-pages/man8/ld.so.8.html)
