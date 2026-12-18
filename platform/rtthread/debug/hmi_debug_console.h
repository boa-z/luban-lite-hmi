#ifndef HMI_DEBUG_CONSOLE_H
#define HMI_DEBUG_CONSOLE_H
#include "diagnostics/hmi_diagnostics.h"
/** @brief 初始化静态 RT-Thread mutex，绑定运行期有效的身份和诊断实例；仅启动线程调用一次。 */
bool hmi_debug_init(hmi_diagnostics_t *diag, const hmi_build_info_t *build);
/** @brief 将 LVGL 日志回调接入 ULog；LVGL 初始化后、创建对象前调用。 */
void hmi_debug_lvgl_log_init(void);
#endif
