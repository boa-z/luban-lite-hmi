#include "hmi_font.h"
#if LV_USE_FREETYPE
#include "hmi_i18n_runtime.h"
#include <stdio.h>
#include <string.h>

#ifndef HMI_FONT_DIR
#define HMI_FONT_DIR "/data/lvgl_data/font/"
#endif

typedef struct font_record
{
    struct font_record *next;
    const char *file;
    uint32_t size;
    const lv_font_t *fallback;
    lv_font_t *face;
    lv_font_t isolated;
    bool localized;
} font_record_t;

static font_record_t *fonts;

/** @brief 在界面线程中复用相同的字体链，避免切换语言时改写其他控件的回退关系。 */
static const lv_font_t *load_face(const char *file, uint32_t size, const lv_font_t *fallback, bool localized)
{
    for (font_record_t *record = fonts; record != NULL; record = record->next)
    {
        if (record->size == size && record->fallback == fallback && record->localized == localized &&
            strcmp(record->file, file) == 0)
        {
            return record->face;
        }
    }
    char path[sizeof(HMI_FONT_DIR) + 128U];
    int length = snprintf(path, sizeof(path), "%s%s", HMI_FONT_DIR, file);
    if (length < 0 || (size_t)length >= sizeof(path) || size == 0U)
    {
        return fallback;
    }
    font_record_t *record = lv_malloc(sizeof(*record));
    if (record == NULL)
    {
        return fallback;
    }
    lv_font_t *face = lv_freetype_font_create(path, LV_FREETYPE_FONT_RENDER_MODE_BITMAP, size,
                                              LV_FREETYPE_FONT_STYLE_NORMAL);
    if (face == NULL)
    {
        lv_free(record);
        return fallback;
    }
    record->file = file;
    record->size = size;
    record->face = face;
    record->fallback = fallback;
    record->localized = localized;
    face->fallback = fallback;
    if (localized)
    {
        hmi_i18n_font_isolated_forms(face, &record->isolated);
    }
    record->next = fonts;
    fonts = record;
    return face;
}

/** @brief 加载普通字体，保留调用方指定的回退顺序。 */
const lv_font_t *hmi_font_face(const char *file, uint32_t size, const lv_font_t *fallback)
{
    return load_face(file, size, fallback, false);
}

/** @brief 语言覆盖字体缺字时依次使用孤立形和默认字体。 */
const lv_font_t *hmi_font_localized(const char *file, const char *base, uint32_t size,
                                    const lv_font_t *fallback)
{
    const lv_font_t *standard = hmi_font_face(base, size, fallback);
    return strcmp(file, base) == 0 ? standard : load_face(file, size, standard, true);
}

/** @brief 按创建逆序释放，确保引用的回退字体最后销毁。 */
void hmi_font_shutdown(void)
{
    while (fonts != NULL)
    {
        font_record_t *record = fonts;
        fonts = record->next;
        lv_freetype_font_delete(record->face);
        lv_free(record);
    }
}
#endif
