/* SDK 在 lv_init() 前按此路径等待文件系统挂载；本产品资源打包在 data.fatfs。
   此头也叠加到 SDK 的 lv_demo.c，避免等待未使用的 /rodata 卷满 10 秒。 */
#ifdef __RTTHREAD__
#undef LVGL_STORAGE_PATH
#define LVGL_STORAGE_PATH "/data/lvgl_data"
#endif

/* 各语言的字体是 /data 上的 TTF 文件，运行时由 FreeType 渲染。SDK 把 LV_USE_FREETYPE 定成 0，
   它的 FreeType 参数只在打开时才定义。 */
#undef LV_USE_FREETYPE
#define LV_USE_FREETYPE                1
#define LV_FREETYPE_USE_LVGL_PORT      0
#define LV_FREETYPE_CACHE_FT_GLYPH_CNT 256
#ifndef __RTTHREAD__
#undef LV_MEM_SIZE
#define LV_MEM_SIZE (32U * 1024U * 1024U)
#endif
