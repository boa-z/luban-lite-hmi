#include "platform/rtthread/debug/hmi_debug_console.h"
#include <lvgl.h>
#include <ulog.h>
#if LV_USE_LOG
static void lvgl_log(lv_log_level_t level, const char *message)
{
    if (level == LV_LOG_LEVEL_ERROR)
        ulog_e("hmi.ui", "%s", message);
    else if (level == LV_LOG_LEVEL_WARN)
        ulog_w("hmi.ui", "%s", message);
    else if (level == LV_LOG_LEVEL_INFO)
        ulog_i("hmi.ui", "%s", message);
    else
        ulog_d("hmi.ui", "%s", message);
}
#endif
void hmi_debug_lvgl_log_init(void)
{
#if LV_USE_LOG
    lv_log_register_print_cb(lvgl_log);
#endif
}
