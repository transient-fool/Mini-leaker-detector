# Makefile for Mini Leak Detector

CXX = g++
CXXFLAGS = -std=c++11 -Wall -Wextra -fPIC -g -O0 -rdynamic
LDFLAGS = -ldl -pthread

# 目标文件
CORE_OBJ = leak_detector.o
PRELOAD_OBJ = preload_hook.o
INJECT_OBJ = inject_hook.o
TEST_OBJ = test_example.o

# 共享库
PRELOAD_LIB = libleak_detector_preload.so
INJECT_LIB = libleak_detector_inject.so

# 测试程序
TEST_PROG = test_example
TEST_INTERACTIVE = test_interactive
CTL_PROG = leak_detector_ctl

.PHONY: all clean test test-preload test-inject test-interactive help

all: $(PRELOAD_LIB) $(INJECT_LIB) $(TEST_PROG) $(TEST_INTERACTIVE) $(CTL_PROG)

# 编译核心模块
leak_detector.o: leak_detector.cpp leak_detector.h
	$(CXX) $(CXXFLAGS) -c leak_detector.cpp -o leak_detector.o

# 编译 preload hook
preload_hook.o: preload_hook.cpp leak_detector.h
	$(CXX) $(CXXFLAGS) -c preload_hook.cpp -o preload_hook.o

# 编译 inject hook
inject_hook.o: inject_hook.cpp leak_detector.h
	$(CXX) $(CXXFLAGS) -c inject_hook.cpp -o inject_hook.o

# 构建 preload 共享库
$(PRELOAD_LIB): leak_detector.o preload_hook.o
	$(CXX) -shared -o $(PRELOAD_LIB) leak_detector.o preload_hook.o $(LDFLAGS)

# 构建 inject 共享库
$(INJECT_LIB): leak_detector.o inject_hook.o
	$(CXX) -shared -o $(INJECT_LIB) leak_detector.o inject_hook.o $(LDFLAGS)

# 构建测试程序
$(TEST_PROG): test_example.cpp
	$(CXX) $(CXXFLAGS) test_example.cpp -o $(TEST_PROG) $(LDFLAGS)

# 构建交互式测试程序
$(TEST_INTERACTIVE): test_interactive.cpp
	$(CXX) $(CXXFLAGS) test_interactive.cpp -o $(TEST_INTERACTIVE) $(LDFLAGS)

# 构建控制工具
$(CTL_PROG): leak_detector_ctl.cpp
	$(CXX) $(CXXFLAGS) leak_detector_ctl.cpp -o $(CTL_PROG)

# 测试（默认使用 preload）
test: test-preload

# 使用 preload 方式测试
test-preload: $(PRELOAD_LIB) $(TEST_PROG)
	@echo "========================================="
	@echo "Testing with PRELOAD method"
	@echo "========================================="
	LD_PRELOAD=./$(PRELOAD_LIB) ./$(TEST_PROG)

# 使用 inject 方式测试
test-inject: $(INJECT_LIB) $(TEST_PROG)
	@echo "========================================="
	@echo "Testing with INJECT method"
	@echo "========================================="
	LD_PRELOAD=./$(INJECT_LIB) LEAK_DETECTOR_OUTPUT=stderr ./$(TEST_PROG)

# 输出到文件
test-file: $(PRELOAD_LIB) $(TEST_PROG)
	@echo "========================================="
	@echo "Testing with output to file"
	@echo "========================================="
	LD_PRELOAD=./$(PRELOAD_LIB) LEAK_DETECTOR_OUTPUT=leak_report.txt ./$(TEST_PROG)
	@echo ""
	@echo "Report saved to leak_report.txt"
	@cat leak_report.txt

# 交互式测试
test-interactive: $(PRELOAD_LIB) $(TEST_INTERACTIVE) $(CTL_PROG)
	@echo "========================================="
	@echo "Interactive Test"
	@echo "========================================="
	@echo "Starting interactive test program..."
	@echo ""
	@echo "The program will run continuously and leak memory periodically."
	@echo "Use './leak_detector_ctl <command>' to interact."
	@echo ""
	@echo "Press Ctrl+C to stop"
	@echo "========================================="
	@LD_PRELOAD=./$(PRELOAD_LIB) ./$(TEST_INTERACTIVE)

# 清理
clean:
	rm -f *.o *.so $(TEST_PROG) $(TEST_INTERACTIVE) $(CTL_PROG) leak_report.txt test.pid

# 帮助信息
help:
	@echo "Mini Leak Detector - Build System"
	@echo ""
	@echo "Targets:"
	@echo "  all              - Build all libraries and programs"
	@echo "  test             - Run test with preload method (default)"
	@echo "  test-preload     - Run test with preload method"
	@echo "  test-inject      - Run test with inject method"
	@echo "  test-file        - Run test and save report to file"
	@echo "  test-interactive - Run interactive test with control tool"
	@echo "  clean            - Remove all build artifacts"
	@echo "  help             - Show this help message"
	@echo ""
	@echo "Usage examples:"
	@echo "  make                    # Build everything"
	@echo "  make test               # Run test"
	@echo "  make test-interactive   # Interactive test"
	@echo "  make clean              # Clean up"
	@echo ""
	@echo "Interactive controls:"
	@echo "  ./leak_detector_ctl report   # Generate leak report"
	@echo "  ./leak_detector_ctl pause    # Pause tracking"
	@echo "  ./leak_detector_ctl resume   # Resume tracking"
	@echo "  ./leak_detector_ctl stats    # Show statistics"
	@echo "  ./leak_detector_ctl reset    # Reset statistics"
	@echo ""
	@echo "Signal controls:"
	@echo "  kill -USR1 <pid>   # Generate report"
	@echo "  kill -USR2 <pid>   # Pause/Resume tracking"
	@echo ""
	@echo "Manual usage:"
	@echo "  LD_PRELOAD=./libleak_detector_preload.so ./your_program"
	@echo "  LD_PRELOAD=./libleak_detector_inject.so ./your_program"
