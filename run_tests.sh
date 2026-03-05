#!/bin/bash

# Mini Leak Detector - 测试脚本

set -e

echo "========================================="
echo "Mini Leak Detector - Test Suite"
echo "========================================="
echo ""

# 检查是否已编译
if [ ! -f "libleak_detector_preload.so" ] || [ ! -f "test_example" ]; then
    echo "Building project..."
    make clean
    make
    echo ""
fi

# 测试 1: Preload 方式
echo "========================================="
echo "Test 1: Preload Method"
echo "========================================="
LD_PRELOAD=./libleak_detector_preload.so ./test_example
echo ""
echo "Press Enter to continue..."
read

# 测试 2: Inject 方式
echo "========================================="
echo "Test 2: Inject Method"
echo "========================================="
LD_PRELOAD=./libleak_detector_inject.so LEAK_DETECTOR_OUTPUT=stderr ./test_example
echo ""
echo "Press Enter to continue..."
read

# 测试 3: 输出到文件
echo "========================================="
echo "Test 3: Output to File"
echo "========================================="
LD_PRELOAD=./libleak_detector_preload.so LEAK_DETECTOR_OUTPUT=leak_report.txt ./test_example

if [ -f "leak_report.txt" ]; then
    echo ""
    echo "Report saved to leak_report.txt"
    echo "Content:"
    echo "----------------------------------------"
    cat leak_report.txt
    echo "----------------------------------------"
fi

echo ""
echo "========================================="
echo "All tests completed!"
echo "========================================="
