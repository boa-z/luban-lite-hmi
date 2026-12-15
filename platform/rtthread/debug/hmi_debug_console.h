#ifndef HMI_DEBUG_CONSOLE_H
#define HMI_DEBUG_CONSOLE_H
#include "diagnostics/hmi_diagnostics.h"
/** @brief 初始化静态 RT-Thread mutex，绑定运行期有效的身份和诊断实例；仅启动线程调用一次。 */
bool hmi_debug_init(hmi_diagnostics_t *diag, const hmi_build_info_t *build);
/** @brief owner 更新数据前取原生 mutex；线程上下文，禁止 ISR 调用。 */
void hmi_debug_lock(void);
/** @brief owner 更新结束后释放 mutex；不得在锁内执行串口查询输出。 */
void hmi_debug_unlock(void);
#ifdef HMI_INPUT_MONITOR
/** @brief UI 启动时移交日志消费权，失败时仍由 UI 线程消费。 */
bool hmi_input_monitor_start(const hmi_diagnostics_t *diagnostics);
#endif
/** @brief 单线程消费诊断历史，释放发布锁后再交给 ULog。 */
void hmi_debug_log_drain(void);
/** @brief 将 LVGL 日志回调接入 ULog；LVGL 初始化后、创建对象前调用。 */
void hmi_debug_lvgl_log_init(void);
#endif
