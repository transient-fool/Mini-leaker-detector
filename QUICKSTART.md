# 快速开始指南

## 5 分钟上手 Mini Leak Detector

### 步骤 1: 编译

```bash
cd mini_leak_detector
make
```

### 步骤 2: 运行交互式演示

```bash
make test-interactive
```

你会看到：
```
=== Interactive Leak Detector Test ===
PID: 12345

This program will run continuously.
Use the control tool to interact:
  ./leak_detector_ctl stats   - Show statistics
  ./leak_detector_ctl report  - Generate report
  ...
```

### 步骤 3: 在另一个终端尝试控制命令

打开新终端，进入同一目录：

```bash
# 查看实时统计
./leak_detector_ctl stats

# 生成泄漏报告
./leak_detector_ctl report

# 暂停追踪
./leak_detector_ctl pause

# 恢复追踪
./leak_detector_ctl resume

# 重置统计
./leak_detector_ctl reset
```

### 步骤 4: 使用信号控制

```bash
# 获取程序 PID（在程序输出中显示）
PID=12345

# 生成报告
kill -USR1 $PID

# 暂停/恢复（切换）
kill -USR2 $PID
```

### 步骤 5: 用于你自己的程序

```bash
# 方式 1: 使用 LD_PRELOAD
LD_PRELOAD=./libleak_detector_preload.so ./your_program

# 方式 2: 指定输出文件
LD_PRELOAD=./libleak_detector_preload.so \
LEAK_DETECTOR_OUTPUT=leak_report.txt \
./your_program

# 方式 3: 使用 inject 方式
LD_PRELOAD=./libleak_detector_inject.so ./your_program
```

## 常用命令速查

| 命令 | 功能 |
|------|------|
| `./leak_detector_ctl stats` | 查看统计信息 |
| `./leak_detector_ctl report` | 生成泄漏报告 |
| `./leak_detector_ctl pause` | 暂停追踪 |
| `./leak_detector_ctl resume` | 恢复追踪 |
| `./leak_detector_ctl reset` | 重置统计 |
| `kill -USR1 <pid>` | 生成报告（信号） |
| `kill -USR2 <pid>` | 暂停/恢复（信号） |

## 实际使用场景

### 场景 1: 调试长时间运行的服务

```bash
# 启动服务
LD_PRELOAD=./libleak_detector_preload.so ./my_server &
SERVER_PID=$!

# 运行一段时间后检查
sleep 3600  # 1小时后
./leak_detector_ctl stats

# 发现问题，生成详细报告
./leak_detector_ctl report > leak_analysis.txt
```

### 场景 2: 性能测试期间监控

```bash
# 启动程序
LD_PRELOAD=./libleak_detector_preload.so ./benchmark &
PID=$!

# 开始测试前重置统计
./leak_detector_ctl reset

# 运行测试...
./run_benchmark.sh

# 测试后查看结果
./leak_detector_ctl report
```

### 场景 3: 分阶段追踪

```bash
# 启动程序
LD_PRELOAD=./libleak_detector_preload.so ./app &
PID=$!

# 初始化阶段 - 暂停追踪
./leak_detector_ctl pause

# 等待初始化完成...
sleep 10

# 开始追踪核心逻辑
./leak_detector_ctl resume
./leak_detector_ctl reset

# 运行核心功能...
./trigger_main_logic.sh

# 查看核心逻辑的泄漏
./leak_detector_ctl report
```

## 故障排除

### 问题: 找不到 socket

```
Error: Cannot connect to leak detector.
```

**解决**: 确保目标程序正在运行且已加载 leak detector。

### 问题: 权限错误

```
Permission denied: /tmp/leak_detector.sock
```

**解决**: 检查 `/tmp` 目录权限，或以相同用户运行。

### 问题: 没有调用栈

```
Backtrace: (empty)
```

**解决**: 编译程序时添加 `-g -rdynamic` 标志。

## 下一步

- 阅读 [README.md](README.md) 了解完整功能
- 查看 [test_example.cpp](test_example.cpp) 学习基础用法
- 查看 [test_interactive.cpp](test_interactive.cpp) 学习交互式用法
- 修改代码适配你的需求

## 提示

1. **性能影响**: 追踪会有性能开销，生产环境谨慎使用
2. **暂停功能**: 使用 pause/resume 可以只追踪关键代码段
3. **重置统计**: 使用 reset 可以清除之前的数据，重新开始
4. **信号 vs Socket**: 信号更快但功能少，Socket 更灵活
5. **输出文件**: 可以随时用 `set_output` 更改输出位置（需要修改代码添加此命令）

祝你调试愉快！🐛🔍
