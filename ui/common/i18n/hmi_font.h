#ifndef HMI_FONT_H
#define HMI_FONT_H
#include "lvgl.h"

#if LV_USE_FREETYPE
/** @brief 按文件、字号与回退链复用字体，文件名由静态资源表持有。 */
const lv_font_t *hmi_font_face(const char *file, uint32_t size, const lv_font_t *fallback);
/** @brief 加载语言指定字体，使用同角色默认字体补字。 */
const lv_font_t *hmi_font_localized(const char *file, const char *base, uint32_t size,
                                    const lv_font_t *fallback);
/** @brief 所有界面销毁后、LVGL 退出前释放字体。 */
void hmi_font_shutdown(void);
#endif
#endif
