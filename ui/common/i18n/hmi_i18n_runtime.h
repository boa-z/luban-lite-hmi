#ifndef HMI_I18N_RUNTIME_H
#define HMI_I18N_RUNTIME_H
#include "contracts/hmi_domain.h"
#include "ui/common/i18n/lv_i18n/lv_i18n.h"
#include <stddef.h>
#include <stdint.h>
typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_event_t lv_event_t;
typedef struct _lv_font_t lv_font_t;
/* Language codes name the columns of a translation pack. The framework ships no wording at all: a
   Product registers its own languages, packs and faces, so adding a language never edits the
   framework. */
#define HMI_LANGUAGE_CODE_EN "en"
#define HMI_LANGUAGE_CODE_ZH "zh-CN"
/* Size classes a label asks for. The language table decides which face answers them, so screens
   never name a language's font. */
typedef enum { HMI_FONT_LABEL, HMI_FONT_VALUE } hmi_font_role_t;
/* One selectable language. id is the persisted language byte (hmi_language_t); code is the
   lv_i18n locale name of its table. A NULL face means "keep the face the widget was designed with"
   for that role. Plural forms come from the language's lv_i18n table (locale_plural_fn). */
typedef struct
{
    hmi_language_t id;
    const char *code;
    const lv_font_t *label_font;
    const lv_font_t *value_font;
} hmi_i18n_language_t;
/* Reset the registry for a freshly initialised LVGL: default language table, no pack, language 0
   selected. Call it once per LVGL lifetime, before the Product registers. */
bool hmi_i18n_init(void);
/* 表下标等于持久化 ID，0 中文（zh-CN 或 zh），1 英语（en），其余语言从 2 连续追加。
   语言码唯一，表在整个 LVGL 生命周期内有效。单语言表仅含中文。 */
bool hmi_i18n_register_languages(const hmi_i18n_language_t *table, size_t count);
size_t hmi_i18n_language_count(void);
/* 每个 Product 注册一个以 NULL 结束的翻译包。首项为缺译时使用的源语言，
   顺序独立于语言编号。翻译包在整个 LVGL 生命周期内有效，可重复注册同一份。 */
bool hmi_i18n_register_pack(const lv_i18n_language_pack_t *pack);
/* The one place the language changes: every bound label re-translates and re-resolves its face and
   every object registered with hmi_i18n_on_language_change() receives
   HMI_EVENT_LANGUAGE_CHANGED. No-op if the language is already selected; false if the id was never
   registered. The persisted snapshot language is the source of truth. */
bool hmi_i18n_set_language(hmi_language_t language);
const char *hmi_i18n_language_code(hmi_language_t language);
/* 按注册的语言码查编号，中文兼容 zh 和 zh-CN。查找失败时保留原值。 */
bool hmi_i18n_language_id(const char *code, hmi_language_t *id);
hmi_language_t hmi_i18n_selected_language(void);
/* Selected language first, then the pack's fallback language, then the tag itself. */
const char *hmi_i18n_tr(const char *tag);
/* Same lookup for an explicit language of the registered pack. */
const char *hmi_i18n_tr_in(hmi_language_t language, const char *tag);
/* The selected language's text for tag, or NULL when the pack does not translate it: no fallback,
   for optional overrides such as a protocol-specific wording of a shared key. */
const char *hmi_i18n_find(const char *tag);
/* Plural lookup: the text of the form the selected language's plural rule picks for count, from the
   plural tables of the pack. Returns tag itself when the pack has no such form. */
const char *hmi_i18n_tr_plural(const char *tag, unsigned count);

/* Typed template arguments. Templates use {0}..{9}; "{{" and "}}" are literal braces. Unlike printf
   the template is data, so a translator can reorder arguments and a bad template cannot read the
   stack. */
typedef struct
{
    enum
    {
        HMI_I18N_ARG_U32,
        HMI_I18N_ARG_S32,
        HMI_I18N_ARG_STR
    } kind;
    union
    {
        uint32_t u32;
        int32_t s32;
        const char *str;
    } value;
} hmi_i18n_arg_t;
static inline hmi_i18n_arg_t hmi_i18n_arg_u(uint32_t value)
{
    hmi_i18n_arg_t arg = {HMI_I18N_ARG_U32, {0}};
    arg.value.u32 = value;
    return arg;
}
static inline hmi_i18n_arg_t hmi_i18n_arg_s(int32_t value)
{
    hmi_i18n_arg_t arg = {HMI_I18N_ARG_S32, {0}};
    arg.value.s32 = value;
    return arg;
}
static inline hmi_i18n_arg_t hmi_i18n_arg_str(const char *value)
{
    hmi_i18n_arg_t arg = {HMI_I18N_ARG_STR, {0}};
    arg.value.str = value;
    return arg;
}
/* Expand a template into out (always NUL terminated when size > 0). A placeholder without an argument
   is copied verbatim. Returns the number of characters written. */
size_t hmi_i18n_format(char *out, size_t size, const char *templ, const hmi_i18n_arg_t *args,
                         size_t count);
/* Event sent to every registered object when the language changes. The code is allocated once per
   process from LVGL's custom event range. */
uint32_t hmi_i18n_language_event(void);
#define HMI_EVENT_LANGUAGE_CHANGED ((lv_event_code_t)hmi_i18n_language_event())
/* Show tag on a label and keep it translated: the text is re-resolved on every language change. */
void hmi_i18n_label_set_tag(lv_obj_t *label, const char *tag);
/* add_event_cb for HMI_EVENT_LANGUAGE_CHANGED that also registers obj for the broadcast. */
void hmi_i18n_on_language_change(lv_obj_t *obj, void (*cb)(lv_event_t *), void *user_data);
/* Bind the translation tag and the language-dependent face of a label in one call. */
void hmi_i18n_bind_text(lv_obj_t *label, const char *tag, hmi_font_role_t role);
/* Bind only the face: the object re-resolves it on every language change and restores the face it was
   designed with when the language has none for the role. */
void hmi_i18n_bind_font(lv_obj_t *obj, hmi_font_role_t role);
/* LVGL's Arabic shaping (LV_USE_ARABIC_PERSIAN_CHARS) draws Unicode presentation forms, and many faces
   ship only some of them (MiSansArabic has no isolated forms). Inserting storage right after face in
   its fallback chain answers a missing isolated form with the base letter's glyph, which is the
   isolated shape. storage is caller-owned and must live as long as face. */
void hmi_i18n_font_isolated_forms(lv_font_t *face, lv_font_t *storage);
/* The face the language registered for the role, or LVGL's Montserrat 14/24 when it has none. */
const lv_font_t *hmi_font_get(hmi_language_t language, hmi_font_role_t role);
void hmi_i18n_apply_font(lv_obj_t *label, hmi_language_t language, hmi_font_role_t role);
#endif
