#ifndef LEAK_DETECTOR_H
#define LEAK_DETECTOR_H

#include <cstddef>
#include <cstdio>

#ifdef __cplusplus
extern "C" {
#endif

// 核心追踪函数
void leak_detector_init(const char* output_file);
void leak_detector_shutdown();
void leak_detector_track_malloc(void* ptr, size_t size);
void leak_detector_track_free(void* ptr);
void leak_detector_track_realloc(void* old_ptr, void* new_ptr, size_t size);
void leak_detector_report();

// 交互控制函数
void leak_detector_pause();           // 暂停追踪
void leak_detector_resume();          // 恢复追踪
void leak_detector_reset();           // 重置统计
void leak_detector_print_stats();     // 打印统计信息
void leak_detector_set_output(const char* filename);  // 更改输出文件

// 用于 inject 模式的回调
typedef void (*leak_detector_callback_t)();

#ifdef __cplusplus
}
#endif

#endif // LEAK_DETECTOR_H
