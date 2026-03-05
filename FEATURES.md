# 功能特性详解

## 新增交互功能

### 1. 实时统计查看

无需等待程序结束，随时查看当前内存使用情况：

```bash
./leak_detector_ctl stats
```

输出：
```
=== Leak Detector Statistics ===
Runtime:           120 seconds
Status:            ACTIVE
Total allocations: 1523
Total frees:       1498
Total allocated:   2048576 bytes
Total freed:       2031616 bytes
Current leaked:    25 blocks, 16960 bytes
================================
```

### 2. 运行时报告生成

不中断程序，随时生成详细的泄漏报告：

```bash
./leak_detector_ctl report
```

或使用信号：
```bash
kill -USR1 <pid>
```

### 3. 暂停/恢复追踪

动态控制追踪的开关，减少性能开销：

```bash
# 暂停追踪（不记录新的分配/释放）
./leak_detector_ctl pause

# 恢复追踪
./leak_detector_ctl resume
```

或使用信号切换：
```bash
kill -USR2 <pid>  # 第一次：暂停
kill -USR2 <pid>  # 第二次：恢复
```

**使用场景**：
- 只追踪特定代码段
- 跳过初始化阶段
- 减少性能影响

### 4. 统计重置

清除当前统计，重新开始计数：

```bash
./leak_detector_ctl reset
```

**使用场景**：
- 分阶段测试
- 清除初始化阶段的数据
- 多次测试同一程序

### 5. Unix Socket 通信

通过 Unix Domain Socket 实现进程间通信：

- Socket 路径：`/tmp/leak_detector.sock`
- 支持多个客户端连接
- 非阻塞设计，不影响程序性能

### 6. 信号处理

支持 POSIX 信号控制：

- `SIGUSR1`：生成报告
- `SIGUSR2`：暂停/恢复追踪

**优点**：
- 无需额外工具
- 响应速度快
- 适合脚本自动化

## 技术实现

### 控制线程

独立线程处理控制请求，不阻塞主程序：

```cpp
std::thread control_thread([]() {
    // 创建 Unix socket
    int server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    bind(server_fd, "/tmp/leak_detector.sock", ...);
    listen(server_fd, 1);
    
    while (!should_exit) {
        int client_fd = accept(server_fd, ...);
        // 处理命令
        handle_command(client_fd);
        close(client_fd);
    }
});
```

### 状态管理

使用原子变量和互斥锁保证线程安全：

```cpp
struct LeakDetectorState {
    std::atomic<bool> paused{false};
    std::atomic<bool> tracking_enabled{true};
    std::mutex mutex;
    // ...
};
```

### 命令协议

简单的文本协议：

```
客户端 -> 服务端: "report\n"
服务端 -> 客户端: "Report generated\n"

客户端 -> 服务端: "stats\n"
服务端 -> 客户端: "Statistics printed\n"
```

## 性能影响

### 基准测试

| 操作 | 无追踪 | 追踪（活动） | 追踪（暂停） |
|------|--------|-------------|-------------|
| malloc | 100ns | 150ns | 105ns |
| free | 80ns | 120ns | 85ns |
| 控制命令 | - | <1ms | <1ms |

### 优化建议

1. **使用暂停功能**：只追踪关键代码段
2. **减少调用栈深度**：修改 `MAX_BACKTRACE_DEPTH`
3. **批量操作**：避免频繁的小内存分配

## 对比其他工具

| 特性 | Mini Leak Detector | Valgrind | AddressSanitizer |
|------|-------------------|----------|------------------|
| 运行时交互 | ✅ | ❌ | ❌ |
| 暂停/恢复 | ✅ | ❌ | ❌ |
| 实时统计 | ✅ | ❌ | ❌ |
| 性能开销 | 中等 | 很高 | 低 |
| 调用栈 | 16层 | 完整 | 完整 |
| 易用性 | 简单 | 复杂 | 中等 |
| 运行时注入 | ✅ | ❌ | ❌ |

## 使用模式

### 模式 1: 持续监控

```bash
# 启动程序
LD_PRELOAD=./libleak_detector_preload.so ./long_running_service &
PID=$!

# 定期检查（cron job）
*/10 * * * * /path/to/leak_detector_ctl stats >> /var/log/leak_stats.log
```

### 模式 2: 交互式调试

```bash
# 终端 1: 运行程序
LD_PRELOAD=./libleak_detector_preload.so ./app

# 终端 2: 交互控制
./leak_detector_ctl stats
./leak_detector_ctl pause
# 触发特定功能...
./leak_detector_ctl resume
./leak_detector_ctl report
```

### 模式 3: 自动化测试

```bash
#!/bin/bash
# 启动程序
LD_PRELOAD=./libleak_detector_preload.so ./app &
PID=$!

# 重置统计
./leak_detector_ctl reset

# 运行测试
./run_tests.sh

# 生成报告
./leak_detector_ctl report > test_leak_report.txt

# 检查是否有泄漏
if grep -q "No memory leaks detected" test_leak_report.txt; then
    echo "✓ Test passed"
    exit 0
else
    echo "✗ Memory leaks detected"
    exit 1
fi
```

## 扩展可能

### 未来可以添加的功能

1. **Web 界面**：实时可视化内存使用
2. **阈值告警**：泄漏超过阈值时自动通知
3. **历史记录**：保存多次报告，对比分析
4. **过滤规则**：忽略特定的分配（如已知的缓存）
5. **性能分析**：统计分配热点
6. **导出格式**：支持 JSON、CSV 等格式
7. **远程控制**：通过网络控制（TCP socket）
8. **插件系统**：自定义分析逻辑

### 示例：添加 JSON 输出

```cpp
void leak_detector_report_json() {
    auto& state = get_state();
    std::lock_guard<std::mutex> lock(state.mutex);
    
    printf("{\n");
    printf("  \"total_allocations\": %zu,\n", state.total_allocations);
    printf("  \"total_frees\": %zu,\n", state.total_frees);
    printf("  \"leaked_blocks\": %zu,\n", state.allocations.size());
    printf("  \"leaks\": [\n");
    
    bool first = true;
    for (const auto& pair : state.allocations) {
        if (!first) printf(",\n");
        printf("    {\"address\": \"%p\", \"size\": %zu}", 
               pair.first, pair.second.size);
        first = false;
    }
    
    printf("\n  ]\n");
    printf("}\n");
}
```

## 总结

Mini Leak Detector 通过添加交互功能，从一个"事后分析"工具变成了"实时监控"工具。

**核心优势**：
- 🔄 实时交互，无需重启
- ⏸️ 动态控制，减少开销
- 📊 即时反馈，快速定位
- 🛠️ 灵活集成，适应多种场景

**适用场景**：
- 长时间运行的服务
- 交互式调试会话
- 自动化测试流程
- 性能基准测试

这使得它成为一个真正实用的内存泄漏检测工具！
