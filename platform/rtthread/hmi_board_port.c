#define LOG_TAG "hmi.board"
#define LOG_LVL LOG_LVL_INFO
#include "platform/rtthread/hmi_board_port.h"
#include "platform/rtthread/hmi_board_color.h"
#include <aic_core.h>
#include <aic_time.h>
#include <lvgl.h>
#include <mpp_fb.h>
#include <rtdevice.h>
#include <rtthread.h>
#include <string.h>
#include <ulog.h>
uint32_t hmi_board_now_ms(void)
{
    return (uint32_t)aic_get_time_ms();
}
#ifdef AIC_HMI_DISPLAY_EXCLUSIVE
/* UI 独占显示层：关掉视频层与额外 UI 矩形，全局 alpha 255，关闭色键。用视频层的产品在 Kconfig 关掉此项。 */
static bool display_takeover(void)
{
    struct mpp_fb *fb = mpp_fb_open();
    if (!fb)
        return false;
    struct aicfb_layer_data layer = {.layer_id = AICFB_LAYER_TYPE_VIDEO};
    bool ok = mpp_fb_ioctl(fb, AICFB_UPDATE_LAYER_CONFIG, &layer) == 0;
    layer.layer_id = AICFB_LAYER_TYPE_UI;
    for (unsigned rect = 1; rect < 4; ++rect)
    {
        layer.rect_id = rect;
        if (mpp_fb_ioctl(fb, AICFB_UPDATE_LAYER_CONFIG, &layer) != 0)
            ok = false;
    }
    struct aicfb_alpha_config alpha = {
        .layer_id = AICFB_LAYER_TYPE_UI, .enable = 1, .mode = AICFB_GLOBAL_ALPHA_MODE, .value = 255};
    struct aicfb_ck_config ck = {.layer_id = AICFB_LAYER_TYPE_UI};
    if (mpp_fb_ioctl(fb, AICFB_UPDATE_ALPHA_CONFIG, &alpha) != 0)
        ok = false;
    if (mpp_fb_ioctl(fb, AICFB_UPDATE_CK_CONFIG, &ck) != 0)
        ok = false;
    mpp_fb_close(fb);
    if (ok)
        LOG_I("display exclusive: video/extra UI rects off; alpha=255; color key off");
    else
        LOG_E("display exclusive takeover failed");
    return ok;
}
#endif
static uint32_t flush_count;
/* 只有 LVGL 线程写这份统计，其他线程读取已发布的副本。 */
static hmi_diag_touch_t touch;
static lv_indev_read_cb_t pointer_read;
static void count_read(lv_indev_t *indev, lv_indev_data_t *data)
{
    static lv_indev_state_t last_state = LV_INDEV_STATE_RELEASED;
    pointer_read(indev, data);
    ++touch.reads;
    /* 在 LVGL 查找控件前统计状态变化，长按和拖动只计一次按下。 */
    if (last_state != data->state)
    {
        last_state = data->state;
        if (last_state == LV_INDEV_STATE_PRESSED)
            ++touch.presses;
        else
            ++touch.releases;
    }
}
static void flush_event(lv_event_t *event)
{
    (void)event;
    ++flush_count;
}
static void click_event(lv_event_t *event)
{
    (void)event;
    ++touch.clicks;
}
static lv_indev_t *pointer_indev(void)
{
    for (lv_indev_t *indev = lv_indev_get_next(NULL); indev; indev = lv_indev_get_next(indev))
        if (lv_indev_get_type(indev) == LV_INDEV_TYPE_POINTER)
            return indev;
    return NULL;
}
bool hmi_board_display_init(void)
{
    /* SDK 的 LVGL 线程已经建好显示与输入设备（lv_port_disp_init / lv_port_indev_init）。 */
    lv_display_t *display = lv_display_get_default();
    if (!display)
    {
        LOG_E("no LVGL display");
        return false;
    }
#ifdef AIC_HMI_DISPLAY_EXCLUSIVE
    if (!display_takeover())
        return false;
#endif
    lv_display_add_event_cb(display, flush_event, LV_EVENT_FLUSH_FINISH, NULL);
    lv_indev_t *pointer = pointer_indev();
    if (pointer)
    {
        /* 每次调用仍由 SDK 读取一次，保留原始坐标、按压状态和连续读取标志。 */
        lv_indev_read_cb_t read = lv_indev_get_read_cb(pointer);
        if (read && read != count_read)
        {
            pointer_read = read;
            lv_indev_set_read_cb(pointer, count_read);
            lv_indev_add_event_cb(pointer, click_event, LV_EVENT_CLICKED, NULL);
        }
    }
    else
        LOG_W("no pointer input device; UI runs without touch");
    hmi_board_color_init();
    return true;
}
void hmi_board_diagnostics(hmi_diagnostics_t *diag)
{
    if (!diag)
        return;
    diag->data.ui.flush_available = true;
    diag->data.ui.flush_count = flush_count;
    lv_indev_t *pointer = pointer_indev();
    lv_display_t *display = lv_display_get_default();
    if (pointer && display)
    {
        lv_point_t point;
        lv_indev_get_point(pointer, &point);
        touch.available = true;
        touch.range_x = lv_display_get_horizontal_resolution(display);
        touch.range_y = lv_display_get_vertical_resolution(display);
        touch.x = point.x;
        touch.y = point.y;
        touch.state = lv_indev_get_state(pointer);
        diag->data.touch = touch;
    }
}
